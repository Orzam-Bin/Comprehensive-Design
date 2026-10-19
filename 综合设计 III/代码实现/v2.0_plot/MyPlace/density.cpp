#include "density.h"

#include <cassert>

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

} // namespace PLACEMENT
