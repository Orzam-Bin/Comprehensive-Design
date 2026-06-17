#pragma once
#include <string>
#include <vector>
#include <deque>
#include <memory>
#include <unordered_map>

class Command {
public:
    virtual ~Command() = default;
    virtual const char* name() const = 0;
    virtual const char* help() const = 0;
    // args[0] 为命令本身，后续为参数
    virtual void execute(const std::vector<std::string>& args) = 0;
    // 获取 Tab 补全候选项。args 为当前已解析的全部 token（最后一个可能是部分输入）
    // 返回以最后一个 token 为前缀匹配的补全列表；默认无补全
    virtual std::vector<std::string> getCompletions(const std::vector<std::string>& args) const { return {}; }
};

class CommandRegistry {
public:
    static CommandRegistry& instance();

    void registerCommand(std::unique_ptr<Command> cmd);
    // 注册命令别名（多个名字指向同一命令）
    void registerAlias(const std::string& alias, const std::string& target);
    // 解析一行并执行对应命令（会抛出异常以便上层处理）
    void executeLine(const std::string& line);

    std::vector<const Command*> listAll() const;
    // 按名称（含别名解析）查找命令，未找到返回 nullptr
    const Command* findCommand(const std::string& name) const;

    // 历史记录
    void addHistory(const std::string& line);
    std::vector<std::string> getHistory(size_t maxCount = 20) const;

private:
    CommandRegistry() = default;
    CommandRegistry(const CommandRegistry&) = delete;
    CommandRegistry& operator=(const CommandRegistry&) = delete;

    std::unordered_map<std::string, std::unique_ptr<Command>> commands_;
    std::unordered_map<std::string, std::string> aliases_;  // alias -> canonical name
    std::deque<std::string> history_;
    static const size_t kMaxHistory = 200;
};