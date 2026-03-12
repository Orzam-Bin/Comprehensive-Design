#include "CircuitCanvas.h"

// 前置声明：路径/线段与矩形相交检测（在文件末尾有实现）
static bool SegmentIntersectsRect(const wxPoint& a, const wxPoint& b, const wxRect& r);
static bool PathHitsAnyComponent(const std::vector<Component>& comps,
	const std::vector<wxPoint>& segs,
	const Component* startComp,
	const Component* endComp);

//构造函数
CircuitCanvas::CircuitCanvas(wxWindow* parent)
	: wxScrolledWindow(parent, wxID_ANY,
		wxDefaultPosition, wxDefaultSize,
		wxHSCROLL | wxVSCROLL | wxBORDER_SUNKEN)
{
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	SetBackgroundColour(*wxWHITE);
	SetVirtualSize(1600, 1600);
	SetScrollRate(20, 20);

	m_iconScale = 1.0;
	m_isDragging = false;
	m_dragStartPos = wxPoint(0, 0);
	m_currentTool = TOOL_SELECT;
	m_isPokeMode = false;
	m_isWiring = false;//连线
	m_zoom = 100;

	m_hasCopiedSelection = false;
	m_pasteOffset = wxPoint(20, 20);

	SetFocus();

	//事件绑定
	Bind(wxEVT_PAINT, &CircuitCanvas::OnPaint, this);
	Bind(wxEVT_LEFT_DOWN, &CircuitCanvas::OnLeftDown, this);
	Bind(wxEVT_LEFT_UP, &CircuitCanvas::OnLeftUp, this);
	Bind(wxEVT_MOTION, &CircuitCanvas::OnMouseMove, this);
	Bind(wxEVT_RIGHT_DOWN, &CircuitCanvas::OnRightDown, this);
	Bind(wxEVT_KEY_DOWN, &CircuitCanvas::OnKeyDown, this);
	Bind(wxEVT_ENTER_WINDOW, &CircuitCanvas::OnEnterWindow, this);
	Bind(wxEVT_LEAVE_WINDOW, &CircuitCanvas::OnLeaveWindow, this);
}


//工具函数
void CircuitCanvas::SetCurrentTool(ToolType tool)
{
	m_currentTool = tool;
	m_isPokeMode = (tool == TOOL_POKE);

	// 如果切换到其他工具，取消当前连线
	if (tool != TOOL_WIRE && m_isWiring) {
		CancelWiring();
	}

	UpdateCursor();
	Refresh();
}

CircuitCanvas::ToolType CircuitCanvas::GetCurrentTool() const
{
	return m_currentTool;
}


//缩放函数
void CircuitCanvas::SetZoom(int pct)
{
	m_zoom = pct < 25 ? 25 : pct > 400 ? 400 : pct;
	Refresh();
}

int CircuitCanvas::GetZoom() const
{
	return m_zoom;
}

void CircuitCanvas::SetIconScale(double scale)
{
	scale = wxClip(scale, 0.25, 4.0);
	if (scale == m_iconScale) return;
	m_iconScale = scale;
	for (auto& comp : m_components)
		comp.UpdateScaledBitmap(scale);
	Refresh();
}

double CircuitCanvas::GetIconScale() const
{
	return m_iconScale;
}


//元件管理函数
void CircuitCanvas::AddComponent(const Component& comp)
{
	m_components.push_back(comp);
	Refresh();
}

void CircuitCanvas::DeleteSelectedComponents()
{
	// 收集所有被选中的元件UID
	std::vector<wxString> deletedUIDs;
	for (const auto& c : m_components)
		if (c.selected)
			deletedUIDs.push_back(c.uid);

	// 删除元件
	m_components.erase(
		std::remove_if(m_components.begin(), m_components.end(),
			[](const Component& c) { return c.selected; }),
		m_components.end());

	// 删除与这些元件相关的所有连线
	m_wires.erase(
		std::remove_if(m_wires.begin(), m_wires.end(),
			[&deletedUIDs](const Wire& w) {
				return std::find(deletedUIDs.begin(), deletedUIDs.end(), w.startComponentUID) != deletedUIDs.end() ||
					std::find(deletedUIDs.begin(), deletedUIDs.end(), w.endComponentUID) != deletedUIDs.end();
			}),
		m_wires.end());

	m_isDragging = false;
	PropagateAllSignals(); // 删除后刷新元件状态
	Refresh();
}

void CircuitCanvas::DeleteAllComponents()
{
	m_components.clear();
	m_isDragging = false;
	for (auto& w : m_wires) w.inEditMode = false;
	m_wires.clear(); // 同时清空所有连线
	PropagateAllSignals(); // 删除后刷新元件状态
	Refresh();
}

void CircuitCanvas::SelectAllComponents()
{
	for (auto& c : m_components) c.selected = true;
	Refresh();
}

void CircuitCanvas::DeselectAllComponents()
{
	for (auto& c : m_components) c.selected = false;
	m_isDragging = false;
	Refresh();
}

int CircuitCanvas::GetSelectedCount() const
{
	return std::count_if(m_components.begin(), m_components.end(),
		[](const Component& c) { return c.selected; });
}


// 实现连线相关函数
void CircuitCanvas::StartWiring(const wxPoint& pos, Component* comp, int pinIndex)
{
	m_needMend = false;
	m_isWiringFromSplit = false;
	m_isWiring = true;
	m_wireStartPos = pos;
	m_wireStartComponent = comp;
	m_wireStartPin = pinIndex;

	// 设置连线光标
	SetCursor(wxCursor(wxCURSOR_CROSS));
}
void CircuitCanvas::StartWiring(const wxPoint& pos, Wire* wire, int pinIndex, bool mend)
{
	if (!mend) {
		m_needMend = false;
		m_isWiring = true;
		m_isWiringFromSplit = true;
		m_wireStartPos = pos;
		m_wireStartWire = wire;
		m_wireStartPin = pinIndex;
	}
	else {
		m_needMend = true;
		m_isWiring = true;
		m_isWiringFromSplit = false;
		m_wireStartPos = pos;
		m_wireStartWire = wire;
		m_wireStartPin = pinIndex;

	}
	// 设置连线光标
	SetCursor(wxCursor(wxCURSOR_CROSS));
}
void CircuitCanvas::UpdateWiring(const wxPoint& pos)
{
	if (m_isWiring) {
		// 这里可以添加连线预览的逻辑
		Refresh();
	}
}

