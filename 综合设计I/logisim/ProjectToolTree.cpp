#include "ProjectToolTree.h"

//构造函数
ProjectToolTree::ProjectToolTree(wxWindow* parent, CircuitCanvas* canvas)
    : wxTreeCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTR_DEFAULT_STYLE | wxTR_HAS_BUTTONS),
	m_canvas(canvas), m_imList(new wxImageList(16, 16, true)),m_mainFrame(wxGetTopLevelParent(parent))
{
	auto AddIcon = [this](const wxString& name)
		{
			wxString file = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath() + wxFILE_SEP_PATH + name;
			wxBitmap bmp(file, wxBITMAP_TYPE_PNG);
			if (!bmp.IsOk()) bmp = wxBitmap(16, 16);
			return m_imList->Add(bmp);
		};

	int imgMAIN = AddIcon("res/main.png");
	int imgAND = AddIcon("res/andGate.png");
	int imgOR = AddIcon("res/orGate.png");
	int imgNOT = AddIcon("res/notGate.png");
	int imgINPIN = AddIcon("res/pinInput.png");
	int imgOUTPIN = AddIcon("res/pinOutput.png");
	int imgLED = AddIcon("res/led.png");
	int imgPIO = AddIcon("res/pinOutput.png");
	int imgBTN = AddIcon("res/button.png");
	int imgFLD = AddIcon("res/Folder.png");
	int imgCLK = AddIcon("res/clock.png");
	int imgPRB = AddIcon("res/probe.png");
	int imgTNL = AddIcon("res/tunnel.png");
	int imgNAND = AddIcon("res/nandGate.png");
	int imgNOR = AddIcon("res/norGate.png");
	int imgXOR = AddIcon("res/xorGate.png");
	int imgXNOR = AddIcon("res/xnorGate.png");
	int imgMPX = AddIcon("res/multiplexer.png");
	int imgDMP = AddIcon("res/demultiplexer.png");
	int imgDCD = AddIcon("res/decoder.png");
	int imgADD = AddIcon("res/adder.png");
	int imgSUB = AddIcon("res/subtractor.png");
	int imgMTP = AddIcon("res/multiplier.png");
	int imgDVD = AddIcon("res/divider.png");
	int imgNGT = AddIcon("res/negator.png");
	int imgCPT = AddIcon("res/comparator.png");
	int imgRAM = AddIcon("res/ram.png");
	int imgROM = AddIcon("res/rom.png");
	int imgTXT = AddIcon("res/text.png");
	int imgPOKE = AddIcon("res/poke.png");
	int imgSLT = AddIcon("res/select.png");

	AssignImageList(m_imList);

	wxTreeItemId root = AddRoot("untitled", IMG_FLD);
	wxTreeItemId main = AppendItem(root, "main", IMG_MAIN);
	m_wiring = AppendItem(root, "Wiring", IMG_FLD);
	m_gates = AppendItem(root, "Gates", IMG_FLD);
	m_plexers = AppendItem(root, "Plexers", IMG_FLD);
	m_arith = AppendItem(root, "Arithmetic", IMG_FLD);
	m_mem = AppendItem(root, "Memory", IMG_FLD);
	m_io = AppendItem(root, "Input/Output", IMG_FLD, IMG_FLD);
	m_base = AppendItem(root, "Base", IMG_FLD);

	auto Add = [this](wxTreeItemId parent, const wxString& name)
		{ AppendItem(parent, name); };

	/* wiring */
	AppendItem(m_wiring, "Input Pin", IMG_INPIN);
	AppendItem(m_wiring, "Output Pin", IMG_OUTPIN);
	AppendItem(m_wiring, "Clock", IMG_CLK);
	AppendItem(m_wiring, "Probe", IMG_PRB);
	AppendItem(m_wiring, "Tunnel", IMG_TNL);

	/* gates */
	AppendItem(m_gates, "AND Gate", IMG_AND);
	AppendItem(m_gates, "OR Gate", IMG_OR);
	AppendItem(m_gates, "NOT Gate", IMG_NOT);
	AppendItem(m_gates, "NAND Gate", IMG_NAND);
	AppendItem(m_gates, "NOR Gate", IMG_NOR);
	AppendItem(m_gates, "XOR Gate", IMG_XOR);
	AppendItem(m_gates, "XNOR Gate", IMG_XNOR);

	/* plexers */
	AppendItem(m_plexers, "Multiplexer", IMG_MPX);
	AppendItem(m_plexers, "Demultiplexer", IMG_DMP);
	AppendItem(m_plexers, "Decoder", IMG_DCD);

	/* arithmetic */
	AppendItem(m_arith, "Adder", IMG_ADD);
	AppendItem(m_arith, "Subtractor", IMG_SUB);
	AppendItem(m_arith, "Multiplier", IMG_MTP);
	AppendItem(m_arith, "Divider", IMG_DVD);
	AppendItem(m_arith, "Negator", IMG_NGT);
	AppendItem(m_arith, "Comparator", IMG_CPT);

	/* memory */
	AppendItem(m_mem, "RAM", IMG_RAM);
	AppendItem(m_mem, "ROM", IMG_ROM);

	/* I/O */
	AppendItem(m_io, "Button", IMG_BTN);
	AppendItem(m_io, "LED", IMG_LED);

	/* base */
	AppendItem(m_base, "Poke Tool", IMG_POKE);
	AppendItem(m_base, "Edit Tool", IMG_SLT);
	AppendItem(m_base, "Select Tool", IMG_SLT);
	AppendItem(m_base, "Text Tool", IMG_TXT);
	AppendItem(m_base, "Label", IMG_TXT);

	Expand(root);
	Bind(wxEVT_TREE_ITEM_ACTIVATED, &ProjectToolTree::OnActivate, this);
}

