#include "parser.h"
#include <iostream>

Parser::Parser() : pos_(0) {}

Token Parser::currentToken() const {
    if (pos_ >= tokens_.size()) {
        return Token{ TOKEN_EOF, "" };
    }
    return tokens_[pos_];
}

void Parser::advance() {
    if (pos_ < tokens_.size()) {
        pos_++;
    }
}

bool Parser::check(TokenType type) const {
    return currentToken().type == type;
}

Token Parser::expect(TokenType type, const std::string& errorMsg) {
    if (check(type)) {
        Token token = currentToken();
        advance();
        return token;
    }
    throw std::runtime_error("Parser Error: " + errorMsg +
        ", expected type: " + std::to_string(type) +
        ", got: " + std::to_string(currentToken().type));
}

ASTNode* Parser::createNode(const std::string& type, const std::string& value) {
    ASTNode* node = new ASTNode();
    node->type = type;
    node->value = value;
    return node;
}

ASTNode* Parser::parse(const std::vector<Token>& tokens) {
    tokens_ = tokens;
    pos_ = 0;

    if (tokens_.empty()) {
        return nullptr;
    }

    // 解析模块
    return parseModule();
}

ASTNode* Parser::parseModule() {
    // 期望 module 关键字
    expect(TOKEN_MODULE, "期望 'module' 关键字");

    // 解析模块名
    Token moduleName = expect(TOKEN_IDENTIFIER, "期望模块名");

    // 解析端口列表 (可选，简化处理，先跳过)
    if (check(TOKEN_LPAREN)) {
        advance();
        // 跳过端口列表（简化处理）
        while (!check(TOKEN_RPAREN) && !check(TOKEN_EOF)) {
            advance();
        }
        if (check(TOKEN_RPAREN)) {
            advance();
        }
    }

    if (check(TOKEN_SEMICOLON)) {
        advance();
    }

    // 解析模块内部声明
    ASTNode* moduleNode = createNode("module", moduleName.value);

    while (!check(TOKEN_EOF)) {
        if (check(TOKEN_ENDMODULE)) {
            advance(); 
            break;     
        }

        else if (check(TOKEN_INPUT)) {
            // 解析input声明
            advance();
            Token portName = expect(TOKEN_IDENTIFIER, "期望端口名");
            expect(TOKEN_SEMICOLON, "期望 ';' 结束input声明");

            ASTNode* inputNode = createNode("input", portName.value);
            moduleNode->children.push_back(inputNode);
        }
        else if (check(TOKEN_OUTPUT)) {
            // 解析output声明
            advance();
            Token portName = expect(TOKEN_IDENTIFIER, "期望端口名");
            expect(TOKEN_SEMICOLON, "期望 ';' 结束output声明");

            ASTNode* outputNode = createNode("output", portName.value);
            moduleNode->children.push_back(outputNode);
        }
        else if (check(TOKEN_ASSIGN)) {
            // 解析assign语句
            ASTNode* assignNode = parseAssignStatement();
            moduleNode->children.push_back(assignNode);
        }
        else {
            // 未知token，跳过或报错
            throw std::runtime_error("Parser Error: 模块内遇到未知token: " +
                currentToken().value);
        }
    }

    return moduleNode;
}

ASTNode* Parser::parseAssignStatement() {
    // 期望 assign 关键字
    expect(TOKEN_ASSIGN, "期望 'assign' 关键字");

    // 解析目标变量
    Token target = expect(TOKEN_IDENTIFIER, "期望赋值目标变量名");

    // 期望等号
    expect(TOKEN_EQ, "期望 '='");

    // 解析表达式
    ASTNode* exprNode = parseExpression();

    // 期望分号
    expect(TOKEN_SEMICOLON, "期望 ';' 结束assign语句");

    // 创建assign节点
    ASTNode* assignNode = createNode("assign", target.value);
    assignNode->children.push_back(exprNode);

    return assignNode;
}

ASTNode* Parser::parseExpression() {
    // 按优先级解析: | 优先级最低
    return parseOrExpression();
}

ASTNode* Parser::parseOrExpression() {
    // 解析左操作数（与表达式）
    ASTNode* left = parseAndExpression();

    // 如果遇到 | 操作符，构建or节点
    while (check(TOKEN_OR)) {
        Token op = currentToken();
        advance();

        ASTNode* right = parseAndExpression();

        ASTNode* orNode = createNode("op", op.value);
        orNode->children.push_back(left);
        orNode->children.push_back(right);
        left = orNode;
    }

    return left;
}

ASTNode* Parser::parseAndExpression() {
    // 解析左操作数（一元表达式）
    ASTNode* left = parseUnaryExpression();

    // 如果遇到 & 操作符，构建and节点
    while (check(TOKEN_AND)) {
        Token op = currentToken();
        advance();

        ASTNode* right = parseUnaryExpression();

        ASTNode* andNode = createNode("op", op.value);
        andNode->children.push_back(left);
        andNode->children.push_back(right);
        left = andNode;
    }

    return left;
}

ASTNode* Parser::parseUnaryExpression() {
    // 处理一元操作符 !
    if (check(TOKEN_NOT)) {
        Token op = currentToken();
        advance();

        ASTNode* operand = parseUnaryExpression();

        ASTNode* notNode = createNode("op", op.value);
        notNode->children.push_back(operand);
        return notNode;
    }

    // 处理一元操作符 ^ (XOR也可以作为一元，但通常作为二元，这里简化处理)
    if (check(TOKEN_XOR)) {
        Token op = currentToken();
        advance();

        ASTNode* operand = parseUnaryExpression();

        ASTNode* xorNode = createNode("op", op.value);
        xorNode->children.push_back(operand);
        return xorNode;
    }

    // 否则解析主表达式
    return parsePrimaryExpression();
}

ASTNode* Parser::parsePrimaryExpression() {
    if (check(TOKEN_IDENTIFIER)) {
        return parseIdentifier();
    }
    else if (check(TOKEN_NUMBER)) {
        Token numToken = currentToken();
        advance();
        return createNode("number", numToken.value);
    }
    else if (check(TOKEN_LPAREN)) {
        advance(); // 跳过 '('
        ASTNode* expr = parseExpression();
        expect(TOKEN_RPAREN, "期望 ')'");
        return expr;
    }
    else {
        throw std::runtime_error("Parser Error: 期望标识符、数字或 '('，但得到: " +
            currentToken().value);
    }
}

ASTNode* Parser::parseIdentifier() {
    Token ident = currentToken();
    advance();
    return createNode("var", ident.value);
}