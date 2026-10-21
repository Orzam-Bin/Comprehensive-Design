#include "legalize.h"
#include "myplace.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <limits>
#include <unordered_map>

// ===========================================================================
// 任务7：布局合法化
//
// 本文件按开发阶段逐步扩展：
//   #3 行 / 自由段模型
//   #5 候选段与主插入循环
//   #6 指标与 CLI 支撑
//
// 坐标约定沿用任务4/5：
//   Module::coor 是左下角，center = coor + (width/2, height/2)。
//   AbacusSegment 内部用 site 单位 u = (x - origin) / step。
// ===========================================================================

namespace PLACEMENT
{

namespace
{

/** 半开区间 [lo, hi)。 */
struct Interval
{
    double lo;
    double hi;
};

/** 固定障碍物的矩形（左下角 + 右上角）。 */
struct Obstacle
{
    double x0;
    double y0;
    double x1;
    double y1;
};

bool intervalLess(const Interval &a, const Interval &b)
{
    if (a.lo != b.lo) return a.lo < b.lo;
    return a.hi < b.hi;
}

/** 行的临时几何；排序后再生成自由段，保证 segments 连续。 */
struct RowBuild
{
    double y;
    double height;
    double origin;
    double endX;
    double step;
    int    srcIndex;   // 原始 db.SiteRows 下标
};

bool rowBuildLess(const RowBuild &a, const RowBuild &b)
{
    if (a.y != b.y) return a.y < b.y;
    return a.srcIndex < b.srcIndex;
}

void collectObstacles(const PlaceData &db, std::vector<Obstacle> &out)
{
    out.clear();
    out.reserve(db.Terminals.size() + 64);

    for (size_t i = 0; i < db.Terminals.size(); ++i)
    {
        const Module *m = db.Terminals[i];
        if (!m) continue;
        Obstacle o;
        o.x0 = (double)m->coor.x;
        o.y0 = (double)m->coor.y;
        o.x1 = (double)m->coor.x + (double)m->width;
        o.y1 = (double)m->coor.y + (double)m->height;
        out.push_back(o);
    }

    // .pl 里标了 /FIXED 的普通单元也要当障碍物；它们仍留在 db.Nodes
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (!m || !m->isFixed) continue;
        Obstacle o;
        o.x0 = (double)m->coor.x;
        o.y0 = (double)m->coor.y;
        o.x1 = (double)m->coor.x + (double)m->width;
        o.y1 = (double)m->coor.y + (double)m->height;
        out.push_back(o);
    }
}

/**
 * 行 [startX, endX] 减去障碍物投影后的自由区间。
 * 只考虑与行在 y 方向真正相交的障碍物；半开区间，共享边不算相交。
 */
void buildFreeIntervals(const std::vector<Obstacle> &obstacles,
                        const RowBuild &row,
                        std::vector<Interval> &free)
{
    free.clear();
    std::vector<Interval> blocked;

    const double y0 = row.y;
    const double y1 = row.y + row.height;
    const double eps = 1e-9;

    for (size_t i = 0; i < obstacles.size(); ++i)
    {
        const Obstacle &o = obstacles[i];
        if (o.y1 <= y0 + eps || o.y0 >= y1 - eps) continue;

        double a = std::max(o.x0, row.origin);
        double b = std::min(o.x1, row.endX);
        if (b <= a + eps) continue;

        Interval iv;
        iv.lo = a;
        iv.hi = b;
        blocked.push_back(iv);
    }

    std::sort(blocked.begin(), blocked.end(), intervalLess);

    std::vector<Interval> merged;
    merged.reserve(blocked.size());
    for (size_t i = 0; i < blocked.size(); ++i)
    {
        if (!merged.empty() && blocked[i].lo <= merged.back().hi + eps)
            merged.back().hi = std::max(merged.back().hi, blocked[i].hi);
        else
            merged.push_back(blocked[i]);
    }

    double cursor = row.origin;
    for (size_t i = 0; i < merged.size(); ++i)
    {
        if (merged[i].lo > cursor + eps)
        {
            Interval f;
            f.lo = cursor;
            f.hi = merged[i].lo;
            free.push_back(f);
        }
        cursor = std::max(cursor, merged[i].hi);
    }
    if (row.endX > cursor + eps)
    {
        Interval f;
        f.lo = cursor;
        f.hi = row.endX;
        free.push_back(f);
    }
}

/** 把一个自由区间对齐到 site 网格；返回 false 表示不足一个 site。 */
bool alignToSite(const Interval &free, const RowBuild &row,
                 int *loSite, int *hiSite)
{
    const double eps = 1e-9;
    const double origin = row.origin;
    const double step = row.step;

    double lo = std::ceil((free.lo - origin) / step - eps);
    double hi = std::floor((free.hi - origin) / step + eps);

    if (hi - lo < 1.0) return false;

    // 防御性裁剪：正常数据下 lo/hi 已经落在行范围内
    if (lo < 0.0) lo = 0.0;
    if (hi > std::floor((row.endX - origin) / step + eps))
        hi = std::floor((row.endX - origin) / step + eps);
    if (hi - lo < 1.0) return false;

    *loSite = (int)lo;
    *hiSite = (int)hi;
    return true;
}

// ---------------------------------------------------------------------------
// 指标扫描：行/site 对齐、越界、重叠
// ---------------------------------------------------------------------------

struct MRect
{
    double x0, y0, x1, y1;
};

double rectOverlapArea(const MRect &a, const MRect &b)
{
    const double w = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
    const double h = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
    return (w > 0.0 && h > 0.0) ? w * h : 0.0;
}

inline long long binKey(int ix, int iy)
{
    return ((long long)(unsigned int)ix << 32) |
           (long long)(unsigned int)iy;
}

void makeRect(const Module *m, MRect &r)
{
    r.x0 = (double)m->coor.x;
    r.y0 = (double)m->coor.y;
    r.x1 = r.x0 + (double)m->width;
    r.y1 = r.y0 + (double)m->height;
}

/**
 * 可移动–可移动重叠。
 *
 * 每个单元只放进「左下角所在 bin」；查询时看 3×3 邻域。
 * bin 边长 >= 所有可移动单元的最大宽/高，因此只要两个矩形相交，
 * 它们的左下角 bin 下标最多相差 1，3×3 邻域一定覆盖；
 * 同时每个 pair 只在后插入的单元处检查一次，不需要去重集合。
 */
void scanMovableOverlaps(const std::vector<MRect> &rects,
                         long long *pairs, double *area)
{
    *pairs = 0;
    *area = 0.0;
    if (rects.empty()) return;

    double maxDim = 64.0;
    for (size_t i = 0; i < rects.size(); ++i)
    {
        maxDim = std::max(maxDim, rects[i].x1 - rects[i].x0);
        maxDim = std::max(maxDim, rects[i].y1 - rects[i].y0);
    }
    const double S = maxDim;

    std::unordered_map<long long, std::vector<int> > grid;
    grid.reserve(rects.size() * 2);

    for (size_t i = 0; i < rects.size(); ++i)
    {
        const MRect &r = rects[i];
        const int bx = (int)std::floor(r.x0 / S);
        const int by = (int)std::floor(r.y0 / S);

        for (int dx = -1; dx <= 1; ++dx)
        {
            for (int dy = -1; dy <= 1; ++dy)
            {
                const std::vector<int> *bucket = NULL;
                std::unordered_map<long long, std::vector<int> >::const_iterator it =
                    grid.find(binKey(bx + dx, by + dy));
                if (it == grid.end()) continue;
                bucket = &it->second;
                for (size_t k = 0; k < bucket->size(); ++k)
                {
                    const int j = (*bucket)[k];
                    const double a = rectOverlapArea(rects[j], r);
                    if (a > 0.0)
                    {
                        ++(*pairs);
                        *area += a;
                    }
                }
            }
        }

        grid[binKey(bx, by)].push_back((int)i);
    }
}

/**
 * 可移动–固定障碍重叠。
 *
 * 障碍物可能很大（终端有 500×2136），所以把它放进覆盖到的所有 bin；
 * 可移动单元查询自己覆盖的 bin，再用 sort/unique 去掉重复的障碍物 id。
 */
void scanFixedOverlaps(const std::vector<MRect> &movable,
                       const std::vector<MRect> &obstacles,
                       long long *pairs, double *area)
{
    *pairs = 0;
    *area = 0.0;
    if (movable.empty() || obstacles.empty()) return;

    double maxDim = 64.0;
    for (size_t i = 0; i < movable.size(); ++i)
    {
        maxDim = std::max(maxDim, movable[i].x1 - movable[i].x0);
        maxDim = std::max(maxDim, movable[i].y1 - movable[i].y0);
    }
    const double S = maxDim;

    std::unordered_map<long long, std::vector<int> > grid;
    for (size_t i = 0; i < obstacles.size(); ++i)
    {
        const MRect &o = obstacles[i];
        const int bx0 = (int)std::floor(o.x0 / S);
        const int bx1 = (int)std::floor(o.x1 / S);
        const int by0 = (int)std::floor(o.y0 / S);
        const int by1 = (int)std::floor(o.y1 / S);
        for (int bx = bx0; bx <= bx1; ++bx)
            for (int by = by0; by <= by1; ++by)
                grid[binKey(bx, by)].push_back((int)i);
    }

    std::vector<int> cand;
    for (size_t i = 0; i < movable.size(); ++i)
    {
        const MRect &r = movable[i];
        const int bx0 = (int)std::floor(r.x0 / S);
        const int bx1 = (int)std::floor(r.x1 / S);
        const int by0 = (int)std::floor(r.y0 / S);
        const int by1 = (int)std::floor(r.y1 / S);

        cand.clear();
        for (int bx = bx0; bx <= bx1; ++bx)
        {
            for (int by = by0; by <= by1; ++by)
            {
                std::unordered_map<long long, std::vector<int> >::const_iterator it =
                    grid.find(binKey(bx, by));
                if (it == grid.end()) continue;
                cand.insert(cand.end(), it->second.begin(), it->second.end());
            }
        }
        if (cand.empty()) continue;

        std::sort(cand.begin(), cand.end());
        cand.erase(std::unique(cand.begin(), cand.end()), cand.end());

        for (size_t k = 0; k < cand.size(); ++k)
        {
            const double a = rectOverlapArea(r, obstacles[cand[k]]);
            if (a > 0.0)
            {
                ++(*pairs);
                *area += a;
            }
        }
    }
}

/** 待合法化的可移动单元（坐标在进入主循环前固定）。 */
struct WorkCell
{
    Module *m;
    double  targetX;
    double  targetY;
    double  origX;      // 合法化前的左下角，用于位移统计
    double  origY;
    int     srcIndex;   // 原始 db.Nodes 下标（调试/位移统计）
};

bool workCellLess(const WorkCell &a, const WorkCell &b)
{
    if (a.targetX != b.targetX) return a.targetX < b.targetX;
    if (a.targetY != b.targetY) return a.targetY < b.targetY;
    return a.m->name < b.m->name;
}

/** 单元在给定 site 宽度下占几个 site；向上取整，避免右边溢出。 */
int widthSitesOf(const Module *m, double step)
{
    if (!m || !(m->width > 0.0f) || !(step > 0.0)) return 0;
    int w = (int)std::ceil((double)m->width / step - 1e-9);
    return w < 1 ? 1 : w;
}

/** 目标 x 到段 [loSite, hiSite] 的距离（site 单位，0 表示落在段内）。 */
double segmentDistanceSites(const AbacusSegment &s, double u, int widthSites)
{
    const double lo = (double)s.loSite;
    const double hi = (double)s.hiSite;
    if (u + (double)widthSites <= lo) return lo - (u + (double)widthSites);
    if (u >= hi) return u - hi;
    return 0.0;
}

/**
 * 收集一行里离目标最近的若干可行自由段。
 *
 * 段按 x 升序存放；先用二分定位目标 x 附近，再在局部窗口里按距离排序。
 * 如果局部段全部放不下（碎片化严重时可能发生），再扫整行兜底。
 */
void collectCandidateSegments(const LegalizeModel &model,
                              const LegalizeRowInfo &row,
                              double targetX, int widthSites, int maxSegs,
                              std::vector<std::pair<double, int> > &out)
{
    out.clear();
    if (row.segmentCount <= 0 || maxSegs <= 0) return;

    const int first = row.firstSegment;
    const int last = first + row.segmentCount;   // 半开
    const double u = (targetX - row.origin) / row.step;

    // 第一个满足 hiSite >= u 的段
    int lo = first, hi = last;
    while (lo < hi)
    {
        const int mid = lo + (hi - lo) / 2;
        if ((double)model.segments[mid].hiSite < u) lo = mid + 1;
        else                                        hi = mid;
    }
    int pos = lo;
    if (pos >= last) pos = last - 1;
    if (pos < first) pos = first;

    const int radius = maxSegs * 2 + 1;
    const int a = std::max(first, pos - radius);
    const int b = std::min(last - 1, pos + radius);

    for (int i = a; i <= b; ++i)
    {
        const AbacusSegment &s = model.segments[i];
        if (s.usedSites + widthSites > s.lengthSites()) continue;
        out.push_back(std::make_pair(segmentDistanceSites(s, u, widthSites), i));
    }

    // 局部窗口全满：扫整行，避免因为碎片化把单元推到很远的行
    if (out.empty() && (b - a + 1) < row.segmentCount)
    {
        for (int i = first; i < last; ++i)
        {
            const AbacusSegment &s = model.segments[i];
            if (s.usedSites + widthSites > s.lengthSites()) continue;
            out.push_back(std::make_pair(segmentDistanceSites(s, u, widthSites), i));
        }
    }

    std::sort(out.begin(), out.end());
    if ((int)out.size() > maxSegs) out.resize((size_t)maxSegs);
}

/** 候选行：最近行上下各 window 行，按 |dy| 升序。 */
void collectCandidateRows(const LegalizeModel &model, double targetY, int window,
                          std::vector<int> &out)
{
    out.clear();
    const int n = (int)model.rows.size();
    if (n <= 0) return;

    int lo = 0, hi = n;
    while (lo < hi)
    {
        const int mid = lo + (hi - lo) / 2;
        if (model.rows[mid].y < targetY) lo = mid + 1;
        else                             hi = mid;
    }
    int center = lo;
    if (center >= n) center = n - 1;
    if (center < 0)  center = 0;

    const int a = std::max(0, center - window);
    const int b = std::min(n - 1, center + window);
    for (int i = a; i <= b; ++i) out.push_back(i);

    std::sort(out.begin(), out.end(),
              [&model, targetY](int lhs, int rhs)
              {
                  const double dl = std::fabs(model.rows[lhs].y - targetY);
                  const double dr = std::fabs(model.rows[rhs].y - targetY);
                  if (dl != dr) return dl < dr;
                  return lhs < rhs;
              });
}

/**
 * 主插入循环。返回 0 表示所有可移动单元都落位。
 *
 * 每个单元先用 trial 在候选段上试放，选 cost 最小的段，再 commit。
 * 窗口内无可行段时把窗口翻倍；全部行都不行才计入 unplaced。
 */
int placeAllCells(PlaceData &db, LegalizeModel &model,
                  const LegalizeOptions &opt,
                  std::vector<WorkCell> &cells,
                  int *trialsOut, int *unplacedOut, int *unsupportedOut)
{
    int unplaced = 0;
    int unsupported = 0;

    double maxRowHeight = 0.0;
    for (size_t i = 0; i < model.rows.size(); ++i)
        maxRowHeight = std::max(maxRowHeight, model.rows[i].height);

    AbacusEngine engine;
    std::vector<int> rowIdx;
    std::vector<std::pair<double, int> > segs;

    const int nRows = (int)model.rows.size();

    for (size_t ci = 0; ci < cells.size(); ++ci)
    {
        WorkCell &wc = cells[ci];
        Module *m = wc.m;
        if (!m) continue;

        if ((double)m->height > maxRowHeight + 1e-6)
        {
            ++unsupported;
            continue;
        }

        double bestCost = std::numeric_limits<double>::infinity();
        int bestSeg = -1;
        int bestWidthSites = 0;

        int window = std::max(1, opt.rowWindow);
        bool placed = false;

        while (!placed && nRows > 0)
        {
            collectCandidateRows(model, wc.targetY, window, rowIdx);

            for (size_t ri = 0; ri < rowIdx.size(); ++ri)
            {
                const LegalizeRowInfo &row = model.rows[rowIdx[ri]];
                if ((double)m->height > row.height + 1e-6) continue;

                const int wSites = widthSitesOf(m, row.step);
                if (wSites <= 0) continue;

                collectCandidateSegments(model, row, wc.targetX, wSites,
                                         opt.segmentsPerRow, segs);

                for (size_t si = 0; si < segs.size(); ++si)
                {
                    const int segIdx = segs[si].second;
                    const AbacusSegment &seg = model.segments[segIdx];

                    AbacusCell ac(m, wc.targetX, wSites);
                    double newCost = 0.0;
                    if (!engine.trial(seg, ac, &newCost)) continue;

                    const double dy = row.y - wc.targetY;
                    const double cost = (newCost - seg.cost) +
                                        opt.yWeight * dy * dy;

                    if (opt.trace && cells.size() <= 20)
                    {
                        fprintf(stderr,
                                "  cell %s target(%.3f,%.3f) row %.3f seg %d "
                                "trial %.3f old %.3f dy %.3f cost %.3f\n",
                                m->name.c_str(), wc.targetX, wc.targetY,
                                row.y, segIdx, newCost, seg.cost, dy, cost);
                    }

                    if (cost < bestCost - 1e-12)
                    {
                        bestCost = cost;
                        bestSeg = segIdx;
                        bestWidthSites = wSites;
                    }
                }
            }

            if (bestSeg >= 0)
            {
                AbacusCell ac(m, wc.targetX, bestWidthSites);
                engine.commit(model.segments[bestSeg], ac);
                placed = true;
                break;
            }

            if (window >= nRows) break;
            window = std::min(nRows, window * 2);
        }

        if (!placed) ++unplaced;
    }

    if (trialsOut)      *trialsOut = engine.trials();
    if (unplacedOut)    *unplacedOut = unplaced;
    if (unsupportedOut) *unsupportedOut = unsupported;

    if (opt.trace)
        fprintf(stderr, "[task7] trials=%d unplaced=%d unsupported=%d\n",
                engine.trials(), unplaced, unsupported);

    return (unplaced == 0) ? 0 : 1;
}

} // anonymous namespace

