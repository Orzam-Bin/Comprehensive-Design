#include "ast-to-rtl.h"
#include <unordered_map>
#include <algorithm>
#include <cctype>

RTLIL::Design AstToRtl::convert(std::unique_ptr<ASTNode> root)
{
    RTLIL::Design design;
    if (!root)
        return design;

    // 处理多个模块：如果根节点是 module，直接处理；否则遍历子节点
    if (root->type == "module")
    {
        processModule(root.get(), design);
    }
    else
    {
        // 假设所有子节点都是模块声明或赋值（隐式模块）
        bool hasModule = false;
        for (const auto &child : root->children)
        {
            if (child->type == "module")
            {
                processModule(child.get(), design);
                hasModule = true;
            }
        }
        // 如果没有模块节点，则将整个 AST 视为一个匿名模块
        if (!hasModule)
        {
            RTLIL::Module module;
            module.name = "top";
            processAssignments(root.get(), module);
            design.modules.push_back(module);
        }
    }
    return design;
}

void AstToRtl::exportToIL(const RTLIL::Design &design, const std::string &filename)
{
    const std::string outputRoot = "Output";
    const std::string mineSub = "Mine";
    const std::string ilSub = "IL";
    const std::string ilDir = outputRoot + "/" + mineSub + "/" + ilSub;

    // 确保 output 根目录存在
    if (_mkdir(outputRoot.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "导出失败: 无法创建输出目录 " << outputRoot << std::endl;
        return;
    }
    // 确保 Mine 子目录存在
    if (_mkdir((outputRoot + "/" + mineSub).c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "导出失败: 无法创建 Mine 子目录 " << outputRoot << "/" << mineSub << std::endl;
        return;
    }
    // 确保 IL 子目录存在
    if (_mkdir(ilDir.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "导出失败: 无法创建 IL 子目录 " << ilDir << std::endl;
        return;
    }

    // 仅保留文件名（去路径、去扩展名），统一输出到 Output/Mine/IL/*.il
    std::string baseName = filename;
    size_t slashPos = baseName.find_last_of("/\\");
    if (slashPos != std::string::npos)
    {
        baseName = baseName.substr(slashPos + 1);
    }
    size_t dotPos = baseName.find_last_of('.');
    if (dotPos != std::string::npos)
    {
        baseName = baseName.substr(0, dotPos);
    }

    std::string outputPath = ilDir + "/" + baseName + ".il";

    std::ofstream file(outputPath);
    if (!file.is_open())
    {
        std::cerr << "导出失败: 无法创建文件 " << outputPath << std::endl;
        return;
    }

    file << "autoidx 1\n";

    for (const auto &mod : design.modules)
    {
        file << "module \\" << mod.name << "\n";

        for (const auto &wire : mod.wires)
        {
            file << "  wire \\" << wire.name << "\n";
        }

        int cellCounter = 0;
        for (const auto &cell : mod.cells)
        {
            // "assign" 在原版 Yosys 中的标准表示为 "$_BUF_" (Buffer)
            std::string type = cell.type;
            if (type == "assign")
            {
                type = "$_BUF_";
            }
            else if (type.empty() || type.front() != '$')
            {
                type = "$" + type;
            }

            file << "  cell " << type << " $my_cell_" << cellCounter++ << "\n";
            // 新增：输出参数
            for (const auto &param : cell.parameters)
            {
                file << "    parameter " << param.first << " " << param.second << "\n";
            }
            for (const auto &conn : cell.connections)
            {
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

std::string AstToRtl::genTemp()
{
    return "tmp_" + std::to_string(tempCounter++);
}

void AstToRtl::addWire(RTLIL::Module &module, const std::string &name)
{
    if (wireSet.find(name) == wireSet.end())
    {
        module.wires.push_back({name});
        wireSet.insert(name);
    }
}

std::string AstToRtl::buildExpr(ASTNode *node, RTLIL::Module &module)
{
    if (node->type == "var")
    {
        // 变量节点：确保变量已添加到 wires
        addWire(module, node->value);
        return node->value;
    }
    else if (node->type == "number")
    {
        return node->value; // 直接返回数字字符串
    }
    else if (node->type == "bit_select")
    {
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
    else if (node->type == "concat")
    {
        // 位拼接：如 {a, b}，生成 $_CONCAT_ cell（假设两个元素）
        if (node->children.size() == 2)
        {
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
        else
        {
            throw std::runtime_error("Unsupported: concat with more than 2 elements not implemented");
        }
    }
    else if (node->type == "op")
    {
        // 操作符节点
        std::string op = node->value;
        std::vector<std::string> operands;
        for (const auto &child : node->children)
        {
            operands.push_back(buildExpr(child.get(), module));
        }

        // 根据操作符创建 Cell
        RTLIL::Cell cell;
        if (op == "&")
        {
            cell.type = "$and";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "|")
        {
            cell.type = "$or";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "!")
        {
            cell.type = "$not";
            if (operands.size() >= 1)
            {
                cell.connections["A"] = operands[0];
            }
        }
        else if (op == "~")
        {
            // 新增：按位取反（单目运算）支持
            cell.type = "$not";
            if (operands.size() >= 1)
            {
                cell.connections["A"] = operands[0];
            }
        }
        else if (op == "neg")
        {
            // 一元负号：实现为 0 - operand
            cell.type = "$sub";
            cell.connections["A"] = "0";
            if (operands.size() >= 1)
            {
                cell.connections["B"] = operands[0];
            }
        }
        else if (op == "+")
        {
            cell.type = "$add";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "-")
        {
            cell.type = "$sub";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "*")
        {
            cell.type = "$mul";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "/")
        {
            cell.type = "$div";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "^")
        {
            // 支持二元异或以及一元归约异或的兼容处理
            if (operands.size() == 1)
            {
                // 归约异或（single operand）：使用名为 "redxor" 的单端口单元表示归约
                cell.type = "$redxor";
                cell.connections["A"] = operands[0];
            }
            else
            {
                cell.type = "$xor";
                if (operands.size() >= 2)
                {
                    cell.connections["A"] = operands[0];
                    cell.connections["B"] = operands[1];
                }
            }
        }
        else if (op == "==")
        {
            cell.type = "$eq";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "!=")
        {
            cell.type = "$ne";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == ">")
        {
            cell.type = "$gt";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "<")
        {
            cell.type = "$lt";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == ">=")
        {
            cell.type = "$ge";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "<=")
        {
            cell.type = "$le";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "<<")
        {
            cell.type = "$shl";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == ">>")
        {
            cell.type = "$shr";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
            }
        }
        else if (op == "?:")
        {
            // 三元运算： condition ? trueExpr : falseExpr
            // AST 中 children 顺序为 [condition, trueExpr, falseExpr]
            if (operands.size() >= 3)
            {
                cell.type = "$mux";
                // 对应 Yosys $mux 端口： S (select), A (true), B (false), Y (out)
                cell.connections["S"] = operands[0];
                cell.connections["A"] = operands[1];
                cell.connections["B"] = operands[2];
            }
            else
            {
                throw std::runtime_error("Unsupported ternary operator: insufficient operands");
            }
        }
        else
        {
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

void AstToRtl::processModule(ASTNode *moduleNode, RTLIL::Design &design)
{
    if (!moduleNode || moduleNode->type != "module")
        return;

    RTLIL::Module module;
    module.name = moduleNode->value.empty() ? "anonymous" : moduleNode->value;

    // 重置临时计数器及 wire 集合（每个模块独立）
    tempCounter = 0;
    wireSet.clear();

    // 先收集所有变量（var 节点）
    collectVars(moduleNode, module);

    // 处理模块内的子节点（如 input、output、assign）
    for (const auto &child : moduleNode->children)
    {
        if (child->type == "input" || child->type == "output")
        {
            // 端口声明：将端口作为 wire 处理（已在 collectVars 中处理）
        }
        else if (child->type == "assign")
        {
            processAssign(child.get(), module);
        }
    }

    design.modules.push_back(module);
}

void AstToRtl::collectVars(ASTNode *node, RTLIL::Module &module)
{
    if (!node)
        return;
    if (node->type == "var" ||
        node->type == "input" ||
        node->type == "output" ||
        node->type == "wire" ||
        node->type == "reg")
    {
        addWire(module, node->value);
    }
    for (const auto &child : node->children)
    {
        collectVars(child.get(), module);
    }
}

void AstToRtl::processAssign(ASTNode *assignNode, RTLIL::Module &module)
{
    if (!assignNode || assignNode->type != "assign" || assignNode->children.empty())
        return;

    // 从 value 中提取等号左边的目标变量
    std::string lhsName = assignNode->value;
    addWire(module, lhsName);

    // 右值表达式是第一个子节点
    ASTNode *rhs = assignNode->children[0].get();
    std::string rhsSignal = buildExpr(rhs, module);
    if (rhsSignal.empty())
        return;

    RTLIL::Cell assignCell;
    assignCell.type = "assign";
    assignCell.connections["lhs"] = lhsName;
    assignCell.connections["rhs"] = rhsSignal;
    module.cells.push_back(assignCell);
}

void AstToRtl::processAssignments(ASTNode *root, RTLIL::Module &module)
{
    tempCounter = 0;
    wireSet.clear();
    collectVars(root, module);
    for (const auto &child : root->children)
    {
        if (child->type == "assign")
        {
            processAssign(child.get(), module);
        }
    }
}

bool AstToRtl::isPureNumber(const std::string &str)
{
    if (str.empty())
        return false;
    for (char c : str)
    {
        if (!std::isdigit(c))
            return false;
    }
    return true;
}

// 判断字符串是否为 Verilog 常量（纯十进制 或 N'[bBdDoOhH]XXX 格式）
static bool isVerilogConstant(const std::string &s)
{
    if (s.empty()) return false;
    // 纯十进制数字
    bool allDigits = true;
    for (char c : s)
        if (!std::isdigit(static_cast<unsigned char>(c))) { allDigits = false; break; }
    if (allDigits) return true;
    // Verilog 格式：位宽'基数+数值，如 8'b00001111, 32'hDEAD, 1'b0
    size_t q = s.find('\'');
    if (q != std::string::npos && q > 0 && q + 2 < s.size())
    {
        for (size_t i = 0; i < q; i++)
            if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
        char base = std::tolower(static_cast<unsigned char>(s[q + 1]));
        if (base == 'b' || base == 'h' || base == 'd' || base == 'o')
            return true;
    }
    return false;
}

std::string AstToRtl::formatSig(const std::string &sig)
{
    if (isVerilogConstant(sig))
    {
        // 常量值不加反斜杠前缀，让 Yosys 识别为内联常量
        if (sig == "0") return "1'0";
        if (sig == "1") return "1'1";
        return sig;
    }
    return "\\" + sig;
}
