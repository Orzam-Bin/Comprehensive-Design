#include "ast-to-rtl.h"
#include <unordered_map>
#include <algorithm>

RTLIL::Design AstToRtl::convert(std::unique_ptr<ASTNode> root) {
    RTLIL::Design design;
    if (!root) return design;

    // 处理多个模块：如果根节点是 module，直接处理；否则遍历子节点
    if (root->type == "module") {
        processModule(root.get(), design);
    }
    else {
        // 假设所有子节点都是模块声明或赋值（隐式模块）
        bool hasModule = false;
        for (const auto& child : root->children) {
            if (child->type == "module") {
                processModule(child.get(), design);
                hasModule = true;
            }
        }
        // 如果没有模块节点，则将整个 AST 视为一个匿名模块
        if (!hasModule) {
            RTLIL::Module module;
            module.name = "top";
            processAssignments(root.get(), module);
            design.modules.push_back(module);
        }
    }
    return design;
}

void AstToRtl::exportToIL(const RTLIL::Design& design, const std::string& filename) {
    const std::string outputDir = "Output";

    // 确保 output 目录存在
    if (_mkdir(outputDir.c_str()) != 0 && errno != EEXIST) {
        std::cerr << "导出失败: 无法创建输出目录 " << outputDir << std::endl;
        return;
    }

    // 仅保留文件名（去路径、去扩展名），统一输出到 output/*.il
    std::string baseName = filename;
    size_t slashPos = baseName.find_last_of("/\\");
    if (slashPos != std::string::npos) {
        baseName = baseName.substr(slashPos + 1);
    }
    size_t dotPos = baseName.find_last_of('.');
    if (dotPos != std::string::npos) {
        baseName = baseName.substr(0, dotPos);
    }

    std::string outputPath = outputDir + "/" + baseName + ".il";

    std::ofstream file(outputPath);
    if (!file.is_open()) {
        std::cerr << "导出失败: 无法创建文件 " << outputPath << std::endl;
        return;
    }

    file << "autoidx 1\n";

    for (const auto& mod : design.modules) {
        file << "module \\" << mod.name << "\n";

        for (const auto& wire : mod.wires) {
            file << "  wire \\" << wire.name << "\n";
        }

        int cellCounter = 0;
        for (const auto& cell : mod.cells) {
            // "assign" 在原版 Yosys 中的标准表示为 "$_BUF_" (Buffer)
            std::string type = (cell.type == "assign") ? "$_BUF_" : ("$" + cell.type);

            file << "  cell " << type << " $my_cell_" << cellCounter++ << "\n";
            // 新增：输出参数
            for (const auto& param : cell.parameters) {
                file << "    parameter " << param.first << " " << param.second << "\n";
            }
            for (const auto& conn : cell.connections) {
                // 将左右值别名映射回标准的 A B Y 端口
                std::string port = (conn.first == "lhs") ? "\\Y" : (conn.first == "rhs" ? "\\A" : "\\" + conn.first);
                file << "    connect " << port << " " << formatSig(conn.second) << "\n";
            }
            file << "  end\n";
        }
        file << "end\n";
    }

    file.close();
    std::cout << "-> 成功生成 Yosys 兼容网表: " << outputPath << std::endl;
}