void CircuitCanvas::FinishWiring(const wxPoint& rawEnd, Component* endComp, int endPin)
{
	if (!m_isWiring) return;

	wxPoint snappedEnd = SnapPointToGrid(rawEnd);

	Component* realEndComp = nullptr;
	int realEndPin = -1;
	bool isSnappedToPort = SnapToPort(snappedEnd, realEndComp, realEndPin);

	// 额外校验：如果终点不在端口且位于任意元件内部，禁止连线
	if (!isSnappedToPort) {
		for (const auto& comp : m_components) {
			if (comp.boundingBox.Contains(snappedEnd)) {
				wxMessageBox("线的终点不能在元件内部", "提示");
				CancelWiring();
				Refresh();
				return;
			}
		}
	}

	if (isSnappedToPort)
	{
		if (m_needMend) {
			Wire* tomendwire = m_wireStartWire;
			tomendwire->endPos = snappedEnd;
			tomendwire->endComponentUID = realEndComp ? realEndComp->uid : "";
			tomendwire->endPin = realEndPin;
			// 先计算路径
			auto segs = CalculateWireSegmentsWithSnap(tomendwire->startPos, tomendwire->endPos);
			// 校验路径是否穿过其它元件
			if (PathHitsAnyComponent(m_components, segs, m_wireStartComponent, realEndComp)) {
				wxMessageBox("连线不能穿过元件", "提示");
				// 恢复编辑状态但不提交更改
				CancelWiring();
				Refresh();
				return;
			}
			tomendwire->segments = segs;
			tomendwire->inEditMode = false;
			m_needMend = false;
			if (tomendwire == m_danglingWire && realEndComp) {
				m_danglingWire = nullptr;
			}
			// 更新该连线的颜色（基于新连接的起点/终点状态）
			UpdateWiresForComponent(m_wireStartComponent); // 若起点是元件引脚
			if (realEndComp) {
				UpdateWiresForComponent(realEndComp); // 若终点是元件引脚
			}
		}
		else {
			Wire newWire;
			newWire.startPos = SnapPointToGrid(m_wireStartPos);
			newWire.endPos = snappedEnd;
			newWire.input_port.isInput = true;
			newWire.input_port.state = 0;
			newWire.output_port.state = 0;
			newWire.output_port.isInput = false;
			newWire.startComponentUID = m_wireStartComponent ? m_wireStartComponent->uid : "";
			newWire.startPin = m_wireStartPin;
			newWire.endComponentUID = realEndComp ? realEndComp->uid : "";
			newWire.endPin = realEndPin;
			newWire.inEditMode = false;
			newWire.formerWire = nullptr;
			if (m_isWiringFromSplit) {
				newWire.formerWire = m_wireStartWire;
				newWire.input_port.state = newWire.formerWire->input_port.state;
				newWire.output_port.state = newWire.input_port.state;
				m_isWiringFromSplit = false;
			}
			// 更新该连线的颜色（基于新连接的起点/终点状态）
			UpdateWiresForComponent(m_wireStartComponent); // 若起点是元件引脚
			if (realEndComp) {
				UpdateWiresForComponent(realEndComp); // 若终点是元件引脚
			}
			// 先计算路径并校验
			auto segs = CalculateWireSegmentsWithSnap(newWire.startPos, newWire.endPos);
			if (PathHitsAnyComponent(m_components, segs, m_wireStartComponent, realEndComp)) {
				wxMessageBox("连线不能穿过元件", "提示");
				CancelWiring();
				Refresh();
				return;
			}
			newWire.segments = segs;

			m_wires.push_back(newWire);
			m_danglingWire = nullptr;
		}
	}
	else
	{
		if (m_needMend) {
			Wire* tomendwire = m_wireStartWire;
			tomendwire->endPos = snappedEnd;
			tomendwire->endComponentUID = realEndComp ? realEndComp->uid : "";
			tomendwire->endPin = realEndPin;
			auto segs = CalculateWireSegmentsWithSnap(tomendwire->startPos, tomendwire->endPos);
			// 终点悬空也不允许穿过其它元件
			if (PathHitsAnyComponent(m_components, segs, m_wireStartComponent, nullptr)) {
				wxMessageBox("连线不能穿过元件", "提示");
				CancelWiring();
				Refresh();
				return;
			}
			tomendwire->segments = segs;//可继续进一步增量
			tomendwire->inEditMode = false;
			m_needMend = false;
			if (tomendwire == m_danglingWire && realEndComp) {
				m_danglingWire = nullptr;
			}
			// 更新该连线的颜色（基于新连接的起点/终点状态）
			UpdateWiresForComponent(m_wireStartComponent); // 若起点是元件引脚
			if (realEndComp) {
				UpdateWiresForComponent(realEndComp); // 若终点是元件引脚
			}
		}
		else {
			Wire newWire;
			newWire.startPos = SnapPointToGrid(m_wireStartPos);
			newWire.endPos = snappedEnd;
			newWire.input_port.isInput = true;
			newWire.input_port.state = 0;
			newWire.output_port.state = 0;
			newWire.output_port.isInput = false;
			newWire.startComponentUID = m_wireStartComponent ? m_wireStartComponent->uid : "";
			newWire.startPin = m_wireStartPin;
			newWire.endComponentUID = ""; // 悬空
			newWire.endPin = -1;
			newWire.inEditMode = false;
			newWire.formerWire = nullptr;
			if (m_isWiringFromSplit) {
				newWire.formerWire = m_wireStartWire;
				newWire.input_port.state = newWire.formerWire->input_port.state;
				newWire.output_port.state = newWire.input_port.state;
				m_isWiringFromSplit = false;
			}
			// 重新传播所有信号（确保元件状态正确）
			PropagateAllSignals();
			// 更新该连线的颜色（基于新连接的起点/终点状态）
			UpdateWiresForComponent(m_wireStartComponent); // 若起点是元件引脚
			if (realEndComp) {
				UpdateWiresForComponent(realEndComp); // 若终点是元件引脚
			}
			auto segs = CalculateWireSegmentsWithSnap(newWire.startPos, newWire.endPos);
			if (PathHitsAnyComponent(m_components, segs, m_wireStartComponent, nullptr)) {
				wxMessageBox("连线不能穿过元件", "提示");
				CancelWiring();
				Refresh();
				return;
			}
			newWire.segments = segs;

			m_wires.push_back(newWire);
			m_danglingWire = &m_wires.back();
		}
	}
	if (m_continuingWire) m_continuingWire->inEditMode = false;

	PropagateAllSignals(); // 连线完成后刷新元件状态
	CancelWiring();
	Refresh();
}


void CircuitCanvas::CancelWiring()
{
	m_isWiring = false;
	m_isContinuingWire = false;
	m_continuingWire = nullptr;
	m_continuingEnd = -1;
	m_wireStartComponent = nullptr;
	m_wireStartPin = -1;
	m_isWiringFromSplit = false;
	m_needMend = false;
	m_wireStartComponent = nullptr;
	m_wireStartWire = nullptr;
	UpdateCursor();
	Refresh();
}

Component* CircuitCanvas::FindComponentAt(const wxPoint& pos, int* pinIndex)
{
	for (auto& comp : m_components) {
		if (comp.Contains(pos)) {
			// 这里可以添加引脚检测逻辑
			// 简单实现：返回元件和引脚索引0
			if (pinIndex) *pinIndex = 0;
			return &comp;
		}
	}
	return nullptr;
}

wxPoint CircuitCanvas::GetPinPosition(const Component& comp, int pinIndex) const
{
	if (pinIndex < 0 || pinIndex >= (int)comp.ports.size())
		return comp.position;          // 越界保护：回退到元件左上角

	const int GRID = 12;
	wxPoint raw = comp.position + comp.ports[pinIndex].offset;

	// 再吸一次网格，确保绝对对齐
	return SnapPointToGrid(raw);
}

// 添加连线管理函数
void CircuitCanvas::DeleteSelectedWires()
{
	m_wires.erase(
		std::remove_if(m_wires.begin(), m_wires.end(),
			[](const Wire& w) { return w.selected; }),
		m_wires.end());
	PropagateAllSignals(); // 删除后刷新元件状态
	Refresh();
}

void CircuitCanvas::DeleteAllWires()
{
	m_wires.clear();
	PropagateAllSignals(); // 删除后刷新元件状态
	Refresh();
}

void CircuitCanvas::SelectAllWires()
{
	for (auto& w : m_wires) w.selected = true;
	Refresh();
}

void CircuitCanvas::DeselectAllWires()
{
	for (auto& w : m_wires) w.selected = false;
	Refresh();
}

