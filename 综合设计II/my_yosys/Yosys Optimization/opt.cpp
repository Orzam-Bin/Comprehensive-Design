#include "opt.h"

void NetlistOptimizerManager::registerOptimizer(std::unique_ptr<NetlistOptimizer> opt) {
    optimizers.push_back(std::move(opt));
}

void NetlistOptimizerManager::runAll(RTLIL::Design& design) {
    for (auto& opt : optimizers) {
        opt->optimize(design);
    }
}

void CommonSubexpressionElimination::optimize(RTLIL::Design& design) {
    // TODO: 实现共享子表达式消除优化
}
