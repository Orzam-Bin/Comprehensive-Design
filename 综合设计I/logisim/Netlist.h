#pragma once

#include <wx/wx.h>
#include <vector>
#include <map>
#include <set>
#include <memory>
#include <fstream>

// 前向声明
class Component;
struct Wire;

// 网表节点
struct NetlistNode {
    wxString name;
    wxString type;
    std::vector<wxString> inputs;
    std::vector<wxString> outputs;
    std::map<wxString, wxString> parameters;
    wxPoint position;
};

// 网表连接
struct NetlistConnection {
    wxString sourceComponent;
    wxString sourcePin;
    wxString targetComponent;
    wxString targetPin;
};

// 网表类
class Netlist {
public:
    Netlist();

    // 从电路生成网表
    bool GenerateFromCircuit(const std::vector<Component>& components,
        const std::vector<Wire>& wires);

    // BookShelf格式导出
    bool ExportToBookShelf(const wxString& baseFilename);
    bool ExportToNodes(const wxString& filename);
    bool ExportToNets(const wxString& filename);
    bool ExportToPl(const wxString& filename);
    bool ExportToAux(const wxString& filename);

    // 清空网表
    void Clear();

    // 获取网表信息
    wxString GetSummary() const;

    // 验证网表
    bool Validate() const;

    // 查找连接
    std::vector<NetlistConnection> FindConnections(const wxString& componentName) const;

    // 获取所有节点
    std::vector<NetlistNode>& GetNodes() { return m_nodes; }

    // 获取所有连接
    std::vector<NetlistConnection>& GetConnections() { return m_connections; }

private:
    std::vector<NetlistNode> m_nodes;
    std::vector<NetlistConnection> m_connections;
    std::map<wxString, int> m_componentCounters;

    // BookShelf数据结构
    struct BookShelfNode {
        wxString name;
        double width;
        double height;
        bool isTerminal;
        wxPoint position;
    };

    struct BookShelfPin {
        wxString nodeName;
        wxString pinName;
        char direction; // 'I' or 'O'
        double offsetX;
        double offsetY;
    };

    struct BookShelfNet {
        wxString name;
        int degree;
        std::vector<BookShelfPin> pins;
    };

    std::vector<BookShelfNode> m_bookShelfNodes;
    std::vector<BookShelfNet> m_bookShelfNets;

    // 生成唯一组件名称
    wxString GenerateUniqueName(const wxString& baseName);

    // 处理组件
    bool ProcessComponent(const Component& comp, int index);

    // 处理连线
    bool ProcessWire(const Wire& wire);

    // 查找组件名称
    wxString FindComponentName(const wxString& uid) const;

    // 验证连接
    bool ValidateConnection(const NetlistConnection& connection) const;

    // BookShelf辅助函数
    void GenerateBookShelfNodeData();
    void GenerateBookShelfNetData();
};