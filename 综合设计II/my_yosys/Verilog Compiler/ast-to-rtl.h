#pragma once
#include "../Common/common.h"

class AstToRtl {
public:
    RTLIL::Design convert(ASTNode* rootNode);
};