#pragma once
#include <string>
#include <vector>
#include <memory>

struct ASTNode {
    std::string type;   // assign / op / var
    std::string value;  // &, |, ! 或变量名
    std::vector<std::unique_ptr<ASTNode>> children;  // 使用 unique_ptr 管理子节点

    // 新增：位宽信息（用于向量声明和位选择）
    int msb = -1;  // Most Significant Bit
    int lsb = -1;  // Least Significant Bit

    // 添加析构函数（可选，unique_ptr会自动处理）
    ~ASTNode() = default;

    // 禁止拷贝，允许移动
    ASTNode() = default;
    ASTNode(const ASTNode&) = delete;
    ASTNode& operator=(const ASTNode&) = delete;
    ASTNode(ASTNode&&) = default;
    ASTNode& operator=(ASTNode&&) = default;
};
