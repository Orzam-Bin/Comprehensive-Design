#pragma once
#include "../Common/common.h"
#include <unordered_set>
#include <unordered_map>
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

private:
    int tempCounter = 0;
    std::unordered_set<std::string> wireSet;
    std::unordered_map<std::string, int> wireWidthMap;  // 信号名 → 位宽

    std::string genTemp();
    void addWire(RTLIL::Module& module, const std::string& name, int width = 1);
    int getSigWidth(const std::string& sig) const;
    int parseConstWidth(const std::string& s) const;
    std::string buildExpr(ASTNode* node, RTLIL::Module& module);
    void processModule(ASTNode* moduleNode, RTLIL::Design& design);
    void collectVars(ASTNode* node, RTLIL::Module& module);
    void processAssign(ASTNode* assignNode, RTLIL::Module& module);
    void processAssignments(ASTNode* root, RTLIL::Module& module);

    std::string formatSig(const std::string& sig);
    bool isPureNumber(const std::string& str);
};