void AstToRtl::exportToDot(const RTLIL::Design& design, const std::string& filename) {
    const std::string outputDir = "Output";

    // 确保 output 目录存在
    if (_mkdir(outputDir.c_str()) != 0 && errno != EEXIST) {
        std::cerr << "导出失败: 无法创建输出目录 " << outputDir << std::endl;
        return;
    }

    // 基名处理（去路径和扩展名）
    std::string baseName = filename;
    size_t slashPos = baseName.find_last_of("/\\");
    if (slashPos != std::string::npos) baseName = baseName.substr(slashPos + 1);
    size_t dotPos = baseName.find_last_of('.');
    if (dotPos != std::string::npos) baseName = baseName.substr(0, dotPos);

    std::string outputPath = outputDir + "/" + baseName + ".dot";
    std::ofstream file(outputPath);
    if (!file.is_open()) {
        std::cerr << "导出失败: 无法创建文件 " << outputPath << std::endl;
        return;
    }

    // 简单的 label 转义
    auto escapeLabel = [](const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (char c : s) {
            if (c == '"') out += "\\\"";
            else if (c == '\\') out += '\\', out += '\\'; // 双写反斜杠，避免混淆
            else out += c;
        }
        return out;
        };

    file << "digraph G {\n";
    file << "  rankdir=LR;\n";
    file << "  node [fontname=\"Helvetica\"];\n";

    int moduleIdx = 0;
    for (const auto& mod : design.modules) {
        file << "  subgraph cluster_" << moduleIdx << " {\n";
        file << "    label=\"" << escapeLabel(mod.name) << "\";\n";
        file << "    color=black;\n";

        // 创建 signal 节点 map（信号名 -> 节点id）
        std::unordered_map<std::string, std::string> sigNode;
        int wireIdx = 0;
        for (const auto& w : mod.wires) {
            std::string nodeId = "m" + std::to_string(moduleIdx) + "_w" + std::to_string(wireIdx++);
            sigNode[w.name] = nodeId;
            file << "    " << nodeId << " [label=\"" << escapeLabel(w.name) << "\", shape=oval];\n";
        }

        // cells 节点
        int cellIdx = 0;
        for (const auto& cell : mod.cells) {
            std::string cellId = "m" + std::to_string(moduleIdx) + "_c" + std::to_string(cellIdx);
            // 构造 cell 标签：类型 + 参数
            std::ostringstream lbl;
            lbl << cell.type;
            if (!cell.parameters.empty()) {
                lbl << "\\n";
                bool first = true;
                for (const auto& p : cell.parameters) {
                    if (!first) lbl << ", ";
                    lbl << p.first << "=" << p.second;
                    first = false;
                }
            }
            file << "    " << cellId << " [label=\"" << escapeLabel(lbl.str()) << "\", shape=box];\n";

            // 连接：决定端口是输入还是输出
            for (const auto& conn : cell.connections) {
                std::string port = conn.first;
                std::string sig = conn.second;

                // 若信号是数字常量，单独创建 const 节点
                std::string sigNodeId;
                if (isPureNumber(sig)) {
                    std::string constId = "m" + std::to_string(moduleIdx) + "_const_" + sig;
                    // 去掉可能重复定义（检查 map）
                    if (sigNode.find(constId) == sigNode.end()) {
                        // 将 constId 放入 sigNode map 以避免重复输出
                        sigNode[constId] = constId;
                        file << "    " << constId << " [label=\"" << escapeLabel(sig) << "\", shape=diamond];\n";
                    }
                    sigNodeId = constId;
                }
                else {
                    // 如果没有预先注册该 signal（例如临时信号），创建节点
                    auto it = sigNode.find(sig);
                    if (it == sigNode.end()) {
                        std::string genId = "m" + std::to_string(moduleIdx) + "_s_" + std::to_string((int)sigNode.size());
                        sigNode[sig] = genId;
                        file << "    " << genId << " [label=\"" << escapeLabel(sig) << "\", shape=oval];\n";
                        sigNodeId = genId;
                    }
                    else {
                        sigNodeId = it->second;
                    }
                }

                // 端口映射规则：将 "Y" / "lhs" 视作 cell 输出，其它视作输入
                bool isOutput = false;
                if (port == "Y" || port == "\\Y" || port == "lhs") isOutput = true;
                // 也把常见 rhs 映射为输入
                if (isOutput) {
                    file << "    " << cellId << " -> " << sigNodeId << " [label=\"" << escapeLabel(port) << "\"];\n";
                }
                else {
                    file << "    " << sigNodeId << " -> " << cellId << " [label=\"" << escapeLabel(port) << "\"];\n";
                }
            }

            ++cellIdx;
        }

        file << "  }\n"; // end subgraph
        ++moduleIdx;
    }

    file << "}\n";
    file.close();

    std::cout << "-> 成功生成 .dot 文件: " << outputPath << std::endl;
}

std::string AstToRtl::genTemp() {
    return "tmp_" + std::to_string(tempCounter++);
}

void AstToRtl::addWire(RTLIL::Module& module, const std::string& name) {
    if (wireSet.find(name) == wireSet.end()) {
        module.wires.push_back({ name });
        wireSet.insert(name);
    }
}

