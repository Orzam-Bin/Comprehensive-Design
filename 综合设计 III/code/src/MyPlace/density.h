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

// ---------------------------------------------------------------------------
// 可移动单元 / filler 的逐 Bin 面积
// ---------------------------------------------------------------------------
/**
 * 把一批「中心 + 宽高」的粒子面积累加到 out（先清零）。
 * centers/widths/heights 长度必须一致。
 */
void accumulateParticles(const vector<POS_2D> &centers,
                         const vector<double> &widths,
                         const vector<double> &heights,
                         const BinGrid &grid,
                         vector<double> &out);

// ---------------------------------------------------------------------------
// Filler 初始化
// ---------------------------------------------------------------------------
/**
 * 虚拟 filler：只参与密度场，不写回 PlaceData::Nodes，也不出现在输出 .pl。
 *
 * 面积：
 *   fillerTotal = max(0, targetDensity*coreArea - movableArea - fixedAreaInCore)
 * 单个 filler 的基准面积取「中间 80% 可移动单元面积」的均值；
 * filler 高度取可移动单元高度的中位数（标准单元通常同为 12）。
 *
 * 位置：优先按每个 Bin 的剩余容量（target*binArea - terminal - dark - node）
 * 加权抽样，把 filler 放到还有空间的地方；若总剩余容量 <= 0，
 * 退回均匀抖动网格。两种方式都用固定种子，保证可复现。
 *
 * @param nodeArea 当前可移动单元的逐 Bin 面积，用于估计剩余容量
 */
void initFillers(const PlaceData &db,
                 const BinGrid &grid,
                 const vector<double> &nodeArea,
                 double targetDensity,
                 unsigned seed,
                 vector<POS_2D> &fillerCenter,
                 vector<double> &fillerWidth,
                 vector<double> &fillerHeight,
                 vector<double> &fillerArea);

// ---------------------------------------------------------------------------
// 密度溢出率 τ
// ---------------------------------------------------------------------------
/**
 * 采用「固定占用从容量中扣除」的口径（见任务5 开发步骤 §3.3）：
 *   capacity_b = max(0, target*binArea - terminalArea_b - darkArea_b)
 *   overflow_b = max(0, nodeArea_b + fillerArea_b - capacity_b)
 *   τ          = Σ overflow_b / (Σ nodeArea_b + Σ fillerArea_b)
 *
 * 这样固定终端占满的 Bin 不会让 τ 永久停在 1。
 */
double computeOverflowRatio(const BinGrid &grid,
                            const vector<double> &nodeArea,
                            const vector<double> &fillerArea,
                            double targetDensity);

} // namespace PLACEMENT

#endif
