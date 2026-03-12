#include "ParamPanel.h"

ParamPanel::ParamPanel(wxWindow* parent)
	: wxPropertyGrid(parent, wxID_ANY,
		wxDefaultPosition, wxDefaultSize,
		wxPG_DEFAULT_STYLE | wxPG_SPLITTER_AUTO_CENTER)
{
	
}

void ParamPanel::ShowProps(const wxString& componentName) {
	Clear();                 // 先清空
	if (componentName == "AND Gate" || componentName == "OR Gate" || componentName == "NOT Gate")
	{
		Append(new wxStringProperty("Label", wxPG_LABEL, componentName));
		Append(new wxIntProperty("Inputs", wxPG_LABEL, componentName == "NOT Gate" ? 1 : 2));
		SetPropertyAttribute("Inputs", wxPG_ATTR_MIN, 1);
		SetPropertyAttribute("Inputs", wxPG_ATTR_MAX, 32);
		Append(new wxBoolProperty("Negated", wxPG_LABEL, false));
	}
	else if (componentName == "Button")
	{
		Append(new wxStringProperty("Label", wxPG_LABEL, "Btn"));
		Append(new wxBoolProperty("High When Pressed", wxPG_LABEL, true));
	}
	else if (componentName == "LED")
	{
		Append(new wxStringProperty("Label", wxPG_LABEL, "LED"));
		Append(new wxColourProperty("Color", wxPG_LABEL, *wxRED));
		Append(new wxBoolProperty("Active On High", wxPG_LABEL, true));
	}
	else if (componentName == "Pin")
	{
		Append(new wxStringProperty("Label", wxPG_LABEL, "Pin"));
		wxArrayString choices;
		choices.Add("Input");
		choices.Add("Output");
		Append(new wxEnumProperty("Type", wxPG_LABEL, choices));
		Append(new wxIntProperty("Bit Width", wxPG_LABEL, 1));
		Append(new wxBoolProperty("Three-state", wxPG_LABEL, false));
		Append(new wxBoolProperty("Pull Resistor", wxPG_LABEL, false));
	}
	else
	{
		// 默认显示一些通用属性
		Append(new wxStringProperty("Component", wxPG_LABEL, componentName));
		Append(new wxStringProperty("Label", wxPG_LABEL, componentName));
		Append(new wxIntProperty("X Position", wxPG_LABEL, 0));
		Append(new wxIntProperty("Y Position", wxPG_LABEL, 0));
	}

	// 刷新显示
	Refresh();
}