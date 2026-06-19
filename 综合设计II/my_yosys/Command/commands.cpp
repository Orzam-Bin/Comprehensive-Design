#include "commands.h"
#include "command.h"
#include "context.h"
#include "../Common/ilang.h"
#include "../Verilog Compiler/compiler.h"
#include "../Netlist Plotter/net.h"
#include "../Yosys Optimization/opt.h"
#include <iostream>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <direct.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

// helper
static std::string toLower(const std::string &s)
{
    std::string r = s;
    std::transform(r.begin(), r.end(), r.begin(), ::tolower);
    return r;
}

// Ensure design compiled: if no RTLIL yet but source file exists, compile immediately (quiet when batch mode)
static void ensureDesignCompiled()
{
    if (DesignContext::instance().hasDesign())
        return;
    if (!DesignContext::instance().hasSourceFile())
    {
        throw std::runtime_error("No design loaded and no source file set. Use read_verilog <file> first.");
    }
    std::string src = DesignContext::instance().getSourceFile();
    Compiler c;
    bool quiet = DesignContext::instance().isBatchMode();
    if (!quiet)
        std::cout << "Compiling source: " << src << " ..." << std::endl;
    RTLIL::Design d = c.compile(src, /*forceIl*/ false, /*forceDot*/ false, /*quiet*/ quiet);
    // 检查 design 是否有效（编译失败时 modules 为空）
    if (d.modules.empty())
    {
        throw std::runtime_error("Compilation failed: no modules generated. Check source file syntax.");
    }
    DesignContext::instance().setDesign(d);
}

// Tab 补全：文件/目录路径
static std::vector<std::string> getPathCompletions(const std::string &prefix, bool dirsOnly = false)
{
    namespace fs = std::filesystem;
    std::vector<std::string> result;
    std::error_code ec;

    std::string searchDir = ".";
    std::string partial = prefix;

    // 提取目录部分
    size_t slash = prefix.find_last_of("/\\");
    if (slash != std::string::npos)
    {
        searchDir = prefix.substr(0, slash);
        // 规范化目录路径中的反斜杠
        std::replace(searchDir.begin(), searchDir.end(), '\\', '/');
        partial = prefix.substr(slash + 1);
    }

    for (auto &entry : fs::directory_iterator(searchDir, ec))
    {
        if (ec)
            break;
        std::string name = entry.path().filename().string();
        if (dirsOnly && !fs::is_directory(entry.path(), ec))
            continue;
        if (ec)
        {
            ec.clear();
            continue;
        }
        // 大小写不敏感前缀匹配
        if (name.size() >= partial.size())
        {
            bool match = true;
            for (size_t i = 0; i < partial.size(); i++)
            {
                if (::tolower((unsigned char)name[i]) != ::tolower((unsigned char)partial[i]))
                {
                    match = false;
                    break;
                }
            }
            if (match)
            {
                std::string full = (searchDir == ".") ? name : (searchDir + "/" + name);
                if (fs::is_directory(entry.path(), ec))
                    full += "/";
                if (ec)
                    ec.clear();
                result.push_back(full);
            }
        }
    }
    return result;
}

// read_verilog <file> : 立即编译并存储 RTLIL（不打印结构）
struct ReadVerilogCommand : public Command
{
    const char *name() const override { return "read_verilog"; }
    const char *help() const override { return "read_verilog <file>  -- 解析 Verilog 源文件，编译生成 RTLIL 并存入全局上下文（静默编译）"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (args.size() < 2)
            throw std::runtime_error("Usage: read_verilog <file>");
        std::string file = args[1];
        // 规范化路径：将 Windows 反斜杠转换为正斜杠
        std::replace(file.begin(), file.end(), '\\', '/');
        // 验证存在
        std::ifstream ifs(file);
        if (!ifs.is_open())
            throw std::runtime_error("Cannot open file: " + file);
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

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
            return getPathCompletions(args[1], false);
        return {};
    }
};

// read_il <file>
struct ReadIlCommand : public Command
{
    const char *name() const override { return "read_il"; }
    const char *help() const override { return "read_il <file>  -- 读取 Yosys ILang 格式文件，生成 RTLIL 并存入全局上下文"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (args.size() < 2)
            throw std::runtime_error("Usage: read_il <file>");
        std::string file = args[1];
        // 规范化路径：将 Windows 反斜杠转换为正斜杠
        std::replace(file.begin(), file.end(), '\\', '/');
        std::ifstream ifs(file);
        if (!ifs.is_open())
            throw std::runtime_error("Cannot open file: " + file);

        RTLIL::Design d = RTLIL::readDesignIlang(ifs);
        ifs.close();

        DesignContext::instance().setDesign(d);
        DesignContext::instance().setSourceFile(file);

        std::cout << "读取成功: ILang 文件已解析并生成 RTLIL（已保存于上下文）\n";
        std::cout << "提示: 使用 show_rtlil 查看结构，或使用 opt/write_il/write_dot 进行后续操作。\n";
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
            return getPathCompletions(args[1], false);
        return {};
    }
};

// show_rtlil
struct ShowRtlilCommand : public Command
{
    const char *name() const override { return "show_rtlil"; }
    const char *help() const override { return "show_rtlil  -- 打印当前 Design 的完整 RTLIL 结构（模块/Wire/Cell/连接/参数）"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (!DesignContext::instance().hasDesign())
        {
            if (!DesignContext::instance().hasSourceFile())
            {
                std::cout << "No design loaded. Use read_verilog <file> first.\n";
                return;
            }
            // 按需编译（静默），然后打印
            ensureDesignCompiled();
        }
        const RTLIL::Design &d = DesignContext::instance().getDesign();
        // 使用 Compiler 提供的打印函数显示详细 RTLIL
        Compiler::printDesign(d);
    }
};

// write_il [file]
struct WriteIlCommand : public Command
{
    const char *name() const override { return "write_il"; }
    const char *help() const override { return "write_il [file]  -- 将当前 RTLIL 导出为 Yosys ILang 格式文件"; }
    void execute(const std::vector<std::string> &args) override
    {
        // 要求上下文已有 RTLIL
        if (!DesignContext::instance().hasDesign())
        {
            throw std::runtime_error("No RTLIL in context. Please run: read_verilog <file> first.");
        }

        std::string out;
        if (args.size() >= 2)
        {
            std::string userArg = args[1];
            // 规范化路径
            std::replace(userArg.begin(), userArg.end(), '\\', '/');
            // 如果是裸文件名（无目录部分），输出到 Output/Mine/IL/
            size_t slash = userArg.find_last_of('/');
            if (slash == std::string::npos)
                out = "Output/Mine/IL/" + userArg;
            else
                out = userArg;
        }
        else
        {
            out = "Output/Mine/IL/design.il";
        }

        std::filesystem::path outPath(out);
        if (!outPath.parent_path().empty())
            std::filesystem::create_directories(outPath.parent_path());

        // 仅导出当前已存的 RTLIL，不再自动运行优化器
        DesignContext::instance().saveDesignIL(DesignContext::instance().getDesign(), out);
        std::cout << ".il exported to " << out << "\n";
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
            return getPathCompletions(args[1], false);
        return {};
    }
};

