"""Patch a clean, pinned Ditto checkout for opt-in Daste integration."""
import argparse
from pathlib import Path
import shutil
import subprocess

PIN = 'a80fd3536bc407cac8cce43b5682022282ace983'
ROOT = Path(__file__).resolve().parents[1]

def replace_once(data, old, new):
    old, new = old.encode(), new.encode()
    if b'\r\n' in data:
        old = old.replace(b'\n', b'\r\n')
        new = new.replace(b'\n', b'\r\n')
    if data.count(old) != 1:
        raise ValueError('Upstream anchor changed')
    return data.replace(old, new, 1)

def stage(checkout):
    checkout = Path(checkout).resolve(strict=True)
    if checkout == (ROOT / 'vendor/Ditto').resolve():
        raise ValueError('Do not patch vendor submodule')
    def git(*args):
        return subprocess.check_output(['git','-C',str(checkout),*args],text=True).strip()
    if git('rev-parse','HEAD') != PIN or git('status','--porcelain'):
        raise ValueError('Expected clean pinned checkout')
    if (checkout / 'DK').exists():
        raise ValueError('DK already exists')
    changes = {}
    def edit(name, old, new):
        p=checkout/name
        data=changes.get(p,p.read_bytes())
        changes[p]=replace_once(data,old,new)
    edit('src/MainFrm.cpp','#include "DatabaseUtilities.h"','#include "DatabaseUtilities.h"\n#include "../DK/App/EmbeddedHistory.h"')
    edit('src/MainFrm.cpp','        //If they still have the shift/ctrl keys down','        if(dk_native::show(m_hWnd)) { m_quickPaste.HideQPasteWnd(); return 0; }\n        //If they still have the shift/ctrl keys down')
    # Route tray/menu/command-line paths, not just WM_HOTKEY.
    edit('src/MainFrm.cpp','void CMainFrame::OnFirstShowquickpaste()\n{','void CMainFrame::OnFirstShowquickpaste()\n{\n    if(dk_native::show(m_hWnd)) { m_quickPaste.HideQPasteWnd(); return; }')
    edit('src/MainFrm.cpp','void CMainFrame::ShowQPasteWithActiveWindowCheck()\n{','void CMainFrame::ShowQPasteWithActiveWindowCheck()\n{\n    if(dk_native::show(m_hWnd)) { m_quickPaste.HideQPasteWnd(); return; }')
    edit('src/MainFrm.cpp','KillTimer(DELAYED_SHOW_DITTO_TIMER);\n\t\t\tm_quickPaste.ShowQPasteWnd(this, false, false, FALSE);','KillTimer(DELAYED_SHOW_DITTO_TIMER);\n\t\t\tif(!dk_native::show(m_hWnd)) m_quickPaste.ShowQPasteWnd(this, false, false, FALSE);')
    edit('src/MainFrm.cpp','else if(lParam)\n\t{\n\t\tm_quickPaste.HideQPasteWnd();','else if(lParam)\n\t{\n        dk_native::close();\n\t\tm_quickPaste.HideQPasteWnd();')
    edit('src/MainFrm.cpp','m_thread.Start(this);\n\n    return 0;','m_thread.Start(this);\n    wchar_t previewOpen[4] = {};\n    if(::GetEnvironmentVariableW(L"DASTE_OPEN_ON_START",previewOpen,4)==1 && previewOpen[0]==L\'1\') {\n        ::SetPropW(m_hWnd,L"Daste.UiStage",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(10)));\n        ::PostMessageW(m_hWnd, WM_OPEN_CLOSE_WINDOW, TRUE, FALSE);\n    }\n\n    return 0;')
    edit('src/MainFrm.cpp','LRESULT CMainFrame::OnOpenCloseWindow(WPARAM wParam, LPARAM lParam)\n{\n\tif(wParam)\n\t{','LRESULT CMainFrame::OnOpenCloseWindow(WPARAM wParam, LPARAM lParam)\n{\n\tif(wParam)\n\t{\n        if(dk_native::show(m_hWnd,false)) { m_quickPaste.HideQPasteWnd(); return TRUE; }')
    edit('src/CP_Main.cpp','::SendMessage(hWnd, WM_SHOW_TRAY_ICON, TRUE, TRUE);','{\n            wchar_t previewOpen[4] = {};\n            if(::GetEnvironmentVariableW(L"DASTE_OPEN_ON_START",previewOpen,4)==1 && previewOpen[0]==L\'1\')\n                ::PostMessageW(hWnd, WM_OPEN_CLOSE_WINDOW, TRUE, FALSE);\n            else ::SendMessage(hWnd, WM_SHOW_TRAY_ICON, TRUE, TRUE);\n        }')
    edit('src/MainFrm.cpp','void CMainFrame::OnDestroy()\n{','void CMainFrame::OnDestroy()\n{\n    dk_native::close();')
    edit('src/ExternalWindowTracker.h','void SendPaste(bool activateTarget);','void SendPaste(bool activateTarget, HWND expectedTarget = NULL, HWND expectedFocus = NULL);')
    edit('src/ExternalWindowTracker.cpp','void ExternalWindowTracker::SendPaste(bool activateTarget)\n{','void ExternalWindowTracker::SendPaste(bool activateTarget, HWND expectedTarget, HWND expectedFocus)\n{\n    auto stillFocused = [&]() {\n        if(!expectedTarget) return true;\n        GUITHREADINFO info = {}; info.cbSize = sizeof(info);\n        return IsWindow(expectedTarget) && IsWindow(expectedFocus) && ::GetForegroundWindow()==expectedTarget && GetGUIThreadInfo(GetWindowThreadProcessId(expectedTarget,NULL), &info) && info.hwndFocus==expectedFocus;\n    };\n    if(!stillFocused()) return;')
    edit('src/ExternalWindowTracker.cpp',"//can't run an elevated app when running windows app\n\tif(CGetSetOptions::GetIsWindowsApp() == FALSE &&\n\t\tpasteAsAdmin &&\n\t\ttheApp.UACThreadRunning() == false)\n\t{\n\t\tLog(StrF(_T(\"Passing paste off to uac aware app\")));","if(expectedTarget && pasteAsAdmin) return;\n\t//can't run an elevated app when running windows app\n\tif(CGetSetOptions::GetIsWindowsApp() == FALSE &&\n\t\tpasteAsAdmin &&\n\t\ttheApp.UACThreadRunning() == false)\n\t{\n\t\tLog(StrF(_T(\"Passing paste off to uac aware app\")));")
    edit('src/ExternalWindowTracker.cpp','send.SetKeyDownDelay(sendKeysDelay);\n\t\tsend.SendKeys(csPasteString, true);','if(!stillFocused()) return;\n\t\tsend.SetKeyDownDelay(sendKeysDelay);\n\t\tsend.SendKeys(csPasteString, true);')
    # The pinned CP_Main uses C++17 and MSVC's legacy conformance mode.
    # EmbeddedHistory and its transitive headers are C++17-compatible.
    # Do not change the project/PCH language mode; standalone CMake modules remain C++20.
    shutil.copytree(ROOT/'DK',checkout/'DK')
    for path,data in changes.items():
        path.write_bytes(data)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout')
    stage(parser.parse_args().checkout)
