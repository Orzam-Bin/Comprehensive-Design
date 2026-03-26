#pragma once
#include <string>

enum TokenType {
    TOKEN_MODULE,      // module关键字
    TOKEN_ASSIGN,      // assign关键字
    TOKEN_INPUT,       // input关键字
    TOKEN_OUTPUT,      // output关键字
    TOKEN_IDENTIFIER,  // 标识符
    TOKEN_NUMBER,      // 数字常量
    TOKEN_AND,         // &
    TOKEN_OR,          // |
    TOKEN_NOT,         // !
    TOKEN_XOR,         // ^
    TOKEN_EQ,          // =
    TOKEN_SEMICOLON,   // ;
    TOKEN_LPAREN,      // (
    TOKEN_RPAREN,      // )
    TOKEN_EOF          // 文件结束
};

struct Token {
    TokenType type;
    std::string value;
};