#include "Component.h"

// 更新缩放后的位图和边界框
void Component::UpdateScaledBitmap(double newScale) {
	scale = newScale;
	if (name == "Text") {
		// 文本元件：根据当前缩放重新计算大小
		wxMemoryDC dc;
		dc.SetFont(wxFont(12 * scale, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
		wxSize sz = dc.GetTextExtent(text);
		boundingBox.SetSize(sz);
		return;
	}

	if (originalBitmap.IsOk()) {
		int newWidth = static_cast<int>(originalBitmap.GetWidth() * scale);
		int newHeight = static_cast<int>(originalBitmap.GetHeight() * scale);

		// 确保最小尺寸为1x1
		newWidth = newWidth < 1 ? 1 : newWidth;
		newHeight = newHeight < 1 ? 1 : newHeight;

		wxImage image = originalBitmap.ConvertToImage();
		image = image.Scale(newWidth, newHeight, wxIMAGE_QUALITY_HIGH);
		scaledBitmap = wxBitmap(image);

		// 更新边界框
		boundingBox = wxRect(position.x, position.y, newWidth, newHeight);
		// 更新端口位置
		for (auto& port : ports) {
			port.scaledOffset = wxPoint(
				static_cast<int>(port.offset.x * newScale),
				static_cast<int>(port.offset.y * newScale)
			);
		}
	}
}

// 检查点是否在元件内
bool Component::Contains(const wxPoint& point) const {
	return boundingBox.Contains(point);
}

// 切换元件状态 - 只处理输入引脚
void Component::ToggleState() {
	if (name == "Input Pin") {

		// 只对输入引脚在0和1之间切换
		state = (state == 0) ? 1 : 0;

		if (!ports.empty()) {
			ports[0].state = state;
		}
	}
	// 其他元件保持不变
}

// 获取状态显示文本 - 只处理输入引脚
wxString Component::GetStateText() const {
	if (name == "Input Pin") {
		return state == 1 ? "1" : "0";
	}
	return wxString::Format("状态: %d", state);
}

wxBitmap Component::CreateTransparentBitmap(double alpha) const
{
	if (!originalBitmap.IsOk()) return wxBitmap();   // 文本元件走下面
	wxImage img = originalBitmap.ConvertToImage();
	if (!img.HasAlpha()) img.InitAlpha();            // 确保有 alpha 通道
	unsigned char a = static_cast<unsigned char>(alpha * 255);
	for (int y = 0; y < img.GetHeight(); ++y)
		for (int x = 0; x < img.GetWidth(); ++x)
			img.SetAlpha(x, y, a);
	return wxBitmap(img);
}

// 位图创建函数
wxBitmap Component::CreateANDGateBitmap() {
	wxBitmap bmp(72, 72,32);  
	wxMemoryDC dc;
	dc.SelectObject(bmp);

	// 设置白色背景
	dc.Clear();

	// 设置黑色画笔
	dc.SetPen(wxPen(*wxBLACK, 2));
	dc.SetBrush(*wxTRANSPARENT_BRUSH);

	// 调整绘制坐标，确保端口在网格点上且视觉居中
	wxPoint points[8] = {
		wxPoint(0,  0),  
		wxPoint(48, 0),  
		wxPoint(60, 12), 
		wxPoint(70, 36), 
		wxPoint(60, 60), 
		wxPoint(48,72), 
		wxPoint(0, 72),  
		wxPoint(0, 0)   
	};
	dc.DrawLines(8, points);

	dc.SelectObject(wxNullBitmap);
	return MakeBackgroundTransparent(bmp);
}

wxBitmap Component::CreateORGateBitmap() {
	wxBitmap bmp(72, 72,32);
	wxMemoryDC dc;
	dc.SelectObject(bmp);

	// 设置白色背景
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	// 设置黑色画笔
	dc.SetPen(wxPen(*wxBLACK, 2));
	dc.SetBrush(*wxTRANSPARENT_BRUSH);

	// 调整绘制坐标，确保端口在网格点上且视觉居中
	wxPoint points[7];
	points[0] = wxPoint(0, 0);
	points[1] = wxPoint(36, 12);
	points[2] = wxPoint(70, 36);
	points[3] = wxPoint(36, 60);
	points[4] = wxPoint(0, 72);
	points[5] = wxPoint(12, 36);
	points[6] = wxPoint(0, 0);
	dc.DrawLines(7, points);

	dc.SelectObject(wxNullBitmap);
	return MakeBackgroundTransparent(bmp);
}

wxBitmap Component::CreateNOTGateBitmap() {
	wxBitmap bmp(36, 24,32);
	wxMemoryDC dc;
	dc.SelectObject(bmp);

	// 设置白色背景
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	// 设置黑色画笔
	dc.SetPen(wxPen(*wxBLACK, 2));
	dc.SetBrush(*wxTRANSPARENT_BRUSH);

	// 调整绘制坐标，确保端口在网格点上且视觉居中
	wxPoint points[4];
	points[0] = wxPoint(0, 0);
	points[1] = wxPoint(26, 12);
	points[2] = wxPoint(0, 24);
	points[3] = wxPoint(0, 0);
	dc.DrawLines(4, points);

	// 绘制输出小圆圈（非门特征）
	dc.DrawCircle(30, 12, 5);

	dc.SelectObject(wxNullBitmap);
	return MakeBackgroundTransparent(bmp);
}

wxBitmap Component::CreateNANDGateBitmap() {
	wxBitmap bmp(82, 72,32);
	wxMemoryDC dc;
	dc.SelectObject(bmp);

	// 设置白色背景
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	// 设置黑色画笔
	dc.SetPen(wxPen(*wxBLACK, 2));
	dc.SetBrush(*wxTRANSPARENT_BRUSH);

	// 调整绘制坐标，确保端口在网格点上且视觉居中
	wxPoint points[8] = {
	wxPoint(0,  0),
	wxPoint(48, 0),
	wxPoint(60, 12),
	wxPoint(70, 36),
	wxPoint(60, 60),
	wxPoint(48,72),
	wxPoint(0, 72),
	wxPoint(0, 0)
	};
	dc.DrawLines(8, points);
	// 绘制输出小圆圈
	dc.DrawCircle(76, 36, 6);

	dc.SelectObject(wxNullBitmap);
	return MakeBackgroundTransparent(bmp);
}

wxBitmap Component::CreateNORGateBitmap() {
	wxBitmap bmp(82, 72,32);
	wxMemoryDC dc;
	dc.SelectObject(bmp);

	// 设置白色背景
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	// 设置黑色画笔
	dc.SetPen(wxPen(*wxBLACK, 2));
	dc.SetBrush(*wxTRANSPARENT_BRUSH);

	// 调整绘制坐标，确保端口在网格点上且视觉居中
	wxPoint points[7];
	points[0] = wxPoint(0, 0);
	points[1] = wxPoint(36, 12);
	points[2] = wxPoint(70, 36);
	points[3] = wxPoint(36, 60);
	points[4] = wxPoint(0, 72);
	points[5] = wxPoint(12, 36);
	points[6] = wxPoint(0, 0);
	dc.DrawLines(7, points);

	// 绘制输出小圆圈
	dc.DrawCircle(76, 36, 6);

	dc.SelectObject(wxNullBitmap);
	return MakeBackgroundTransparent(bmp);
}

wxBitmap Component::CreateXORGateBitmap() {
	wxBitmap bmp(82, 72,32);
	wxMemoryDC dc;
	dc.SelectObject(bmp);

	// 设置白色背景
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	// 设置黑色画笔
	dc.SetPen(wxPen(*wxBLACK, 2));
	dc.SetBrush(*wxTRANSPARENT_BRUSH);

	// 调整绘制坐标，确保端口在网格点上且视觉居中
	wxPoint leftBump[3] = {
		wxPoint(0,  0),  
		wxPoint(12, 36),  
		wxPoint(0, 72)    
	};
	dc.DrawLines(3, leftBump);

	wxPoint points[7];
	points[0] = wxPoint(12, 0);
	points[1] = wxPoint(48, 12);
	points[2] = wxPoint(80, 36);
	points[3] = wxPoint(48, 60);
	points[4] = wxPoint(12, 72);
	points[5] = wxPoint(24, 36);
	points[6] = wxPoint(12, 0);
	dc.DrawLines(7, points);

	dc.SelectObject(wxNullBitmap);
	return MakeBackgroundTransparent(bmp);
}

wxBitmap Component::CreateXNORGateBitmap() {
	wxBitmap bmp(94, 72,32);
	wxMemoryDC dc;
	dc.SelectObject(bmp);

	// 设置白色背景
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	// 设置黑色画笔
	dc.SetPen(wxPen(*wxBLACK, 2));
	dc.SetBrush(*wxTRANSPARENT_BRUSH);

	// 调整绘制坐标，确保端口在网格点上且视觉居中
	wxPoint leftBump[3] = {
		wxPoint(0,  0),
		wxPoint(12, 36),
		wxPoint(0, 72)
	};
	dc.DrawLines(3, leftBump);

	wxPoint points[7];
	points[0] = wxPoint(12, 0);
	points[1] = wxPoint(48, 12);
	points[2] = wxPoint(80, 36);
	points[3] = wxPoint(48, 60);
	points[4] = wxPoint(12, 72);
	points[5] = wxPoint(24, 36);
	points[6] = wxPoint(12, 0);
	dc.DrawLines(7, points);

	// 绘制输出小圆圈
	dc.DrawCircle(88, 36, 6);

	dc.SelectObject(wxNullBitmap);
	return MakeBackgroundTransparent(bmp);
}

wxBitmap Component::CreateInputPinBitmap(int state)
{
	const int BASE = 24;                 // 外框维持 24×24
	wxBitmap bmp(BASE, BASE);
	wxMemoryDC dc;
	dc.SelectObject(bmp);
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	// 外框
	dc.SetPen(*wxBLACK_PEN);
	dc.SetBrush(*wxTRANSPARENT_BRUSH);
	dc.DrawRectangle(0, 0, BASE, BASE);

	// 绿色/深绿色圆 
	wxColour innerClr = state ? wxColour(0, 255, 0) : wxColour(0, 180, 0);
	dc.SetPen(wxPen(innerClr, 1));
	dc.SetBrush(wxBrush(innerClr));
	int circleR = BASE / 2 - 3;
	dc.DrawCircle(BASE / 2, BASE / 2, circleR);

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

wxBitmap Component::CreateOutputPinBitmap(int state) {
	const int BASE = 24;
	wxBitmap bmp(BASE, BASE);
	wxMemoryDC dc;
	dc.SelectObject(bmp);
	dc.SetBackground(*wxWHITE_BRUSH);
	dc.Clear();

	int outerR = BASE / 2 - 2;          // 外圆半径
	dc.SetPen(wxPen(*wxBLACK, 1));      // 黑边
	dc.SetBrush(*wxWHITE_BRUSH);        // 白底
	dc.DrawCircle(BASE / 2, BASE / 2, outerR);

	wxColour innerClr = (state == -1) ? wxColour(0, 122, 255) : (state ? wxColour(0, 255, 0) : wxColour(0, 180, 0)); // 0/1态：亮绿/暗绿

	if (state == -1) {
		innerClr = wxColour(0, 122, 255); // 蓝色 - 未知
	}
	else if (state == 1) {
		innerClr = wxColour(0, 255, 0);   // 亮绿色 - 高电平
	}
	else {
		innerClr = wxColour(0, 180, 0);   // 暗绿色 - 低电平
	}

	wxString txt = (state == -1) ? "x" : (state ? "1" : "0");
	dc.SetPen(wxPen(innerClr, 1));
	dc.SetBrush(wxBrush(innerClr));
	dc.DrawCircle(BASE / 2, BASE / 2, BASE / 2 - 4);

	dc.SetTextForeground(*wxWHITE);
	int fontSize = BASE * 13 / 24;
	dc.SetFont(wxFont(fontSize, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
	wxCoord tw, th;
	dc.GetTextExtent(txt, &tw, &th);
	dc.DrawText(txt, (BASE - tw) / 2, (BASE - th) / 2);

	dc.SelectObject(wxNullBitmap);
	return bmp;
}

// 绘制文本元件
void Component::DrawText(wxDC& dc) const {
	if (name != "Text") return;

	// 设置文本颜色和字体
	dc.SetTextForeground(*wxBLACK);
	dc.SetFont(wxFont(12 * scale, wxFONTFAMILY_DEFAULT,
		wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));

	// 绘制文本
	dc.DrawText(text, position);

	// 如果被选中，绘制虚线框
	if (selected) {
		dc.SetPen(wxPen(*wxBLUE, 2, wxPENSTYLE_DOT));
		dc.SetBrush(*wxTRANSPARENT_BRUSH);
		dc.DrawRectangle(boundingBox);
	}
}

// 绘制端口
void Component::DrawPort(wxDC& dc) const {
	for (const auto& p : ports) {
		wxPoint cen = position + p.scaledOffset;
		wxColour clr;
		switch (p.state) {
		case  1: clr = wxColour(0, 255, 0);      break;
		case  0: clr = wxColour(0, 180, 0);      break;
		default: clr = wxColour(0, 122, 255);    break;
		}
		dc.SetBrush(wxBrush(clr));
		dc.SetPen(wxPen(*wxBLACK, 1));

		dc.DrawCircle(cen, p.size / 2);
	}
}
// 检查点是否击中端口
bool Component::PortHit(const wxPoint& point, int& hitPortIndex) const {
	for (size_t i = 0; i < ports.size(); ++i) {
		wxPoint c = position + ports[i].scaledOffset;
		if (point.x >= c.x - 4 && point.x <= c.x + 4 &&
			point.y >= c.y - 4 && point.y <= c.y + 4) {
			hitPortIndex = static_cast<int>(i);
			return true;
		}
	}
	return false;
}


// 元件创建工厂
Component Component::CreateComponent(const wxString& componentName, const wxString& text) {
	Component comp;
	comp.name = componentName;
	comp.text = text;

	if (componentName == "Text") {
		// 文本元件：不创建位图，只设置初始位置和边界框
		comp.position = wxPoint(0, 0);
		comp.scale = 1.0;

		// 计算文本大小
		wxMemoryDC dc;
		dc.SetFont(wxFont(12, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
		wxSize sz = dc.GetTextExtent(text);
		comp.boundingBox = wxRect(0, 0, sz.x, sz.y);
	}
	else {
		// 逻辑门和引脚元件：创建对应的位图
		if (componentName == "AND Gate") {
			comp.originalBitmap = comp.CreateANDGateBitmap();
			int inputCnt = 5;
			int portsY[] = { 12, 24, 36, 48, 60 };
			for (int i = 0; i < inputCnt; ++i) {
				Port p;
				p.offset = wxPoint(0, portsY[i]);
				p.scaledOffset = p.offset;
				p.isInput = true;
				p.isLeftSide = true;
				p.id = i;
				p.state = -1;
				p.size = 4;
				comp.ports.push_back(p);
			}
			Port out;
			out.offset = wxPoint(72, 36);
			out.scaledOffset = out.offset;
			out.isInput = false;
			out.isLeftSide = false;
			out.id = 0;
			out.state = -1;
			out.size = 4;
			comp.ports.push_back(out);
		}
		else if (componentName == "OR Gate") {
			comp.originalBitmap = comp.CreateORGateBitmap();
			int inputCnt = 3;
			int portsY[] = { 0,36,72 };
			for (int i = 0; i < inputCnt; ++i) {
				Port p;
				if (i == 1) {
					p.offset = wxPoint(12, portsY[i]);
				}
				else {
					p.offset = wxPoint(0, portsY[i]);
				}
				p.scaledOffset = p.offset;
				p.isInput = true;
				p.isLeftSide = true;
				p.id = i;
				p.state = -1;
				comp.ports.push_back(p);
			}
			Port out;
			out.offset = wxPoint(72, 36);
			out.scaledOffset = out.offset;
			out.isInput = false;
			out.isLeftSide = false;
			out.id = 0;
			out.state = -1;
			comp.ports.push_back(out);
		}
		else if (componentName == "NOT Gate") {
			comp.originalBitmap = comp.CreateNOTGateBitmap();
			Port in;
			in.offset = wxPoint(0, 12);
			in.scaledOffset = in.offset;
			in.isInput = true;
			in.isLeftSide = true;
			in.id = 0;
			in.state = -1;
			comp.ports.push_back(in);

			Port out;
			out.offset = wxPoint(36, 12);
			out.scaledOffset = out.offset;
			out.isInput = false;
			out.isLeftSide = false;
			out.id = 0;
			out.state = -1;
			comp.ports.push_back(out);
		}
		else if (componentName == "NAND Gate") {
			comp.originalBitmap = comp.CreateNANDGateBitmap();
			int inputCnt = 5;
			int portsY[] = {12,24,36,48,60};
			for (int i = 0; i < inputCnt; ++i) {
				Port p;
				p.offset = wxPoint(0, portsY[i]);
				p.scaledOffset = p.offset;
				p.isInput = true;
				p.isLeftSide = true;
				p.id = i;
				p.state = -1;
				comp.ports.push_back(p);
			}
			Port out;
			out.offset = wxPoint(82, 36);
			out.scaledOffset = out.offset;
			out.isInput = false;
			out.isLeftSide = false;
			out.id = 0;
			out.state = -1;
			comp.ports.push_back(out);
		}
		else if (componentName == "NOR Gate") {
			comp.originalBitmap = comp.CreateNORGateBitmap();
			int inputCnt = 3;
			int portsY[] = { 0,36,72 };
			for (int i = 0; i < inputCnt; ++i) {
				Port p;
				if (i == 1) {
					p.offset = wxPoint(12, portsY[i]);
				}
				else {
					p.offset = wxPoint(0, portsY[i]);
				}
				p.scaledOffset = p.offset;
				p.isInput = true;
				p.isLeftSide = true;
				p.id = i;
				p.state = -1;
				comp.ports.push_back(p);
			}
			Port out;
			out.offset = wxPoint(82, 36);
			out.scaledOffset = out.offset;
			out.isInput = false;
			out.isLeftSide = false;
			out.id = 0;
			out.state = -1;
			comp.ports.push_back(out);
		}
		else if (componentName == "XOR Gate") {
			comp.originalBitmap = comp.CreateXORGateBitmap();
			int inputCnt = 3;
			int portsY[] = { 0,36,72 };
			for (int i = 0; i < inputCnt; ++i) {
				Port p;
				if (i == 1) {
					p.offset = wxPoint(12, portsY[i]);
				}
				else {
					p.offset = wxPoint(0, portsY[i]);
				}
				p.scaledOffset = p.offset;
				p.isInput = true;
				p.isLeftSide = true;
				p.id = i;
				p.state = -1;
				comp.ports.push_back(p);
			}
			Port out;
			out.offset = wxPoint(82, 36);
			out.scaledOffset = out.offset;
			out.isInput = false;
			out.isLeftSide = false;
			out.id = 0;
			out.state = -1;
			comp.ports.push_back(out);
		}
		else if (componentName == "XNOR Gate") {
			comp.originalBitmap = comp.CreateXNORGateBitmap();
			int inputCnt = 3;
			int portsY[] = { 0,36,72 };
			for (int i = 0; i < inputCnt; ++i) {
				Port p;
				if (i == 1) {
					p.offset = wxPoint(12, portsY[i]);
				}
				else {
					p.offset = wxPoint(0, portsY[i]);
				}
				p.scaledOffset = p.offset;
				p.isInput = true;
				p.isLeftSide = true;
				p.id = i;
				p.state = -1;
				comp.ports.push_back(p);
			}
			Port out;
			out.offset = wxPoint(94, 36);
			out.scaledOffset = out.offset;
			out.isInput = false;
			out.isLeftSide = false;
			out.id = 0;
			out.state = -1;
			comp.ports.push_back(out);
		}
		else if (componentName == "Input Pin") {
			comp.originalBitmap = comp.CreateInputPinBitmap(0);
			comp.state = 0;
			Port p;
			p.offset = wxPoint(24, 12);
			p.scaledOffset = p.offset;
			p.isInput = true;
			p.isLeftSide = false;
			p.id = 0;
			p.state = 0;
			p.size = 4;
			comp.ports.push_back(p);
		}
		else if (componentName == "Output Pin") {
			comp.originalBitmap = comp.CreateOutputPinBitmap(-1);
			comp.state = -1;
			Port p;
			p.offset = wxPoint(0, 12);
			p.scaledOffset = p.offset;
			p.isInput = false;
			p.isLeftSide = true;
			p.id = 0;
			p.state = -1;
			p.size = 4;
			comp.ports.push_back(p);
		}

		// 统一初始化 scaledOffset（保险）
		for (auto& port : comp.ports) {
			port.scaledOffset = port.offset;
		}
		// 初始化缩放位图和边界框
		comp.UpdateScaledBitmap(1.0);
	}
	// 生成唯一 ID
	comp.uid = wxString::Format("%p_%s", &comp, wxGetLocalTimeMillis().ToString());
	return comp;
}

// 连线相关方法实现
void Wire::CalculateSegments() {
	segments.clear();
	segments.push_back(startPos);

	// 简单的连线算法：先水平后垂直
	if (startPos.x != endPos.x && startPos.y != endPos.y) {
		segments.push_back(wxPoint(endPos.x, startPos.y));
	}

	segments.push_back(endPos);
}

bool Wire::Contains(const wxPoint& point) const {
	// 检查点是否在连线的任何线段附近
	const int tolerance = 3; // 容差范围

	for (size_t i = 0; i < segments.size() - 1; i++) {
		wxPoint p1 = segments[i];
		wxPoint p2 = segments[i + 1];

		// 计算点到线段的距离
		double lineLength = sqrt(pow(p2.x - p1.x, 2) + pow(p2.y - p1.y, 2));
		if (lineLength == 0) continue;

		double t = std::max(0.0, std::min(1.0,
			((point.x - p1.x) * (p2.x - p1.x) + (point.y - p1.y) * (p2.y - p1.y)) / (lineLength * lineLength)));

		double projX = p1.x + t * (p2.x - p1.x);
		double projY = p1.y + t * (p2.y - p1.y);

		double distance = sqrt(pow(point.x - projX, 2) + pow(point.y - projY, 2));

		if (distance <= tolerance) {
			return true;
		}
	}

	return false;
}

wxRect Wire::GetBoundingBox() const {
	if (segments.empty()) return wxRect();

	int minX = segments[0].x;
	int minY = segments[0].y;
	int maxX = segments[0].x;
	int maxY = segments[0].y;

	for (const auto& point : segments) {
		minX = std::min(minX, point.x);
		minY = std::min(minY, point.y);
		maxX = std::max(maxX, point.x);
		maxY = std::max(maxY, point.y);
	}

	return wxRect(minX, minY, maxX - minX, maxY - minY);
}



// 判断是否为逻辑门
bool Component::IsLogicGate() const {
	return name == "AND Gate" || name == "OR Gate" || name == "NOT Gate" ||
		name == "NAND Gate" || name == "NOR Gate" || name == "XOR Gate" ||
		name == "XNOR Gate";
}

// 获取输入状态
int Component::GetInputState(int inputIndex) const {
	for (const auto& port : ports) {
		if (port.isInput && port.id == inputIndex) {
			return port.state;
		}
	}
	return -1; // 未找到
}

// 各种逻辑门的计算

int Component::CalculateAND() const {
	int result = 1;
	bool hasInput = false;

	for (const auto& port : ports) {
		if (port.isInput) {
			if (port.state == 0) {
				result = 0;
				hasInput = true;
				// 遇到0就确定结果为0，不需要继续检查
				break;
			}
			else if (port.state == 1) {
				hasInput = true;
				// 继续检查其他输入
			}
			// 对于-1（未连接），忽略它，不改变结果
		}
	}

	// 如果没有有效的输入，返回未知
	if (!hasInput) return -1;
	return result;
}

int Component::CalculateOR() const {
	int result = 0;
	bool hasInput = false;

	for (const auto& port : ports) {
		if (port.isInput) {
			if (port.state == 1) {
				result = 1;
				hasInput = true;
				// 遇到1就确定结果为1，不需要继续检查
				break;
			}
			else if (port.state == 0) {
				hasInput = true;
				// 继续检查其他输入
			}
			// 对于-1（未连接），忽略它
		}
	}

	// 如果没有有效的输入，返回未知
	if (!hasInput) return -1;
	return result;
}

int Component::CalculateNOT() const {
	for (const auto& port : ports) {
		if (port.isInput) {
			if (port.state == -1) return -1; // 输入未连接，输出未知
			return port.state == 0 ? 1 : 0;
		}
	}
	return -1; // 没有找到输入端口
}

int Component::CalculateNAND() const {
	int andResult = CalculateAND();
	return andResult == -1 ? -1 : (andResult == 0 ? 1 : 0);
}

int Component::CalculateNOR() const {
	int orResult = CalculateOR();
	return orResult == -1 ? -1 : (orResult == 0 ? 1 : 0);
}

int Component::CalculateXOR() const {
	int countOnes = 0;
	bool hasInput = false;

	for (const auto& port : ports) {
		if (port.isInput) {
			if (port.state == 1) {
				countOnes++;
				hasInput = true;
			}
			else if (port.state == 0) {
				hasInput = true;
			}
			// 对于-1（未连接），忽略它
		}
	}

	// 如果没有有效的输入，返回未知
	if (!hasInput) return -1;
	return (countOnes % 2 == 1) ? 1 : 0;
}

int Component::CalculateXNOR() const {
	int xorResult = CalculateXOR();
	return xorResult == -1 ? -1 : (xorResult == 0 ? 1 : 0);
}

bool Component::IsPortConnected(int portIndex) const {
	if (portIndex < 0 || portIndex >= (int)ports.size())
		return false;
	return ports[portIndex].state != -1;
}
// 计算逻辑门输出
int Component::CalculateOutput() const {
	if (!IsLogicGate()) return state;

	if (name == "AND Gate") return CalculateAND();
	if (name == "OR Gate") return CalculateOR();
	if (name == "NOT Gate") return CalculateNOT();
	if (name == "NAND Gate") return CalculateNAND();
	if (name == "NOR Gate") return CalculateNOR();
	if (name == "XOR Gate") return CalculateXOR();
	if (name == "XNOR Gate") return CalculateXNOR();

	return -1;
}

void Component::PropagateSignal(std::vector<Component>& components, std::vector<Wire>& wires)
{

	int newOutput = CalculateOutput();

	// 更新自身输出端口状态
	for (auto& port : ports)
		if (!port.isInput)
			port.state = newOutput;
	state = newOutput;

	// 输出引脚特殊处理：状态跟随输入端口
	if (name == "Output Pin")
		for (const auto& port : ports)
			if (port.isInput)
			{
				state = port.state;
				break;
			}

	// 向下传播：遍历所有连线，源头是当前元件的
	for (auto& wire : wires)
	{
		if (wire.startComponentUID == this->uid && wire.startPin >= 0
			&& wire.startPin < (int)ports.size())
		{
			int outputState = ports[wire.startPin].state;

			// 设置连线颜色
			switch (outputState)
			{
			case 0:  wire.color = wxColour(0, 180, 0); break;
			case 1:  wire.color = wxColour(0, 255, 0); break;
			default: wire.color = wxColour(0, 122, 255); break;
			}

			// 驱动终点元件
			if (!wire.endComponentUID.IsEmpty() && wire.endPin >= 0)
			{
				Component* endComp = nullptr;
				for (auto& c : components)
					if (c.uid == wire.endComponentUID)
					{
						endComp = &c;
						break;
					}

				if (endComp && wire.endPin < (int)endComp->ports.size())
					for (auto& endPort : endComp->ports)
						if (endPort.isInput && endPort.id == wire.endPin)
						{
							endPort.state = outputState;
							endComp->PropagateSignal(components, wires);
							break;
						}
			}
		}
	}

}

wxBitmap Component::MakeBackgroundTransparent(const wxBitmap& inputBitmap) const {
	if (!inputBitmap.IsOk()) return wxBitmap();  // 如果输入位图无效，返回空位图

	// 将输入位图转换为图像，以便处理透明通道
	wxImage img = inputBitmap.ConvertToImage();
	if (!img.HasAlpha()) img.InitAlpha();  // 确保图像有透明通道

	// 遍历图像的每个像素，将背景设置为透明
	for (int y = 0; y < img.GetHeight(); ++y) {
		for (int x = 0; x < img.GetWidth(); ++x) {
			// 获取当前像素的 RGB 分量
			unsigned char r = img.GetRed(x, y);
			unsigned char g = img.GetGreen(x, y);
			unsigned char b = img.GetBlue(x, y);

			// 如果像素是白色背景（可以根据需要调整条件），将其透明度设置为0
			if (r == 255 && g == 255 && b == 255) {
				img.SetAlpha(x, y, 0);  // 设置透明度为0
			}
			else {
				img.SetAlpha(x, y, 255);  // 保留绘制内容的透明度
			}
		}
	}

	// 将处理后的图像转换回位图并返回
	return wxBitmap(img);
}
