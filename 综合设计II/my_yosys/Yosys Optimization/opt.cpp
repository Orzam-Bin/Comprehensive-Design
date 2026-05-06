#include "opt.h"
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

namespace
{

    // 判定哪些端口名为输出端口（与 NetPlotter 保持一致）
    static bool isOutputPortName(const std::string &p)
    {
        return p == "Y" || p == "Q" || p == "lhs";
    }

    // 从 cell 中取第一个输出信号（Y/Q/lhs），若无返回空字符串
    static std::string getCellOutputSignal(const RTLIL::Cell &cell)
    {
        for (const auto &conn : cell.connections)
        {
            if (isOutputPortName(conn.first))
                return conn.second;
        }
        return "";
    }

    // 生成 cell 的规范化签名（用于比较是否为相同逻辑）
    // 签名包含 type、parameters（按 key 排序）、以及输入端口的信号。
    // 对于常见的交换律 gate（and/or/xor/add/mul），输入信号按值排序以实现无序匹配。
    static std::string makeCellSignature(const RTLIL::Cell &cell)
    {
        std::ostringstream ss;
        ss << "T:" << cell.type << "|";

        // parameters: 按 key 排序拼接
        if (!cell.parameters.empty())
        {
            std::vector<std::pair<std::string, std::string>> params(cell.parameters.begin(), cell.parameters.end());
            std::sort(params.begin(), params.end(), [](const auto &a, const auto &b)
                      { return a.first < b.first; });
            ss << "P{";
            for (const auto &p : params)
            {
                ss << p.first << "=" << p.second << ",";
            }
            ss << "}|";
        }
        else
        {
            ss << "P{}|";
        }

        // 收集输入端口信号（排除输出端口）
        std::vector<std::pair<std::string, std::string>> inputs;
        for (const auto &conn : cell.connections)
        {
            if (isOutputPortName(conn.first))
                continue;
            inputs.emplace_back(conn.first, conn.second);
        }

        // 对于 commutative 类型，将仅按信号值进行排序（忽略端口名顺序）
        static const std::unordered_set<std::string> commutative = {
            "$and", "$or", "$xor", "$add", "$mul", "$eq", "$ne",
            "$gt", "$lt", "$ge", "$le", "$sub", "$div", "$shl", "$shr"};

        if (commutative.find(cell.type) != commutative.end())
        {
            std::vector<std::string> sigs;
            for (auto &p : inputs)
                sigs.push_back(p.second);
            std::sort(sigs.begin(), sigs.end());
            ss << "I[";
            for (auto &s : sigs)
                ss << s << ",";
            ss << "]";
        }
        else
        {
            // 非交换律操作按端口名+信号顺序拼接（保持可区分性）
            std::sort(inputs.begin(), inputs.end(), [](const auto &a, const auto &b)
                      { return a.first < b.first; });
            ss << "I{";
            for (auto &p : inputs)
                ss << p.first << "=" << p.second << ",";
            ss << "}";
        }

        return ss.str();
    }

} // namespace

NetlistOptimizerManager &NetlistOptimizerManager::instance()
{
    static NetlistOptimizerManager mgr;
    return mgr;
}

void NetlistOptimizerManager::registerOptimizer(std::unique_ptr<NetlistOptimizer> opt)
{
    optimizers.push_back(std::move(opt));
}

void NetlistOptimizerManager::runAll(RTLIL::Design &design)
{
    for (auto &opt : optimizers)
    {
        opt->optimize(design);
    }
}

// 静态注册所有优化器
namespace
{
    struct OptimizerRegistrar
    {
        OptimizerRegistrar()
        {
            NetlistOptimizerManager::instance().registerOptimizer(std::make_unique<ConstantPropagation>());
            NetlistOptimizerManager::instance().registerOptimizer(std::make_unique<AlgebraicSimplification>());
            NetlistOptimizerManager::instance().registerOptimizer(std::make_unique<DeadCodeElimination>());
            NetlistOptimizerManager::instance().registerOptimizer(std::make_unique<CommonSubexpressionElimination>());
        }
    } registrar;
}

