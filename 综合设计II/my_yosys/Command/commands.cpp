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
#include <vector>
#include <string>
#include <memory>

// helper
static std::string toLower(const std::string & s) {
    std::string r = s;
    std::transform(r.begin(), r.end(), r.begin(), ::tolower);
    return r;
}

// Ensure design compiled: if no RTLIL yet but source file exists, compile immediately (quiet when batch mode)
static void ensureDesignCompiled() {
    if (DesignContext::instance().hasDesign()) return;
    if (!DesignContext::instance().hasSourceFile()) {
        throw std::runtime_error("No design loaded and no source file set. Use read_verilog <file> first.");
    }
    std::string src = DesignContext::instance().getSourceFile();
    Compiler c;
    bool quiet = DesignContext::instance().isBatchMode();
    if (!quiet) std::cout << "Compiling source: " << src << " ..." << std::endl;
    RTLIL::Design d = c.compile(src, /*forceIl*/ false, /*forceDot*/ false, /*quiet*/ quiet);
    DesignContext::instance().setDesign(d);
}

// read_verilog <file> : 立即编译并存储 RTLIL（不打印结构）
struct ReadVerilogCommand : public Command {
    const char* name() const override { return "read_verilog"; }
    const char* help() const override { return "read_verilog <file>  -- 读取并生成 RTLIL（不打印），结果保存在上下文"; }
    void execute(const std::vector<std::string>& args) override {
        if (args.size() < 2) throw std::runtime_error("Usage: read_verilog <file>");
        std::string file = args[1];
        // 验证存在
        std::ifstream ifs(file);
        if (!ifs.is_open()) throw std::runtime_error("Cannot open file: " + file);
        ifs.close();

        // 保存 source path
        DesignContext::instance().setSourceFile(file);

        // 立即编译并保存 RTLIL；始终静默（不在编译时打印 lexer/ast/rtlil 细节）
        Compiler c;
        RTLIL::Design d = c.compile(file, /*forceIl*/ false, /*forceDot*/ false, /*quiet*/ true);
        DesignContext::instance().setDesign(d);

        std::cout << "读取成功: 源文件已解析并生成 RTLIL（已保存于上下文）\n";
        std::cout << "提示: 使用 show_rtlil 查看结构，或使用 opt/write_il/write_dot 进行后续操作。\n";
    }
};

// show_rtlil
struct ShowRtlilCommand : public Command {
    const char* name() const override { return "show_rtlil"; }
    const char* help() const override { return "show_rtlil  -- 显示当前 Design 详细 RTLIL（module/wire/cell/connection/parameter）"; }
    void execute(const std::vector<std::string>& args) override {
        if (!DesignContext::instance().hasDesign()) {
            if (!DesignContext::instance().hasSourceFile()) {
                std::cout << "No design loaded. Use read_verilog <file> first.\n";
                return;
            }
            // 按需编译（静默），然后打印
            ensureDesignCompiled();
        }
        const RTLIL::Design& d = DesignContext::instance().getDesign();
        // 使用 Compiler 提供的打印函数显示详细 RTLIL
        Compiler::printDesign(d);
    }
};

// write_il [file]
struct WriteIlCommand : public Command {
    const char* name() const override { return "write_il"; }
    const char* help() const override { return "write_il [file]  -- 导出当前上下文中的 IL（不自动优化）"; }
    void execute(const std::vector<std::string>& args) override {
        // 要求上下文已有 RTLIL
        if (!DesignContext::instance().hasDesign()) {
            throw std::runtime_error("No RTLIL in context. Please run: read_verilog <file> first.");
        }

        std::string out = "Output/design.il";
        if (args.size() >= 2) out = args[1];

        std::filesystem::path outPath(out);
        if (!outPath.parent_path().empty())
            std::filesystem::create_directories(outPath.parent_path());

        // 仅导出当前已存的 RTLIL，不再自动运行优化器
        DesignContext::instance().saveDesignIL(DesignContext::instance().getDesign(), out);
        std::cout << ".il exported to " << out << "\n";
    }
};

