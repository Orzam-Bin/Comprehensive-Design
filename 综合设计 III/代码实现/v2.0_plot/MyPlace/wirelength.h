#ifndef WIRELENGTH_H
#define WIRELENGTH_H

#include "myplace.h"

namespace PLACEMENT
{

// ===========================================================================
// 任务5：log-sum-exp（LSE）平滑线长
//
// 对单个网络的 x 方向：
//   max_x ≈ maxX + γ ln Σ exp((x_i - maxX)/γ)
//   min_x = -max(-x) ≈ -maxNeg - γ ln Σ exp((-x_i - maxNeg)/γ)
//   WL_x  = max_x - min_x
//
// y 方向同理。γ → 0 时退化为精确 HPWL；γ 越大越平滑但越偏离真实线长。
// 梯度：
//   ∂WL_x/∂x_i = softmax(x_i/γ) - softmax(-x_i/γ)
// ===========================================================================

/** 单个网络的 LSE 平滑 HPWL。 */
double lseNetHPWL(const Net *net, double gamma);

/** 全设计 LSE 平滑 HPWL（用于日志/线搜索，不用于最终指标）。 */
double lseTotalHPWL(const PlaceData &db, double gamma);

/**
 * 线长梯度，写回每个可移动单元的 (gx, gy)。
 *
 * @param cellCenters 长度为 db.Nodes.size()，与 db.Nodes 一一对应；
 *                    固定终端仍用 Module::center。
 * @param gamma       平滑参数，必须 > 0。
 */
void lseWirelengthGradient(const PlaceData &db,
                           const vector<POS_2D> &cellCenters,
                           double gamma,
                           vector<double> &gx,
                           vector<double> &gy);

} // namespace PLACEMENT

#endif
