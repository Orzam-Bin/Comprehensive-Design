#include "opt.h"
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>
#include <cctype>
#include <limits>

namespace
{

    // 判定哪些端口名为输出端口（与 NetPlotter 保持一致）
    static bool isOutputPortName(const std::string &p)
    {
        return p == "Y" || p == "Q" || p == "lhs";
    }

    static std::string stripCellTypePrefix(std::string type)
    {
        while (!type.empty() && type.front() == '$')
            type = type.substr(1);
        return type;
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
        std::string normalizedType = stripCellTypePrefix(cell.type);
        ss << "T:" << normalizedType << "|";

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
            "and", "or", "xor", "add", "mul", "eq", "ne"};

        if (commutative.find(normalizedType) != commutative.end())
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

    static std::string toLowerStr(const std::string &s) {
        std::string r = s;
        std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c){ return std::tolower(c); });
        return r;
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

bool NetlistOptimizerManager::runByName(RTLIL::Design &design, const std::string &optName) const
{
    if (optName.empty()) return false;
    std::string nameLower = toLowerStr(optName);
    for (const auto &opt : optimizers)
    {
        std::string oname = opt->name() ? opt->name() : "";
        if (toLowerStr(oname) == nameLower)
        {
            opt->optimize(design);
            return true;
        }
    }
    return false;
}

std::vector<std::string> NetlistOptimizerManager::listOptimizerNames() const
{
    std::vector<std::string> out;
    out.reserve(optimizers.size());
    for (const auto &opt : optimizers)
    {
        std::string oname = opt->name() ? opt->name() : "";
        out.push_back(oname);
    }
    return out;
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
            NetlistOptimizerManager::instance().registerOptimizer(std::make_unique<ConstantFolding>());
            NetlistOptimizerManager::instance().registerOptimizer(std::make_unique<MuxTreeOptimization>());
            NetlistOptimizerManager::instance().registerOptimizer(std::make_unique<PatternMatching>());
            NetlistOptimizerManager::instance().registerOptimizer(std::make_unique<DeadCodeElimination>());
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
    auto isPureDigits = [](const std::string &s) -> bool
    {
        if (s.empty())
            return false;
        for (char c : s)
            if (!std::isdigit(static_cast<unsigned char>(c)))
                return false;
        return true;
    };

    // 解析常量表达（支持纯十进制、宽度标注、二进制与十六进制表示）
    auto parseConstant = [&](const std::string &s, long long &outVal) -> bool
    {
        if (s.empty())
            return false;
        if (isPureDigits(s))
        {
            try
            {
                outVal = std::stoll(s);
                return true;
            }
            catch (...)
            {
                return false;
            }
        }
        size_t q = s.find('\'');
        if (q != std::string::npos && q + 1 < s.size())
        {
            std::string tail = s.substr(q + 1);
            if ((tail[0] == 'b' || tail[0] == 'B') && tail.size() > 1)
            {
                long long acc = 0;
                for (size_t i = 1; i < tail.size(); ++i)
                {
                    char c = tail[i];
                    if (c == '0' || c == '1')
                        acc = (acc << 1) + (c - '0');
                    else
                        return false;
                }
                outVal = acc;
                return true;
            }
            if ((tail[0] == 'h' || tail[0] == 'H') && tail.size() > 1)
            {
                try
                {
                    outVal = std::stoll(tail.substr(1), nullptr, 16);
                    return true;
                }
                catch (...)
                {
                    return false;
                }
            }
            if (isPureDigits(tail))
            {
                try
                {
                    outVal = std::stoll(tail);
                    return true;
                }
                catch (...)
                {
                    return false;
                }
            }
        }
        return false;
    };

    auto formatConst = [](long long v) -> std::string
    { return std::to_string(v); };

    auto isInternalTempWire = [](const std::string &s)
    { return s.size() >= 4 && s.find("tmp_") != std::string::npos; };

    // 对每个模块做完整的常量传播 + 基础代数化简 + 局部死代码消除，直到收敛
    for (auto &module : design.modules)
    {
        bool moduleChanged = true;
        while (moduleChanged)
        {
            moduleChanged = false;

            // 1) 建立常量映射：从已有 assign 常量开始
            std::unordered_map<std::string, long long> constMap;
            for (const auto &cell : module.cells)
            {
                if (cell.type == "assign")
                {
                    auto itL = cell.connections.find("lhs");
                    auto itR = cell.connections.find("rhs");
                    if (itL != cell.connections.end() && itR != cell.connections.end())
                    {
                        long long v = 0;
                        if (parseConstant(itR->second, v))
                        {
                            constMap[itL->second] = v;
                        }
                    }
                }
            }

            bool changed = true;
            while (changed)
            {
                changed = false;

                // 用已知常量替换输入
                for (auto &cell : module.cells)
                {
                    for (auto &conn : cell.connections)
                    {
                        if (isOutputPortName(conn.first))
                            continue;
                        auto it = constMap.find(conn.second);
                        if (it != constMap.end())
                        {
                            conn.second = formatConst(it->second);
                            changed = true;
                        }
                    }
                }

                // 遍历 cells，尝试直接求常量或进行代数化简
                for (size_t ci = 0; ci < module.cells.size(); ++ci)
                {
                    RTLIL::Cell &cell = module.cells[ci];
                    std::string type = stripCellTypePrefix(cell.type);
                    std::string outSig = getCellOutputSignal(cell);
                    if (outSig.empty())
                        continue;
                    if (constMap.find(outSig) != constMap.end())
                        continue;

                    // 收集输入（非输出端口）
                    std::vector<std::pair<std::string, std::string>> inputs;
                    for (const auto &conn : cell.connections)
                    {
                        if (isOutputPortName(conn.first))
                            continue;
                        inputs.emplace_back(conn.first, conn.second);
                    }
                    if (inputs.empty())
                        continue;

                    // 检查是否所有输入为常量
                    std::vector<long long> nums;
                    nums.reserve(inputs.size());
                    bool allConst = true;
                    for (auto &p : inputs)
                    {
                        long long v = 0;
                        if (!parseConstant(p.second, v))
                        {
                            allConst = false;
                            break;
                        }
                        nums.push_back(v);
                    }

                    // 先尝试常量计算
                    bool determined = false;
                    long long value = 0;

                    if (allConst)
                    {
                        if (type == "not")
                        {
                            value = (nums[0] == 0) ? 1 : 0;
                            determined = true;
                        }
                        else if (type == "and")
                        {
                            long long acc = ~0LL;
                            for (auto v : nums)
                                acc &= v;
                            value = acc;
                            determined = true;
                        }
                        else if (type == "or")
                        {
                            long long acc = 0;
                            for (auto v : nums)
                                acc |= v;
                            value = acc;
                            determined = true;
                        }
                        else if (type == "xor")
                        {
                            long long acc = 0;
                            for (auto v : nums)
                                acc ^= v;
                            value = acc;
                            determined = true;
                        }
                        else if (type == "eq" && nums.size() >= 2)
                        {
                            value = (nums[0] == nums[1]) ? 1 : 0;
                            determined = true;
                        }
                        else if (type == "add" || type == "sub" || type == "mul" || type == "div")
                        {
                            long long acc = nums[0];
                            bool safe = true;
                            if (type == "add")
                            {
                                for (size_t k = 1; k < nums.size(); ++k)
                                    acc += nums[k];
                            }
                            else if (type == "sub")
                            {
                                for (size_t k = 1; k < nums.size(); ++k)
                                    acc -= nums[k];
                            }
                            else if (type == "mul")
                            {
                                for (size_t k = 1; k < nums.size(); ++k)
                                    acc *= nums[k];
                            }
                            else
                            { // div
                                for (size_t k = 1; k < nums.size(); ++k)
                                {
                                    if (nums[k] == 0)
                                    {
                                        safe = false;
                                        break;
                                    }
                                    acc /= nums[k];
                                }
                            }
                            if (safe)
                            {
                                value = acc;
                                determined = true;
                            }
                        }
                        else if (type == "shl" && nums.size() >= 2)
                        {
                            long long s = nums[1];
                            if (s >= 0 && s < 63)
                            {
                                value = (nums[0] << s);
                                determined = true;
                            }
                        }
                        else if (type == "assign")
                        {
                            value = nums[0];
                            determined = true;
                        }
                    }

                    if (determined)
                    {
                        constMap[outSig] = value;
                        changed = true;
                        continue;
                    }

                    // 非全部常量时尝试代数恒等化简（针对 0/1 与相同输入）
                    bool simplifiedToAssign = false;
                    std::string assignRhs;

                    // 快速检查 0/1 常量存在性
                    bool foundZero = false, foundOne = false;
                    for (auto &p : inputs)
                    {
                        long long v = 0;
                        if (parseConstant(p.second, v))
                        {
                            if (v == 0)
                                foundZero = true;
                            if (v == 1)
                                foundOne = true;
                        }
                    }

                    if (type == "and")
                    {
                        if (foundZero)
                        {
                            constMap[outSig] = 0;
                            changed = true;
                            continue;
                        }
                        if (foundOne)
                        {
                            // remove 1s: if remaining single -> assign
                            std::vector<std::string> remain;
                            for (auto &p : inputs)
                            {
                                long long v = 0;
                                if (parseConstant(p.second, v) && v == 1)
                                    continue;
                                remain.push_back(p.second);
                            }
                            if (remain.size() == 1)
                            {
                                assignRhs = remain[0];
                                simplifiedToAssign = true;
                            }
                        }
                    }
                    else if (type == "or")
                    {
                        if (foundOne)
                        {
                            constMap[outSig] = 1;
                            changed = true;
                            continue;
                        }
                        if (foundZero)
                        {
                            std::vector<std::string> remain;
                            for (auto &p : inputs)
                            {
                                long long v = 0;
                                if (parseConstant(p.second, v) && v == 0)
                                    continue;
                                remain.push_back(p.second);
                            }
                            if (remain.size() == 1)
                            {
                                assignRhs = remain[0];
                                simplifiedToAssign = true;
                            }
                        }
                    }
                    else if (type == "xor")
                    {
                        // a ^ 0 -> a ; handle simple case
                        if (foundZero)
                        {
                            std::vector<std::string> remain;
                            for (auto &p : inputs)
                            {
                                long long v = 0;
                                if (parseConstant(p.second, v) && v == 0)
                                    continue;
                                remain.push_back(p.second);
                            }
                            if (remain.size() == 1)
                            {
                                assignRhs = remain[0];
                                simplifiedToAssign = true;
                            }
                        }
                    }
                    else if (type == "add")
                    {
                        if (foundZero)
                        {
                            std::vector<std::string> remain;
                            for (auto &p : inputs)
                            {
                                long long v = 0;
                                if (parseConstant(p.second, v) && v == 0)
                                    continue;
                                remain.push_back(p.second);
                            }
                            if (remain.size() == 1)
                            {
                                assignRhs = remain[0];
                                simplifiedToAssign = true;
                            }
                        }
                    }
                    else if (type == "mul")
                    {
                        if (foundZero)
                        {
                            constMap[outSig] = 0;
                            changed = true;
                            continue;
                        }
                        if (foundOne)
                        {
                            std::vector<std::string> remain;
                            for (auto &p : inputs)
                            {
                                long long v = 0;
                                if (parseConstant(p.second, v) && v == 1)
                                    continue;
                                remain.push_back(p.second);
                            }
                            if (remain.size() == 1)
                            {
                                assignRhs = remain[0];
                                simplifiedToAssign = true;
                            }
                        }
                    }

                    if (simplifiedToAssign)
                    {
                        // 替换为 assign cell
                        RTLIL::Cell newCell;
                        newCell.type = "assign";
                        newCell.parameters.clear();
                        newCell.connections.clear();
                        newCell.connections["lhs"] = outSig;
                        newCell.connections["rhs"] = assignRhs;
                        cell = std::move(newCell);
                        // 立即记录如果 rhs 是常量
                        long long cv = 0;
                        if (parseConstant(assignRhs, cv))
                        {
                            constMap[outSig] = cv;
                        }
                        changed = true;
                        continue;
                    }

                } // end for each cell
            } // end while changed

            // 进行局部死代码清理：找出被使用的信号并删除未被使用的 cells/wires
            std::unordered_map<std::string, size_t> driverOf;
            for (size_t i = 0; i < module.cells.size(); ++i)
            {
                std::string out = getCellOutputSignal(module.cells[i]);
                if (!out.empty())
                    driverOf[out] = i;
            }

            std::unordered_set<std::string> usedSignals;
            for (const auto &w : module.wires)
            {
                if (!isInternalTempWire(w.name))
                    usedSignals.insert(w.name);
            }

            bool grew = true;
            while (grew)
            {
                grew = false;
                std::vector<std::string> snapshot(usedSignals.begin(), usedSignals.end());
                for (const auto &sig : snapshot)
                {
                    auto it = driverOf.find(sig);
                    if (it == driverOf.end())
                        continue;
                    const RTLIL::Cell &drv = module.cells[it->second];
                    for (const auto &conn : drv.connections)
                    {
                        if (isOutputPortName(conn.first))
                            continue;
                        if (!conn.second.empty())
                        {
                            if (usedSignals.insert(conn.second).second)
                                grew = true;
                        }
                    }
                }
            }

            size_t beforeCells = module.cells.size();
            module.cells.erase(
                std::remove_if(module.cells.begin(), module.cells.end(),
                               [&](const RTLIL::Cell &c)
                               {
                                   std::string out = getCellOutputSignal(c);
                                   if (out.empty())
                                       return false;
                                   return usedSignals.find(out) == usedSignals.end();
                               }),
                module.cells.end());
            if (module.cells.size() != beforeCells)
                moduleChanged = true;

            size_t beforeWires = module.wires.size();
            module.wires.erase(
                std::remove_if(module.wires.begin(), module.wires.end(),
                               [&](const RTLIL::Wire &w)
                               {
                                   if (!isInternalTempWire(w.name))
                                       return false;
                                   return usedSignals.find(w.name) == usedSignals.end();
                               }),
                module.wires.end());
            if (module.wires.size() != beforeWires)
                moduleChanged = true;

            // 最后把已知常量写回连接并把被常量驱动的 cell 统一为 assign
            if (!constMap.empty())
            {
                for (size_t i = 0; i < module.cells.size(); ++i)
                {
                    RTLIL::Cell &cell = module.cells[i];
                    std::string out = getCellOutputSignal(cell);
                    if (!out.empty())
                    {
                        auto it = constMap.find(out);
                        if (it != constMap.end() && cell.type != "assign")
                        {
                            // 转为 assign 并设置常量
                            cell.type = "assign";
                            cell.parameters.clear();
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = formatConst(it->second);
                            moduleChanged = true;
                        }
                    }
                }
                // 再次替换所有输入引用
                for (auto &cell : module.cells)
                {
                    for (auto &conn : cell.connections)
                    {
                        if (isOutputPortName(conn.first))
                            continue;
                        auto it = constMap.find(conn.second);
                        if (it != constMap.end())
                        {
                            conn.second = formatConst(it->second);
                            moduleChanged = true;
                        }
                    }
                }
            }
        } // end while moduleChanged
    } // end for each module
}