//事件处理函数
void CircuitCanvas::OnPaint(wxPaintEvent&)
{
	wxAutoBufferedPaintDC dc(this);
	DoPrepareDC(dc);

	double scale = m_zoom / 100.0;
	dc.SetUserScale(scale, scale);
	dc.Clear();

	// 绘制背景网格 
	dc.SetPen(*wxTRANSPARENT_PEN);
	dc.SetBrush(wxBrush(wxColour(180, 180, 180))); // 浅灰色
	const int grid = GRID;
	wxSize virt = GetVirtualSize();

	// 绘制所有网格点 - 统一使用较小的浅色点
	for (int x = 0; x < virt.x; x += grid) {
		for (int y = 0; y < virt.y; y += grid) {
			// 所有网格点都使用相同的较小浅色点
			dc.DrawRectangle(x - 1, y - 1, 2, 2);
		}
	}

	// 在绘制连线前：设置裁剪区域，排除所有元件的边界框
	{
		wxRegion clipRegion(wxRect(0, 0, virt.x, virt.y));
		for (const auto& comp : m_components) {
			if (comp.scaledBitmap.IsOk()) {
				// 排除元件占用区域
				clipRegion.Subtract(comp.boundingBox);
			}
		}
		// 使用RAII的裁剪器，作用域结束自动恢复
		wxDCClipper clip(dc, clipRegion);

		// 绘制连线（不会进入元件区域）
		for (const auto& wire : m_wires) {
			dc.SetPen(wxPen(wire.color, 2));

			// 绘制所有线段
			for (size_t i = 0; i < wire.segments.size() - 1; i++) {
				dc.DrawLine(wire.segments[i], wire.segments[i + 1]);
			}

			// 绘制连线端点
			if (!wire.segments.empty()) {
				dc.SetBrush(wxBrush(wxColour(100, 100, 100)));
				dc.SetPen(wxColour(100, 100, 100));
				for (const auto& j : wire.branchJuncs) {
					dc.DrawCircle(j, 2);
				}
			}
		}
	}

	// 然后绘制元件
	for (const auto& comp : m_components)
	{
		if (comp.scaledBitmap.IsOk())
		{
			dc.DrawBitmap(comp.scaledBitmap, comp.position, true);
			comp.DrawPort(dc);
			if (comp.selected)
			{
				// 绘制四个小正方形表示选中状态
				const int squareSize = 8;  // 小正方形的边长
				dc.SetPen(wxPen(*wxBLACK, 1.5));
				dc.SetBrush(wxBrush(*wxWHITE));

				// 左上角
				dc.DrawRectangle(comp.boundingBox.GetLeft() - squareSize / 2,
					comp.boundingBox.GetTop() - squareSize / 2,
					squareSize, squareSize);

				// 右上角
				dc.DrawRectangle(comp.boundingBox.GetRight() - squareSize / 2,
					comp.boundingBox.GetTop() - squareSize / 2,
					squareSize, squareSize);

				// 左下角
				dc.DrawRectangle(comp.boundingBox.GetLeft() - squareSize / 2,
					comp.boundingBox.GetBottom() - squareSize / 2,
					squareSize, squareSize);

				// 右下角
				dc.DrawRectangle(comp.boundingBox.GetRight() - squareSize / 2,
					comp.boundingBox.GetBottom() - squareSize / 2,
					squareSize, squareSize);
			}
		}
	}
	for (const auto& wire : m_wires) {
		if (wire.inEditMode && !wire.segments.empty()) {
			const int sq = 8;              // 小正方形边长
			dc.SetPen(wxPen(*wxBLACK, 1.5));
			dc.SetBrush(wxBrush(*wxWHITE));

			wxPoint start = wire.segments.front();
			wxPoint end = wire.segments.back();

			// 起点控制柄
			dc.DrawRectangle(start.x - sq / 2, start.y - sq / 2, sq, sq);
			// 终点控制柄
			dc.DrawRectangle(end.x - sq / 2, end.y - sq / 2, sq, sq);
		}
	}
	// 绘制文本元件（在顶层）
	for (const auto& comp : m_components)
	{
		if (comp.name == "Text")
		{
			comp.DrawText(dc);
		}
	}

	if (m_placingActive) {
		// 根据预览类型调用对应绘制
		if (m_previewComp.name == "Text") {
			m_previewComp.DrawText(dc);
		}
		else if (m_previewComp.scaledBitmap.IsOk()) {
			wxBitmap transp = m_previewComp.originalBitmap;
			dc.DrawBitmap(transp, m_previewComp.position, true);
		}
	}

	// 绘制进行中的连线（预览）- 带吸附的预览
	if (m_isWiring) {
		wxPoint currentMousePos = CalcUnscrolledPosition(ScreenToClient(wxGetMousePosition()));
		wxPoint snappedCurrent = SnapPointToGrid(currentMousePos);

		// 绘制吸附范围指示圆
		dc.SetPen(wxPen(wxColour(100, 100, 255), 1, wxPENSTYLE_DOT));
		dc.SetBrush(*wxTRANSPARENT_BRUSH);
		dc.DrawCircle(currentMousePos, 4);

		// 绘制从实际鼠标位置到吸附点的引导线
		if (currentMousePos != snappedCurrent) {
			dc.SetPen(wxPen(wxColour(150, 150, 255), 1, wxPENSTYLE_DOT));
			dc.DrawLine(currentMousePos, snappedCurrent);
		}

		// 绘制预览折线（带吸附）
		std::vector<wxPoint> previewSegments = CalculateWireSegmentsWithSnap(m_wireStartPos, snappedCurrent);
		dc.SetPen(wxPen(*wxBLACK, 2));

		for (size_t i = 0; i < previewSegments.size() - 1; i++) {
			dc.DrawLine(previewSegments[i], previewSegments[i + 1]);
		}
	}

	if (m_isBoxSelecting)
	{
		dc.SetPen(wxPen(*wxBLUE, 2, wxPENSTYLE_DOT));
		dc.SetBrush(*wxTRANSPARENT_BRUSH);

		wxRect selectRect(m_boxSelectStart, m_boxSelectEnd);
		// 确保矩形的左上角和右下角的坐标是正确的
		if (selectRect.GetWidth() < 0) {
			selectRect.SetX(selectRect.GetX() + selectRect.GetWidth());
			selectRect.SetWidth(-selectRect.GetWidth());
		}
		if (selectRect.GetHeight() < 0) {
			selectRect.SetY(selectRect.GetY() + selectRect.GetHeight());
			selectRect.SetHeight(-selectRect.GetHeight());
		}
		dc.DrawRectangle(selectRect);
	}
}

void CircuitCanvas::RequestPlace(const wxString& compName)
{
	m_placingName = compName;
	m_placingRequested = true;
	m_placingActive = false;   // 还没进画布
	SetCurrentTool(TOOL_NONE);
	SetCursor(wxCursor(wxCURSOR_CROSS));
}

