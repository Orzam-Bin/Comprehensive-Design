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

static void printDesign(const RTLIL::Design &design)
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
        }
    }
}

RTLIL::Design Compiler::compile(const std::string& filePath, bool forceExportIl, bool forceExportDot)
{
    try
    {
        const bool quietMode = forceExportIl;

        Lexer lexer;
        if (!quietMode)
        {
            std::cout << "\n开始 Lexer 分析..." << std::endl;
        }
        std::vector<Token> token_after_lexer = lexer.tokenize(filePath);

        if (!quietMode)
        {
            std::cout << "\n===== Lexer 分析成功，Token 结果如下 =====" << std::endl;
            for (const auto& token : token_after_lexer)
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
            printDesign(design);
        }

        bool shouldExportIl = forceExportIl;
        bool shouldExportDot = forceExportDot;

        if (!forceExportIl && !forceExportDot)
        {
            auto askYesNo = [](const std::string& prompt) -> bool
                {
                    while (true)
                    {
                        std::cout << prompt;
                        std::string input;
                        if (!std::getline(std::cin, input))
                        {
                            return false;
                        }

                        size_t first = input.find_first_not_of(" \t\r\n");
                        if (first == std::string::npos)
                        {
                            return false;
                        }

                        char choice = static_cast<char>(std::tolower(static_cast<unsigned char>(input[first])));
                        if (choice == 'y')
                        {
                            return true;
                        }
                        if (choice == 'n')
                        {
                            return false;
                        }

                        std::cout << "请输入 y 或 n。" << std::endl;
                    }
                };

            shouldExportIl = askYesNo("\n是否生成 IL 文件? (y/n): ");
            shouldExportDot = askYesNo("是否生成 .dot 可视化文件? (y/n): ");
        }

        if (shouldExportIl)
        {
            std::string ilFilename = filePath.substr(0, filePath.find_last_of('.')) + ".il";
            astToRtl.exportToIL(design, ilFilename);
        }
        if (shouldExportDot)
        {
<<<<<<< HEAD
            NetlistOptimizerManager optMgr;
            optMgr.registerOptimizer(std::make_unique<CommonSubexpressionElimination>());
            optMgr.registerOptimizer(std::make_unique<DeadCodeElimination>());
            optMgr.runAll(design);
=======
            NetlistOptimizerManager::instance().runAll(design);
>>>>>>> a735c0bf3c31eafb5f74f9ece79d3e77d4dbfcdb

            std::string dotFilename = filePath.substr(0, filePath.find_last_of('.')) + ".dot";
            NetPlotter::exportToDot(design, dotFilename);
        }
        return design;
    }
    catch (const std::exception& e)
    {
        std::cerr << "\n编译过程中发生错误: " << e.what() << std::endl;
        return RTLIL::Design();
    }
}