// ==================== 死代码消除 (Dead Code Elimination) ====================
// 思路：
// 1. 找出所有被使用的 wire（作为 cell 的输入或模块输出）
// 2. 移除没有被使用的 cell 和 wire
// 3. 迭代进行直到没有变化

void DeadCodeElimination::optimize(RTLIL::Design &design)
{
    auto isOutputPortName = [](const std::string &p)
    {
        return p == "Y" || p == "Q" || p == "lhs";
    };

    auto getCellOutputSignal = [&](const RTLIL::Cell &cell) -> std::string
    {
        for (const auto &conn : cell.connections)
        {
            if (isOutputPortName(conn.first))
                return conn.second;
        }
        return "";
    };

    auto isInternalTempWire = [](const std::string &s)
    {
        return s.size() >= 4 && s.find("tmp_") != std::string::npos;
    };

    for (auto &module : design.modules)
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

            for (const auto &w : module.wires)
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
                for (const auto &s : usedSignals)
                    snapshot.push_back(s);

                for (const auto &sig : snapshot)
                {
                    auto itDrv = driverOf.find(sig);
                    if (itDrv == driverOf.end())
                        continue;

                    const RTLIL::Cell &cell = module.cells[itDrv->second];
                    for (const auto &conn : cell.connections)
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
                               [&](const RTLIL::Cell &cell)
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
                               [&](const RTLIL::Wire &w)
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

    for (auto &module : design.modules)
    {
        bool moduleChanged = true;
        while (moduleChanged)
        {
            moduleChanged = false;

            // 建立 driver map：signal -> cell index
            std::unordered_map<std::string, size_t> driver;
            for (size_t i = 0; i < module.cells.size(); ++i)
            {
                std::string out = getCellOutputSignal(module.cells[i]);
                if (!out.empty())
                    driver[out] = i;
            }

            // 扫描每个 cell，应用简化规则
            for (size_t i = 0; i < module.cells.size(); ++i)
            {
                RTLIL::Cell &cell = module.cells[i];
                std::string out = getCellOutputSignal(cell);
                if (out.empty())
                    continue;

                // 规范化类型：去掉可能的 '$' 前缀
                std::string type = cell.type;
                if (!type.empty() && type.front() == '$')
                    type = type.substr(1);

                // 收集非输出端口的输入
                std::vector<std::pair<std::string, std::string>> inputs;
                for (const auto &c : cell.connections)
                {
                    if (isOutputPortName(c.first))
                        continue;
                    inputs.emplace_back(c.first, c.second);
                }

                // 1) 双重否定 ~(~a) = a
                if (type == "not" && inputs.size() >= 1)
                {
                    std::string in0 = inputs[0].second;
                    auto it = driver.find(in0);
                    if (it != driver.end())
                    {
                        const RTLIL::Cell &drv = module.cells[it->second];
                        std::string drvType = drv.type;
                        if (!drvType.empty() && drvType.front() == '$')
                            drvType = drvType.substr(1);
                        if (drvType == "not")
                        {
                            // 取内层输入作为替换
                            for (const auto &c2 : drv.connections)
                            {
                                if (isOutputPortName(c2.first))
                                    continue;
                                // 替换为 assign out = inner_input
                                cell.type = "assign";
                                cell.parameters.clear();
                                cell.connections.clear();
                                cell.connections["lhs"] = out;
                                cell.connections["rhs"] = c2.second;
                                moduleChanged = true;
                                break;
                            }
                            if (moduleChanged)
                                break;
                        }
                    }
                }

                // 2) 二元门恒等式（and / or / xor）
                if (inputs.size() >= 2)
                {
                    const std::string &A = inputs[0].second;
                    const std::string &B = inputs[1].second;

                    // 判断常量 0/1（只检测精确文本 "0"/"1" 或纯数字 0/1）
                    auto isConst01 = [](const std::string &s, int &val) -> bool
                    {
                        if (s == "0")
                        {
                            val = 0;
                            return true;
                        }
                        if (s == "1")
                        {
                            val = 1;
                            return true;
                        }
                        bool pure = true;
                        for (char c : s)
                            if (!std::isdigit(static_cast<unsigned char>(c)))
                            {
                                pure = false;
                                break;
                            }
                        if (pure)
                        {
                            try
                            {
                                long long v = std::stoll(s);
                                if (v == 0 || v == 1)
                                {
                                    val = static_cast<int>(v);
                                    return true;
                                }
                            }
                            catch (...)
                            {
                            }
                        }
                        return false;
                    };

                    int Aval = -1, Bval = -1;
                    bool AisConst = isConst01(A, Aval);
                    bool BisConst = isConst01(B, Bval);

                    auto makeAssign = [&](const std::string &rhs)
                    {
                        cell.type = "assign";
                        cell.parameters.clear();
                        cell.connections.clear();
                        cell.connections["lhs"] = out;
                        cell.connections["rhs"] = rhs;
                        moduleChanged = true;
                    };
                    auto makeNot = [&](const std::string &sig)
                    {
                        cell.type = "not";
                        cell.parameters.clear();
                        cell.connections.clear();
                        cell.connections["A"] = sig;
                        cell.connections["Y"] = out;
                        moduleChanged = true;
                    };

                    // ---------- AND 门 ----------
                    if (type == "and")
                    {
                        // a & 0 = 0
                        if ((AisConst && Aval == 0) || (BisConst && Bval == 0))
                        {
                            makeAssign("0");
                            break;
                        }
                        // a & 1 = a
                        if (AisConst && Aval == 1 && !BisConst)
                        {
                            makeAssign(B);
                            break;
                        }
                        if (BisConst && Bval == 1 && !AisConst)
                        {
                            makeAssign(A);
                            break;
                        }
                        // a & a = a
                        if (A == B)
                        {
                            makeAssign(A);
                            break;
                        }
                        // a & ~a = 0
                        auto itA = driver.find(A);
                        if (itA != driver.end())
                        {
                            const RTLIL::Cell &dA = module.cells[itA->second];
                            std::string dAType = dA.type;
                            if (!dAType.empty() && dAType.front() == '$')
                                dAType = dAType.substr(1);
                            if (dAType == "not")
                            {
                                for (const auto &c2 : dA.connections)
                                {
                                    if (isOutputPortName(c2.first))
                                        continue;
                                    if (c2.second == B)
                                    {
                                        makeAssign("0");
                                        break;
                                    }
                                }
                                if (moduleChanged)
                                    break;
                            }
                        }
                        auto itB = driver.find(B);
                        if (itB != driver.end())
                        {
                            const RTLIL::Cell &dB = module.cells[itB->second];
                            std::string dBType = dB.type;
                            if (!dBType.empty() && dBType.front() == '$')
                                dBType = dBType.substr(1);
                            if (dBType == "not")
                            {
                                for (const auto &c2 : dB.connections)
                                {
                                    if (isOutputPortName(c2.first))
                                        continue;
                                    if (c2.second == A)
                                    {
                                        makeAssign("0");
                                        break;
                                    }
                                }
                                if (moduleChanged)
                                    break;
                            }
                        }
                        // 吸收律：a & (a | b) = a
                        auto applyAbsorption = [&](const std::string &outer, const std::string &inner) -> bool
                        {
                            auto it = driver.find(inner);
                            if (it != driver.end())
                            {
                                const RTLIL::Cell &drv = module.cells[it->second];
                                std::string drvType = drv.type;
                                if (!drvType.empty() && drvType.front() == '$')
                                    drvType = drvType.substr(1);
                                if (drvType == "or")
                                {
                                    // 检查 OR 门的输入是否包含 outer
                                    for (const auto &conn : drv.connections)
                                    {
                                        if (isOutputPortName(conn.first))
                                            continue;
                                        if (conn.second == outer)
                                        {
                                            makeAssign(outer);
                                            return true;
                                        }
                                    }
                                }
                            }
                            return false;
                        };
                        if (applyAbsorption(A, B))
                            break;
                        if (applyAbsorption(B, A))
                            break;
                    }
                    // ---------- OR 门 ----------
                    else if (type == "or")
                    {
                        // a | 1 = 1
                        if ((AisConst && Aval == 1) || (BisConst && Bval == 1))
                        {
                            makeAssign("1");
                            break;
                        }
                        // a | 0 = a
                        if (AisConst && Aval == 0 && !BisConst)
                        {
                            makeAssign(B);
                            break;
                        }
                        if (BisConst && Bval == 0 && !AisConst)
                        {
                            makeAssign(A);
                            break;
                        }
                        // a | a = a
                        if (A == B)
                        {
                            makeAssign(A);
                            break;
                        }
                        // a | ~a = 1
                        auto itA = driver.find(A);
                        if (itA != driver.end())
                        {
                            const RTLIL::Cell &dA = module.cells[itA->second];
                            std::string dAType = dA.type;
                            if (!dAType.empty() && dAType.front() == '$')
                                dAType = dAType.substr(1);
                            if (dAType == "not")
                            {
                                for (const auto &c2 : dA.connections)
                                {
                                    if (isOutputPortName(c2.first))
                                        continue;
                                    if (c2.second == B)
                                    {
                                        makeAssign("1");
                                        break;
                                    }
                                }
                                if (moduleChanged)
                                    break;
                            }
                        }
                        auto itB = driver.find(B);
                        if (itB != driver.end())
                        {
                            const RTLIL::Cell &dB = module.cells[itB->second];
                            std::string dBType = dB.type;
                            if (!dBType.empty() && dBType.front() == '$')
                                dBType = dBType.substr(1);
                            if (dBType == "not")
                            {
                                for (const auto &c2 : dB.connections)
                                {
                                    if (isOutputPortName(c2.first))
                                        continue;
                                    if (c2.second == A)
                                    {
                                        makeAssign("1");
                                        break;
                                    }
                                }
                                if (moduleChanged)
                                    break;
                            }
                        }
                        // 吸收律：a | (a & b) = a
                        auto applyAbsorption = [&](const std::string &outer, const std::string &inner) -> bool
                        {
                            auto it = driver.find(inner);
                            if (it != driver.end())
                            {
                                const RTLIL::Cell &drv = module.cells[it->second];
                                std::string drvType = drv.type;
                                if (!drvType.empty() && drvType.front() == '$')
                                    drvType = drvType.substr(1);
                                if (drvType == "and")
                                {
                                    for (const auto &conn : drv.connections)
                                    {
                                        if (isOutputPortName(conn.first))
                                            continue;
                                        if (conn.second == outer)
                                        {
                                            makeAssign(outer);
                                            return true;
                                        }
                                    }
                                }
                            }
                            return false;
                        };
                        if (applyAbsorption(A, B))
                            break;
                        if (applyAbsorption(B, A))
                            break;
                    }
                    // ---------- XOR 门 ----------
                    else if (type == "xor")
                    {
                        // a ^ a = 0
                        if (A == B)
                        {
                            makeAssign("0");
                            break;
                        }
                        // a ^ 0 = a
                        if (AisConst && Aval == 0 && !BisConst)
                        {
                            makeAssign(B);
                            break;
                        }
                        if (BisConst && Bval == 0 && !AisConst)
                        {
                            makeAssign(A);
                            break;
                        }
                        // a ^ 1 = ~a
                        if (AisConst && Aval == 1 && !BisConst)
                        {
                            makeNot(B);
                            break;
                        }
                        if (BisConst && Bval == 1 && !AisConst)
                        {
                            makeNot(A);
                            break;
                        }
                    }
                } // end if inputs >= 2

                if (moduleChanged)
                {
                    // 发生改变，重新开始模块级迭代
                    break;
                }
            } // end for cells
        } // end while moduleChanged
    } // end for modules
}

// ==================== ConstantFolding: 常量折叠 ====================
// 思路：
// 1. 完全常量折叠：当所有输入均为常数时直接计算结果
// 2. 部分常量折叠：当部分输入为常数且能确定输出值时，如 AND(0, x) 简化为 0
// 3. 采用 while 循环迭代执行，直到电路状态不再发生变化

void ConstantFolding::optimize(RTLIL::Design &design)
{
    // TODO: 实现常量折叠算法
    // 提示：
    // 1. 遍历所有模块
    // 2. 使用 while 循环迭代，直到没有变化
    // 3. 完全常量折叠：检查所有输入是否为常量，若是则计算结果并替换输出，删除该cell
    // 4. 部分常量折叠：根据操作符类型处理常量输入
    //    - and: 0 & x = 0, 1 & x = x
    //    - or:  1 | x = 1, 0 | x = x
    //    - not: ~1 = 0, ~0 = 1
    //    - add/sub: 0 +/- x = x
    // 5. 需要辅助函数判断是否为常量、解析常量值、计算结果
    // 6. 简化后若产生新的常量，继续迭代传播
    // 辅助函数：判断字符串是否为纯数字常量（支持十进制及简单Verilog格式）
    auto isConstant = [](const std::string& s) -> bool {
        if (s.empty()) return false;
        // 纯十进制数字
        bool allDigits = true;
        for (char c : s) {
            if (!std::isdigit(static_cast<unsigned char>(c))) {
                allDigits = false;
                break;
            }
        }
        if (allDigits) return true;
        // Verilog 格式：位宽'基数值，如 4'b1010, 8'hFF
        size_t q = s.find('\'');
        if (q != std::string::npos && q + 1 < s.size()) {
            char base = tolower(s[q + 1]);
            std::string val = s.substr(q + 2);
            if (base == 'b') {
                for (char c : val)
                    if (c != '0' && c != '1') return false;
                return true;
            }
            if (base == 'h') {
                for (char c : val)
                    if (!isxdigit(static_cast<unsigned char>(c))) return false;
                return true;
            }
            if (base == 'd') {
                for (char c : val)
                    if (!isdigit(static_cast<unsigned char>(c))) return false;
                return true;
            }
            if (base == 'o') {
                for (char c : val)
                    if (c < '0' || c > '7') return false;
                return true;
            }
        }
        return false;
        };

    // 解析常量数值（返回整数，忽略位宽）
    auto getConstantValue = [](const std::string& s, long long& val) -> bool {
        if (s.empty()) return false;
        // 纯十进制
        if (std::all_of(s.begin(), s.end(), ::isdigit)) {
            try { val = std::stoll(s); return true; }
            catch (...) { return false; }
        }
        size_t q = s.find('\'');
        if (q != std::string::npos && q + 1 < s.size()) {
            char base = tolower(s[q + 1]);
            std::string num = s.substr(q + 2);
            if (base == 'b') {
                val = 0;
                for (char c : num) val = (val << 1) | (c - '0');
                return true;
            }
            if (base == 'h') {
                try { val = std::stoll(num, nullptr, 16); return true; }
                catch (...) { return false; }
            }
            if (base == 'd') {
                try { val = std::stoll(num); return true; }
                catch (...) { return false; }
            }
            if (base == 'o') {
                try { val = std::stoll(num, nullptr, 8); return true; }
                catch (...) { return false; }
            }
        }
        return false;
        };

    auto formatConstant = [](long long val) -> std::string {
        return std::to_string(val);
        };

    enum class FoldOp {
        Unknown,
        Not,
        And,
        Or,
        Xor,
        Add,
        Sub,
        Mul,
        Div,
        Shl,
        Shr,
        Eq,
        Ne,
        Gt,
        Lt,
        Ge,
        Le,
        Assign
    };

    auto getFoldOp = [](const std::string& type) -> FoldOp {
        if (type == "not") return FoldOp::Not;
        if (type == "and") return FoldOp::And;
        if (type == "or") return FoldOp::Or;
        if (type == "xor") return FoldOp::Xor;
        if (type == "add") return FoldOp::Add;
        if (type == "sub") return FoldOp::Sub;
        if (type == "mul") return FoldOp::Mul;
        if (type == "div") return FoldOp::Div;
        if (type == "shl") return FoldOp::Shl;
        if (type == "shr") return FoldOp::Shr;
        if (type == "eq") return FoldOp::Eq;
        if (type == "ne") return FoldOp::Ne;
        if (type == "gt") return FoldOp::Gt;
        if (type == "lt") return FoldOp::Lt;
        if (type == "ge") return FoldOp::Ge;
        if (type == "le") return FoldOp::Le;
        if (type == "assign") return FoldOp::Assign;
        return FoldOp::Unknown;
        };

    auto getShiftAmount = [](long long value, int& shift) -> bool {
        constexpr int maxShift = std::numeric_limits<long long>::digits - 1;
        if (value < 0 || value > maxShift) return false;
        shift = static_cast<int>(value);
        return true;
        };

    // 主循环：对每个模块迭代折叠
    for (auto& module : design.modules) {
        bool moduleChanged = true;
        while (moduleChanged) {
            moduleChanged = false;

            // 遍历所有 cell
            for (size_t i = 0; i < module.cells.size(); ++i) {
                RTLIL::Cell& cell = module.cells[i];
                std::string out = getCellOutputSignal(cell);  // 使用匿名命名空间中的辅助函数
                if (out.empty()) continue;

                // 收集输入信号
                std::vector<std::string> inputs;
                for (const auto& conn : cell.connections) {
                    if (isOutputPortName(conn.first)) continue;
                    inputs.push_back(conn.second);
                }

                std::string type = cell.type;
                if (!type.empty() && type.front() == '$') type = type.substr(1);

                // ---------- 完全常量折叠 ----------
                bool allConst = true;
                std::vector<long long> constVals;
                for (const auto& sig : inputs) {
                    long long v;
                    if (getConstantValue(sig, v))
                        constVals.push_back(v);
                    else {
                        allConst = false;
                        break;
                    }
                }
                if (allConst && !inputs.empty()) {
                    long long result = 0;
                    bool computed = true;
                    switch (getFoldOp(type)) {
                    case FoldOp::Not:
                        result = (constVals[0] == 0) ? 1 : 0;
                        break;
                    case FoldOp::And:
                        result = ~0LL;
                        for (auto v : constVals) result &= v;
                        break;
                    case FoldOp::Or:
                        result = 0;
                        for (auto v : constVals) result |= v;
                        break;
                    case FoldOp::Xor:
                        result = 0;
                        for (auto v : constVals) result ^= v;
                        break;
                    case FoldOp::Add:
                        result = 0;
                        for (auto v : constVals) result += v;
                        break;
                    case FoldOp::Sub:
                        if (constVals.size() < 2) { computed = false; break; }
                        result = constVals[0];
                        for (size_t i = 1; i < constVals.size(); ++i) result -= constVals[i];
                        break;
                    case FoldOp::Mul:
                        result = 1;
                        for (auto v : constVals) result *= v;
                        break;
                    case FoldOp::Div:
                        if (constVals.size() < 2) { computed = false; break; }
                        result = constVals[0];
                        for (size_t i = 1; i < constVals.size(); ++i) {
                            if (constVals[i] == 0) { computed = false; break; }
                            result /= constVals[i];
                        }
                        break;
                    case FoldOp::Shl: {
                        int shift = 0;
                        if (constVals.size() < 2 || !getShiftAmount(constVals[1], shift) || constVals[0] < 0) {
                            computed = false;
                            break;
                        }
                        const long long maxLeftOperand = std::numeric_limits<long long>::max() >> shift;
                        if (constVals[0] > maxLeftOperand) {
                            computed = false;
                            break;
                        }
                        result = constVals[0] << shift;
                        break;
                    }
                    case FoldOp::Shr: {
                        int shift = 0;
                        if (constVals.size() < 2 || !getShiftAmount(constVals[1], shift)) {
                            computed = false;
                            break;
                        }
                        result = constVals[0] >> shift;
                        break;
                    }
                    case FoldOp::Eq:
                        if (constVals.size() < 2) { computed = false; break; }
                        result = (constVals[0] == constVals[1]) ? 1 : 0;
                        break;
                    case FoldOp::Ne:
                        if (constVals.size() < 2) { computed = false; break; }
                        result = (constVals[0] != constVals[1]) ? 1 : 0;
                        break;
                    case FoldOp::Gt:
                        if (constVals.size() < 2) { computed = false; break; }
                        result = (constVals[0] > constVals[1]) ? 1 : 0;
                        break;
                    case FoldOp::Lt:
                        if (constVals.size() < 2) { computed = false; break; }
                        result = (constVals[0] < constVals[1]) ? 1 : 0;
                        break;
                    case FoldOp::Ge:
                        if (constVals.size() < 2) { computed = false; break; }
                        result = (constVals[0] >= constVals[1]) ? 1 : 0;
                        break;
                    case FoldOp::Le:
                        if (constVals.size() < 2) { computed = false; break; }
                        result = (constVals[0] <= constVals[1]) ? 1 : 0;
                        break;
                    case FoldOp::Assign:
                        result = constVals[0];
                        break;
                    case FoldOp::Unknown:
                        computed = false;
                        break;
                    }
                    if (computed) {
                        // 替换为 assign 常量
                        cell.type = "assign";
                        cell.parameters.clear();
                        cell.connections.clear();
                        cell.connections["lhs"] = out;
                        cell.connections["rhs"] = formatConstant(result);
                        moduleChanged = true;
                        continue; // 当前 cell 已处理，跳到下一个
                    }
                }

                // ---------- 部分常量折叠 ----------
                bool simplified = false;
                // 检查是否有常量输入（0/1 或 0 值）
                auto isConstZero = [&](const std::string& s) -> bool {
                    long long v;
                    return getConstantValue(s, v) && v == 0;
                    };
                auto isConstOne = [&](const std::string& s) -> bool {
                    long long v;
                    return getConstantValue(s, v) && v == 1;
                    };

                if (type == "and") {
                    // 任何输入为 0 → 输出 0
                    for (const auto& sig : inputs) {
                        if (isConstZero(sig)) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = "0";
                            simplified = true;
                            break;
                        }
                    }
                    if (!simplified) {
                        // 移除所有为 1 的输入
                        std::vector<std::string> newInputs;
                        for (const auto& sig : inputs) {
                            if (!isConstOne(sig)) newInputs.push_back(sig);
                        }
                        if (newInputs.size() == 1) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = newInputs[0];
                            simplified = true;
                        }
                        else if (newInputs.size() != inputs.size()) {
                            // 重建 AND 门，去掉常量 1
                            cell.connections.clear();
                            cell.connections["Y"] = out;
                            int idx = 0;
                            for (const auto& sig : newInputs) {
                                std::string port = (idx == 0) ? "A" : (idx == 1 ? "B" : "C");
                                cell.connections[port] = sig;
                                ++idx;
                            }
                            simplified = true;
                        }
                    }
                }
                else if (type == "or") {
                    for (const auto& sig : inputs) {
                        if (isConstOne(sig)) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = "1";
                            simplified = true;
                            break;
                        }
                    }
                    if (!simplified) {
                        std::vector<std::string> newInputs;
                        for (const auto& sig : inputs) {
                            if (!isConstZero(sig)) newInputs.push_back(sig);
                        }
                        if (newInputs.size() == 1) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = newInputs[0];
                            simplified = true;
                        }
                        else if (newInputs.size() != inputs.size()) {
                            cell.connections.clear();
                            cell.connections["Y"] = out;
                            int idx = 0;
                            for (const auto& sig : newInputs) {
                                std::string port = (idx == 0) ? "A" : (idx == 1 ? "B" : "C");
                                cell.connections[port] = sig;
                                ++idx;
                            }
                            simplified = true;
                        }
                    }
                }
                else if (type == "xor") {
                    // a ^ 0 = a
                    if (inputs.size() == 2) {
                        if (isConstZero(inputs[0]) && !isConstZero(inputs[1])) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = inputs[1];
                            simplified = true;
                        }
                        else if (isConstZero(inputs[1]) && !isConstZero(inputs[0])) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = inputs[0];
                            simplified = true;
                        }
                    }
                }
                else if (type == "not") {
                    if (inputs.size() == 1 && isConstZero(inputs[0])) {
                        cell.type = "assign";
                        cell.connections.clear();
                        cell.connections["lhs"] = out;
                        cell.connections["rhs"] = "1";
                        simplified = true;
                    }
                    else if (inputs.size() == 1 && isConstOne(inputs[0])) {
                        cell.type = "assign";
                        cell.connections.clear();
                        cell.connections["lhs"] = out;
                        cell.connections["rhs"] = "0";
                        simplified = true;
                    }
                }
                else if (type == "add") {
                    // x + 0 = x
                    if (inputs.size() == 2) {
                        if (isConstZero(inputs[0]) && !isConstZero(inputs[1])) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = inputs[1];
                            simplified = true;
                        }
                        else if (isConstZero(inputs[1]) && !isConstZero(inputs[0])) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = inputs[0];
                            simplified = true;
                        }
                    }
                }
                else if (type == "sub") {
                    // x - 0 = x
                    if (inputs.size() == 2 && isConstZero(inputs[1]) && !isConstZero(inputs[0])) {
                        cell.type = "assign";
                        cell.connections.clear();
                        cell.connections["lhs"] = out;
                        cell.connections["rhs"] = inputs[0];
                        simplified = true;
                    }
                }
                else if (type == "mul") {
                    // 0 * x = 0
                    for (const auto& sig : inputs) {
                        if (isConstZero(sig)) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = "0";
                            simplified = true;
                            break;
                        }
                    }
                    if (!simplified) {
                        // 1 * x = x (移除所有 1)
                        std::vector<std::string> newInputs;
                        for (const auto& sig : inputs) {
                            if (!isConstOne(sig)) newInputs.push_back(sig);
                        }
                        if (newInputs.size() == 1) {
                            cell.type = "assign";
                            cell.connections.clear();
                            cell.connections["lhs"] = out;
                            cell.connections["rhs"] = newInputs[0];
                            simplified = true;
                        }
                        else if (newInputs.size() != inputs.size()) {
                            cell.connections.clear();
                            cell.connections["Y"] = out;
                            int idx = 0;
                            for (const auto& sig : newInputs) {
                                std::string port = (idx == 0) ? "A" : (idx == 1 ? "B" : "C");
                                cell.connections[port] = sig;
                                ++idx;
                            }
                            simplified = true;
                        }
                    }
                }
                else if (type == "shl" || type == "shr") {
                    // shift by 0 -> 原值
                    if (inputs.size() == 2 && isConstZero(inputs[1])) {
                        cell.type = "assign";
                        cell.connections.clear();
                        cell.connections["lhs"] = out;
                        cell.connections["rhs"] = inputs[0];
                        simplified = true;
                    }
                }

                if (simplified) {
                    moduleChanged = true;
                }
            } // end for cells
        } // end while moduleChanged
    } // end for modules
}

