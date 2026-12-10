#pragma once
// Only the staged legacy composition unit includes this adapter.
#include "../Adapters/DittoPanelOptions.h"
#include "DittoBackend.h"
#include "../Services/DasteHotkeyManager.h"
#include "PanelHostServices.h"
namespace dk::app {
class DittoPanelHost final:public panel::IPanelHostServices{
public:
 IApplicationBackend& backend()noexcept override{return app::backend();}
 ILegacyPanelOptions* legacy()noexcept override{return &app::legacyOptions();}
 void resolvePasteTarget(HWND& r,HWND& c,DWORD pid)noexcept override{try{app::resolvePasteTarget(r,c,pid);}catch(...){app::discardPanelException();r=c=nullptr;}}
 void notifyHistoryDeleted(std::int64_t id)noexcept override{try{app::notifyHistoryDeleted(id);}catch(...){app::discardPanelException();}}
 void requestLegacyEdit(HWND h,std::int64_t id)noexcept override{app::requestLegacyEdit(h,id);}
 void openLegacySettings(HWND h)noexcept override{SendMessageW(h,WM_COMMAND,ID_FIRST_OPTION,0);}
 void reopenDatabase(HWND h)noexcept override{PostMessageW(h,WM_REOPEN_DATABASE,0,0);}
 bool darkSystem()noexcept override{return DarkAppWindows10Setting();}
 HICON windowIcon()noexcept override{return LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDR_MAINFRAME));}
 HICON ownedBrandIcon()noexcept override{return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDR_MAINFRAME),IMAGE_ICON,64,64,LR_DEFAULTCOLOR));}
 void discardException()noexcept override{app::discardPanelException();}
 void stopHotkeys()noexcept override{dk::primaryHotkey.stop();}
 bool hotkeyBound()noexcept override{return dk::primaryHotkey.bound();}
 bool hotkeyRegistered()noexcept override{return dk::primaryHotkey.registered();}
 DWORD hotkeyError()noexcept override{return dk::primaryHotkey.error();}
};
inline DittoPanelHost legacyPanelHost;
inline const bool legacyPanelHostBound=panel::bindHost(legacyPanelHost);
}