void CircuitCanvas::OnLeftDown(wxMouseEvent& evt)
{
	// 统一计算逻辑坐标（只算一次，避免冗余和偏差）
	wxPoint logicPos = CalcUnscrolledPosition(evt.GetPosition());

	for (auto& w : m_wires) {
		if (!w.inEditMode || w.segments.empty()) continue;
		const int tol = 6;
		wxPoint end = w.segments.back();          // 终点手柄
		if (wxRect(end.x - tol, end.y - tol, 2 * tol, 2 * tol).Contains(logicPos))
		{
			m_dragEditingWire = &w;        // 哪根线
			m_dragEditingEnd = true;      // true=改终点 false=改起点（以后扩）
			m_dragStartPos = logicPos;  // 鼠标按下位置（用来算 delta）
		}
	}

	

	for (auto& w : m_wires) w.inEditMode = false;

	if (m_placingActive)
	{
		m_previewComp.position = SnapToGrid(logicPos);
		m_previewComp.boundingBox.SetPosition(m_previewComp.position);

		// 先将元件添加到画布中，使其成为一个“真实”的元件
		m_components.push_back(m_previewComp);
		Component* newlyAddedComponent = &m_components.back();

		bool isConnected = false;

		// 检查是否存在悬空线，并且新放置的元件可以连接
		if (m_danglingWire && !m_previewComp.ports.empty())
		{
			wxPoint wireEndPos = m_danglingWire->endPos;
			int closestPortIndex = -1;
			int minDistanceSquared = INT_MAX;

			for (size_t i = 0; i < m_previewComp.ports.size(); ++i)
			{
				wxPoint portAbsolutePos = m_previewComp.position + m_previewComp.ports[i].scaledOffset;
				int dx = portAbsolutePos.x - wireEndPos.x;
				int dy = portAbsolutePos.y - wireEndPos.y;
				int distanceSquared = dx * dx + dy * dy;

				if (distanceSquared < minDistanceSquared)
				{
					minDistanceSquared = distanceSquared;
					closestPortIndex = i;
				}
			}

			const int SNAP_DISTANCE_SQUARED = 6 * 6;
			if (closestPortIndex != -1 && minDistanceSquared < SNAP_DISTANCE_SQUARED)
			{
				// 调用专门的连接函数来完成所有工作
				ConnectDanglingWireToComponent(m_danglingWire, newlyAddedComponent, closestPortIndex);
				isConnected = true;
				if (!m_wires.empty())
				{
					Wire& lastWire = m_wires.back();
				}
			}
		}

		// 如果没有发生连接，则需要手动触发一次状态更新和重绘
		if (!isConnected)
		{
			Refresh();
		}

		// 收尾工作
		m_placingActive = false;
		m_placingRequested = false;
		SetCurrentTool(TOOL_SELECT);
		return;
	}

	if (m_currentTool == TOOL_TEXT)
	{
		wxString text = wxGetTextFromUser("请输入文本", "提示", "", this);
		if (!text.IsEmpty())
		{
			Component tc = Component::CreateComponent("Text", text);
			tc.position = SnapToGrid(logicPos);
			tc.boundingBox.SetPosition(tc.position);
			for (auto& c : m_components) c.selected = false;
			tc.selected = true;
			m_components.push_back(tc);
			SetCurrentTool(TOOL_SELECT);
			Refresh();
		}
		return; // 不再处理其他工具逻辑
	}

	if (m_isPokeMode)
	{
		for (auto& comp : m_components)
			if (comp.Contains(logicPos))
			{
				if (comp.name == "Input Pin")
				{
					comp.ToggleState();
					UpdateComponentAppearance(comp);
					UpdateWiresForComponent(&comp);

					// 添加信号传播
					comp.PropagateSignal(m_components, m_wires);
					UpdateAllWiresColor();

					Refresh();
				}
				else {
					wxMessageBox("poke工具只适用输入元件", "提示");
				}
			}
		evt.Skip();
		return;
	}

	if (m_currentTool == TOOL_SELECT)
	{
		// 【第一步：优先判断是否点击线条 → 选中线条（核心修复）】
		Wire* hit_Wire = nullptr;
		int segIdx = -1;
		wxPoint closest;
		// 正确传参：&hit_Wire 是 Wire** 类型，匹配函数参数要求
		if (FindWireSegmentAtPoint(logicPos, &hit_Wire, &segIdx, &closest))
		{
			if (hit_Wire->inEditMode == false) {
				DeselectAllComponents();          // 清除所有元件选中状态
				for (auto& ww : m_wires) ww.inEditMode = false; // 取消其他线的编辑模式
				hit_Wire->inEditMode = true;       // 仅当前点击的线进入编辑模式
				Refresh();                        // 立即重绘，显示线条控制柄
				return;                           // 选中线条后退出，不执行后续逻辑
			}
		}

		// 【第二步：判断是否点中端口 → 进入连线模式】（原逻辑不变）
		int hitPort = -1;
		Component* hitComp = nullptr;
		for (auto& comp : m_components)
			if (comp.PortHit(logicPos, hitPort)) {
				hitComp = &comp;
				break;
			}

		if (hitComp) {
			wxPoint snappedPos = SnapToGrid(logicPos);
			StartWiring(snappedPos, hitComp, hitPort);
			return; // 进入连线状态，不再处理其他逻辑
		}
		// 【第三步：检查连线端点（继续连线）】（原逻辑不变）
		Wire* hitWire = nullptr;
		int hitEndIndex = -1;
		if (FindWireEndAtPoint(logicPos, &hitWire, &hitEndIndex)) {
			StartContinuingWire(hitWire, hitEndIndex, logicPos);
			return;
		}

		// 【第四步：检查连线线段（分割连线）】（原逻辑不变）
		Wire* segmentWire = nullptr;
		int segmentIndex = -1;
		wxPoint closestPoint;
		if (FindWireSegmentAtPoint(logicPos, &segmentWire,
			&segmentIndex, &closestPoint))
		{
			// 仅记录状态，不立即分裂
			m_dragStartedOnWire = true;
			m_draggedWire = segmentWire;
			m_dragWireStart = logicPos;
			return;               // 先不做任何事，等鼠标移动或抬起
		}

		/* 4. 判断是否点中已选中内容，进入整体拖动 */
		bool hitSelected = false;
		for (const auto& comp : m_components) {
			if (comp.selected && comp.Contains(logicPos)) {
				hitSelected = true;
				break;
			}
		}
		if (!hitSelected) {
			for (const auto& wire : m_wires) {
				if (wire.selected && wire.Contains(logicPos)) {
					hitSelected = true;
					break;
				}
			}
		}

		if (hitSelected) {
			m_isDragging = true;
			m_dragStartPos = logicPos;
			return; // 进入整体拖动
		}

		/* 5. 否则取消所有选中，进入新的框选 */
		for (auto& c : m_components) c.selected = false;
		for (auto& w : m_wires) w.selected = false;
		m_isBoxSelecting = true;
		m_boxSelectStart = logicPos;
		m_boxSelectEnd = logicPos;
		SetCursor(wxCursor(wxCURSOR_CROSS));

		Refresh();
	}
}

void CircuitCanvas::OnLeftUp(wxMouseEvent& evt)
{
	if (m_dragEditingWire) {
		wxPoint rawEnd = CalcUnscrolledPosition(evt.GetPosition());
		wxPoint snappedEnd = SnapPointToGrid(rawEnd);

		Component* tgtComp = nullptr;
		int        tgtPin = -1;
		bool       snapped = SnapToPort(snappedEnd, tgtComp, tgtPin);

		// 真正写回
		m_dragEditingWire->endPos = snapped ? snappedEnd : rawEnd;
		m_dragEditingWire->endComponentUID = snapped ? tgtComp->uid : "";
		m_dragEditingWire->endPin = snapped ? tgtPin : -1;
		m_dragEditingWire->segments =
			CalculateWireSegmentsWithSnap(m_dragEditingWire->startPos,
				m_dragEditingWire->endPos);

		if (tgtComp) UpdateWiresForComponent(tgtComp);

		// 清标记
		m_dragEditingWire = nullptr;
		Refresh();
		return;
	}
	if (m_isWiring) {
		// 如果处于连线模式，完成连线操作
		FinishWiring(CalcUnscrolledPosition(evt.GetPosition()), nullptr, -1);
		return;
	}

	if (m_isBoxSelecting) {
		// 如果处于框选模式，处理框选结束逻辑
		m_isBoxSelecting = false;
		SetCursor(wxCursor(wxCURSOR_ARROW)); // 恢复默认光标样式

		// 获取框选区域
		wxRect selectRect(m_boxSelectStart, m_boxSelectEnd);
		// 确保矩形的左上角和右下角的坐标是正确的
		if (selectRect.GetWidth() < 0) {
			selectRect.SetX(selectRect.GetX() + selectRect.GetWidth());
			selectRect.SetWidth(-selectRect.GetWidth());
		}
		if (selectRect.GetHeight() < 0) {
			selectRect.SetY(selectRect.GetY() + selectRect.GetHeight());
			selectRect.SetHeight(-selectRect.GetHeight());
		}

		// 选中框选区域内的元件
		for (auto& comp : m_components) {
			comp.selected = selectRect.Intersects(comp.boundingBox);
		}

		// 选中框选区域内的线
		for (auto& wire : m_wires) {
			for (const auto& segment : wire.segments) {
				if (selectRect.Contains(segment)) {
					wire.selected = true;
					break;
				}
			}
		}
		int minX = INT_MAX, minY = INT_MAX;
		for (const auto& comp : m_components) {
			if (comp.selected) {
				minX = std::min(minX, comp.boundingBox.GetLeft());
				minY = std::min(minY, comp.boundingBox.GetTop());
			}
		}
		for (const auto& wire : m_wires) {
			if (wire.selected) {
				for (const auto& seg : wire.segments) {
					minX = std::min(minX, seg.x);
					minY = std::min(minY, seg.y);
				}
			}
		}

		m_boxSelectTopLeft = wxPoint(minX, minY);
		m_isBoxSelected = true;

		Refresh();
		return;
	}

	if (m_isDragging) {
		// 原有拖拽结束逻辑
		m_isDragging = false;
		for (auto& comp : m_components) {
			if (comp.selected) {
				comp.position = SnapToGrid(comp.position);
				comp.boundingBox.SetPosition(comp.position);
			}
		}
		Refresh();
	}

	if (m_dragStartedOnWire) {
		// 如果正在拖动连线，结束拖动
		m_dragStartedOnWire = false;
	}

	evt.Skip();
}