void CommonSubexpressionElimination::optimize(RTLIL::Design &design)
{
    // 对每个模块单独处理
    for (auto &module : design.modules)
    {
        // signature -> index of representative cell
        std::unordered_map<std::string, size_t> sigToIdx;

        // 为便于替换信号，逐个遍历 cell（使用索引以便删除）
        for (size_t i = 0; i < module.cells.size(); ++i)
        {
            const RTLIL::Cell &cell = module.cells[i];

            // 跳过无法安全消除的单元：没有输出端口则不处理
            std::string outSig = getCellOutputSignal(cell);
            if (outSig.empty())
                continue;

            // 计算签名
            std::string sig = makeCellSignature(cell);

            auto it = sigToIdx.find(sig);
            if (it == sigToIdx.end())
            {
                // 首次见到，登记为代表
                sigToIdx[sig] = i;
                continue;
            }

            // 找到重复的子表达式：使用代表单元的输出替换当前单元输出的所有引用
            size_t repIdx = it->second;
            const RTLIL::Cell &repCell = module.cells[repIdx];
            std::string repOut = getCellOutputSignal(repCell);
            if (repOut.empty())
            {
                // 保险检查：若代表单元无输出则跳过
                continue;
            }

            // 替换模块中所有 cells 的连接引用
            for (auto &otherCell : module.cells)
            {
                for (auto &conn : otherCell.connections)
                {
                    if (conn.second == outSig)
                        conn.second = repOut;
                }
            }

            // 在模块 wires 中移除该被替换的输出信号（若存在）
            module.wires.erase(
                std::remove_if(module.wires.begin(), module.wires.end(),
                               [&](const RTLIL::Wire &w)
                               { return w.name == outSig; }),
                module.wires.end());

            // 删除当前重复单元（注意：删除后索引变化）
            module.cells.erase(module.cells.begin() + i);
            // 因为当前索引处已删除，下次迭代需要停在同一 i（新的元素已移到此处）
            --i;

            // 注意：代表单元索引可能因为前面的删除而受到影响，需要更新 map 中所有索引
            // 仅在删除发生时更新 sigToIdx 中大于 i 的索引值
            for (auto &entry : sigToIdx)
            {
                if (entry.second > i)
                    --entry.second;
            }
        }
    }
}

// ==================== 常量传播 (Constant Propagation) ====================
// 思路：
// 1. 识别输入端口上的常量值（0/1）
// 2. 将常量沿着网表传播，替换使用该信号的 cell 输入
// 3. 简化被常量驱动的 cell
// 例如：A=1, B=0, Y = A & B -> Y = 1 & 0 -> Y = 0

void ConstantPropagation::optimize(RTLIL::Design &design)
{
    // TODO: 实现常量传播算法
    // 提示：
    // 1. 遍历所有模块
    // 2. 识别输入端口上的常量信号（检查是否为 0 或 1）
    // 3. 使用 map<string, int> 保存已知常量 signal -> value
    // 4. 遍历所有 cell，根据已知常量简化输出
    // 5. 如果 cell 输出变成常量，继续传播
    // 注意：需要处理循环迭代直到没有新的常量产生
}

// ==================== 死代码消除 (Dead Code Elimination) ====================
// 思路：
// 1. 找出所有被使用的 wire（作为 cell 的输入或模块输出）
// 2. 移除没有被使用的 cell 和 wire
// 3. 迭代进行直到没有变化

