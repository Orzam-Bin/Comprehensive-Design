#include "net.h"
#include <direct.h>
#include <cerrno>
#include <fstream>
#include <sstream>
#include <iostream>
#include <unordered_map>

void NetPlotter::exportToDot(const RTLIL::Design & design, const std::string & filename) {
    const std::string outputRoot = "Output";
    const std::string netSub = "Net";
    const std::string dotSub = "Dot";
    const std::string pngSub = "Png";
    const std::string netDir = outputRoot + "/" + netSub;
    const std::string dotDir = netDir + "/" + dotSub;
    const std::string pngDir = netDir + "/" + pngSub;

    // 确保 output 目录存在
    if (_mkdir(outputRoot.c_str()) != 0 && errno != EEXIST) {
        std::cerr << "错误: 无法创建目录 " << outputRoot << std::endl;
        return;
    }
    // 确保 Net 目录存在
    if (_mkdir(netDir.c_str()) != 0 && errno != EEXIST) {
        std::cerr << "错误: 无法创建 Net 目录 " << netDir << std::endl;
        return;
    }
    // 确保 Dot 子目录存在
    if (_mkdir(dotDir.c_str()) != 0 && errno != EEXIST) {
        std::cerr << "错误: 无法创建 Dot 子目录 " << dotDir << std::endl;
        return;
    }
    // 确保 Png 子目录存在
    if (_mkdir(pngDir.c_str()) != 0 && errno != EEXIST) {
        std::cerr << "错误: 无法创建 Png 子目录 " << pngDir << std::endl;
        return;
    }

    // 从文件名提取基名（移除路径和扩展名）
    std::string baseName = filename;
    size_t slashPos = baseName.find_last_of("/\\");
    if (slashPos != std::string::npos) baseName = baseName.substr(slashPos + 1);
    size_t dotPos = baseName.find_last_of('.');
    if (dotPos != std::string::npos) baseName = baseName.substr(0, dotPos);

    std::string outputPath = dotDir + "/" + baseName + ".dot";
    std::ofstream file(outputPath);
    if (!file.is_open()) {
        std::cerr << "错误: 无法创建文件 " << outputPath << std::endl;
        return;
    }

    auto escapeLabel = [](const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (char c : s) {
            if (c == '"') out += "\\\"";
            else if (c == '\\') out += "\\\\";
            else out += c;
        }
        return out;
        };

    auto stripLeadingBackslash = [](const std::string& s) {
        if (!s.empty() && s[0] == '\\') return s.substr(1);
        return s;
        };

    auto isPureNumber = [](const std::string& str) {
        if (str.empty()) return false;
        for (char c : str) {
            if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        }
        return true;
        };

    file << "digraph G {\n";
    file << "  rankdir=LR;\n";
    file << "  node [fontname=\"Helvetica\"];\n";

    int moduleIdx = 0;
    for (const auto& mod : design.modules) {
        file << "  subgraph cluster_" << moduleIdx << " {\n";
        file << "    label=\"" << escapeLabel(mod.name) << "\";\n";
        file << "    color=black;\n";
        file << "    style=rounded;\n";

        // 信号节点映射：信号名 -> 节点id
        // 常量节点映射：值 -> 常量节点id
        std::unordered_map<std::string, std::string> sigNode;
        std::unordered_map<std::string, std::string> constNode;

        int wireIdx = 0;
        for (const auto& w : mod.wires) {
            std::string nodeId = "m" + std::to_string(moduleIdx) + "_w" + std::to_string(wireIdx++);
            sigNode[w.name] = nodeId;
            file << "    " << nodeId << " [label=\"" << escapeLabel(w.name) << "\", shape=oval];\n";
        }

        int cellIdx = 0;
        int extraSigIdx = 0;
        int constIdx = 0;
        for (const auto& cell : mod.cells) {
            std::string cellId = "m" + std::to_string(moduleIdx) + "_c" + std::to_string(cellIdx);
            std::ostringstream lbl;
            lbl << cell.type;
            if (!cell.parameters.empty()) {
                lbl << "\n";
                bool first = true;
                for (const auto& p : cell.parameters) {
                    if (!first) lbl << ", ";
                    lbl << p.first << "=" << p.second;
                    first = false;
                }
            }
            file << "    " << cellId << " [label=\"" << escapeLabel(lbl.str()) << "\", shape=box];\n";

            for (const auto& conn : cell.connections) {
                std::string port = conn.first;
                std::string sig = conn.second;
                std::string sigNodeId;

                if (isPureNumber(sig)) {
                    auto itc = constNode.find(sig);
                    if (itc == constNode.end()) {
                        sigNodeId = "m" + std::to_string(moduleIdx) + "_const_" + std::to_string(constIdx++);
                        constNode[sig] = sigNodeId;
                        file << "    " << sigNodeId << " [label=\"" << escapeLabel(sig) << "\", shape=diamond];\n";
                    }
                    else {
                        sigNodeId = itc->second;
                    }
                }
                else {
                    auto its = sigNode.find(sig);
                    if (its == sigNode.end()) {
                        sigNodeId = "m" + std::to_string(moduleIdx) + "_s_" + std::to_string(extraSigIdx++);
                        sigNode[sig] = sigNodeId;
                        file << "    " << sigNodeId << " [label=\"" << escapeLabel(sig) << "\", shape=oval];\n";
                    }
                    else {
                        sigNodeId = its->second;
                    }
                }

                std::string portStripped = stripLeadingBackslash(port);
                bool isOutput = (portStripped == "Y" || portStripped == "lhs" || portStripped == "Q");

                if (isOutput) {
                    file << "    " << cellId << " -> " << sigNodeId << " [label=\"" << escapeLabel(portStripped) << "\"];\n";
                }
                else {
                    file << "    " << sigNodeId << " -> " << cellId << " [label=\"" << escapeLabel(portStripped) << "\"];\n";
                }
            }

            ++cellIdx;
        }

        file << "  }\n";
        ++moduleIdx;
    }

    file << "}\n";
    file.close();

    std::cout << "-> 成功导出 .dot 文件: " << outputPath << std::endl;

    // 生成 PNG 文件
    std::string pngFilename = pngDir + "/" + baseName + ".png";
    std::string dotCommand = "dot -Tpng \"" + outputPath + "\" -o \"" + pngFilename + "\"";
    // 先检查 dot 命令是否存在
    int checkResult = system("where dot >nul 2>&1");
    if (checkResult == 0) {
        int result = system(dotCommand.c_str());
        if (result == 0) {
            std::cout << "-> 成功生成 PNG 文件: " << pngFilename << std::endl;
        } else {
            std::cerr << "错误: PNG 生成失败。" << std::endl;
        }
    } else {
        std::cerr << "警告: Graphviz 未安装或不在 PATH 中，跳过 PNG 生成。请检查 PATH 设置。" << std::endl;
    }
}