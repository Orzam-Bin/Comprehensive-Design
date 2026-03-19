#pragma once
#include "../Common/common.h"

class Lexer {
public:
	std::vector<Token> tokenize(const std::string& filePath);
};