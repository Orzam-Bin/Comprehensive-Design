#include "LeftPanel.h"

LeftPanel::LeftPanel(wxWindow* parent, CircuitCanvas* canvas)
    : wxPanel(parent, wxID_ANY)
{
    wxBoxSizer* sz = new wxBoxSizer(wxVERTICAL);
    m_tree = new ProjectToolTree(this, canvas);
    m_prop = new ParamPanel(this);

    wxSplitterWindow* split = new wxSplitterWindow(this, wxID_ANY,
        wxDefaultPosition, wxDefaultSize,
        wxSP_3D | wxSP_LIVE_UPDATE);
    m_tree->Reparent(split);
    m_prop->Reparent(split);
    split->SetMinimumPaneSize(60);
    split->SplitHorizontally(m_tree, m_prop, 300);

    sz->Add(split, 1, wxEXPAND);
    SetSizer(sz);

    m_tree->Bind(wxEVT_TREE_SEL_CHANGED, &LeftPanel::OnTreeSel, this);
}

// GetParamPanel 方法的实现
ParamPanel* LeftPanel::GetParamPanel()
{
    return m_prop;
}

// ShowProperties 方法的实现
void LeftPanel::ShowProperties(const wxString& componentName)
{
    m_prop->ShowProps(componentName);
}

// PlaceComponentFromToolbar 方法的实现
void LeftPanel::PlaceComponentFromToolbar(const wxString& componentName)
{
    m_tree->PlaceComponent(componentName);
}

// OnTreeSel 方法的实现
void LeftPanel::OnTreeSel(wxTreeEvent& event)
{
    wxTreeItemId id = m_tree->GetSelection();
    if (!id.IsOk()) return;
    wxString txt = m_tree->GetItemText(id);
    m_prop->ShowProps(txt);
}