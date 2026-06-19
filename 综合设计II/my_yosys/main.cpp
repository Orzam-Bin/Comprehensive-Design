#include <iostream>
#include <string>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <vector>
#include <algorithm>
#include <cctype>
#include <chrono>

#include "./Verilog Compiler/compiler.h"
#include "./Netlist Plotter/net.h"
#include "Common/common.h"

#include "Command/command.h"
#include "Command/context.h"
#include "Command/commands.h" // 新增：注册命令

#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

static std::string trimLeft(const std::string &s)
{
    size_t f = s.find_first_not_of(" \t");
    return (f == std::string::npos) ? std::string() : s.substr(f);
}

static std::string toLowerStr(const std::string &s)
{
    std::string r = s;
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c)
                   { return std::tolower(c); });
    return r;
}

// 从已注册命令中返回名字列表（小写）
static std::vector<std::string> getRegisteredCommandNames()
{
    std::vector<std::string> out;
    auto cmds = CommandRegistry::instance().listAll();
    out.reserve(cmds.size());
    for (auto c : cmds)
        out.push_back(std::string(c->name()));
    return out;
}

// 在交互提示下逐字符读取一行，支持 Tab 补全（仅命令名）
static std::string readLineWithTabCompletion(const std::string &prompt)
{
#ifdef _WIN32
    // Tab 循环补全状态（static 保证跨 Tab / Enter 键保持）
    static std::vector<std::string> cycleMatches;
    static size_t cycleIndex = 0;
    static std::string cyclePrefix;     // 本轮补全开始时的原始前缀
    static bool cycleIsArg = false;     // true=参数补全, false=命令名补全
    static std::string cycleCmdName;    // 参数补全时对应的命令名
    static size_t cycleLastTokenStart;  // buffer 中最后一个 token 的起始位置

    std::string buffer;
    std::cout << prompt << std::flush;
    while (true)
    {
        int ch = _getch();
        if (ch == 0 || ch == 224)
        {
            // 扩展键（箭头等），忽略后续码
            int ch2 = _getch();
            (void)ch2;
            continue;
        }
        if (ch == 9)
        { // Tab

            // 寻找第一个空白：无空白→命令名补全，有空白→参数补全
            size_t firstSpace = buffer.find_first_of(" \t");
            bool isArgMode = (firstSpace != std::string::npos);

            if (isArgMode)
            {
                // ===== 参数补全模式 =====
                // 拆出命令名与后续文本
                std::string cmdName = buffer.substr(0, firstSpace);
                // 简易分词：跳过连续空白，切出所有 token（最后一个 token 可能为部分输入）
                std::vector<std::string> tokens;
                {
                    size_t i = 0;
                    while (i < buffer.size())
                    {
                        while (i < buffer.size() && (buffer[i] == ' ' || buffer[i] == '\t'))
                            ++i;
                        if (i >= buffer.size())
                            break;
                        size_t start = i;
                        // 支持双引号参数
                        if (buffer[i] == '"')
                        {
                            ++i;
                            start = i;
                            while (i < buffer.size() && buffer[i] != '"')
                                ++i;
                            tokens.push_back(buffer.substr(start, i - start));
                            if (i < buffer.size())
                                ++i; // 跳过闭合引号
                        }
                        else
                        {
                            while (i < buffer.size() && buffer[i] != ' ' && buffer[i] != '\t')
                                ++i;
                            tokens.push_back(buffer.substr(start, i - start));
                        }
                    }
                    // 如果 buffer 以空白结尾，追加空 token 表示用户准备输入下一个参数
                    if (!buffer.empty() && (buffer.back() == ' ' || buffer.back() == '\t'))
                        tokens.push_back("");
                }

                // 查找命令
                const Command *cmd = CommandRegistry::instance().findCommand(cmdName);
                if (!cmd)
                {
                    std::cout << '\a' << std::flush;
                    cyclePrefix.clear();
                    cycleIsArg = false;
                    continue;
                }

                // 获取该命令的补全候选项
                auto completions = cmd->getCompletions(tokens);
                if (completions.empty())
                {
                    std::cout << '\a' << std::flush;
                    cyclePrefix.clear();
                    cycleIsArg = false;
                    continue;
                }

                // 确定当前正在补全的最后一个 token 及其在 buffer 中的起始位置
                std::string lastToken = tokens.empty() ? "" : tokens.back();
                size_t lastTokenStart = buffer.size();
                if (!tokens.empty())
                {
                    if (lastToken.empty())
                    {
                        // 尾部空白 → 空 token，补全起点就是 buffer 末尾
                        lastTokenStart = buffer.size();
                    }
                    else
                    {
                        // 从后往前找到最后一个 token 的起始位置
                        size_t pos2 = buffer.size();
                        while (pos2 > 0 && (buffer[pos2 - 1] == ' ' || buffer[pos2 - 1] == '\t'))
                            --pos2;
                        while (pos2 > 0 && buffer[pos2 - 1] != ' ' && buffer[pos2 - 1] != '\t')
                            --pos2;
                        lastTokenStart = pos2;
                    }
                }
                cycleLastTokenStart = lastTokenStart;  // 保存供 Enter 下钻使用

                // 检查是否在继续上一轮参数循环
                bool continuing = cycleIsArg &&
                                  (cycleCmdName == toLowerStr(cmdName)) &&
                                  !cyclePrefix.empty() &&
                                  (toLowerStr(cyclePrefix) == toLowerStr(lastToken) ||
                                   std::any_of(cycleMatches.begin(), cycleMatches.end(),
                                               [&](const std::string &m)
                                               { return toLowerStr(m) == toLowerStr(lastToken); }));

                if (!continuing || (cycleMatches.size() <= 1 && completions != cycleMatches))
                {
                    // 新的一轮参数补全（仅在用户改输入、或上一轮是唯一匹配且补全后下钻时重置）
                    cyclePrefix = lastToken;
                    cycleIndex = 0;
                    cycleMatches = completions;
                    cycleIsArg = true;
                    cycleCmdName = toLowerStr(cmdName);
                }

                if (cycleMatches.size() == 1)
                {
                    // 唯一匹配：直接替换最后一个 token
                    std::string completion = cycleMatches[0];
                    if (completion.size() > cyclePrefix.size())
                        buffer.replace(lastTokenStart, std::string::npos, completion);
                    else
                        buffer = buffer; // 不变
                    // 若匹配项是目录（以 / 结尾），保留 cycleIsArg 以便 Enter 下钻
                    if (!completion.empty() && completion.back() == '/')
                    {
                        cyclePrefix = completion;
                        cycleMatches.clear();
                        cycleIndex = 0;
                        // cycleIsArg 保持 true，cycleCmdName 不变
                    }
                    else
                    {
                        cyclePrefix.clear();
                        cycleMatches.clear();
                        cycleIndex = 0;
                        cycleIsArg = false;
                    }
                    // 重画整行
                    std::cout << "\r" << prompt << buffer
                              << "                              "
                              << "\r" << prompt << buffer << std::flush;
                }
                else
                {
                    // 多个候选：循环切换
                    std::string completion = cycleMatches[cycleIndex];
                    cycleIndex = (cycleIndex + 1) % cycleMatches.size();
                    buffer.replace(lastTokenStart, std::string::npos, completion);
                    // 重画整行
                    std::cout << "\r" << prompt << buffer
                              << "                              "
                              << "\r" << prompt << buffer << std::flush;
                }
                continue;
            }
            else
            {
                // ===== 命令名补全模式（原有逻辑） =====
                cycleIsArg = false;
                cycleCmdName.clear();

                // 寻找当前 token（命令名）
                std::string prefix = buffer;
                std::string lowpre = toLowerStr(prefix);

                // 判断是否在继续上一轮 Tab 循环
                bool continuing = !cyclePrefix.empty() &&
                                  (toLowerStr(cyclePrefix) == lowpre ||
                                   std::any_of(cycleMatches.begin(), cycleMatches.end(),
                                               [&](const std::string &m)
                                               { return toLowerStr(m) == lowpre; }));

                if (!continuing)
                {
                    // 新的一轮补全
                    cyclePrefix = prefix;
                    cycleIndex = 0;
                    auto names = getRegisteredCommandNames();
                    cycleMatches.clear();
                    for (auto &n : names)
                    {
                        if (toLowerStr(n).find(lowpre) == 0)
                            cycleMatches.push_back(n);
                    }
                }

                if (cycleMatches.empty())
                {
                    std::cout << '\a' << std::flush;
                    cyclePrefix.clear();
                }
                else if (cycleMatches.size() == 1)
                {
                    std::string completion = cycleMatches[0];
                    if (completion.size() > prefix.size())
                    {
                        std::string suffix = completion.substr(prefix.size());
                        buffer += suffix;
                        std::cout << suffix << std::flush;
                    }
                    cyclePrefix.clear();
                    cycleMatches.clear();
                    cycleIndex = 0;
                }
                else
                {
                    // 多个候选：循环切换
                    std::string completion = cycleMatches[cycleIndex];
                    cycleIndex = (cycleIndex + 1) % cycleMatches.size();
                    buffer = completion;
                    std::cout << "\r" << prompt << buffer
                              << "                              "
                              << "\r" << prompt << buffer << std::flush;
                }
                continue;
            }
        }
        if (ch == 13)
        { // Enter
            // 检查 1：Tab 补全循环中，当前显示的匹配项是目录 → 下钻进入
            if (cycleIsArg && !cycleMatches.empty() && cycleLastTokenStart <= buffer.size())
            {
                size_t displayedIdx = (cycleIndex == 0) ? (cycleMatches.size() - 1) : (cycleIndex - 1);
                std::string currentMatch = cycleMatches[displayedIdx];
                if (!currentMatch.empty() && currentMatch.back() == '/')
                {
                    // 目录下钻：替换最后 token 为目录路径，保留补全状态以便 Tab 继续浏览
                    buffer.replace(cycleLastTokenStart, std::string::npos, currentMatch);
                    cyclePrefix = currentMatch;
                    cycleMatches.clear();
                    cycleIndex = 0;
                    cycleIsArg = true;  // 保持参数补全模式，下次 Tab 直接展示子目录内容
                    // 重画整行
                    std::cout << "\r" << prompt << buffer
                              << "                              "
                              << "\r" << prompt << buffer << std::flush;
                    continue;
                }
            }
            // 检查 2：非补全模式下，最后参数以 / 结尾且是有效目录 → 不提交，预备 Tab 浏览
            if (!cycleIsArg || cycleMatches.empty())
            {
                size_t firstSpace = buffer.find_first_of(" \t");
                if (firstSpace != std::string::npos)
                {
                    size_t pos = buffer.size();
                    while (pos > 0 && (buffer[pos - 1] == ' ' || buffer[pos - 1] == '\t'))
                        --pos;
                    size_t wordEnd = pos;
                    while (pos > 0 && buffer[pos - 1] != ' ' && buffer[pos - 1] != '\t')
                        --pos;
                    std::string lastToken = buffer.substr(pos, wordEnd - pos);
                    if (!lastToken.empty() && lastToken.back() == '/')
                    {
                        // 去掉尾部斜杠以兼容 GetFileAttributesA
                        std::string dirPath = lastToken.substr(0, lastToken.size() - 1);
                        DWORD attrs = GetFileAttributesA(dirPath.c_str());
                        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))
                        {
                            // 预设补全状态，下次 Tab 从该目录开始
                            cyclePrefix = lastToken;
                            cycleMatches.clear();
                            cycleIndex = 0;
                            cycleIsArg = true;
                            // 定位命令名以设置 cycleCmdName
                            size_t sp = buffer.find_first_of(" \t");
                            if (sp != std::string::npos)
                                cycleCmdName = toLowerStr(buffer.substr(0, sp));
                            // 不提交，刷新显示
                            std::cout << "\r" << prompt << buffer << std::flush;
                            continue;
                        }
                    }
                }
            }
            std::cout << std::endl;
            return buffer;
        }
        if (ch == 8)
        { // Backspace
            if (!buffer.empty())
            {
                buffer.pop_back();
                // 处理退格显示：退一格，覆盖，退回
                std::cout << "\b \b" << std::flush;
            }
            else
            {
                // 空时响铃
                std::cout << '\a' << std::flush;
            }
            continue;
        }
        // 常规字符，回显并追加
        buffer.push_back(static_cast<char>(ch));
        std::cout << static_cast<char>(ch) << std::flush;
    }
