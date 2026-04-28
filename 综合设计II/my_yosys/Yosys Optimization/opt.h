
#pragma once
#include "../Netlist Plotter/net.h"
#include <vector>
#include <memory>

// 优化基类
class NetlistOptimizer {
public:
    virtual ~NetlistOptimizer() = default;
    virtual void optimize(RTLIL::Design& design) = 0;
    virtual const char* name() const = 0;
};

// 优化器管理器
class NetlistOptimizerManager {
public:
    void registerOptimizer(std::unique_ptr<NetlistOptimizer> opt);
    void runAll(RTLIL::Design& design);
private:
    std::vector<std::unique_ptr<NetlistOptimizer>> optimizers;
};

// 共享子表达式消除优化器
class CommonSubexpressionElimination : public NetlistOptimizer {
public:
    void optimize(RTLIL::Design& design) override;
    const char* name() const override { return "CommonSubexpressionElimination"; }
};

// 死代码消除优化器
class DeadCodeElimination : public NetlistOptimizer {
public:
    void optimize(RTLIL::Design& design) override;
    const char* name() const override { return "DeadCodeElimination"; }
};
