#pragma once
#include "lexer.h"
#include "parser.h"
#include "ast-to-rtl.h"
#include "../Common/common.h"
#include "../Yosys Optimization/opt.h"

class Compiler
{
public:
	RTLIL::Design compile(const std::string &filePath, bool forceExportIl = false, bool forceExportDot = false);
};