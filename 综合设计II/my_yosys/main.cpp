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
    std::cout << "  <verilog_file.v> <mode>" << std::endl;
    std::cout << std::endl;
    std::cout << "  说明:" << std::endl;
    std::cout << "    <verilog_file.v>  : 需要处理的 Verilog 文件路径。" << std::endl;
    std::cout << "    <mode>            : 工作模式" << std::endl;
    std::cout << "                         - 'mine'  : 使用项目中自定义的前端引擎" << std::endl;
    std::cout << "                         - 'yosys' : 调用后端的原版 Yosys 引擎" << std::endl;
    std::cout << std::endl;
    std::cout << "【示例输入】" << std::endl;
    std::cout << "  my_yosys> src/adder.v mine" << std::endl;
    std::cout << "========================================================================================================================" << std::endl;
}

void processCommand(const std::string& verilogFile, const std::string& mode) {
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
        RTLIL::Design rtlilDesign = verilogCompiler.compile(filePath);
		// 输出 RTLIL 设计信息
		std::cout << "综合完成，RTLIL 设计包含 " << rtlilDesign.modules.size() << " 个模块。" << std::endl;
    }
    else if (mode == "yosys") {
        std::cout << "使用原版 Yosys 进行综合: " << filePath << std::endl;
        // 调用原版 Yosys 进行综合
        std::string commandToRun = "yosys -p \"synth; write_verilog output.v\" " + filePath;
        system(commandToRun.c_str());
    }
    else {
        std::cerr << "错误：无效的工作模式: " << mode << std::endl;
    }
}

void runInteractiveShell() {
    printHelp();
    std::string userInputLine;

    while (true) {
        std::cout << "my_yosys> ";
        if (!std::getline(std::cin, userInputLine)) break;
        if (userInputLine == "exit" || userInputLine == "quit") break;
        if (userInputLine.empty()) continue;

        std::stringstream stringStream(userInputLine);
        std::string targetFile, executionMode;
        stringStream >> targetFile >> executionMode;

        if (targetFile.empty() || executionMode.empty()) {
            std::cout << "错误：输入格式不完整，请提供 <文件路径> <模式>。" << std::endl;
            continue;
        }

        processCommand(targetFile, executionMode);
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