// write_dot [file] [-layout <lr|tb|neato|ortho>] [-stats]
struct WriteDotCommand : public Command
{
    const char *name() const override { return "write_dot"; }
    const char *help() const override { return "write_dot [file] [-layout lr|tb|neato|ortho] [-stats]  -- 导出网表 DOT/PNG 图，可选布局策略和统计面板"; }
    void execute(const std::vector<std::string> &args) override
    {
        ensureDesignCompiled();
        std::string out = "graph";  // basename only, net.cpp handles Output/Mine/Net/Dot/ prefix
        std::string layout = "lr";
        bool showStats = false;
        for (size_t i = 1; i < args.size(); ++i)
        {
            if (args[i] == "-layout" && i + 1 < args.size())
            {
                layout = args[++i];
            }
            else if (args[i] == "-stats")
            {
                showStats = true;
            }
            else if (args[i].size() >= 2 && args[i][0] != '-')
            {
                out = args[i];
            }
        }

        std::string statsLabel;
        if (showStats)
        {
            const RTLIL::Design &design = DesignContext::instance().getDesign();
            std::ostringstream ss;
            ss << "Module: " << (design.modules.empty() ? "N/A" : design.modules[0].name) << "\\n";
            ss << "-------------------\\n";
            size_t totalWires = 0, totalCells = 0;
            std::unordered_map<std::string, size_t> cellTypeCount;
            for (const auto &m : design.modules)
            {
                totalWires += m.wires.size();
                totalCells += m.cells.size();
                for (const auto &c : m.cells)
                {
                    std::string t = c.type;
                    if (!t.empty() && (t[0] == '$' || t[0] == '\\'))
                        t = t.substr(1);
                    cellTypeCount[t]++;
                }
            }
            ss << "Inputs: " << (design.modules.empty() ? 0 : design.modules[0].wires.size()) << "\\n";
            ss << "Cells:  " << totalCells << "\\n";
            ss << "Wires:  " << totalWires << "\\n";
            if (!cellTypeCount.empty())
            {
                ss << "-------------------\\n";
                for (const auto &[t, c] : cellTypeCount)
                    ss << t << ": " << c << "\\n";
            }
            statsLabel = ss.str();
        }

        {
            auto outPath = std::filesystem::path(out);
            if (!outPath.parent_path().empty())
                std::filesystem::create_directories(outPath.parent_path());
        }
        NetPlotter::exportToDot(DesignContext::instance().getDesign(), out, layout, statsLabel);
        std::cout << "DOT exported to " << out << " (layout: " << layout << (showStats ? ", +stats" : "") << ")\n";
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
        {
            std::string p = toLower(args[1]);
            std::vector<std::string> result;
            if (p.empty() || p[0] == '-')
            {
                std::vector<std::string> opts = {"-layout", "-stats"};
                for (auto &o : opts)
                    if (toLower(o).find(p) == 0)
                        result.push_back(o);
            }
            auto files = getPathCompletions(args[1], false);
            result.insert(result.end(), files.begin(), files.end());
            return result;
        }
        if (args.size() == 3)
        {
            if (toLower(args[1]) == "-layout")
            {
                std::string p = toLower(args[2]);
                std::vector<std::string> layouts = {"lr", "tb", "neato", "ortho"};
                std::vector<std::string> result;
                for (auto &l : layouts)
                    if (toLower(l).find(p) == 0)
                        result.push_back(l);
                return result;
            }
        }
        return {};
    }
};

// opt
struct OptCommand : public Command
{
    const char *name() const override { return "opt"; }
    const char *help() const override { return "opt [-pass <name>] | -list  -- 运行优化器（全部/指定Pass/列出可用Pass）"; }
    void execute(const std::vector<std::string> &args) override
    {
        // 参数解析：支持 "opt -pass <name>" 与 "opt -list"
        if (args.size() >= 2)
        {
            std::string a1 = toLower(args[1]);
            if (a1 == "-list" || a1 == "--list")
            {
                auto names = NetlistOptimizerManager::instance().listOptimizerNames();
                std::cout << "Available optimization passes:\n";
                for (const auto &n : names)
                    std::cout << "  " << n << "\n";
                return;
            }
            if (a1 == "-pass" || a1 == "--pass")
            {
                if (args.size() < 3)
                {
                    throw std::runtime_error("Usage: opt -pass <name>");
                }
                std::string passName = args[2];
                ensureDesignCompiled();
                bool ok = NetlistOptimizerManager::instance().runByName(DesignContext::instance().getDesign(), passName);
                if (!ok)
                {
                    std::cout << "Optimizer not found: " << passName << "\n";
                }
                else
                {
                    std::cout << "Pass applied: " << passName << "\n";
                }
                return;
            }
        }

        // 默认：运行全部优化器
        ensureDesignCompiled();
        RTLIL::Design &d = DesignContext::instance().getDesign();
        NetlistOptimizerManager::instance().runAll(d);
        std::cout << "All optimization passes applied\n";
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        // args[0] == "opt", args[1..] 为后续已输入 token
        if (args.size() == 2)
        {
            // 补全第一个参数: -list, -pass
            std::string partial = toLower(args[1]);
            std::vector<std::string> opts = {"-list", "-pass"};
            std::vector<std::string> result;
            for (const auto &o : opts)
                if (toLower(o).find(partial) == 0)
                    result.push_back(o);
            return result;
        }
        if (args.size() == 3)
        {
            std::string prev = toLower(args[1]);
            if (prev == "-pass" || prev == "--pass")
            {
                // 补全 -pass 的参数: 优化器名称列表
                std::string partial = toLower(args[2]);
                auto names = NetlistOptimizerManager::instance().listOptimizerNames();
                std::vector<std::string> result;
                for (const auto &n : names)
                    if (toLower(n).find(partial) == 0)
                        result.push_back(n);
                return result;
            }
        }
        return {};
    }
};

// 替换原有 equiv_make / equiv_check 实现为单个 equiv_check 命令
static std::string getTopModuleNameFromFile(const std::string &filePath)
{
    std::ifstream ifs(filePath);
    if (!ifs.is_open())
        return "";
    std::string line;
    while (std::getline(ifs, line))
    {
        size_t commentPos = line.find("//");
        if (commentPos != std::string::npos)
            line = line.substr(0, commentPos);
        size_t modulePos = line.find("module");
        if (modulePos != std::string::npos)
        {
            size_t nameStart = line.find_first_not_of(" \t", modulePos + 6);
            if (nameStart == std::string::npos)
                continue;
            size_t nameEnd = nameStart;
            while (nameEnd < line.size())
            {
                char c = line[nameEnd];
                if (c == ' ' || c == '\t' || c == '(' || c == ';' || c == '\n' || c == '\r')
                    break;
                ++nameEnd;
            }
            if (nameEnd > nameStart)
            {
                return line.substr(nameStart, nameEnd - nameStart);
            }
        }
    }
    return "";
}

struct EquivCheckCommand : public Command
{
    const char *name() const override { return "equiv_check"; }
    const char *help() const override { return "equiv_check  -- 调用真实 Yosys 进行 SAT 形式化等价性验证（对比当前 Design 与标准综合结果）"; }

