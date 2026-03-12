#include <wx/wx.h>
#include <wx/toolbar.h> //用于创建工具栏
#include <wx/spinctrl.h> //用于创建数字微调控件
#include <wx/textfile.h> //用于文件操作
#include <wx/xml/xml.h>

#include "Component.h"//包含元件定义头文件
#include "CircuitCanvas.h"//包含画布类头文件
#include "ProjectToolTree.h"//包含项目工具树头文件
#include "ParamPanel.h"//包含参数面板头文件
#include "LeftPanel.h" //包含左侧面板头文件
#include "Netlist.h"//包含网表头文件

//定义主窗口类
class MyFrame : public wxFrame {
public:
	//主窗口类的构造函数
	MyFrame(const wxString& title);
private:
	LeftPanel* m_leftPanel; //左侧面板
	CircuitCanvas* m_canvas; //右侧画布
	// 图标缩放控件
	wxSpinCtrl* m_iconScaleSpin;

	void SelectMainCircuit(); // 选择 main 电路节点
};

//主窗口类的构造函数实现
MyFrame::MyFrame(const wxString& title)
	:wxFrame(nullptr, wxID_ANY, title, wxDefaultPosition, wxSize(800, 600))
{
	//创建菜单栏
	wxMenuBar* bar = new wxMenuBar;

	//File菜单
	wxMenu* fileMenu = new wxMenu;
	fileMenu->Append(1001, "&New\tCtrl+N");//New
	fileMenu->Append(1002, "&Open\tCtrl+O");//Open
	fileMenu->Append(1003, "&Save\tCtrl+S");//Save
	fileMenu->AppendSeparator();//分割线
	fileMenu->Append(wxID_PREFERENCES, "&Preferences\t");//Preferences
	fileMenu->AppendSeparator();//分割线
	fileMenu->Append(wxID_EXIT, "&Exit\tAlt+F4");//Exit

	//Edit菜单
	wxMenu* editMenu = new wxMenu;
	editMenu->Append(wxID_CUT, "Cu&t\tCtrl+X");
	editMenu->Append(wxID_COPY, "&Copy\tCtrl+C");
	editMenu->Append(wxID_PASTE, "&Paste\tCtrl+V");
	editMenu->AppendSeparator();
	editMenu->Append(wxID_DELETE, "&Delete\tDelete");
	editMenu->Append(wxID_DUPLICATE, "D&uplicate\tCtrl+D");
	editMenu->Append(wxID_SELECTALL, "Select &All\tCtrl+A");

	//Project菜单
	wxMenu* ProjectMenu = new wxMenu;
	ProjectMenu->Append(3101, "Add Circuit");
	/* Load Library 子菜单 */
	wxMenu* loadMenu = new wxMenu;
	loadMenu->Append(3102, "logisim library");
	loadMenu->Append(3103, "JAR library");
	ProjectMenu->AppendSubMenu(loadMenu, "Load Library");
	ProjectMenu->Append(3104, "Unload Libraries");
	ProjectMenu->AppendSeparator();
	ProjectMenu->Append(3105, "Move Circuit Up");
	ProjectMenu->Append(3106, "Move Circuit Down");
	ProjectMenu->Append(3107, "Remove Circuit");
	ProjectMenu->AppendSeparator();
	ProjectMenu->Append(3108, "Options");
	ProjectMenu->Append(3150, "生成网表");
	ProjectMenu->Append(3151, "导出网表");
	ProjectMenu->Append(3152, "显示网表信息");
	//Simulate菜单
	wxMenu* simulateMenu = new wxMenu;
	simulateMenu->Append(4001, "Tick Once");
	simulateMenu->AppendCheckItem(4002, "Logging");
	simulateMenu->Append(4003, "Propagate Signals"); // 新增
	//Window菜单
	wxMenu* WindowMenu = new wxMenu;
	WindowMenu->Append(5001, "Maximize");
	WindowMenu->Append(5002, "Minimize");
	WindowMenu->Append(5003, "Close");
	//Help菜单
	wxMenu* helpMenu = new wxMenu;
	helpMenu->Append(6001, "Tutorial");
	helpMenu->Append(wxID_ABOUT, "About");

	//将各个菜单添加到菜单栏
	bar->Append(fileMenu, "&File");
	bar->Append(editMenu, "&Edit");
	bar->Append(ProjectMenu, "&Project");
	bar->Append(simulateMenu, "&Simulate");
	bar->Append(WindowMenu, "&Window");
	bar->Append(helpMenu, "&Help");

	Bind(wxEVT_MENU_OPEN, [this](wxMenuEvent& evt) {
		wxMenu* menu = evt.GetMenu();
		if (menu && menu->GetTitle() == "&Project") {
			SelectMainCircuit(); // 调用函数选中 main 节点
		}
		});


	//创建快捷方式
	wxToolBar* tb1 = new wxToolBar(this, wxID_ANY);
	// 统一取 exe 所在目录
	wxString base = wxStandardPaths::Get().GetExecutablePath()
		.BeforeLast(wxFILE_SEP_PATH) + wxFILE_SEP_PATH;
	//为工具添加图标和快捷方式
	tb1->AddTool(3201, "Poke", wxBitmap(base + "res/poke.png", wxBITMAP_TYPE_PNG), wxNullBitmap, wxITEM_CHECK, "Change values within circuit (Ctrl-1)");
	tb1->AddTool(3202, "Select", wxBitmap(base + "res/select.png", wxBITMAP_TYPE_PNG), wxNullBitmap, wxITEM_CHECK, "Edit selection and add wires (Ctrl-2)");
	tb1->AddTool(3203, "Text", wxBitmap(base + "res/text.png", wxBITMAP_TYPE_PNG), wxNullBitmap, wxITEM_CHECK, "Edit text in circuit (Ctrl-3)");
	tb1->AddTool(3204, "PinInput", wxBitmap(base + "res/pinInput.png", wxBITMAP_TYPE_PNG), "Add Pin (Ctrl-4)");
	tb1->AddTool(3205, "PinOutput", wxBitmap(base + "res/pinOutput.png", wxBITMAP_TYPE_PNG), "Add Pin (Ctrl-5)");
	tb1->AddTool(3206, "NotGate", wxBitmap(base + "res/notGate.png", wxBITMAP_TYPE_PNG), "Add NOT Gate (Ctrl-6)");
	tb1->AddTool(3207, "AndGate", wxBitmap(base + "res/andGate.png", wxBITMAP_TYPE_PNG), "Add AND Gate (Ctrl-7)");
	tb1->AddTool(3208, "OrGate", wxBitmap(base + "res/orGate.png", wxBITMAP_TYPE_PNG), "Add OR Gate (Ctrl-8)");

	tb1->Realize();

	//第二个工具栏
	wxToolBar* tb2 = new wxToolBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
		wxTB_FLAT | wxTB_NODIVIDER);
	tb2->AddTool(3209, "Projtool", wxBitmap(base + "res/projtool.png", wxBITMAP_TYPE_PNG));
	tb2->AddTool(3210, "Projsim", wxBitmap(base + "res/projsim.png", wxBITMAP_TYPE_PNG));
	tb2->AddSeparator();
	tb2->AddTool(3211, "Projlayo", wxBitmap(base + "res/projlayo.png", wxBITMAP_TYPE_PNG));
	tb2->AddTool(3212, "Projapp", wxBitmap(base + "res/projapp.png", wxBITMAP_TYPE_PNG));
	tb2->Realize();

	//第三个工具栏
	wxToolBar* tb3 = new wxToolBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
		wxTB_FLAT | wxTB_NODIVIDER);
	tb3->AddTool(3213, "Addcir", wxBitmap(base + "res/projadd.png", wxBITMAP_TYPE_PNG));
	tb3->AddTool(3214, "Moveup", wxBitmap(base + "res/projup.png", wxBITMAP_TYPE_PNG));
	tb3->AddTool(3215, "Movedown", wxBitmap(base + "res/projdown.png", wxBITMAP_TYPE_PNG));
	tb3->AddTool(3216, "Removecir", wxBitmap(base + "res/projdel.png", wxBITMAP_TYPE_PNG));
	tb3->Realize();

	SetMenuBar(bar);

	//创建分割窗口，左侧为项目树，右侧为电路画布
	wxSplitterWindow* splitter = new wxSplitterWindow(this, wxID_ANY,
		wxDefaultPosition, wxDefaultSize,
		wxSP_3D | wxSP_LIVE_UPDATE); // 添加实时更新标志

	m_leftPanel = new LeftPanel(splitter, nullptr); // 创建左侧面板
	ParamPanel* paramPanel = m_leftPanel->GetParamPanel(); // 获取参数表

	m_canvas = new CircuitCanvas(splitter); // 创建画布
	m_leftPanel = new LeftPanel(splitter, m_canvas); // 创建左侧面板，传入画布指针
	// 选中元件时，让左侧面板刷新属性
	m_canvas->SetOnSelectionChanged([this](const wxString& name) {
		m_leftPanel->ShowProperties(name);
		});
	splitter->SetMinimumPaneSize(4);
	splitter->SplitVertically(m_leftPanel, m_canvas, 220);

	/* 快捷方式 - 修改为双击放置元件 */
	// 使用 lambda 捕获 this 和元件名称
	Bind(wxEVT_TOOL, [this](wxCommandEvent& evt) {
		m_canvas->SetCurrentTool(CircuitCanvas::TOOL_POKE);

		wxToolBar* bar = wxDynamicCast(evt.GetEventObject(), wxToolBar);
		if (bar) {
			bar->ToggleTool(3201, true);
			bar->ToggleTool(3202, false);
			bar->ToggleTool(3203, false);
		}
		}, 3201);

	// Select 工具
	Bind(wxEVT_TOOL, [this](wxCommandEvent& evt) {
		m_canvas->SetCurrentTool(CircuitCanvas::TOOL_SELECT);
		wxToolBar* bar = wxDynamicCast(evt.GetEventObject(), wxToolBar);
		if (bar) {
			bar->ToggleTool(3201, false);
			bar->ToggleTool(3202, true);
			bar->ToggleTool(3203, false);
		}
		}, 3202);

	// Text 工具
	Bind(wxEVT_TOOL, [this](wxCommandEvent& evt) {
		m_canvas->SetCurrentTool(CircuitCanvas::TOOL_TEXT);
		wxToolBar* bar = wxDynamicCast(evt.GetEventObject(), wxToolBar);
		if (bar) {
			bar->ToggleTool(3201, false);
			bar->ToggleTool(3202, false);
			bar->ToggleTool(3203, true);
		}
		}, 3203);

	Bind(wxEVT_TOOL, [this](wxCommandEvent& evt) {
		m_canvas->StartPlacing("Input Pin");
		m_canvas->SetCurrentTool(CircuitCanvas::TOOL_SELECT);
		m_leftPanel->ShowProperties("Input Pin");
		wxToolBar* bar = static_cast<wxToolBar*>(evt.GetEventObject());
		bar->ToggleTool(3201, false);
		bar->ToggleTool(3202, true);
		bar->ToggleTool(3203, false);
		}, 3204);

	Bind(wxEVT_TOOL, [this](wxCommandEvent& evt) {
		m_canvas->StartPlacing("Output Pin");
		m_canvas->SetCurrentTool(CircuitCanvas::TOOL_SELECT);
		m_leftPanel->ShowProperties("Output Pin");
		wxToolBar* bar = static_cast<wxToolBar*>(evt.GetEventObject());
		bar->ToggleTool(3201, false);
		bar->ToggleTool(3202, true);
		bar->ToggleTool(3203, false);
		}, 3205);

	Bind(wxEVT_TOOL, [this](wxCommandEvent& evt) {
		m_canvas->StartPlacing("NOT Gate");
		m_canvas->SetCurrentTool(CircuitCanvas::TOOL_SELECT);
		m_leftPanel->ShowProperties("NOT Gate");
		wxToolBar* bar = static_cast<wxToolBar*>(evt.GetEventObject());
		bar->ToggleTool(3201, false);
		bar->ToggleTool(3202, true);
		bar->ToggleTool(3203, false);
		}, 3206);

	Bind(wxEVT_TOOL, [this](wxCommandEvent& evt) {
		m_canvas->StartPlacing("AND Gate");
		m_canvas->SetCurrentTool(CircuitCanvas::TOOL_SELECT);
		m_leftPanel->ShowProperties("AND Gate");
		wxToolBar* bar = static_cast<wxToolBar*>(evt.GetEventObject());
		bar->ToggleTool(3201, false);
		bar->ToggleTool(3202, true);
		bar->ToggleTool(3203, false);
		}, 3207);

	Bind(wxEVT_TOOL, [this](wxCommandEvent& evt) {
		m_canvas->StartPlacing("OR Gate");
		m_canvas->SetCurrentTool(CircuitCanvas::TOOL_SELECT);
		m_leftPanel->ShowProperties("OR Gate");
		wxToolBar* bar = static_cast<wxToolBar*>(evt.GetEventObject());
		bar->ToggleTool(3201, false);
		bar->ToggleTool(3202, true);
		bar->ToggleTool(3203, false);
		}, 3208);

	// 工具栏第三组：Add / Up / Down / Remove
	Bind(wxEVT_TOOL, [this](wxCommandEvent&) {
		m_leftPanel->GetTree()->AddCircuit();
		}, 3213);

	Bind(wxEVT_TOOL, [this](wxCommandEvent&) {
		m_leftPanel->GetTree()->MoveCircuitUp();
		}, 3214);

	Bind(wxEVT_TOOL, [this](wxCommandEvent&) {
		m_leftPanel->GetTree()->MoveCircuitDown();
		}, 3215);

	Bind(wxEVT_TOOL, [this](wxCommandEvent&) {
		m_leftPanel->GetTree()->RemoveCircuit();
		}, 3216);


	//Bind绑定事件

	/* 菜单栏 */

	//File菜单
	// NEW
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		int ans = wxMessageBox("新建工程将清空当前画布，继续？",
			"确认", wxYES_NO | wxICON_QUESTION, this);
		if (ans != wxYES) return;
		m_canvas->DeleteAllComponents();
		m_canvas->DeleteAllWires();
		m_canvas->Refresh();
		SetTitle("untitled - logisim");
		}, 1001);

	// OPEN
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		wxFileDialog dlg(this, "打开工程", "", "",
			"Logisim project (*.circ)|*.circ",
			wxFD_OPEN | wxFD_FILE_MUST_EXIST);
		if (dlg.ShowModal() != wxID_OK) return;
		wxString file = dlg.GetPath();

		wxXmlDocument doc;
		if (!doc.Load(file) || doc.GetRoot()->GetName() != "circuit") {
			wxMessageBox("非法格式"); return;
		}

		m_canvas->DeleteAllComponents();
		m_canvas->DeleteAllWires();

		// 先读元件
		std::vector<Component> loadedComp;
		wxXmlNode* child = doc.GetRoot()->GetChildren();
		while (child) {
			if (child->GetName() == "comp") {
				Component c = Component::CreateComponent(child->GetAttribute("type"), "");
				c.position.x = wxAtoi(child->GetAttribute("x"));
				c.position.y = wxAtoi(child->GetAttribute("y"));
				c.scale = wxAtof(child->GetAttribute("scale", "1.0"));
				c.boundingBox.SetPosition(c.position);
				c.UpdateScaledBitmap(c.scale);
				loadedComp.push_back(c);
			}
			child = child->GetNext();
		}

		// 再读连线
		child = doc.GetRoot()->GetChildren();
		// OPEN 连线部分
		while (child)
		{
			if (child->GetName() == "wire")
			{
				Wire w;
				w.startPos.x = wxAtoi(child->GetAttribute("x1"));
				w.startPos.y = wxAtoi(child->GetAttribute("y1"));
				w.endPos.x = wxAtoi(child->GetAttribute("x2"));
				w.endPos.y = wxAtoi(child->GetAttribute("y2"));

				// ****** 改用 UID ******
				w.startComponentUID = child->GetAttribute("startUID", "");
				w.endComponentUID = child->GetAttribute("endUID", "");
				w.startPin = wxAtoi(child->GetAttribute("startPin", "-1"));
				w.endPin = wxAtoi(child->GetAttribute("endPin", "-1"));

				// 折点
				wxString segStr = child->GetAttribute("segments", "");
				w.segments.clear();
				wxStringTokenizer tok(segStr, ";");
				while (tok.HasMoreTokens())
				{
					wxString p = tok.GetNextToken();
					long x, y;
					if (p.BeforeFirst(',').ToLong(&x) && p.AfterFirst(',').ToLong(&y))
						w.segments.push_back(wxPoint(x, y));
				}
				if (w.segments.empty()) w.CalculateSegments();

				m_canvas->GetWires().push_back(w);
			}
			child = child->GetNext();
		}

		// 把元件一次性倒进画布
		for (auto& c : loadedComp) m_canvas->AddComponent(c);
		m_canvas->Refresh();
		SetTitle(wxFileName(file).GetFullName() + " - logisim");
		}, 1002);

	// SAVE
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		wxFileDialog dlg(this, "保存工程", "", "",
			"Logisim project (*.circ)|*.circ",
			wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
		if (dlg.ShowModal() != wxID_OK) return;
		wxString file = dlg.GetPath();
		if (!file.EndsWith(".circ")) file += ".circ";

		wxXmlDocument doc;
		wxXmlNode* root = new wxXmlNode(wxXML_ELEMENT_NODE, "circuit");
		doc.SetRoot(root);

		const auto& comps = m_canvas->GetComponents();
		for (const auto& comp : comps) {
			wxXmlNode* n = new wxXmlNode(wxXML_ELEMENT_NODE, "comp");
			n->AddAttribute("type", comp.name);
			n->AddAttribute("x", wxString::Format("%d", comp.position.x));
			n->AddAttribute("y", wxString::Format("%d", comp.position.y));
			n->AddAttribute("scale", wxString::Format("%.2f", comp.scale));
			root->AddChild(n);
		}
		for (const auto& w : m_canvas->GetWires())
		{
			wxXmlNode* n = new wxXmlNode(wxXML_ELEMENT_NODE, "wire");
			n->AddAttribute("x1", wxString::Format("%d", w.startPos.x));
			n->AddAttribute("y1", wxString::Format("%d", w.startPos.y));
			n->AddAttribute("x2", wxString::Format("%d", w.endPos.x));
			n->AddAttribute("y2", wxString::Format("%d", w.endPos.y));

			// ****** 改用 UID ******
			n->AddAttribute("startUID", w.startComponentUID);
			n->AddAttribute("startPin", wxString::Format("%d", w.startPin));
			n->AddAttribute("endUID", w.endComponentUID);
			n->AddAttribute("endPin", wxString::Format("%d", w.endPin));

			// 折点
			wxString seg;
			for (size_t i = 0; i < w.segments.size(); ++i)
			{
				seg += wxString::Format("%d,%d", w.segments[i].x, w.segments[i].y);
				if (i + 1 < w.segments.size()) seg += ";";
			}
			n->AddAttribute("segments", seg);
			root->AddChild(n);
		}
		doc.Save(file);
		SetTitle(wxFileName(file).GetFullName() + " - logisim");
		}, 1003);

	Bind(wxEVT_MENU, [](wxCommandEvent&) {wxMessageBox("Preferences", "File"); }, wxID_PREFERENCES);

	Bind(wxEVT_MENU, [this](wxCommandEvent&) {Close(true); }, wxID_EXIT);
	//Edit菜单
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		// 删除选中的元件
		m_canvas->DeleteSelectedComponents();
		}, wxID_DELETE);

	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		// 全选
		m_canvas->SelectAllComponents();
		m_canvas->SelectAllWires();
		}, wxID_SELECTALL);

	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		// 复制
		m_canvas->CopySelected();
		}, wxID_COPY);

	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		// 粘贴
		m_canvas->Paste();
		}, wxID_PASTE);

	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		// 复制并粘贴（重复）
		m_canvas->DuplicateSelected();
		}, wxID_DUPLICATE);
	// 剪切功能（复制+删除）
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		m_canvas->CopySelected();  // 先复制
		m_canvas->DeleteSelectedComponents();  // 再删除
		m_canvas->DeleteSelectedWires();
		}, wxID_CUT);
	//Project菜单
	Bind(wxEVT_TOOL, [this](wxCommandEvent&) {
		m_leftPanel->GetTree()->AddCircuit();
		}, 3101);
	Bind(wxEVT_MENU, [](wxCommandEvent&) { wxMessageBox("Load logisim lib", "Project"); }, 3102);
	Bind(wxEVT_MENU, [](wxCommandEvent&) { wxMessageBox("Load JAR lib", "Project"); }, 3103);
	Bind(wxEVT_MENU, [](wxCommandEvent&) { wxMessageBox("Unload Libraries", "Project"); }, 3104);
	Bind(wxEVT_TOOL, [this](wxCommandEvent&) {
		m_leftPanel->GetTree()->MoveCircuitUp();
		}, 3105);
	Bind(wxEVT_TOOL, [this](wxCommandEvent&) {
		m_leftPanel->GetTree()->MoveCircuitDown();
		}, 3106);
	Bind(wxEVT_TOOL, [this](wxCommandEvent&) {
		m_leftPanel->GetTree()->RemoveCircuit();
		}, 3107);
	Bind(wxEVT_MENU, [](wxCommandEvent&) { wxMessageBox("Options", "Project"); }, 3108);
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		m_canvas->GenerateNetlist();
		}, 3150);
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		m_canvas->ExportToBookShelf();
		}, 3151);
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {
		m_canvas->ShowNetlistInfo();
		}, 3152);

	//Simulate菜单
	Bind(wxEVT_MENU, [](wxCommandEvent&) {wxLogMessage("Tick Once executed"); }, 4001);
	Bind(wxEVT_MENU, [](wxCommandEvent& e) {bool on = e.IsChecked(); wxLogDebug("Logging=%d", on); }, 4002);
	Bind(wxEVT_MENU, [this](wxCommandEvent&) {m_canvas->PropagateAllSignals();}, 4003);
	//Window菜单
	Bind(wxEVT_MENU, [this](wxCommandEvent&) { Maximize(); }, 5001);
	Bind(wxEVT_MENU, [this](wxCommandEvent&) { Iconize(true); }, 5002);
	Bind(wxEVT_MENU, [this](wxCommandEvent&) { Close(true); }, 5003);
	//Help菜单
	Bind(wxEVT_MENU, [](wxCommandEvent&) {wxMessageBox("Tutorial", "Help"); }, 6001);
	Bind(wxEVT_MENU, [](wxCommandEvent&) {wxMessageBox("About", "Help"); }, wxID_ABOUT);

	wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);
	mainSizer->Add(tb1, 0, wxEXPAND);
	mainSizer->Add(tb2, 0, wxEXPAND);
	mainSizer->Add(tb3, 0, wxEXPAND);
	mainSizer->Add(splitter, 1, wxEXPAND);


	// 创建底部控制面板
	wxBoxSizer* bottomSizer = new wxBoxSizer(wxHORIZONTAL);

	// 添加画布缩放控件
	wxStaticText* zoomLabel = new wxStaticText(this, wxID_ANY, "画布缩放:");
	wxSpinCtrl* zoomSpin = new wxSpinCtrl(this, wxID_ANY);
	zoomSpin->SetRange(25, 400);
	zoomSpin->SetValue(100);
	zoomSpin->SetIncrement(10);
	wxStaticText* zoomPercentLabel = new wxStaticText(this, wxID_ANY, "%");

	// 添加图标缩放控件
	wxStaticText* iconScaleLabel = new wxStaticText(this, wxID_ANY, "图标大小:");
	m_iconScaleSpin = new wxSpinCtrl(this, wxID_ANY);
	m_iconScaleSpin->SetRange(25, 400);
	m_iconScaleSpin->SetValue(100);
	m_iconScaleSpin->SetIncrement(10);
	wxStaticText* iconScalePercentLabel = new wxStaticText(this, wxID_ANY, "%");

	// 添加删除按钮
	wxButton* deleteButton = new wxButton(this, wxID_ANY, "删除选中");
	wxButton* deleteAllButton = new wxButton(this, wxID_ANY, "删除所有");

	// 添加控件到底部面板
	bottomSizer->Add(zoomLabel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 10);
	bottomSizer->Add(zoomSpin, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 5);
	bottomSizer->Add(zoomPercentLabel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 2);

	bottomSizer->AddSpacer(20); // 添加间距

	bottomSizer->Add(iconScaleLabel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 10);
	bottomSizer->Add(m_iconScaleSpin, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 5);
	bottomSizer->Add(iconScalePercentLabel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 2);

	bottomSizer->AddSpacer(20); // 添加间距

	bottomSizer->Add(deleteButton, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 10);
	bottomSizer->Add(deleteAllButton, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 5);

	// 绑定缩放事件
	zoomSpin->Bind(wxEVT_SPINCTRL, [this, zoomSpin](wxSpinEvent&) {
		m_canvas->SetZoom(zoomSpin->GetValue());
		});

	// 绑定图标缩放事件
	m_iconScaleSpin->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) {
		double scale = m_iconScaleSpin->GetValue() / 100.0; // 转换为比例
		m_canvas->SetIconScale(scale);
		});

	// 绑定删除按钮事件
	deleteButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
		m_canvas->DeleteSelectedComponents();
		});

	deleteAllButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
		int result = wxMessageBox("确定要删除所有元件吗？", "确认删除", wxYES_NO | wxICON_QUESTION);
		if (result == wxYES) {
			m_canvas->DeleteAllComponents();
		}
		});

	wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
	outer->Add(mainSizer, 1, wxEXPAND);
	outer->Add(bottomSizer, 0, wxEXPAND | wxLEFT | wxBOTTOM, 4);
	SetSizer(outer);
	Layout();

	// 加速表：Ctrl+1 / Ctrl+2 / Ctrl+T
	wxAcceleratorEntry entries[] = {
		{wxACCEL_CTRL,  '1', 3201},   // Ctrl+1 → Poke
		{wxACCEL_CTRL,  '2', 3202},   // Ctrl+2 → Select
		{wxACCEL_CTRL,  '3', 3203},   // Ctrl+T → Text
		{wxACCEL_CTRL,  '4', 3204},   // Ctrl+4 → PinInput
		{wxACCEL_CTRL,  '5', 3205},   // Ctrl+5 → PinOutput
		{wxACCEL_CTRL,  '6', 3206},   // Ctrl+6 → NotGate
		{wxACCEL_CTRL,  '7', 3207},   // Ctrl+7 → AndGate
		{wxACCEL_CTRL,  '8', 3208},   // Ctrl+8 → OrGate
		{ wxACCEL_CTRL,  'C', wxID_COPY },   // Ctrl+C → 复制
		{wxACCEL_CTRL,  'V', wxID_PASTE},  // Ctrl+V → 粘贴
	    {wxACCEL_CTRL,  'X', wxID_CUT},    // Ctrl+X → 剪切
	    {wxACCEL_CTRL,  'D', wxID_DUPLICATE} // Ctrl+D → 重复
	};
	SetAcceleratorTable(wxAcceleratorTable(WXSIZEOF(entries), entries));
}

void MyFrame::SelectMainCircuit()
{
	ProjectToolTree* tree = m_leftPanel->GetTree(); // 获取工具树
	wxTreeItemId root = tree->GetRootItem(); // 获取根节点

	if (!root.IsOk()) return; // 如果根节点无效，直接返回

	wxTreeItemIdValue cookie; // 用于存储子节点位置的变量
	wxTreeItemId main = tree->GetFirstChild(root, cookie); // 获取根节点的第一个子节点（即 main 节点）
	if (tree->GetItemText(main) == "main") // 确保选中的是 main 节点
	{
		tree->SelectItem(main); // 选中 main 节点
	}
}

//定义应用程序类
class MyApp : public wxApp {
public:
	//这个函数在应用程序启动时被调用,相当于c语言的主函数
	virtual bool OnInit() override;
};

//应用程序类的OnInit函数实现
bool MyApp::OnInit() {
	wxInitAllImageHandlers(); //初始化图像处理器
	MyFrame* frame = new MyFrame("logisim");//标题栏为logisim
	frame->Show(true);
	return true;
}

//宏定义,用来实现应用程序类
wxIMPLEMENT_APP(MyApp);