#include "compiler.h"
#include <iostream>

static void printAST(ASTNode* node, int depth = 0) {
    if (!node) return;

    // 缩进显示层级
    for (int i = 0; i < depth; ++i) {
        std::cout << "  ";
    }

    // 打印当前节点
    std::cout << "- [" << node->type << "] " << node->value << std::endl;

    // 递归打印子节点
    for (ASTNode* child : node->children) {
        printAST(child, depth + 1);
    }
}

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
	// 打印lexer结束后的结果
    try {
        Parser parser;
        std::cout << "\n开始 Parser 解析..." << std::endl;
        ASTNode* astRoot = parser.parse(token_after_lexer);

        std::cout << "\n===== Parser 解析成功，AST结构如下 =====" << std::endl;
        printAST(astRoot);
    }
    catch (const std::exception& e) {
        std::cerr << "\nParser 解析失败: " << e.what() << std::endl;
    }

	return RTLIL::Design();
}