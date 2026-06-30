#include "net.h"
#include <direct.h>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <algorithm>

namespace
{

    static bool endsWith(const std::string &s, const std::string &suffix)
    {
        return s.size() >= suffix.size() &&
               s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    static std::string stripLeadingBackslash(const std::string &s)
    {
        if (!s.empty() && s[0] == '\\')
            return s.substr(1);
        return s;
    }

    static std::string escapeLabel(const std::string &s)
    {
        std::string out;
        out.reserve(s.size());
        for (char c : s)
        {
            if (c == '"')
                out += "\\\"";
            else
                out += c;
        }
        return out;
    }

    static bool isPureNumber(const std::string &str)
    {
        if (str.empty())
            return false;
        for (char c : str)
        {
            if (!std::isdigit(static_cast<unsigned char>(c)))
                return false;
        }
        return true;
    }

    static bool isConstLiteral(const std::string &str)
    {
        if (isPureNumber(str))
            return true;
        return str.find('"') != std::string::npos ? false : (str.find('\'') != std::string::npos);
    }

    static bool isInternalTempWire(const std::string &s)
    {
        return s.size() >= 4 && s.find("tmp_") != std::string::npos;
    }

    static std::string canonicalSig(const std::string &s, const std::unordered_map<std::string, std::string> &alias)
    {
        std::string cur = s;
        std::unordered_set<std::string> seen;
        while (true)
        {
            auto it = alias.find(cur);
            if (it == alias.end())
                break;
            if (seen.find(cur) != seen.end())
                break;
            seen.insert(cur);
            if (it->second == cur)
                break;
            cur = it->second;
        }
        return cur;
    }

    static bool isOutputPortName(const std::string &p)
    {
        return p == "Y" || p == "Q" || p == "lhs";
    }

    static int getPortIndex(const std::string &p)
    {
        if (p == "rhs")
            return 8;
        if (p == "A")
            return 8;
        if (p == "B")
            return 9;
        if (p == "Y" || p == "lhs")
            return 10;
        if (p == "Q")
            return 10;
        return 20;
    }

    static std::string cellDisplayType(const std::string &t)
    {
        if (t.empty())
            return t;
        if (t == "assign")
            return "$_BUF_";
        if (t[0] == '$')
            return t;
        return "$" + t;
    }

}

void NetPlotter::exportToDot(const RTLIL::Design &design, const std::string &filename,
    const std::string &layout, const std::string &statsLabel)
{
    const std::string outputRoot = "Output";
    const std::string mineSub = "Mine";
    const std::string netSub = "Net";
    const std::string dotSub = "Dot";
    const std::string pngSub = "Png";
    const std::string mineDir = outputRoot + "/" + mineSub;
    const std::string netDir = mineDir + "/" + netSub;
    const std::string dotDir = netDir + "/" + dotSub;
    const std::string pngDir = netDir + "/" + pngSub;

    // 确保 output 目录存在
    if (_mkdir(outputRoot.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "错误: 无法创建目录 " << outputRoot << std::endl;
        return;
    }
    // 确保 Mine 目录存在
    if (_mkdir(mineDir.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "错误: 无法创建目录 " << mineDir << std::endl;
        return;
    }
    // 确保 Net 目录存在
    if (_mkdir(netDir.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "错误: 无法创建 Net 目录 " << netDir << std::endl;
        return;
    }
    // 确保 Dot 子目录存在
    if (_mkdir(dotDir.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "错误: 无法创建 Dot 子目录 " << dotDir << std::endl;
        return;
    }
    // 确保 Png 子目录存在
    if (_mkdir(pngDir.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "错误: 无法创建 Png 子目录 " << pngDir << std::endl;
        return;
    }

    // 从文件名提取基名（移除路径和扩展名）
    std::string baseName = filename;
    size_t slashPos = baseName.find_last_of("/\\");
    if (slashPos != std::string::npos)
        baseName = baseName.substr(slashPos + 1);
    size_t dotPos = baseName.find_last_of('.');
    if (dotPos != std::string::npos)
        baseName = baseName.substr(0, dotPos);

    std::string outputPath = dotDir + "/" + baseName + ".dot";
    std::ofstream file(outputPath);
    if (!file.is_open())
    {
        std::cerr << "错误: 无法创建文件 " << outputPath << std::endl;
        return;
    }

    if (design.modules.empty())
    {
        file << "digraph \"empty\" {\n}\n";
        file.close();
        return;
    }

    const RTLIL::Module &mod = design.modules.front();
    const std::string graphName = escapeLabel(mod.name);

    file << "digraph \"" << graphName << "\" {\n";
    file << "label=\"" << graphName << "\";\n";
    if (layout == "tb") {
        file << "rankdir=\"TB\";\n";
    } else if (layout == "neato") {
        file << "layout=\"neato\";\n";
        file << "splines=\"curved\";\n";
    } else if (layout == "ortho") {
        file << "rankdir=\"LR\";\n";
        file << "splines=\"ortho\";\n";
    } else {
        file << "rankdir=\"LR\";\n";
    }
    file << "remincross=true;\n";

    // 1) 收集 assign 别名：lhs <- rhs，用于折叠中间赋值节点
    std::unordered_map<std::string, std::string> alias;
    for (const auto &cell : mod.cells)
    {
        if (cell.type == "assign")
        {
            auto itL = cell.connections.find("lhs");
            auto itR = cell.connections.find("rhs");
            if (itL != cell.connections.end() && itR != cell.connections.end() && isInternalTempWire(itR->second))
            {
                alias[itR->second] = itL->second;
            }
        }
    }

    // 2) 标记被逻辑单元使用过的信号
    std::unordered_set<std::string> usedByLogic;
    for (const auto &cell : mod.cells)
    {
        if (cell.type == "assign")
            continue;
        for (const auto &conn : cell.connections)
        {
            usedByLogic.insert(canonicalSig(conn.second, alias));
        }
    }

    // 3) 收集逻辑单元
    std::vector<const RTLIL::Cell *> logicCells;
    for (const auto &cell : mod.cells)
    {
        // 仅隐藏“临时信号 -> lhs”的 assign，其余 assign 作为缓冲单元保留
        if (cell.type == "assign")
        {
            auto itR = cell.connections.find("rhs");
            if (itR != cell.connections.end() && isInternalTempWire(itR->second))
            {
                continue;
            }
        }
        logicCells.push_back(&cell);
    }

    std::unordered_map<const RTLIL::Cell *, int> cellOrigNo;
    for (size_t i = 0; i < logicCells.size(); ++i)
    {
        cellOrigNo[logicCells[i]] = static_cast<int>(i) + 1;
    }

    std::unordered_set<std::string> allSignals;
    std::unordered_set<std::string> producedSignals;
    std::unordered_set<std::string> consumedSignals;
    std::unordered_map<std::string, std::pair<const RTLIL::Cell *, std::string>> driver;
    std::unordered_map<std::string, std::vector<std::pair<const RTLIL::Cell *, std::string>>> consumers;

    for (const auto &w : mod.wires)
    {
        allSignals.insert(canonicalSig(w.name, alias));
    }

    for (const RTLIL::Cell *cell : logicCells)
    {
        for (const auto &conn : cell->connections)
        {
            std::string p = stripLeadingBackslash(conn.first);
            std::string sig = canonicalSig(conn.second, alias);
            allSignals.insert(sig);
            if (isOutputPortName(p))
            {
                producedSignals.insert(sig);
                driver[sig] = std::make_pair(cell, p);
            }
            else
            {
                consumedSignals.insert(sig);
                consumers[sig].push_back(std::make_pair(cell, p));
            }
        }
    }

    std::vector<std::string> internalSignals;
    std::vector<std::string> outputOnlySignals;
    std::vector<std::string> inputOnlySignals;
    std::vector<std::string> otherSignals;

    for (const std::string &s : allSignals)
    {
        bool produced = producedSignals.find(s) != producedSignals.end();
        bool consumed = consumedSignals.find(s) != consumedSignals.end();
        if (isInternalTempWire(s) && usedByLogic.find(s) == usedByLogic.end())
            continue;
        if (produced && consumed)
            internalSignals.push_back(s);
        else if (produced)
            outputOnlySignals.push_back(s);
        else if (consumed)
            inputOnlySignals.push_back(s);
        else
            otherSignals.push_back(s);
    }

    auto ascByLabel = [](const std::string &a, const std::string &b)
    {
        return stripLeadingBackslash(a) < stripLeadingBackslash(b);
    };
    auto descByLabel = [](const std::string &a, const std::string &b)
    {
        return stripLeadingBackslash(a) > stripLeadingBackslash(b);
    };

    std::sort(internalSignals.begin(), internalSignals.end(), ascByLabel);
    std::sort(outputOnlySignals.begin(), outputOnlySignals.end(), ascByLabel);
    std::sort(inputOnlySignals.begin(), inputOnlySignals.end(), descByLabel);
    std::sort(otherSignals.begin(), otherSignals.end(), ascByLabel);

    std::vector<std::string> orderedSignals;
    orderedSignals.insert(orderedSignals.end(), internalSignals.begin(), internalSignals.end());
    orderedSignals.insert(orderedSignals.end(), outputOnlySignals.begin(), outputOnlySignals.end());
    orderedSignals.insert(orderedSignals.end(), inputOnlySignals.begin(), inputOnlySignals.end());
    orderedSignals.insert(orderedSignals.end(), otherSignals.begin(), otherSignals.end());

    // 4) 输出信号节点
    std::unordered_map<std::string, std::string> sigNodeId;
    int nIdx = 3;
    for (const std::string &sig : orderedSignals)
    {
        std::string clean = stripLeadingBackslash(sig);
        std::string id = "n" + std::to_string(nIdx++);
        sigNodeId[sig] = id;

        bool internalLike = (producedSignals.find(sig) != producedSignals.end() &&
                             consumedSignals.find(sig) != consumedSignals.end());
        std::string shape = (isConstLiteral(clean) || internalLike) ? "diamond" : "octagon";
        file << id << " [ shape=" << shape
             << ", label=\"" << escapeLabel(clean) << "\", color=\"black\", fontcolor=\"black\"];\n";
    }

    auto ensureSigNode = [&](const std::string &rawSig) -> std::string
    {
        std::string sig = canonicalSig(rawSig, alias);
        auto it = sigNodeId.find(sig);
        if (it != sigNodeId.end())
            return it->second;

        std::string id = "n" + std::to_string(nIdx++);
        sigNodeId[sig] = id;
        std::string clean = stripLeadingBackslash(sig);
        std::string shape = isConstLiteral(clean) ? "diamond" : "octagon";
        file << id << " [ shape=" << shape
             << ", label=\"" << escapeLabel(clean) << "\", color=\"black\", fontcolor=\"black\"];\n";
        return id;
    };

    // 5) 点节点，按信号顺序编号，保证 test1 为 x0(内部), x1(输出)
    std::unordered_map<std::string, std::string> sigPointId;
    int xIdx = 0;
    for (const std::string &sig : orderedSignals)
    {
        if (producedSignals.find(sig) == producedSignals.end())
            continue;
        std::string pid = "x" + std::to_string(xIdx++);
        sigPointId[sig] = pid;
    }

    // 6) 输出 cell 节点（倒序，贴近目标）
    std::vector<const RTLIL::Cell *> orderedCells(logicCells.rbegin(), logicCells.rend());
    std::unordered_map<const RTLIL::Cell *, std::string> cellId;
    int cIdx = 11;
    for (const RTLIL::Cell *cell : orderedCells)
    {
        cellId[cell] = "c" + std::to_string(cIdx++);
    }

    for (const RTLIL::Cell *cell : orderedCells)
    {
        std::vector<std::string> inPorts;
        std::vector<std::string> outPorts;
        for (const auto &conn : cell->connections)
        {
            std::string p = stripLeadingBackslash(conn.first);
            if (isOutputPortName(p))
                outPorts.push_back(p);
            else
                inPorts.push_back(p);
        }

        std::sort(inPorts.begin(), inPorts.end(), [](const std::string &a, const std::string &b)
                  { return getPortIndex(a) < getPortIndex(b); });
        std::sort(outPorts.begin(), outPorts.end(), [](const std::string &a, const std::string &b)
                  { return getPortIndex(a) < getPortIndex(b); });

        const std::string &cid = cellId[cell];
        std::ostringstream rec;
        rec << "{{";
        for (size_t i = 0; i < inPorts.size(); ++i)
        {
            if (i)
                rec << "|";
            rec << "<p" << getPortIndex(inPorts[i]) << "> " << inPorts[i];
        }
        rec << "}|$" << cellOrigNo[cell] << "\\n"
            << cellDisplayType(cell->type) << "|{";
        for (size_t i = 0; i < outPorts.size(); ++i)
        {
            if (i)
                rec << "|";
            rec << "<p" << getPortIndex(outPorts[i]) << "> " << outPorts[i];
        }
        rec << "}}";

        file << cid << " [ shape=record, label=\"" << escapeLabel(rec.str()) << "\",  ];\n";
    }

    for (const std::string &sig : orderedSignals)
    {
        auto itPoint = sigPointId.find(sig);
        if (itPoint == sigPointId.end())
            continue;
        file << itPoint->second << " [shape=point, ];\n";
    }

    // 7) cell 输出端 -> x 节点
    for (const RTLIL::Cell *cell : orderedCells)
    {
        const std::string &cid = cellId[cell];
        for (const auto &conn : cell->connections)
        {
            std::string p = stripLeadingBackslash(conn.first);
            if (!isOutputPortName(p))
                continue;
            std::string sig = canonicalSig(conn.second, alias);
            std::string sid = ensureSigNode(sig);
            auto itPoint = sigPointId.find(sig);
            if (itPoint != sigPointId.end())
            {
                file << cid << ":p" << getPortIndex(p)
                     << ":e -> " << itPoint->second << ":w [color=\"black\", fontcolor=\"black\", label=\"\"];\n";
            }
            else
            {
                file << cid << ":p" << getPortIndex(p)
                     << ":e -> " << sid << ":w [color=\"black\", fontcolor=\"black\", label=\"\"];\n";
            }
        }
    }

    // 8) x 节点 -> 信号节点（按信号顺序）
    for (const std::string &sig : orderedSignals)
    {
        auto itPoint = sigPointId.find(sig);
        if (itPoint == sigPointId.end())
            continue;
        file << itPoint->second << ":e -> " << ensureSigNode(sig)
             << ":w [color=\"black\", fontcolor=\"black\", label=\"\"];\n";
    }

    // 9) 内部信号到消费者
    auto emitConsumers = [&](const std::vector<std::string> &sigs)
    {
        for (const std::string &sig : sigs)
        {
            auto itCons = consumers.find(sig);
            if (itCons == consumers.end())
                continue;

            auto cons = itCons->second;
            std::sort(cons.begin(), cons.end(), [&](const std::pair<const RTLIL::Cell *, std::string> &a, const std::pair<const RTLIL::Cell *, std::string> &b)
                      {
                if (cellId[a.first] != cellId[b.first]) return cellId[a.first] < cellId[b.first];
                return getPortIndex(a.second) < getPortIndex(b.second); });

            for (const auto &c : cons)
            {
                file << ensureSigNode(sig) << ":e -> " << cellId[c.first] << ":p" << getPortIndex(c.second)
                     << ":w [color=\"black\", fontcolor=\"black\", label=\"\"];\n";
            }
        }
    };

    emitConsumers(internalSignals);
    emitConsumers(inputOnlySignals);

    // 统计面板
    if (!statsLabel.empty()) {
        file << "  stats [shape=plaintext, fontname=\"Courier New\", label=\"" << escapeLabel(statsLabel) << "\"];\n";
    }

    file << "}\n";
    file.close();

    std::cout << "-> 成功导出 .dot 文件: " << outputPath << std::endl;

    // 生成 PNG 文件
    std::string pngFilename = pngDir + "/" + baseName + ".png";
    std::string dotCommand = "dot -Tpng \"" + outputPath + "\" -o \"" + pngFilename + "\"";
    // 先检查 dot 命令是否存在
    int checkResult = system("where dot >nul 2>&1");
    if (checkResult == 0)
    {
        int result = system(dotCommand.c_str());
        if (result == 0)
        {
            std::cout << "-> 成功生成 PNG 文件: " << pngFilename << std::endl;
        }
        else
        {
            std::cerr << "错误: PNG 生成失败。" << std::endl;
        }
    }
    else
    {
        std::cerr << "警告: Graphviz 未安装或不在 PATH 中，跳过 PNG 生成。请检查 PATH 设置。" << std::endl;
    }
}

// 优化前后对比图
void NetPlotter::exportToDotDiff(const RTLIL::Design& before, const RTLIL::Design& after,
    const std::string& filename)
{
    if (before.modules.empty() || after.modules.empty()) return;
    const RTLIL::Module& modB = before.modules[0];
    const RTLIL::Module& modA = after.modules[0];

    // 收集信号
    std::unordered_set<std::string> wiresB, wiresA;
    for (const auto& w : modB.wires) wiresB.insert(w.name);
    for (const auto& w : modA.wires) wiresA.insert(w.name);

    std::unordered_set<std::string> cellsB, cellsA;
    for (const auto& c : modB.cells) {
        for (const auto& conn : c.connections)
            if (conn.first == "Y" || conn.first == "Q" || conn.first == "lhs")
                cellsB.insert(conn.second);
    }
    for (const auto& c : modA.cells) {
        for (const auto& conn : c.connections)
            if (conn.first == "Y" || conn.first == "Q" || conn.first == "lhs")
                cellsA.insert(conn.second);
    }

    std::filesystem::create_directories(std::filesystem::path(filename).parent_path());

    std::string baseName = filename;
    size_t slashPos = baseName.find_last_of("/\\");
    if (slashPos != std::string::npos) baseName = baseName.substr(slashPos + 1);
    size_t dotPos = baseName.find_last_of('.');
    if (dotPos != std::string::npos) baseName = baseName.substr(0, dotPos);

    std::string outputPath = "Output/Diff/" + baseName + ".dot";
    _mkdir("Output/Diff");
    _mkdir("Output/Diff/Png");

    std::ofstream ofs(outputPath);
    if (!ofs.is_open()) return;

    auto esc = [](const std::string& s) -> std::string {
        std::string r;
        for (char c : s) { if (c == '"') r += "\\\""; else r += c; }
        return r;
    };

    ofs << "digraph Diff {\nrankdir=LR;\n";
    ofs << "  label=\"Optimization Diff\\n";
    ofs << "Red dashed=Removed, Green bold=Added, Gray=Unchanged\";\n";
    ofs << "  fontsize=10;\n";

    // 信号节点
    int nid = 0;
    std::vector<std::string> allSigs;
    for (auto& s : wiresB) allSigs.push_back(s);
    for (auto& s : wiresA) { if (!wiresB.count(s)) allSigs.push_back(s); }
    std::unordered_map<std::string, std::string> sigIds;

    for (const auto& sig : allSigs) {
        std::string id = "s" + std::to_string(nid++);
        sigIds[sig] = id;
        bool inB = wiresB.count(sig), inA = wiresA.count(sig);
        std::string color, style;
        if (!inB && inA) { color = "green"; style = "bold"; }
        else if (inB && !inA) { color = "red"; style = "dashed"; }
        else { color = "gray"; style = "solid"; }
        ofs << "  " << id << " [shape=ellipse, label=\"" << esc(sig)
            << "\", color=" << color << ", style=" << style << ", fontcolor=" << color << "];\n";
    }

    // Cell 节点 — 先画被移除的 cells (红色虚线), 再画 after 中的 cells (绿色/灰色)
    int cid = 0;

    // 1) 被优化移除的 cells: 在 before 中存在但 after 中不存在
    for (const auto& cell : modB.cells) {
        std::string out;
        for (const auto& conn : cell.connections)
            if (conn.first == "Y" || conn.first == "Q" || conn.first == "lhs") { out = conn.second; break; }

        if (cellsA.count(out)) continue; // 仍在 after 中 → 不是被移除的

        std::string cellId = "c" + std::to_string(cid++);
        ofs << "  " << cellId << " [shape=box, label=\"" << esc(cell.type)
            << "\", color=red, style=dashed, fontcolor=red];\n";

        for (const auto& conn : cell.connections) {
            if (conn.first == "Y" || conn.first == "Q" || conn.first == "lhs") continue;
            auto it = sigIds.find(conn.second);
            if (it != sigIds.end())
                ofs << "  " << it->second << " -> " << cellId << " [color=red];\n";
        }
        auto itOut = sigIds.find(out);
        if (!out.empty() && itOut != sigIds.end())
            ofs << "  " << cellId << " -> " << itOut->second << " [color=red];\n";
    }

    // 2) after 中的 cells: 新增=绿色加粗, 未变=灰色实线
    for (const auto& cell : modA.cells) {
        std::string out;
        for (const auto& conn : cell.connections)
            if (conn.first == "Y" || conn.first == "lhs") { out = conn.second; break; }

        std::string cellId = "c" + std::to_string(cid++);
        bool isNew = !cellsB.count(out);
        std::string color = isNew ? "green" : "gray";
        std::string style = isNew ? "bold" : "solid";
        ofs << "  " << cellId << " [shape=box, label=\"" << esc(cell.type)
            << "\", color=" << color << ", style=" << style << ", fontcolor=" << color << "];\n";

        for (const auto& conn : cell.connections) {
            if (conn.first == "Y" || conn.first == "lhs") continue;
            auto it = sigIds.find(conn.second);
            if (it != sigIds.end())
                ofs << "  " << it->second << " -> " << cellId << " [color=" << color << "];\n";
        }
        auto itOut = sigIds.find(out);
        if (!out.empty() && itOut != sigIds.end())
            ofs << "  " << cellId << " -> " << itOut->second << " [color=" << color << "];\n";
    }

    ofs << "}\n";
    ofs.close();

    std::cout << "Diff DOT 导出: " << outputPath << "\n";

    std::string pngPath = "Output/Diff/Png/" + baseName + ".png";
    std::ostringstream dotCmd;
    dotCmd << "dot -Tpng \"" << outputPath << "\" -o \"" << pngPath << "\"";
    if (system("where dot >nul 2>&1") == 0) {
        if (system(dotCmd.str().c_str()) == 0)
            std::cout << "Diff PNG 生成: " << pngPath << "\n";
    }
}