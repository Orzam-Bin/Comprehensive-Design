#ifndef DENSITY_GRAD_H
#define DENSITY_GRAD_H

#include "density.h"
#include "dct.h"

namespace PLACEMENT
{

// ===========================================================================
// 任务5：ePlace 静电密度模型
//
//   ρ_b      = (nodeArea + fillerArea + terminalArea + darkArea) / binArea
//   -∇²φ     = ρ            （Neumann 边界，DCT 求解）
//   E        = -∇φ
//   ∂D/∂x_i  = q_i · ∇φ(x_i)   （正电荷互相排斥；NAG 里做梯度下降）
//
// 求解时把 ρ 的零频分量置零（Neumann 问题的可解性条件），
// 因此实际满足的是 -∇²φ = ρ - mean(ρ)。常数项不影响电场。
// ===========================================================================

/** 组装总密度场 ρ（面积/Bin 面积），包含终端与 dark。 */
void buildDensityField(const BinGrid &grid,
                       const vector<double> &nodeArea,
                       const vector<double> &fillerArea,
                       vector<double> &rho);

/**
 * 容量超额密度场（ePlace 密度模型在本仓库数据上的变体）：
 *
 *   capacity_b = max(0, targetDensity*binArea - terminalArea_b - darkArea_b)
 *   ρ_b        = (nodeArea_b + fillerArea_b - capacity_b) / binArea
 *
 * 总密度模型里固定终端的密度会主导电势，可移动单元主要被推离终端，
 * 而不是在剩余容量里铺开。用「负载 − 可用容量」这一有符号的密度，
 * 过载 Bin 为正电荷、空闲 Bin 为负电荷，梯度会直接把单元从过载区
 * 推向空闲区，和 τ 的定义一致。
 *
 * 当 filler 总面积 = Σ capacity 时，ρ 的总和约为 0。
 */
void buildOverflowDensityField(const BinGrid &grid,
                               const vector<double> &nodeArea,
                               const vector<double> &fillerArea,
                               double targetDensity,
                               vector<double> &rho);

/**
 * 用 DCT 解 -∇²φ = ρ（零频置零）。
 * 特征值：λ_{kx,ky} = (2-2cos(π kx/nx))/binW²
 *                   + (2-2cos(π ky/ny))/binH²
 */
void solvePoisson(const BinGrid &grid,
                  const vector<double> &rho,
                  Dct2D &dct,
                  vector<double> &phi);

/** 由 φ 用中心差分（边界单侧差分）求梯度场 ∇φ。 */
void computeField(const BinGrid &grid,
                  const vector<double> &phi,
                  vector<double> &fieldX,
                  vector<double> &fieldY);

/** 在 Bin 中心网格上双线性采样一个标量场；越界时夹到边界。 */
double sampleBilinear(const BinGrid &grid,
                      const vector<double> &field,
                      double x, double y);

/**
 * 密度梯度：对每个粒子 gx = area * (∇φ)_x，gy = area * (∇φ)_y。
 * 注意这是能量对位置的梯度；NAG 更新时用减号。
 */
void computeDensityGradient(const BinGrid &grid,
                            const vector<double> &fieldX,
                            const vector<double> &fieldY,
                            const vector<POS_2D> &centers,
                            const vector<double> &areas,
                            vector<double> &gx,
                            vector<double> &gy);

/**
 * 离散能量 D 的**精确**梯度（不经过双线性插值）：
 *
 *   D = 1/2 Σ_b area_b φ_b
 *   gx_i = Σ_b (∂area_b/∂cx_i) φ_b
 *
 * 对矩形粒子，∂area_b/∂cx 只在矩形的左/右边缘落在该 Bin 内时取 ∓1，
 * 其余情况为 0。它和连续场梯度 q·∇φ 在网格加密时一致，但在有限 Bin
 * 下与有限差分严格对齐，因此优化器用这个版本更稳。
 */
void computeDensityGradientExact(const BinGrid &grid,
                                 const vector<double> &phi,
                                 const vector<POS_2D> &centers,
                                 const vector<double> &widths,
                                 const vector<double> &heights,
                                 vector<double> &gx,
                                 vector<double> &gy);

/** 静电能量 D = 0.5 * Σ ρ_b φ_b * binArea，供线搜索/日志使用。 */
double densityEnergy(const BinGrid &grid,
                     const vector<double> &rho,
                     const vector<double> &phi);

} // namespace PLACEMENT

#endif
