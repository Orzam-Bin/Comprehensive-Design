// ast-to-rtl.cpp
#include "ast-to-rtl.h"
#include <unordered_set>
#include <sstream>

class AstToRtlConverter {
public:
    RTLIL::Design convert(ASTNode* root) {
        RTLIL::Design design;
        if (!root) return design;

        // 处理多个模块：如果根节点是 module，直接处理；否则遍历子节点
        if (root->type == "module") {
            processModule(root, design);
        }
        else {
            // 假设所有子节点都是模块声明或赋值（隐式模块）
            bool hasModule = false;
            for (ASTNode* child : root->children) {
                if (child->type == "module") {
                    processModule(child, design);
                    hasModule = true;
                }
            }
            // 如果没有模块节点，则将整个 AST 视为一个匿名模块
            if (!hasModule) {
                RTLIL::Module module;
                module.name = "top";
                processAssignments(root, module);
                design.modules.push_back(module);
            }
        }
        return design;
    }

private:
    int tempCounter = 0;        // 临时信号计数器
    std::unordered_set<std::string> wireSet;  // 已添加的 wire 名称集合

    std::string genTemp() {
        return "tmp_" + std::to_string(tempCounter++);
    }

    // 确保 wire 存在于模块中（不重复添加）
    void addWire(RTLIL::Module& module, const std::string& name) {
        if (wireSet.find(name) == wireSet.end()) {
            module.wires.push_back({ name });
            wireSet.insert(name);
        }
    }

    // 递归构建表达式，返回结果信号名
    std::string buildExpr(ASTNode* node, RTLIL::Module& module) {
        if (node->type == "var") {
            // 变量节点：确保变量已添加到 wires
            addWire(module, node->value);
            return node->value;
        }
        else if (node->type == "op") {
            // 操作符节点
            std::string op = node->value;
            std::vector<std::string> operands;
            for (ASTNode* child : node->children) {
                operands.push_back(buildExpr(child, module));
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
            else {
                // 其他操作符暂不支持
                return "";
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

    // 处理模块节点
    void processModule(ASTNode* moduleNode, RTLIL::Design& design) {
        if (!moduleNode || moduleNode->type != "module") return;

        RTLIL::Module module;
        module.name = moduleNode->value.empty() ? "anonymous" : moduleNode->value;

        // 重置临时计数器及 wire 集合（每个模块独立）
        tempCounter = 0;
        wireSet.clear();

        // 先收集所有变量（var 节点）
        collectVars(moduleNode, module);

        // 处理模块内的子节点（如 input、output、assign）
        for (ASTNode* child : moduleNode->children) {
            if (child->type == "input" || child->type == "output") {
                // 端口声明：将端口作为 wire 处理（已在 collectVars 中处理）
                // 可选：记录端口方向，但 rtlil 中不需要
            }
            else if (child->type == "assign") {
                processAssign(child, module);
            }
        }

        design.modules.push_back(module);
    }

    // 收集 AST 中的所有变量名，添加到模块的 wires
    void collectVars(ASTNode* node, RTLIL::Module& module) {
        if (!node) return;
        if (node->type == "var") {
            addWire(module, node->value);
        }
        for (ASTNode* child : node->children) {
            collectVars(child, module);
        }
    }

    // 处理单个赋值语句
    void processAssign(ASTNode* assignNode, RTLIL::Module& module) {
        if (!assignNode || assignNode->type != "assign" || assignNode->children.size() < 2) return;

        ASTNode* lhs = assignNode->children[0];
        ASTNode* rhs = assignNode->children[1];
        if (!lhs || lhs->type != "var") return;

        std::string lhsName = lhs->value;
        addWire(module, lhsName);

        // 构建右值表达式，得到结果信号名
        std::string rhsSignal = buildExpr(rhs, module);
        if (rhsSignal.empty()) return;

        // 创建 assign cell 连接左值和右值
        RTLIL::Cell assignCell;
        assignCell.type = "assign";
        assignCell.connections["lhs"] = lhsName;
        assignCell.connections["rhs"] = rhsSignal;
        module.cells.push_back(assignCell);
    }

    // 处理隐式模块（无 module 节点）中的所有赋值
    void processAssignments(ASTNode* root, RTLIL::Module& module) {
        tempCounter = 0;
        wireSet.clear();
        collectVars(root, module);
        for (ASTNode* child : root->children) {
            if (child->type == "assign") {
                processAssign(child, module);
            }
        }
    }
};

RTLIL::Design AstToRtl::convert(ASTNode* rootNode) {
    AstToRtlConverter converter;
    return converter.convert(rootNode);
}