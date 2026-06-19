#pragma once
#include <string>
#include <vector>
#include <map>

namespace RTLIL {

    struct Wire {
        std::string name;
        int width = 1;  // 位宽，默认为 1
    };

    struct Cell {
        std::string type;  // and, or, not
        std::map<std::string, std::string> connections;
        std::map<std::string, std::string> parameters;  // 新增：参数，如 OFFSET, Y_WIDTH
    };

    struct Module {
        std::string name;
        std::vector<Wire> wires;
        std::vector<Cell> cells;
    };

    struct Design {
        std::vector<Module> modules;
    };

}