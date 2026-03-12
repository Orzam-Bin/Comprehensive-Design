#include "Netlist.h"
#include "Component.h"
#include <fstream>
#include <sstream>

Netlist::Netlist() {
    m_componentCounters["AND"] = 0;
    m_componentCounters["OR"] = 0;
    m_componentCounters["NOT"] = 0;
    m_componentCounters["NAND"] = 0;
    m_componentCounters["NOR"] = 0;
    m_componentCounters["XOR"] = 0;
    m_componentCounters["XNOR"] = 0;
    m_componentCounters["INPUT"] = 0;
    m_componentCounters["OUTPUT"] = 0;
    m_componentCounters["INPUT_PIN"] = 0;
    m_componentCounters["OUTPUT_PIN"] = 0;
}

bool Netlist::GenerateFromCircuit(const std::vector<Component>& components,
    const std::vector<Wire>& wires) {
    Clear();

    // 处理所有组件
    for (size_t i = 0; i < components.size(); ++i) {
        if (!ProcessComponent(components[i], i)) {
            wxLogError("Failed to process component: %s", components[i].name);
            return false;
        }
    }

    // 处理所有连线
    for (const auto& wire : wires) {
        if (!ProcessWire(wire)) {
            wxLogError("Failed to process wire");
            return false;
        }
    }

    return Validate();
}

bool Netlist::ProcessComponent(const Component& comp, int index) {
    NetlistNode node;
    node.name = GenerateUniqueName(comp.name.Upper());
    node.type = comp.name.Upper();
    node.position = comp.position;

    // 根据组件类型设置参数和引脚偏移
    if (comp.name == "Input Pin") {
        node.parameters["state"] = wxString::Format("%d", comp.state);
        // 输入引脚：输出在右侧
        node.outputs.push_back("out");
        node.parameters["out_offset_x"] = "24"; // 24×24区域的右侧
        node.parameters["out_offset_y"] = "12"; // 24×24区域的垂直中心
    }
    else if (comp.name == "Output Pin") {
        node.parameters["state"] = wxString::Format("%d", comp.state);
        // 输出引脚：输入在左侧
        node.inputs.push_back("in");
        node.parameters["in_offset_x"] = "0";  // 24×24区域的左侧
        node.parameters["in_offset_y"] = "12"; // 24×24区域的垂直中心
    }
    else {
        // 逻辑门处理
        for (const auto& port : comp.ports) {
            wxString pinName = port.isInput ?
                wxString::Format("in%d", port.id) :
                wxString::Format("out%d", port.id);

            if (port.isInput) {
                node.inputs.push_back(pinName);
                // 输入引脚在左侧
                node.parameters[pinName + "_offset_x"] = "0";
                node.parameters[pinName + "_offset_y"] = wxString::Format("%d", port.offset.y);
            }
            else {
                node.outputs.push_back(pinName);
                // 输出引脚在右侧
                node.parameters[pinName + "_offset_x"] = "80"; // 假设门宽度为80
                node.parameters[pinName + "_offset_y"] = wxString::Format("%d", port.offset.y);
            }
        }
    }

    m_nodes.push_back(node);
    return true;
}

bool Netlist::ProcessWire(const Wire& wire)
{
    if (wire.startComponentUID.IsEmpty() || wire.endComponentUID.IsEmpty())
        return false;   // 无效连线

    NetlistConnection connection;
    connection.sourceComponent = FindComponentName(wire.startComponentUID);
    connection.sourcePin = wxString::Format("out%d", wire.startPin);
    connection.targetComponent = FindComponentName(wire.endComponentUID);
    connection.targetPin = wxString::Format("in%d", wire.endPin);

    if (connection.sourceComponent.empty() || connection.targetComponent.empty())
        return false;

    m_connections.push_back(connection);
    return true;
}

wxString Netlist::GenerateUniqueName(const wxString& baseName) {
    wxString cleanName = baseName;
    cleanName.Replace(" ", "_");
    cleanName.Replace("-", "_");

    if (m_componentCounters.find(cleanName) != m_componentCounters.end()) {
        m_componentCounters[cleanName]++;
        return wxString::Format("%s_%d", cleanName, m_componentCounters[cleanName]);
    }

    m_componentCounters[cleanName] = 1;
    return wxString::Format("%s_1", cleanName);
}

