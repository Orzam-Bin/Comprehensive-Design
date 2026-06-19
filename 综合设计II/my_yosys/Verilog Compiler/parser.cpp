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

std::unique_ptr<ASTNode> Parser::createNode(const std::string& type, const std::string& value) {
    auto node = std::make_unique<ASTNode>();
    node->type = type;
    node->value = value;
    return node;
}

std::unique_ptr<ASTNode> Parser::parse(const std::vector<Token>& tokens) {
    tokens_ = tokens;
    pos_ = 0;

    if (tokens_.empty()) {
        return nullptr;
    }

    // 支持多模块文件: 收集所有 module 到一个 root 节点
    auto root = createNode("root", "");
    while (!check(TOKEN_EOF)) {
        if (check(TOKEN_MODULE)) {
            root->children.push_back(parseModule());
        }
        else {
            // 跳过未知顶层 token（不太可能，但做防御性处理）
            advance();
        }
    }

    // 单模块时直接返回该模块（兼容旧行为）
    if (root->children.size() == 1)
        return std::move(root->children[0]);
    return root;
}

std::unique_ptr<ASTNode> Parser::parseModule() {
    expect(TOKEN_MODULE, "Expected 'module' keyword");
    Token moduleName = expect(TOKEN_IDENTIFIER, "Expected module name");

    auto moduleNode = createNode("module", moduleName.value);

    // 解析端口列表并挂载到模块节点
    if (check(TOKEN_LPAREN)) {
        advance();
        auto portListNode = createNode("port_list", "");

        while (!check(TOKEN_RPAREN) && !check(TOKEN_EOF)) {
            if (check(TOKEN_IDENTIFIER)) {
                Token portName = currentToken();
                advance();
                portListNode->children.push_back(createNode("port", portName.value));
            }
            else if (check(TOKEN_COMMA)) {
                advance();
            }
            else {
                throw std::runtime_error("Parser Error: Unexpected token in port list: " + currentToken().value);
            }
        }

        if (check(TOKEN_RPAREN)) {
            advance();
        }

        moduleNode->children.push_back(std::move(portListNode));
    }

    if (check(TOKEN_SEMICOLON)) {
        advance();
    }

    while (!check(TOKEN_EOF)) {
        if (check(TOKEN_ENDMODULE)) {
            advance();
            break;
        }
        else if (check(TOKEN_INPUT)) {
            advance();
            auto inputNodes = parsePortList(TOKEN_INPUT);
            for (auto& node : inputNodes) {
                moduleNode->children.push_back(std::move(node));
            }
        }
        else if (check(TOKEN_OUTPUT)) {
            advance();
            // 处理 output reg name; 语法
            TokenType actualType = TOKEN_OUTPUT;
            if (check(TOKEN_REG)) {
                advance();  // 消耗 reg（output reg 视为 output）
            }
            auto outputNodes = parsePortList(actualType);
            for (auto& node : outputNodes) {
                moduleNode->children.push_back(std::move(node));
            }
        }
        else if (check(TOKEN_REG) || check(TOKEN_WIRE)) {
            Token typeToken = currentToken();
            advance();
            auto regNodes = parsePortList(typeToken.type);  // 复用 parsePortList
            for (auto& node : regNodes) {
                moduleNode->children.push_back(std::move(node));
            }
        }
        else if (check(TOKEN_ASSIGN)) {
            moduleNode->children.push_back(parseAssignStatement());
        }
        else if (check(TOKEN_ALWAYS)) {
            moduleNode->children.push_back(parseAlwaysBlock());
        }
        else if (check(TOKEN_IDENTIFIER)) {
            // 可能是模块实例化: module_name inst_name (...)
            // 向前看 1 个 token 判断
            Token firstToken = currentToken();
            advance();  // 消耗模块名
            if (check(TOKEN_IDENTIFIER)) {
                // 模块名 + 实例名 → 模块实例化
                // 注意: pos_ 现在指向实例名, parseModuleInstantiation 从实例名开始解析
                moduleNode->children.push_back(parseModuleInstantiation(firstToken.value));
            }
            else {
                // 不是实例化，回退并报错
                pos_--;
                throw std::runtime_error("Parser Error: Unexpected token in module body: " + firstToken.value);
            }
        }
        else {
            throw std::runtime_error("Parser Error: Unexpected token in module body: " + currentToken().value);
        }
    }

    return moduleNode;
}

