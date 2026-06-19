#include "ast-to-rtl.h"
#include <unordered_map>
#include <algorithm>
#include <cctype>
#include <string>
#include <stdexcept>

// 前向声明
static bool isVerilogConstant(const std::string &s);

RTLIL::Design AstToRtl::convert(std::unique_ptr<ASTNode> root)
{
    RTLIL::Design design;
    if (!root)
        return design;

    if (root->type == "module")
    {
        processModule(root.get(), design);
    }
    else
    {
        bool hasModule = false;
        for (const auto &child : root->children)
        {
            if (child->type == "module")
            {
                processModule(child.get(), design);
                hasModule = true;
            }
        }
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

    if (_mkdir(outputRoot.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "导出失败: 无法创建输出目录 " << outputRoot << std::endl;
        return;
    }
    if (_mkdir((outputRoot + "/" + mineSub).c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "导出失败: 无法创建 Mine 子目录 " << outputRoot << "/" << mineSub << std::endl;
        return;
    }
    if (_mkdir(ilDir.c_str()) != 0 && errno != EEXIST)
    {
        std::cerr << "导出失败: 无法创建 IL 子目录 " << ilDir << std::endl;
        return;
    }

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
            file << "  wire width " << wire.width << " \\" << wire.name << "\n";
        }

        int cellCounter = 0;
        for (const auto &cell : mod.cells)
        {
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
            for (const auto &param : cell.parameters)
            {
                file << "    parameter " << param.first << " " << param.second << "\n";
            }
            for (const auto &conn : cell.connections)
            {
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

void AstToRtl::addWire(RTLIL::Module &module, const std::string &name, int width)
{
    if (wireSet.find(name) == wireSet.end())
    {
        RTLIL::Wire w;
        w.name = name;
        w.width = width;
        module.wires.push_back(w);
        wireSet.insert(name);
        wireWidthMap[name] = width;
    }
    else if (width > 1 && wireWidthMap[name] < width)
    {
        wireWidthMap[name] = width;
        for (auto &w : module.wires)
            if (w.name == name)
                w.width = width;
    }
}

int AstToRtl::parseConstWidth(const std::string &s) const
{
    if (s.empty()) return 1;
    bool allDigits = true;
    for (char c : s)
        if (!std::isdigit(static_cast<unsigned char>(c))) { allDigits = false; break; }
    if (allDigits)
    {
        if (s == "0" || s == "1") return 1;
        return 32;
    }
    size_t q = s.find('\'');
    if (q != std::string::npos && q > 0)
    {
        try { return std::stoi(s.substr(0, q)); }
        catch (...) { return 1; }
    }
    return 1;
}

int AstToRtl::getSigWidth(const std::string &sig) const
{
    if (isVerilogConstant(sig))
        return parseConstWidth(sig);
    auto it = wireWidthMap.find(sig);
    if (it != wireWidthMap.end())
        return it->second;
    return 1;
}

std::string AstToRtl::buildExpr(ASTNode *node, RTLIL::Module &module)
{
    if (node->type == "var")
    {
        addWire(module, node->value);
        return node->value;
    }
    else if (node->type == "number")
    {
        return node->value;
    }
    else if (node->type == "bit_select")
    {
        std::string baseSig = buildExpr(node->children[0].get(), module);
        std::string outSig = genTemp();
        int yWidth = node->msb - node->lsb + 1;
        addWire(module, outSig, yWidth);

        RTLIL::Cell sliceCell;
        sliceCell.type = "$_SLICE_";
        sliceCell.connections["A"] = baseSig;
        sliceCell.connections["Y"] = outSig;
        sliceCell.parameters["OFFSET"] = std::to_string(node->lsb);
        sliceCell.parameters["Y_WIDTH"] = std::to_string(yWidth);
        module.cells.push_back(sliceCell);

        return outSig;
    }
    else if (node->type == "concat")
    {
        if (node->children.size() == 2)
        {
            std::string sigA = buildExpr(node->children[0].get(), module);
            std::string sigB = buildExpr(node->children[1].get(), module);
            std::string outSig = genTemp();
            int wA = getSigWidth(sigA);
            int wB = getSigWidth(sigB);
            int yWidth = wA + wB;
            addWire(module, outSig, yWidth);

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
        std::string op = node->value;
        std::vector<std::string> operands;
        for (const auto &child : node->children)
        {
            operands.push_back(buildExpr(child.get(), module));
        }

        RTLIL::Cell cell;
        int yWidth = 1;

        // ─── 二输入位运算 ───
        if (op == "&")
        {
            cell.type = "$and";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                int wA = getSigWidth(operands[0]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = std::max(wA, wB);
            }
        }
        else if (op == "|")
        {
            cell.type = "$or";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                int wA = getSigWidth(operands[0]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = std::max(wA, wB);
            }
        }
        else if (op == "^")
        {
            if (operands.size() == 1)
            {
                cell.type = "$redxor";
                cell.connections["A"] = operands[0];
                int wA = getSigWidth(operands[0]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                yWidth = 1;
            }
            else
            {
                cell.type = "$xor";
                if (operands.size() >= 2)
                {
                    cell.connections["A"] = operands[0];
                    cell.connections["B"] = operands[1];
                    int wA = getSigWidth(operands[0]);
                    int wB = getSigWidth(operands[1]);
                    cell.parameters["A_WIDTH"] = std::to_string(wA);
                    cell.parameters["B_WIDTH"] = std::to_string(wB);
                    yWidth = std::max(wA, wB);
                }
            }
        }
        // ─── 一元运算 ───
        else if (op == "!" || op == "~")
        {
            cell.type = "$not";
            if (operands.size() >= 1)
            {
                cell.connections["A"] = operands[0];
                int wA = getSigWidth(operands[0]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                yWidth = wA;
            }
        }
        else if (op == "neg")
        {
            cell.type = "$sub";
            cell.connections["A"] = "0";
            if (operands.size() >= 1)
            {
                cell.connections["B"] = operands[0];
                int wB = getSigWidth(operands[0]);
                cell.parameters["A_WIDTH"] = "1";
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = wB;
            }
        }
        // ─── 算术运算 ───
        else if (op == "+")
        {
            cell.type = "$add";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                int wA = getSigWidth(operands[0]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = std::max(wA, wB);
            }
        }
        else if (op == "-")
        {
            cell.type = "$sub";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                int wA = getSigWidth(operands[0]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = std::max(wA, wB);
            }
        }
        else if (op == "*")
        {
            cell.type = "$mul";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                int wA = getSigWidth(operands[0]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = wA + wB;
            }
        }
        else if (op == "/")
        {
            cell.type = "$div";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                int wA = getSigWidth(operands[0]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = wA;
            }
        }
        // ─── 比较运算 (1-bit output) ───
        else if (op == "==")
        {
            cell.type = "$eq";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                cell.parameters["A_WIDTH"] = std::to_string(getSigWidth(operands[0]));
                cell.parameters["B_WIDTH"] = std::to_string(getSigWidth(operands[1]));
                yWidth = 1;
            }
        }
        else if (op == "!=")
        {
            cell.type = "$ne";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                cell.parameters["A_WIDTH"] = std::to_string(getSigWidth(operands[0]));
                cell.parameters["B_WIDTH"] = std::to_string(getSigWidth(operands[1]));
                yWidth = 1;
            }
        }
        else if (op == ">")
        {
            cell.type = "$gt";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                cell.parameters["A_WIDTH"] = std::to_string(getSigWidth(operands[0]));
                cell.parameters["B_WIDTH"] = std::to_string(getSigWidth(operands[1]));
                yWidth = 1;
            }
        }
        else if (op == "<")
        {
            cell.type = "$lt";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                cell.parameters["A_WIDTH"] = std::to_string(getSigWidth(operands[0]));
                cell.parameters["B_WIDTH"] = std::to_string(getSigWidth(operands[1]));
                yWidth = 1;
            }
        }
        else if (op == ">=")
        {
            cell.type = "$ge";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                cell.parameters["A_WIDTH"] = std::to_string(getSigWidth(operands[0]));
                cell.parameters["B_WIDTH"] = std::to_string(getSigWidth(operands[1]));
                yWidth = 1;
            }
        }
        else if (op == "<=")
        {
            cell.type = "$le";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                cell.parameters["A_WIDTH"] = std::to_string(getSigWidth(operands[0]));
                cell.parameters["B_WIDTH"] = std::to_string(getSigWidth(operands[1]));
                yWidth = 1;
            }
        }
        // ─── 移位 ───
        else if (op == "<<")
        {
            cell.type = "$shl";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                int wA = getSigWidth(operands[0]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = wA + wB;
            }
        }
        else if (op == ">>")
        {
            cell.type = "$shr";
            if (operands.size() >= 2)
            {
                cell.connections["A"] = operands[0];
                cell.connections["B"] = operands[1];
                int wA = getSigWidth(operands[0]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = wA;
            }
        }
        // ─── MUX (三元) ───
        // Yosys $mux 语义: Y = S ? B : A
        // Verilog cond ? true_expr : false_expr
        // 所以: S=cond, B=true_expr, A=false_expr
        else if (op == "?:")
        {
            if (operands.size() >= 3)
            {
                cell.type = "$mux";
                cell.connections["S"] = operands[0];   // condition
                cell.connections["A"] = operands[2];   // false_expr (S=0 时选中)
                cell.connections["B"] = operands[1];   // true_expr  (S=1 时选中)
                int wS = getSigWidth(operands[0]);
                int wA = getSigWidth(operands[2]);
                int wB = getSigWidth(operands[1]);
                cell.parameters["WIDTH"] = std::to_string(wS);
                cell.parameters["A_WIDTH"] = std::to_string(wA);
                cell.parameters["B_WIDTH"] = std::to_string(wB);
                yWidth = std::max(wA, wB);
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

        cell.parameters["Y_WIDTH"] = std::to_string(yWidth);
        if (!cell.parameters.count("A_SIGNED")) cell.parameters["A_SIGNED"] = "0";
        if (!cell.parameters.count("B_SIGNED")) cell.parameters["B_SIGNED"] = "0";

        std::string outSig = genTemp();
        cell.connections["Y"] = outSig;
        module.cells.push_back(cell);
        addWire(module, outSig, yWidth);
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

    tempCounter = 0;
    wireSet.clear();
    wireWidthMap.clear();

    collectVars(moduleNode, module);

    for (const auto &child : moduleNode->children)
    {
        if (child->type == "input" || child->type == "output")
        {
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
        int w = 1;
        if (node->msb >= 0 && node->lsb >= 0)
            w = node->msb - node->lsb + 1;
        addWire(module, node->value, w);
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

    std::string lhsName = assignNode->value;
    addWire(module, lhsName);

    ASTNode *rhs = assignNode->children[0].get();
    std::string rhsSignal = buildExpr(rhs, module);
    if (rhsSignal.empty())
        return;

    int rhsW = getSigWidth(rhsSignal);
    int lhsW = getSigWidth(lhsName);
    // Verilog 上下文宽度规则：LHS 位宽驱动 RHS 表达式位宽
    int targetW = std::max(lhsW, rhsW);

    // 更新 RHS 最终信号的位宽（若 LHS 更宽，表达式结果需扩展）
    if (targetW > rhsW) {
        wireWidthMap[rhsSignal] = targetW;
        for (auto &w : module.wires)
            if (w.name == rhsSignal)
                w.width = targetW;
        // 同时更新驱动 rhsSignal 的 cell 的 Y_WIDTH
        for (auto &cell : module.cells) {
            auto it = cell.connections.find("Y");
            if (it != cell.connections.end() && it->second == rhsSignal) {
                cell.parameters["Y_WIDTH"] = std::to_string(targetW);
                break;
            }
        }
    }

    // 更新 LHS 的位宽
    wireWidthMap[lhsName] = targetW;
    for (auto &w : module.wires)
        if (w.name == lhsName)
            w.width = targetW;

    RTLIL::Cell assignCell;
    assignCell.type = "assign";
    assignCell.connections["lhs"] = lhsName;
    assignCell.connections["rhs"] = rhsSignal;
    assignCell.parameters["Y_WIDTH"] = std::to_string(targetW);
    assignCell.parameters["A_WIDTH"] = std::to_string(targetW);
    assignCell.parameters["A_SIGNED"] = "0";
    module.cells.push_back(assignCell);
}

void AstToRtl::processAssignments(ASTNode *root, RTLIL::Module &module)
{
    tempCounter = 0;
    wireSet.clear();
    wireWidthMap.clear();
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

static bool isVerilogConstant(const std::string &s)
{
    if (s.empty()) return false;
    bool allDigits = true;
    for (char c : s)
        if (!std::isdigit(static_cast<unsigned char>(c))) { allDigits = false; break; }
    if (allDigits) return true;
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
        if (sig == "0") return "1'0";
        if (sig == "1") return "1'1";
        // ILang 格式不需要基数符(b/h/d/o)，直接写 N'value
        size_t q = sig.find('\'');
        if (q != std::string::npos && q + 2 < sig.size())
        {
            std::string prefix = sig.substr(0, q);
            char base = static_cast<char>(std::tolower(static_cast<unsigned char>(sig[q + 1])));
            std::string val = sig.substr(q + 2);
            if (base == 'b')
                return prefix + "'" + val; // 二进制：8'b00001111 → 8'00001111
            // 其他进制保持原样
        }
        return sig;
    }
    return "\\" + sig;
}