void buildLegalizeModel(const PlaceData &db, LegalizeModel &model)
{
    model.rows.clear();
    model.segments.clear();

    std::vector<Obstacle> obstacles;
    collectObstacles(db, obstacles);

    std::vector<RowBuild> rows;
    rows.reserve(db.SiteRows.size());
    for (size_t i = 0; i < db.SiteRows.size(); ++i)
    {
        const SiteRow &r = db.SiteRows[i];
        if (!(r.height > 0.0) || !(r.step > 0.0)) continue;
        RowBuild b;
        b.y = (double)r.bottom;
        b.height = (double)r.height;
        b.origin = (double)r.start.x;
        b.endX = (double)r.end.x;
        b.step = (double)r.step;
        b.srcIndex = (int)i;
        if (b.endX <= b.origin + 1e-9) continue;
        rows.push_back(b);
    }

    // .scl 通常按 y 升序；排序一次，后面二分查找最近行才成立
    std::sort(rows.begin(), rows.end(), rowBuildLess);

    model.rows.reserve(rows.size());

    std::vector<Interval> free;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const RowBuild &r = rows[i];

        LegalizeRowInfo info;
        info.y = r.y;
        info.height = r.height;
        info.origin = r.origin;
        info.endX = r.endX;
        info.step = r.step;
        info.firstSegment = (int)model.segments.size();

        buildFreeIntervals(obstacles, r, free);

        int count = 0;
        for (size_t j = 0; j < free.size(); ++j)
        {
            int loSite = 0;
            int hiSite = 0;
            if (!alignToSite(free[j], r, &loSite, &hiSite)) continue;

            AbacusSegment seg;
            seg.rowIndex = r.srcIndex;
            seg.y = r.y;
            seg.height = r.height;
            seg.origin = r.origin;
            seg.step = r.step;
            seg.loSite = loSite;
            seg.hiSite = hiSite;
            seg.usedSites = 0;
            seg.cost = 0.0;
            model.segments.push_back(seg);
            ++count;
        }

        info.segmentCount = count;
        model.rows.push_back(info);
    }
}

