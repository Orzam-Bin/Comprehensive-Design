#include "legalize.h"
#include "myplace.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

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

} // namespace PLACEMENT