std::string AstToRtl::buildExpr(ASTNode* node, RTLIL::Module& module) {
    if (node->type == "var") {
        // 变量节点：确保变量已添加到 wires
        addWire(module, node->value);
        return node->value;
    }
    else if (node->type == "number") {
        return node->value; // 直接返回数字字符串
    }
    else if (node->type == "bit_select") {
        // 位选择：如 a[7:4]，生成 $_SLICE_ cell
        std::string baseSig = buildExpr(node->children[0].get(), module);
        std::string outSig = genTemp();
        addWire(module, outSig);

        RTLIL::Cell sliceCell;
        sliceCell.type = "$_SLICE_";
        sliceCell.connections["A"] = baseSig;
        sliceCell.connections["Y"] = outSig;
        sliceCell.parameters["OFFSET"] = std::to_string(node->lsb);
        sliceCell.parameters["Y_WIDTH"] = std::to_string(node->msb - node->lsb + 1);
        module.cells.push_back(sliceCell);

        return outSig;
    }
    else if (node->type == "concat") {
        // 位拼接：如 {a, b}，生成 $_CONCAT_ cell（假设两个元素）
        if (node->children.size() == 2) {
            std::string sigA = buildExpr(node->children[0].get(), module);
            std::string sigB = buildExpr(node->children[1].get(), module);
            std::string outSig = genTemp();
            addWire(module, outSig);

            RTLIL::Cell concatCell;
            concatCell.type = "$_CONCAT_";
            concatCell.connections["A"] = sigA;
            concatCell.connections["B"] = sigB;
            concatCell.connections["Y"] = outSig;
            module.cells.push_back(concatCell);

            return outSig;
        }
        else {
            throw std::runtime_error("Unsupported: concat with more than 2 elements not implemented");
        }
    }
    else if (node->type == "op") {
        // 操作符节点
        std::string op = node->value;
        std::vector<std::string> operands;
        for (const auto& child : node->children) {
            operands.push_back(buildExpr(child.get(), module));
        }

        // 根据操作符创建 Cell
        RTLIL::Cell cell;
        if (op == "&") {
            cell.type = "and";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "|") {
            cell.type = "or";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "!") {
            cell.type = "not";
            if (operands.size() >= 1) {
                cell.connections["A"] = operands[0];
            }
        }
        else if (op == "+") {
            cell.type = "add";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "-") {
            cell.type = "sub";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "*") {
            cell.type = "mul";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "/") {
            cell.type = "div";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "^") {
            cell.type = "xor";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "==") {
            cell.type = "eq";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "<<") {
            cell.type = "shl";
            if (operands.size() >= 2) {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else {
            throw std::runtime_error("Unsupported operator: " + op);
        }

        // 生成临时输出信号
        std::string outSig = genTemp();
        cell.connections["Y"] = outSig;
        module.cells.push_back(cell);
        addWire(module, outSig);
        return outSig;
    }
    return "";
}

void AstToRtl::processModule(ASTNode* moduleNode, RTLIL::Design& design) {
    if (!moduleNode || moduleNode->type != "module") return;

    RTLIL::Module module;
    module.name = moduleNode->value.empty() ? "anonymous" : moduleNode->value;

    // 重置临时计数器及 wire 集合（每个模块独立）
    tempCounter = 0;
    wireSet.clear();

    // 先收集所有变量（var 节点）
    collectVars(moduleNode, module);

    // 处理模块内的子节点（如 input、output、assign）
    for (const auto& child : moduleNode->children) {
        if (child->type == "input" || child->type == "output") {
            // 端口声明：将端口作为 wire 处理（已在 collectVars 中处理）
        }
        else if (child->type == "assign") {
            processAssign(child.get(), module);
        }
    }

    design.modules.push_back(module);
}

void AstToRtl::collectVars(ASTNode* node, RTLIL::Module& module) {
    if (!node) return;
    if (node->type == "var") {
        addWire(module, node->value);
    }
    for (const auto& child : node->children) {
        collectVars(child.get(), module);
    }
}

void AstToRtl::processAssign(ASTNode* assignNode, RTLIL::Module& module) {
    if (!assignNode || assignNode->type != "assign" || assignNode->children.empty()) return;

    // 从 value 中提取等号左边的目标变量
    std::string lhsName = assignNode->value;
    addWire(module, lhsName);

    // 右值表达式是第一个子节点
    ASTNode* rhs = assignNode->children[0].get();
    std::string rhsSignal = buildExpr(rhs, module);
    if (rhsSignal.empty()) return;

    RTLIL::Cell assignCell;
    assignCell.type = "assign";
    assignCell.connections["lhs"] = lhsName;
    assignCell.connections["rhs"] = rhsSignal;
    module.cells.push_back(assignCell);
}

void AstToRtl::processAssignments(ASTNode* root, RTLIL::Module& module) {
    tempCounter = 0;
    wireSet.clear();
    collectVars(root, module);
    for (const auto& child : root->children) {
        if (child->type == "assign") {
            processAssign(child.get(), module);
        }
    }
}

bool AstToRtl::isPureNumber(const std::string& str) {
    if (str.empty()) return false;
    for (char c : str) {
        if (!std::isdigit(c)) return false;
    }
    return true;
}

std::string AstToRtl::formatSig(const std::string& sig) {
    if (isPureNumber(sig)) {
        if (sig == "0") return "1'0";
        if (sig == "1") return "1'1";
        return "32'" + sig; // 多位宽数字降级处理
    }
    return "\\" + sig;
}