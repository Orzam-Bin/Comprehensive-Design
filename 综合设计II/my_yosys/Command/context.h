#pragma once
#include "../Common/rtlil.h"
#include <memory>
#include <string>

class DesignContext {
public:
    static DesignContext& instance();

    // 直接保存/获取已生成的 RTLIL
    void setDesign(const RTLIL::Design& d);
    bool hasDesign() const;
    RTLIL::Design& getDesign();

    // 保存源文件路径（可用于重编译/显示来源）
    void setSourceFile(const std::string& path);
    bool hasSourceFile() const;
    const std::string& getSourceFile() const;
    void clearSourceFile();

    // batch 模式（脚本执行时设为 true）：read_verilog 在 batch 时静默编译
    void setBatchMode(bool v);
    bool isBatchMode() const;

    // golden/gate 用于 equiv
    void setGolden(const RTLIL::Design& d);
    void setGate(const RTLIL::Design& d);
    bool hasGolden() const;
    bool hasGate() const;
    RTLIL::Design& getGolden();
    RTLIL::Design& getGate();

    void saveDesignIL(const RTLIL::Design& d, const std::string& path) const;

private:
    DesignContext() = default;
    std::unique_ptr<RTLIL::Design> design_;
    std::unique_ptr<RTLIL::Design> golden_;
    std::unique_ptr<RTLIL::Design> gate_;
    std::string sourceFilePath_;
    bool batchMode_ = false;
};