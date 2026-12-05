#pragma once
#include "DialogInlineEdit.h"
namespace dk::dialogChrome {
// Compatibility names for the parameter dialog; every field now shares
// the same implementation and focus/opacity rules.
struct InlineNumber {static bool editing(HWND hwnd){return inputEditing(hwnd);}};
inline bool styleInlineNumber(HWND hwnd,const PanelTheme& theme,bool high){return styleInlineEdit(hwnd,theme,high,InlineKind::number);}
}
