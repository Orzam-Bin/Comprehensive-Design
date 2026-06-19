#pragma once

#include "../Common/common.h"
#include <string>

class AstToDot {
public:
    // 将 RTLIL::Design 导出为 Graphviz dot 文件
    // filename 可以是带路径或纯文件名的基本名称，最终输出到 Output/DOT/<basename>.dot
    static void exportToDot(const RTLIL::Design& design, const std::string& filename);
};