std::vector<std::unique_ptr<ASTNode>> Parser::parsePortList(TokenType portType) {
    std::vector<std::unique_ptr<ASTNode>> portNodes;

    // 检查是否有位宽声明 [msb:lsb]
    int msb = -1, lsb = -1;
    if (check(TOKEN_LBRACKET)) {
        advance();  // 跳过 [
        Token msbToken = expect(TOKEN_NUMBER, "期望位宽 MSB");
        expect(TOKEN_COLON, "期望 ':'");
        Token lsbToken = expect(TOKEN_NUMBER, "期望位宽 LSB");
        expect(TOKEN_RBRACKET, "期望 ']'" );
        msb = std::stoi(msbToken.value);
        lsb = std::stoi(lsbToken.value);
    }

    Token firstPort = expect(TOKEN_IDENTIFIER, "期望端口名");
    std::string nodeType;
    if (portType == TOKEN_INPUT) nodeType = "input";
    else if (portType == TOKEN_OUTPUT) nodeType = "output";
    else if (portType == TOKEN_REG) nodeType = "reg";
    else if (portType == TOKEN_WIRE) nodeType = "wire";
    else throw std::runtime_error("Parser Error: Unsupported port type");
    auto firstNode = createNode(nodeType, firstPort.value);
    firstNode->msb = msb;
    firstNode->lsb = lsb;
    portNodes.push_back(std::move(firstNode));

    while (check(TOKEN_COMMA)) {
        advance();
        Token nextPort = expect(TOKEN_IDENTIFIER, "期望端口名");
        auto nextNode = createNode(nodeType, nextPort.value);
        nextNode->msb = msb;  // 假设所有端口共享位宽
        nextNode->lsb = lsb;
        portNodes.push_back(std::move(nextNode));
    }

    expect(TOKEN_SEMICOLON, "期望 ';' 结束端口声明");

    return portNodes;
}

std::unique_ptr<ASTNode> Parser::parseAssignStatement() {
    expect(TOKEN_ASSIGN, "期望 'assign' 关键字");
    Token target = expect(TOKEN_IDENTIFIER, "期望赋值目标变量名");
    expect(TOKEN_EQ, "期望 '='");
    auto exprNode = parseExpression();
    expect(TOKEN_SEMICOLON, "期望 ';' 结束assign语句");

    auto assignNode = createNode("assign", target.value);
    assignNode->children.push_back(std::move(exprNode));
    return assignNode;
}

std::unique_ptr<ASTNode> Parser::parseExpression() {
    // 现在表达式入口支持三元运算，优先级最低（比逻辑或低）
    return parseConditionalExpression();
}

// 新增：解析条件（三元）表达式，右结合
std::unique_ptr<ASTNode> Parser::parseConditionalExpression() {
    auto condition = parseLogicalOrExpression();
    if (check(TOKEN_QUESTION)) {
        advance(); // 跳过 '?'
        auto trueExpr = parseExpression(); // 允许右侧为任意表达式（包含嵌套三元）
        expect(TOKEN_COLON, "期望 ':' 在三元表达式中");
        auto falseExpr = parseExpression();
        auto condNode = createNode("op", "?:");
        condNode->children.push_back(std::move(condition));
        condNode->children.push_back(std::move(trueExpr));
        condNode->children.push_back(std::move(falseExpr));
        return condNode;
    }
    return condition;
}

// 优先级: == != (Equality)
std::unique_ptr<ASTNode> Parser::parseEqualityExpression() {
    auto left = parseRelationalExpression();

    while (check(TOKEN_EQ_EQ) || check(TOKEN_NOT_EQ)) {
        Token op = currentToken();
        advance();
        auto right = parseRelationalExpression();

        auto eqNode = createNode("op", op.value);
        eqNode->children.push_back(std::move(left));
        eqNode->children.push_back(std::move(right));
        left = std::move(eqNode);
    }

    return left;
}

// 优先级: 关系运算符 > < >= <=
std::unique_ptr<ASTNode> Parser::parseRelationalExpression() {
    auto left = parseShiftExpression();

    while (check(TOKEN_GT) || check(TOKEN_LT) || check(TOKEN_GE) || check(TOKEN_LE)) {
        Token op = currentToken();
        advance();
        auto right = parseShiftExpression();

        auto relNode = createNode("op", op.value);
        relNode->children.push_back(std::move(left));
        relNode->children.push_back(std::move(right));
        left = std::move(relNode);
    }

    return left;
}

