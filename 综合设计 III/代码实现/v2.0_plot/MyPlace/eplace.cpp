#include "eplace.h"
#include "density.h"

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

    if (opt.trace)
    {
        cout << "bin_count: " << res.binCount << endl;
        cout << "bin_size: " << grid.binW << " x " << grid.binH << endl;
        cout << "terminal_area_sum: " << res.terminalAreaSum
             << " (fixedAreaInCore=" << db.fixedAreaInCore << ")" << endl;
        cout << "dark_area_sum: " << res.darkAreaSum << endl;
    }

    // 骨架阶段：位置不动，只记录初始/最终线长。
    res.hpwlFinal   = res.hpwlInitial;
    res.tauInitial  = 0.0;
    res.tauFinal    = 0.0;
    res.iterations  = 0;
}

} // namespace PLACEMENT
