#include "command.h"
#include <sstream>
#include <algorithm>
#include <stdexcept>

// 简单分词，支持双引号包裹参数
static std::vector<std::string> splitArgs(const std::string & line) {
    std::vector<std::string> out;
    std::string cur;
    bool inQuote = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char ch = line[i];
        if (ch == '"') {
            inQuote = !inQuote;
            continue;
        }
        if (!inQuote && (ch == ' ' || ch == '\t')) {
            if (!cur.empty()) { out.push_back(cur); cur.clear(); }
            continue;
        }
        cur.push_back(ch);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

CommandRegistry& CommandRegistry::instance() {
    static CommandRegistry inst;
    return inst;
}

void CommandRegistry::registerCommand(std::unique_ptr<Command> cmd) {
    if (!cmd) return;
    std::string key = cmd->name();
    std::transform(key.begin(), key.end(), key.begin(), ::tolower);
    commands_.emplace(key, std::move(cmd));
}

void CommandRegistry::registerAlias(const std::string& alias, const std::string& target) {
    std::string al = alias;
    std::string tg = target;
    std::transform(al.begin(), al.end(), al.begin(), ::tolower);
    std::transform(tg.begin(), tg.end(), tg.begin(), ::tolower);
    aliases_[al] = tg;
}

void CommandRegistry::addHistory(const std::string& line) {
    history_.push_back(line);
    if (history_.size() > kMaxHistory) {
        history_.pop_front();
    }
}

std::vector<std::string> CommandRegistry::getHistory(size_t maxCount) const {
    std::vector<std::string> out;
    size_t start = (history_.size() > maxCount) ? (history_.size() - maxCount) : 0;
    for (size_t i = start; i < history_.size(); ++i) {
        out.push_back(history_[i]);
    }
    return out;
}

void CommandRegistry::executeLine(const std::string& line) {
    // 记录历史（在 trim 之前保留原始行）
    addHistory(line);

    // trim
    size_t first = line.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return;
    size_t last = line.find_last_not_of(" \t\r\n");
    std::string trimmed = line.substr(first, last - first + 1);
    if (trimmed.empty() || trimmed[0] == '#') return;

    auto args = splitArgs(trimmed);
    if (args.empty()) return;

    std::string cmd = args[0];
    std::transform(cmd.begin(), cmd.end(), cmd.begin(), ::tolower);

    // 别名解析
    auto aliasIt = aliases_.find(cmd);
    if (aliasIt != aliases_.end()) {
        args[0] = aliasIt->second;
        cmd = aliasIt->second;
    }

    auto it = commands_.find(cmd);
    if (it == commands_.end()) {
        throw std::runtime_error("未知命令: " + args[0]);
    }
    it->second->execute(args);
}

std::vector<const Command*> CommandRegistry::listAll() const {
    std::vector<const Command*> out;
    for (const auto& p : commands_) out.push_back(p.second.get());
    return out;
}

const Command* CommandRegistry::findCommand(const std::string& name) const {
    std::string key = name;
    std::transform(key.begin(), key.end(), key.begin(), ::tolower);

    // 先查别名
    auto aliasIt = aliases_.find(key);
    if (aliasIt != aliases_.end()) {
        key = aliasIt->second;
    }

    auto it = commands_.find(key);
    return (it != commands_.end()) ? it->second.get() : nullptr;
}