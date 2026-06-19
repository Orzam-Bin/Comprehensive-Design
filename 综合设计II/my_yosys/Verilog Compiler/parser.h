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

    Token currentToken() const;
    void advance();
    bool check(TokenType type) const;
    Token expect(TokenType type, const std::string& errorMsg);

    // 修改返回类型为 unique_ptr
    std::unique_ptr<ASTNode> parseModule();
    std::vector<std::unique_ptr<ASTNode>> parsePortList(TokenType portType);
    std::unique_ptr<ASTNode> parseAssignStatement();
    std::unique_ptr<ASTNode> parseExpression();

    // 新增：条件（三元）表达式解析（优先级比逻辑或更低，右结合）
    std::unique_ptr<ASTNode> parseConditionalExpression();

    // 表达式解析层级（按优先级从低到高）
    std::unique_ptr<ASTNode> parseEqualityExpression(); // 优先级: == !=
    std::unique_ptr<ASTNode> parseRelationalExpression(); // 优先级: > < >= <=
    std::unique_ptr<ASTNode> parseShiftExpression();    // 优先级: <<
    std::unique_ptr<ASTNode> parseAdditiveExpression(); // 优先级: + -
    std::unique_ptr<ASTNode> parseMultiplicativeExpression(); // 优先级: *
    std::unique_ptr<ASTNode> parseUnaryExpression();    // 优先级: ! ^
    std::unique_ptr<ASTNode> parseLogicalOrExpression();   // ||
    std::unique_ptr<ASTNode> parseLogicalAndExpression();  // &&
    std::unique_ptr<ASTNode> parsePrimaryExpression();
    std::unique_ptr<ASTNode> parseIdentifier();
    std::unique_ptr<ASTNode> parseBitOrExpression();
    std::unique_ptr<ASTNode> parseBitAndExpression();
    std::unique_ptr<ASTNode> parseBitXorExpression();  // 按位异或

    // 新增：位选择和拼接解析
    std::unique_ptr<ASTNode> parseBitSelect(ASTNode* base);
    std::unique_ptr<ASTNode> parseConcatenation();

    // always 块解析
    std::unique_ptr<ASTNode> parseAlwaysBlock();
    std::unique_ptr<ASTNode> parseSensitivityList();
    std::unique_ptr<ASTNode> parseStatement();
    std::unique_ptr<ASTNode> parseIfElse();
    std::unique_ptr<ASTNode> parseBeginEnd();
    std::unique_ptr<ASTNode> parseLhsExpression();

    // 模块实例化解析
    std::unique_ptr<ASTNode> parseModuleInstantiation(const std::string& moduleName);

    // 创建节点返回 unique_ptr
    std::unique_ptr<ASTNode> createNode(const std::string& type, const std::string& value);

public:
    Parser();
    std::unique_ptr<ASTNode> parse(const std::vector<Token>& tokens);
};
