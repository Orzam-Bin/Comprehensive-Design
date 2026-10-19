#ifndef DENSITY_H
#define DENSITY_H

#include "myplace.h"

// ===========================================================================
// 任务5：Bin 网格与密度统计
//
// 坐标约定：
//   Bin 的索引 index = iy * nx + ix，ix 沿 x 方向，iy 沿 y 方向。
//   所有面积单位与 BookShelf 数据一致（宽×高），不是归一化密度。
//
// 终端和 dark 区域是**固定**的，只在初始化时累加一次；
// 可移动单元与 filler 的面积每轮迭代都会变化，由调用方自己累加。
// ===========================================================================

namespace PLACEMENT
{

struct BinGrid
{
    BinGrid()
        : nx(0), ny(0), binW(0.0), binH(0.0) {}

    int    nx;           // x 方向 Bin 数
    int    ny;           // y 方向 Bin 数
    CRect  core;         // 核心区域
    double binW;         // = core width  / nx
    double binH;         // = core height / ny

    vector<double> terminalArea;   // 每个 Bin 内固定终端面积
    vector<double> darkArea;       // 每个 Bin 内不可放置面积

    inline int index(int ix, int iy) const { return iy * nx + ix; }
    inline double binArea() const { return binW * binH; }
    inline size_t binCount() const { return (size_t)nx * (size_t)ny; }
};

/** 按 core 与 nx/ny 建立网格；只清空/分配数组，不填终端和 dark。 */
void buildBinGrid(const PlaceData &db, int nx, int ny, BinGrid &grid);

/**
 * 把矩形 [x0,x1) × [y0,y1) 与 Bin 的重叠面积累加到 out。
 * 矩形会先裁剪到 core；共享边只算一次；调用方保证 out 已 resize 到 binCount。
 * @param scale 乘在面积上的系数（可移动单元/filler 用 1.0）
 */
void accumulateRect(const BinGrid &grid,
                    double x0, double y0, double x1, double y1,
                    vector<double> &out, double scale = 1.0);

/** 逐个固定终端累加 terminalArea（终端矩形会裁剪到 core）。 */
void accumulateTerminalDensity(const PlaceData &db, BinGrid &grid);

/**
 * 由 SiteRow 的可用矩形反推 darkArea：
 *   darkArea_b = binArea - availableArea_b
 * adaptec1 的 rows 恰好铺满 core，因此 dark 为 0；
 * adaptec4 有少量空隙，总计 882432。
 */
void accumulateDarkDensity(const PlaceData &db, BinGrid &grid);

/** 求和工具，测试与自检用。 */
double sumVector(const vector<double> &v);

} // namespace PLACEMENT

#endif