LayoutMetrics measureLayout(const PlaceData &db)
{
    LayoutMetrics m;

    std::vector<const Module *> movable;
    std::vector<MRect> movableRects;
    std::vector<MRect> obstacleRects;

    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *mod = db.Nodes[i];
        if (!mod) continue;
        MRect r;
        makeRect(mod, r);
        if (mod->isFixed)
        {
            obstacleRects.push_back(r);
        }
        else
        {
            movable.push_back(mod);
            movableRects.push_back(r);
        }
    }
    for (size_t i = 0; i < db.Terminals.size(); ++i)
    {
        const Module *mod = db.Terminals[i];
        if (!mod) continue;
        MRect r;
        makeRect(mod, r);
        obstacleRects.push_back(r);
    }

    if (movable.empty())
    {
        m.rowAlignmentPct = 100.0;
        m.siteAlignmentPct = 100.0;
        m.outOfCore = countOutOfCore(db);
        return m;
    }

    // 行按 y 排序，便于二分找最近行
    std::vector<int> rowOrder;
    rowOrder.reserve(db.SiteRows.size());
    for (size_t i = 0; i < db.SiteRows.size(); ++i)
    {
        const SiteRow &r = db.SiteRows[i];
        if (r.height > 0.0 && r.step > 0.0) rowOrder.push_back((int)i);
    }
    std::sort(rowOrder.begin(), rowOrder.end(),
              [&db](int a, int b)
              {
                  if (db.SiteRows[a].bottom != db.SiteRows[b].bottom)
                      return db.SiteRows[a].bottom < db.SiteRows[b].bottom;
                  return a < b;
              });

    int aligned = 0;
    int siteAligned = 0;
    const double eps = 1e-3;

    for (size_t i = 0; i < movable.size(); ++i)
    {
        const Module *mod = movable[i];
        const double x = (double)mod->coor.x;
        const double y = (double)mod->coor.y;

        int pos = 0;
        int lo = 0, hi = (int)rowOrder.size();
        while (lo < hi)
        {
            const int mid = lo + (hi - lo) / 2;
            if ((double)db.SiteRows[rowOrder[mid]].bottom < y) lo = mid + 1;
            else                                               hi = mid;
        }
        pos = lo;

        bool rowOk = false;
        const SiteRow *matched = NULL;
        const int from = std::max(0, pos - 2);
        const int to = std::min((int)rowOrder.size() - 1, pos + 1);
        for (int k = from; k <= to; ++k)
        {
            const SiteRow &r = db.SiteRows[rowOrder[k]];
            if (std::fabs(y - (double)r.bottom) > eps) continue;
            if ((double)mod->height > (double)r.height + 1e-6) continue;
            rowOk = true;
            matched = &r;
            break;
        }

        if (!rowOk) continue;
        ++aligned;

        if (matched && matched->step > 0.0)
        {
            const double u = (x - (double)matched->start.x) / (double)matched->step;
            if (std::fabs(u - std::round(u)) <= eps) ++siteAligned;
        }
    }

    const double n = (double)movable.size();
    m.rowAlignmentPct = 100.0 * (double)aligned / n;
    m.siteAlignmentPct = 100.0 * (double)siteAligned / n;
    m.outOfCore = countOutOfCore(db);

    scanMovableOverlaps(movableRects, &m.overlapPairs, &m.overlapArea);
    scanFixedOverlaps(movableRects, obstacleRects,
                      &m.fixedOverlapPairs, &m.fixedOverlapArea);

    return m;
}