wxString Netlist::FindComponentName(const wxString& uid) const
{
    if (uid.IsEmpty()) return "";

    for (const auto& node : m_nodes)
        if (node.position == wxPoint(-1, -1)) continue; // 跳过占位
        else if (node.parameters.count("uid") && node.parameters.at("uid") == uid)
            return node.name;

    // 兜底：按位置匹配（兼容旧文件）
    for (const auto& node : m_nodes)
        if (node.position == wxPoint(-1, -1)) continue;
        else if (node.position == wxPoint(0, 0)) continue; // 可再细化
        else return node.name; // 仅示例，可按需调整

    return "";
}

// BookShelf格式导出主函数
bool Netlist::ExportToBookShelf(const wxString& baseFilename) {
    if (m_nodes.empty()) {
        wxLogError("No netlist data available. Call GenerateFromCircuit first.");
        return false;
    }

    // 生成BookShelf数据
    GenerateBookShelfNodeData();
    GenerateBookShelfNetData();

    // 导出各个文件
    wxString nodesFile = baseFilename + ".nodes";
    wxString netsFile = baseFilename + ".nets";
    wxString plFile = baseFilename + ".pl";
    wxString auxFile = baseFilename + ".aux";

    bool success = true;
    success &= ExportToNodes(nodesFile);
    success &= ExportToNets(netsFile);
    success &= ExportToPl(plFile);
    success &= ExportToAux(auxFile);

    return success;
}

void Netlist::GenerateBookShelfNodeData() {
    m_bookShelfNodes.clear();

    // 定义标准单元尺寸（根据实际工艺库调整）
    const double STANDARD_CELL_WIDTH = 8.0;
    const double STANDARD_CELL_HEIGHT = 12.0;
    const double IO_CELL_WIDTH = 400.0;
    const double IO_CELL_HEIGHT = 320.0;

    for (const auto& node : m_nodes) {
        BookShelfNode bsNode;
        bsNode.name = node.name;
        bsNode.position = node.position;

        // 根据组件类型确定尺寸和是否为终端
        if (node.type == "INPUT_PIN" || node.type == "OUTPUT_PIN") {
            bsNode.width = IO_CELL_WIDTH;
            bsNode.height = IO_CELL_HEIGHT;
            bsNode.isTerminal = true;
        }
        else {
            // 逻辑门使用标准单元尺寸
            bsNode.width = STANDARD_CELL_WIDTH;
            bsNode.height = STANDARD_CELL_HEIGHT;
            bsNode.isTerminal = false;
        }

        m_bookShelfNodes.push_back(bsNode);
    }
}

void Netlist::GenerateBookShelfNetData() {
    m_bookShelfNets.clear();

    // 为每个连接创建网络
    std::map<wxString, std::vector<BookShelfPin>> netMap;

    for (const auto& connection : m_connections) {
        BookShelfPin pin;
        pin.nodeName = connection.targetComponent;
        pin.pinName = connection.targetPin;
        pin.direction = 'I'; // 目标组件通常是输入

        // 计算引脚偏移（简化实现，实际应从单元库获取）
        pin.offsetX = -0.5;
        pin.offsetY = -6.0;

        // 使用源组件作为网络名称
        wxString netName = connection.sourceComponent + "_" + connection.sourcePin;
        netMap[netName].push_back(pin);

        // 添加源引脚作为驱动
        BookShelfPin sourcePin;
        sourcePin.nodeName = connection.sourceComponent;
        sourcePin.pinName = connection.sourcePin;
        sourcePin.direction = 'O'; // 源组件是输出
        sourcePin.offsetX = -0.5;
        sourcePin.offsetY = -6.0;

        netMap[netName].push_back(sourcePin);
    }

    // 转换为BookShelfNet结构
    int netCounter = 1;
    for (const auto& pair : netMap) {
        BookShelfNet net;
        net.name = wxString::Format("n%d", netCounter++);
        net.degree = pair.second.size();
        net.pins = pair.second;
        m_bookShelfNets.push_back(net);
    }
}

