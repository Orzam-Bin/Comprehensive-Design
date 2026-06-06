#include "commands.h"
#include "command.h"
#include "context.h"
#include "../Verilog Compiler/compiler.h"
#include "../Netlist Plotter/net.h"
#include "../Yosys Optimization/opt.h"
#include <iostream>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

// helper to lowercase
static std::string toLower(const std::string & s) {
    std::string r = s;
    std::transform(r.begin(), r.end(), r.begin(), ::tolower);
    return r;
}

// read_verilog <file>
struct ReadVerilogCommand : public Command {
    const char* name() const override { return "read_verilog"; }
    const char* help() const override { return "read_verilog <file>  -- 读取 Verilog 并生成 Design"; }
    void execute(const std::vector<std::string>& args) override {
        if (args.size() < 2) throw std::runtime_error("Usage: read_verilog <file>");
        std::string file = args[1];
        Compiler c;
        std::cout << "Compiling (mine) " << file << " ...\n";
        RTLIL::Design d = c.compile(file, false, false);
        DesignContext::instance().setDesign(d);
        std::cout << "Design loaded: modules=" << d.modules.size() << "\n";
    }
};

// write_dot [file]
struct WriteDotCommand : public Command {
    const char* name() const override { return "write_dot"; }
    const char* help() const override { return "write_dot [file]  -- 导出 DOT"; }
    void execute(const std::vector<std::string>& args) override {
        if (!DesignContext::instance().hasDesign()) throw std::runtime_error("No design loaded");
        std::string out = "Output/graph.dot";
        if (args.size() >= 2) out = args[1];
        std::filesystem::create_directories(std::filesystem::path(out).parent_path());
        NetPlotter::exportToDot(DesignContext::instance().getDesign(), out);
        std::cout << "DOT exported to " << out << "\n";
    }
};

// write_il [file]
struct WriteIlCommand : public Command {
    const char* name() const override { return "write_il"; }
    const char* help() const override { return "write_il [file]  -- 导出 .il"; }
    void execute(const std::vector<std::string>& args) override {
        if (!DesignContext::instance().hasDesign()) throw std::runtime_error("No design loaded");
        std::string out = "Output/design.il";
        if (args.size() >= 2) out = args[1];
        std::filesystem::create_directories(std::filesystem::path(out).parent_path());
        DesignContext::instance().saveDesignIL(DesignContext::instance().getDesign(), out);
        std::cout << ".il exported to " << out << "\n";
    }
};

// opt
struct OptCommand : public Command {
    const char* name() const override { return "opt"; }
    const char* help() const override { return "opt  -- 运行已注册的优化器"; }
    void execute(const std::vector<std::string>& args) override {
        if (!DesignContext::instance().hasDesign()) throw std::runtime_error("No design loaded");
        RTLIL::Design& d = DesignContext::instance().getDesign();
        NetlistOptimizerManager::instance().runAll(d);
        std::cout << "Optimizations applied\n";
    }
};

// show_rtlil
struct ShowRtlilCommand : public Command {
    const char* name() const override { return "show_rtlil"; }
    const char* help() const override { return "show_rtlil  -- 显示当前 Design 概要"; }
    void execute(const std::vector<std::string>& args) override {
        if (!DesignContext::instance().hasDesign()) { std::cout << "No design loaded\n"; return; }
        const RTLIL::Design& d = DesignContext::instance().getDesign();
        std::cout << "Design modules: " << d.modules.size() << "\n";
        for (const auto& m : d.modules) {
            std::cout << "  module " << m.name << "  wires=" << m.wires.size() << "  cells=" << m.cells.size() << "\n";
        }
    }
};

// equiv_make <golden|gate>
struct EquivMakeCommand : public Command {
    const char* name() const override { return "equiv_make"; }
    const char* help() const override { return "equiv_make <golden|gate>  -- 标记当前 Design 为 golden 或 gate"; }
    void execute(const std::vector<std::string>& args) override {
        if (args.size() < 2) throw std::runtime_error("Usage: equiv_make <golden|gate>");
        if (!DesignContext::instance().hasDesign()) throw std::runtime_error("No design loaded");
        std::string mode = toLower(args[1]);
        if (mode == "golden") {
            DesignContext::instance().setGolden(DesignContext::instance().getDesign());
            std::cout << "Golden saved\n";
        }
        else if (mode == "gate") {
            DesignContext::instance().setGate(DesignContext::instance().getDesign());
            std::cout << "Gate saved\n";
        }
        else {
            throw std::runtime_error("Usage: equiv_make <golden|gate>");
        }
    }
};