int legalize(PlaceData &db, const LegalizeOptions &opt, LegalizeResult &res)
{
    const clock_t t0 = clock();
    res = LegalizeResult();

    LegalizeModel model;
    buildLegalizeModel(db, model);
    res.rows = (int)model.rows.size();
    res.segments = (int)model.segments.size();

    if (opt.trace)
        fprintf(stderr, "[task7] rows=%d segments=%d\n",
                res.rows, res.segments);

    std::vector<WorkCell> cells;
    cells.reserve(db.Nodes.size());
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        Module *m = db.Nodes[i];
        if (!m || m->isFixed) continue;

        WorkCell wc;
        wc.m = m;
        wc.targetX = (double)m->coor.x;
        wc.targetY = (double)m->coor.y;
        wc.origX = wc.targetX;
        wc.origY = wc.targetY;
        wc.srcIndex = (int)i;
        cells.push_back(wc);
    }
    res.cells = (int)cells.size();

    res.hpwlBefore = calcTotalHPWL(db);
    if (opt.checkBefore) res.before = measureLayout(db);

    std::sort(cells.begin(), cells.end(), workCellLess);

    int trials = 0;
    int unplaced = 0;
    int unsupported = 0;
    placeAllCells(db, model, opt, cells, &trials, &unplaced, &unsupported);

    res.candidateTrials = trials;
    res.unplaced = unplaced;
    res.unsupported = unsupported;

    for (size_t i = 0; i < cells.size(); ++i)
    {
        const WorkCell &wc = cells[i];
        const double dx = (double)wc.m->coor.x - wc.origX;
        const double dy = (double)wc.m->coor.y - wc.origY;
        const double ax = std::fabs(dx);
        const double ay = std::fabs(dy);

        res.displacementL1 += ax + ay;
        res.displacementL2 += dx * dx + dy * dy;
        res.displacementMax = std::max(res.displacementMax, ax + ay);
    }

    res.hpwlAfter = calcTotalHPWL(db);
    if (res.hpwlBefore > 0.0)
        res.hpwlDeltaPct = 100.0 * (res.hpwlAfter - res.hpwlBefore) / res.hpwlBefore;
    else
        res.hpwlDeltaPct = 0.0;

    res.after = measureLayout(db);
    res.seconds = (double)(clock() - t0) / CLOCKS_PER_SEC;

    const double needPct = 99.999;
    const bool ok =
        unplaced == 0 &&
        res.after.rowAlignmentPct >= needPct &&
        res.after.siteAlignmentPct >= needPct &&
        res.after.outOfCore == 0 &&
        res.after.overlapArea <= 1e-6 &&
        res.after.fixedOverlapArea <= 1e-6;

    return ok ? 0 : 1;
}

} // namespace PLACEMENT
