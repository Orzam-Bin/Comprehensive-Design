#pragma once

#include <wx/wx.h>
#include <wx/treectrl.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>

#include "CircuitCanvas.h"
#include "Component.h"

class ProjectToolTree : public wxTreeCtrl
{
public:
    explicit ProjectToolTree(wxWindow* parent, CircuitCanvas* canvas);
    void PlaceComponent(const wxString& componentName);
    void AddCircuit();      // 新增
    void MoveCircuitUp();   // 上移
    void MoveCircuitDown(); // 下移
    void RemoveCircuit();   // 删除
private:
    enum ImgIdx {
        IMG_MAIN, IMG_AND, IMG_OR, IMG_NOT, IMG_INPIN, IMG_OUTPIN, IMG_LED, IMG_PIO, IMG_BTN, IMG_FLD, IMG_CLK, IMG_PRB, IMG_TNL, IMG_NAND, IMG_NOR, IMG_XOR, IMG_XNOR, IMG_MPX, IMG_DMP, IMG_DCD,
        IMG_ADD, IMG_SUB, IMG_MTP, IMG_DVD, IMG_NGT, IMG_CPT, IMG_RAM, IMG_ROM, IMG_TXT, IMG_POKE, IMG_SLT
    };

    wxTreeItemId m_wiring;
    wxTreeItemId m_gates;
    wxTreeItemId m_plexers;
    wxTreeItemId m_arith;
    wxTreeItemId m_mem;
    wxTreeItemId m_io;
    wxTreeItemId m_base;

    CircuitCanvas* m_canvas;
    wxImageList* m_imList;
    wxWindow* m_mainFrame;   // 保存主窗口指针

    void OnActivate(wxTreeEvent& evt);
};