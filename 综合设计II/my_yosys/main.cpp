#include <iostream>
#include <string>
#include <sstream>
#include <filesystem>
#include <fstream>

#include "./Verilog Compiler/compiler.h"
#include "./Netlist Plotter/net.h"
#include "./Yosys Optimization/opt.h"
#include "Common/common.h"

void printHelp() {
    std::cout << "========================================================================================================================" << std::endl;
    std::cout << "My Yosys Interactive shell - 自定义 Verilog 综合与网表处理工具" << std::endl;
    std::cout << "========================================================================================================================" << std::endl;
    std::cout << "当前为交互模式，输入 'exit' 或 'quit' 退出程序。" << std::endl;
    std::cout << std::endl;
    std::cout << "【当前可用指令格式】" << std::endl;
    std::cout << "  单处理： <verilog_file.v> <mode>" << std::endl;
	std::cout << "  批处理：source <script_file.txt>" << std::endl;
    std::cout << std::endl;
    std::cout << "  说明:" << std::endl;
    std::cout << "    <verilog_file.v>  : 需要处理的 Verilog 文件路径。" << std::endl;
    std::cout << "    <mode>            : 工作模式" << std::endl;
    std::cout << "                         - 'mine'  : 使用项目中自定义的前端引擎" << std::endl;
    std::cout << "                         - 'yosys' : 调用后端的原版 Yosys 引擎" << std::endl;
    std::cout << std::endl;
    std::cout << "【示例输入】" << std::endl;
    std::cout << "  单处理：my_yosys> src/adder.v mine" << std::endl;
	std::cout << "  批处理：my_yosys> source Text.txt" << std::endl;
    std::cout << "========================================================================================================================" << std::endl;
}

void processCommand(const std::string& verilogFile, const std::string& mode, bool forceExportIl = false) {
    // 相对路径自动补全
    std::string filePath = verilogFile;
    if (filePath.find('/') == std::string::npos && filePath.find('\\') == std::string::npos) {
        filePath = "./" + filePath;
    }

    // 检查文件扩展名
    auto endsWith = [](const std::string& str, const std::string& suffix) {
        return str.size() >= suffix.size() && str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
        };

    if (!(endsWith(filePath, ".v") || endsWith(filePath, ".sv"))) {
        std::cerr << "错误: 文件扩展名必须是 .v 或 .sv " << std::endl;
        return;
    }

    // 检查文件是否存在
    std::ifstream testFile(filePath);
    if (!testFile.is_open()) {
        std::cerr << "错误: 无法打开文件: " << filePath << std::endl;
        return;
    }
    testFile.close();

    if (mode == "mine") {
        std::cout << "使用自定义前端进行综合: " << filePath << std::endl;
        // 调用自定义的前端进行综合
        Compiler verilogCompiler;
        RTLIL::Design rtlilDesign = verilogCompiler.compile(filePath, forceExportIl);
        // 输出 RTLIL 设计信息
        std::cout << "综合完成，RTLIL 设计包含 " << rtlilDesign.modules.size() << " 个模块。" << std::endl;
    }
    else if (mode == "yosys") {
        std::cout << "使用原版 Yosys 进行综合: " << filePath << std::endl;
        // 给 filePath 加上双引号，防止命令行遇到带空格的路径时截断命令
        std::string commandToRun = "yosys -p \"synth; write_verilog output.v\" \"" + filePath + "\"";
        system(commandToRun.c_str());
    }
    else {
        std::cerr << "错误：无效的工作模式: " << mode << std::endl;
    }
}

void parseAndExecuteCommand(std::string userInputLine, bool isScriptMode = false) {
    // 去除输入两端的空白字符
    size_t first = userInputLine.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return; // 空行跳过
    size_t last = userInputLine.find_last_not_of(" \t\r\n");
    userInputLine = userInputLine.substr(first, last - first + 1);

    // 忽略注释行
    if (userInputLine.empty() || userInputLine[0] == '#') return;

    // 从后往前找第一个空格
    size_t lastSpacePos = userInputLine.find_last_of(" \t");
    if (lastSpacePos == std::string::npos) {
        std::cout << "错误：输入格式不完整，请提供 <文件路径> <模式>。" << std::endl;
        return;
    }

    std::string executionMode = userInputLine.substr(lastSpacePos + 1);
    std::string targetFile = userInputLine.substr(0, lastSpacePos);

    // 去除文件路径尾部可能留下的多余空格
    targetFile.erase(targetFile.find_last_not_of(" \t") + 1);

    // 去除 mode 两端可能存在的空格
    size_t modeFirst = executionMode.find_first_not_of(" \t");
    if (modeFirst != std::string::npos) {
        size_t modeLast = executionMode.find_last_not_of(" \t");
        executionMode = executionMode.substr(modeFirst, modeLast - modeFirst + 1);
    }

    // 去除双引号
    if (targetFile.size() >= 2 && targetFile.front() == '"' && targetFile.back() == '"') {
        targetFile = targetFile.substr(1, targetFile.size() - 2);
    }
    if (executionMode.size() >= 2 && executionMode.front() == '"' && executionMode.back() == '"') {
        executionMode = executionMode.substr(1, executionMode.size() - 2);
    }

    // ==== 批处理切换逻辑：如果是 source 命令 ====
    if (targetFile == "source" || targetFile == "run") {
        std::cout << ">>> 开始执行批处理脚本: " << executionMode << " <<<" << std::endl;
        std::ifstream scriptFile(executionMode);
        if (!scriptFile.is_open()) {
            std::cerr << "错误: 无法打开脚本文件: " << executionMode << std::endl;
            return;
        }

        std::string scriptLine;
        while (std::getline(scriptFile, scriptLine)) {
            // 如果遇到退出命令立即停止
            if (scriptLine == "exit" || scriptLine == "quit") break;

            // 执行脚本中的每一行
            if (!scriptLine.empty() && scriptLine[0] != '#') {
                std::cout << "\n[Script]-> " << scriptLine << std::endl;
            }
            parseAndExecuteCommand(scriptLine, true);
        }
        scriptFile.close();
        std::cout << ">>> 批处理脚本执行完毕 <<<" << std::endl;
        return;
    }

    if (targetFile.empty() || executionMode.empty()) {
        std::cout << "错误：输入格式不完整，请提供 <文件路径> <模式>。" << std::endl;
        return;
    }

    processCommand(targetFile, executionMode, isScriptMode);
}

void runInteractiveShell() {
    printHelp();
    std::string userInputLine;

    while (true) {
        std::cout << "my_yosys> ";
        if (!std::getline(std::cin, userInputLine)) break;

        // 检查退出指令
        std::string checkStr = userInputLine;
        size_t f = checkStr.find_first_not_of(" \t");
        if (f != std::string::npos) {
            checkStr = checkStr.substr(f);
            if (checkStr.rfind("exit", 0) == 0 || checkStr.rfind("quit", 0) == 0) {
                break;
            }
        }

        parseAndExecuteCommand(userInputLine);
    }
}

int main(int argc, char* argv[]) {
    if (argc == 1) {
        // 双击或无参数运行直接进入交互模式
        runInteractiveShell();
    }
    else if (argc == 3) {
        // 传入了文件和模式，执行单次批处理
        processCommand(argv[1], argv[2]);
    }
    else {
        // 参数数量不正确
        std::cerr << "错误: 参数数量不正确。批处理用法: " << argv[0] << " <verilog_file.v> <mode>" << std::endl;
        return 1;
    }

    return 0;
}