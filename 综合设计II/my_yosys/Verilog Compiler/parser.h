#pragma once
#include "../Common/common.h"

class Parser {
public:
	ASTNode* parse(const std::vector<Token>& tokens);
};