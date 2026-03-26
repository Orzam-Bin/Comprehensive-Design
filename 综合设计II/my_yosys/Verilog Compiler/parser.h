#pragma once
#include "../Common/common.h"
#include <vector>
#include <string>
#include <memory>
#include <stdexcept>

class Parser {
private:
    std::vector<Token> tokens_;
    size_t pos_;

    // 获取当前token
    Token currentToken() const;

    // 前进到下一个token
    void advance();

    // 检查当前token类型
    bool check(TokenType type) const;

    // 匹配当前token并前进，如果不匹配则抛出异常
    Token expect(TokenType type, const std::string& errorMsg);

    // 解析模块声明
    ASTNode* parseModule();

    // 解析端口声明 (input/output)
    std::vector<std::string> parsePortDeclarations(TokenType portType);

    // 解析assign语句
    ASTNode* parseAssignStatement();

    // 解析表达式 (支持优先级: ! > & > |)
    ASTNode* parseExpression();

    // 解析逻辑或表达式 (|)
    ASTNode* parseOrExpression();

    // 解析逻辑与表达式 (&)
    ASTNode* parseAndExpression();

    // 解析一元表达式 (!)
    ASTNode* parseUnaryExpression();

    // 解析主表达式 (变量或括号表达式)
    ASTNode* parsePrimaryExpression();

    // 解析标识符
    ASTNode* parseIdentifier();

    // 创建AST节点
    ASTNode* createNode(const std::string& type, const std::string& value);

public:
    Parser();

    // 解析token流，返回AST根节点
    ASTNode* parse(const std::vector<Token>& tokens);
};