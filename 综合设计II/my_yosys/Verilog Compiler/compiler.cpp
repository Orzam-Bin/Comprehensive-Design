#include "compiler.h"
#include <iostream>
#include <cctype>
#include "../Netlist Plotter/net.h"

static void printAST(ASTNode *node, int depth = 0)
{
    if (!node)
        return;
    for (int i = 0; i < depth; ++i)
    {
        std::cout << "  ";
    }
    std::cout << "- [" << node->type << "] " << node->value << std::endl;
    for (const auto &child : node->children)
    {
        printAST(child.get(), depth + 1);
    }
}

// 内部实现：打印 design 细节
static void printDesignImpl(const RTLIL::Design &design)
{
    std::cout << "Design contains " << design.modules.size() << " module(s)." << std::endl;
    for (const auto &module : design.modules)
    {
        std::cout << "Module: " << module.name << std::endl;
        std::cout << "  Wires: " << module.wires.size() << std::endl;
        for (const auto &wire : module.wires)
        {
            std::cout << "    Wire: " << wire.name << std::endl;
        }
        std::cout << "  Cells: " << module.cells.size() << std::endl;
        for (const auto &cell : module.cells)
        {
            std::cout << "    Cell Type: " << cell.type << std::endl;
            for (const auto &conn : cell.connections)
            {
                std::cout << "      Connection: " << conn.first << " -> " << conn.second << std::endl;
            }
            if (!cell.parameters.empty()) {
                std::cout << "      Parameters: ";
                bool first = true;
                for (const auto &p : cell.parameters) {
                    if (!first) std::cout << ", ";
                    std::cout << p.first << "=" << p.second;
                    first = false;
                }
                std::cout << std::endl;
            }
        }
    }
}

// 公有打印函数，供外部（show_rtlil）调用
void Compiler::printDesign(const RTLIL::Design &design)
{
    printDesignImpl(design);
}

RTLIL::Design Compiler::compile(const std::string &filePath, bool forceExportIl, bool forceExportDot, bool quiet)
{
    try
    {
        // 修正：使用传入的 quiet 参数决定是否打印详细分析
        const bool quietMode = quiet;

        Lexer lexer;
        if (!quietMode)
        {
            std::cout << "\n开始 Lexer 分析..." << std::endl;
        }
        std::vector<Token> token_after_lexer = lexer.tokenize(filePath);

        if (!quietMode)
        {
            std::cout << "\n===== Lexer 分析成功，Token 结果如下 =====" << std::endl;
            for (const auto &token : token_after_lexer)
            {
                std::cout << "Token Type: " << token.type
                          << ", Token Value: " << token.value << std::endl;
            }
        }

        Parser parser;
        if (!quietMode)
        {
            std::cout << "\n开始 Parser 解析..." << std::endl;
        }
        auto astRoot = parser.parse(token_after_lexer);

        if (!quietMode)
        {
            std::cout << "\n===== Parser 解析成功，AST结构如下 =====" << std::endl;
            printAST(astRoot.get());
        }

        AstToRtl astToRtl;
        if (!quietMode)
        {
            std::cout << "\n开始 AST 转换为 RTLIL..." << std::endl;
        }
        RTLIL::Design design = astToRtl.convert(std::move(astRoot));

        if (!quietMode)
        {
            std::cout << "\n===== AST 转换成功，RTLIL 结构如下 =====" << std::endl;
            printDesignImpl(design);
        }

        // 导出仍然由 forceExportIl/forceExportDot 控制（quiet 不触发导出）
        if (forceExportIl)
        {
            NetlistOptimizerManager::instance().runAll(design);
            std::string ilFilename = filePath.substr(0, filePath.find_last_of('.')) + ".il";
            astToRtl.exportToIL(design, ilFilename);
        }
        if (forceExportDot)
        {
            NetlistOptimizerManager::instance().runAll(design);
            std::string dotFilename = filePath.substr(0, filePath.find_last_of('.')) + ".dot";
            NetPlotter::exportToDot(design, dotFilename);
        }
        return design;
    }
    catch (const std::exception &e)
    {
        std::cerr << "\n编译过程中发生错误: " << e.what() << std::endl;
        return RTLIL::Design();
    }
}
