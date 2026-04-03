#pragma once
#include <string>
#include <vector>
#include <map>

namespace RTLIL {

    struct Wire {
        std::string name;
    };

    struct Cell {
        std::string type;  // and, or, not
        std::map<std::string, std::string> connections;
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