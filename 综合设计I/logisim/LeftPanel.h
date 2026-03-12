#pragma once

#include <wx/panel.h>
#include <wx/splitter.h>

#include "ProjectToolTree.h"
#include "ParamPanel.h"

class LeftPanel : public wxPanel
{
public:
    explicit LeftPanel(wxWindow* parent, CircuitCanvas* canvas);
    ParamPanel* GetParamPanel();
    void ShowProperties(const wxString& componentName);
    void PlaceComponentFromToolbar(const wxString& componentName);
    ProjectToolTree* GetTree() { return m_tree; }
private:
    void OnTreeSel(wxTreeEvent& event);

    ProjectToolTree* m_tree;
    ParamPanel* m_prop;
};