// write_dot [file]
struct WriteDotCommand : public Command {
    const char* name() const override { return "write_dot"; }
    const char* help() const override { return "write_dot [file]  -- 导出 DOT"; }
    void execute(const std::vector<std::string>& args) override {
        ensureDesignCompiled();
        std::string out = "Output/graph.dot";
        if (args.size() >= 2) out = args[1];
        std::filesystem::create_directories(std::filesystem::path(out).parent_path());
        NetPlotter::exportToDot(DesignContext::instance().getDesign(), out);
        std::cout << "DOT exported to " << out << "\n";
    }
};

// opt
struct OptCommand : public Command {
    const char* name() const override { return "opt"; }
    const char* help() const override { return "opt  -- 运行已注册的优化器"; }
    void execute(const std::vector<std::string>& args) override {
        ensureDesignCompiled();
        RTLIL::Design& d = DesignContext::instance().getDesign();
        NetlistOptimizerManager::instance().runAll(d);
        std::cout << "Optimizations applied\n";
    }
};

// equiv_make <golden|gate>
struct EquivMakeCommand : public Command {
    const char* name() const override { return "equiv_make"; }
    const char* help() const override { return "equiv_make <golden|gate>  -- 标记当前 Design 为 golden 或 gate"; }
    void execute(const std::vector<std::string>& args) override {
        if (args.size() < 2) throw std::runtime_error("Usage: equiv_make <golden|gate>");
        ensureDesignCompiled();
        std::string mode = toLower(args[1]);
        if (mode == "golden") {
            DesignContext::instance().setGolden(DesignContext::instance().getDesign());
            std::cout << "Golden saved\n";
        } else if (mode == "gate") {
            DesignContext::instance().setGate(DesignContext::instance().getDesign());
            std::cout << "Gate saved\n";
        } else {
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

        std::string outLog = "Output/Equiv/yosys_equiv.log";
        std::string yosysCmd = "yosys -q -p \"read_ilang " + goldPath + "; read_ilang " + gatePath + "; equiv_simple; equiv_status\"  > \"" + outLog + "\" 2>&1";
        std::cout << "Running: " << yosysCmd << "\n";
        int rc = std::system(yosysCmd.c_str());
        std::ifstream ifs(outLog);
        if (!ifs.is_open()) {
            std::cout << "Yosys finished with code " << rc << ", no log found\n";
            return;
        }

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
        } else {
            std::cout << "[equiv_check] 没有在 Yosys 日志中发现明显的 equiv_status 字样，完整日志保存在: " << outLog << "\n";
        }
    }
};

// source <script>
struct SourceCommand : public Command {
    const char* name() const override { return "source"; }
    const char* help() const override { return "source <script.txt>  -- 执行脚本（batch 模式）"; }
    void execute(const std::vector<std::string>& args) override {
        if (args.size() < 2) throw std::runtime_error("Usage: source <script.txt>");
        std::string path = args[1];
        std::ifstream ifs(path);
        if (!ifs.is_open()) throw std::runtime_error("Cannot open script: " + path);
        std::string line;
        // 开启 batch 模式
        DesignContext::instance().setBatchMode(true);
        while (std::getline(ifs, line)) {
            size_t f = line.find_first_not_of(" \t\r\n");
            if (f == std::string::npos) continue;
            std::string t = line.substr(f);
            if (t.empty() || t[0] == '#') continue;
            try {
                CommandRegistry::instance().executeLine(t);
            }
            catch (const std::exception& e) {
                std::cerr << "Script line error: " << e.what() << "\n";
                // 错误恢复：继续下一行
            }
        }
        // 关闭 batch 模式
        DesignContext::instance().setBatchMode(false);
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
    CommandRegistry::instance().registerCommand(std::make_unique<ShowRtlilCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<OptCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<WriteIlCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<WriteDotCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<EquivMakeCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<EquivCheckCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<SourceCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<HelpCommand>());
}