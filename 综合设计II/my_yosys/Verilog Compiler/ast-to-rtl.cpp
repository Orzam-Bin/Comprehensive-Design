#include "ast-to-rtl.h"
#include "../Common/ilang.h"
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <algorithm>
#include <cctype>
#include <string>
#include <stdexcept>

// 前向声明
// isVerilogConstant 已提取到 Common/ilang.h (RTLIL::isConstant)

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

    // 展平层次化设计
    flattenDesign(design);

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
        baseName = baseName.substr(slashPos + 1);
    size_t dotPos = baseName.find_last_of('.');
    if (dotPos != std::string::npos)
        baseName = baseName.substr(0, dotPos);

    std::string outputPath = ilDir + "/" + baseName + ".il";

    std::ofstream file(outputPath);
    if (!file.is_open())
    {
        std::cerr << "导出失败: 无法创建文件 " << outputPath << std::endl;
        return;
    }

    RTLIL::writeDesignIlang(file, design);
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
    if (RTLIL::isConstant(sig))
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

    // 收集端口信息
    for (const auto &child : moduleNode->children)
    {
        if (child->type == "port_list")
        {
            for (const auto &p : child->children)
                module.ports.push_back(p->value);
        }
        else if (child->type == "input" || child->type == "output")
        {
            module.ports.push_back(child->value);
        }
    }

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
        else if (child->type == "always")
        {
            processAlways(child.get(), module);
        }
        else if (child->type == "module_inst")
        {
            processModuleInstantiation(child.get(), module, design);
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

// ==================== always 块处理 ====================

void AstToRtl::processAlways(ASTNode *alwaysNode, RTLIL::Module &module)
{
    if (!alwaysNode || alwaysNode->type != "always")
        return;

    std::string sensType = alwaysNode->value;  // "posedge", "negedge", "combinational"
    bool isSequential = (sensType == "posedge" || sensType == "negedge");

    // 提取时钟信号名
    std::string clkSig;
    if (isSequential)
    {
        // 敏感列表在第一个子节点
        if (!alwaysNode->children.empty() && alwaysNode->children[0]->type == "sensitivity")
        {
            auto sensNode = alwaysNode->children[0].get();
            if (!sensNode->children.empty())
            {
                // 取第一个 sens_edge 子节点的信号名作为时钟
                auto edgeNode = sensNode->children[0].get();
                if (!edgeNode->children.empty())
                    clkSig = edgeNode->children[0]->value;
                // 确认边沿方向
                sensType = edgeNode->value;  // "posedge" / "negedge"
            }
        }
        addWire(module, clkSig);
    }

    // body 是最后一个子节点（跳过 sensitivity）
    ASTNode *body = alwaysNode->children.back().get();

    if (isSequential)
    {
        bool posedge = (sensType != "negedge");
        processBeginEnd(body, clkSig, true, module);
    }
    else
    {
        // 组合逻辑 always @(*)
        processBeginEnd(body, "", false, module);
    }
}

// 收集 if-else 树中所有被赋值的变量名 (前置声明)
namespace {
    std::unordered_set<std::string> collectIfTargets(ASTNode *node);
}

void AstToRtl::processBeginEnd(ASTNode *node, const std::string &clk,
                                bool isSequential, RTLIL::Module &module)
{
    if (!node)
        return;

    if (node->type == "begin_end")
    {
        for (const auto &stmt : node->children)
        {
            processBeginEnd(stmt.get(), clk, isSequential, module);
        }
    }
    else if (node->type == "if")
    {
        if (isSequential)
        {
            // 时序 if-else: 构建 mux 链作为 D 输入，然后创建 $dff
            // 收集所有被赋值的变量
            std::unordered_set<std::string> targets = collectIfTargets(node);
            for (const auto &target : targets)
            {
                std::string dSignal = buildConditionalD(node, target, module);
                if (!dSignal.empty())
                {
                    addWire(module, target);
                    int tW = getSigWidth(target);
                    int dW = getSigWidth(dSignal);
                    int w = std::max(tW, dW);

                    RTLIL::Cell dffCell;
                    dffCell.type = "$dff";
                    dffCell.connections["D"] = dSignal;
                    dffCell.connections["Q"] = target;
                    dffCell.connections["CLK"] = clk;
                    dffCell.parameters["WIDTH"] = std::to_string(w);
                    module.cells.push_back(dffCell);
                }
            }
        }
        else
        {
            // 组合 if-else: 构建 $mux 链
            processIfElse(node, module, "");
        }
    }
    else if (node->type == "blocking_assign" || node->type == "nonblocking_assign")
    {
        if (isSequential)
        {
            processSequentialAssign(node, clk, true, module);
        }
        else
        {
            // 组合逻辑阻塞赋值: 等同于 assign
            std::string lhsName = node->value;
            addWire(module, lhsName);
            int lhsW = 1;
            if (node->msb >= 0 && node->lsb >= 0)
                lhsW = node->msb - node->lsb + 1;

            std::string rhsSignal = buildExpr(node->children[0].get(), module);
            if (rhsSignal.empty())
                return;

            int rhsW = getSigWidth(rhsSignal);
            int targetW = std::max(lhsW, rhsW);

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
    }
    else
    {
        // 未知语句类型，忽略（可能为空等）
    }
}

// 收集 if-else 树中所有被赋值的变量名 (静态辅助函数)
namespace {
    std::unordered_set<std::string> collectIfTargets(ASTNode *node)
    {
        std::unordered_set<std::string> targets;
        if (!node) return targets;

        if (node->type == "blocking_assign" || node->type == "nonblocking_assign")
        {
            targets.insert(node->value);
        }
        else if (node->type == "if" || node->type == "begin_end")
        {
            for (const auto &child : node->children)
            {
                auto childTargets = collectIfTargets(child.get());
                targets.insert(childTargets.begin(), childTargets.end());
            }
        }
        return targets;
    }
}

// 为时序 if-else 构建 D 输入信号: 按目标变量生成 mux 链
std::string AstToRtl::buildConditionalD(ASTNode *node, const std::string &target,
                                         RTLIL::Module &module)
{
    if (!node) return "";

    if (node->type == "if")
    {
        // 构建条件信号
        ASTNode *condNode = node->children[0].get();
        std::string condSig = buildExpr(condNode, module);
        if (condSig.empty()) return "";

        // 从 true/false 分支中找出 target 的赋值（使用 std::function 支持递归）
        std::function<std::string(ASTNode*)> findAssign;
        findAssign = [&](ASTNode *branch) -> std::string {
            if (!branch) return "";
            if (branch->type == "blocking_assign" || branch->type == "nonblocking_assign")
            {
                if (branch->value == target)
                    return buildExpr(branch->children[0].get(), module);
                return "";
            }
            else if (branch->type == "begin_end")
            {
                for (const auto &s : branch->children)
                {
                    std::string r = findAssign(s.get());
                    if (!r.empty()) return r;
                }
            }
            else if (branch->type == "if")
            {
                // 嵌套 if: 对 target 递归构建
                return buildConditionalD(branch, target, module);
            }
            return "";
        };

        std::string trueVal = findAssign(node->children[1].get());
        std::string falseVal = (node->children.size() >= 3)
                                ? findAssign(node->children[2].get()) : target;

        if (trueVal.empty()) trueVal = target; // 未赋值则保持原值

        addWire(module, target);
        int tW = getSigWidth(trueVal);
        int fW = getSigWidth(falseVal);

        RTLIL::Cell muxCell;
        muxCell.type = "$mux";
        muxCell.connections["S"] = condSig;
        muxCell.connections["A"] = falseVal;  // S=0 → false
        muxCell.connections["B"] = trueVal;   // S=1 → true
        muxCell.parameters["WIDTH"] = std::to_string(getSigWidth(condSig));
        muxCell.parameters["A_WIDTH"] = std::to_string(fW);
        muxCell.parameters["B_WIDTH"] = std::to_string(tW);
        int yWidth = std::max(tW, fW);
        muxCell.parameters["Y_WIDTH"] = std::to_string(yWidth);
        std::string outSig = genTemp();
        muxCell.connections["Y"] = outSig;
        module.cells.push_back(muxCell);
        addWire(module, outSig, yWidth);

        return outSig;
    }
    else if (node->type == "begin_end")
    {
        std::string lastSig;
        for (const auto &child : node->children)
        {
            std::string sig = buildConditionalD(child.get(), target, module);
            if (!sig.empty()) lastSig = sig;
        }
        return lastSig;
    }

    return "";
}

void AstToRtl::processSequentialAssign(ASTNode *assignNode, const std::string &clk,
                                        bool posedge, RTLIL::Module &module)
{
    if (!assignNode)
        return;

    std::string lhsName = assignNode->value;
    int lhsW = 1;
    if (assignNode->msb >= 0 && assignNode->lsb >= 0)
        lhsW = assignNode->msb - assignNode->lsb + 1;

    addWire(module, lhsName, lhsW);

    // 解析 RHS 表达式
    std::string rhsSignal;
    if (!assignNode->children.empty())
    {
        rhsSignal = buildExpr(assignNode->children[0].get(), module);
    }
    if (rhsSignal.empty())
        return;

    int rhsW = getSigWidth(rhsSignal);
    int targetW = std::max(lhsW, rhsW);

    wireWidthMap[lhsName] = targetW;
    for (auto &w : module.wires)
        if (w.name == lhsName)
            w.width = targetW;

    // 创建 $dff cell
    RTLIL::Cell dffCell;
    dffCell.type = "$dff";
    dffCell.connections["D"] = rhsSignal;
    dffCell.connections["Q"] = lhsName;
    dffCell.connections["CLK"] = clk;
    dffCell.parameters["WIDTH"] = std::to_string(targetW);
    module.cells.push_back(dffCell);
}

std::string AstToRtl::processIfElse(ASTNode *ifNode, RTLIL::Module &module,
                                     const std::string &outputSig)
{
    if (!ifNode || ifNode->type != "if" || ifNode->children.size() < 2)
        return "";

    // 构建条件表达式
    ASTNode *condNode = ifNode->children[0].get();
    std::string condSig = buildExpr(condNode, module);
    if (condSig.empty())
        return "";

    // 收集 true 分支中赋值的 (lhs, rhs_sig) 对
    std::unordered_map<std::string, std::string> trueAssigns;
    std::unordered_map<std::string, int> trueWidths;
    ASTNode *trueStmt = ifNode->children[1].get();
    if (trueStmt->type == "blocking_assign" || trueStmt->type == "nonblocking_assign")
    {
        std::string lhs = trueStmt->value;
        std::string rhs = buildExpr(trueStmt->children[0].get(), module);
        trueAssigns[lhs] = rhs;
        int w = 1;
        if (trueStmt->msb >= 0 && trueStmt->lsb >= 0)
            w = trueStmt->msb - trueStmt->lsb + 1;
        trueWidths[lhs] = w;
    }
    else if (trueStmt->type == "begin_end")
    {
        for (const auto &s : trueStmt->children)
        {
            if (s->type == "blocking_assign" || s->type == "nonblocking_assign")
            {
                std::string lhs = s->value;
                std::string rhs = buildExpr(s->children[0].get(), module);
                trueAssigns[lhs] = rhs;
                int w = 1;
                if (s->msb >= 0 && s->lsb >= 0)
                    w = s->msb - s->lsb + 1;
                trueWidths[lhs] = w;
            }
        }
    }

    // 收集 false/else 分支中的赋值
    std::unordered_map<std::string, std::string> falseAssigns;
    std::unordered_map<std::string, int> falseWidths;
    ASTNode *falseStmt = (ifNode->children.size() >= 3) ? ifNode->children[2].get() : nullptr;
    if (falseStmt)
    {
        if (falseStmt->type == "blocking_assign" || falseStmt->type == "nonblocking_assign")
        {
            std::string lhs = falseStmt->value;
            std::string rhs = buildExpr(falseStmt->children[0].get(), module);
            falseAssigns[lhs] = rhs;
            int w = 1;
            if (falseStmt->msb >= 0 && falseStmt->lsb >= 0)
                w = falseStmt->msb - falseStmt->lsb + 1;
            falseWidths[lhs] = w;
        }
        else if (falseStmt->type == "begin_end")
        {
            for (const auto &s : falseStmt->children)
            {
                if (s->type == "blocking_assign" || s->type == "nonblocking_assign")
                {
                    std::string lhs = s->value;
                    std::string rhs = buildExpr(s->children[0].get(), module);
                    falseAssigns[lhs] = rhs;
                    int w = 1;
                    if (s->msb >= 0 && s->lsb >= 0)
                        w = s->msb - s->lsb + 1;
                    falseWidths[lhs] = w;
                }
            }
        }
    }

    // 为每个被赋值的变量生成 $mux
    std::string lastOutSig;
    std::unordered_set<std::string> allTargets;
    for (const auto &p : trueAssigns) allTargets.insert(p.first);
    for (const auto &p : falseAssigns) allTargets.insert(p.first);

    for (const auto &target : allTargets)
    {
        std::string trueVal = trueAssigns.count(target) ? trueAssigns[target] : target;
        std::string falseVal = falseAssigns.count(target) ? falseAssigns[target] : target;

        int tW = trueWidths.count(target) ? trueWidths[target] : getSigWidth(trueVal);
        int fW = falseWidths.count(target) ? falseWidths[target] : getSigWidth(falseVal);

        addWire(module, target);

        RTLIL::Cell muxCell;
        muxCell.type = "$mux";
        muxCell.connections["S"] = condSig;
        muxCell.connections["A"] = falseVal;  // S=0 时选 false
        muxCell.connections["B"] = trueVal;   // S=1 时选 true
        muxCell.parameters["WIDTH"] = std::to_string(getSigWidth(condSig));
        muxCell.parameters["A_WIDTH"] = std::to_string(fW);
        muxCell.parameters["B_WIDTH"] = std::to_string(tW);
        int yWidth = std::max(tW, fW);
        muxCell.parameters["Y_WIDTH"] = std::to_string(yWidth);

        std::string outSig = genTemp();
        muxCell.connections["Y"] = outSig;
        module.cells.push_back(muxCell);
        addWire(module, outSig, yWidth);

        // 将 mux 输出连接到目标变量
        RTLIL::Cell assignCell;
        assignCell.type = "assign";
        assignCell.connections["lhs"] = target;
        assignCell.connections["rhs"] = outSig;
        assignCell.parameters["Y_WIDTH"] = std::to_string(yWidth);
        assignCell.parameters["A_WIDTH"] = std::to_string(yWidth);
        assignCell.parameters["A_SIGNED"] = "0";
        module.cells.push_back(assignCell);

        lastOutSig = outSig;
    }

    return outputSig.empty() ? lastOutSig : outputSig;
}

// ==================== 模块实例化处理 ====================

void AstToRtl::processModuleInstantiation(ASTNode *instNode, RTLIL::Module &parentModule,
                                           RTLIL::Design &design)
{
    if (!instNode || instNode->type != "module_inst")
        return;

    std::string subModuleName = instNode->value;
    std::string instName;
    // 第一个子节点是 inst_name
    if (!instNode->children.empty() && instNode->children[0]->type == "inst_name")
        instName = instNode->children[0]->value;

    // 创建代表子模块的 cell，类型为子模块名
    RTLIL::Cell instCell;
    instCell.type = subModuleName;

    // 解析端口连接
    int posIdx = 0;
    for (size_t i = 1; i < instNode->children.size(); ++i)
    {
        ASTNode *conn = instNode->children[i].get();
        std::string portName;
        std::string sigName;

        if (conn->type == "named_conn")
        {
            portName = conn->value;
            if (!conn->children.empty())
            {
                ASTNode *sigNode = conn->children[0].get();
                if (sigNode->type == "var")
                    sigName = sigNode->value;
                else if (sigNode->type == "number")
                    sigName = sigNode->value;
                else if (sigNode->type == "bit_select")
                {
                    // 位选择: a[0] → 用 buildExpr 生成 slice cell
                    sigName = buildExpr(sigNode, parentModule);
                }
            }
        }
        else if (conn->type == "pos_conn")
        {
            portName = "pos_" + std::to_string(posIdx++);
            if (!conn->children.empty())
            {
                ASTNode *sigNode = conn->children[0].get();
                if (sigNode->type == "var")
                    sigName = sigNode->value;
                else if (sigNode->type == "number")
                    sigName = sigNode->value;
                else if (sigNode->type == "bit_select")
                    sigName = buildExpr(sigNode, parentModule);
            }
        }

        if (!portName.empty() && !sigName.empty())
        {
            instCell.connections[portName] = sigName;
            addWire(parentModule, sigName);
        }
    }

    // 将 instCell 加入父模块
    parentModule.cells.push_back(instCell);
}

void AstToRtl::flattenDesign(RTLIL::Design &design)
{
    // 构建模块名 → 索引映射
    std::unordered_map<std::string, size_t> moduleMap;
    for (size_t i = 0; i < design.modules.size(); ++i)
        moduleMap[design.modules[i].name] = i;

    // 跟踪被实例化的模块
    std::unordered_set<std::string> instantiated;

    // 迭代展平：扫描每个模块的 cell，查找子模块实例
    bool changed = true;
    while (changed)
    {
        changed = false;
        std::vector<RTLIL::Module> flattened;

        for (auto &mod : design.modules)
        {
            RTLIL::Module newMod;
            newMod.name = mod.name;
            newMod.ports = mod.ports;
            newMod.wires = mod.wires;

            for (auto &cell : mod.cells)
            {
                auto it = moduleMap.find(cell.type);
                if (it != moduleMap.end())
                {
                    // 这是子模块实例，展平它
                    instantiated.insert(cell.type);  // 记录为已实例化
                    const RTLIL::Module &sub = design.modules[it->second];
                    std::string prefix = cell.connections.count("inst_name")
                        ? "" : ""; // 使用 instName 作为前缀

                    // 构建端口映射: 子模块端口 → 父模块信号
                    // cell.connections 存储: portName → parentSig
                    std::unordered_map<std::string, std::string> portMap;
                    for (const auto &conn : cell.connections)
                        portMap[conn.first] = conn.second;

                    // 合并子模块的 wires（非端口信号加实例名前缀）
                    for (const auto &w : sub.wires)
                    {
                        bool isPort = false;
                        for (const auto &p : sub.ports)
                            if (p == w.name) { isPort = true; break; }

                        if (!isPort)
                        {
                            // 内部信号: 加前缀避免冲突
                            std::string prefixedName = w.name + "_inst";
                            // 确保唯一性
                            int suffix = 0;
                            std::string uniqueName = prefixedName;
                            while (wireSet.count(uniqueName))
                                uniqueName = prefixedName + "_" + std::to_string(suffix++);
                            RTLIL::Wire nw;
                            nw.name = uniqueName;
                            nw.width = w.width;
                            newMod.wires.push_back(nw);
                            wireSet.insert(uniqueName);
                            // 更新 wireWidthMap
                            wireWidthMap[uniqueName] = w.width;
                        }
                    }

                    // 合并子模块的 cells（重映射连接）
                    for (const auto &sc : sub.cells)
                    {
                        RTLIL::Cell nc = sc;
                        for (auto &conn : nc.connections)
                        {
                            // 如果连接的是子模块端口，映射到父模块信号
                            auto pit = portMap.find(conn.second);
                            if (pit != portMap.end())
                            {
                                conn.second = pit->second;
                            }
                            else
                            {
                                // 内部信号可能需要加前缀
                                // 简单处理：保持原名（如果冲突由唯一性保证处理）
                            }
                        }
                        newMod.cells.push_back(nc);
                    }
                    changed = true;
                }
                else
                {
                    newMod.cells.push_back(cell);
                }
            }

            flattened.push_back(std::move(newMod));
        }

        design.modules = std::move(flattened);
        // 重建索引（因模块可能被修改）
        moduleMap.clear();
        for (size_t i = 0; i < design.modules.size(); ++i)
            moduleMap[design.modules[i].name] = i;
    }

    // 移除被实例化的子模块（只保留顶层模块）
    std::vector<RTLIL::Module> topModules;
    for (auto &mod : design.modules)
    {
        if (!instantiated.count(mod.name))
            topModules.push_back(std::move(mod));
    }
    if (!topModules.empty())
        design.modules = std::move(topModules);
}

// isPureNumber / isVerilogConstant / formatSig 已提取到 Common/ilang.h
// (RTLIL::isConstant / RTLIL::formatIlangSig)
