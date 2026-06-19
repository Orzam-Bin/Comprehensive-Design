#pragma once
#include "rtlil.h"
#include <ostream>
#include <string>
#include <cctype>

namespace RTLIL {

// 判断字符串是否为 Verilog 常量（纯十进制 或 N'B/H/D/O 格式）
inline bool isConstant(const std::string &s)
{
    if (s.empty()) return false;
    // 纯十进制数字
    bool allDigits = true;
    for (char c : s)
        if (!std::isdigit(static_cast<unsigned char>(c))) { allDigits = false; break; }
    if (allDigits) return true;
    // Verilog 格式: 位宽'基数值
    size_t q = s.find('\'');
    if (q != std::string::npos && q > 0 && q + 2 < s.size()) {
        for (size_t i = 0; i < q; i++)
            if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
        char base = std::tolower(static_cast<unsigned char>(s[q + 1]));
        return base == 'b' || base == 'h' || base == 'd' || base == 'o';
    }
    return false;
}

// ILang 信号格式化: 常量不加反斜杠，普通信号加 \ 前缀
inline std::string formatIlangSig(const std::string &sig)
{
    if (isConstant(sig)) {
        if (sig == "0") return "1'0";
        if (sig == "1") return "1'1";
        // 二进制 N'bXXX → N'XXX (ILang 不需要基数符)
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
}

// 将 Design 写入 ILang 格式到 ostream
// assign 类型的 cell 转换为 connect 语句（更符合 Yosys ILang 惯例）
inline void writeDesignIlang(std::ostream &os, const Design &design)
{
    os << "autoidx 1\n";
    for (const auto &mod : design.modules) {
        os << "module \\" << mod.name << "\n";
        for (const auto &w : mod.wires) {
            if (isConstant(w.name)) continue;  // 跳过常量信号
            os << "  wire width " << w.width << " \\" << w.name << "\n";
        }
        int cellIdx = 0;
        for (const auto &c : mod.cells) {
            // assign 转换为直接 connect 语句
            if (c.type == "assign") {
                auto itL = c.connections.find("lhs");
                auto itR = c.connections.find("rhs");
                if (itL != c.connections.end() && itR != c.connections.end())
                    os << "  connect " << formatIlangSig(itL->second)
                       << " " << formatIlangSig(itR->second) << "\n";
                continue;
            }
            std::string type = c.type;
            if (!type.empty() && type[0] != '$' && type[0] != '\\')
                type = "$" + type;
            os << "  cell " << type << " $cell_" << cellIdx++ << "\n";
            for (const auto &p : c.parameters)
                os << "    parameter " << p.first << " " << p.second << "\n";
            for (const auto &conn : c.connections) {
                std::string port = conn.first;
                if (!port.empty() && port[0] != '\\') port = "\\" + port;
                os << "    connect " << port << " " << formatIlangSig(conn.second) << "\n";
            }
            os << "  end\n";
        }
        os << "end\n\n";
    }
}

} // namespace RTLIL
