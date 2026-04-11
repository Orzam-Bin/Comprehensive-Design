#pragma once
#include "../Common/common.h"
#include <unordered_set>
#include <string>
#include <sstream>
#include <fstream>
#include <iostream>
#include <direct.h>  
#include <cerrno>     

class AstToRtl {
public:
    RTLIL::Design convert(std::unique_ptr<ASTNode> rootNode);
    void exportToIL(const RTLIL::Design& design, const std::string& filename);
    void exportToDot(const RTLIL::Design& design, const std::string& filename);

private:
    int tempCounter = 0;
    std::unordered_set<std::string> wireSet;

    std::string genTemp();
    void addWire(RTLIL::Module& module, const std::string& name);
    std::string buildExpr(ASTNode* node, RTLIL::Module& module);
    void processModule(ASTNode* moduleNode, RTLIL::Design& design);
    void collectVars(ASTNode* node, RTLIL::Module& module);
    void processAssign(ASTNode* assignNode, RTLIL::Module& module);
    void processAssignments(ASTNode* root, RTLIL::Module& module);

    std::string formatSig(const std::string& sig);
    bool isPureNumber(const std::string& str);
};