#pragma once
#include "../Common/common.h"  // 包含 TokenType/Token 定义
#include <string>
#include <vector>
#include <fstream>
#include <cctype>
#include <stdexcept>
#include <algorithm>

class Lexer {
private:
    std::string input_;  // 存储文件内容
    size_t pos_;         // 当前解析位置
    size_t len_;         // 输入数据长度

    // 跳过空白字符（空格、制表符、换行、回车）和注释
    void skipWhitespaceAndComments();

    // 跳过单行注释 //
    void skipLineComment();

    // 跳过多行注释 /* */
    void skipBlockComment();

    // 解析标识符/关键字（module/assign/input/output/reg/always等）
    std::string parseIdentifier();

    // 解析Verilog数字（1'b0、32'hFF、5'd10等）
    std::string parseNumber();

    // 从文件读取内容（二进制模式避免换行符问题）
    std::string readFile(const std::string& filePath);

    // 核心：获取下一个Token（重构为switch-case实现）
    Token nextToken();

public:
    // 构造函数初始化解析状态
    Lexer() : pos_(0), len_(0) {}

    // 对外接口：传入文件路径，返回Token列表
    std::vector<Token> tokenize(const std::string& filePath);

    // 重载：直接传入字符串解析（新增，满足输入string需求）
    std::vector<Token> tokenizeString(const std::string& input);
};