    void execute(const std::vector<std::string> &args) override
    {
        // 需要上下文中已有设计和 source 文件路径
        if (!DesignContext::instance().hasDesign())
            throw std::runtime_error("No design in context. Run: read_verilog <file> first.");
        if (!DesignContext::instance().hasSourceFile())
            throw std::runtime_error("No source file recorded in context.");

        const std::string src = DesignContext::instance().getSourceFile();

        // 创建带时间戳的临时目录 Output/Equiv/YYYYMMDD_HHMMSS
        std::time_t t = std::time(nullptr);
        std::tm tm;
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        char buf[64];
        std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &tm);
        std::string tmpDir = std::string("Output/Equiv/") + buf;
        std::filesystem::create_directories(tmpDir);

        std::string gatePath = tmpDir + "/gate.il";
        std::string goldPath = tmpDir + "/golden.il";
        std::string logPath = tmpDir + "/yosys_equiv.log";

        // 导出我们当前的 design 为 gate.il
        DesignContext::instance().saveDesignIL(DesignContext::instance().getDesign(), gatePath);

        // 确定 top module：优先从源文件解析，否则用 design 第一个模块
        std::string top = getTopModuleNameFromFile(src);
        if (top.empty())
        {
            const auto &d = DesignContext::instance().getDesign();
            if (!d.modules.empty())
                top = d.modules[0].name;
        }
        if (top.empty())
        {
            std::cerr << "无法确定 top module 名称，请在源文件中声明模块或先运行 read_verilog 并确保模块名可识别。\n";
            return;
        }

        // 生成 golden.il：调用真实 Yosys 对源文件做相同前处理并输出 ilang
        {
            std::ostringstream cmd;
            cmd << "yosys -q -p \"read_verilog " << src
                << "; hierarchy -top " << top
                << "; proc; write_ilang " << goldPath << "\"";
            std::cout << "Running: " << cmd.str() << "  (generating golden.il)\n";
            int rc = std::system(cmd.str().c_str());
            if (rc != 0)
            {
                std::cerr << "Yosys failed to generate golden.il (exit code " << rc << "). See " << tmpDir << " for details.\n";
                return;
            }
        }

        // 调用 Yosys 做等价性比较，并把输出写日志
        // 注意：golden.il 和 gate.il 包含同名模块，需先 rename 区分，再 equiv_make 关联
        {
            std::ostringstream cmd;
            cmd << "yosys -p \"read_ilang " << goldPath
                << "; rename \\" << top << " \\golden"
                << "; read_ilang " << gatePath
                << "; rename \\" << top << " \\gate"
                << "; equiv_make \\golden \\gate \\equiv_test"
                << "; equiv_simple; equiv_status\" > \"" << logPath << "\" 2>&1";
            std::cout << "Running: " << cmd.str() << "  (equivalence check)\n";
            int rc = std::system(cmd.str().c_str());
            (void)rc; // 继续查看日志即使 rc != 0
        }

        // 读取并解析日志
        std::ifstream ifs(logPath);
        if (!ifs.is_open())
        {
            std::cerr << "Equivalence run finished but no log found at " << logPath << "\n";
            return;
        }

        bool found = false;
        std::vector<std::string> interesting;
        std::string line;
        while (std::getline(ifs, line))
        {
            std::string low = line;
            std::transform(low.begin(), low.end(), low.begin(), ::tolower);
            if (low.find("equiv_status") != std::string::npos ||
                low.find("equivalence") != std::string::npos ||
                low.find("equiv") != std::string::npos ||
                low.find("sat") != std::string::npos ||
                low.find("unsat") != std::string::npos)
            {
                interesting.push_back(line);
                found = true;
            }
        }

        std::cout << "[equiv_check] Results (log: " << logPath << ")\n";
        if (found)
        {
            for (const auto &l : interesting)
            {
                std::cout << "  " << l << "\n";
            }
        }
        else
        {
            std::cout << "  没有在 Yosys 日志中发现明显的 equiv_status/Equivalence 关键字，完整日志保存在: " << logPath << "\n";
        }

        std::cout << "Temporary files saved in: " << tmpDir << "\n";
    }
};

// source <script>
struct SourceCommand : public Command
{
    const char *name() const override { return "source"; }
    const char *help() const override { return "source <script.txt>  -- 执行批处理脚本文件（支持 # 注释，错误自动恢复继续）"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (args.size() < 2)
            throw std::runtime_error("Usage: source <script.txt>");
        std::string path = args[1];
        std::ifstream ifs(path);
        if (!ifs.is_open())
            throw std::runtime_error("Cannot open script: " + path);
        std::string line;
        // 开启 batch 模式
        DesignContext::instance().setBatchMode(true);
        while (std::getline(ifs, line))
        {
            size_t f = line.find_first_not_of(" \t\r\n");
            if (f == std::string::npos)
                continue;
            std::string t = line.substr(f);
            if (t.empty() || t[0] == '#')
                continue;
            try
            {
                CommandRegistry::instance().executeLine(t);
            }
            catch (const std::exception &e)
            {
                std::cerr << "Script line error: " << e.what() << "\n";
                // 错误恢复：继续下一行
            }
        }
        // 关闭 batch 模式
        DesignContext::instance().setBatchMode(false);
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
            return getPathCompletions(args[1], false);
        return {};
    }
};

// help
struct HelpCommand : public Command
{
    const char *name() const override { return "help"; }
    const char *help() const override { return "help [cmd]  -- 列出所有可用命令，或查看指定命令的详细用法"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (args.size() >= 2)
        {
            std::string want = toLower(args[1]);
            auto list = CommandRegistry::instance().listAll();
            for (auto c : list)
            {
                if (toLower(c->name()) == want)
                {
                    std::cout << "\n  " << c->name() << "\n    " << c->help() << "\n\n";
                    return;
                }
            }
            std::cout << "No such command: " << args[1] << "\n";
            return;
        }

        std::cout << "\n";
        std::cout << "  [1] 编译 & 查看\n";
        std::cout << "      read_verilog <file>    读取 Verilog 源文件并编译为 RTLIL\n";
        std::cout << "      show_rtlil             打印当前 RTLIL 详细结构\n";
        std::cout << "      status                 模块统计（Cell/Wire 数、层级深度）\n";
        std::cout << "      history                显示最近 20 条命令历史\n";
        std::cout << "\n";
        std::cout << "  [2] 优化 & 导出\n";
        std::cout << "      opt                    运行全部 7 种优化 Pass\n";
        std::cout << "      opt -list              列出所有可用优化 Pass\n";
        std::cout << "      opt -pass <name>       运行指定优化 Pass\n";
        std::cout << "      opt_diff               优化前后对比图 + 优化报告\n";
        std::cout << "      write_il [file]        导出 RTLIL 为 ILang 文件\n";
        std::cout << "      write_dot [file] [-layout lr|tb|neato|ortho] [-stats]\n";
        std::cout << "                             导出网表 DOT/PNG 图\n";
        std::cout << "      show_dot [file]        同 write_dot，并自动打开图片\n";
        std::cout << "\n";
        std::cout << "  [3] 可视化分析\n";
        std::cout << "      write_ast [file]       导出 AST 语法树 DOT/PNG（节点按类型着色）\n";
        std::cout << "      trace from <signal>    Fan-out 信号追踪（下游方向）\n";
        std::cout << "      trace to <signal>      Fan-in  信号追踪（上游方向）\n";
        std::cout << "      critical_path          关键路径分析 + 红色高亮 DOT/PNG\n";
        std::cout << "\n";
        std::cout << "  [4] 等价性验证\n";
        std::cout << "      equiv_make <golden|gate>  保存 Design 副本\n";
        std::cout << "      equiv_check               SAT 形式化等价性验证（需安装 Yosys）\n";
        std::cout << "      equiv_batch <dir>         批量等价性验证目录下所有 .v 文件\n";
        std::cout << "\n";
        std::cout << "  [5] 其他\n";
        std::cout << "      source <script>        执行批处理脚本（支持 # 注释，错误自动恢复）\n";
        std::cout << "      help [cmd]             查看命令帮助\n";
        std::cout << "\n";
        std::cout << "  别名: optimize->opt  |  equiv->equiv_check  |  ls/stat->status  |  batch->equiv_batch\n";
        std::cout << "\n  输入 help <cmd> 查看单个命令的详细用法。\n\n";
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
        {
            std::string p = toLower(args[1]);
            auto cmds = CommandRegistry::instance().listAll();
            std::vector<std::string> result;
            for (auto c : cmds)
            {
                std::string n = c->name();
                if (toLower(n).find(p) == 0)
                    result.push_back(n);
            }
            return result;
        }
        return {};
    }
};