void CircuitCanvas::OnMouseMove(wxMouseEvent& evt)
{
	if (m_dragStartedOnWire && !m_isWiring)
	{
		wxPoint now = CalcUnscrolledPosition(evt.GetPosition());
		if (wxPoint(now - m_dragWireStart).x *
			wxPoint(now - m_dragWireStart).x +
			wxPoint(now - m_dragWireStart).y *
			wxPoint(now - m_dragWireStart).y >= 6 * 6)
		{
			// 真正开始拉线
			wxPoint closestPoint;
			int   idx;

			bool dosplit = FindWireSegmentAtPoint(m_dragWireStart, &m_draggedWire, &idx, &closestPoint);
			// 判断拉线起点是否为已有线段的终点
			int dx = closestPoint.x - m_draggedWire->endPos.x;
			int dy = closestPoint.y - m_draggedWire->endPos.y;
			int distanceSquared = dx * dx + dy * dy;

			// 容错范围：8px（可根据需求调整），这里用平方值避免浮点运算
			const int TOLERANCE_SQUARED = 4 * 4; // 容错范围的平方
			bool isEndPoint = (distanceSquared <= TOLERANCE_SQUARED);
			if (isEndPoint) {
				wxPoint splitPos = SnapPointToGrid(closestPoint);
				StartWiring(splitPos, m_draggedWire, -1, true);
			}
			else if (dosplit)
			{
				wxPoint splitPos = SnapPointToGrid(closestPoint);

				// 1. 分裂连线
				SplitWireAtPoint(m_draggedWire, idx, splitPos);

				// 2. 从分裂点继续拉线
				StartWiring(splitPos, m_draggedWire, -1, false);
			}
			m_dragStartedOnWire = false;
		}
	}
	if (m_placingActive)
	{
		wxPoint logicPos = CalcUnscrolledPosition(evt.GetPosition());
		m_previewComp.position = SnapToGrid(logicPos);
		wxPoint mousePos = CalcUnscrolledPosition(evt.GetPosition());
		wxPoint snappedPos = SnapToGrid(mousePos);

		// 吸附逻辑：如果有悬空线，检查是否需要吸附
		if (m_danglingWire)
		{
			wxPoint wireEnd = m_danglingWire->endPos;
			int bestPort = -1;
			int minDist = INT_MAX;

			// 遍历新元件的所有端口，找最近的端口
			for (size_t i = 0; i < m_previewComp.ports.size(); ++i)
			{
				wxPoint portPos = snappedPos + m_previewComp.ports[i].scaledOffset;
				int dist = (portPos.x - wireEnd.x) * (portPos.x - wireEnd.x) +
					(portPos.y - wireEnd.y) * (portPos.y - wireEnd.y);

				if (dist < minDist)
				{
					minDist = dist;
					bestPort = i;
				}
			}

			// 如果最近端口距离 < 8px，吸附到悬空线末端
			if (bestPort != -1 && minDist < 64)
			{
				wxPoint portOffset = m_previewComp.ports[bestPort].scaledOffset;
				m_previewComp.position = wireEnd - portOffset; // 调整元件位置
				m_previewComp.position = SnapToGrid(m_previewComp.position); // 保持网格对齐
			}
		}

		// 更新预览元件的 bounding box
		if (m_previewComp.scaledBitmap.IsOk())
			m_previewComp.boundingBox = wxRect(m_previewComp.position,
				m_previewComp.scaledBitmap.GetSize());
		else if (m_previewComp.name == "Text")
		{
			wxMemoryDC dc;
			dc.SetFont(wxFont(12, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
			wxSize sz = dc.GetTextExtent(m_previewComp.text);
			m_previewComp.boundingBox = wxRect(m_previewComp.position, sz);
		}

		Refresh();
		return;
	}
	if (m_isWiring) {
		m_wireEnd = CalcUnscrolledPosition(evt.GetPosition());
		Refresh(false);                    // 实时画橡皮筋
		return;
	}
	if (m_isBoxSelecting) // 框选模式
	{
		m_boxSelectEnd = CalcUnscrolledPosition(evt.GetPosition());
		Refresh(); // 刷新画布以绘制框选区域
		return;
	}
	if (m_dragEditingWire) {
		wxPoint cur = CalcUnscrolledPosition(evt.GetPosition());
		// 直接改终点
		if (m_dragEditingEnd) {
			m_dragEditingWire->endPos = cur;          // 先给裸坐标，保证实时
			m_dragEditingWire->segments =
				CalculateWireSegmentsWithSnap(m_dragEditingWire->startPos, cur);
		}
		Refresh(false);
		return;   // 吃掉事件，不再触发其它拖动
	}
	if (m_isDragging && evt.Dragging() && evt.LeftIsDown())
	{
		wxPoint logicPos = CalcUnscrolledPosition(evt.GetPosition());
		wxPoint delta = logicPos - m_dragStartPos;
		if (delta.x != 0 || delta.y != 0)
		{
			for (auto& comp : m_components)
				if (comp.selected)
				{
					comp.position += delta;
					comp.boundingBox.SetPosition(comp.position);
				}

			for (auto& wire : m_wires)
				if (wire.selected)
				{
					wire.startPos += delta;
					wire.endPos += delta;
					for (auto& p : wire.segments) p += delta;
				}

			for (auto& comp : m_components) {
				if (comp.selected)
					ReRouteWiresFor(&comp);
			}
			m_dragStartPos = logicPos;
			Refresh();
		}
	}
	evt.Skip();
}


void CircuitCanvas::OnRightDown(wxMouseEvent& evt)
{
	wxPoint logicPos = CalcUnscrolledPosition(evt.GetPosition());

	// 检查是否点击了元件或连线
	bool hitComponent = false;
	bool hitWire = false;

	for (auto& comp : m_components) {
		if (comp.Contains(logicPos)) {
			hitComponent = true;
			// 如果点击的元件没有被选中，则选中它
			if (!comp.selected) {
				DeselectAllComponents();
				DeselectAllWires();
				comp.selected = true;
			}
			break;
		}
	}

	if (!hitComponent) {
		for (auto& wire : m_wires) {
			if (wire.Contains(logicPos)) {
				hitWire = true;
				// 如果点击的连线没有被选中，则选中它
				if (!wire.selected) {
					DeselectAllComponents();
					DeselectAllWires();
					wire.selected = true;
				}
				break;
			}
		}
	}

	wxMenu menu;

	// 如果有选中内容，显示复制/粘贴选项
	if (GetSelectedCount() > 0) {
		menu.Append(7005, "复制\tCtrl+C");
		menu.Append(7006, "剪切\tCtrl+X");
		menu.Append(7007, "粘贴\tCtrl+V");
		menu.Append(7008, "重复\tCtrl+D");
		menu.AppendSeparator();
	}

	if (hitWire) {
		menu.Append(7004, "删除连线\tDelete");
	}
	else {
		menu.Append(7001, "删除选中元件\tDelete");
		menu.Append(7002, "删除全部元件");
		menu.AppendSeparator();
		menu.Append(7003, "取消选中\tEsc");
	}

	menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { DeleteSelectedComponents(); DeleteSelectedWires(); }, 7001);
	menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { DeleteAllComponents(); m_wires.clear(); }, 7002);
	menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { DeselectAllComponents(); DeselectAllWires(); }, 7003);
	menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { DeleteSelectedWires(); }, 7004);

	// 绑定新的复制粘贴菜单项
	menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { CopySelected(); }, 7005);
	menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		CopySelected();
		DeleteSelectedComponents();
		DeleteSelectedWires();
		}, 7006);
	menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { Paste(); }, 7007);
	menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { DuplicateSelected(); }, 7008);

	PopupMenu(&menu);
	evt.Skip();
}


void CircuitCanvas::OnKeyDown(wxKeyEvent& evt)
{
	switch (evt.GetKeyCode())
	{
	case WXK_DELETE:
	case WXK_BACK:
		// 删除选中的元件和连线
		DeleteSelectedComponents();
		DeleteSelectedWires();
		break;
	case 'A':
		if (evt.ControlDown()) {
			SelectAllComponents();
			SelectAllWires();
		}
		break;
	case 'C':
		if (evt.ControlDown()) {
			CopySelected();
			return;
		}
		break;
	case 'V':
		if (evt.ControlDown()) {
			Paste();
			return;
		}
		break;
	case 'X':
		if (evt.ControlDown()) {
			// 剪切：复制后删除
			CopySelected();
			DeleteSelectedComponents();
			DeleteSelectedWires();
			return;
		}
		break;
	case 'D':
		if (evt.ControlDown()) {
			DuplicateSelected();
			return;
		}
		break;
	case WXK_ESCAPE:
		DeselectAllComponents();
		DeselectAllWires();
		if (m_isWiring) {
			CancelWiring();
		}
		m_isDragging = false;
		for (auto& w : m_wires) w.inEditMode = false;
		break;
	}
	evt.Skip();
}
void CircuitCanvas::OnEnterWindow(wxMouseEvent& evt)
{
	if (m_placingRequested)          // 只有在请求放置状态
	{
		m_placingActive = true;    // 开始预览
		m_previewComp = Component::CreateComponent(m_placingName, "");
	}
	UpdateCursor();
	evt.Skip();
}

void CircuitCanvas::OnLeaveWindow(wxMouseEvent& evt)
{
	if (m_placingActive)
	{
		m_placingActive = false;     // 离开画布就停止预览
		Refresh();
	}
	SetCursor(wxCursor(wxCURSOR_ARROW));
	evt.Skip();
}


//辅助函数
void CircuitCanvas::UpdateCursor()
{
	if (m_isPokeMode) {
		SetCursor(wxCursor(wxCURSOR_HAND));
	}
	else if (m_currentTool == TOOL_WIRE || m_isWiring) {
		// 连线模式下使用十字光标
		SetCursor(wxCursor(wxCURSOR_CROSS));
	}
	else {
		SetCursor(wxCursor(wxCURSOR_ARROW));
	}
}

