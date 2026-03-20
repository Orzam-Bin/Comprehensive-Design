#include "lexer.h"
#include <fstream>
#include <stdexcept>
#include <iterator>
#include <cctype>

// -------------------------- 私有辅助函数实现 --------------------------
// 读取文件内容到字符串
std::string Lexer::readFile(const std::string& filePath) {
    std::ifstream file(filePath, std::ios::in | std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("Lexer Error: 无法打开文件 - " + filePath);
    }

    std::string content;
    // 预分配内存提升读取效率
    file.seekg(0, std::ios::end);
    content.reserve(file.tellg());
    file.seekg(0, std::ios::beg);

    // 读取整个文件内容
    content.assign(
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()
    );
    file.close();
    return content;
}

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

// 解析标识符（Verilog规则：字母/下划线开头，字母/数字/下划线组成）
std::string Lexer::parseIdentifier() {
    size_t start = pos_;
    while (pos_ < len_) {
        char c = input_[pos_];
        if (isalnum(c) || c == '_') {
            pos_++;
        }
        else {
            break;
        }
    }
    return input_.substr(start, pos_ - start);
}

// 获取下一个Token（核心解析逻辑）
Token Lexer::nextToken() {
    skipWhitespace(); // 先跳过所有空白符

    // 解析完毕：返回空值Token作为结束标记
    if (pos_ >= len_) {
        return Token{ TOKEN_IDENTIFIER, "" };
    }

    char curr_char = input_[pos_];

    // 1. 解析单字符运算符
    if (curr_char == '&') {
        pos_++;
        return Token{ TOKEN_AND, "&" };
    }
    else if (curr_char == '|') {
        pos_++;
        return Token{ TOKEN_OR, "|" };
    }
    else if (curr_char == '!') {
        pos_++;
        return Token{ TOKEN_NOT, "!" };
    }
    else if (curr_char == ';') {
        pos_++;
        return Token{ TOKEN_SEMICOLON, ";" };
    }

    // 2. 解析标识符/关键字（assign）
    if (isalpha(curr_char) || curr_char == '_') {
        std::string ident = parseIdentifier();
        // 判断是否是关键字assign
        if (ident == "assign") {
            return Token{ TOKEN_ASSIGN, ident };
        }
        // 普通标识符
        return Token{ TOKEN_IDENTIFIER, ident };
    }

    // 3. 未知字符：抛出异常
    throw std::runtime_error(
        "Lexer Error: 未知字符 '" + std::string(1, curr_char) +
        "' (位置: " + std::to_string(pos_) + ")"
    );
}

// -------------------------- 核心接口实现（基于原始框架修改） --------------------------
std::vector<Token> Lexer::tokenize(const std::string& filePath) {
    // 1. 初始化返回容器（保留原始代码的tokens定义）
    std::vector<Token> tokens;

    // 2. 读取文件内容并初始化解析状态
    input_ = readFile(filePath);
    pos_ = 0;
    len_ = input_.size(); // 若len_是const，需调整定义为非const（见下方说明）

    // 3. 循环解析所有Token
    Token token = nextToken();
    while (!token.value.empty()) { // 以空value作为结束标记
        tokens.push_back(token);
        token = nextToken();
    }

    // 4. 返回Token列表（保留原始代码的return逻辑）
    return tokens;
}