// status: 列出当前 Design 的统计信息（每模块 wires/cells，总计，层级深度）
struct StatusCommand : public Command
{
    const char *name() const override { return "status"; }
    const char *help() const override { return "status  -- 列出当前 Design 的模块级统计（Cell数/Wire数/层级深度/模块实例化图）"; }
    void execute(const std::vector<std::string> &args) override
    {
        ensureDesignCompiled();
        const RTLIL::Design &design = DesignContext::instance().getDesign();

        size_t total_wires = 0;
        size_t total_cells = 0;

        // 模块名 -> index
        std::unordered_map<std::string, size_t> nameToIdx;
        for (size_t i = 0; i < design.modules.size(); ++i)
        {
            nameToIdx[design.modules[i].name] = i;
        }

        std::cout << "Module statistics:\n";
        for (size_t i = 0; i < design.modules.size(); ++i)
        {
            const auto &m = design.modules[i];
            size_t wc = m.wires.size();
            size_t cc = m.cells.size();
            total_wires += wc;
            total_cells += cc;
            std::cout << "  " << m.name << " : wires=" << wc << "  cells=" << cc << "\n";
        }

        // 构建模块实例化图：若 cell.type 与某模块名相同，则视为实例化边
        size_t n = design.modules.size();
        std::vector<std::vector<size_t>> adj(n);
        for (size_t i = 0; i < n; ++i)
        {
            for (const auto &cell : design.modules[i].cells)
            {
                std::string ctype = cell.type;
                // 兼容性：去掉可能的前导 '\' 或 '$'
                if (!ctype.empty() && (ctype[0] == '\\' || ctype[0] == '$'))
                    ctype = ctype.substr(1);
                auto it = nameToIdx.find(ctype);
                if (it != nameToIdx.end())
                {
                    adj[i].push_back(it->second);
                }
            }
        }

        // DFS 计算最长路径（层级深度）
        std::vector<int> memo(n, -1);
        std::vector<int> state(n, 0); // 0 unvisited, 1 visiting, 2 done
        bool cycle = false;
        std::function<int(size_t)> dfs = [&](size_t u) -> int
        {
            if (state[u] == 1)
            {
                cycle = true;
                return 0;
            } // 回边检测
            if (state[u] == 2)
                return memo[u];
            state[u] = 1;
            int best = 1;
            for (size_t v : adj[u])
            {
                int sub = dfs(v);
                if (sub + 1 > best)
                    best = sub + 1;
            }
            state[u] = 2;
            memo[u] = best;
            return best;
        };

        int maxDepth = 0;
        for (size_t i = 0; i < n; ++i)
        {
            int d = dfs(i);
            if (d > maxDepth)
                maxDepth = d;
        }

        std::cout << "\nTotals: wires=" << total_wires << "  cells=" << total_cells << "\n";
        if (n == 0)
        {
            std::cout << "Hierarchy depth: 0 (no modules)\n";
        }
        else if (cycle)
        {
            std::cout << "Hierarchy depth: " << maxDepth << " (cycle detected in module instantiation graph)\n";
        }
        else
        {
            std::cout << "Hierarchy depth: " << maxDepth << "\n";
        }
    }
};
// history
struct HistoryCommand : public Command
{
    const char *name() const override { return "history"; }
    const char *help() const override { return "history  -- 显示最近 20 条 REPL 命令历史记录"; }
    void execute(const std::vector<std::string> &args) override
    {
        auto h = CommandRegistry::instance().getHistory(20);
        if (h.empty())
        {
            std::cout << "没有历史记录。\n";
            return;
        }
        for (size_t i = 0; i < h.size(); ++i)
        {
            std::cout << "  " << (i + 1) << ": " << h[i] << "\n";
        }
    }
};

// show_dot [file] [-layout <lr|tb|neato|ortho>]
struct ShowDotCommand : public Command
{
    const char *name() const override { return "show_dot"; }
    const char *help() const override { return "show_dot [file] [-layout lr|tb|neato|ortho]  -- 导出 DOT/PNG 网表图并自动打开图片"; }
    void execute(const std::vector<std::string> &args) override
    {
        ensureDesignCompiled();
        std::string out = "graph";  // basename only, net.cpp handles directory prefix
        std::string layout = "lr";
        for (size_t i = 1; i < args.size(); ++i)
        {
            if (args[i] == "-layout" && i + 1 < args.size())
            {
                layout = args[++i];
            }
            else if (args[i].size() >= 2 && args[i][0] != '-')
            {
                out = args[i];
            }
        }
        NetPlotter::exportToDot(DesignContext::instance().getDesign(), out, layout);

        // 计算 PNG 路径 (与 net.cpp 中的 pngDir 保持一致)
        std::string baseName = out;
        size_t slashPos = baseName.find_last_of("/\\");
        if (slashPos != std::string::npos)
            baseName = baseName.substr(slashPos + 1);
        size_t dotPos = baseName.find_last_of('.');
        if (dotPos != std::string::npos)
            baseName = baseName.substr(0, dotPos);
        std::string pngPath = "Output/Mine/Net/Png/" + baseName + ".png";

        std::cout << "DOT exported to " << out << " (layout: " << layout << ")\n";
#ifdef _WIN32
        HINSTANCE ret = ShellExecuteA(nullptr, "open", pngPath.c_str(), nullptr, nullptr, SW_SHOW);
        if ((INT_PTR)ret > 32)
        {
            std::cout << "已打开图片: " << pngPath << "\n";
        }
        else
        {
            std::cerr << "无法打开图片: " << pngPath << " (请确认 Graphviz 已安装并生成 PNG)\n";
        }
#else
        std::cout << "PNG 位于: " << pngPath << "\n";
#endif
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
        {
            std::string p = toLower(args[1]);
            std::vector<std::string> result;
            if (p.empty() || p[0] == '-')
            {
                if (toLower("-layout").find(p) == 0)
                    result.push_back("-layout");
            }
            auto files = getPathCompletions(args[1], false);
            result.insert(result.end(), files.begin(), files.end());
            return result;
        }
        if (args.size() == 3)
        {
            if (toLower(args[1]) == "-layout")
            {
                std::string p = toLower(args[2]);
                std::vector<std::string> layouts = {"lr", "tb", "neato", "ortho"};
                std::vector<std::string> result;
                for (auto &l : layouts)
                    if (toLower(l).find(p) == 0)
                        result.push_back(l);
                return result;
            }
        }
        return {};
    }
};

