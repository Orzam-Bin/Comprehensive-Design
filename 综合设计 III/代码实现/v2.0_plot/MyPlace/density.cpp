#include "density.h"

#include <cassert>
#include <random>
#include <numeric>

// ===========================================================================
// 任务5 阶段 #4：Bin 网格与固定密度
//
// 这一层的唯一职责是「把几何面积正确装进 Bin」。它不做归一化、不碰电势、
// 也不移动任何单元。正确性的三条硬指标：
//   1. Σ terminalArea == db.fixedAreaInCore
//   2. Σ darkArea     == coreArea - Σ SiteRow 可用面积
//   3. 任意矩形跨 Bin 时，面积不会被重复计入
// ===========================================================================

namespace PLACEMENT
{

namespace
{
inline double clampDouble(double v, double lo, double hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}
} // anonymous namespace

void buildBinGrid(const PlaceData &db, int nx, int ny, BinGrid &grid)
{
    assert(nx > 0 && ny > 0);

    grid.nx   = nx;
    grid.ny   = ny;
    grid.core = db.chipRegion;

    const double width  = (double)db.chipRegion.ur.x - (double)db.chipRegion.ll.x;
    const double height = (double)db.chipRegion.ur.y - (double)db.chipRegion.ll.y;
    assert(width > 0.0 && height > 0.0);

    grid.binW = width  / (double)nx;
    grid.binH = height / (double)ny;

    grid.terminalArea.assign(grid.binCount(), 0.0);
    grid.darkArea.assign(grid.binCount(), 0.0);
}

void accumulateRect(const BinGrid &grid,
                    double x0, double y0, double x1, double y1,
                    vector<double> &out, double scale)
{
    assert((int)out.size() == (int)grid.binCount());

    // 1) 裁剪到 core，完全在外面的矩形直接丢弃
    const double llx = grid.core.ll.x, lly = grid.core.ll.y;
    const double urx = grid.core.ur.x, ury = grid.core.ur.y;

    if (x0 > x1) { double t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { double t = y0; y0 = y1; y1 = t; }

    x0 = clampDouble(x0, llx, urx);
    x1 = clampDouble(x1, llx, urx);
    y0 = clampDouble(y0, lly, ury);
    y1 = clampDouble(y1, lly, ury);
    if (x1 <= x0 || y1 <= y0) return;

    // 2) 覆盖的 Bin 范围。用半开区间 [lo, hi)：
    //    矩形右上角恰好压在 Bin 边界上时，不能把下一个 Bin 也算进来。
    int ix0 = (int)floor((x0 - llx) / grid.binW);
    int ix1 = (int)ceil ((x1 - llx) / grid.binW) - 1;
    int iy0 = (int)floor((y0 - lly) / grid.binH);
    int iy1 = (int)ceil ((y1 - lly) / grid.binH) - 1;

    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 >= grid.nx) ix1 = grid.nx - 1;
    if (iy1 >= grid.ny) iy1 = grid.ny - 1;
    if (ix1 < ix0 || iy1 < iy0) return;

    // 3) 逐 Bin 取重叠长度；共享边只算一次
    for (int iy = iy0; iy <= iy1; ++iy)
    {
        const double by0 = lly + (double)iy       * grid.binH;
        const double by1 = lly + (double)(iy + 1) * grid.binH;
        const double oy  = min(y1, by1) - max(y0, by0);
        if (oy <= 0.0) continue;

        for (int ix = ix0; ix <= ix1; ++ix)
        {
            const double bx0 = llx + (double)ix       * grid.binW;
            const double bx1 = llx + (double)(ix + 1) * grid.binW;
            const double ox  = min(x1, bx1) - max(x0, bx0);
            if (ox <= 0.0) continue;

            out[grid.index(ix, iy)] += ox * oy * scale;
        }
    }
}

void accumulateTerminalDensity(const PlaceData &db, BinGrid &grid)
{
    for (size_t i = 0; i < db.Terminals.size(); ++i)
    {
        Module *m = db.Terminals[i];
        if (!m) continue;
        const POS_2D ll = m->coor;      // getLL_2D() 非 const，不能对 const Module* 调用
        accumulateRect(grid, ll.x, ll.y,
                       (double)ll.x + m->width, (double)ll.y + m->height,
                       grid.terminalArea);
    }
}

void accumulateDarkDensity(const PlaceData &db, BinGrid &grid)
{
    vector<double> available(grid.binCount(), 0.0);

    for (size_t i = 0; i < db.SiteRows.size(); ++i)
    {
        const SiteRow &row = db.SiteRows[i];
        accumulateRect(grid, row.start.x, row.bottom,
                       row.end.x, row.bottom + row.height,
                       available);
    }

    const double binArea = grid.binArea();
    for (size_t i = 0; i < grid.darkArea.size(); ++i)
    {
        // 浮点误差可能让 available 略大于 binArea，dark 不能为负
        grid.darkArea[i] = max(0.0, binArea - available[i]);
    }
}

double sumVector(const vector<double> &v)
{
    double sum = 0.0;
    for (size_t i = 0; i < v.size(); ++i) sum += v[i];
    return sum;
}

void accumulateParticles(const vector<POS_2D> &centers,
                         const vector<double> &widths,
                         const vector<double> &heights,
                         const BinGrid &grid,
                         vector<double> &out)
{
    out.assign(grid.binCount(), 0.0);

    const size_t n = centers.size();
    assert(widths.size() == n && heights.size() == n);

    for (size_t i = 0; i < n; ++i)
    {
        const double hw = 0.5 * widths[i];
        const double hh = 0.5 * heights[i];
        accumulateRect(grid,
                       centers[i].x - hw, centers[i].y - hh,
                       centers[i].x + hw, centers[i].y + hh,
                       out);
    }
}

void initFillers(const PlaceData &db,
                 const BinGrid &grid,
                 const vector<double> &nodeArea,
                 double targetDensity,
                 unsigned seed,
                 vector<POS_2D> &fillerCenter,
                 vector<double> &fillerWidth,
                 vector<double> &fillerHeight,
                 vector<double> &fillerArea)
{
    fillerCenter.clear();
    fillerWidth.clear();
    fillerHeight.clear();
    fillerArea.clear();

    if (db.Nodes.empty()) return;

    // ---- 1. 估计单个 filler 的尺寸 ----
    // 中间 80%：去掉最大的 10% 与最小的 10%，避免宏单元/极小单元带偏均值。
    vector<double> areas;
    vector<double> heights;
    areas.reserve(db.Nodes.size());
    heights.reserve(db.Nodes.size());
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (!m) continue;
        areas.push_back((double)m->area);
        heights.push_back((double)m->height);
    }
    if (areas.empty()) return;

