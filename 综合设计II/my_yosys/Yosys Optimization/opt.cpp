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
    static bool isOutputPortName(const std::string& p)
    {
        return p == "Y" || p == "Q" || p == "lhs";
    }

    // 从 cell 中取第一个输出信号（Y/Q/lhs），若无返回空字符串
    static std::string getCellOutputSignal(const RTLIL::Cell& cell)
    {
        for (const auto& conn : cell.connections)
        {
            if (isOutputPortName(conn.first))
                return conn.second;
        }
        return "";
    }

    static bool isInternalTempWire(const std::string& s)
    {
        return s.size() >= 4 && s.find("tmp_") != std::string::npos;
    }

    // 生成 cell 的规范化签名（用于比较是否为相同逻辑）
    // 签名包含 type、parameters（按 key 排序）、以及输入端口的信号。
    // 对于常见的交换律 gate（and/or/xor/add/mul），输入信号按值排序以实现无序匹配。
    static std::string makeCellSignature(const RTLIL::Cell& cell)
    {
        std::ostringstream ss;
        ss << "T:" << cell.type << "|";

        // parameters: 按 key 排序拼接
        if (!cell.parameters.empty())
        {
            std::vector<std::pair<std::string, std::string>> params(cell.parameters.begin(), cell.parameters.end());
            std::sort(params.begin(), params.end(), [](const auto& a, const auto& b)
                { return a.first < b.first; });
            ss << "P{";
            for (const auto& p : params)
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
        for (const auto& conn : cell.connections)
        {
            if (isOutputPortName(conn.first))
                continue;
            inputs.emplace_back(conn.first, conn.second);
        }

        // 对于 commutative 类型，将仅按信号值进行排序（忽略端口名顺序）
        static const std::unordered_set<std::string> commutative = {
            "$and", "$or", "$xor", "$add", "$mul", "$eq", "$ne",
            "$gt", "$lt", "$ge", "$le", "$sub", "$div", "$shl", "$shr" };

        if (commutative.find(cell.type) != commutative.end())
        {
            std::vector<std::string> sigs;
            for (auto& p : inputs)
                sigs.push_back(p.second);
            std::sort(sigs.begin(), sigs.end());
            ss << "I[";
            for (auto& s : sigs)
                ss << s << ",";
            ss << "]";
        }
        else
        {
            // 非交换律操作按端口名+信号顺序拼接（保持可区分性）
            std::sort(inputs.begin(), inputs.end(), [](const auto& a, const auto& b)
                { return a.first < b.first; });
            ss << "I{";
            for (auto& p : inputs)
                ss << p.first << "=" << p.second << ",";
            ss << "}";
        }

        return ss.str();
    }

} // namespace

void NetlistOptimizerManager::registerOptimizer(std::unique_ptr<NetlistOptimizer> opt)
{
    optimizers.push_back(std::move(opt));
}

void NetlistOptimizerManager::runAll(RTLIL::Design& design)
{
    for (auto& opt : optimizers)
    {
        opt->optimize(design);
    }
}

void CommonSubexpressionElimination::optimize(RTLIL::Design& design)
{
    // 对每个模块单独处理
    for (auto& module : design.modules)
    {
        // signature -> index of representative cell
        std::unordered_map<std::string, size_t> sigToIdx;

        // 为便于替换信号，逐个遍历 cell（使用索引以便删除）
        for (size_t i = 0; i < module.cells.size(); ++i)
        {
            const RTLIL::Cell& cell = module.cells[i];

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
            const RTLIL::Cell& repCell = module.cells[repIdx];
            std::string repOut = getCellOutputSignal(repCell);
            if (repOut.empty())
            {
                // 保险检查：若代表单元无输出则跳过
                continue;
            }

            // 替换模块中所有 cells 的连接引用
            for (auto& otherCell : module.cells)
            {
                for (auto& conn : otherCell.connections)
                {
                    if (conn.second == outSig)
                        conn.second = repOut;
                }
            }

            // 在模块 wires 中移除该被替换的输出信号（若存在）
            module.wires.erase(
                std::remove_if(module.wires.begin(), module.wires.end(),
                    [&](const RTLIL::Wire& w)
                    { return w.name == outSig; }),
                module.wires.end());

            // 删除当前重复单元（注意：删除后索引变化）
            module.cells.erase(module.cells.begin() + i);
            --i;

            for (auto& entry : sigToIdx)
            {
                if (entry.second > i)
                    --entry.second;
            }
        }
    }
}

void DeadCodeElimination::optimize(RTLIL::Design& design)
{
    for (auto& module : design.modules)
    {
        // outSig -> driver cell index（只记录一个；你的前端也基本是单驱动）
        std::unordered_map<std::string, size_t> driverOf;
        driverOf.reserve(module.cells.size());

        for (size_t i = 0; i < module.cells.size(); ++i)
        {
            std::string out = getCellOutputSignal(module.cells[i]);
            if (!out.empty())
                driverOf[out] = i;
        }

        // 1) 根集合：所有非 tmp_ 的 wire 先视作“需要”
        std::unordered_set<std::string> neededSignals;
        neededSignals.reserve(module.wires.size() * 2);

        for (const auto& w : module.wires)
        {
            if (!isInternalTempWire(w.name))
                neededSignals.insert(w.name);
        }

        // 2) 反向追溯：从 neededSignals 找驱动 cell，把其输入也加入 neededSignals
        bool changed = true;
        while (changed)
        {
            changed = false;

            // 遍历一份快照，避免迭代时集合扩容导致问题
            std::vector<std::string> snapshot;
            snapshot.reserve(neededSignals.size());
            for (const auto& s : neededSignals)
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

                    if (neededSignals.insert(conn.second).second)
                        changed = true;
                }
            }
        }

        // 3) 删除无用 cell：其输出信号不在 neededSignals 中
        module.cells.erase(
            std::remove_if(module.cells.begin(), module.cells.end(),
                [&](const RTLIL::Cell& cell)
                {
                    std::string out = getCellOutputSignal(cell);
                    if (out.empty())
                        return false; // 没有输出端口的单元暂不删（保守）
                    return neededSignals.find(out) == neededSignals.end();
                }),
            module.cells.end());

        // 4) 删除无用 wire：只删除 tmp_ 且不在 neededSignals 中的线
        module.wires.erase(
            std::remove_if(module.wires.begin(), module.wires.end(),
                [&](const RTLIL::Wire& w)
                {
                    if (!isInternalTempWire(w.name))
                        return false;
                    return neededSignals.find(w.name) == neededSignals.end();
                }),
            module.wires.end());
    }
}