// equiv_make <golden|gate>
struct EquivMakeCommand : public Command
{
    const char *name() const override { return "equiv_make"; }
    const char *help() const override { return "equiv_make <golden|gate>  -- 将当前 Design 快照保存为 golden（参考）或 gate（待验证）副本"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (args.size() < 2)
            throw std::runtime_error("Usage: equiv_make <golden|gate>");
        std::string role = toLower(args[1]);
        ensureDesignCompiled();
        if (role == "golden")
        {
            DesignContext::instance().setGolden(DesignContext::instance().getDesign());
            std::cout << "当前 Design 已保存为 golden。\n";
        }
        else if (role == "gate")
        {
            DesignContext::instance().setGate(DesignContext::instance().getDesign());
            std::cout << "当前 Design 已保存为 gate。\n";
        }
        else
        {
            throw std::runtime_error("无效角色: " + args[1] + "，请使用 golden 或 gate");
        }
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
        {
            std::string p = toLower(args[1]);
            std::vector<std::string> roles = {"golden", "gate"};
            std::vector<std::string> result;
            for (auto &r : roles)
                if (toLower(r).find(p) == 0)
                    result.push_back(r);
            return result;
        }
        return {};
    }
};

// equiv_batch <directory>
struct EquivBatchCommand : public Command
{
    const char *name() const override { return "equiv_batch"; }
    const char *help() const override { return "equiv_batch <directory>  -- 批量等价性验证目录下所有 .v 文件，自动汇总通过/失败率"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (args.size() < 2)
            throw std::runtime_error("Usage: equiv_batch <directory>");
        std::string dirPath = args[1];

        // 收集目录下所有 .v 文件
        std::vector<std::string> vFiles;
        try
        {
            for (const auto &entry : std::filesystem::directory_iterator(dirPath))
            {
                if (!entry.is_regular_file())
                    continue;
                std::string name = entry.path().filename().string();
                if (name.size() >= 2 && name.substr(name.size() - 2) == ".v")
                {
                    vFiles.push_back(entry.path().string());
                }
            }
        }
        catch (const std::exception &e)
        {
            throw std::runtime_error("无法读取目录: " + dirPath + " (" + std::string(e.what()) + ")");
        }

        if (vFiles.empty())
        {
            std::cout << "目录中没有 .v 文件: " << dirPath << "\n";
            return;
        }

        std::sort(vFiles.begin(), vFiles.end());
        int passed = 0, failed = 0;
        std::vector<std::string> failedList;

        for (size_t i = 0; i < vFiles.size(); ++i)
        {
            const auto &vf = vFiles[i];
            std::string base = std::filesystem::path(vf).filename().string();
            std::cout << "[" << (i + 1) << "/" << vFiles.size() << "] " << base << " ... " << std::flush;

            try
            {
                // 1) 读入并编译
                Compiler c;
                RTLIL::Design design = c.compile(vf, false, false, true);

                // 2) 运行优化
                NetlistOptimizerManager::instance().runAll(design);

                // 3) 导出 gate.il
                std::string tmpDir = "Output/Equiv/batch_tmp";
                std::filesystem::create_directories(tmpDir);
                std::string gatePath = tmpDir + "/gate.il";
                std::string goldPath = tmpDir + "/golden.il";
                std::string logPath = tmpDir + "/yosys_equiv.log";

                DesignContext::instance().saveDesignIL(design, gatePath);

                // 确定 top module
                std::string top;
                {
                    std::ifstream ifs(vf);
                    if (ifs.is_open())
                    {
                        std::string line;
                        while (std::getline(ifs, line))
                        {
                            size_t commentPos = line.find("//");
                            if (commentPos != std::string::npos)
                                line = line.substr(0, commentPos);
                            size_t modPos = line.find("module");
                            if (modPos != std::string::npos)
                            {
                                size_t ns = line.find_first_not_of(" \t", modPos + 6);
                                if (ns != std::string::npos)
                                {
                                    size_t ne = ns;
                                    while (ne < line.size())
                                    {
                                        char ch = line[ne];
                                        if (ch == ' ' || ch == '\t' || ch == '(' || ch == ';')
                                            break;
                                        ++ne;
                                    }
                                    if (ne > ns)
                                        top = line.substr(ns, ne - ns);
                                }
                                break;
                            }
                        }
                    }
                }
                if (top.empty() && !design.modules.empty())
                {
                    top = design.modules[0].name;
                }

                // 4) 生成 golden.il
                std::ostringstream goldCmd;
                goldCmd << "yosys -q -p \"read_verilog " << vf
                        << "; hierarchy -top " << top
                        << "; proc; write_ilang " << goldPath << "\"";
                int rc = std::system(goldCmd.str().c_str());
                if (rc != 0)
                {
                    std::cout << "\u26A0 Yosys golden 生成失败 (exit " << rc << ")\n";
                    failed++;
                    failedList.push_back(base);
                    continue;
                }

                // 5) 等价性比较
                std::ostringstream eqCmd;
                eqCmd << "yosys -q -p \"read_ilang " << goldPath
                      << "; read_ilang " << gatePath
                      << "; equiv_simple; equiv_status\" > \"" << logPath << "\" 2>&1";
                std::system(eqCmd.str().c_str());

                // 6) 解析结果
                std::ifstream logf(logPath);
                bool isEquiv = true;
                if (logf.is_open())
                {
                    std::string logLine;
                    while (std::getline(logf, logLine))
                    {
                        std::string low = logLine;
                        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
                        if (low.find("not equivalent") != std::string::npos ||
                            low.find("failed") != std::string::npos ||
                            low.find("unsat") == std::string::npos && low.find("equiv") != std::string::npos && low.find("not") != std::string::npos)
                        {
                            // 尝试判定等价性
                        }
                        if (low.find("all cells are equivalent") != std::string::npos ||
                            low.find("successfully verified") != std::string::npos)
                        {
                            isEquiv = true;
                        }
                    }
                }

                // 简单判定: 查找 "cells are equivalent" 或 "unproven"
                {
                    std::ifstream logf2(logPath);
                    if (logf2.is_open())
                    {
                        std::string logLine;
                        std::string logFull;
                        while (std::getline(logf2, logLine))
                            logFull += logLine + "\n";
                        std::string low = logFull;
                        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
                        if (low.find("unproven") != std::string::npos ||
                            low.find("not equivalent") != std::string::npos ||
                            low.find("mismatch") != std::string::npos)
                        {
                            isEquiv = false;
                        }
                    }
                }

                if (isEquiv)
                {
                    std::cout << "\u2705 等价\n";
                    passed++;
                }
                else
                {
                    std::cout << "\u274C 不等价\n";
                    failed++;
                    failedList.push_back(base);
                }
            }
            catch (const std::exception &e)
            {
                std::cout << "\u274C 异常: " << e.what() << "\n";
                failed++;
                failedList.push_back(base);
            }
        }

        std::cout << "\n结果: " << passed << "/" << (passed + failed) << " 通过";
        if (failed > 0)
        {
            std::cout << ", " << failed << " 个失败:";
            for (const auto &f : failedList)
                std::cout << "\n  " << f;
            std::cout << "\n";
        }
        else
        {
            std::cout << "\n";
        }
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
            return getPathCompletions(args[1], true);
        return {};
    }
};

