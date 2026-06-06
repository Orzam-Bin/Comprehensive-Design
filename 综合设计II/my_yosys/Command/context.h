#pragma once
#include "../Common/rtlil.h"
#include <memory>
#include <string>

class DesignContext {
public:
    static DesignContext& instance();

    // 存/取当前 design（拷贝）
    void setDesign(const RTLIL::Design& d);
    bool hasDesign() const;
    RTLIL::Design& getDesign(); // 若无 design 抛异常

    // 支持 golden / gate 两个槽位（用于等价性验证）
    void setGolden(const RTLIL::Design& d);
    void setGate(const RTLIL::Design& d);
    bool hasGolden() const;
    bool hasGate() const;
    RTLIL::Design& getGolden();
    RTLIL::Design& getGate();

    // 将 design 导出为简单 .il 文本（用于 equiv_check 导出）
    void saveDesignIL(const RTLIL::Design& d, const std::string& path) const;

private:
    DesignContext() = default;
    std::unique_ptr<RTLIL::Design> design_;
    std::unique_ptr<RTLIL::Design> golden_;
    std::unique_ptr<RTLIL::Design> gate_;
};