#ifndef EPLACE_H
#define EPLACE_H

#include "myplace.h"

// ===========================================================================
// 任务5：ePlace 全局布局
//
// 这一层只做「在任务4 初始布局上迭代地改 Module::coor/center」，
// 不碰 PlaceData/ 解析层。所有入口都必须在命令行显式指定 --eplace，
// 默认执行路径保持与课堂测试1 逐字节一致。
//
// 坐标约定沿用任务4：
//   Module::coor   = 左下角
//   Module::center = coor + (width/2, height/2)
//   Pin 绝对位置   = center + offset
// ===========================================================================

namespace PLACEMENT
{

struct EplaceOptions
{
    EplaceOptions()
    {
        binsX          = 512;
        binsY          = 512;
        targetDensity  = 0.8;
        maxIterations  = 500;
        tauMin         = 0.1;
        momentum       = 0.9;
        gammaScale     = 0.1;      // γ = gammaScale * min(binW, binH)
        stepFraction   = 0.5;      // 每轮最大位移 = stepFraction * min(binW, binH)
        lambdaOverride = 0.0;      // >0 时固定 λ，不做动态更新（实验/调试用）
        trace          = false;
        seed           = 20260923u;
    }

    int    binsX;            // Bin 网格列数
    int    binsY;            // Bin 网格行数
    double targetDensity;    // 目标密度（容量约束）
    int    maxIterations;    // 最大迭代次数
    double tauMin;           // 密度溢出率停止阈值
    double momentum;         // NAG 动量系数 μ
    double gammaScale;       // LSE 平滑参数相对 Bin 宽度的比例
    double stepFraction;     // 单轮最大位移相对 Bin 宽度的比例
    double lambdaOverride;   // >0：固定密度权重（不做动态更新）
    bool   trace;            // 是否打印每轮 HPWL / τ / λ
    unsigned seed;           // filler 初始位置等随机过程的种子
};

struct EplaceResult
{
    EplaceResult()
    {
        hpwlInitial = hpwlFinal = 0.0;
        tauInitial  = tauFinal  = 0.0;
        iterations  = 0;
        seconds     = 0.0;
        binCount = 0;
        particleCount = 0;
        fillerCount = 0;
        terminalAreaSum = darkAreaSum = 0.0;
        lambdaInitial = 0.0;
        gamma = 0.0;
    }

    double hpwlInitial;
    double hpwlFinal;
    double tauInitial;
    double tauFinal;
    int    iterations;
    double seconds;

    // 初始化阶段的统计量，供 --trace / 实验脚本核对
    int    binCount;
    int    particleCount;
    int    fillerCount;
    double terminalAreaSum;
    double darkAreaSum;
    double lambdaInitial;
    double gamma;

    vector<double> hpwlHistory;    // 每轮 HPWL
    vector<double> tauHistory;     // 每轮 τ
    vector<double> lambdaHistory;  // 每轮 λ
};

/**
 * 全局布局主入口。
 *
 * 调用前 db 中必须已经有一份可用的初始布局（任务4 二次方程结果或读入的 .pl）。
 * 实现分阶段接入：当前 commit 只是骨架，位置保持不变；
 * 后续 commit 依次加入 Bin/密度、梯度、NAG 主循环。
 */
void eplace(PlaceData &db, const EplaceOptions &opt, EplaceResult &res);

} // namespace PLACEMENT

#endif