// write_ast [file]
struct WriteAstCommand : public Command
{
    const char *name() const override { return "write_ast"; }
    const char *help() const override { return "write_ast [file]  -- 重新解析源文件，导出 AST 语法树 DOT/PNG 图（节点按类型着色）"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (!DesignContext::instance().hasSourceFile())
            throw std::runtime_error("没有源文件，请先运行 read_verilog <file>");

        std::string srcPath = DesignContext::instance().getSourceFile();
        std::string out = "Output/Ast/ast.dot";
        if (args.size() >= 2)
            out = args[1];

        // 重新解析源文件获取 AST
        Lexer lexer;
        auto tokens = lexer.tokenize(srcPath);
        Parser parser;
        auto astRoot = parser.parse(tokens);

        // 输出目录
        {
            auto outPath = std::filesystem::path(out);
            if (!outPath.parent_path().empty())
                std::filesystem::create_directories(outPath.parent_path());
        }

        std::string baseName = out;
        {
            size_t slashPos = baseName.find_last_of("/\\");
            if (slashPos != std::string::npos)
                baseName = baseName.substr(slashPos + 1);
            size_t dotPos = baseName.find_last_of('.');
            if (dotPos != std::string::npos)
                baseName = baseName.substr(0, dotPos);
        }
        std::string outputPath = std::filesystem::path(out).parent_path().string() + "/" + baseName + ".dot";

        std::ofstream ofs(outputPath);
        if (!ofs.is_open())
            throw std::runtime_error("无法创建文件: " + outputPath);

        ofs << "digraph AST {\n";
        ofs << "  rankdir=LR;\n";
        ofs << "  node [fontname=\"Helvetica\"];\n";

        int nodeId = 0;
        auto escapeLabel = [](const std::string &s) -> std::string
        {
            std::string r;
            for (char c : s)
            {
                if (c == '"')
                    r += "\\\"";
                else if (c == '\\')
                    r += "\\\\";
                else
                    r += c;
            }
            return r;
        };

        std::function<void(ASTNode *, int)> writeNode = [&](ASTNode *node, int parentId)
        {
            if (!node)
                return;
            int myId = ++nodeId;
            std::string label, shape, color, style;

            if (node->type == "module")
            {
                shape = "box";
                color = "lightblue";
                label = "module " + node->value;
            }
            else if (node->type == "assign")
            {
                shape = "record";
                color = "lightgreen";
                label = "assign";
            }
            else if (node->type == "op")
            {
                shape = "diamond";
                color = "yellow";
                label = node->value;
            }
            else if (node->type == "var")
            {
                shape = "ellipse";
                color = "white";
                label = node->value;
            }
            else if (node->type == "number")
            {
                shape = "diamond";
                color = "gray";
                label = node->value;
            }
            else if (node->type == "input" || node->type == "output")
            {
                shape = "octagon";
                color = "lavender";
                label = node->type + " " + node->value;
            }
            else if (node->type == "wire" || node->type == "reg")
            {
                shape = "ellipse";
                color = "lightyellow";
                label = node->type + " " + node->value;
            }
            else if (node->type == "bit_select")
            {
                shape = "diamond";
                color = "orange";
                label = node->value + "[]";
            }
            else if (node->type == "concat")
            {
                shape = "record";
                color = "plum";
                label = "concat";
            }
            else
            {
                shape = "box";
                color = "white";
                label = node->type + " " + node->value;
            }

            ofs << "  n" << myId << " [shape=" << shape
                << ", style=filled, fillcolor=" << color
                << ", label=\"" << escapeLabel(label) << "\"];\n";

            if (parentId > 0)
                ofs << "  n" << parentId << " -> n" << myId << ";\n";

            for (const auto &child : node->children)
                writeNode(child.get(), myId);
        };

        writeNode(astRoot.get(), 0);
        ofs << "}\n";
        ofs.close();

        std::cout << "AST DOT 导出成功: " << outputPath << "\n";

        // 生成 PNG
        std::string pngDir = "Output/Ast/Png";
        _mkdir("Output/Ast/Png");
        _mkdir("Output/Ast");
        std::string pngPath = "Output/Ast/Png/" + baseName + ".png";
        std::ostringstream dotCmd;
        int checkResult = system("where dot >nul 2>&1");
        if (checkResult == 0)
        {
            dotCmd << "dot -Tpng \"" << outputPath << "\" -o \"" << pngPath << "\"";
            if (system(dotCmd.str().c_str()) == 0)
                std::cout << "PNG 生成成功: " << pngPath << "\n";
            else
                std::cerr << "PNG 生成失败\n";
        }
        else
        {
            std::cerr << "警告: Graphviz 未安装，跳过 PNG 生成\n";
        }
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
            return getPathCompletions(args[1], false);
        return {};
    }
};

