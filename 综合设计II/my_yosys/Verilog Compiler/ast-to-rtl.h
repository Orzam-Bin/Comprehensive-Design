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

    // 模块实例化处理
    void processModuleInstantiation(ASTNode* instNode, RTLIL::Module& parentModule,
                                     RTLIL::Design& design);
    void flattenDesign(RTLIL::Design& design);

    // always 块处理
    void processAlways(ASTNode* alwaysNode, RTLIL::Module& module);
    std::string processIfElse(ASTNode* ifNode, RTLIL::Module& module,
                               const std::string& outputSig = "");
    void processSequentialAssign(ASTNode* assignNode, const std::string& clk,
                                  bool posedge, RTLIL::Module& module);
    void processBeginEnd(ASTNode* beginEndNode, const std::string& clk,
                          bool isSequential, RTLIL::Module& module);

    // 时序 if-else 辅助方法
    std::string buildConditionalD(ASTNode* node, const std::string& target,
                                   RTLIL::Module& module);

    // formatSig / isPureNumber 已提取到 Common/ilang.h (RTLIL::formatIlangSig / RTLIL::isConstant)
};