void ProjectToolTree::OnActivate(wxTreeEvent& evt) {
	wxTreeItemId id = evt.GetItem();
	if (!id.IsOk()) return;

	wxString itemText = GetItemText(id);
	if (ItemHasChildren(id)) return;
	if (m_canvas) {
		m_canvas->StartPlacing(itemText);
	}
}

void ProjectToolTree::PlaceComponent(const wxString& componentName) {
	// 加载对应元件的图标
	wxString basePath = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath() + wxFILE_SEP_PATH;
	wxBitmap bmp;


	if (componentName == "Clock") {
		bmp = wxBitmap(basePath + "res/clock.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Probe") {
		bmp = wxBitmap(basePath + "res/probe.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Tunnel") {
		bmp = wxBitmap(basePath + "res/tunnel.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Multiplexer") {
		bmp = wxBitmap(basePath + "res/multiplexer.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Demultiplexer") {
		bmp = wxBitmap(basePath + "res/demultiplexer.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Decoder") {
		bmp = wxBitmap(basePath + "res/decoder.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Adder") {
		bmp = wxBitmap(basePath + "res/adder.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Subtractor") {
		bmp = wxBitmap(basePath + "res/subtractor.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Multiplier") {
		bmp = wxBitmap(basePath + "res/multiplier.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Divider") {
		bmp = wxBitmap(basePath + "res/divider.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Negator") {
		bmp = wxBitmap(basePath + "res/negator.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "Comparator") {
		bmp = wxBitmap(basePath + "res/comparator.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "RAM") {
		bmp = wxBitmap(basePath + "res/ram.png", wxBITMAP_TYPE_PNG);
	}
	else if (componentName == "ROM") {
		bmp = wxBitmap(basePath + "res/rom.png", wxBITMAP_TYPE_PNG);
	}
	else {
		Component comp = Component::CreateComponent(componentName, "");
		bmp = comp.originalBitmap;
	}

	if (bmp.IsOk())
	{
		wxSize cs = m_canvas->GetClientSize();
		wxPoint  center(cs.x / 2, cs.y / 2);

		Component comp = Component::CreateComponent(componentName, "");
		comp.position = center;
		comp.originalBitmap = bmp;
		comp.boundingBox.SetPosition(comp.position);
		comp.UpdateScaledBitmap(1.0);
		m_canvas->AddComponent(comp);
	}
}


static wxVector<wxTreeItemId> GetCircuitSiblings(ProjectToolTree* tree)
{
	wxVector<wxTreeItemId> v;
	wxTreeItemIdValue cookie;
	wxTreeItemId root = tree->GetRootItem();
	if (!root.IsOk()) return v;

	wxTreeItemId child = tree->GetFirstChild(root, cookie);
	while (child.IsOk()) {
		if (!tree->ItemHasChildren(child)) {
			v.push_back(child);
		}
		child = tree->GetNextChild(root, cookie);
	}
	return v;
}

void ProjectToolTree::AddCircuit()
{
	wxTreeItemId root = GetRootItem();
	if (!root.IsOk()) return;

	wxString inputName;
	bool isValidName = false;

	while (!isValidName)
	{
		wxDialog dialog(m_mainFrame, wxID_ANY, "新增电路", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
		wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);
		mainSizer->Add(new wxStaticText(&dialog, wxID_ANY, "请输入电路名称："), 0, wxALL, 10);
		wxTextCtrl* textCtrl = new wxTextCtrl(&dialog, wxID_ANY, "", wxDefaultPosition, wxSize(250, -1));
		mainSizer->Add(textCtrl, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
		wxSizer* buttonSizer = dialog.CreateButtonSizer(wxOK | wxCANCEL);
		mainSizer->Add(buttonSizer, 0, wxALIGN_CENTER | wxALL, 10);

		dialog.SetSizerAndFit(mainSizer);
		dialog.CentreOnParent();

		if (dialog.ShowModal() != wxID_OK)
		{
			return;
		}

		inputName = textCtrl->GetValue().Trim(true).Trim(false);

		if (inputName.IsEmpty())
		{
			wxMessageBox(
				wxT("名称不能为空，请重新输入！"),
				wxT("输入错误"),
				wxOK | wxICON_WARNING
			);
			continue;
		}

		bool isDuplicate = false;
		wxTreeItemIdValue cookie;
		wxTreeItemId child = GetFirstChild(root, cookie);

		while (child.IsOk())
		{
			if (!ItemHasChildren(child) && GetItemText(child) == inputName)
			{
				isDuplicate = true;
				break;
			}
			child = GetNextChild(root, cookie);
		}

		if (isDuplicate)
		{
			wxMessageBox(
				wxT("该名称已存在，请输入其他名称！"),
				wxT("输入错误"),
				wxOK | wxICON_WARNING
			);
			continue;
		}

		isValidName = true;
	}

	wxString name = inputName;
	wxVector<wxTreeItemId> circuits = GetCircuitSiblings(this);
	wxTreeItemId newItem;
	wxTreeItemIdValue cookie;

	if (!circuits.empty())
	{
		newItem = InsertItem(root, circuits.back(), name, IMG_MAIN);
	}
	else
	{
		wxTreeItemId firstFolder = GetFirstChild(root, cookie);
		while (firstFolder.IsOk() && !ItemHasChildren(firstFolder))
		{
			firstFolder = GetNextChild(root, cookie);
		}
		if (firstFolder.IsOk())
		{
			newItem = InsertItem(root, firstFolder, name, IMG_MAIN);
		}
		else
		{
			newItem = AppendItem(root, name, IMG_MAIN);
		}
	}

	EnsureVisible(newItem);
	SelectItem(newItem);
}

void ProjectToolTree::MoveCircuitUp()
{
	wxTreeItemId sel = GetSelection();
	if (!sel.IsOk() || ItemHasChildren(sel)) return;

	wxVector<wxTreeItemId> siblings = GetCircuitSiblings(this);
	if (siblings.size() <= 1) // 如果只有一个电路，直接返回
	{
		wxMessageBox("无法向上移动：只有一个电路。", "操作提示", wxOK | wxICON_INFORMATION);
		return;
	}

	int idx = -1;
	for (size_t i = 0; i < siblings.size(); ++i)
		if (siblings[i] == sel) { idx = (int)i; break; }
	if (idx <= 0) return; // 如果选中的电路已经是第一个，直接返回

	wxString txt1 = GetItemText(sel);
	int img1 = GetItemImage(sel);
	wxTreeItemId prev = siblings[idx - 1];

	SetItemText(sel, GetItemText(prev));
	SetItemImage(sel, GetItemImage(prev));
	SetItemText(prev, txt1);
	SetItemImage(prev, img1);

	SelectItem(prev);
}

void ProjectToolTree::MoveCircuitDown()
{
	wxTreeItemId sel = GetSelection();
	if (!sel.IsOk() || ItemHasChildren(sel)) return;

	wxVector<wxTreeItemId> siblings = GetCircuitSiblings(this);
	if (siblings.size() <= 1) // 如果只有一个电路，直接返回
	{
		wxMessageBox("无法向下移动：只有一个电路。", "操作提示", wxOK | wxICON_INFORMATION);
		return;
	}

	int idx = -1;
	for (size_t i = 0; i < siblings.size(); ++i)
		if (siblings[i] == sel) { idx = (int)i; break; }
	if (idx < 0 || idx == (int)siblings.size() - 1) return; // 如果选中的电路已经是最后一个，直接返回

	wxString txt1 = GetItemText(sel);
	int img1 = GetItemImage(sel);
	wxTreeItemId next = siblings[idx + 1];

	SetItemText(sel, GetItemText(next));
	SetItemImage(sel, GetItemImage(next));
	SetItemText(next, txt1);
	SetItemImage(next, img1);

	SelectItem(next);
}

void ProjectToolTree::RemoveCircuit()
{
	wxTreeItemId sel = GetSelection();
	if (!sel.IsOk() || ItemHasChildren(sel)) return;

	wxVector<wxTreeItemId> siblings = GetCircuitSiblings(this);
	if (siblings.size() <= 1) // 如果只有一个电路，直接返回
	{
		wxMessageBox("无法删除：只有一个电路。", "操作提示", wxOK | wxICON_INFORMATION);
		return;
	}

	wxString name = GetItemText(sel);
	int ret = wxMessageBox(wxString::Format("确定要删除电路 \"%s\" 吗？", name),
		"确认删除", wxYES_NO | wxICON_QUESTION, this);
	if (ret == wxYES) Delete(sel);
}