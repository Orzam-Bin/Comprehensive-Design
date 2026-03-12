#pragma once
#include <wx/wx.h>

struct Wire;
// 定义元件结构体，用于存储元件信息
class Component {
public:
	// 端口结构体
	struct Port {
		wxPoint offset;
		wxPoint scaledOffset;
		bool isInput;
		bool  isLeftSide;
		int id;
		int state;
		int size = 4;
	};
	std::vector<Port> ports;
	wxString name;  // 元件名称
	wxString uid;   // 元件ID
	wxPoint position; // 元件位置
	wxBitmap originalBitmap; // 原始图标
	wxBitmap scaledBitmap; // 缩放后的图标
	double scale = 1.0; // 当前缩放比例
	wxRect boundingBox; // 边界框，用于点击检测
	bool selected = false; // 是否被选中
	int state = 0;// 元件状态 0/1/-1(x)
	static constexpr int GRID = 12;

	wxString text;//文本内容（仅当 name == "Text" 时有效）

	void UpdateScaledBitmap(double newScale);
	bool Contains(const wxPoint& point) const;
	void ToggleState();
	wxString GetStateText() const;
	void DrawText(wxDC& dc) const;//绘制文本元件（当 name == "Text" 时调用）

	void DrawPort(wxDC& dc) const;
	bool PortHit(const wxPoint& point, int& hitPortIndex) const;

	wxBitmap CreateTransparentBitmap(double alpha) const;
	wxBitmap MakeBackgroundTransparent(const wxBitmap& inputBitmap) const; 
	// 位图创建函数
	wxBitmap CreateANDGateBitmap();
	wxBitmap CreateORGateBitmap();
	wxBitmap CreateNOTGateBitmap();
	wxBitmap CreateNANDGateBitmap();
	wxBitmap CreateNORGateBitmap();
	wxBitmap CreateXORGateBitmap();
	wxBitmap CreateXNORGateBitmap();
	wxBitmap CreateInputPinBitmap(int state);
	wxBitmap CreateOutputPinBitmap(int state);
	// 位图创建工厂
	static Component CreateComponent(const wxString& componentName, const wxString& text);

	// 逻辑计算相关方法
	int CalculateOutput() const;
	void PropagateSignal(std::vector<Component>& components, std::vector<Wire>& wires);
	bool IsLogicGate() const;
	int GetInputState(int inputIndex) const;

private:
	// 逻辑门计算辅助方法
	int CalculateAND() const;
	int CalculateOR() const;
	int CalculateNOT() const;
	int CalculateNAND() const;
	int CalculateNOR() const;
	int CalculateXOR() const;
	int CalculateXNOR() const;
	bool IsPortConnected(int portIndex) const;
};

//线
struct Wire {
	struct Port {
		bool isInput;
		int state;
	};
	Port input_port;
	Port output_port;
	wxPoint startPos;
	wxPoint endPos;

	wxString startComponentUID;
	wxString endComponentUID;
	Wire* formerWire;

	int startPin = -1;
	int endPin = -1;
	bool selected = false;
	bool inEditMode = false;
	wxColour color = *wxBLACK;

	// 新增：存储折线的所有点
	std::vector<wxPoint> segments;
	// 新增：存储分支节点
	std::vector<wxPoint> branchJuncs;

	// 方法声明
	void CalculateSegments();
	bool Contains(const wxPoint& point) const;
	wxRect GetBoundingBox() const;
};