#pragma once
#include <string>

enum TokenType {
    // 关键字
    TOKEN_MODULE,
    TOKEN_ASSIGN,
    TOKEN_INPUT,
    TOKEN_OUTPUT,
    TOKEN_ENDMODULE,

    // 操作符
    TOKEN_EQ,       // =
    TOKEN_AND,      // &
    TOKEN_OR,       // |
    TOKEN_XOR,      // ^
    TOKEN_NOT,      // !

    // 基础元素
    TOKEN_IDENTIFIER,  // 标识符（变量名）
    TOKEN_NUMBER,      // Verilog数字（1'b0、32'hFF等）

    // 符号
    TOKEN_COMMA,       // ,
    TOKEN_SEMICOLON,   // ;
    TOKEN_LPAREN,      // (
    TOKEN_RPAREN,      // )

    // 辅助标记
    TOKEN_EOF          // 解析结束
};

struct Token {
    TokenType type;
    std::string value;
};