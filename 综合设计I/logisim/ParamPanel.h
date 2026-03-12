#pragma once

#include <wx/propgrid/propgrid.h>//用于构造信息栏
#include <wx/propgrid/advprops.h>//数字/布尔等属性

class ParamPanel : public wxPropertyGrid
{
public:
	// 构造函数
	explicit ParamPanel(wxWindow* parent);

	// 根据元件名填充不同属性
	void ShowProps(const wxString& componentName);
};