#pragma once
#include "../Common/common.h"
#include <string>

class NetPlotter {
public:
    // Export RTLIL::Design to Graphviz dot file
    // filename can be with or without path, will output to Output/<basename>.dot
    static void exportToDot(const RTLIL::Design& design, const std::string& filename);
};