// ==================== MuxTreeOptimization: MUX树优化 ====================
// 思路：
// 1. 分析控制信号的逻辑关系和取值范围
// 2. 识别在任何路径下都不可能被选中的数据输入端口
// 3. 一旦确认某个分支恒为"假"或不可达，便将其安全移除
// 4. 将对应的 MUX 节点替换为更简单的连线或常量
// 例如：y = a ? (a ? b : c) : d 优化为 y = a ? b : d

void MuxTreeOptimization::optimize(RTLIL::Design &design)
{
    // 辅助：判断字符串是否为纯数字常量或支持的宽度表示（如 1, 32'1, 8'b1010, 4'hF）
    auto isPureDigits = [](const std::string &s) -> bool
    {
        if (s.empty())
            return false;
        for (char c : s)
            if (!std::isdigit(static_cast<unsigned char>(c)))
                return false;
        return true;
    };
    auto parseConstant = [&](const std::string &s, long long &outVal) -> bool
    {
        if (s.empty())
            return false;
        if (isPureDigits(s))
        {
            try
            {
                outVal = std::stoll(s);
                return true;
            }
            catch (...)
            {
                return false;
            }
        }
        size_t q = s.find('\'');
        if (q != std::string::npos && q + 1 < s.size())
        {
            std::string tail = s.substr(q + 1);
            if ((tail[0] == 'b' || tail[0] == 'B') && tail.size() > 1)
            {
                long long acc = 0;
                for (size_t i = 1; i < tail.size(); ++i)
                {
                    char c = tail[i];
                    if (c == '0' || c == '1')
                        acc = (acc << 1) + (c - '0');
                    else
                        return false;
                }
                outVal = acc;
                return true;
            }
            if ((tail[0] == 'h' || tail[0] == 'H') && tail.size() > 1)
            {
                try
                {
                    outVal = std::stoll(tail.substr(1), nullptr, 16);
                    return true;
                }
                catch (...)
                {
                    return false;
                }
            }
            if (isPureDigits(tail))
            {
                try
                {
                    outVal = std::stoll(tail);
                    return true;
                }
                catch (...)
                {
                    return false;
                }
            }
        }
        return false;
    };

    auto makeAssignCell = [&](const std::string &lhs, const std::string &rhs)
    {
        RTLIL::Cell c;
        c.type = "assign";
        c.parameters.clear();
        c.connections.clear();
        c.connections["lhs"] = lhs;
        c.connections["rhs"] = rhs;
        return c;
    };

    // 判断 cell 是否为 MUX（容错匹配 "mux" 子串）
    auto isMuxCell = [](const RTLIL::Cell &cell) -> bool
    {
        return cell.type.find("mux") != std::string::npos || cell.type == "mux";
    };

    // 查找 selector/data ports：返回 tuple(data0, data1, sel, ok)
    auto extractMuxPorts = [](const RTLIL::Cell &cell) -> std::tuple<std::string, std::string, std::string, bool>
    {
        // 收集所有非输出端口（保持 map 顺序稳定）
        std::vector<std::pair<std::string, std::string>> ports;
        for (const auto &conn : cell.connections)
        {
            // 输出端口在本项目中由 isOutputPortName 判断，调用 here not available; assume caller will skip output
            ports.emplace_back(conn.first, conn.second);
        }
        // Remove output ports (Y/Q/lhs) if present
        std::vector<std::pair<std::string, std::string>> nonOut;
        for (auto &p : ports)
        {
            if (p.first == "Y" || p.first == "\\Y" || p.first == "lhs" || p.first == "Y\\")
                continue;
            nonOut.push_back(p);
        }
        // Try to find selector by name
        std::string selName, d0, d1;
        for (auto &p : nonOut)
        {
            std::string key = p.first;
            // normalize key (strip leading backslash)
            if (!key.empty() && key[0] == '\\')
                key = key.substr(1);
            std::string low = key;
            for (auto &ch : low)
                ch = (char)std::tolower(ch);
            if (low == "s" || low == "sel" || low == "selector" || low == "ctrl" || low == "c" || low == "s0")
            {
                selName = p.second;
                break;
            }
        }
        if (!selName.empty())
        {
            // collect other two as data0/data1
            std::vector<std::string> data;
            for (auto &p : nonOut)
            {
                std::string val = p.second;
                if (val == selName)
                    continue; // unlikely, but skip
                // skip if this port corresponds to selected port name value equal to selName? keep simple
                // If p.second equals selName that's a signal name collision; still treat as data
                // Determine counts: pick first two that are not the selector port key
                // To ensure we used key matching, identify the port key that matched sel earlier
            }
            // If we found sel by key, find by key rather than value
            // Find the key that matched selector
            std::string selKey;
            for (auto &p : nonOut)
            {
                std::string key = p.first;
                if (!key.empty() && key[0] == '\\')
                    key = key.substr(1);
                std::string low = key;
                for (auto &ch : low)
                    ch = (char)std::tolower(ch);
                if (low == "s" || low == "sel" || low == "selector" || low == "ctrl" || low == "c" || low == "s0")
                {
                    selKey = p.first;
                    break;
                }
            }
            for (auto &p : nonOut)
            {
                if (p.first == selKey)
                    continue;
                if (d0.empty())
                    d0 = p.second;
                else if (d1.empty())
                    d1 = p.second;
            }
            if (!d0.empty() && !d1.empty() && !selName.empty())
                return std::make_tuple(d0, d1, selName, true);
        }

        // fallback heuristics: if there are exactly 3 non-output ports, assume order data0,data1,sel
        if (nonOut.size() == 3)
        {
            return std::make_tuple(nonOut[0].second, nonOut[1].second, nonOut[2].second, true);
        }
        // if exactly 2 (no explicit selector) can't handle
        if (nonOut.size() == 2)
        {
            // treat second as selector? unlikely; treat as no match
            return std::make_tuple(std::string(), std::string(), std::string(), false);
        }
        // try common key names explicitly
        std::string a, b, s;
        for (const auto &p : nonOut)
        {
            std::string key = p.first;
            if (!key.empty() && key[0] == '\\')
                key = key.substr(1);
            if (key == "A" || key == "a" || key == "in0" || key == "d0")
            {
                a = p.second;
                continue;
            }
            if (key == "B" || key == "b" || key == "in1" || key == "d1")
            {
                b = p.second;
                continue;
            }
            std::string low = key;
            for (auto &ch : low)
                ch = (char)std::tolower(ch);
            if (low == "s" || low == "sel" || low == "selector")
            {
                s = p.second;
                continue;
            }
        }
        if (!a.empty() && !b.empty() && !s.empty())
            return std::make_tuple(a, b, s, true);

        return std::make_tuple(std::string(), std::string(), std::string(), false);
    };

    bool globalChanged = true;
    while (globalChanged)
    {
        globalChanged = false;

        for (auto &module : design.modules)
        {
            bool modChanged = true;
            while (modChanged)
            {
                modChanged = false;

                for (size_t i = 0; i < module.cells.size(); ++i)
                {
                    RTLIL::Cell &cell = module.cells[i];
                    if (!isMuxCell(cell))
                        continue;

                    // extract ports
                    std::string d0, d1, sel;
                    bool ok = false;
                    std::tie(d0, d1, sel, ok) = extractMuxPorts(cell);
                    if (!ok)
                        continue;

                    // 1) 消除常量 selector
                    long long selVal = 0;
                    if (parseConstant(sel, selVal))
                    {
                        // selector is constant
                        if (selVal == 0)
                        {
                            // AST maps A to the true branch and B to the false branch.
                            std::string lhs = getCellOutputSignal(cell);
                            module.cells[i] = makeAssignCell(lhs, d1);
                            modChanged = true;
                            globalChanged = true;
                            continue;
                        }
                        else
                        {
                            std::string lhs = getCellOutputSignal(cell);
                            module.cells[i] = makeAssignCell(lhs, d0);
                            modChanged = true;
                            globalChanged = true;
                            continue;
                        }
                    }

                    // 2) 如果两个数据端相同 -> 直接连线
                    if (!d0.empty() && !d1.empty() && d0 == d1)
                    {
                        std::string lhs = getCellOutputSignal(cell);
                        module.cells[i] = makeAssignCell(lhs, d0);
                        modChanged = true;
                        globalChanged = true;
                        continue;
                    }
                    bool nestedApplied = false;
                    // find producer of d0 within module.cells: look for cell with output == d0
                    size_t innerIdx = std::numeric_limits<size_t>::max();
                    for (size_t j = 0; j < module.cells.size(); ++j)
                    {
                        if (getCellOutputSignal(module.cells[j]) == d0)
                        {
                            innerIdx = j;
                            break;
                        }
                    }
                    if (innerIdx != std::numeric_limits<size_t>::max())
                    {
                        RTLIL::Cell &inner = module.cells[innerIdx];
                        if (isMuxCell(inner))
                        {
                            // extract inner ports
                            std::string ib0, ib1, isel;
                            bool iok = false;
                            std::tie(ib0, ib1, isel, iok) = extractMuxPorts(inner);
                            if (iok && !isel.empty() && isel == sel)
                            {
                                // pattern matched: outer selects inner when sel true -> new mux(ib0, d1, sel) but careful order:
                                // original: out = mux(inner, d1, sel) where inner = mux(ib0, ib1, sel)
                                // result: out = mux(ib0, d1, sel)
                                std::string lhs = getCellOutputSignal(cell);
                                RTLIL::Cell newMux;
                                newMux.type = cell.type;
                                newMux.parameters.clear();
                                newMux.connections.clear();
                                // construct ports - reuse connection keys from original if possible
                                // try to find keys for data0, data1, sel in original cell
                                // fallback to generic names
                                // map original cell's connection keys (non-output) to new values
                                std::vector<std::string> nonOutKeys;
                                for (const auto &conn : cell.connections)
                                {
                                    if (isOutputPortName(conn.first))
                                        continue;
                                    nonOutKeys.push_back(conn.first);
                                }
                                if (nonOutKeys.size() >= 3)
                                {
                                    newMux.connections[nonOutKeys[0]] = ib0;
                                    newMux.connections[nonOutKeys[1]] = d1;
                                    newMux.connections[nonOutKeys[2]] = sel;
                                }
                                else
                                {
                                    // generic
                                    newMux.connections["A"] = ib0;
                                    newMux.connections["B"] = d1;
                                    newMux.connections["S"] = sel;
                                }
                                newMux.connections["Y"] = lhs;
                                module.cells[i] = std::move(newMux);
                                // we may leave inner mux (now unused) for DCE to remove, but attempt to remove if its output no longer used
                                modChanged = true;
                                globalChanged = true;
                                nestedApplied = true;
                            }
                        }
                    }
                    if (nestedApplied)
                        continue;

                    // 4) 冗余选择模式： MUX(a,b,a) 或 MUX(a,b,b) 的安全简化（仅做保守转换）
                    // 若 sel equals d0 and sel is same signal name value equal to selName? keep simple
                    // If p.second equals selName that's a signal name collision; still treat as data
                    // Determine counts: pick first two that are not the selector port key
                    // To ensure we used key matching, identify the port key that matched sel earlier
                    if (!d0.empty() && sel == d0)
                    {
                        long long v;
                        if (parseConstant(d1, v))
                        {
                            // MUX(d0, const, d0) -> when d0==1 choose d0 else choose const -> out = d0 | const (for single bit)
                            // safe simplification when const is 0 -> out == d0; const 1 -> out == 1
                            if (v == 0)
                            {
                                std::string lhs = getCellOutputSignal(cell);
                                module.cells[i] = makeAssignCell(lhs, d0);
                                modChanged = true;
                                globalChanged = true;
                                continue;
                            }
                            if (v == 1)
                            {
                                std::string lhs = getCellOutputSignal(cell);
                                module.cells[i] = makeAssignCell(lhs, std::to_string(1));
                                modChanged = true;
                                globalChanged = true;
                                continue;
                            }
                        }
                    }
                    if (!d1.empty() && sel == d1)
                    {
                        long long v;
                        if (parseConstant(d0, v))
                        {
                            if (v == 0)
                            {
                                std::string lhs = getCellOutputSignal(cell);
                                module.cells[i] = makeAssignCell(lhs, std::to_string(0));
                                modChanged = true;
                                globalChanged = true;
                                continue;
                            }
                            if (v == 1)
                            {
                                std::string lhs = getCellOutputSignal(cell);
                                module.cells[i] = makeAssignCell(lhs, std::to_string(1));
                                modChanged = true;
                                globalChanged = true;
                                continue;
                            }
                        }
                    }

                } // end for each cell
                // 局部循环结束，继续如果有修改
            } // end while modChanged
        } // end for each module
    } // end while globalChanged
}