void DeadCodeElimination::optimize(RTLIL::Design& design)
{
    auto isOutputPortName = [](const std::string& p)
        {
            return p == "Y" || p == "Q" || p == "lhs";
        };

    auto getCellOutputSignal = [&](const RTLIL::Cell& cell) -> std::string
        {
            for (const auto& conn : cell.connections)
            {
                if (isOutputPortName(conn.first))
                    return conn.second;
            }
            return "";
        };

    auto isInternalTempWire = [](const std::string& s)
        {
            return s.size() >= 4 && s.find("tmp_") != std::string::npos;
        };

    for (auto& module : design.modules)
    {
        // 6) 迭代直到没有变化
        bool changedAny = true;
        while (changedAny)
        {
            changedAny = false;

            // 2) 第一步：收集被使用信号（根集合：所有非 tmp_ 的 wire）
            std::unordered_map<std::string, size_t> driverOf;
            driverOf.reserve(module.cells.size());

            for (size_t i = 0; i < module.cells.size(); ++i)
            {
                std::string out = getCellOutputSignal(module.cells[i]);
                if (!out.empty())
                    driverOf[out] = i;
            }

            std::unordered_set<std::string> usedSignals;
            usedSignals.reserve(module.wires.size() * 2);

            for (const auto& w : module.wires)
            {
                if (!isInternalTempWire(w.name))
                    usedSignals.insert(w.name);
            }

            // 2) 递归扩展：从 usedSignals回溯驱动，标记其输入为 used
            bool grew = true;
            while (grew)
            {
                grew = false;

                std::vector<std::string> snapshot;
                snapshot.reserve(usedSignals.size());
                for (const auto& s : usedSignals)
                    snapshot.push_back(s);

                for (const auto& sig : snapshot)
                {
                    auto itDrv = driverOf.find(sig);
                    if (itDrv == driverOf.end())
                        continue;

                    const RTLIL::Cell& cell = module.cells[itDrv->second];
                    for (const auto& conn : cell.connections)
                    {
                        if (isOutputPortName(conn.first))
                            continue;
                        if (conn.second.empty())
                            continue;

                        if (usedSignals.insert(conn.second).second)
                            grew = true;
                    }
                }
            }

            // 3) 第二步：标记并删除未使用 cell（输出不在 usedSignals）
            size_t beforeCells = module.cells.size();
            module.cells.erase(
                std::remove_if(module.cells.begin(), module.cells.end(),
                    [&](const RTLIL::Cell& cell)
                    {
                        std::string out = getCellOutputSignal(cell);
                        if (out.empty())
                            return false; // 保守：无输出不删
                        return usedSignals.find(out) == usedSignals.end();
                    }),
                module.cells.end());
            if (module.cells.size() != beforeCells)
                changedAny = true;

            // 5) 第四步：删除无用 wire（仅删除 tmp_ 且不在 usedSignals）
            size_t beforeWires = module.wires.size();
            module.wires.erase(
                std::remove_if(module.wires.begin(), module.wires.end(),
                    [&](const RTLIL::Wire& w)
                    {
                        if (!isInternalTempWire(w.name))
                            return false;
                        return usedSignals.find(w.name) == usedSignals.end();
                    }),
                module.wires.end());
            if (module.wires.size() != beforeWires)
                changedAny = true;
        }
    }
}

// ==================== 代数简化 (Algebraic Simplification) ====================
// 思路：
// 应用布尔代数恒等式简化逻辑表达式
// 例如：
//   a & 1 = a        a | 0 = a
//   a & 0 = 0        a | 1 = 1
//   a & a = a        a | a = a
//   a & ~a = 0       a | ~a = 1
//   ~(~a) = a
//   a ^ a = 0        a ^ 0 = a

void AlgebraicSimplification::optimize(RTLIL::Design &design)
{
    // TODO: 实现代数简化算法
    // 提示：
    // 1. 遍历所有模块中的所有 cell
    // 2. 检查每个 cell 的输入：
    //    - 如果输入是常量 0/1，应用相应的简化规则
    //    - 如果两个输入相同 (a & a, a | a)，简化
    //    - 如果两个输入互反 (a & ~a, a | ~a)，简化
    // 3. 对于 NOT 门，检查输入是否本身是 NOT 的结果
    // 4. 如果简化后输出是常量，替换为常量 cell
    // 5. 使用辅助函数 isConstant(), getConstantValue() 判断和获取常量
}