// 优先级: << >> (Shift)
std::unique_ptr<ASTNode> Parser::parseShiftExpression() {
    auto left = parseAdditiveExpression();

    while (check(TOKEN_SHIFT_L) || check(TOKEN_SHIFT_RIGHT)) {
        Token op = currentToken();
        advance();
        auto right = parseAdditiveExpression();

        auto shiftNode = createNode("op", op.value);
        shiftNode->children.push_back(std::move(left));
        shiftNode->children.push_back(std::move(right));
        left = std::move(shiftNode);
    }

    return left;
}

// 优先级: + - (Additive)
std::unique_ptr<ASTNode> Parser::parseAdditiveExpression() {
    auto left = parseMultiplicativeExpression();

    while (check(TOKEN_PLUS) || check(TOKEN_MINUS)) {
        Token op = currentToken();
        advance();
        auto right = parseMultiplicativeExpression();

        auto addNode = createNode("op", op.value);
        addNode->children.push_back(std::move(left));
        addNode->children.push_back(std::move(right));
        left = std::move(addNode);
    }

    return left;
}

// 优先级: * / (Multiplicative)
std::unique_ptr<ASTNode> Parser::parseMultiplicativeExpression() {
    auto left = parseUnaryExpression();

    while (check(TOKEN_MUL) || check(TOKEN_DIV)) {
        Token op = currentToken();
        advance();
        auto right = parseUnaryExpression();

        auto mulNode = createNode("op", op.value);
        mulNode->children.push_back(std::move(left));
        mulNode->children.push_back(std::move(right));
        left = std::move(mulNode);
    }

    return left;
}


std::unique_ptr<ASTNode> Parser::parseUnaryExpression() {
    // 处理逻辑非 ! 和位取反 ~
    if (check(TOKEN_LOGICAL_NOT) || check(TOKEN_NOT)) {
        Token op = currentToken();
        advance();
        auto operand = parseUnaryExpression();

        auto notNode = createNode("op", op.value);
        notNode->children.push_back(std::move(operand));
        return notNode;
    }

    if (check(TOKEN_BIT_NOT)) {
        Token op = currentToken();
        advance();
        auto operand = parseUnaryExpression();

        auto notNode = createNode("op", "~");
        notNode->children.push_back(std::move(operand));
        return notNode;
    }

    if (check(TOKEN_XOR) || check(TOKEN_BIT_XOR)) {
        Token op = currentToken();
        advance();
        auto operand = parseUnaryExpression();

        auto xorNode = createNode("op", "^");
        xorNode->children.push_back(std::move(operand));
        return xorNode;
    }

    // 一元负号：-expr → neg
    if (check(TOKEN_MINUS)) {
        advance();
        auto operand = parseUnaryExpression();
        auto negNode = createNode("op", "neg");
        negNode->children.push_back(std::move(operand));
        return negNode;
    }

    // 一元正号：+expr → expr（恒等，直接跳过）
    if (check(TOKEN_PLUS)) {
        advance();
        return parseUnaryExpression();
    }

    return parsePrimaryExpression();
}

// 优先级最高: 字面量、变量、括号表达式
std::unique_ptr<ASTNode> Parser::parsePrimaryExpression() {
    if (check(TOKEN_IDENTIFIER)) {
        auto identNode = parseIdentifier();
        // 检查是否 followed by bit select [msb:lsb]
        if (check(TOKEN_LBRACKET)) {
            return parseBitSelect(identNode.release());  // 转移所有权
        }
        return identNode;
    }
    else if (check(TOKEN_NUMBER)) {
        Token numToken = currentToken();
        advance();
        return createNode("number", numToken.value);
    }
    else if (check(TOKEN_LPAREN)) {
        advance();
        auto expr = parseExpression();
        expect(TOKEN_RPAREN, "期望 ')'");
        return expr;
    }
    else if (check(TOKEN_LBRACE)) {
        return parseConcatenation();
    }
    else if (check(TOKEN_LOGICAL_NOT) || check(TOKEN_NOT) || check(TOKEN_BIT_NOT)) {
        // 处理一元运算符开头的表达式，如 !c
        return parseUnaryExpression();
    }
    else {
        throw std::runtime_error("Parser Error: 期望标识符、数字或 '('，但得到: " +
            currentToken().value + " type: " + std::to_string(currentToken().type));
    }
}

