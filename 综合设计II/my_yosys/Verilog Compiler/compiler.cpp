#include "compiler.h"
#include <iostream>

RTLIL::Design Compiler::compile(const std::string& filePath) {
	Lexer lexer;
	std::vector<Token> token_after_lexer;
	token_after_lexer = lexer.tokenize(filePath);
	// 打印lexer结束后的结果
	std::cout << "Lexer 结果: " << std::endl;
	for (const auto& token : token_after_lexer) {
		std::cout<< "Token Type: " << token.type
			<< ", Token Value: " << token.value
			<< std::endl;
	}
	return RTLIL::Design();
}