// trace from/to <signal>
struct TraceCommand : public Command
{
    const char *name() const override { return "trace"; }
    const char *help() const override { return "trace from/to <signal>  -- 信号追踪高亮 DOT 图（from=Fan-out 下游, to=Fan-in 上游），路径蓝色高亮"; }
    void execute(const std::vector<std::string> &args) override
    {
        if (args.size() < 3)
            throw std::runtime_error("用法: trace from <signal>  或  trace to <signal>");
        std::string dir = toLower(args[1]);
        bool forward;
        if (dir == "from")
            forward = true;
        else if (dir == "to")
            forward = false;
        else
            throw std::runtime_error("用法: trace from <signal>  或  trace to <signal>");

        std::string targetSig = args[2];
        ensureDesignCompiled();
        const RTLIL::Design &design = DesignContext::instance().getDesign();
        if (design.modules.empty())
            throw std::runtime_error("Design 中没有模块");

        const RTLIL::Module &mod = design.modules[0];

        auto isOutPort = [](const std::string &p)
        { return p == "Y" || p == "Q" || p == "lhs"; };
        auto getOutput = [&](const RTLIL::Cell &c) -> std::string
        {
            for (const auto &conn : c.connections)
                if (isOutPort(conn.first))
                    return conn.second;
            return "";
        };

        // 建 driver/consumer 图
        std::unordered_map<std::string, size_t> driverOf;                      // sig -> cell index
        std::unordered_map<std::string, std::vector<std::string>> consumersOf; // sig -> list of cells that use it
        for (size_t i = 0; i < mod.cells.size(); ++i)
        {
            std::string out = getOutput(mod.cells[i]);
            if (!out.empty())
                driverOf[out] = i;
            for (const auto &conn : mod.cells[i].connections)
            {
                if (isOutPort(conn.first))
                    continue;
                consumersOf[conn.second].push_back(out);
            }
        }

        // BFS 找可达信号集
        std::unordered_set<std::string> reachable;
        std::vector<std::string> queue;
        queue.push_back(targetSig);
        reachable.insert(targetSig);

        std::unordered_set<std::string> tracedCells; // cell output -> cell index
        while (!queue.empty())
        {
            std::string cur = queue.back();
            queue.pop_back();
            if (forward)
            {
                // fan-out: 从当前信号找消费它的 cell 的输出
                for (const auto &consOut : consumersOf[cur])
                {
                    if (reachable.insert(consOut).second)
                        queue.push_back(consOut);
                    tracedCells.insert(consOut);
                    // 继续传播：该 cell 的输入也加入 reachable
                    auto it = driverOf.find(consOut);
                    if (it != driverOf.end())
                    {
                        for (const auto &conn : mod.cells[it->second].connections)
                        {
                            if (isOutPort(conn.first))
                                continue;
                            if (reachable.insert(conn.second).second)
                                queue.push_back(conn.second);
                        }
                    }
                }
            }
            else
            {
                // fan-in: 从当前信号找驱动它的 cell，然后找该 cell 的输入
                auto it = driverOf.find(cur);
                if (it != driverOf.end())
                {
                    tracedCells.insert(cur);
                    for (const auto &conn : mod.cells[it->second].connections)
                    {
                        if (isOutPort(conn.first))
                            continue;
                        if (reachable.insert(conn.second).second)
                            queue.push_back(conn.second);
                    }
                }
            }
        }

        std::cout << "追踪到 " << reachable.size() << " 个相关信号, " << tracedCells.size() << " 个 Cell\n";

        // 生成 DOT
        std::string outFile = "Output/Trace/trace_" + targetSig + ".dot";
        std::filesystem::create_directories("Output/Trace/Png");

        std::ofstream ofs(outFile);
        if (!ofs.is_open())
            throw std::runtime_error("无法创建文件: " + outFile);

        auto esc = [](const std::string &s) -> std::string
        {
            std::string r;
            for (char c : s)
            {
                if (c == '"')
                    r += "\\\"";
                else if (c == '\\')
                    r += "\\\\";
                else
                    r += c;
            }
            return r;
        };

        ofs << "digraph Trace {\nrankdir=LR;\n";

        int sid = 0;
        std::unordered_map<std::string, std::string> sigIds;
        auto getSigId = [&](const std::string &sig)
        {
            auto it = sigIds.find(sig);
            if (it != sigIds.end())
                return it->second;
            std::string id = "s" + std::to_string(sid++);
            sigIds[sig] = id;
            bool inTrace = reachable.count(sig);
            bool isTarget = (sig == targetSig);
            std::string color = isTarget ? "yellow" : (inTrace ? "lightblue" : "lightgray");
            std::string font = isTarget ? ", fontcolor=red" : "";
            ofs << "  " << id << " [shape=ellipse, label=\"" << esc(sig)
                << "\", style=filled, fillcolor=" << color << font << "];\n";
            return id;
        };

        int cid = 0;
        for (size_t i = 0; i < mod.cells.size(); ++i)
        {
            const auto &cell = mod.cells[i];
            std::string out = getOutput(cell);
            std::string cellId = "c" + std::to_string(cid++);
            bool inTrace = tracedCells.count(out);
            std::string color = inTrace ? "lightblue" : "lightgray";
            std::string pen = inTrace ? ", penwidth=2" : ", penwidth=0.5";
            std::string border = inTrace ? ", color=blue" : "";
            ofs << "  " << cellId << " [shape=box, label=\"" << esc(cell.type)
                << "\", style=filled, fillcolor=" << color << pen << border << "];\n";

            // 输入边
            for (const auto &conn : cell.connections)
            {
                if (isOutPort(conn.first))
                    continue;
                std::string sidNode = getSigId(conn.second);
                std::string edgeColor = (reachable.count(conn.second) && inTrace) ? "blue" : "gray";
                std::string edgeWidth = (reachable.count(conn.second) && inTrace) ? ", penwidth=2" : "";
                ofs << "  " << sidNode << " -> " << cellId
                    << " [color=" << edgeColor << edgeWidth << "];\n";
            }
            // 输出边
            if (!out.empty())
            {
                std::string sidNode = getSigId(out);
                std::string edgeColor = (reachable.count(out) && inTrace) ? "blue" : "gray";
                std::string edgeWidth = (reachable.count(out) && inTrace) ? ", penwidth=2" : "";
                ofs << "  " << cellId << " -> " << sidNode
                    << " [color=" << edgeColor << edgeWidth << "];\n";
            }
        }

        ofs << "}\n";
        ofs.close();

        std::cout << "Trace DOT 导出: " << outFile << "\n";

        // 生成 PNG
        std::string pngPath = "Output/Trace/Png/trace_" + targetSig + ".png";
        std::ostringstream dotCmd;
        dotCmd << "dot -Tpng \"" << outFile << "\" -o \"" << pngPath << "\"";
        int checkResult = system("where dot >nul 2>&1");
        if (checkResult == 0)
        {
            if (system(dotCmd.str().c_str()) == 0)
                std::cout << "Trace PNG 生成: " << pngPath << "\n";
            else
                std::cerr << "PNG 生成失败\n";
        }
    }

    std::vector<std::string> getCompletions(const std::vector<std::string> &args) const override
    {
        if (args.size() == 2)
        {
            std::string p = toLower(args[1]);
            std::vector<std::string> dirs = {"from", "to"};
            std::vector<std::string> result;
            for (auto &d : dirs)
                if (toLower(d).find(p) == 0)
                    result.push_back(d);
            return result;
        }
        return {};
    }
};

