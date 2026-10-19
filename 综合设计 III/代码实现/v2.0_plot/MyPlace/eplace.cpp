#include "eplace.h"
#include "density.h"
#include "density_grad.h"
#include "dct.h"

#include <iostream>

// ===========================================================================
// 任务5 阶段 #3：ePlace 骨架
//
// 这个 commit 只建立接口与调用链，不改变任何单元位置。这样做的目的：
//   1. 先把 CLI / 初值装载 / 结果字段 / 回归检查接好；
//   2. 后续每个模块（Bin、DCT、梯度、NAG）都能独立接入并单独验证；
//   3. 即使某个模块还没实现，`--eplace` 也只是一次无害的空跑，
//      默认路径和课堂测试完全不受影响。
//
// 真正的优化循环在 #9 接入。当前 iterations 恒为 0。
// ===========================================================================

namespace PLACEMENT
{

void eplace(PlaceData &db, const EplaceOptions &opt, EplaceResult &res)
{
    res.hpwlInitial = calcTotalHPWL(db);

    // ---- 阶段 #4：建立 Bin 网格与固定密度 ----
    // 这一步只做几何统计，不移动单元。终端/dark 只在初始化时算一次。
    BinGrid grid;
    buildBinGrid(db, opt.binsX, opt.binsY, grid);
    accumulateTerminalDensity(db, grid);
    accumulateDarkDensity(db, grid);

    res.binCount        = (int)grid.binCount();
    res.terminalAreaSum = sumVector(grid.terminalArea);
    res.darkAreaSum     = sumVector(grid.darkArea);

    // ---- 阶段 #5：filler 初始化与密度溢出率 τ ----
    // 可移动单元面积按当前布局累加；filler 只存在于任务5 内部的数组中，
    // 不进入 PlaceData::Nodes，也不影响 HPWL / .pl 输出。
    vector<POS_2D> cellCenter;
    vector<double> cellWidth, cellHeight;
    cellCenter.reserve(db.Nodes.size());
    cellWidth.reserve(db.Nodes.size());
    cellHeight.reserve(db.Nodes.size());
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (!m) continue;
        cellCenter.push_back(m->center);
        cellWidth.push_back((double)m->width);
        cellHeight.push_back((double)m->height);
    }

    vector<double> nodeArea;
    accumulateParticles(cellCenter, cellWidth, cellHeight, grid, nodeArea);

    vector<POS_2D> fillerCenter;
    vector<double> fillerWidth, fillerHeight, fillerArea;
    initFillers(db, grid, nodeArea, opt.targetDensity, opt.seed,
                fillerCenter, fillerWidth, fillerHeight, fillerArea);

    vector<double> fillerBinArea;
    accumulateParticles(fillerCenter, fillerWidth, fillerHeight,
                        grid, fillerBinArea);

    res.fillerCount   = (int)fillerCenter.size();
    res.particleCount = (int)(cellCenter.size() + fillerCenter.size());
    res.tauInitial    = computeOverflowRatio(grid, nodeArea, fillerBinArea,
                                             opt.targetDensity);
    res.tauFinal      = res.tauInitial;

    if (opt.trace)
    {
        cout << "bin_count: " << res.binCount << endl;
        cout << "bin_size: " << grid.binW << " x " << grid.binH << endl;
        cout << "terminal_area_sum: " << res.terminalAreaSum
             << " (fixedAreaInCore=" << db.fixedAreaInCore << ")" << endl;
        cout << "dark_area_sum: " << res.darkAreaSum << endl;
        cout << "node_area_sum: " << sumVector(nodeArea) << endl;
        cout << "filler_count: " << res.fillerCount << endl;
        cout << "filler_area_sum: " << sumVector(fillerBinArea) << endl;
        cout << "particle_count: " << res.particleCount << endl;
        cout << "tau_initial: " << res.tauInitial << endl;

        // 阶段 #7：在真实数据上走一遍密度场 → DCT → 电势 → 电场。
        // 这一步只做数值自检，不移动单元。
        Dct2D dct(grid.nx, grid.ny);
        vector<double> rho, phi, fieldX, fieldY;
        buildDensityField(grid, nodeArea, fillerBinArea, rho);
        solvePoisson(grid, rho, dct, phi);
        computeField(grid, phi, fieldX, fieldY);

        double maxAbsField = 0.0;
        for (size_t b = 0; b < fieldX.size(); ++b)
        {
            maxAbsField = max(maxAbsField, fabs(fieldX[b]));
            maxAbsField = max(maxAbsField, fabs(fieldY[b]));
        }
        cout << "rho_sum: " << sumVector(rho) << endl;
        cout << "max_abs_field: " << maxAbsField << endl;
    }

    // 骨架阶段：位置不动，只记录初始/最终线长。
    res.hpwlFinal   = res.hpwlInitial;
    res.iterations  = 0;
}

} // namespace PLACEMENT
