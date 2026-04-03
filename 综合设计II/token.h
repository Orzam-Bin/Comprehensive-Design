#pragma once
#include <string>

enum TokenType {
    // 关键字
    TOKEN_MODULE,
    TOKEN_ASSIGN,
    TOKEN_INPUT,
    TOKEN_OUTPUT,
    TOKEN_REG,
    TOKEN_ALWAYS,
    TOKEN_INITIAL,
    TOKEN_BEGIN,
    TOKEN_END,
    TOKEN_IF,
    TOKEN_ELSE,
    TOKEN_ENDMODULE,

    // 位运算
    TOKEN_BIT_AND, 
    TOKEN_BIT_OR, 
    TOKEN_BIT_XOR, 
    TOKEN_BIT_NOT,
    // 逻辑运算
    TOKEN_LOGICAL_AND,
    TOKEN_LOGICAL_OR, 
    TOKEN_LOGICAL_NOT,
    // 关系运算 
    TOKEN_NOT_EQ,
    TOKEN_LT,
    TOKEN_GT, 
    TOKEN_LE, 
    TOKEN_GE,

    // 移位运算
    TOKEN_SHIFT_LEFT, 
    TOKEN_SHIFT_RIGHT,

    // 操作符
    TOKEN_EQ,       // =
    TOKEN_AND,      // &
    TOKEN_OR,       // |
    TOKEN_XOR,      // ^ (二元异或)
    TOKEN_NOT,      // !
    TOKEN_PLUS,     // +
    TOKEN_MINUS,    // -
    TOKEN_MUL,      // *
    TOKEN_EQ_EQ,    // ==
    TOKEN_SHIFT_L,  // <<

    // 基础元素
    TOKEN_IDENTIFIER,  // 标识符（变量名）
    TOKEN_NUMBER,      // Verilog数字（1'b0、32'hFF等）

    // 符号
    TOKEN_COMMA,       // ,
    TOKEN_SEMICOLON,   // ;
    TOKEN_LPAREN,      // (
    TOKEN_RPAREN,      // )
    TOKEN_LBRACE,
    TOKEN_RBRACE, 
    TOKEN_LBRACKET,
    TOKEN_RBRACKET,
    TOKEN_COLON,

    // 辅助标记
    TOKEN_EOF,          // 解析结束

      // 其他符号
    TOKEN_AT,
    TOKEN_WIRE,
    TOKEN_POSEDGE,
    TOKEN_NEGEDGE, 
    

};

struct Token {
    TokenType type;
    std::string value;
};