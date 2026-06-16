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