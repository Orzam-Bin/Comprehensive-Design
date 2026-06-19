#include "context.h"
#include "../Common/ilang.h"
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
    RTLIL::writeDesignIlang(ofs, d);
    ofs.close();
}