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
    
    RTLIL::Design convert(ASTNode* rootNode);
    void exportToIL(const RTLIL::Design& design, const std::string& filename);

private:
    
    int tempCounter = 0;                      
    std::unordered_set<std::string> wireSet;  

    // 内部私有辅助方法
    std::string genTemp();
    void addWire(RTLIL::Module& module, const std::string& name);
    std::string buildExpr(ASTNode* node, RTLIL::Module& module);
    void processModule(ASTNode* moduleNode, RTLIL::Design& design);
    void collectVars(ASTNode* node, RTLIL::Module& module);
    void processAssign(ASTNode* assignNode, RTLIL::Module& module);
    void processAssignments(ASTNode* root, RTLIL::Module& module);

    // 用于导出 IL 文本的格式化辅助函数
    std::string formatSig(const std::string& sig);
    bool isPureNumber(const std::string& str);
};