std::unique_ptr<ASTNode> Parser::parseIdentifier() {
    Token ident = currentToken();
    advance();
    return createNode("var", ident.value);
}

// 逻辑或 (最低优先级)
std::unique_ptr<ASTNode> Parser::parseLogicalOrExpression() {
    auto left = parseLogicalAndExpression();

    while (check(TOKEN_LOGICAL_OR)) {
        Token op = currentToken();
        advance();
        auto right = parseLogicalAndExpression();

        auto orNode = createNode("op", op.value);
        orNode->children.push_back(std::move(left));
        orNode->children.push_back(std::move(right));
        left = std::move(orNode);
    }

    return left;
}

// 逻辑与
std::unique_ptr<ASTNode> Parser::parseLogicalAndExpression() {
    auto left = parseBitOrExpression();

    while (check(TOKEN_LOGICAL_AND)) {
        Token op = currentToken();
        advance();
        auto right = parseBitOrExpression();

        auto andNode = createNode("op", op.value);
        andNode->children.push_back(std::move(left));
        andNode->children.push_back(std::move(right));
        left = std::move(andNode);
    }

    return left;
}

// 按位或
std::unique_ptr<ASTNode> Parser::parseBitOrExpression() {
    auto left = parseBitAndExpression();

    while (check(TOKEN_BIT_OR)) {
        Token op = currentToken();
        advance();
        auto right = parseBitAndExpression();

        auto orNode = createNode("op", "|");
        orNode->children.push_back(std::move(left));
        orNode->children.push_back(std::move(right));
        left = std::move(orNode);
    }

    return left;
}

// 按位与
std::unique_ptr<ASTNode> Parser::parseBitAndExpression() {
    auto left = parseBitXorExpression();

    while (check(TOKEN_BIT_AND)) {
        Token op = currentToken();
        advance();
        auto right = parseBitXorExpression();

        auto andNode = createNode("op", "&");
        andNode->children.push_back(std::move(left));
        andNode->children.push_back(std::move(right));
        left = std::move(andNode);
    }

    return left;
}

// 按位异或
std::unique_ptr<ASTNode> Parser::parseBitXorExpression() {
    auto left = parseEqualityExpression();

    while (check(TOKEN_BIT_XOR)) {
        Token op = currentToken();
        advance();
        auto right = parseEqualityExpression();

        auto xorNode = createNode("op", "^");
        xorNode->children.push_back(std::move(left));
        xorNode->children.push_back(std::move(right));
        left = std::move(xorNode);
    }

    return left;
}

std::unique_ptr<ASTNode> Parser::parseBitSelect(ASTNode* base) {
    // 解析位选择: a[7:4] (范围) 或 a[0] (单比特)
    expect(TOKEN_LBRACKET, "期望 '[' 开始位选择");
    Token msbToken = expect(TOKEN_NUMBER, "期望 MSB 数字");

    int msb = std::stoi(msbToken.value);
    int lsb = msb;

    if (check(TOKEN_COLON))
    {
        advance();  // 跳过 ':'
        Token lsbToken = expect(TOKEN_NUMBER, "期望 LSB 数字");
        lsb = std::stoi(lsbToken.value);
    }

    expect(TOKEN_RBRACKET, "期望 ']' 结束位选择");

    auto bitSelectNode = createNode("bit_select", "");
    bitSelectNode->msb = msb;
    bitSelectNode->lsb = lsb;
    bitSelectNode->children.push_back(std::unique_ptr<ASTNode>(base));  // 转移所有权
    return bitSelectNode;
}

std::unique_ptr<ASTNode> Parser::parseConcatenation() {
    // 解析位拼接，如 {a, b}
    expect(TOKEN_LBRACE, "期望 '{' 开始位拼接");
    std::vector<std::unique_ptr<ASTNode>> elements;

    while (!check(TOKEN_RBRACE)) {
        elements.push_back(parseExpression());
        if (!check(TOKEN_RBRACE)) {
            expect(TOKEN_COMMA, "期望 ',' 分隔拼接元素");
        }
    }
    expect(TOKEN_RBRACE, "期望 '}' 结束位拼接");

    auto concatNode = createNode("concat", "");
    for (auto& elem : elements) {
        concatNode->children.push_back(std::move(elem));
    }
    return concatNode;
}

// ==================== always 块解析 ====================

