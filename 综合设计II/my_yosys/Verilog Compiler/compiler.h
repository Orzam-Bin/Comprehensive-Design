#pragma once
#include "lexer.h"
#include "parser.h"
#include "ast-to-rtl.h"
#include "../Common/common.h"
#include "../Yosys Optimization/opt.h"

class Compiler
{
public:
    // 保留原两个导出参数，新增 quiet (默认 false) 用于仅静默模式（不触发导出）
    RTLIL::Design compile(const std::string &filePath, bool forceExportIl = false, bool forceExportDot = false, bool quiet = false);
};