#else
    // POSIX 简单实现：不处理按键级别（回退到 getline），但支持 Tab 显示匹配列表在回车后处理
    // 若需要完整 POSIX 按键处理，可用 termios/poll 实现；这里为简洁降级实现。
    std::string line;
    std::cout << prompt;
    if (!std::getline(std::cin, line))
        return std::string();
    // 如果行包含 Tab 字符（用户可能输入 \t），在回车后列出候选并返回原行
    if (line.find('\t') != std::string::npos)
    {
        // 以首 token 作为前缀
        size_t pos = line.find_first_of(" \t");
        std::string prefix = (pos == std::string::npos) ? line : line.substr(0, pos);
        std::string lowpre = toLowerStr(prefix);
        auto names = getRegisteredCommandNames();
        std::vector<std::string> matches;
        for (auto &n : names)
        {
            if (toLowerStr(n).find(lowpre) == 0)
                matches.push_back(n);
        }
        if (matches.size() == 1)
        {
            // 用唯一匹配替换首 token
            if (pos == std::string::npos)
                line = matches[0];
            else
                line = matches[0] + line.substr(pos);
        }
        else if (!matches.empty())
        {
            std::cout << std::endl;
            for (auto &m : matches)
                std::cout << "  " << m << std::endl;
        }
        else
        {
            std::cout << '\a' << std::endl;
        }
    }
    return line;
