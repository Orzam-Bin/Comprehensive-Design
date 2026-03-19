#pragma once
#include <string>

enum TokenType {
    TOKEN_ASSIGN,
    TOKEN_IDENTIFIER,
    TOKEN_AND,
    TOKEN_OR,
    TOKEN_NOT,
    TOKEN_SEMICOLON
};

struct Token {
    TokenType type;
    std::string value;
};