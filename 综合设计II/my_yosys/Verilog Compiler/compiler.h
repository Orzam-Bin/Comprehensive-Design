#pragma once
#include "lexer.h"
#include "parser.h"
#include "ast-to-rtl.h"
#include "../Common/common.h"
#include "../Yosys Optimization/opt.h"

class Compiler
{
public:
    // 保留原两个导出参数，新增 quiet (默认 false) 用于静默编译（不打印详细分析）
    RTLIL::Design compile(const std::string &filePath, bool forceExportIl = false, bool forceExportDot = false, bool quiet = false);

    // 公有：打印 RTLIL 详细信息（供 show_rtlil 调用）
    static void printDesign(const RTLIL::Design &design);
};