#endif
}

void printHelp()
{
    std::cout << "========================================================================================================================" << std::endl;
    std::cout << "  My Yosys Interactive Shell  --  轻量级 Verilog 综合优化工具" << std::endl;
    std::cout << "========================================================================================================================" << std::endl;
    std::cout << "  Tab 键自动补全  |  exit / quit 退出  |  help 查看全部命令  |  help <cmd> 查看命令用法" << std::endl;
    std::cout << std::endl;
    std::cout << "  快速上手:" << std::endl;
    std::cout << "    read_verilog <file>    读入源文件" << std::endl;
    std::cout << "    status                 查看统计" << std::endl;
    std::cout << "    write_dot              导出网表图" << std::endl;
    std::cout << "    opt                    运行优化" << std::endl;
    std::cout << "    opt_diff               优化前后对比" << std::endl;
    std::cout << "    equiv_check            等价性验证" << std::endl;
    std::cout << "    trace / critical_path  信号追踪 & 关键路径" << std::endl;
    std::cout << "    source <script>        批处理脚本" << std::endl;
    std::cout << "========================================================================================================================" << std::endl;
}

void processCommand(const std::string &verilogFile, const std::string &mode, bool forceExportIl = false)
{
    std::string filePath = verilogFile;
    // 规范化路径：将 Windows 反斜杠转换为正斜杠
    std::replace(filePath.begin(), filePath.end(), '\\', '/');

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

void runInteractiveShell()
{
    printHelp();

    // 注册内置命令
    registerBuiltinCommands();

    while (true)
    {
        std::string userInputLine = readLineWithTabCompletion("my_yosys> ");
        if (userInputLine.empty())
            continue;
        // trim leading
        std::string checkStr = trimLeft(userInputLine);
        if (checkStr.rfind("exit", 0) == 0 || checkStr.rfind("quit", 0) == 0)
            break;

        try
        {
            CommandRegistry::instance().executeLine(userInputLine);
        }
        catch (const std::exception &e)
        {
            std::cerr << "Command error: " << e.what() << std::endl;
        }
    }
}

int main(int argc, char *argv[])
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    // 将工作目录设置为项目根目录（exe 位于 x64/Debug/ 下，需向上两级）
    {
        wchar_t exePathW[MAX_PATH];
        if (GetModuleFileNameW(NULL, exePathW, MAX_PATH) > 0)
        {
            std::filesystem::path exeDir = std::filesystem::path(exePathW).parent_path();
            // 向上两级：x64/Debug/ → x64/ → 项目根目录
            std::filesystem::path projectRoot = exeDir.parent_path().parent_path();
            std::error_code ec;
            std::filesystem::current_path(projectRoot, ec);
        }
    }
#endif

    if (argc == 1)
    {
        // 双击无参数时直接进入交互模式
        runInteractiveShell();
    }
    else if (argc == 2)
    {
        // 脚本模式：执行批处理脚本文件
        std::string scriptPath = argv[1];
        std::replace(scriptPath.begin(), scriptPath.end(), '\\', '/');
        std::ifstream ifs(scriptPath);
        if (!ifs.is_open())
        {
            std::cerr << "错误: 无法打开脚本文件: " << scriptPath << std::endl;
            return 1;
        }
        // 注册内置命令
        registerBuiltinCommands();
        DesignContext::instance().setBatchMode(true);
        std::string line;
        int lineNo = 0;
        while (std::getline(ifs, line))
        {
            ++lineNo;
            size_t f = line.find_first_not_of(" \t\r\n");
            if (f == std::string::npos) continue;
            std::string t = line.substr(f);
            if (t.empty() || t[0] == '#') continue;
            std::cout << "[脚本] " << t << std::endl;
            try
            {
                CommandRegistry::instance().executeLine(t);
            }
            catch (const std::exception &e)
            {
                std::cerr << "脚本错误 (行 " << lineNo << "): " << e.what() << std::endl;
            }
        }
        DesignContext::instance().setBatchMode(false);
        std::cout << "\n脚本执行完毕。" << std::endl;
    }
    else if (argc == 3)
    {
        // 保留原有单文件快速模式：仍然调用原 processCommand 行为（简化）
        processCommand(argv[1], argv[2]);
    }
    else
    {
        // 参数不正确
        std::cerr << "错误: 参数不正确，使用方法: " << argv[0] << " [<脚本文件>]" << std::endl;
        std::cerr << "  " << argv[0] << "                     进入交互模式" << std::endl;
        std::cerr << "  " << argv[0] << " <script.txt>        执行批处理脚本" << std::endl;
        std::cerr << "  " << argv[0] << " <file.v> <mode>     单文件快速编译 (mode=mine|yosys)" << std::endl;
        return 1;
    }

    return 0;
}