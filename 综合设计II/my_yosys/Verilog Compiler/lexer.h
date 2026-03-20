#pragma once
#include "../Common/common.h"  // 假设这里包含了你的 token.h（已定义 TokenType/Token）
#include <string>
#include <vector>
#include <fstream>
#include <cctype>
#include <stdexcept>

// 确认使用 token.h 中定义的 TokenType（带TOKEN_前缀）
// TokenType 枚举：TOKEN_ASSIGN/TOKEN_IDENTIFIER/TOKEN_AND/TOKEN_OR/TOKEN_NOT/TOKEN_SEMICOLON
// Token 结构体：type(TokenType) + value(std::string)

class Lexer {
private:
    // 私有成员：存储文件内容、当前解析位置、内容长度
    std::string input_;
    size_t pos_;
    size_t len_;

    // 辅助函数：跳过空白符（空格、制表符、换行）
    void skipWhitespace() {
        while (pos_ < len_ && isspace(input_[pos_])) {
            pos_++;
        }
    }

    // 辅助函数：解析标识符（字母/下划线开头，字母/数字/下划线组成）
    std::string parseIdentifier() {
        size_t start = pos_;
        // 标识符规则：首字符是字母/下划线，后续可跟字母/数字/下划线
        while (pos_ < len_ && (isalnum(input_[pos_]) || input_[pos_] == '_')) {
            pos_++;
        }
        return input_.substr(start, pos_ - start);
    }

    // 辅助函数：获取下一个 Token（核心解析逻辑，适配你的 TokenType 命名）
    Token nextToken() {
        skipWhitespace(); // 先跳过空白符

        // 解析完毕，返回一个"空"Token（你可以自定义EOF标识，比如新增TOKEN_EOF）
        if (pos_ >= len_) {
            // 若 token.h 无EOF，可临时返回TOKEN_IDENTIFIER+空值，或新增TOKEN_EOF
            return Token{ TOKEN_IDENTIFIER, "" };
        }

        char curr_char = input_[pos_];

        // 1. 解析运算符：&(TOKEN_AND) |(TOKEN_OR) !(TOKEN_NOT) ;(TOKEN_SEMICOLON)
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

        // 2. 解析标识符/关键字（assign → TOKEN_ASSIGN）
        if (isalpha(curr_char) || curr_char == '_') {
            std::string ident = parseIdentifier();
            // 判断是否是关键字 assign → 匹配 TOKEN_ASSIGN
            if (ident == "assign") {
                return Token{ TOKEN_ASSIGN, ident };
            }
            // 普通标识符 → 匹配 TOKEN_IDENTIFIER
            return Token{ TOKEN_IDENTIFIER, ident };
        }

        // 3. 未知字符：抛出异常（便于调试）
        throw std::runtime_error(
            "Unexpected character '" + std::string(1, curr_char) +
            "' at position " + std::to_string(pos_)
        );
    }

    // 辅助函数：读取文件内容到字符串
    std::string readFile(const std::string& filePath) {
        std::ifstream file(filePath);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open file: " + filePath);
        }
        // 读取整个文件内容
        return std::string(
            (std::istreambuf_iterator<char>(file)),
            std::istreambuf_iterator<char>()
        );
    }

public:
    // 构造函数：初始化（空构造，因为 tokenize 会重新读取文件）
    Lexer() : input_(""), pos_(0), len_(0) {}

    // 核心接口：输入文件路径，输出 Token 列表（完全匹配你的原始框架）
    std::vector<Token> tokenize(const std::string& filePath) {
        // 1. 读取文件内容
        input_ = readFile(filePath);
        pos_ = 0;
        const size_t new_len = input_.size();
        const_cast<size_t&>(len_) = new_len; // 适配 const 成员的临时方案

        // 2. 逐行解析生成 Token 列表
        std::vector<Token> tokens;
        Token token = nextToken();
        // 循环直到解析完所有内容（通过空值判断结束）
        while (!token.value.empty()) {
            tokens.push_back(token);
            token = nextToken();
        }

        return tokens;
    }
};