    sort(areas.begin(), areas.end());
    sort(heights.begin(), heights.end());

    size_t lo = (size_t)floor(areas.size() * 0.1);
    size_t hi = (size_t)ceil (areas.size() * 0.9);
    if (hi <= lo) { lo = 0; hi = areas.size(); }

    double areaSum = 0.0;
    for (size_t i = lo; i < hi; ++i) areaSum += areas[i];
    double unitArea = areaSum / (double)(hi - lo);
    if (!(unitArea > 0.0)) unitArea = 1.0;

    double medianHeight = heights[heights.size() / 2];
    if (!(medianHeight > 0.0)) medianHeight = sqrt(unitArea);

    // ---- 2. 总面积 ----
    // 已有固定终端占用从目标容量里扣除；不足部分由 filler 补。
    const double binArea = grid.binArea();
    const double targetCapacity = targetDensity * binArea * (double)grid.binCount();

    double fillerTotal = targetCapacity - db.movableArea - db.fixedAreaInCore;
    if (!(fillerTotal > 0.0)) return;

    size_t count = (size_t)ceil(fillerTotal / unitArea);
    if (count == 0) return;

    // 安全上限：防止错误参数（例如 thin1 的 core 是 adaptec1 副本）把内存打爆。
    // 超过上限时用更大的 filler，总面积保持不变。
    const size_t kMaxFillers = 2000000;
    if (count > kMaxFillers) count = kMaxFillers;

    const double eachArea = fillerTotal / (double)count;
    double eachHeight = medianHeight;
    double eachWidth  = eachArea / eachHeight;
    if (!(eachWidth > 0.0)) eachWidth = eachHeight;

    fillerCenter.reserve(count);
    fillerWidth.reserve(count);
    fillerHeight.reserve(count);
    fillerArea.reserve(count);

