#pragma once
#include "../Common/common.h"  // 引入你的 TokenType/Token 定义
#include <string>
#include <vector>
#include <fstream>
#include <cctype>
#include <stdexcept>
#include <algorithm>

class Lexer {
private:
    // 解析状态（非const，避免const_cast违规）
    std::string input_;  // 存储文件内容
    size_t pos_;         // 当前解析位置
    size_t len_;         // 输入内容长度

    // 辅助函数：跳过空白符（空格、制表符、换行、回车）
    void skipWhitespace();

    // 辅助函数：解析标识符/关键字（module/assign/input/output）
    std::string parseIdentifier();

    // 辅助函数：解析Verilog数字（1'b0、32'hFF、5'd10等）
    std::string parseNumber();

    // 辅助函数：读取文件内容到字符串（二进制模式避免换行符问题）
    std::string readFile(const std::string& filePath);

    // 核心：获取下一个Token
    Token nextToken();

public:
    // 构造函数：初始化解析状态
    Lexer() : pos_(0), len_(0) {}

    // 核心接口：完全兼容原始框架，输入文件路径，输出Token列表
    std::vector<Token> tokenize(const std::string& filePath);
};