bool Netlist::ExportToNodes(const wxString& filename) {
    std::ofstream file(filename.ToStdString());
    if (!file.is_open()) {
        return false;
    }

    // 写入文件头
    file << "UCLA nodes 1.0\n";
    file << "# Created by Logisim Netlist Exporter\n";
    file << "# NumNodes : " << m_bookShelfNodes.size() << "\n";

    // 统计终端数量
    int terminalCount = 0;
    for (const auto& node : m_bookShelfNodes) {
        if (node.isTerminal) terminalCount++;
    }

    file << "NumNodes : " << m_bookShelfNodes.size() << "\n";
    file << "NumTerminals : " << terminalCount << "\n";
    file << "\n";

    // 写入节点数据
    for (const auto& node : m_bookShelfNodes) {
        file << node.name.ToStdString() << " "
            << node.width << " " << node.height;
        if (node.isTerminal) {
            file << " terminal";
        }
        file << "\n";
    }

    file.close();
    return true;
}

bool Netlist::ExportToNets(const wxString& filename) {
    std::ofstream file(filename.ToStdString());
    if (!file.is_open()) {
        return false;
    }

    // 写入文件头
    file << "UCLA nets 1.0\n";
    file << "# Created by Logisim Netlist Exporter\n";

    // 计算总引脚数
    int totalPins = 0;
    for (const auto& net : m_bookShelfNets) {
        totalPins += net.degree;
    }

    file << "NumNets : " << m_bookShelfNets.size() << "\n";
    file << "NumPins : " << totalPins << "\n";
    file << "\n";

    // 写入网络数据
    for (const auto& net : m_bookShelfNets) {
        file << "NetDegree : " << net.degree << " " << net.name.ToStdString() << "\n";

        for (const auto& pin : net.pins) {
            file << "  " << pin.nodeName.ToStdString() << " "
                << pin.direction << " : "
                << pin.offsetX << " " << pin.offsetY << "\n";
        }
    }

    file.close();
    return true;
}

bool Netlist::ExportToPl(const wxString& filename) {
    std::ofstream file(filename.ToStdString());
    if (!file.is_open()) {
        return false;
    }

    // 写入文件头
    file << "UCLA pl 1.0\n";
    file << "# Created by Logisim Netlist Exporter\n";
    file << "\n";

    // 写入位置信息（简化实现，使用画布坐标）
    for (const auto& node : m_bookShelfNodes) {
        file << node.name.ToStdString() << " "
            << node.position.x << " " << node.position.y << " : "
            << (node.isTerminal ? "FIXED" : "PLACED") << "\n";
    }

    file.close();
    return true;
}

bool Netlist::ExportToAux(const wxString& filename) {
    std::ofstream file(filename.ToStdString());
    if (!file.is_open()) {
        return false;
    }

    // 写入辅助文件
    wxString baseName = filename.BeforeLast('.');
    file << "RowBasedPlacement : "
        << baseName.ToStdString() << ".nodes "
        << baseName.ToStdString() << ".nets "
        << baseName.ToStdString() << ".wts "
        << baseName.ToStdString() << ".pl "
        << baseName.ToStdString() << ".scl\n";

    file.close();
    return true;
}

void Netlist::Clear() {
    m_nodes.clear();
    m_connections.clear();
    m_bookShelfNodes.clear();
    m_bookShelfNets.clear();
    // 重置计数器
    for (auto& counter : m_componentCounters) {
        counter.second = 0;
    }
}

wxString Netlist::GetSummary() const {
    return wxString::Format("Nodes: %zu, Connections: %zu", m_nodes.size(), m_connections.size());
}

bool Netlist::Validate() const {
    for (const auto& connection : m_connections) {
        if (!ValidateConnection(connection)) {
            return false;
        }
    }
    return true;
}

bool Netlist::ValidateConnection(const NetlistConnection& connection) const {
    // 检查源组件是否存在
    bool sourceFound = false;
    bool targetFound = false;

    for (const auto& node : m_nodes) {
        if (node.name == connection.sourceComponent) {
            sourceFound = true;
        }
        if (node.name == connection.targetComponent) {
            targetFound = true;
        }
    }

    return sourceFound && targetFound;
}

std::vector<NetlistConnection> Netlist::FindConnections(const wxString& componentName) const {
    std::vector<NetlistConnection> result;

    for (const auto& connection : m_connections) {
        if (connection.sourceComponent == componentName ||
            connection.targetComponent == componentName) {
            result.push_back(connection);
        }
    }

    return result;
}