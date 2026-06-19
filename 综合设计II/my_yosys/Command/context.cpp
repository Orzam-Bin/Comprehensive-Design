#include "context.h"
#include <fstream>
#include <stdexcept>
#include <cctype>

DesignContext& DesignContext::instance() {
    static DesignContext inst;
    return inst;
}

void DesignContext::setDesign(const RTLIL::Design& d) {
    design_.reset(new RTLIL::Design(d));
}

bool DesignContext::hasDesign() const {
    return design_ != nullptr;
}

RTLIL::Design& DesignContext::getDesign() {
    if (!design_) throw std::runtime_error("Context: no design loaded");
    return *design_;
}

void DesignContext::setSourceFile(const std::string& path) {
    sourceFilePath_ = path;
}

bool DesignContext::hasSourceFile() const {
    return !sourceFilePath_.empty();
}

const std::string& DesignContext::getSourceFile() const {
    if (sourceFilePath_.empty()) throw std::runtime_error("No source file set in context");
    return sourceFilePath_;
}

void DesignContext::clearSourceFile() {
    sourceFilePath_.clear();
}

void DesignContext::setBatchMode(bool v) {
    batchMode_ = v;
}
bool DesignContext::isBatchMode() const {
    return batchMode_;
}

void DesignContext::setGolden(const RTLIL::Design& d) {
    golden_.reset(new RTLIL::Design(d));
}

void DesignContext::setGate(const RTLIL::Design& d) {
    gate_.reset(new RTLIL::Design(d));
}

bool DesignContext::hasGolden() const { return golden_ != nullptr; }
bool DesignContext::hasGate() const { return gate_ != nullptr; }

RTLIL::Design& DesignContext::getGolden() {
    if (!golden_) throw std::runtime_error("No golden design");
    return *golden_;
}
RTLIL::Design& DesignContext::getGate() {
    if (!gate_) throw std::runtime_error("No gate design");
    return *gate_;
}

void DesignContext::saveDesignIL(const RTLIL::Design& d, const std::string& path) const {
    std::ofstream ofs(path);
    if (!ofs.is_open()) throw std::runtime_error("无法打开文件: " + path);

    // 判断字符串是否为常量（纯十进制或Verilog N'B/H/D/O 格式），常量不加反斜杠
    auto isConstant = [](const std::string& s) -> bool {
        if (s.empty()) return false;
        bool allDigits = true;
        for (char c : s)
            if (!std::isdigit(static_cast<unsigned char>(c))) { allDigits = false; break; }
        if (allDigits) return true;
        size_t q = s.find('\'');
        if (q != std::string::npos && q > 0 && q + 2 < s.size()) {
            for (size_t i = 0; i < q; i++)
                if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
            char base = std::tolower(static_cast<unsigned char>(s[q + 1]));
            return base == 'b' || base == 'h' || base == 'd' || base == 'o';
        }
        return false;
    };

    auto fmtSig = [&](const std::string& sig) -> std::string {
        if (isConstant(sig)) {
            if (sig == "0") return "1'0";
            if (sig == "1") return "1'1";
            // ILang 格式不需要基数符，二进制 N'bXXX → N'XXX
            size_t q = sig.find('\'');
            if (q != std::string::npos && q + 2 < sig.size()) {
                std::string prefix = sig.substr(0, q);
                char base = static_cast<char>(std::tolower(static_cast<unsigned char>(sig[q + 1])));
                std::string val = sig.substr(q + 2);
                if (base == 'b')
                    return prefix + "'" + val;
            }
            return sig;
        }
        return "\\" + sig;
    };

    ofs << "autoidx 1\n";
    for (const auto &m : d.modules) {
        ofs << "module \\" << m.name << "\n";
        for (const auto &w : m.wires) {
            // 跳过常量信号（它们不应作为 wire 声明）
            if (isConstant(w.name)) continue;
            ofs << "  wire width " << w.width << " \\" << w.name << "\n";
        }
        int cellIdx = 0;
        for (const auto &c : m.cells) {
            // assign 转换为直接 connect 语句
            if (c.type == "assign") {
                auto itL = c.connections.find("lhs");
                auto itR = c.connections.find("rhs");
                if (itL != c.connections.end() && itR != c.connections.end())
                    ofs << "  connect " << fmtSig(itL->second) << " " << fmtSig(itR->second) << "\n";
                continue;
            }
            std::string type = c.type;
            if (!type.empty() && type[0] != '$' && type[0] != '\\')
                type = "$" + type;
            ofs << "  cell " << type << " $cell_" << cellIdx++ << "\n";
            for (const auto &p : c.parameters)
                ofs << "    parameter " << p.first << " " << p.second << "\n";
            for (const auto &conn : c.connections) {
                std::string port = conn.first;
                if (!port.empty() && port[0] != '\\') port = "\\" + port;
                ofs << "    connect " << port << " " << fmtSig(conn.second) << "\n";
            }
            ofs << "  end\n";
        }
        ofs << "end\n\n";
    }
    ofs.close();
}