// equiv_check
struct EquivCheckCommand : public Command {
    const char* name() const override { return "equiv_check"; }
    const char* help() const override { return "equiv_check  -- 使用外部 Yosys 比较 golden 与 gate（需要先 equiv_make）"; }
    void execute(const std::vector<std::string>& args) override {
        if (!DesignContext::instance().hasGolden() || !DesignContext::instance().hasGate())
            throw std::runtime_error("Need both golden and gate designs saved (equiv_make)");

        std::filesystem::create_directories("Output/Equiv");
        std::string goldPath = "Output/Equiv/golden.il";
        std::string gatePath = "Output/Equiv/gate.il";
        DesignContext::instance().saveDesignIL(DesignContext::instance().getGolden(), goldPath);
        DesignContext::instance().saveDesignIL(DesignContext::instance().getGate(), gatePath);

        // 构造 Yosys 调用脚本并重定向输出到文件以便后处理
        std::string outLog = "Output/Equiv/yosys_equiv.log";
        std::string yosysCmd = "yosys -q -p \"read_ilang " + goldPath + "; read_ilang " + gatePath + "; equiv_simple; equiv_status\"  > \"" + outLog + "\" 2>&1";
        std::cout << "Running: " << yosysCmd << "\n";
        int rc = std::system(yosysCmd.c_str());
        std::ifstream ifs(outLog);
        if (!ifs.is_open()) {
            std::cout << "Yosys finished with code " << rc << ", no log found\n";
            return;
        }

        // 基本解析：寻找 'equiv_status' 或 'Equivalence' 字样
        std::string line;
        bool foundEquiv = false;
        std::vector<std::string> matchedLines;
        while (std::getline(ifs, line)) {
            std::string low = line;
            std::transform(low.begin(), low.end(), low.begin(), ::tolower);
            if (low.find("equiv_status") != std::string::npos || low.find("equivalence") != std::string::npos || low.find("equiv") != std::string::npos) {
                matchedLines.push_back(line);
                foundEquiv = true;
            }
        }
        if (foundEquiv) {
            std::cout << "[equiv_check] Yosys output (filtered):\n";
            for (auto& l : matchedLines) std::cout << "  " << l << "\n";
        }
        else {
            std::cout << "[equiv_check] 没有在 Yosys 日志中发现明显的 equiv_status 字样，完整日志保存在: " << outLog << "\n";
        }
    }
};

// source <script>
struct SourceCommand : public Command {
    const char* name() const override { return "source"; }
    const char* help() const override { return "source <script.txt>  -- 执行脚本"; }
    void execute(const std::vector<std::string>& args) override {
        if (args.size() < 2) throw std::runtime_error("Usage: source <script.txt>");
        std::string path = args[1];
        std::ifstream ifs(path);
        if (!ifs.is_open()) throw std::runtime_error("Cannot open script: " + path);
        std::string line;
        while (std::getline(ifs, line)) {
            // skip comments/empty
            size_t f = line.find_first_not_of(" \t\r\n");
            if (f == std::string::npos) continue;
            std::string t = line.substr(f);
            if (t.empty() || t[0] == '#') continue;
            std::cout << "[Script] => " << t << "\n";
            try {
                CommandRegistry::instance().executeLine(t);
            }
            catch (const std::exception& e) {
                std::cerr << "Script line error: " << e.what() << "\n";
                // 错误恢复：继续下一行
            }
        }
    }
};

// help
struct HelpCommand : public Command {
    const char* name() const override { return "help"; }
    const char* help() const override { return "help [cmd]  -- 列出命令或显示特定命令帮助"; }
    void execute(const std::vector<std::string>& args) override {
        auto list = CommandRegistry::instance().listAll();
        if (args.size() >= 2) {
            std::string want = toLower(args[1]);
            for (auto c : list) {
                if (toLower(c->name()) == want) {
                    std::cout << c->name() << " - " << c->help() << "\n";
                    return;
                }
            }
            std::cout << "No such command: " << args[1] << "\n";
            return;
        }
        std::cout << "Available commands:\n";
        for (auto c : list) {
            std::cout << "  " << c->name() << "  -  " << c->help() << "\n";
        }
    }
};

void registerBuiltinCommands() {
    CommandRegistry::instance().registerCommand(std::make_unique<ReadVerilogCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<WriteDotCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<WriteIlCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<OptCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<ShowRtlilCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<EquivMakeCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<EquivCheckCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<SourceCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<HelpCommand>());
}