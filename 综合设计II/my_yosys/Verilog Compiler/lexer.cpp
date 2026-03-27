#include "lexer.h"

// ===================== 核心接口实现（兼容原始框架）=====================
std::vector<Token> Lexer::tokenize(const std::string& filePath) {
    std::vector<Token> tokens;  // 保留原始代码的初始化逻辑

    // 1. 读取文件内容并初始化解析状态
    input_ = readFile(filePath);
    pos_ = 0;
    len_ = input_.size();

    // 2. 循环解析所有Token，直到TOKEN_EOF
    Token token = nextToken();
    while (token.type != TOKEN_EOF) {
        tokens.push_back(token);
        token = nextToken();
    }

    return tokens;  // 保留原始代码的返回逻辑
}

// ===================== 私有辅助函数实现 =====================
// 跳过空白符（空格、制表符、换行、回车）
void Lexer::skipWhitespace() {
    while (pos_ < len_) {
        char c = input_[pos_];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            pos_++;
        }
        else {
            break;
        }
    }
}

// 解析标识符/关键字（严格遵循Verilog规则）
std::string Lexer::parseIdentifier() {
    size_t start = pos_;
    // Verilog标识符规则：字母/下划线开头，后跟字母/数字/下划线
    while (pos_ < len_ && (isalnum(input_[pos_]) || input_[pos_] == '_')) {
        pos_++;
    }
    return input_.substr(start, pos_ - start);
}

// 解析Verilog数字（支持1'b0、32'hFF、5'd10、123等格式）
std::string Lexer::parseNumber() {
    size_t start = pos_;

    // 第一步：解析位宽（数字部分，可选）
    if (isdigit(input_[pos_])) {
        while (pos_ < len_ && isdigit(input_[pos_])) {
            pos_++;
        }
    }

    // 第二步：解析基数符（'b/'B、'h/'H、'd/'D、'o/'O）
    if (pos_ < len_ && input_[pos_] == '\'') {
        pos_++;  // 跳过'
        if (pos_ < len_ && (input_[pos_] == 'b' || input_[pos_] == 'B' ||
            input_[pos_] == 'h' || input_[pos_] == 'H' ||
            input_[pos_] == 'd' || input_[pos_] == 'D' ||
            input_[pos_] == 'o' || input_[pos_] == 'O')) {
            pos_++;  // 跳基数符

            // 第三步：解析数值部分（匹配对应进制）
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
                "Lexer Error: 无效数字格式（缺少合法基数符b/h/d/o） at pos " + std::to_string(pos_)
            );
        }
    }
    else {
        // 纯数字（无基数符，默认十进制）
        while (pos_ < len_ && isdigit(input_[pos_])) {
            pos_++;
        }
    }

    // 校验是否解析到有效数字
    if (start == pos_) {
        throw std::runtime_error(
            "Lexer Error: 无效数字 at pos " + std::to_string(pos_)
        );
    }

    return input_.substr(start, pos_ - start);
}

// 读取文件内容（二进制模式，处理大文件更高效）
std::string Lexer::readFile(const std::string& filePath) {
    std::ifstream file(filePath, std::ios::in | std::ios::binary);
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

// 核心：获取下一个Token（覆盖所有要求的词法单元）
Token Lexer::nextToken() {
    skipWhitespace();  // 先跳过所有空白符

    // 解析结束，返回TOKEN_EOF
    if (pos_ >= len_) {
        return Token{ TOKEN_EOF, "" };
    }

    char curr_char = input_[pos_];

    // 1. 解析单字符操作符/符号
    if (curr_char == '=') {
        pos_++;
        return Token{ TOKEN_EQ, "=" };
    }
    else if (curr_char == '&') {
        pos_++;
        return Token{ TOKEN_AND, "&" };
    }
    else if (curr_char == '|') {
        pos_++;
        return Token{ TOKEN_OR, "|" };
    }
    else if (curr_char == '^') {
        pos_++;
        return Token{ TOKEN_XOR, "^" };
    }
    else if (curr_char == '!') {
        pos_++;
        return Token{ TOKEN_NOT, "!" };
    }
    else if (curr_char == ';') {
        pos_++;
        return Token{ TOKEN_SEMICOLON, ";" };
    }
    else if (curr_char == ',') {
        pos_++;
        return Token{ TOKEN_COMMA, "," };
    }
    else if (curr_char == '(') {
        pos_++;
        return Token{ TOKEN_LPAREN, "(" };
    }
    else if (curr_char == ')') {
        pos_++;
        return Token{ TOKEN_RPAREN, ")" };
    }

    // 2. 解析Verilog数字（以数字开头）
    if (isdigit(curr_char)) {
        std::string num_str = parseNumber();
        return Token{ TOKEN_NUMBER, num_str };
    }

    // 3. 解析标识符/关键字（字母/下划线开头）
    if (isalpha(curr_char) || curr_char == '_') {
        std::string ident_str = parseIdentifier();
        // 转换为小写，支持Verilog关键字大小写不敏感（可选，根据需求调整）
        std::string ident_lower = ident_str;
        std::transform(ident_lower.begin(), ident_lower.end(), ident_lower.begin(), ::tolower);

        // 匹配关键字
        if (ident_lower == "module") {
            return Token{ TOKEN_MODULE, ident_str };
        }
        else if (ident_lower == "endmodule") {
            return Token{ TOKEN_ENDMODULE, ident_str };
		}
        else if (ident_lower == "assign") {
            return Token{ TOKEN_ASSIGN, ident_str };
        }
        else if (ident_lower == "input") {
            return Token{ TOKEN_INPUT, ident_str };
        }
        else if (ident_lower == "output") {
            return Token{ TOKEN_OUTPUT, ident_str };
        }
        else {
            // 普通标识符
            return Token{ TOKEN_IDENTIFIER, ident_str };
        }
    }

    // 未知字符，抛出异常（携带位置信息）
    throw std::runtime_error(
        "Lexer Error: 未知字符 '" + std::string(1, curr_char) + "' at pos " + std::to_string(pos_)
    );
}