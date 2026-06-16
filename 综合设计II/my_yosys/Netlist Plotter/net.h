#pragma once
#include "../Common/common.h"
#include <string>

class NetPlotter {
public:

    static void exportToDot(const RTLIL::Design& design, const std::string& filename,
        const std::string& layout = "lr",
        const std::string& statsLabel = "");

    static void exportToDotDiff(const RTLIL::Design& before, const RTLIL::Design& after,
        const std::string& filename);
};