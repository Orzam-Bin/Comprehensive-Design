#pragma once
#include "../Netlist Plotter/net.h"
#include <vector>
#include <memory>
#include <string>

// 优化基类
class NetlistOptimizer
{
public:
    virtual ~NetlistOptimizer() = default;
    virtual void optimize(RTLIL::Design &design) = 0;
    virtual const char *name() const = 0;
};

// 优化器管理器（支持静态注册）
class NetlistOptimizerManager
{
public:
    static NetlistOptimizerManager &instance();
    void registerOptimizer(std::unique_ptr<NetlistOptimizer> opt);
    void runAll(RTLIL::Design &design);

    // 新增：按名字运行单个优化器（成功返回 true；未找到返回 false）
    bool runByName(RTLIL::Design &design, const std::string &optName) const;

    // 新增：返回已注册优化器名称列表
    std::vector<std::string> listOptimizerNames() const;

private:
    NetlistOptimizerManager() = default;
    std::vector<std::unique_ptr<NetlistOptimizer>> optimizers;
};

// 共享子表达式消除优化器
class CommonSubexpressionElimination : public NetlistOptimizer
{
public:
    void optimize(RTLIL::Design &design) override;
    const char *name() const override { return "CommonSubexpressionElimination"; }
};

// 常量传播优化器
class ConstantPropagation : public NetlistOptimizer
{
public:
    void optimize(RTLIL::Design &design) override;
    const char *name() const override { return "ConstantPropagation"; }
};

// 死代码消除优化器
class DeadCodeElimination : public NetlistOptimizer
{
public:
    void optimize(RTLIL::Design &design) override;
    const char *name() const override { return "DeadCodeElimination"; }
};

// 代数简化优化器
class AlgebraicSimplification : public NetlistOptimizer
{
public:
    void optimize(RTLIL::Design &design) override;
    const char *name() const override { return "AlgebraicSimplification"; }
};

// 常量折叠优化器
class ConstantFolding : public NetlistOptimizer
{
public:
    void optimize(RTLIL::Design &design) override;
    const char *name() const override { return "ConstantFolding"; }
};

// MUX树优化器
class MuxTreeOptimization : public NetlistOptimizer
{
public:
    void optimize(RTLIL::Design &design) override;
    const char *name() const override { return "MuxTreeOptimization"; }
};

// 模式匹配优化器
class PatternMatching : public NetlistOptimizer
{
public:
    void optimize(RTLIL::Design &design) override;
    const char *name() const override { return "PatternMatching"; }
};