    // ---- 3. 位置：按剩余容量加权抽样 ----
    vector<double> cap(grid.binCount(), 0.0);
    double totalCap = 0.0;
    for (size_t b = 0; b < cap.size(); ++b)
    {
        double c = targetDensity * binArea
                 - grid.terminalArea[b]
                 - grid.darkArea[b]
                 - nodeArea[b];
        if (c < 0.0) c = 0.0;
        cap[b] = c;
        totalCap += c;
    }

    mt19937 gen(seed);
    uniform_real_distribution<double> uni(0.0, 1.0);

    const double llx = grid.core.ll.x, lly = grid.core.ll.y;
    const double urx = grid.core.ur.x, ury = grid.core.ur.y;
    const double halfW = 0.5 * eachWidth;
    const double halfH = 0.5 * eachHeight;

    if (totalCap > 0.0)
    {
        vector<double> cdf(grid.binCount(), 0.0);
        double acc = 0.0;
        for (size_t b = 0; b < cap.size(); ++b)
        {
            acc += cap[b];
            cdf[b] = acc;
        }

        for (size_t k = 0; k < count; ++k)
        {
            const double r = uni(gen) * totalCap;
            const size_t b = (size_t)(lower_bound(cdf.begin(), cdf.end(), r) - cdf.begin());
            const int bx = (int)(b % (size_t)grid.nx);
            const int by = (int)(b / (size_t)grid.nx);

            double cx = llx + ((double)bx + uni(gen)) * grid.binW;
            double cy = lly + ((double)by + uni(gen)) * grid.binH;

            // 保证 filler 整体落在 core 内；core 比 filler 还窄时居中
            if (eachWidth >= (urx - llx)) cx = 0.5 * (llx + urx);
            else cx = clampDouble(cx, llx + halfW, urx - halfW);
            if (eachHeight >= (ury - lly)) cy = 0.5 * (lly + ury);
            else cy = clampDouble(cy, lly + halfH, ury - halfH);

            POS_2D c;
            c.x = (float)cx;
            c.y = (float)cy;
            fillerCenter.push_back(c);
            fillerWidth.push_back(eachWidth);
            fillerHeight.push_back(eachHeight);
            fillerArea.push_back(eachArea);
        }
        return;
    }

    // ---- 4. 兜底：均匀抖动网格 ----
    const double width  = urx - llx;
    const double height = ury - lly;
    int cols = (int)ceil(sqrt((double)count * width / max(1.0, height)));
    if (cols < 1) cols = 1;
    int rows = (int)ceil((double)count / cols);
    if (rows < 1) rows = 1;

    const double slotW = width  / cols;
    const double slotH = height / rows;

    for (size_t k = 0; k < count; ++k)
    {
        int ix = (int)(k % (size_t)cols);
        int iy = (int)(k / (size_t)cols);
        double cx = llx + ((double)ix + 0.5 + (uni(gen) - 0.5) * 0.8) * slotW;
        double cy = lly + ((double)iy + 0.5 + (uni(gen) - 0.5) * 0.8) * slotH;

        if (eachWidth >= width) cx = 0.5 * (llx + urx);
        else cx = clampDouble(cx, llx + halfW, urx - halfW);
        if (eachHeight >= height) cy = 0.5 * (lly + ury);
        else cy = clampDouble(cy, lly + halfH, ury - halfH);

        POS_2D c;
        c.x = (float)cx;
        c.y = (float)cy;
        fillerCenter.push_back(c);
        fillerWidth.push_back(eachWidth);
        fillerHeight.push_back(eachHeight);
        fillerArea.push_back(eachArea);
    }
}

double computeOverflowRatio(const BinGrid &grid,
                            const vector<double> &nodeArea,
                            const vector<double> &fillerArea,
                            double targetDensity)
{
    const double binArea = grid.binArea();
    double overflow = 0.0;
    double denom = 0.0;

    for (size_t b = 0; b < grid.binCount(); ++b)
    {
        // 固定占用超过目标容量时，可移动容量应为 0，而不是负数。
        // 不夹到 0 的话，即使在空 Bin 里也会凭空产生 overflow，τ 可能 > 1。
        double capacity = targetDensity * binArea
                        - grid.terminalArea[b]
                        - grid.darkArea[b];
        if (capacity < 0.0) capacity = 0.0;

        const double load = nodeArea[b] + fillerArea[b];
        if (load > capacity) overflow += load - capacity;
        denom += load;
    }

    return (denom > 0.0) ? (overflow / denom) : 0.0;
}

} // namespace PLACEMENT