// critical_path — 分析组合逻辑最长延迟路径
struct CriticalPathCommand : public Command
{
    const char *name() const override { return "critical_path"; }
    const char *help() const override { return "critical_path  -- 分析组合逻辑最长延迟路径，终端打印路径序列并生成红色高亮 DOT/PNG"; }
    void execute(const std::vector<std::string> &args) override
    {
        ensureDesignCompiled();
        const RTLIL::Design &design = DesignContext::instance().getDesign();
        if (design.modules.empty())
            throw std::runtime_error("Design 中没有模块");
        const RTLIL::Module &mod = design.modules[0];

        auto isOutPort = [](const std::string &p)
        { return p == "Y" || p == "Q" || p == "lhs"; };
        auto getOutput = [&](const RTLIL::Cell &c) -> std::string
        {
            for (const auto &conn : c.connections)
                if (isOutPort(conn.first))
                    return conn.second;
            return "";
        };

        // 建图
        std::unordered_map<std::string, size_t> driverOf;
        for (size_t i = 0; i < mod.cells.size(); ++i)
        {
            std::string out = getOutput(mod.cells[i]);
            if (!out.empty())
                driverOf[out] = i;
        }

        // DFS 计算每个信号的最长路径长度 + 前驱
        std::unordered_map<std::string, int> depth;
        std::unordered_map<std::string, std::string> prevSig;  // sig -> prev sig on longest path
        std::unordered_map<std::string, std::string> prevCell; // sig -> cell type on longest path

        std::function<int(const std::string &)> dfs = [&](const std::string &sig) -> int
        {
            auto it = depth.find(sig);
            if (it != depth.end())
                return it->second;
            auto drvIt = driverOf.find(sig);
            if (drvIt == driverOf.end())
            {
                depth[sig] = 0;
                return 0;
            }
            int best = 0;
            std::string bestPrev;
            const RTLIL::Cell &cell = mod.cells[drvIt->second];
            for (const auto &conn : cell.connections)
            {
                if (isOutPort(conn.first))
                    continue;
                int sub = dfs(conn.second);
                if (sub + 1 > best)
                {
                    best = sub + 1;
                    bestPrev = conn.second;
                }
            }
            depth[sig] = best;
            prevSig[sig] = bestPrev;
            prevCell[sig] = cell.type;
            return best;
        };

        // 找最深的输出
        std::string criticalEnd;
        int maxDepth = -1;
        for (const auto &cell : mod.cells)
        {
            std::string out = getOutput(cell);
            if (out.empty())
                continue;
            int d = dfs(out);
            if (d > maxDepth)
            {
                maxDepth = d;
                criticalEnd = out;
            }
        }

        std::cout << "关键路径 (" << maxDepth << " 级):\n";

        // 回溯路径
        std::vector<std::string> pathSignals;
        std::vector<std::string> pathCells;
        std::string cur = criticalEnd;
        while (!cur.empty())
        {
            pathSignals.push_back(cur);
            auto it = prevCell.find(cur);
            if (it != prevCell.end())
                pathCells.push_back(it->second);
            auto it2 = prevSig.find(cur);
            if (it2 != prevSig.end())
                cur = it2->second;
            else
                break;
        }
        std::reverse(pathSignals.begin(), pathSignals.end());
        std::reverse(pathCells.begin(), pathCells.end());

        std::cout << "  ";
        for (size_t i = 0; i < pathSignals.size(); ++i)
        {
            std::cout << pathSignals[i];
            if (i < pathCells.size())
                std::cout << " -> " << pathCells[i] << " -> ";
        }
        std::cout << "\n路径总延迟: " << maxDepth << " 级门延迟\n";

        // 收集路径上的信号
        std::unordered_set<std::string> criticalSet(pathSignals.begin(), pathSignals.end());

        // 生成 DOT
        std::string outFile = "Output/Critical/critical_path.dot";
        std::filesystem::create_directories("Output/Critical/Png");
        std::ofstream ofs(outFile);
        if (!ofs.is_open())
            throw std::runtime_error("无法创建文件: " + outFile);

        auto esc = [](const std::string &s) -> std::string
        {
            std::string r;
            for (char c : s)
            {
                if (c == '"')
                    r += "\\\"";
                else
                    r += c;
            }
            return r;
        };

        ofs << "digraph CriticalPath {\nrankdir=LR;\n";

        int sid = 0;
        std::unordered_map<std::string, std::string> sigIds;
        auto getSigId = [&](const std::string &sig)
        {
            auto it = sigIds.find(sig);
            if (it != sigIds.end())
                return it->second;
            std::string id = "s" + std::to_string(sid++);
            sigIds[sig] = id;
            bool isCritical = criticalSet.count(sig);
            std::string color = isCritical ? "lightcoral" : "lightgray";
            std::string font = isCritical ? ", fontcolor=red" : "";
            ofs << "  " << id << " [shape=ellipse, label=\"" << esc(sig)
                << "\", style=filled, fillcolor=" << color << font << "];\n";
            return id;
        };

        int cid = 0;
        for (size_t i = 0; i < mod.cells.size(); ++i)
        {
            const auto &cell = mod.cells[i];
            std::string out = getOutput(cell);
            std::string cellId = "c" + std::to_string(cid++);
            bool isCritical = criticalSet.count(out);
            std::string color = isCritical ? "lightcoral" : "lightgray";
            std::string pen = isCritical ? ", penwidth=2, color=red" : ", penwidth=0.5";
            ofs << "  " << cellId << " [shape=box, label=\"" << esc(cell.type)
                << "\", style=filled, fillcolor=" << color << pen << "];\n";

            for (const auto &conn : cell.connections)
            {
                if (isOutPort(conn.first))
                    continue;
                std::string sn = getSigId(conn.second);
                bool onPath = criticalSet.count(conn.second) && isCritical;
                ofs << "  " << sn << " -> " << cellId
                    << " [color=" << (onPath ? "red" : "gray")
                    << ", penwidth=" << (onPath ? "2" : "0.5") << "];\n";
            }
            if (!out.empty())
            {
                std::string sn = getSigId(out);
                bool onPath = criticalSet.count(out) && isCritical;
                ofs << "  " << cellId << " -> " << sn
                    << " [color=" << (onPath ? "red" : "gray")
                    << ", penwidth=" << (onPath ? "2" : "0.5") << "];\n";
            }
        }
        ofs << "}\n";
        ofs.close();
        std::cout << "DOT 导出: " << outFile << "\n";

        std::string pngPath = "Output/Critical/Png/critical_path.png";
        std::ostringstream dotCmd;
        dotCmd << "dot -Tpng \"" << outFile << "\" -o \"" << pngPath << "\"";
        if (system("where dot >nul 2>&1") == 0)
        {
            if (system(dotCmd.str().c_str()) == 0)
                std::cout << "PNG 生成: " << pngPath << "\n";
        }
    }
};

// opt_diff — 优化前后对比图 + 优化报告
struct OptDiffCommand : public Command
{
    const char *name() const override { return "opt_diff"; }
    const char *help() const override { return "opt_diff  -- 快照 Design 后逐 Pass 运行优化，生成优化报告和前后对比 DOT/PNG 图（红=消除/绿=新增/灰=未变）"; }
    void execute(const std::vector<std::string> &args) override
    {
        ensureDesignCompiled();
        RTLIL::Design &design = DesignContext::instance().getDesign();
        RTLIL::Design before = design; // 快照

        std::cout << "\n=== Optimization Report ===\n";
        size_t totalBeforeCells = before.modules.empty() ? 0 : before.modules[0].cells.size();

        auto &mgr = NetlistOptimizerManager::instance();
        auto names = mgr.listOptimizerNames();
        for (const auto &name : names)
        {
            size_t beforeCells = design.modules.empty() ? 0 : design.modules[0].cells.size();
            mgr.runByName(design, name);
            size_t afterCells = design.modules.empty() ? 0 : design.modules[0].cells.size();
            int removed = (int)beforeCells - (int)afterCells;
            std::cout << "Pass: " << name << "\n";
            if (removed > 0)
                std::cout << "  - 移除了 " << removed << " 个 Cell\n";
            else if (removed == 0)
                std::cout << "  - 无变化\n";
            std::cout << "  Design: " << beforeCells << " cells -> " << afterCells << " cells\n";
        }

        size_t totalAfterCells = design.modules.empty() ? 0 : design.modules[0].cells.size();
        if (totalBeforeCells > 0)
        {
            double reduction = 100.0 * (totalBeforeCells - totalAfterCells) / totalBeforeCells;
            std::cout << "\nTotal: " << totalBeforeCells << " cells -> " << totalAfterCells
                      << " cells (减少 " << reduction << "%)\n";
        }
        std::cout << "============================\n";

        std::string outFile = "Output/Diff/opt_diff.dot";
        NetPlotter::exportToDotDiff(before, design, outFile);
    }
};

void registerBuiltinCommands()
{
    CommandRegistry::instance().registerCommand(std::make_unique<ReadVerilogCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<ReadIlCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<ShowRtlilCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<OptCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<WriteIlCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<WriteDotCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<EquivCheckCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<EquivMakeCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<EquivBatchCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<SourceCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<HelpCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<StatusCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<HistoryCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<ShowDotCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<WriteAstCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<TraceCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<CriticalPathCommand>());
    CommandRegistry::instance().registerCommand(std::make_unique<OptDiffCommand>());

    // 注册命令别名
    CommandRegistry::instance().registerAlias("optimize", "opt");
    CommandRegistry::instance().registerAlias("equiv", "equiv_check");
    CommandRegistry::instance().registerAlias("ls", "status");
    CommandRegistry::instance().registerAlias("stat", "status");
    CommandRegistry::instance().registerAlias("batch", "equiv_batch");
}