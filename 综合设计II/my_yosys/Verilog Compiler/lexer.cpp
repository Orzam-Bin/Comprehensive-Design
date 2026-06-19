#include "lexer.h"
#include <algorithm>

// 对外接口：解析文件
std::vector<Token> Lexer::tokenize(const std::string& filePath) {
    std::vector<Token> tokens;
    // 1. 读取文件内容并初始化解析状态
    input_ = readFile(filePath);
    pos_ = 0;
    len_ = input_.size();

    // 2. 循环解析Token直到EOF
    Token token = nextToken();
    while (token.type != TOKEN_EOF) {
        tokens.push_back(token);
        token = nextToken();
    }

    return tokens;
}

// 新增：直接解析字符串（满足输入string的需求）
std::vector<Token> Lexer::tokenizeString(const std::string& input) {
    std::vector<Token> tokens;
    input_ = input;
    pos_ = 0;
    len_ = input_.size();

    Token token = nextToken();
    while (token.type != TOKEN_EOF) {
        tokens.push_back(token);
        token = nextToken();
    }

    return tokens;
}

// 跳过空白字符和注释
void Lexer::skipWhitespaceAndComments() {
    while (pos_ < len_) {
        char c = input_[pos_];
        // 跳过普通空白符
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            pos_++;
        }
        // 检测单行注释 //
        else if (c == '/' && pos_ + 1 < len_ && input_[pos_ + 1] == '/') {
            skipLineComment();
        }
        // 检测多行注释 /*
        else if (c == '/' && pos_ + 1 < len_ && input_[pos_ + 1] == '*') {
            skipBlockComment();
        }
        else {
            break;
        }
    }
}

// 跳过单行注释 //
void Lexer::skipLineComment() {
    pos_ += 2;  // 跳过//
    while (pos_ < len_ && input_[pos_] != '\n') {
        pos_++;
    }
}

// 跳过多行注释 /* */
void Lexer::skipBlockComment() {
    pos_ += 2;  // 跳过/*
    while (pos_ < len_) {
        if (input_[pos_] == '*' && pos_ + 1 < len_ && input_[pos_ + 1] == '/') {
            pos_ += 2;  // 跳过*/
            break;
        }
        pos_++;
    }
    // 检测未闭合的多行注释
    if (pos_ >= len_) {
        throw std::runtime_error("Lexer Error: 未闭合的多行注释 /* */");
    }
}

// 解析标识符/关键字
std::string Lexer::parseIdentifier() {
    size_t start = pos_;
    // Verilog标识符规则：字母/下划线开头，后跟字母/数字/下划线
    while (pos_ < len_ && (isalnum(input_[pos_]) || input_[pos_] == '_')) {
        pos_++;
    }
    return input_.substr(start, pos_ - start);
}

// 解析Verilog数字
std::string Lexer::parseNumber() {
    size_t start = pos_;

    // 第一部分：位宽（数字，可选）
    if (isdigit(input_[pos_])) {
        while (pos_ < len_ && isdigit(input_[pos_])) {
            pos_++;
        }
    }

    // 第二部分：基数符 'b/'B/'h/'H/'d/'D/'o/'O
    if (pos_ < len_ && input_[pos_] == '\'') {
        pos_++;  // 跳过'
        if (pos_ < len_ && (input_[pos_] == 'b' || input_[pos_] == 'B' ||
            input_[pos_] == 'h' || input_[pos_] == 'H' ||
            input_[pos_] == 'd' || input_[pos_] == 'D' ||
            input_[pos_] == 'o' || input_[pos_] == 'O')) {
            pos_++;  // 跳基数符

            // 第三部分：数字值（匹配对应进制）
            char base = tolower(input_[pos_ - 1]);
            while (pos_ < len_) {
                char c = input_[pos_];
                bool is_valid = false;
                switch (base) {
                case 'b': is_valid = (c == '0' || c == '1'); break;    // 二进制
                case 'h': is_valid = isxdigit(c); break;               // 十六进制
                case 'd': is_valid = isdigit(c); break;                // 十进制
                case 'o': is_valid = (c >= '0' && c <= '7'); break;    // 八进制
                default: break;
                }
                if (is_valid) {
                    pos_++;
                }
                else {
                    break;
                }
            }
        }
        else {
            throw std::runtime_error(
                "Lexer Error: 无效数字格式，缺少合法基数符(b/h/d/o) at pos " + std::to_string(pos_)
            );
        }
    }
    else {
        // 纯数字（无基数符，默认十进制）
        while (pos_ < len_ && isdigit(input_[pos_])) {
            pos_++;
        }
    }

    // 验证是否解析到有效数字
    if (start == pos_) {
        throw std::runtime_error(
            "Lexer Error: 无效数字 at pos " + std::to_string(pos_)
        );
    }

    return input_.substr(start, pos_ - start);
}

