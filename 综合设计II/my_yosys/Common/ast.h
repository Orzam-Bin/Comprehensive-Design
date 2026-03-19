#pragma once
#include <string>
#include <vector>

struct ASTNode {
    std::string type;   // assign / op / var
    std::string value;  // &, |, ! 或变量名
    std::vector<ASTNode*> children;
};