// ==================== PatternMatching: 基于模式匹配的逻辑重构 ====================
// 思路：
// 1. 为电路中的每个节点生成包含少量输入（通常为4-5个）的"切割"（Cut）
// 2. 将这些切割与预定义的优化模式库进行匹配
// 3. 寻找逻辑功能等价但结构更优的替代方案
// 4. 替换后更新网络结构並迭代执行

void PatternMatching::optimize(RTLIL::Design& design)
{
    auto stripDollar = [](std::string t) -> std::string
        {
            if (!t.empty() && t.front() == '$')
                t = t.substr(1);
            return t;
        };

    auto isPureDigits = [](const std::string& s) -> bool
        {
            if (s.empty())
                return false;
            for (char c : s)
                if (!std::isdigit(static_cast<unsigned char>(c)))
                    return false;
            return true;
        };

    // 仅用于本优化的轻量常量解析：支持 0/1、纯十进制、以及 1'b0/1'b1 之类
    auto parseConst01 = [&](const std::string& s, int& out01) -> bool
        {
            if (s == "0")
            {
                out01 = 0;
                return true;
            }
            if (s == "1")
            {
                out01 = 1;
                return true;
            }

            if (isPureDigits(s))
            {
                try
                {
                    long long v = std::stoll(s);
                    if (v == 0 || v == 1)
                    {
                        out01 = static_cast<int>(v);
                        return true;
                    }
                }
                catch (...)
                {
                }
                return false;
            }

            size_t q = s.find('\'');
            if (q != std::string::npos && q + 2 < s.size())
            {
                char base = static_cast<char>(std::tolower(static_cast<unsigned char>(s[q + 1])));
                std::string tail = s.substr(q + 2);
                if (base == 'b' && (tail == "0" || tail == "1"))
                {
                    out01 = (tail == "1") ? 1 : 0;
                    return true;
                }
            }
            return false;
        };

    auto makeAssign = [&](RTLIL::Cell& cell, const std::string& lhs, const std::string& rhs) -> void
        {
            cell.type = "assign";
            cell.parameters.clear();
            cell.connections.clear();
            cell.connections["lhs"] = lhs;
            cell.connections["rhs"] = rhs;
        };

    auto makeNot = [&](RTLIL::Cell& cell, const std::string& in, const std::string& out) -> void
        {
            cell.type = "not";
            cell.parameters.clear();
            cell.connections.clear();
            cell.connections["A"] = in;
            cell.connections["Y"] = out;
        };

    // 若 signal 由 not 驱动，则返回其被取反的源信号，否则返回空
    auto getNotInputIfDrivenByNot = [&](const std::unordered_map<std::string, size_t>& driver, const RTLIL::Module& module, const std::string& sig) -> std::string
        {
            auto it = driver.find(sig);
            if (it == driver.end())
                return "";
            const RTLIL::Cell& drv = module.cells[it->second];
            if (stripDollar(drv.type) != "not")
                return "";
            for (const auto& c : drv.connections)
            {
                if (isOutputPortName(c.first))
                    continue;
                return c.second;
            }
            return "";
        };

    // 提取 cell 的输入信号（排除输出端口）
    auto getInputs = [&](const RTLIL::Cell& cell) -> std::vector<std::string>
        {
            std::vector<std::string> ins;
            for (const auto& c : cell.connections)
            {
                if (isOutputPortName(c.first))
                    continue;
                ins.push_back(c.second);
            }
            return ins;
        };

    // 判定 cell 是否为特定 gate 且是“二输入”（用于安全匹配分配律）
    auto isBinGate = [&](const RTLIL::Cell& cell, const char* gate, std::string& a, std::string& b) -> bool
        {
            if (stripDollar(cell.type) != gate)
                return false;
            auto ins = getInputs(cell);
            if (ins.size() != 2)
                return false;
            a = ins[0];
            b = ins[1];
            return true;
        };

    // 为每个模块迭代匹配直到收敛
    for (auto& module : design.modules)
    {
        bool changedModule = true;
        while (changedModule)
        {
            changedModule = false;

            // 建驱动表：signal -> cell index （仅记录有输出的 cell）
            std::unordered_map<std::string, size_t> driver;
            driver.reserve(module.cells.size());
            for (size_t ci = 0; ci < module.cells.size(); ++ci)
            {
                std::string out = getCellOutputSignal(module.cells[ci]);
                if (!out.empty())
                    driver[out] = ci;
            }

            // 遍历 cell，匹配并局部重写：每次成功重写后 break，重新建驱动表再来一轮（保守）
            for (size_t i = 0; i < module.cells.size(); ++i)
            {
                RTLIL::Cell &cell = module.cells[i];
                std::string out = getCellOutputSignal(cell);
                if (out.empty())
                    continue;

                std::string type = stripDollar(cell.type);
                auto ins = getInputs(cell);
                if (ins.empty())
                    continue;

                auto applyAndOrXorCommon = [&](const std::string& gate) -> bool
                    {
                        if (type != gate)
                            return false;

                        // 幂等律：a & a -> a, a | a -> a
                        if (ins.size() == 2 && ins[0] == ins[1])
                        {
                            makeAssign(cell, out, ins[0]);
                            return true;
                        }

                        // 互补律：a & ~a -> 0, a | ~a -> 1
                        // 只识别“显式 not cell 驱动”的互补（保守且符合当前 IR）
                        if (ins.size() == 2)
                        {
                            std::string n0 = getNotInputIfDrivenByNot(driver, module, ins[0]);
                            std::string n1 = getNotInputIfDrivenByNot(driver, module, ins[1]);
                            if (!n0.empty() && n0 == ins[1])
                            {
                                makeAssign(cell, out, (gate == "and") ? "0" : "1");
                                return true;
                            }
                            if (!n1.empty() && n1 == ins[0])
                            {
                                makeAssign(cell, out, (gate == "and") ? "0" : "1");
                                return true;
                            }
                        }

                        // 常量相关等幂/恒等：and/or/xor（仅对 0/1 做）
                        if (ins.size() == 2)
                        {
                            int c0 = -1, c1 = -1;
                            bool k0 = parseConst01(ins[0], c0);
                            bool k1 = parseConst01(ins[1], c1);

                            if (gate == "and")
                            {
                                // a & 0 = 0; a & 1 = a
                                if ((k0 && c0 == 0) || (k1 && c1 == 0))
                                {
                                    makeAssign(cell, out, "0");
                                    return true;
                                }
                                if (k0 && c0 == 1 && !k1)
                                {
                                    makeAssign(cell, out, ins[1]);
                                    return true;
                                }
                                if (k1 && c1 == 1 && !k0)
                                {
                                    makeAssign(cell, out, ins[0]);
                                    return true;
                                }
                            }
                            else if (gate == "or")
                            {
                                // a | 1 = 1; a | 0 = a
                                if ((k0 && c0 == 1) || (k1 && c1 == 1))
                                {
                                    makeAssign(cell, out, "1");
                                    return true;
                                }
                                if (k0 && c0 == 0 && !k1)
                                {
                                    makeAssign(cell, out, ins[1]);
                                    return true;
                                }
                                if (k1 && c1 == 0 && !k0)
                                {
                                    makeAssign(cell, out, ins[0]);
                                    return true;
                                }
                            }
                            else if (gate == "xor")
                            {
                                // a ^ a = 0; a ^ 0 = a; a ^ 1 = ~a（这里也做，方便后续传播）
                                if (ins[0] == ins[1])
                                {
                                    makeAssign(cell, out, "0");
                                    return true;
                                }
                                if (k0 && c0 == 0 && !k1)
                                {
                                    makeAssign(cell, out, ins[1]);
                                    return true;
                                }
                                if (k1 && c1 == 0 && !k0)
                                {
                                    makeAssign(cell, out, ins[0]);
                                    return true;
                                }
                                if (k0 && c0 == 1 && !k1)
                                {
                                    makeNot(cell, ins[1], out);
                                    return true;
                                }
                                if (k1 && c1 == 1 && !k0)
                                {
                                    makeNot(cell, ins[0], out);
                                    return true;
                                }
                            }
                        }

                        return false;
                    };

                // 1) 等价基础规则（幂等/互补/常量）
                if (applyAndOrXorCommon("and") || applyAndOrXorCommon("or") || applyAndOrXorCommon("xor"))
                {
                    changedModule = true;
                    break;
                }

                // 2) 吸收律：a & (a | b) -> a；a | (a & b) -> a
                // 仅对二输入 AND/OR 做保守匹配；内层也要求二输入 and/or
                if ((type == "and" || type == "or") && ins.size() == 2)
                {
                    const std::string& A = ins[0];
                    const std::string& B = ins[1];

                    auto tryAbsorb = [&](const std::string& outer, const std::string& inner) -> bool
                        {
                            auto it = driver.find(inner);
                            if (it == driver.end())
                                return false;

                            const RTLIL::Cell& drv = module.cells[it->second];
                            std::string drvType = stripDollar(drv.type);

                            // a & (a | b) -> a
                            if (type == "and" && drvType == "or")
                            {
                                std::string x, y;
                                if (!isBinGate(drv, "or", x, y))
                                    return false;
                                if (x == outer || y == outer)
                                {
                                    makeAssign(cell, out, outer);
                                    return true;
                                }
                            }

                            // a | (a & b) -> a
                            if (type == "or" && drvType == "and")
                            {
                                std::string x, y;
                                if (!isBinGate(drv, "and", x, y))
                                    return false;
                                if (x == outer || y == outer)
                                {
                                    makeAssign(cell, out, outer);
                                    return true;
                                }
                            }

                            return false;
                        };

                    if (tryAbsorb(A, B) || tryAbsorb(B, A))
                    {
                        changedModule = true;
                        break;
                    }
                }

                // 3) 分配律（提取公因子）：(a & b) | (a & c) -> a & (b | c)
                // 以及对偶形式：(a | b) & (a | c) -> a | (b & c)
                // 仅做二输入 and/or + 二输入 and/or 的组合（保守）
                if ((type == "or" || type == "and") && ins.size() == 2)
                {
                    const std::string& L = ins[0];
                    const std::string& R = ins[1];

                    auto itL = driver.find(L);
                    auto itR = driver.find(R);
                    if (itL != driver.end() && itR != driver.end())
                    {
                        const RTLIL::Cell& cL = module.cells[itL->second];
                        const RTLIL::Cell& cR = module.cells[itR->second];

                        std::string cLType = stripDollar(cL.type);
                        std::string cRType = stripDollar(cR.type);

                        // 模式 1：OR( AND(a,b), AND(a,c) ) -> AND(a, OR(b,c))
                        if (type == "or" && cLType == "and" && cRType == "and")
                        {
                            std::string a1, b1, a2, b2;
                            if (isBinGate(cL, "and", a1, b1) && isBinGate(cR, "and", a2, b2))
                            {
                                // 找公共项 common
                                std::string common, x, y;
                                bool ok = false;

                                if (a1 == a2)
                                {
                                    common = a1;
                                    x = b1;
                                    y = b2;
                                    ok = true;
                                }
                                else if (a1 == b2)
                                {
                                    common = a1;
                                    x = b1;
                                    y = a2;
                                    ok = true;
                                }
                                else if (b1 == a2)
                                {
                                    common = b1;
                                    x = a1;
                                    y = b2;
                                    ok = true;
                                }
                                else if (b1 == b2)
                                {
                                    common = b1;
                                    x = a1;
                                    y = a2;
                                    ok = true;
                                }

                                if (ok)
                                {
                                    // 将当前 cell 改写为：out = and(common, t_or)
                                    // 其中 t_or 用一个“新 wire + 新 cell(or)”实现，避免依赖模块对表达式的隐式支持。
                                    // wire 名称用 tmp_pm_ 前缀，便于后续 DCE 清理。
                                    std::string t = "tmp_pm_" + out + "_distr_or";

                                    // 确保 wire 存在（去重插入）
                                    bool hasWire = false;
                                    for (const auto& w : module.wires)
                                    {
                                        if (w.name == t)
                                        {
                                            hasWire = true;
                                            break;
                                        }
                                    }
                                    if (!hasWire)
                                    {
                                        RTLIL::Wire w;
                                        w.name = t;
                                        module.wires.push_back(w);
                                    }

                                    // 插入一个 or cell：t = x | y
                                    RTLIL::Cell orCell;
                                    orCell.type = "or";
                                    orCell.parameters.clear();
                                    orCell.connections.clear();
                                    orCell.connections["A"] = x;
                                    orCell.connections["B"] = y;
                                    orCell.connections["Y"] = t;

                                    module.cells.push_back(std::move(orCell));

                                    // 当前 cell 改为 and：out = common & t
                                    cell.type = "and";
                                    cell.parameters.clear();
                                    cell.connections.clear();
                                    cell.connections["A"] = common;
                                    cell.connections["B"] = t;
                                    cell.connections["Y"] = out;

                                    changedModule = true;
                                    break;
                                }
                            }
                        }

                        // 模式 2（对偶）：AND( OR(a,b), OR(a,c) ) -> OR(a, AND(b,c))
                        if (type == "and" && cLType == "or" && cRType == "or")
                        {
                            std::string a1, b1, a2, b2;
                            if (isBinGate(cL, "or", a1, b1) && isBinGate(cR, "or", a2, b2))
                            {
                                std::string common, x, y;
                                bool ok = false;

                                if (a1 == a2)
                                {
                                    common = a1;
                                    x = b1;
                                    y = b2;
                                    ok = true;
                                }
                                else if (a1 == b2)
                                {
                                    common = a1;
                                    x = b1;
                                    y = a2;
                                    ok = true;
                                }
                                else if (b1 == a2)
                                {
                                    common = b1;
                                    x = a1;
                                    y = b2;
                                    ok = true;
                                }
                                else if (b1 == b2)
                                {
                                    common = b1;
                                    x = a1;
                                    y = a2;
                                    ok = true;
                                }

                                if (ok)
                                {
                                    std::string t = "tmp_pm_" + out + "_distr_and";

                                    bool hasWire = false;
                                    for (const auto& w : module.wires)
                                    {
                                        if (w.name == t)
                                        {
                                            hasWire = true;
                                            break;
                                        }
                                    }
                                    if (!hasWire)
                                    {
                                        RTLIL::Wire w;
                                        w.name = t;
                                        module.wires.push_back(w);
                                    }

                                    // 插入一个 and cell：t = x & y
                                    RTLIL::Cell andCell;
                                    andCell.type = "and";
                                    andCell.parameters.clear();
                                    andCell.connections.clear();
                                    andCell.connections["A"] = x;
                                    andCell.connections["B"] = y;
                                    andCell.connections["Y"] = t;

                                    module.cells.push_back(std::move(andCell));

                                    // 当前 cell 改为 or：out = common | t
                                    cell.type = "or";
                                    cell.parameters.clear();
                                    cell.connections.clear();
                                    cell.connections["A"] = common;
                                    cell.connections["B"] = t;
                                    cell.connections["Y"] = out;

                                    changedModule = true;
                                    break;
                                }
                            }
                        }
                    }
                }

                // 4) not 的简单模式：~~a -> a（这里也做一遍，避免依赖其他 pass 顺序）
                if (type == "not" && ins.size() >= 1)
                {
                    std::string in0 = ins[0];
                    auto it = driver.find(in0);
                    if (it != driver.end())
                    {
                        const RTLIL::Cell &drv = module.cells[it->second];
                        if (stripDollar(drv.type) == "not")
                        {
                            // inner
                            for (const auto &c2 : drv.connections)
                            {
                                if (isOutputPortName(c2.first))
                                    continue;
                                makeAssign(cell, out, c2.second);
                                changedModule = true;
                                break;
                            }
                            if (changedModule)
                                break;
                        }
                    }
                }
            } // end for cells
        }     // end while changedModule
    }         // end for modules
}
