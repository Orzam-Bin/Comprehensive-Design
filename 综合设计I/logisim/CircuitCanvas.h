#pragma once
#include <wx/wx.h>
#include <wx/scrolwin.h>
#include <vector>
#include <wx/dcbuffer.h>
#include <wx/msgdlg.h>
#include <functional>

#include "component.h"
#include "ParamPanel.h"
#include "Netlist.h"

class CircuitCanvas : public wxScrolledWindow
{
public:
    // 访问元件和连线
    const std::vector<Component>& GetComponents() const { return m_components; }
    std::vector<Wire>& GetWires() { return m_wires; }

    enum ToolType { TOOL_SELECT, TOOL_POKE, TOOL_TEXT, TOOL_WIRE, TOOL_NONE };

    explicit CircuitCanvas(wxWindow* parent);
    void SetCurrentTool(ToolType tool);
    ToolType GetCurrentTool() const;

    void SetZoom(int pct);
    int GetZoom() const;
    void SetIconScale(double scale);
    double GetIconScale() const;

    // 元件管理函数
    void AddComponent(const Component& comp);
    void DeleteSelectedComponents();
    void DeleteAllComponents();
    void SelectAllComponents();
    void DeselectAllComponents();
    int GetSelectedCount() const;

    // 连线管理函数
    void DeleteSelectedWires();
    void DeleteAllWires();
    void SelectAllWires();
    void DeselectAllWires();

    // 复制粘贴功能
    void CopySelected();
    void Paste();
    void DuplicateSelected();

    using OnSelectionChangedFn = std::function<void(const wxString&)>;
    void StartPlacing(const wxString& compName);
    void RequestPlace(const wxString& compName);

    void SetOnSelectionChanged(OnSelectionChangedFn fn) { m_onSelectionChanged = fn; }

    // 网表相关方法
    void GenerateNetlist();
    void ShowNetlistInfo();
    void ExportToBookShelf();

    void UpdateWiresForComponent(Component* comp);

    void PropagateAllSignals();
    void UpdateAllWiresColor();
    void UpdateOutputPins();
protected:
    void OnPaint(wxPaintEvent&);
    void OnLeftDown(wxMouseEvent&);
    void OnLeftUp(wxMouseEvent&);
    void OnMouseMove(wxMouseEvent&);
    void OnRightDown(wxMouseEvent&);
    void OnKeyDown(wxKeyEvent&);
    void OnEnterWindow(wxMouseEvent&);
    void OnLeaveWindow(wxMouseEvent&);

private:
    bool SnapToPort(wxPoint& ioPos, Component*& outComp, int& outPinIdx);
    void UpdateCursor();
    void UpdateComponentAppearance(Component& comp);
    wxBitmap CreateInputPinBitmapForCanvas(int state);

    // 辅助函数
    wxPoint SnapToGrid(const wxPoint& p) const;
    wxPoint SnapPointToGrid(const wxPoint& p) const;
    std::vector<wxPoint> CalculateWireSegmentsWithSnap(const wxPoint& start, const wxPoint& end) const;

    // 连线辅助函数
    void StartWiring(const wxPoint& pos, Component* comp = nullptr, int pinIndex = -1);
    void StartWiring(const wxPoint& pos, Wire* wire = nullptr, int pinIndex = -1, bool mend=false);
    void UpdateWiring(const wxPoint& pos);
    void FinishWiring(const wxPoint& pos, Component* comp = nullptr, int pinIndex = -1);
    void CancelWiring();
    Component* FindComponentAt(const wxPoint& pos, int* pinIndex = nullptr);
    wxPoint GetPinPosition(const Component& comp, int pinIndex) const;
    std::vector<wxPoint> MakeWirePath(wxPoint start, wxPoint end, bool  startIsPort, bool  startIsLeft, bool  endIsPort, bool  endIsLeft);
    void ReRouteWiresFor(Component* comp);

    bool m_placingRequested = false;
    bool m_placingActive = false;
    Component m_previewComp;
    wxString m_placingName;
    std::vector<Component> m_components;
    std::vector<Wire> m_wires;

    int m_zoom = 100;
    double m_iconScale = 1.0;
    bool m_isDragging = false;
    wxPoint m_dragStartPos, m_dragOffset;
    ToolType m_currentTool = TOOL_SELECT;
    bool m_isPokeMode = false;
    bool m_reroutingForDrag = false;

    // 连线相关变量
    bool m_isWiring = false;
    bool m_needMend = false;
    bool m_isWiringFromSplit = false;
    wxPoint m_wireStartPos;
    Component* m_wireStartComponent = nullptr;
    Wire* m_wireStartWire = nullptr;
    int m_wireStartPin = -1;
    wxPoint m_wireEnd;
    wxPoint     m_dragWireStart;      // 记录按下时坐标
    Wire* m_dragEditingWire = nullptr; // 当前正在拖拽编辑的线
    bool  m_dragEditingEnd = true;    // true=拖终点 false=拖起点（预留）

    static constexpr int GRID = 12;
    OnSelectionChangedFn m_onSelectionChanged = nullptr;

    // 网表对象
    Netlist m_netlist;
    bool m_isContinuingWire = false;
    Wire* m_continuingWire = nullptr;
    int m_continuingEnd = 0; // 0: start, 1: end

    bool m_dragStartedOnWire = false;
    Wire* m_draggedWire = nullptr;
    wxPoint m_dragWirePoint;

    bool m_isBoxSelecting = false; // 是否处于框选模式
    bool m_isBoxSelected = false; //是否完成框选
    wxPoint m_boxSelectStart;     // 框选起始点
    wxPoint m_boxSelectEnd;       // 框选结束点
    wxPoint m_boxSelectTopLeft;


    // 添加方法声明
    void StartContinuingWire(Wire* wire, int endIndex, const wxPoint& pos);
    bool FindWireEndAtPoint(const wxPoint& pos, Wire** foundWire, int* endIndex);
    bool FindWireSegmentAtPoint(const wxPoint& pos, Wire** foundWire, int* segmentIndex, wxPoint* closestPoint);
    void SplitWireAtPoint(Wire* wire, int segmentIndex, const wxPoint& splitPoint);

    Wire* m_danglingWire = nullptr;
    void ConnectDanglingWireToComponent(Wire* danglingWire, Component* targetComponent, int targetPortIndex);

    // 复制粘贴相关
    std::vector<Component> m_copiedComponents;
    std::vector<Wire> m_copiedWires;
    wxPoint m_pasteOffset = wxPoint(20, 20); // 粘贴时的偏移量
    bool m_hasCopiedSelection = false;
    std::vector<wxString> GenerateNewUIDs(const std::vector<Component>& components);
    void UpdateWireUIDs(const std::vector<wxString>& oldUIDs, const std::vector<wxString>& newUIDs);
};