std::unique_ptr<ASTNode> Parser::parseAlwaysBlock()
{
    expect(TOKEN_ALWAYS, "Expected 'always'");
    expect(TOKEN_AT, "Expected '@' after always");

    // 解析敏感列表: @(posedge clk) 或 @(*) 或 @(posedge clk or negedge rst)
    std::string sensType = "combinational";  // 默认组合逻辑
    std::unique_ptr<ASTNode> sensitivityNode;

    if (check(TOKEN_LPAREN))
    {
        advance(); // 跳过 '('
        if (check(TOKEN_MUL))
        {
            // always @(*)
            advance();
            sensType = "combinational";
        }
        else
        {
            // 边沿敏感: always @(posedge clk or negedge rst)
            sensitivityNode = createNode("sensitivity", "");
            bool hasEdge = false;
            while (!check(TOKEN_RPAREN) && !check(TOKEN_EOF))
            {
                Token edgeToken;
                if (check(TOKEN_POSEDGE))
                {
                    edgeToken = currentToken();
                    advance();
                    sensType = "posedge";
                    hasEdge = true;
                }
                else if (check(TOKEN_NEGEDGE))
                {
                    edgeToken = currentToken();
                    advance();
                    sensType = "negedge";
                    hasEdge = true;
                }
                else
                {
                    // 纯信号名（组合逻辑敏感）
                    edgeToken.value = "level";
                }

                Token sigToken = expect(TOKEN_IDENTIFIER, "Expected signal in sensitivity list");
                auto edgeNode = createNode("sens_edge", edgeToken.value);
                edgeNode->children.push_back(createNode("var", sigToken.value));
                sensitivityNode->children.push_back(std::move(edgeNode));

                if (check(TOKEN_OR))
                    advance();  // 跳过 'or' 关键字
            }
            if (!hasEdge)
                sensType = "combinational";
        }
        expect(TOKEN_RPAREN, "Expected ')' after sensitivity list");
    }

    auto alwaysNode = createNode("always", sensType);
    if (sensitivityNode)
        alwaysNode->children.push_back(std::move(sensitivityNode));

    // 解析 always 体（begin-end 块或单条语句）
    alwaysNode->children.push_back(parseStatement());

    return alwaysNode;
}

std::unique_ptr<ASTNode> Parser::parseSensitivityList()
{
    // 由 parseAlwaysBlock 内联处理，此函数保留供将来扩展
    return nullptr;
}

std::unique_ptr<ASTNode> Parser::parseStatement()
{
    // always 体中的一条语句：可以是 if / begin-end / 赋值
    if (check(TOKEN_IF))
    {
        return parseIfElse();
    }
    else if (check(TOKEN_BEGIN))
    {
        return parseBeginEnd();
    }
    else if (check(TOKEN_IDENTIFIER))
    {
        // 赋值语句 (阻塞 = 或非阻塞 <=)
        auto lhs = parseLhsExpression();

        if (check(TOKEN_EQ))
        {
            // 阻塞赋值
            advance();
            auto rhs = parseExpression();
            expect(TOKEN_SEMICOLON, "Expected ';' after blocking assignment");

            auto assignNode = createNode("blocking_assign", lhs->value);
            assignNode->children.push_back(std::move(rhs));
            // 传递位选信息
            assignNode->msb = lhs->msb;
            assignNode->lsb = lhs->lsb;
            return assignNode;
        }
        else if (check(TOKEN_LE))
        {
            // 非阻塞赋值 <= (在语句上下文而非表达式上下文中)
            advance();
            auto rhs = parseExpression();
            expect(TOKEN_SEMICOLON, "Expected ';' after non-blocking assignment");

            auto assignNode = createNode("nonblocking_assign", lhs->value);
            assignNode->children.push_back(std::move(rhs));
            assignNode->msb = lhs->msb;
            assignNode->lsb = lhs->lsb;
            return assignNode;
        }
        else
        {
            throw std::runtime_error("Parser Error: Expected '=' or '<=' after identifier in statement, got: " + currentToken().value);
        }
    }
    else
    {
        throw std::runtime_error("Parser Error: Unexpected token in statement: " + currentToken().value);
    }
}

