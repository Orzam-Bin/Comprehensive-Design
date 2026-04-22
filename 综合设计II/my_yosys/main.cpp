#include <iostream>
#include <string>
#include <sstream>
#include <filesystem>
#include <fstream>

#include "./Verilog Compiler/compiler.h"
#include "./Netlist Plotter/net.h"
#include "./Yosys Optimization/opt.h"
#include "Common/common.h"

void printHelp()
{
    std::cout << "========================================================================================================================" << std::endl;
    std::cout << "My Yosys Interactive shell - 自动 Verilog 综合优化工具" << std::endl;
    std::cout << "========================================================================================================================" << std::endl;
    std::cout << "当前为交互模式，输入 'exit' 或 'quit' 退出" << std::endl;
    std::cout << std::endl;
    std::cout << "支持的命令格式" << std::endl;
    std::cout << std::endl;
    std::cout << "1. 单文件处理模式:" << std::endl;
    std::cout << "   命令: <verilog_file.v> <mode>" << std::endl;
    std::cout << "   说明:" << std::endl;
    std::cout << "     <verilog_file.v>  : 需要编译的单个 Verilog 文件路径（支持 .v 或 .sv 扩展名）" << std::endl;
    std::cout << "     <mode>            : 编译模式" << std::endl;
    std::cout << "                           - 'mine'  : 使用本项目的自动编译前端进行综合" << std::endl;
    std::cout << "                           - 'yosys' : 调用原生 Yosys 工具进行综合" << std::endl;
    std::cout << std::endl;
    std::cout << "2. 批处理模式:" << std::endl;
    std::cout << "   命令: run <script_file.txt>" << std::endl;
    std::cout << "   说明:" << std::endl;
    std::cout << "     <script_file.txt> : 包含多条命令的脚本文件路径，每行一条命令" << std::endl;
    std::cout << "                         支持注释（以 # 开头）和退出命令（exit 或 quit）" << std::endl;
    std::cout << "                         模式默认为 'mine'，可通过命令指定: run <script_file.txt> <mode>" << std::endl;
    std::cout << std::endl;
    std::cout << "示例命令:" << std::endl;
    std::cout << "  单文件: my_yosys> src/adder.v mine" << std::endl;
    std::cout << "  批处理: my_yosys> run batch_commands.txt yosys" << std::endl;
    std::cout << "========================================================================================================================" << std::endl;
}