void CircuitCanvas::UpdateComponentAppearance(Component& comp)
{
	if (comp.name == "Input Pin")
	{
		comp.originalBitmap = CreateInputPinBitmapForCanvas(comp.state);
		comp.UpdateScaledBitmap(comp.scale);
	}
}

wxBitmap CircuitCanvas::CreateInputPinBitmapForCanvas(int state)
{
	const int BASE = 24;
	wxBitmap bmp(BASE, BASE);
	wxMemoryDC dc;
	dc.SelectObject(bmp);
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	dc.SetPen(*wxBLACK_PEN);
	dc.SetBrush(*wxTRANSPARENT_BRUSH);
	dc.DrawRectangle(0, 0, BASE, BASE);

	wxColour innerClr = state ? wxColour(0, 255, 0) : wxColour(0, 180, 0);
	dc.SetPen(wxPen(innerClr, 1));
	dc.SetBrush(wxBrush(innerClr));
	dc.DrawCircle(BASE / 2, BASE / 2, BASE / 2 - 3);

	dc.SetTextForeground(*wxWHITE);
	int fontSize = BASE * 13 / 24;
	dc.SetFont(wxFont(fontSize, wxFONTFAMILY_DEFAULT,
		wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
	wxString txt = state ? "1" : "0";
	wxCoord tw, th;
	dc.GetTextExtent(txt, &tw, &th);
	dc.DrawText(txt, (BASE - tw) / 2, (BASE - th) / 2);

	dc.SelectObject(wxNullBitmap);
	return bmp;
}

wxPoint CircuitCanvas::SnapToGrid(const wxPoint& p) const
{
	int x = GRID * ((p.x + GRID / 2) / GRID);
	int y = GRID * ((p.y + GRID / 2) / GRID);
	return wxPoint(x, y);
}

// 新增：专门用于点吸附的函数
wxPoint CircuitCanvas::SnapPointToGrid(const wxPoint& p) const
{
	return SnapToGrid(p);
}

// 新增：计算带吸附的连线路径
std::vector<wxPoint> CircuitCanvas::CalculateWireSegmentsWithSnap(const wxPoint& start,
	const wxPoint& end) const
{
	return const_cast<CircuitCanvas*>(this)->MakeWirePath(start, end, false, false, false, false);
}

void CircuitCanvas::StartPlacing(const wxString& compName)
{
	m_placingName = compName;   // 只记录要放的元件
	m_placingRequested = true;       // 标记"已请求放置"
	m_placingActive = false;      // 还没进画布，不预览
	SetCurrentTool(TOOL_NONE);       // 禁用其他工具
	SetCursor(wxCursor(wxCURSOR_CROSS));
}

//网表
void CircuitCanvas::GenerateNetlist() {
	if (m_netlist.GenerateFromCircuit(m_components, m_wires)) {
		wxString summary = m_netlist.GetSummary();
		wxMessageBox(wxString::Format("网表生成成功!\n%s", summary),
			"网表信息", wxOK | wxICON_INFORMATION);
	}
	else {
		wxMessageBox("网表生成失败!", "错误", wxOK | wxICON_ERROR);
	}
}

void CircuitCanvas::ShowNetlistInfo() {
	if (!m_netlist.GenerateFromCircuit(m_components, m_wires)) {
		wxMessageBox("无法生成网表!", "错误", wxOK | wxICON_ERROR);
		return;
	}

	wxString info = "网表信息:\n\n";
	info += m_netlist.GetSummary() + "\n\n";

	info += "组件列表:\n";
	for (const auto& node : m_netlist.GetNodes()) {
		info += wxString::Format("- %s (%s)\n", node.name, node.type);
	}

	info += "\n连接列表:\n";
	for (const auto& conn : m_netlist.GetConnections()) {
		info += wxString::Format("- %s.%s -> %s.%s\n",
			conn.sourceComponent, conn.sourcePin,
			conn.targetComponent, conn.targetPin);
	}

	wxMessageBox(info, "网表详情", wxOK | wxICON_INFORMATION);
}


void CircuitCanvas::ExportToBookShelf() {
	// 确保有元件可以导出
	if (m_components.empty()) {
		wxMessageBox("没有元件可以导出!", "警告", wxOK | wxICON_WARNING);
		return;
	}

	wxFileDialog saveFileDialog(this, "导出BookShelf格式", "", "circuit",
		"BookShelf files (*.aux)|*.aux|All files (*.*)|*.*",
		wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

	if (saveFileDialog.ShowModal() == wxID_CANCEL) {
		return;
	}

	wxString filename = saveFileDialog.GetPath();
	if (filename.EndsWith(".aux")) {
		filename = filename.BeforeLast('.');
	}

	// 生成网表 - 这里传入 m_components 和 m_wires
	if (!m_netlist.GenerateFromCircuit(m_components, m_wires)) {
		wxMessageBox("无法生成网表，请检查电路连接!", "错误", wxOK | wxICON_ERROR);
		return;
	}

	// 导出BookShelf格式
	if (m_netlist.ExportToBookShelf(filename)) {
		wxString message = "BookShelf格式导出成功!\n生成的文件:\n";
		message += filename + ".aux\n";
		message += filename + ".nodes\n";
		message += filename + ".nets\n";
		message += filename + ".pl\n";

		wxMessageBox(message, "导出成功", wxOK | wxICON_INFORMATION);
	}
	else {
		wxMessageBox("BookShelf格式导出失败!", "错误", wxOK | wxICON_ERROR);
	}
}
// 继续连线端点检测（如果还没有实现的话）
bool CircuitCanvas::FindWireEndAtPoint(const wxPoint& pos, Wire** foundWire, int* endIndex)
{
	const int tolerance = 8;

	for (auto& wire : m_wires) {
		if (abs(pos.x - wire.startPos.x) <= tolerance && abs(pos.y - wire.startPos.y) <= tolerance) {
			*foundWire = &wire;
			*endIndex = 0;
			return true;
		}
		if (abs(pos.x - wire.endPos.x) <= tolerance && abs(pos.y - wire.endPos.y) <= tolerance) {
			*foundWire = &wire;
			*endIndex = 1;
			return true;
		}
	}

	return false;
}

void CircuitCanvas::StartContinuingWire(Wire* wire, int endIndex, const wxPoint& pos)
{
	if (!wire) return;

	m_isContinuingWire = true;
	m_continuingWire = wire;
	m_continuingEnd = endIndex;

	// 用 UID 找到对应元件指针（兼容现有外部逻辑）
	Component* comp = nullptr;
	const wxString& targetUID = (endIndex == 0) ? wire->startComponentUID
		: wire->endComponentUID;
	if (!targetUID.IsEmpty())
	{
		for (auto& c : m_components)
			if (c.uid == targetUID)
			{
				comp = &c;
				break;
			}
	}

	if (endIndex == 0)
	{
		m_wireStartPos = wire->startPos;
		m_wireStartComponent = comp;   // 可能为 nullptr
		m_wireStartPin = wire->startPin;
	}
	else
	{
		m_wireStartPos = wire->endPos;
		m_wireStartComponent = comp;   // 可能为 nullptr
		m_wireStartPin = wire->endPin;
	}

	m_isWiring = true;
	SetCursor(wxCursor(wxCURSOR_CROSS));
}

// 查找连线上的任意点（不仅仅是端点）
bool CircuitCanvas::FindWireSegmentAtPoint(const wxPoint& pos, Wire** foundWire, int* segmentIndex, wxPoint* closestPoint)
{
	const int tolerance = 4; // 点击容差

	for (auto& wire : m_wires) {
		// 检查连线的每个线段
		for (size_t i = 0; i < wire.segments.size() - 1; i++) {
			wxPoint p1 = wire.segments[i];
			wxPoint p2 = wire.segments[i + 1];

			// 计算点到线段的距离
			double lineLength = sqrt(pow(p2.x - p1.x, 2) + pow(p2.y - p1.y, 2));
			if (lineLength == 0) continue;

			double t = std::max(0.0, std::min(1.0,
				((pos.x - p1.x) * (p2.x - p1.x) + (pos.y - p1.y) * (p2.y - p1.y)) / (lineLength * lineLength)));

			double projX = p1.x + t * (p2.x - p1.x);
			double projY = p1.y + t * (p2.y - p1.y);

			double distance = sqrt(pow(pos.x - projX, 2) + pow(pos.y - projY, 2));

			if (distance <= tolerance) {
				*foundWire = &wire;
				*segmentIndex = i;
				*closestPoint = wxPoint(static_cast<int>(projX), static_cast<int>(projY));
				return true;
			}
		}
	}

	return false;
}

// 在连线中间点分割连线
void CircuitCanvas::SplitWireAtPoint(Wire* wire, int segmentIndex, const wxPoint& splitPoint)
{
	if (!wire || segmentIndex < 0 || segmentIndex >= (int)wire->segments.size() - 1) return;

	wxPoint logicPoint = SnapPointToGrid(splitPoint);
	wire->branchJuncs.push_back(logicPoint);

	Wire newWire;
	newWire.formerWire = wire;
	newWire.input_port.state = wire->input_port.state;
	newWire.output_port.state = newWire.input_port.state;
	newWire.color = newWire.formerWire->color;
	newWire.startPos = splitPoint;
	newWire.endPos = wire->segments.back();
	newWire.startComponentUID = "";               // 悬空
	newWire.endComponentUID = wire->endComponentUID; // 继承原终点
	newWire.startPin = -1;
	newWire.endPin = wire->endPin;
	newWire.inEditMode = false;
	newWire.segments.clear();
	newWire.segments.push_back(splitPoint);
	for (size_t i = segmentIndex + 1; i < wire->segments.size(); ++i)
		newWire.segments.push_back(wire->segments[i]);

	wire->endPos = splitPoint;
	wire->endComponentUID = "";   // 原线变悬空
	wire->endPin = -1;

	wire->segments.erase(wire->segments.begin() + segmentIndex + 1, wire->segments.end());
	wire->segments.push_back(splitPoint);

	m_wires.push_back(newWire);
	UpdateAllWiresColor(); // 立即更新颜色    
}

std::vector<wxPoint>
CircuitCanvas::MakeWirePath(wxPoint start, wxPoint end,
	bool startIsPort, bool startIsLeft,
	bool endIsPort, bool endIsLeft)
{
	const int GRID = 12;
	auto Snap = [&](wxPoint p) { return SnapPointToGrid(p); };
	start = Snap(start);
	end = Snap(end);

	std::vector<wxPoint> seg = { start };

	/* ---------- ① 仅拖动重布线时才考虑补偿 ---------- */
	if (m_reroutingForDrag)
	{
		/* 起点是右侧端口：向右 12 px 处插补偿点 */
		if (startIsPort && !startIsLeft)
		{
			wxPoint cp = Snap(wxPoint(start.x + GRID, start.y));
			if (cp != start) seg.push_back(cp);
		}
		/* 起点是左侧端口：向左 12 px 处插补偿点 */
		else if (startIsPort && startIsLeft)
		{
			wxPoint cp = Snap(wxPoint(start.x - GRID, start.y));
			if (cp != start) seg.push_back(cp);
		}

		if (seg.back().y != end.y)
			seg.push_back(Snap(wxPoint(seg.back().x, end.y)));
		/* 终点是右侧端口：向右 12 px 处插补偿点 */
		if (endIsPort && !endIsLeft)
		{
			wxPoint cp = Snap(wxPoint(end.x + GRID, end.y));
			if (cp != seg.back()) seg.push_back(cp);
		}
		/* 终点是左侧端口：向左 12 px 处插补偿点 */
		else if (endIsPort && endIsLeft)
		{
			wxPoint cp = Snap(wxPoint(end.x - GRID, end.y));
			if (cp != seg.back()) seg.push_back(cp);
		}
		if (seg.back().x != end.x)
			seg.push_back(Snap(wxPoint(end.x, seg.back().y)));
	}

	else {
		if (seg.back().y != end.y)
			seg.push_back(Snap(wxPoint(seg.back().x, end.y)));
		if (seg.back().x != end.x)
			seg.push_back(Snap(wxPoint(end.x, seg.back().y)));
	}


	/* 保证终点绝对一致 */
	if (seg.back() != end) seg.push_back(end);

	return seg;
}

void CircuitCanvas::ReRouteWiresFor(Component* comp)
{
	if (!comp) return;

	m_reroutingForDrag = true;
	for (auto& w : m_wires)
	{
		bool need = false;
		wxPoint s = w.startPos, e = w.endPos;

		//只更新与当前元件相关的端点
		if (!w.startComponentUID.IsEmpty() && w.startComponentUID == comp->uid)
		{
			if (w.startPin >= 0 && w.startPin < (int)comp->ports.size())
				s = GetPinPosition(*comp, w.startPin);
			else
				s = comp->position;
			need = true;
		}
		if (!w.endComponentUID.IsEmpty() && w.endComponentUID == comp->uid)
		{
			if (w.endPin >= 0 && w.endPin < (int)comp->ports.size())
				e = GetPinPosition(*comp, w.endPin);
			else
				e = comp->position;
			need = true;
		}
		if (!need) continue;

		// 分别判断起点和终点端口属性
		bool sPort = !w.startComponentUID.IsEmpty() && w.startComponentUID == comp->uid && w.startPin >= 0 && w.startPin < (int)comp->ports.size();
		bool ePort = !w.endComponentUID.IsEmpty() && w.endComponentUID == comp->uid && w.endPin >= 0 && w.endPin < (int)comp->ports.size();
		bool sLeft = sPort ? comp->ports[w.startPin].isLeftSide : false;
		bool eLeft = ePort ? comp->ports[w.endPin].isLeftSide : false;

		w.startPos = s;
		w.endPos = e;
		w.segments = MakeWirePath(s, e, sPort, sLeft, ePort, eLeft);
	}
	// ---- 悬空线收缩：终点若在 8 px 内则自动吸附 ----
	if (m_danglingWire && m_danglingWire->endComponentUID.IsEmpty())
	{
		int      bestPort = -1;
		Component* tgt = nullptr;
		if (SnapToPort(m_danglingWire->endPos, tgt, bestPort) && tgt)
			ConnectDanglingWireToComponent(m_danglingWire, tgt, bestPort);
	}
	m_reroutingForDrag = false;

}

// 8 px 吸附半径
static const int SNAP_RADIUS = 8;

bool CircuitCanvas::SnapToPort(wxPoint& ioPos, Component*& outComp, int& outPinIdx)
{
	outComp = nullptr;
	outPinIdx = -1;
	const int R = 8;                 // 8 px 感应半径

	for (auto& comp : m_components) {
		for (size_t i = 0; i < comp.ports.size(); ++i) {
			wxPoint cen = GetPinPosition(comp, static_cast<int>(i));
			int dx = ioPos.x - cen.x;
			int dy = ioPos.y - cen.y;
			if (dx * dx + dy * dy <= R * R) {   // 进入感应圈
				ioPos = cen;           // 强制改到端口中心
				outComp = &comp;
				outPinIdx = static_cast<int>(i);
				return true;
			}
		}
	}
	return false;
}

void CircuitCanvas::UpdateWiresForComponent(Component* comp)
{
	if (!comp) return;

	for (auto& wire : m_wires)
	{
		// 起点匹配
		if (wire.startComponentUID == comp->uid && wire.startPin >= 0
			&& wire.startPin < (int)comp->ports.size())
		{
			int st = comp->ports[wire.startPin].state;
			wire.input_port.state = st;
			wire.output_port.state = st;
		}

		// 终点匹配（仅输出引脚需要）
		if (comp->name == "Output Pin"
			&& wire.endComponentUID == comp->uid
			&& wire.endPin >= 0
			&& wire.endPin < (int)comp->ports.size())
		{
			UpdateOutputPins();
		}
	}
	PropagateAllSignals();
}

void CircuitCanvas::PropagateAllSignals()
{
	for (auto& comp : m_components)
		if (comp.name == "Input Pin")
			comp.PropagateSignal(m_components, m_wires);
	bool updated;
	do {
		updated = false;
		for (auto& wire : m_wires) {
			if (wire.formerWire) {
				int newState = wire.formerWire->output_port.state;
				if (wire.input_port.state != newState) {
					wire.input_port.state = newState;
					wire.output_port.state = newState;
					updated = true;
					if (updated) PropagateAllSignals();
				}
			}
		}
	} while (updated); // 循环直到所有分割线状态稳定
	UpdateAllWiresColor();
	UpdateOutputPins();
	Refresh();
}



void CircuitCanvas::UpdateAllWiresColor()
{
	for (auto& wire : m_wires)
	{
		// 源头元件
		Component* src = nullptr;
		Wire* formerwire = wire.formerWire;
		if (formerwire) {
			wire.input_port.state = formerwire->input_port.state;
			wire.output_port.state = wire.input_port.state;
		}
		else {
			for (auto& c : m_components)
				if (c.uid == wire.startComponentUID)
				{
					wire.input_port.state = c.ports[wire.startPin].state;
					wire.output_port.state = wire.input_port.state; \
						break;
				}
		}
		if (wire.input_port.state == wire.output_port.state) {
			if (wire.input_port.state == 0) {
				wire.color = wxColour(0, 180, 0);
			}
			else if (wire.input_port.state == 1) {
				wire.color = wxColour(0, 255, 0);
			}
			else {
				wire.color = wxColour(0, 122, 255);   // 未知
			}
		}
	}
	Refresh();
}

void CircuitCanvas::UpdateOutputPins()
{
	for (auto& comp : m_components)
	{
		if (comp.name != "Output Pin") continue;

		comp.state = -1; // 默认未知
		bool hasWire = false;
		for (auto& wire : m_wires)
		{
			if (wire.endComponentUID == comp.uid
				&& wire.endPin >= 0
				&& wire.endPin < (int)comp.ports.size())
			{
				int st = wire.output_port.state;
				comp.state = st;
				comp.ports[wire.endPin].state = st;
				comp.originalBitmap = comp.CreateOutputPinBitmap(st);
				comp.UpdateScaledBitmap(comp.scale);
			}
			hasWire = true;
		}
		// 没有连线时，刷新为默认X图标
		if (!hasWire)
		{
			comp.originalBitmap = comp.CreateOutputPinBitmap(-1);
			comp.UpdateScaledBitmap(comp.scale);
		}
	}
}


void CircuitCanvas::ConnectDanglingWireToComponent(Wire* danglingWire, Component* targetComponent, int targetPortIndex)
{
	if (!danglingWire || !targetComponent) return;

	danglingWire->endComponentUID = targetComponent->uid;
	danglingWire->endPin = targetPortIndex;
	danglingWire->endPos = targetComponent->position
		+ targetComponent->ports[targetPortIndex].scaledOffset;
	danglingWire->segments = CalculateWireSegmentsWithSnap(danglingWire->startPos, danglingWire->endPos);

	UpdateWiresForComponent(targetComponent);
	m_danglingWire = nullptr;

	Refresh();
}

void CircuitCanvas::CopySelected()
{
	m_copiedComponents.clear();
	m_copiedWires.clear();

	// 复制选中的元件
	for (const auto& comp : m_components) {
		if (comp.selected) {
			m_copiedComponents.push_back(comp);
		}
	}

	// 复制选中的连线
	for (const auto& wire : m_wires) {
		if (wire.selected) {
			m_copiedWires.push_back(wire);
		}
	}

	m_hasCopiedSelection = !m_copiedComponents.empty() || !m_copiedWires.empty();
}

// 生成新的唯一ID
std::vector<wxString> CircuitCanvas::GenerateNewUIDs(const std::vector<Component>& components)
{
	std::vector<wxString> newUIDs;
	for (const auto& comp : components) {
		// 生成新的唯一ID
		wxString newUID = wxString::Format("%p_%s", &comp, wxGetLocalTimeMillis().ToString());
		newUIDs.push_back(newUID);
	}
	return newUIDs;
}

// 更新连线中的元件UID
void CircuitCanvas::UpdateWireUIDs(const std::vector<wxString>& oldUIDs,
	const std::vector<wxString>& newUIDs)
{
	// 建立旧UID到新UID的映射
	std::map<wxString, wxString> uidMap;
	for (size_t i = 0; i < oldUIDs.size() && i < newUIDs.size(); ++i) {
		uidMap[oldUIDs[i]] = newUIDs[i];
	}

	// 更新复制的连线中的UID
	for (auto& wire : m_copiedWires) {
		if (uidMap.find(wire.startComponentUID) != uidMap.end()) {
			wire.startComponentUID = uidMap[wire.startComponentUID];
		}
		if (uidMap.find(wire.endComponentUID) != uidMap.end()) {
			wire.endComponentUID = uidMap[wire.endComponentUID];
		}
	}
}

// 粘贴功能
void CircuitCanvas::Paste()
{
	if (!m_hasCopiedSelection) return;

	// 取消当前所有选中
	DeselectAllComponents();
	DeselectAllWires();

	// 生成新的UID
	std::vector<wxString> oldUIDs;
	for (const auto& comp : m_copiedComponents) {
		oldUIDs.push_back(comp.uid);
	}

	std::vector<wxString> newUIDs = GenerateNewUIDs(m_copiedComponents);

	// 更新连线中的UID映射
	UpdateWireUIDs(oldUIDs, newUIDs);

	// 粘贴元件（带偏移）
	for (size_t i = 0; i < m_copiedComponents.size(); ++i) {
		Component newComp = m_copiedComponents[i];
		newComp.uid = newUIDs[i];
		newComp.position += m_pasteOffset;
		newComp.boundingBox.SetPosition(newComp.position);
		newComp.selected = true; // 粘贴的元件自动选中
		m_components.push_back(newComp);
	}

	// 粘贴连线
	for (const auto& wire : m_copiedWires) {
		Wire newWire = wire;
		newWire.startPos += m_pasteOffset;
		newWire.endPos += m_pasteOffset;

		// 更新连线中的点
		for (auto& point : newWire.segments) {
			point += m_pasteOffset;
		}

		newWire.selected = true; // 粘贴的连线自动选中
		m_wires.push_back(newWire);
	}

	// 重新计算信号传播
	PropagateAllSignals();
	Refresh();
}

// 复制并粘贴（复制到当前位置）
void CircuitCanvas::DuplicateSelected()
{
	// 先复制选中内容
	CopySelected();

	// 如果没有选中内容，直接返回
	if (!m_hasCopiedSelection) return;

	// 计算选中内容的边界框，用于确定粘贴位置
	int minX = INT_MAX, minY = INT_MAX;
	for (const auto& comp : m_components) {
		if (comp.selected) {
			minX = std::min(minX, comp.boundingBox.GetLeft());
			minY = std::min(minY, comp.boundingBox.GetTop());
		}
	}

	// 设置粘贴偏移量为选中内容的偏移（这样会贴在旁边）
	m_pasteOffset = wxPoint(20, 20);

	// 执行粘贴
	Paste();
}

// 辅助：判断线段是否与矩形相交
static bool SegmentIntersectsRect(const wxPoint& a, const wxPoint& b, const wxRect& r) {
	// 端点在矩形内
	if (r.Contains(a) || r.Contains(b)) return true;
	// 与矩形四边相交
	wxPoint r1(r.GetLeft(), r.GetTop());
	wxPoint r2(r.GetRight(), r.GetTop());
	wxPoint r3(r.GetRight(), r.GetBottom());
	wxPoint r4(r.GetLeft(), r.GetBottom());
	auto ccw = [](const wxPoint& A, const wxPoint& B, const wxPoint& C) {
		return (C.y - A.y) * (B.x - A.x) > (B.y - A.y) * (C.x - A.x);
		};
	auto intersect = [&](const wxPoint& A, const wxPoint& B, const wxPoint& C, const wxPoint& D) {
		return (ccw(A, C, D) != ccw(B, C, D)) && (ccw(A, B, C) != ccw(A, B, D));
		};
	return intersect(a, b, r1, r2) || intersect(a, b, r2, r3) || intersect(a, b, r3, r4) || intersect(a, b, r4, r1);
}

// 辅助：路径是否与任意元件相交（忽略端口所属元件的边界命中）
static bool PathHitsAnyComponent(const std::vector<Component>& comps,
	const std::vector<wxPoint>& segs,
	const Component* startComp,
	const Component* endComp) {
	if (segs.size() < 2) return false;
	for (const auto& comp : comps) {
		// 忽略起点/终点所属元件，端口附近可能贴边
		const Component* skip1 = startComp;
		const Component* skip2 = endComp;
		if (skip1 && comp.uid == skip1->uid) continue;
		if (skip2 && comp.uid == skip2->uid) continue;
		const wxRect& box = comp.boundingBox;
		for (size_t i = 0; i + 1 < segs.size(); i++) {
			if (SegmentIntersectsRect(segs[i], segs[i + 1], box)) {
				return true;
			}
		}
	}
	return false;
}