std::unique_ptr<ASTNode> Parser::parseIfElse()
{
    expect(TOKEN_IF, "Expected 'if'");
    expect(TOKEN_LPAREN, "Expected '(' after 'if'");
    auto condition = parseExpression();
    expect(TOKEN_RPAREN, "Expected ')' after if condition");

    auto trueStmt = parseStatement();

    auto ifNode = createNode("if", "");
    ifNode->children.push_back(std::move(condition));
    ifNode->children.push_back(std::move(trueStmt));

    // 可选的 else 分支
    if (check(TOKEN_ELSE))
    {
        advance();
        auto falseStmt = parseStatement();
        ifNode->children.push_back(std::move(falseStmt));
    }

    return ifNode;
}

std::unique_ptr<ASTNode> Parser::parseBeginEnd()
{
    expect(TOKEN_BEGIN, "Expected 'begin'");

    auto blockNode = createNode("begin_end", "");

    while (!check(TOKEN_END) && !check(TOKEN_EOF))
    {
        blockNode->children.push_back(parseStatement());
    }

    expect(TOKEN_END, "Expected 'end'");
    return blockNode;
}

std::unique_ptr<ASTNode> Parser::parseLhsExpression()
{
    // 解析赋值左侧：变量名 或 变量名[msb:lsb]
    Token ident = expect(TOKEN_IDENTIFIER, "Expected identifier on LHS");
    auto lhsNode = createNode("var", ident.value);

    if (check(TOKEN_LBRACKET))
    {
        // 位选择赋值: q[3:0] <= ...
        return parseBitSelect(lhsNode.release());
    }

    return lhsNode;
}

// ==================== 模块实例化解析 ====================
// module_name inst_name (.port1(sig1), .port2(sig2));
// 或 module_name inst_name (sig1, sig2);   (位置连接)

std::unique_ptr<ASTNode> Parser::parseModuleInstantiation(const std::string& moduleName)
{
    // 消耗模块名（已由调用者提供）
    // 消耗实例名
    Token instName = expect(TOKEN_IDENTIFIER, "Expected instance name after module name");

    auto instNode = createNode("module_inst", moduleName);
    instNode->children.push_back(createNode("inst_name", instName.value));

    expect(TOKEN_LPAREN, "Expected '(' in module instantiation");

    // 解析端口连接
    while (!check(TOKEN_RPAREN) && !check(TOKEN_EOF))
    {
        if (check(TOKEN_DOT))
        {
            // 命名连接: .portname(signal) 或 .portname(signal[msb:lsb])
            advance();  // 跳过 '.'
            Token portName = expect(TOKEN_IDENTIFIER, "Expected port name after '.'");
            expect(TOKEN_LPAREN, "Expected '(' after port name");

            // 解析信号（可能带位选择）
            std::unique_ptr<ASTNode> sigNode;
            if (check(TOKEN_NUMBER))
            {
                Token num = currentToken();
                advance();
                sigNode = createNode("number", num.value);
            }
            else
            {
                Token sigName = expect(TOKEN_IDENTIFIER, "Expected signal name");
                sigNode = createNode("var", sigName.value);
                // 检查位选择: sig[msb:lsb]
                if (check(TOKEN_LBRACKET))
                {
                    sigNode = parseBitSelect(sigNode.release());
                }
            }
            expect(TOKEN_RPAREN, "Expected ')' after signal name");

            auto connNode = createNode("named_conn", portName.value);
            connNode->children.push_back(std::move(sigNode));
            instNode->children.push_back(std::move(connNode));
        }
        else if (check(TOKEN_NUMBER))
        {
            // 位置连接: 常量
            Token num = currentToken();
            advance();
            auto connNode = createNode("pos_conn", "");
            connNode->children.push_back(createNode("number", num.value));
            instNode->children.push_back(std::move(connNode));
        }
        else if (check(TOKEN_IDENTIFIER))
        {
            // 位置连接: 信号名（可能带位选择）
            Token sigName = currentToken();
            advance();
            auto sigNode = createNode("var", sigName.value);
            if (check(TOKEN_LBRACKET))
            {
                sigNode = parseBitSelect(sigNode.release());
            }
            auto connNode = createNode("pos_conn", "");
            connNode->children.push_back(std::move(sigNode));
            instNode->children.push_back(std::move(connNode));
        }
        else
        {
            throw std::runtime_error("Parser Error: Unexpected token in port connection: " + currentToken().value);
        }

        if (!check(TOKEN_RPAREN))
            expect(TOKEN_COMMA, "Expected ',' or ')' in port connections");
    }

    expect(TOKEN_RPAREN, "Expected ')' after port connections");
    expect(TOKEN_SEMICOLON, "Expected ';' after module instantiation");

    return instNode;
}