void processCommand(const std::string &verilogFile, const std::string &mode, bool forceExportIl = false)
{
    // 路径自动补全
    std::string filePath = verilogFile;
    if (filePath.find(':') == std::string::npos)
    {
        filePath = "../" + filePath;
    }

    // 检查文件扩展名
    auto endsWith = [](const std::string &str, const std::string &suffix)
    {
        return str.size() >= suffix.size() && str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
    };

    if (!(endsWith(filePath, ".v") || endsWith(filePath, ".sv")))
    {
        std::cerr << "错误: 文件扩展名必须是 .v 或 .sv " << std::endl;
        return;
    }

    // 检查文件是否存在
    std::ifstream testFile(filePath);
    if (!testFile.is_open())
    {
        std::cerr << "错误: 无法打开文件: " << filePath << std::endl;
        return;
    }
    testFile.close();

    if (mode == "mine")
    {
        std::cout << "使用自动前端编译综合: " << filePath << std::endl;
        // 调用自动前端编译综合
        Compiler verilogCompiler;
        RTLIL::Design rtlilDesign = verilogCompiler.compile(filePath, forceExportIl, forceExportIl);
        // 优化流程集成
        NetlistOptimizerManager optMgr;
        optMgr.registerOptimizer(std::make_unique<CommonSubexpressionElimination>());
        optMgr.runAll(rtlilDesign);
        // 输出 RTLIL 设计信息
        std::cout << "综合+优化成功，RTLIL 设计包含 " << rtlilDesign.modules.size() << " 个模块。" << std::endl;
    }
    else if (mode == "yosys")
    {
        std::cout << "使用原生 Yosys 编译综合: " << filePath << std::endl;

        std::string baseName = filePath;
        size_t slashPos = baseName.find_last_of("/\\");
        if (slashPos != std::string::npos)
        {
            baseName = baseName.substr(slashPos + 1);
        }
        size_t dotPos = baseName.find_last_of('.');
        if (dotPos != std::string::npos)
        {
            baseName = baseName.substr(0, dotPos);
        }

        std::ifstream verilogFile(filePath);
        std::string actualModuleName = baseName;
        if (verilogFile.is_open())
        {
            std::string line;
            while (std::getline(verilogFile, line))
            {
                size_t commentPos = line.find("//");
                if (commentPos != std::string::npos)
                {
                    line = line.substr(0, commentPos);
                }

                size_t modulePos = line.find("module");
                if (modulePos != std::string::npos)
                {
                    size_t nameStart = line.find_first_not_of(" \t", modulePos + 6);
                    if (nameStart != std::string::npos)
                    {
                        size_t nameEnd = nameStart;
                        while (nameEnd < line.size())
                        {
                            char c = line[nameEnd];
                            if (c == ' ' || c == '\t' || c == '(' || c == ';' || c == '\n' || c == '\r')
                                break;
                            nameEnd++;
                        }
                        if (nameEnd > nameStart)
                        {
                            actualModuleName = line.substr(nameStart, nameEnd - nameStart);
                        }
                    }
                    break;
                }
            }
            verilogFile.close();
        }

        if (actualModuleName.empty() || actualModuleName == "+")
        {
            actualModuleName = baseName;
        }

        const std::string outputRoot = "Output";
        const std::string yosysSub = "Yosys";
        const std::string yosysDir = outputRoot + "/" + yosysSub;

        if (_mkdir(outputRoot.c_str()) != 0 && errno != EEXIST)
        {
            std::cerr << "错误: 无法创建目录 " << outputRoot << std::endl;
            return;
        }
        if (_mkdir(yosysDir.c_str()) != 0 && errno != EEXIST)
        {
            std::cerr << "错误: 无法创建目录 " << yosysDir << std::endl;
            return;
        }

        std::string outputDot = yosysDir + "/" + baseName + ".dot";

        std::string commandToRun = "yosys -q -p \"read_verilog " + filePath + "; hierarchy -top " + actualModuleName + "; proc; show -format dot -prefix " + yosysDir + "/" + baseName + "\"";
        system(commandToRun.c_str());
        std::cout << "-> Yosys Dot 文件已生成: " << outputDot << std::endl;
    }
    else
    {
        std::cerr << "无效的编译模式: " << mode << std::endl;
    }
}