// 读取文件内容
std::string Lexer::readFile(const std::string& filePath) {
    // 规范化路径：将 Windows 反斜杠转换为正斜杠
    std::string normalizedPath = filePath;
    std::replace(normalizedPath.begin(), normalizedPath.end(), '\\', '/');
    std::ifstream file(normalizedPath, std::ios::in | std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("Lexer Error: 无法打开文件 - " + filePath);
    }

    // 预分配内存提升效率
    std::string content;
    file.seekg(0, std::ios::end);
    content.reserve(static_cast<size_t>(file.tellg()));
    file.seekg(0, std::ios::beg);

    // 读取整个文件
    content.assign(
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()
    );

    file.close();
    return content;
}

// 重构为switch-case实现的nextToken
Token Lexer::nextToken() {
    skipWhitespaceAndComments();  // 跳过空白和注释

    // 到达输入末尾返回EOF
    if (pos_ >= len_) {
        return Token{ TOKEN_EOF, "" };
    }

    char curr_char = input_[pos_];
    Token token;

    // 核心：switch-case解析单字符/多字符操作符
    switch (curr_char) {
        // 单字符基础符号
    case '=': {
        // 检测 == （关系运算等于）
        if (pos_ + 1 < len_ && input_[pos_ + 1] == '=') {
            pos_ += 2;
            token = { TOKEN_EQ_EQ, "==" };
        }
        else {
            pos_++;
            token = { TOKEN_EQ, "=" };
        }
        break;
    }
    case '&': {
        // 检测 && （逻辑与）
        if (pos_ + 1 < len_ && input_[pos_ + 1] == '&') {
            pos_ += 2;
            token = { TOKEN_LOGICAL_AND, "&&" };
        }
        else {
            pos_++;
            token = { TOKEN_BIT_AND, "&" };
        }
        break;
    }
    case '|': {
        // 检测 || （逻辑或）
        if (pos_ + 1 < len_ && input_[pos_ + 1] == '|') {
            pos_ += 2;
            token = { TOKEN_LOGICAL_OR, "||" };
        }
        else {
            pos_++;
            token = { TOKEN_BIT_OR, "|" };
        }
        break;
    }
    case '!': {
        // 检测 != （关系运算不等于）
        if (pos_ + 1 < len_ && input_[pos_ + 1] == '=') {
            pos_ += 2;
            token = { TOKEN_NOT_EQ, "!=" };
        }
        else {
            pos_++;
            token = { TOKEN_LOGICAL_NOT, "!" };
        }
        break;
    }
    case '<': {
        // 检测 <= （小于等于）/ << （左移）
        if (pos_ + 1 < len_ && input_[pos_ + 1] == '=') {
            pos_ += 2;
            token = { TOKEN_LE, "<=" };
        }
        else if (pos_ + 1 < len_ && input_[pos_ + 1] == '<') {
            pos_ += 2;
            token = { TOKEN_SHIFT_L, "<<" };
        }
        else {
            pos_++;
            token = { TOKEN_LT, "<" };
        }
        break;
    }
    case '>': {
        // 检测 >= （大于等于）/ >> （右移）
        if (pos_ + 1 < len_ && input_[pos_ + 1] == '=') {
            pos_ += 2;
            token = { TOKEN_GE, ">=" };
        }
        else if (pos_ + 1 < len_ && input_[pos_ + 1] == '>') {
            pos_ += 2;
            token = { TOKEN_SHIFT_RIGHT, ">>" };
        }
        else {
            pos_++;
            token = { TOKEN_GT, ">" };
        }
        break;
    }
    case '~': {
        pos_++;
        token = { TOKEN_BIT_NOT, "~" };  // 按位取反
        break;
    }
    case '@': {
        pos_++;
        token = { TOKEN_AT, "@" };  // 事件控制符
        break;
    }
    case '.': {
        pos_++;
        token = { TOKEN_DOT, "." };  // 端口连接符
        break;
    }
    case ':': {
        pos_++;
        token = { TOKEN_COLON, ":" };  // 冒号（位选择/范围）
        break;
    }
    case ';': {
        pos_++;
        token = { TOKEN_SEMICOLON, ";" };
        break;
    }
    case ',': {
        pos_++;
        token = { TOKEN_COMMA, "," };
        break;
    }
    case '(': {
        pos_++;
        token = { TOKEN_LPAREN, "(" };
        break;
    }
    case ')': {
        pos_++;
        token = { TOKEN_RPAREN, ")" };
        break;
    }
    case '{': {
        pos_++;
        token = { TOKEN_LBRACE, "{" };  // 位拼接符左
        break;
    }
    case '}': {
        pos_++;
        token = { TOKEN_RBRACE, "}" };  // 位拼接符右
        break;
    }
    case '[': {
        pos_++;
        token = { TOKEN_LBRACKET, "[" };  // 索引选择符左
        break;
    }
    case ']': {
        pos_++;
        token = { TOKEN_RBRACKET, "]" };  // 索引选择符右
        break;
    }
    case '^': {
        pos_++;
        token = { TOKEN_BIT_XOR, "^" };  // 按位异或
        break;
    }
    case '+': {
        pos_++;
        token = { TOKEN_PLUS, "+" };
        break;
    }
    case '-': {
        pos_++;
        token = { TOKEN_MINUS, "-" };
        break;
    }
    case '*': {
        pos_++;
        token = { TOKEN_MUL, "*" };
        break;
    }
    case '/': {
        pos_++;
        token = { TOKEN_DIV, "/" };
        break;
    }
    case '\\': {  // Verilog escaped identifier: backslash-identifier terminated by whitespace
        pos_++;  // skip the backslash
        size_t start = pos_;
        while (pos_ < len_ && input_[pos_] != ' ' && input_[pos_] != '\t' &&
               input_[pos_] != '\n' && input_[pos_] != '\r') {
            pos_++;
        }
        if (pos_ == start) {
            throw std::runtime_error(
                "Lexer Error: 空转义标识符 at pos " + std::to_string(pos_ - 1)
            );
        }
        std::string escapedIdent = input_.substr(start, pos_ - start);
        token = { TOKEN_IDENTIFIER, escapedIdent };
        break;
    }
    case '?': {
        pos_++;
        token = { TOKEN_QUESTION, "?" };  // 三元运算符问号
        break;
    }
            // 数字解析
    case '0': case '1': case '2': case '3': case '4':
    case '5': case '6': case '7': case '8': case '9': {
        std::string num_str = parseNumber();
        token = { TOKEN_NUMBER, num_str };
        break;
    }
            // 标识符/关键字（字母/下划线开头）
    case 'a': case 'b': case 'c': case 'd': case 'e': case 'f': case 'g':
    case 'h': case 'i': case 'j': case 'k': case 'l': case 'm': case 'n':
    case 'o': case 'p': case 'q': case 'r': case 's': case 't': case 'u':
    case 'v': case 'w': case 'x': case 'y': case 'z':
    case 'A': case 'B': case 'C': case 'D': case 'E': case 'F': case 'G':
    case 'H': case 'I': case 'J': case 'K': case 'L': case 'M': case 'N':
    case 'O': case 'P': case 'Q': case 'R': case 'S': case 'T': case 'U':
    case 'V': case 'W': case 'X': case 'Y': case 'Z':
    case '_': {
        std::string ident_str = parseIdentifier();
        std::string ident_lower = ident_str;
        std::transform(ident_lower.begin(), ident_lower.end(), ident_lower.begin(), ::tolower);

        // 匹配扩展关键字
        if (ident_lower == "module") token = { TOKEN_MODULE, ident_str };
        else if (ident_lower == "assign") token = { TOKEN_ASSIGN, ident_str };
        else if (ident_lower == "input") token = { TOKEN_INPUT, ident_str };
        else if (ident_lower == "output") token = { TOKEN_OUTPUT, ident_str };
        else if (ident_lower == "reg") token = { TOKEN_REG, ident_str };
        else if (ident_lower == "wire")    token = { TOKEN_WIRE, ident_str };
        else if (ident_lower == "always") token = { TOKEN_ALWAYS, ident_str };
        else if (ident_lower == "initial") token = { TOKEN_INITIAL, ident_str };
        else if (ident_lower == "begin") token = { TOKEN_BEGIN, ident_str };
        else if (ident_lower == "end") token = { TOKEN_END, ident_str };
        else if (ident_lower == "endmodule") token = { TOKEN_ENDMODULE, ident_str };
        else if (ident_lower == "if") token = { TOKEN_IF, ident_str };
        else if (ident_lower == "else") token = { TOKEN_ELSE, ident_str };
        else if (ident_lower == "posedge") token = { TOKEN_POSEDGE, ident_str };
        else if (ident_lower == "negedge") token = { TOKEN_NEGEDGE, ident_str };
        else if (ident_lower == "or")      token = { TOKEN_OR, ident_str };
        else token = { TOKEN_IDENTIFIER, ident_str };  // 普通标识符
        break;
    }
            // 未知字符
    default: {
        throw std::runtime_error(
            "Lexer Error: 未知字符 '" + std::string(1, curr_char) + "' at pos " + std::to_string(pos_)
        );
    }
    }

    return token;
}

