#include "eplace.h"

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
    // 骨架阶段：位置不动，只记录初始/最终线长。
    // opt 暂时不用，但保留参数签名，后续阶段不需要改调用方。
    (void)opt;

    res.hpwlInitial = calcTotalHPWL(db);
    res.hpwlFinal   = res.hpwlInitial;
    res.tauInitial  = 0.0;
    res.tauFinal    = 0.0;
    res.iterations  = 0;
}

} // namespace PLACEMENT