void parseAndExecuteCommand(std::string userInputLine, bool isScriptMode = false)
{
    // 去掉用户输入的空白字符
    size_t first = userInputLine.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return;
    size_t last = userInputLine.find_last_not_of(" \t\r\n");
    userInputLine = userInputLine.substr(first, last - first + 1);

    // 处理注释
    if (userInputLine.empty() || userInputLine[0] == '#')
        return;

    // 检查是否是 run 或 source 命令
    if (userInputLine.substr(0, 4) == "run " || userInputLine.substr(0, 7) == "source ")
    {
        size_t cmdLen = (userInputLine.substr(0, 4) == "run ") ? 4 : 7;
        std::string rest = userInputLine.substr(cmdLen);

        std::string scriptPath;
        std::string globalMode = "mine";

        size_t spacePos = rest.find_last_of(" \t");
        if (spacePos != std::string::npos)
        {
            scriptPath = rest.substr(0, spacePos);
            std::string possibleMode = rest.substr(spacePos + 1);
            possibleMode.erase(possibleMode.find_last_not_of(" \t") + 1);
            if (possibleMode == "mine" || possibleMode == "yosys")
            {
                globalMode = possibleMode;
            }
        }
        else
        {
            scriptPath = rest;
        }

        scriptPath.erase(scriptPath.find_last_not_of(" \t") + 1);
        if (scriptPath.size() >= 2 && scriptPath.front() == '"' && scriptPath.back() == '"')
        {
            scriptPath = scriptPath.substr(1, scriptPath.size() - 2);
        }

        if (scriptPath.find('/') == std::string::npos && scriptPath.find('\\') == std::string::npos)
        {
            scriptPath = "./" + scriptPath;
        }

        std::cout << ">>> 开始执行脚本文件: " << scriptPath << " (全局模式: " << globalMode << ") <<<" << std::endl;
        std::ifstream scriptFile(scriptPath);
        if (!scriptFile.is_open())
        {
            std::cerr << "错误: 无法打开脚本文件: " << scriptPath << std::endl;
            return;
        }

        std::string scriptLine;
        while (std::getline(scriptFile, scriptLine))
        {
            if (scriptLine == "exit" || scriptLine == "quit")
                break;

            if (!scriptLine.empty() && scriptLine[0] != '#')
            {
                size_t lfirst = scriptLine.find_first_not_of(" \t\r\n");
                if (lfirst != std::string::npos)
                {
                    size_t llast = scriptLine.find_last_not_of(" \t\r\n");
                    scriptLine = scriptLine.substr(lfirst, llast - lfirst + 1);
                }

                size_t lineSpacePos = scriptLine.find_last_of(" \t");
                if (lineSpacePos == std::string::npos)
                {
                    scriptLine = scriptLine + " " + globalMode;
                }

                std::cout << "\n[Script]-> " << scriptLine << std::endl;
                try
                {
                    parseAndExecuteCommand(scriptLine, true);
                }
                catch (const std::exception &e)
                {
                    std::cerr << "脚本行执行错误: " << e.what() << std::endl;
                }
            }
        }
        scriptFile.close();
        std::cout << ">>> 脚本文件执行完毕 <<<" << std::endl;
        return;
    }

    // 从后往前找到第一个空格
    size_t lastSpacePos = userInputLine.find_last_of(" \t");
    std::string targetFile;
    std::string executionMode;
    if (lastSpacePos == std::string::npos)
    {
        if (isScriptMode)
        {
            // 批处理模式下，如果没有空格，假设文件路径，mode 默认为 "mine"
            targetFile = userInputLine;
            executionMode = "mine";
        }
        else
        {
            std::cout << "命令格式错误，请提供 <文件路径> <模式>" << std::endl;
            return;
        }
    }
    else
    {
        executionMode = userInputLine.substr(lastSpacePos + 1);
        targetFile = userInputLine.substr(0, lastSpacePos);

        // 去掉文件路径尾部的可能空格
        targetFile.erase(targetFile.find_last_not_of(" \t") + 1);

        // 去掉 mode 前后可能存在的空格
        size_t modeFirst = executionMode.find_first_not_of(" \t");
        if (modeFirst != std::string::npos)
        {
            size_t modeLast = executionMode.find_last_not_of(" \t");
            executionMode = executionMode.substr(modeFirst, modeLast - modeFirst + 1);
        }

        // 去掉双引号
        if (targetFile.size() >= 2 && targetFile.front() == '"' && targetFile.back() == '"')
        {
            targetFile = targetFile.substr(1, targetFile.size() - 2);
        }
        if (executionMode.size() >= 2 && executionMode.front() == '"' && executionMode.back() == '"')
        {
            executionMode = executionMode.substr(1, executionMode.size() - 2);
        }
    }

    // 对于批处理默认 mode，也处理空格和引号
    if (isScriptMode && lastSpacePos == std::string::npos)
    {
        // 去掉 targetFile 的空格和引号
        size_t first = targetFile.find_first_not_of(" \t");
        if (first != std::string::npos)
        {
            size_t last = targetFile.find_last_not_of(" \t");
            targetFile = targetFile.substr(first, last - first + 1);
        }
        if (targetFile.size() >= 2 && targetFile.front() == '"' && targetFile.back() == '"')
        {
            targetFile = targetFile.substr(1, targetFile.size() - 2);
        }
    }

    if (targetFile.empty() || executionMode.empty())
    {
        std::cout << "命令格式错误，请提供 <文件路径> <模式>" << std::endl;
        return;
    }

    processCommand(targetFile, executionMode, isScriptMode);
}

void runInteractiveShell()
{
    printHelp();
    std::string userInputLine;

    while (true)
    {
        std::cout << "my_yosys> ";
        if (!std::getline(std::cin, userInputLine))
            break;

        // 检查退出命令
        std::string checkStr = userInputLine;
        size_t f = checkStr.find_first_not_of(" \t");
        if (f != std::string::npos)
        {
            checkStr = checkStr.substr(f);
            if (checkStr.rfind("exit", 0) == 0 || checkStr.rfind("quit", 0) == 0)
            {
                break;
            }
        }

        parseAndExecuteCommand(userInputLine);
    }
}

int main(int argc, char *argv[])
{
    if (argc == 1)
    {
        // 双击无参数时直接进入交互模式
        runInteractiveShell();
    }
    else if (argc == 3)
    {
        // 命令行参数文件和模式时执行的命令
        processCommand(argv[1], argv[2]);
    }
    else
    {
        // 参数不正确
        std::cerr << "错误: 参数不正确，使用方法: " << argv[0] << " <verilog_file.v> <mode>" << std::endl;
        return 1;
    }

    return 0;
}