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
    # Native activation is independent of Ditto's legacy CHotKey object.
    # Migrate the primary key once and register it on CMainFrame's WM_HOTKEY route.
    edit('src/CP_Main.cpp','#include "CP_Main.h"','#include "CP_Main.h"\n#include "../DK/Services/DasteHotkeyManager.h"')
    # MFC's legacy IDR_MAINFRAME accelerator consumes F6 (ID_NEXT_PANE)
    # before dispatching to the Daste panel. Native HWND keyboard input is
    # handled by its own window procedure, not the old frame accelerators.
    edit('src/MainFrm.cpp','BOOL CMainFrame::PreTranslateMessage(MSG *pMsg)\n{','''BOOL CMainFrame::PreTranslateMessage(MSG *pMsg)
{
    if(dk_native::panel && (pMsg->hwnd==dk_native::panel || ::IsChild(dk_native::panel,pMsg->hwnd) || pMsg->hwnd==dk_native::searchBox || pMsg->hwnd==dk_native::searchHost) &&
       pMsg->message>=WM_KEYFIRST && pMsg->message<=WM_KEYLAST)
        return FALSE; // Dispatch normally to the native Daste window.
''')
    # Keep Ditto's real tray commands and dynamic enable/check/translated state.
    # Only replace presentation; if custom rendering is unavailable, use the
    # original stock menu with its original owner and command routing.
    edit('src/NTray.cpp','LRESULT CTrayNotifyIcon::OnTrayNotification(WPARAM wParam, LPARAM lParam)','''#ifdef _AFX
extern bool DasteTrackTrayMenu(HWND owner, HMENU menu, int x, int y);
#endif
LRESULT CTrayNotifyIcon::OnTrayNotification(WPARAM wParam, LPARAM lParam)''')
    edit('src/NTray.cpp','::TrackPopupMenu(pSubMenu->m_hMenu, TPM_LEFTBUTTON, ptCursor.x, ptCursor.y, 0, m_NotifyIconData.hWnd, NULL);','''if (!DasteTrackTrayMenu(m_NotifyIconData.hWnd, pSubMenu->m_hMenu, ptCursor.x, ptCursor.y))
        ::TrackPopupMenu(pSubMenu->m_hMenu, TPM_LEFTBUTTON, ptCursor.x, ptCursor.y, 0, m_NotifyIconData.hWnd, NULL);''')
    edit('src/MainFrm.cpp','LRESULT CMainFrame::OnTrayNotification(WPARAM wParam, LPARAM lParam)','''bool DasteTrackTrayMenu(HWND owner, HMENU menu, int x, int y)
{
    wchar_t native[4]{};
    if(::GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",native,4)==1&&native[0]==L'0')return false;
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
    if(::SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON))return false;
    BOOL reader=FALSE;
    if(::SystemParametersInfoW(SPI_GETSCREENREADER,0,&reader,0)&&reader)return false;
    if(dk_native::activeMenu)return false;
    ::RemovePropW(owner,L"Daste.MenuFallbackReason");
    // Ask MFC to refresh each command before copying its state into the menu.
    ::SendMessageW(owner,WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(menu),0);
    const long appearanceMode=CGetSetOptions::GetProfileLong(_T("DasteAppearance"),0);
    const bool dark=appearanceMode==2||(appearanceMode==0&&DarkAppWindows10Setting());
    const bool material=CGetSetOptions::GetProfileLong(_T("DasteAcrylic"),1)!=0;
    const int backdropMode=static_cast<int>(CGetSetOptions::GetProfileLong(_T("DasteMaterialMode"),3));
    const int opacity=static_cast<int>(CGetSetOptions::GetProfileLong(_T("DasteAcrylicTint"),12));
    if(!dk_native::panel)dk_native::loadPersistentGlassParameters();
    const auto& style=dk_native::uiStyle;
    try{
        dk::NativeMenu popup;
        if(!popup.prepare(owner,menu,dark?style.dark:style.light,false,style.menuFont,style.menuRow,style.menuRadius,style.menuHighlightRadius,material,dark,backdropMode,opacity)){
            ::SetPropW(owner,L"Daste.MenuFallbackReason",reinterpret_cast<HANDLE>(INT_PTR(8)));
            return false;
        }
        UINT result=0;
        dk_native::activeMenu=&popup;
        const bool shown=popup.trackTray(owner,x,y,result);
        dk_native::activeMenu=nullptr;
        if(!shown)return false;
        if(result&&::IsWindow(owner))::PostMessageW(owner,WM_COMMAND,result,0);
        return true;
    }catch(...){dk_native::activeMenu=nullptr;return false;}
}
LRESULT CMainFrame::OnTrayNotification(WPARAM wParam, LPARAM lParam)''')
    # The real tray command uses Daste's diagnostic dialog, not the stock MFC list.
    edit('src/MainFrm.cpp','void CMainFrame::OnFirstGlobalhotkeys()\n{','void CMainFrame::OnFirstGlobalhotkeys()\n{\n    if(dk_native::showGlobalHotkeys(m_hWnd)) return;')
    # Route normal tray and command-line settings to the native center.
    edit('src/MainFrm.cpp','void CMainFrame::OnFirstOption()\n{','void CMainFrame::OnFirstOption()\n{\n    if(dk_native::showSettings(m_hWnd)) { m_quickPaste.HideQPasteWnd(); return; }')
    # Load the Daste language before MainFrm creates its tray menu.
    edit('src/CP_Main.cpp','\tCString csFile = CGetSetOptions::GetLanguageFile();','''\tCString csFile = CGetSetOptions::GetLanguageFile();
    wchar_t dkNativeLanguage[4]={};
    if(!(::GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",dkNativeLanguage,4)==1 && dkNativeLanguage[0]==L'0')){
        const bool chinese=CGetSetOptions::GetProfileLong(_T("DasteLanguage"),1)==1;
        csFile=chinese?_T("Chinese Simplified"):_T("English");
        CGetSetOptions::SetLanguageFile(csFile);
    }''')
    edit('src/CP_Main.cpp','g_HotKeys.RegisterAll();\n\tStartCopyThread();','''DWORD dasteKey=0;
    if(dk::nativeHotkeyEnabled()&&theApp.m_pDittoHotKey){
        auto* legacy=theApp.m_pDittoHotKey;
        const long migrated=CGetSetOptions::GetProfileLong(_T("DastePrimaryHotkey"),-1);
        dasteKey=migrated<0?legacy->GetKey():static_cast<DWORD>(migrated);
        if(migrated<0)CGetSetOptions::SetProfileLong(_T("DastePrimaryHotkey"),dasteKey);
        if(legacy->IsRegistered())legacy->Unregister();
        legacy->SetKey(LOWORD(dasteKey));
    }
    if(dk::nativeHotkeyEnabled())
        dk::primaryHotkey.start(m_MainhWnd,dasteKey);
    g_HotKeys.RegisterAll();
\tStartCopyThread();''')
    # Keep the core keyboard page synchronized with the native preset menu.
    edit('src/OptionsKeyBoard.cpp','#include "OptionsKeyBoard.h"','#include "OptionsKeyBoard.h"\n#include "../DK/Services/DasteHotkeyManager.h"')
    edit('src/OptionsKeyBoard.cpp','g_HotKeys.UnregisterAll();','g_HotKeys.UnregisterAll();\n    if(dk::primaryHotkey.active())dk::primaryHotkey.editBinding(true);')
    edit('src/OptionsKeyBoard.cpp','COptionsKeyBoard::~COptionsKeyBoard()\n{','COptionsKeyBoard::~COptionsKeyBoard()\n{\n    if(dk::primaryHotkey.active())dk::primaryHotkey.editBinding(false);')
    edit('src/OptionsKeyBoard.cpp','g_HotKeys.SaveAllKeys();','''if(dk::primaryHotkey.active()){
        auto& primary=dk::primaryHotkey;
        primary.editBinding(false);
        DWORD failure=0;
        const DWORD chord=theApp.m_pDittoHotKey->GetKey();
        const DWORD proposed=chord==LOWORD(primary.key())?primary.key():chord;
        if(!primary.change(proposed,failure)){
            g_HotKeys.SetKeys(keys);
            primary.editBinding(true);
            CString error;
            error.Format(_T("Shortcut unavailable (Windows %lu)"), failure);
            MessageBox(error);
            return FALSE;
        }
        CGetSetOptions::SetProfileLong(_T("DastePrimaryHotkey"),primary.key());
        primary.editBinding(true);
    }
    g_HotKeys.SaveAllKeys();''')
    edit('src/HotKeys.cpp','*pX = i-1;', '*pX = i;')
    # The diagnostic list keeps Ditto's secondary rows but the primary
    # activation row belongs to the native manager, including physical mode.
    edit('src/GlobalClips.cpp','#include "GlobalClips.h"','#include "GlobalClips.h"\n#include "../DK/Services/DasteHotkeyManager.h"\n#include "../DK/UI/Localization.h"')
    edit('src/GlobalClips.cpp','if(pHotKey->m_Key <= 0)','''const auto& primary=dk::primaryHotkey;
        const bool activation=primary.active()&&pHotKey==theApp.m_pDittoHotKey;
        const DWORD key=activation?LOWORD(primary.key()):pHotKey->m_Key;
        if(key==0)''')
    edit('src/GlobalClips.cpp','strItem = pHotKey->m_Name;', 'strItem = activation?CString(L"Daste"):pHotKey->m_Name;')
    edit('src/GlobalClips.cpp','strItem = pHotKey->GetHotKeyDisplay();','strItem = CHotKey::GetHotKeyDisplayStatic(key);')
    edit('src/GlobalClips.cpp','if(pHotKey->IsRegistered())','''if(activation&&primary.bound()&&!primary.registered())
        {
            strItem=dk::translate(L"Physical key priority",CGetSetOptions::GetProfileLong(_T("DasteLanguage"),1)==1);
        }
        else if(activation?primary.registered():pHotKey->IsRegistered())''')
    # Route Daste WM_HOTKEY directly through CMainFrame. Tray/menu and
    # command-line requests continue through WM_OPEN_CLOSE_WINDOW.
    edit('src/MainFrm.cpp','LRESULT CMainFrame::OnHotKey(WPARAM wParam, LPARAM lParam)\n{','LRESULT CMainFrame::OnHotKey(WPARAM wParam, LPARAM lParam)\n{\n    if(dk::primaryHotkey.owns(wParam)) {\n        if(dk_native::show(m_hWnd,true)) { m_quickPaste.HideQPasteWnd(); return TRUE; }\n    }')
    # Reload the stock tray menu after Daste changes language at runtime.
    edit('src/MainFrm.cpp','ON_MESSAGE(WM_OPTIONS_CLOSED, OnOptionsClosed)','ON_MESSAGE(WM_OPTIONS_CLOSED, OnOptionsClosed)\n\tON_MESSAGE(WM_APP+0x53, OnDasteLanguageChanged)')
    edit('src/MainFrm.h','afx_msg LRESULT OnOptionsClosed(WPARAM wParam, LPARAM lParam);','afx_msg LRESULT OnOptionsClosed(WPARAM wParam, LPARAM lParam);\n    afx_msg LRESULT OnDasteLanguageChanged(WPARAM, LPARAM);')
    edit('src/MainFrm.cpp','LRESULT CMainFrame::OnOptionsClosed(WPARAM wParam, LPARAM lParam)\n{','''LRESULT CMainFrame::OnDasteLanguageChanged(WPARAM, LPARAM)
{
    m_trayIcon.SetMenu(NULL, IDR_MENU);
    theApp.m_Language.UpdateTrayIconRightClickMenu(&m_trayIcon.GetMenu());
    return TRUE;
}
LRESULT CMainFrame::OnOptionsClosed(WPARAM wParam, LPARAM lParam)
{''')
    edit('src/MainFrm.cpp','    theApp.UpdateMenuConnectCV(pCmdUI->m_pMenu, ID_FIRST_TOGGLECONNECTCV);','''    theApp.UpdateMenuConnectCV(pCmdUI->m_pMenu, ID_FIRST_TOGGLECONNECTCV);
    if(pCmdUI->m_pMenu){
        CString current;
        pCmdUI->m_pMenu->GetMenuString(ID_FIRST_TOGGLECONNECTCV,current,MF_BYCOMMAND);
        if(current==_T("Connect To Clipboard"))
            pCmdUI->SetText(theApp.m_Language.GetString(_T("DasteConnectClipboard"),_T("Connect To Clipboard")));
        else if(current==_T("Disconnect from Clipboard."))
            pCmdUI->SetText(theApp.m_Language.GetString(_T("DasteDisconnectClipboard"),_T("Disconnect from Clipboard.")));
    }''')
    edit('src/MainFrm.cpp','void CMainFrame::OnFirstShowquickpaste()\n{','void CMainFrame::OnFirstShowquickpaste()\n{\n    theApp.m_activeWnd.TrackActiveWnd(true);\n    if(dk_native::show(m_hWnd)) { m_quickPaste.HideQPasteWnd(); return; }')
    edit('src/MainFrm.cpp','void CMainFrame::ShowQPasteWithActiveWindowCheck()\n{','void CMainFrame::ShowQPasteWithActiveWindowCheck()\n{\n    theApp.m_activeWnd.TrackActiveWnd(true);\n    if(dk_native::show(m_hWnd)) { m_quickPaste.HideQPasteWnd(); return; }')
    edit('src/MainFrm.cpp','KillTimer(DELAYED_SHOW_DITTO_TIMER);\n\t\t\tm_quickPaste.ShowQPasteWnd(this, false, false, FALSE);','KillTimer(DELAYED_SHOW_DITTO_TIMER);\n\t\t\tif(!dk_native::show(m_hWnd)) m_quickPaste.ShowQPasteWnd(this, false, false, FALSE);')
    edit('src/MainFrm.cpp','else if(lParam)\n\t{\n\t\tm_quickPaste.HideQPasteWnd();','else if(lParam)\n\t{\n        dk_native::close();\n\t\tm_quickPaste.HideQPasteWnd();')
    edit('src/MainFrm.cpp','m_thread.Start(this);\n\n    return 0;','m_thread.Start(this);\n    dk_native::restoreSyncService(m_hWnd);\n    ::SetPropW(m_hWnd,L"Daste.ProgramVersion",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(dk::programVersion)));\n    wchar_t previewOpen[4] = {};\n    if(::GetEnvironmentVariableW(L"DASTE_OPEN_ON_START",previewOpen,4)==1 && previewOpen[0]==L\'1\') {\n        ::SetPropW(m_hWnd,L"Daste.UiStage",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(10)));\n        ::PostMessageW(m_hWnd, WM_OPEN_CLOSE_WINDOW, TRUE, FALSE);\n    }\n\n    return 0;')
    edit('src/MainFrm.cpp','LRESULT CMainFrame::OnOpenCloseWindow(WPARAM wParam, LPARAM lParam)\n{\n\tif(wParam)\n\t{','LRESULT CMainFrame::OnOpenCloseWindow(WPARAM wParam, LPARAM lParam)\n{\n\tif(wParam)\n\t{\n        if(dk_native::show(m_hWnd,lParam==dk::DasteHotkeyManager::activationTag)) { m_quickPaste.HideQPasteWnd(); return TRUE; }')
    edit('src/CP_Main.cpp','::SendMessage(hWnd, WM_SHOW_TRAY_ICON, TRUE, TRUE);','{\n            wchar_t previewOpen[4] = {};\n            if(::GetEnvironmentVariableW(L"DASTE_OPEN_ON_START",previewOpen,4)==1 && previewOpen[0]==L\'1\')\n                ::PostMessageW(hWnd, WM_OPEN_CLOSE_WINDOW, TRUE, FALSE);\n            else ::SendMessage(hWnd, WM_SHOW_TRAY_ICON, TRUE, TRUE);\n        }')
    edit('src/MainFrm.cpp','void CMainFrame::OnDestroy()\n{','void CMainFrame::OnDestroy()\n{\n    dk::primaryHotkey.stop();\n    dk_native::shutdownSyncService();\n    dk_native::close();')
    edit('src/ExternalWindowTracker.h','void SendPaste(bool activateTarget);','void SendPaste(bool activateTarget, HWND expectedTarget = NULL, HWND expectedFocus = NULL);')
    edit('src/ExternalWindowTracker.cpp','void ExternalWindowTracker::SendPaste(bool activateTarget)\n{','void ExternalWindowTracker::SendPaste(bool activateTarget, HWND expectedTarget, HWND expectedFocus)\n{\n    auto stillFocused = [&]() {\n        if(!expectedTarget) return true;\n        GUITHREADINFO info = {}; info.cbSize = sizeof(info);\n        return IsWindow(expectedTarget) && IsWindow(expectedFocus) && ::GetForegroundWindow()==expectedTarget && GetGUIThreadInfo(GetWindowThreadProcessId(expectedTarget,NULL), &info) && info.hwndFocus==expectedFocus;\n    };\n    if(!stillFocused()) return;')
    edit('src/ExternalWindowTracker.cpp',"//can't run an elevated app when running windows app\n\tif(CGetSetOptions::GetIsWindowsApp() == FALSE &&\n\t\tpasteAsAdmin &&\n\t\ttheApp.UACThreadRunning() == false)\n\t{\n\t\tLog(StrF(_T(\"Passing paste off to uac aware app\")));","if(expectedTarget && pasteAsAdmin) return;\n\t//can't run an elevated app when running windows app\n\tif(CGetSetOptions::GetIsWindowsApp() == FALSE &&\n\t\tpasteAsAdmin &&\n\t\ttheApp.UACThreadRunning() == false)\n\t{\n\t\tLog(StrF(_T(\"Passing paste off to uac aware app\")));")
    edit('src/ExternalWindowTracker.cpp','send.SetKeyDownDelay(sendKeysDelay);\n\t\tsend.SendKeys(csPasteString, true);','if(!stillFocused()) return;\n\t\tsend.SetKeyDownDelay(sendKeysDelay);\n\t\tsend.SendKeys(csPasteString, true);')
    # Source labels are optional local UI metadata. No executable path/title or clipboard format added.
    edit('src/Clip.h','#include "Misc.h"','#include "Misc.h"\n#include "../DK/Core/ClipboardPayload.h"')
    edit('src/Clip.h','\tint m_id;','\tint m_id;\n    CString m_dasteOwnerExe;\n    dk::ClipboardPayload m_dastePayload;')
    edit('src/CopyThread.cpp','\tCClip* pClip = new CClip;','    dk::win32::Win32ClipboardCapturePort dkCapturePort;\n    const auto dkCaptureObservation = dkCapturePort.observe();\n    if(!dkCaptureObservation.ready()) return;\n    const DWORD dkSequence = static_cast<DWORD>(dkCaptureObservation.token.generation);\n    HWND dkOwner = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(dkCaptureObservation.token.owner));\n    DWORD dkPid = 0;\n    if(dkOwner) ::GetWindowThreadProcessId(dkOwner,&dkPid);\n    CString dkExe;\n    if(dkSequence && dkPid && dkPid != ::GetCurrentProcessId()) {\n        HANDLE proc = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,dkPid);\n        if(proc) {\n            wchar_t image[MAX_PATH] = {}; DWORD len = MAX_PATH;\n            if(::QueryFullProcessImageNameW(proc,0,image,&len)) {\n                const wchar_t* tail = wcsrchr(image,L\'\\\\\');\n                if(tail && tail[1]) dkExe = tail+1;\n            }\n            ::CloseHandle(proc);\n        }\n    }\n\tCClip* pClip = new CClip;')
    edit('src/CopyThread.cpp','\tif(m_LocalConfig.m_bAsyncCopy)','    DWORD dkAfterPid=0;\n    if(dkOwner && ::GetClipboardOwner()==dkOwner) ::GetWindowThreadProcessId(dkOwner,&dkAfterPid);\n    if(dkSequence && dkSequence==::GetClipboardSequenceNumber() && dkAfterPid==dkPid && dkExe.GetLength()>0 && dkExe.GetLength()<=128)\n        pClip->m_dasteOwnerExe=dkExe;\n\tif(m_LocalConfig.m_bAsyncCopy)')
    edit('src/Clip.cpp','\tif(bResult)\n\t{\n\t\tif(CGetSetOptions::m_csPlaySoundOnCopy.IsEmpty() == FALSE)','\tif(bResult)\n\t{\n        if(!m_dasteOwnerExe.IsEmpty() && m_id>0 && !m_bIsGroup) {\n            try {\n                theApp.m_db.execDML(_T("CREATE TABLE IF NOT EXISTS daste_ui_source(clip_id INTEGER PRIMARY KEY,owner_exe TEXT NOT NULL CHECK(length(owner_exe) BETWEEN 1 AND 128))"));\n                theApp.m_db.execDML(_T("CREATE TRIGGER IF NOT EXISTS daste_ui_source_delete AFTER DELETE ON Main BEGIN DELETE FROM daste_ui_source WHERE clip_id=OLD.lID; END"));\n                auto st=theApp.m_db.compileStatement(_T("INSERT OR IGNORE INTO daste_ui_source(clip_id,owner_exe) VALUES(?,?)"));\n                st.bind(1,m_id); st.bind(2,static_cast<LPCTSTR>(m_dasteOwnerExe)); st.execDML();\n            } catch(CException* ex) {if(ex)ex->Delete();} catch(...) {}\n        }\n\t\tif(CGetSetOptions::m_csPlaySoundOnCopy.IsEmpty() == FALSE)')
    edit("src/Clip.h","    CString m_dasteOwnerExe;","    CString m_dasteOwnerExe;\n    std::vector<BYTE> m_dasteOwnerIcon;")
    edit("src/CopyThread.cpp","#include \"CopyThread.h\"","#include \"CopyThread.h\"\n#include \"../DK/UI/Renderer/WindowsOwnerIcon.h\"")
    edit("src/CopyThread.cpp","        pClip->m_dasteOwnerExe=dkExe;","    {\n        auto icon=dk::cachedOwnerIcon(dkOwner,dkPid,dkExe.GetString());\n        DWORD iconPid=0;\n        if(::GetClipboardOwner()==dkOwner) ::GetWindowThreadProcessId(dkOwner,&iconPid);\n        if(dkSequence==::GetClipboardSequenceNumber() && iconPid==dkPid) {\n            pClip->m_dasteOwnerExe=dkExe;\n            pClip->m_dasteOwnerIcon=std::move(icon);\n        }\n    }")
    edit("src/Clip.cpp","st.bind(1,m_id); st.bind(2,static_cast<LPCTSTR>(m_dasteOwnerExe)); st.execDML();","st.bind(1,m_id); st.bind(2,static_cast<LPCTSTR>(m_dasteOwnerExe)); st.execDML();\n                if(m_dasteOwnerIcon.size()==16384) {\n                    theApp.m_db.execDML(_T(\"CREATE TABLE IF NOT EXISTS daste_ui_app_icon(owner_exe TEXT COLLATE NOCASE PRIMARY KEY NOT NULL CHECK(length(owner_exe) BETWEEN 1 AND 128),pixels BLOB NOT NULL CHECK(typeof(pixels)='blob' AND length(pixels)=16384)) WITHOUT ROWID\"));\n                    auto ic=theApp.m_db.compileStatement(_T(\"INSERT OR IGNORE INTO daste_ui_app_icon(owner_exe,pixels) SELECT ?,? WHERE (SELECT count(*) FROM daste_ui_app_icon)<1024\"));\n                    ic.bind(1,static_cast<LPCTSTR>(m_dasteOwnerExe)); ic.bind(2,m_dasteOwnerIcon.data(),16384); ic.execDML();\n                }")
    # The foreground application rules run in ClipboardViewer. Recheck the
    # actual clipboard owner here as well; the foreground can be different
    # (e.g. a password manager copying while another application is active).
    edit('src/CopyThread.cpp','#include "../DK/UI/Renderer/WindowsOwnerIcon.h"','#include "../DK/UI/Renderer/WindowsOwnerIcon.h"\n#include "../Shared/Tokenizer.h"\n#include "WildCardMatch.h"\n#include "../DK/Adapters/Win32ClipboardCapturePort.h"\n#include "../DK/Adapters/Win32LoadedClipFormatsReader.h"\n#include "../DK/Services/ClipboardCaptureCoordinator.h"')
    edit('src/CopyThread.cpp','\tCClip* pClip = new CClip;', '''    if(!dkExe.IsEmpty()) {
        CString name=dkExe;name.MakeLower();
        CString excluded=CGetSetOptions::GetCopyAppExclude();excluded.MakeLower();
        CTokenizer rules(excluded,CGetSetOptions::GetCopyAppSeparator());
        CString rule;
        while(rules.Next(rule)) {
            rule.Trim();
            if(!rule.IsEmpty() && CWildCardMatch::WildMatch(rule,name,""))
                return;
        }
    }
    auto dkSameClipboard=[&]() {
        return dkCapturePort.validate(dkCaptureObservation.token)==dk::ClipboardCaptureStatus::observed;
    };
    if(!dkSameClipboard())return;
	CClip* pClip = new CClip;''')
    edit('src/CopyThread.cpp','bResult = pClip->LoadFromClipboard(pSupportedTypes, activeWindow);','''if(!dkSameClipboard()) { delete pClip; return; }
            delete pClip;
            pClip=new CClip;
            pClip->m_copyReason=theApp.GetCopyReason();
            bResult = pClip->LoadFromClipboard(pSupportedTypes, true, activeWindow, activeWindowTitle);''')
    edit('src/CopyThread.cpp','\tif(pClip != NULL &&\n\t\tgroupId > -1)','''    // Snapshot Ditto's already-loaded formats; preserve the original CClip.
    dk::win32::Win32LoadedClipFormatsReader<CClipFormats> dkPayloadReader(pClip->m_Formats);
    auto dkPayloadResult = dk::ClipboardCaptureCoordinator::captureObserved(
        dkCapturePort, dkPayloadReader, dkCaptureObservation.token);
    if(dkPayloadResult.captured())
        pClip->m_dastePayload = std::move(dkPayloadResult.payload);
    else
        pClip->m_dastePayload.clear(); // Optional snapshot failure must not drop the legacy clip.
    if(pClip != NULL &&
        groupId > -1)''')
    edit('src/Clip.cpp','void CClip::Clear()\n{','void CClip::Clear()\n{\n    m_dastePayload.clear();')
    edit('src/Clip.cpp','void CClip::EmptyFormats()\n{','void CClip::EmptyFormats()\n{\n    m_dastePayload.clear();')
    edit('src/Clip.cpp','m_globalMoveToGroupShortCut = clip.m_globalMoveToGroupShortCut;','m_globalMoveToGroupShortCut = clip.m_globalMoveToGroupShortCut;\n    m_dastePayload = clip.m_dastePayload;')
    edit('src/CopyThread.cpp','\tif(m_LocalConfig.m_bAsyncCopy)','    // Never queue bytes attributed to an earlier clipboard generation.\n    if(!dkSameClipboard()) { delete pClip; return; }\n\tif(m_LocalConfig.m_bAsyncCopy)')
    # The existing opt-out format policy is user-configurable. Reject invalid
    # or inaccessible explicit opt-out payloads when the policy is enabled,
    # rather than reading beyond a short HGLOBAL or treating it as permission.
    edit('src/Clip.cpp','''		if (includeInHistory != nullptr)
		{
			bool doReturn = false;

			DWORD* data = static_cast<DWORD*>(GlobalLock(includeInHistory));
			if (data != nullptr)
			{			
				if(*data == 0)
				{
					Log(_T("CanIncludeInClipboardHistory is 0, skipping this clipboard change"));
					doReturn = true;
				}

				GlobalUnlock(includeInHistory);				
			}

			GlobalFree(includeInHistory);
			if (doReturn)
			{
				oleData.Release();
				return FALSE;
			}
		}''','''        bool permitted=false;
        if(includeInHistory!=nullptr) {
            if(GlobalSize(includeInHistory)>=sizeof(DWORD)) {
                const DWORD* data=static_cast<const DWORD*>(GlobalLock(includeInHistory));
                if(data) { permitted=*data==1; GlobalUnlock(includeInHistory); }
            }
            GlobalFree(includeInHistory);
        }
        if(!permitted) { oleData.Release(); return FALSE; }''')
    # Duplicate clips return before the ordinary metadata block. Reuse the exact
    # staged block so an existing Chrome entry can acquire its missing app icon.
    clip_path=checkout/'src/Clip.cpp'
    clip_bytes=changes[clip_path]
    newline=b'\r\n' if b'\r\n' in clip_bytes else b'\n'
    clip_text=clip_bytes.decode('utf-8',errors='surrogateescape').replace('\r\n','\n')
    begin=clip_text.index('        if(!m_dasteOwnerExe.IsEmpty() && m_id>0 && !m_bIsGroup) {')
    end=clip_text.index('\n\t\tif(CGetSetOptions::m_csPlaySoundOnCopy.IsEmpty()',begin)
    metadata=clip_text[begin:end]
    edit('src/Clip.cpp','\t\t\t\tm_id = nID;\n','\t\t\t\tm_id = nID;\n'+metadata+'\n')
    # Runtime auto-capture ticket is obtained at the original clipboard
    # observation, never at a later commit. Only genuine new local inserts.
    edit('src/Clip.h','    dk::ClipboardPayload m_dastePayload;','    dk::ClipboardPayload m_dastePayload;\n    std::uint64_t m_dasteAutoEpoch = 0;')
    edit('src/CopyThread.cpp','#include "../DK/Services/ClipboardCaptureCoordinator.h"','#include "../DK/Services/ClipboardCaptureCoordinator.h"\n#include "../DK/Services/AutoCaptureMailbox.h"')
    edit('src/CopyThread.cpp','    dk::win32::Win32ClipboardCapturePort dkCapturePort;','    const auto dkAutoEpoch=dk::sync::autoCaptureMailbox.epoch();\n    dk::win32::Win32ClipboardCapturePort dkCapturePort;')
    edit('src/CopyThread.cpp','    if(!dkSameClipboard()) { delete pClip; return; }\n\tif(m_LocalConfig.m_bAsyncCopy)','''    // Explicit clipboard privacy markers are conservatively excluded even
    // when the ordinary local history opt-out preference is disabled.
    auto dkPrivateFormat=[](const wchar_t* name){
        const UINT fmt=::RegisterClipboardFormatW(name);
        return !fmt||::IsClipboardFormatAvailable(fmt)!=FALSE;
    };
    const bool dkPrivate=dkPrivateFormat(L"CanIncludeInClipboardHistory")||
        dkPrivateFormat(L"CanUploadToCloudClipboard")||dkPrivateFormat(L"ExcludeClipboardContentFromMonitorProcessing");
    bool dkKnownFormats=true;
    const UINT dkPng=::RegisterClipboardFormatW(L"PNG");
    for(INT_PTR i=0;i<pClip->m_Formats.GetSize();++i) {
        const auto fmt=pClip->m_Formats.ElementAt(i).m_cfType;
        if(fmt!=CF_UNICODETEXT&&fmt!=CF_TEXT&&fmt!=CF_LOCALE&&fmt!=CF_DIB&&fmt!=17&&(!dkPng||fmt!=dkPng))
            dkKnownFormats=false;
    }
    if(dkAutoEpoch&&!dkKnownFormats)dk::sync::autoCaptureMailbox.record(dk::sync::CaptureIssue::unknownFormat);
    if(dkAutoEpoch&&dkKnownFormats&&
       dk::sync::autoCaptureMailbox.allows(dkAutoEpoch,pClip->m_dasteOwnerExe.GetString(),pClip->m_dastePayload,dkPrivate))
        pClip->m_dasteAutoEpoch=dkAutoEpoch;
    if(!dkSameClipboard()) { delete pClip; return; }
\tif(m_LocalConfig.m_bAsyncCopy)''')
    edit('src/Clip.cpp','#include "Clip.h"','#include "Clip.h"\n#include "../DK/Services/AutoCaptureMailbox.h"')
    edit('src/Clip.cpp','void CClip::Clear()\n{\n    m_dastePayload.clear();','void CClip::Clear()\n{\n    m_dasteAutoEpoch=0;\n    m_dastePayload.clear();')
    edit('src/Clip.cpp','void CClip::EmptyFormats()\n{\n    m_dastePayload.clear();','void CClip::EmptyFormats()\n{\n    m_dasteAutoEpoch=0;\n    m_dastePayload.clear();')
    edit('src/Clip.cpp','    m_dastePayload = clip.m_dastePayload;','    m_dastePayload = clip.m_dastePayload;\n    m_dasteAutoEpoch=0; // copies are not fresh native observations')
    edit('src/Clip.cpp','\t\tif(CGetSetOptions::m_csPlaySoundOnCopy.IsEmpty() == FALSE)','''        // This is the new-record success path, not duplicate reordering.
        if(m_dasteAutoEpoch&&!m_bIsGroup&&m_id>0) {
            const auto db=CGetSetOptions::GetDBPath();
            dk::sync::autoCaptureMailbox.submit(m_dasteAutoEpoch,db.GetString(),m_id,
                static_cast<std::int32_t>(m_CRC),m_dasteOwnerExe.GetString(),m_dastePayload);
            m_dasteAutoEpoch=0;
        }
\t\tif(CGetSetOptions::m_csPlaySoundOnCopy.IsEmpty() == FALSE)''')
    # Notify only after actual persisted batches (including duplicate reordering).
    edit('src/MainFrmThread.cpp','int count = pLocalClips->AddToDB(true);\n\n\tLog(StrF(_T("SaveCopyclips After AddToDb, Count: %d"), count));','int count = pLocalClips->AddToDB(true);\n    if(count > 0) dk::historyCommitted();\n\n\tLog(StrF(_T("SaveCopyclips After AddToDb, Count: %d"), count));')
    edit('src/MainFrmThread.cpp','#include "MainFrmThread.h"','#include "MainFrmThread.h"\n#include "../DK/Services/HistoryCommitted.h"')
    # Visible shell identity; independent executable/profile/mutex patches follow.
    edit('src/MainFrm.cpp','SetWindowText(_T("Ditto"));','SetWindowText(_T("Daste"));')
    edit('src/MainFrm.cpp','m_trayIcon.SetBalloonDetails(msg, _T("Ditto"), CTrayNotifyIcon::BalloonStyle::Info, CGetSetOptions::GetBalloonTimeout());',
         'm_trayIcon.SetBalloonDetails(msg, _T("Daste"), CTrayNotifyIcon::BalloonStyle::Info, CGetSetOptions::GetBalloonTimeout());')
    edit('src/MainFrm.cpp','m_trayIcon.SetBalloonDetails(pMsg->GetBuffer(), _T("Ditto"),',
         'm_trayIcon.SetBalloonDetails(pMsg->GetBuffer(), _T("Daste"),')
    edit('src/NoDbFrameWnd.cpp','m_trayIcon.SetBalloonDetails(msg, _T("Ditto"),',
         'm_trayIcon.SetBalloonDetails(msg, _T("Daste"),')
    edit('src/MainFrm.cpp','Ditto is running minimized, Ditto can be opened by hot keys or by clicking the task tray icon',
         'Daste is running minimized, Daste can be opened by hot keys or by clicking the task tray icon')
    edit('src/MainFrm.cpp','m_trayIcon.Create(this, IDR_MENU, _T("Ditto"),','m_trayIcon.Create(this, IDR_MENU, _T("Daste"),')
    edit('src/CP_Main.cpp','m_trayIcon.SetTooltipText(_T("Ditto"));','m_trayIcon.SetTooltipText(_T("Daste"));')
    edit('src/CP_Main.cpp','cs = _T("Ditto ");','cs = _T("Daste ");')
    edit('src/CP_Main.cpp','BOOL CCP_MainApp::InitInstance()\n{','BOOL CCP_MainApp::InitInstance()\n{\n    using SetAppId=HRESULT (WINAPI*)(PCWSTR);\n    if(auto shell=::GetModuleHandleW(L"shell32.dll")){if(auto setId=reinterpret_cast<SetAppId>(::GetProcAddress(shell,"SetCurrentProcessExplicitAppUserModelID")))setId(L"Daste.ClipboardHistory");}')
    # Existing compatible Ditto databases: validate read-only, copy, and open the Daste copy.
    # Do not let upstream ValidDB drop/recreate triggers or rename a user DB.
    edit('src/DatabaseUtilities.cpp','#include "DatabaseUtilities.h"','#include "DatabaseUtilities.h"\n#include "../DK/Adapters/ExistingDittoDb.h"')
    edit('src/DatabaseUtilities.cpp','BOOL CheckDBExists(CString csDBPath)\n{','''BOOL CheckDBExists(CString csDBPath)
{
    if(dk::nativeDaste()){
        if(csDBPath.IsEmpty()&&!dk::debugSession()){
            auto original=dk::discoverDittoDb();
            if(!original.empty()){
                auto target=dk::defaultDasteDatabasePath();
                if(!target.empty()&&dk::compatibleDittoDb(target.c_str())){
                    csDBPath=target.c_str();
                }else if(!target.empty()&&!dk::existingLocalDb(target.c_str())&&dk::backupDittoDb(original.c_str(),target.c_str())){
                    CGetSetOptions::SetProfileString(_T("DasteImportedDittoSource"),CString(original.c_str()));
                    csDBPath=target.c_str();
                }else{
                    // Never open the original Ditto DB writable, even if a backup fails.
                    // Let the normal first-run path create an independent Daste DB;
                    // if the intended destination already exists but is incompatible,
                    // fail closed rather than replacing it.
                    if(!target.empty()&&dk::existingLocalDb(target.c_str()))return FALSE;
                }
                if(!csDBPath.IsEmpty()){
                    CGetSetOptions::SetDBPath(csDBPath);
                    CGetSetOptions::SetCheckForMaxEntries(FALSE);
                    CGetSetOptions::SetCheckForExpiredEntries(FALSE);
                }
            }
        }
        // Repair older Daste installations that had adopted Ditto's live path.
        if(!csDBPath.IsEmpty()&&!dk::debugSession()){
            auto original=dk::discoverDittoDb();
            std::wstring selected(csDBPath.GetString(),csDBPath.GetLength());
            if(!original.empty()&&dk::sameDatabasePath(selected,original)){
                auto target=dk::defaultDasteDatabasePath();
                if(target.empty())return FALSE;
                if(dk::existingLocalDb(target.c_str()))target=dk::importedDatabasePath(target);
                if(target.empty()||!dk::backupDittoDb(original.c_str(),target.c_str()))return FALSE;
                csDBPath=target.c_str();
                CGetSetOptions::SetDBPath(csDBPath);
                CGetSetOptions::SetProfileString(_T("DasteImportedDittoSource"),CString(original.c_str()));
                CGetSetOptions::SetCheckForMaxEntries(FALSE);
                CGetSetOptions::SetCheckForExpiredEntries(FALSE);
            }
        }
        if(!csDBPath.IsEmpty()&&dk::existingLocalDb(csDBPath.GetString()))
            return dk::compatibleDittoDb(csDBPath.GetString())?OpenDatabase(csDBPath):FALSE;
    }''')
    # Only one Daste-specific Run value; never read/write the original Ditto Run entry.
    edit('src/Options.cpp','RegQueryValueEx(hkRun, GetAppName(), NULL, NULL, NULL, NULL)','RegQueryValueEx(hkRun, _T("Daste"), NULL, NULL, NULL, NULL)')
    edit('src/Options.cpp','void CGetSetOptions::SetRunOnStartUp(BOOL bRun)\n{','''void CGetSetOptions::SetRunOnStartUp(BOOL bRun)
{
    wchar_t debug[4]={};
    if(::GetEnvironmentVariableW(L"DASTE_DEBUG_SESSION",debug,4)==1&&debug[0]==L'1')return;
''')
    edit('src/Options.cpp','::RegSetValueEx(hkRun, GetAppName(), NULL, REG_SZ,\n\t\t\t(BYTE*)(LPCTSTR)sExeName, sExeName.GetLength()*sizeof(TCHAR));','''CString quoted;quoted.Format(_T("%c%s%c"),34,sExeName.GetString(),34);sExeName=quoted;
        ::RegSetValueEx(hkRun, _T("Daste"), NULL, REG_SZ,
            (BYTE*)(LPCTSTR)sExeName, (sExeName.GetLength()+1)*sizeof(TCHAR));''')
    edit('src/Options.cpp','::RegDeleteValue(hkRun, GetAppName());','::RegDeleteValue(hkRun, _T("Daste"));')
    # The portable profile conversion must not rewrite the shared startup value.
    edit('src/Options.cpp','SetRunOnStartUp(GetRunOnStartUp());','/* Daste: startup registration changes only on explicit user request. */')
    # Daste and its core settings use the same selected language. The stock
    # upstream fallback (DASTE_NATIVE_PANEL=0) keeps its independent preference.
    edit('src/MainFrm.cpp','\t\tm_pOptions = new COptionsSheet(_T(""));','''        wchar_t dkNative[4]={};
        if(!(::GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",dkNative,4)==1 && dkNative[0]==L'0')){
            const bool chinese=CGetSetOptions::GetProfileLong(_T("DasteLanguage"),1)==1;
            CString current=CGetSetOptions::GetLanguageFile();
            CString desired=chinese?_T("Chinese Simplified"):_T("English");
            if((chinese || current.IsEmpty() || current==_T("Chinese Simplified") || current==_T("English")) &&
                theApp.m_Language.LoadLanguageFile(desired))
                CGetSetOptions::SetLanguageFile(desired);
        }
\t\tm_pOptions = new COptionsSheet(_T(""));''')
    edit('src/OptionsSheet.cpp','SetWindowText(_T("Options"));','SetWindowText(theApp.m_Language.GetString("DasteOptionsTitle", "Options"));')
    edit('src/OptionsGeneral.cpp','int nIndex = m_cbLanguage.AddString(find.GetFileTitle());','''CString name=find.GetFileTitle();
        if(name==_T("Chinese Simplified"))name=theApp.m_Language.GetString("DasteChineseName", "Chinese Simplified");
        else if(name==_T("English"))name=theApp.m_Language.GetString("DasteEnglishName", "English");
        int nIndex = m_cbLanguage.AddString(name);''')
    def edit_all(name, old, new, count):
        p=checkout/name
        data=changes.get(p,p.read_bytes())
        a,b=old.encode(),new.encode()
        if b'\r\n' in data:
            a,b=a.replace(b'\n',b'\r\n'),b.replace(b'\n',b'\r\n')
        if data.count(a)!=count: raise ValueError('Upstream multi-anchor changed: '+name)
        changes[p]=data.replace(a,b)
    edit_all('src/OptionsGeneral.cpp','m_cbLanguage.GetLBText(m_cbLanguage.GetCurSel(), csLanguage);','''m_cbLanguage.GetLBText(m_cbLanguage.GetCurSel(), csLanguage);
        if(csLanguage==theApp.m_Language.GetString("DasteChineseName", "Chinese Simplified"))csLanguage=_T("Chinese Simplified");
        else if(csLanguage==theApp.m_Language.GetString("DasteEnglishName", "English"))csLanguage=_T("English");''',2)
    edit('src/OptionsGeneral.cpp','MessageBox(cs, _T("Ditto"), MB_OK);\n\t\t}\n\t}\n\n\tCString toSavePath;', '''MessageBox(cs, _T("Ditto"), MB_OK);
        }else{
            if(csLanguage==_T("Chinese Simplified") || csLanguage==_T("English"))
                CGetSetOptions::SetProfileLong(_T("DasteLanguage"),csLanguage==_T("Chinese Simplified")?1:0);
        }
    }

    CString toSavePath;''')
    edit_all('src/OptionsGeneral.cpp','cs.Format(_T("Font - %s (%d)"),','cs.Format(theApp.m_Language.GetString("DasteFontFormat", "Font - %s (%d)"),',3)
    for english,key in [('Click','DasteClick'),('Double Click','DasteDoubleClick'),('Right Click','DasteRightClick'),('Middle Click','DasteMiddleClick')]:
        edit_all('src/QuickPasteKeyboard.cpp','AddString(_T("'+english+'"));','AddString(theApp.m_Language.GetString("'+key+'", "'+english+'"));',2)
    # Every remaining direct quick-paste entry (group, theme and preference reload)
    # stays in the native panel unless the user explicitly selected diagnostic mode.
    edit_all('src/MainFrm.cpp','m_quickPaste.ShowQPasteWnd(this, false, true, FALSE);','if(!dk_native::show(m_hWnd,false)) m_quickPaste.ShowQPasteWnd(this, false, true, FALSE);',2)
    edit_all('src/MainFrm.cpp','m_quickPaste.ShowQPasteWnd(this, true, false, true);','if(!dk_native::show(m_hWnd,false)) m_quickPaste.ShowQPasteWnd(this, true, false, true);',2)
    # Separate Daste executable, registry, portable profile, temp directory and mutexes.
    edit("src/CP_Main.cpp","CString csMutex(\"Ditto Is Now Running\");","CString csMutex(\"Daste.ClipboardHistory.Instance\");")
    edit("src/CP_Main.cpp","_T(\"DittoAdminPaste_%d\")","_T(\"DasteAdminPaste_%d\")")
    edit("src/UAC_Thread.cpp","_T(\"DittoAdminPaste_%d\")","_T(\"DasteAdminPaste_%d\")")
    edit("src/Options.h","\"Software\\\\Ditto\"","\"Software\\\\Daste\"")
    edit("src/Options.cpp","csPath += \"Ditto.Settings\";","csPath += \"Daste.Settings\";")
    edit("src/Options.cpp","csPath += \"Ditto_WindowsApp\\\\\";","csPath += \"Daste_WindowsApp\\\\\";")
    edit("src/Options.cpp","csPath += \"Ditto_ChocolateyApp\\\\\";","csPath += \"Daste_ChocolateyApp\\\\\";")
    edit("src/Options.cpp","csPath += \"Ditto\\\\\";","csPath += \"Daste\\\\\";")
    edit("src/Options.cpp","csPath += _T(\"Ditto\\\\\");","csPath += _T(\"Daste\\\\\");")
    edit_all("src/Options.cpp","CString csApp(_T(\"Ditto\"));","CString csApp(_T(\"Daste\"));",2)
    edit("src/Options.cpp","WritePrivateProfileInt(_T(\"Ditto\"),","WritePrivateProfileInt(_T(\"Daste\"),")
    edit("src/Options.cpp","WritePrivateProfileString(_T(\"Ditto\"),","WritePrivateProfileString(_T(\"Daste\"),")
    edit("src/Options.cpp","CString CGetSetOptions::GetAppName()\n{\n\treturn \"Ditto\";","CString CGetSetOptions::GetAppName()\n{\n\treturn \"Daste\";")
    edit("src/Options.cpp","void CGetSetOptions::LoadSettings()\n{","void CGetSetOptions::LoadSettings()\n{\n    dk::migratePortableDasteProfile();")
    edit("src/Options.cpp","#include \"stdafx.h\"","#include \"stdafx.h\"\n#include \"../DK/Services/DasteProfileMigration.h\"")
    edit("src/Options.cpp","return GetProfileLong(\"MainhWnd\", 0);","return dk::validatedMainWindow(GetProfileLong(\"MainhWnd\", 0));")
    edit("src/HotKeys.cpp","_T(\"%s_%d\"), m_Name, hkType","_T(\"Daste_%s_%d\"), m_Name, hkType")
    edit("src/HotKeys.cpp","_T(\"HK_VALIDATE\")","_T(\"Daste_HK_VALIDATE\")")
    edit("src/DatabaseUtilities.cpp","csDefaultPath + \"Ditto.db\"","csDefaultPath + \"Daste.db\"")
    edit_all("CP_Main.vcxproj",">Ditto</TargetName>",">Daste</TargetName>",10)
    edit_all("CP_Main.vcxproj","Ditto.exe</OutputFile>","Daste.exe</OutputFile>",6)
    edit("src/HotKeys.cpp","bool CHotKey::Register()\n{","bool CHotKey::Register()\n{\n    if(m_Name==_T(\"DittoHotKey\")&&dk::nativeHotkeyEnabled())return true;")
    edit("src/HotKeys.cpp","#include \"HotKeys.h\"","#include \"HotKeys.h\"\n#include \"../DK/Services/DasteHotkeyManager.h\"")
    # Patch About's generated labels rather than attempting to translate data,
    # names, paths, version numbers or URLs.
    for old,key in [('    Version ','DasteVersion'),('    Sqlite Version ','DasteSqliteVersion'),('    Exe Path ','DasteExePath'),('    DB Path ','DasteDbPath')]:
        edit('src/About.cpp','"'+old+'"','theApp.m_Language.GetString("'+key+'", "'+old+'")')
    for old,key in [('Credits','DasteCredits'),('Addins','DasteAddins')]:
        edit('src/About.cpp','m_List.AddString(_T("'+old+'"));','m_List.AddString(theApp.m_Language.GetString("'+key+'", "'+old+'"));')
    edit('src/About.cpp','csText += " 64bit";','csText += theApp.m_Language.GetString("Daste64Bit", " 64bit");')
    edit('src/About.cpp','csText += " 32bit";','csText += theApp.m_Language.GetString("Daste32Bit", " 32bit");')
    # Extend pinned upstream Chinese resources, retaining attribution and IDs.
    from localize_core_options import localized_chinese
    lang=checkout/'Debug/Language/Chinese Simplified.xml'
    changes[lang]=localized_chinese(lang.read_text(encoding='utf-8-sig')).encode('utf-8')
    main_unit = r'<ClCompile Include="src\MainFrm.cpp" />'
    edit('CP_Main.vcxproj', main_unit, main_unit + r'''
    <ClCompile Include="DK\UI\Renderer\LiquidGlass.cpp">
      <PrecompiledHeader>NotUsing</PrecompiledHeader>
      <LanguageStandard>stdcpp20</LanguageStandard>
      <ConformanceMode>true</ConformanceMode>
    </ClCompile>
    <ClCompile Include="DK\Services\WindowsPeerConnection.cpp">
      <PrecompiledHeader>NotUsing</PrecompiledHeader>
      <LanguageStandard>stdcpp20</LanguageStandard>
      <ConformanceMode>true</ConformanceMode>
      <PreprocessorDefinitions>WIN32_LEAN_AND_MEAN;NOMINMAX;%(PreprocessorDefinitions)</PreprocessorDefinitions>
    </ClCompile>''')
    # The pinned CP_Main uses C++17 and MSVC's legacy conformance mode.
    # EmbeddedHistory and its transitive headers are C++17-compatible.
    # Do not change the project/PCH language mode; standalone CMake modules remain C++20.
    subprocess.check_call([__import__('sys').executable,str(ROOT/'scripts/make-daste-icons.py'),str(checkout)])
    shutil.copytree(ROOT/'DK',checkout/'DK')
    resource=checkout/'CP_Main.rc'
    raw=resource.read_bytes()
    enc='utf-16' if raw.startswith((b'\xff\xfe',b'\xfe\xff')) else 'latin-1'
    rc=raw.decode(enc)
    for key in ('FileDescription','ProductName'):
        old='VALUE "'+key+'", "Ditto"'
        if rc.count(old)!=1: raise ValueError('Resource brand anchor changed: '+key)
        rc=rc.replace(old,'VALUE "'+key+'", "Daste"',1)
    old='VALUE "OriginalFilename", "Ditto"'
    if rc.count(old)!=1: raise ValueError('OriginalFilename resource anchor changed')
    rc=rc.replace(old,'VALUE "OriginalFilename", "Daste.exe"',1)
    # Rebrand only visible dialog/menu captions, not resource IDs, database
    # names, XML lookup keys, registry keys, URLs, or upstream attribution.
    import re
    def brand_caption(m):
        value=m.group(2)
        if 'http' in value.lower() or 'copyright' in value.lower() or 'license' in value.lower() or '.db' in value.lower():return m.group(0)
        return m.group(1)+re.sub(r'\bDitto\b','Daste',value)+m.group(3)
    rc=re.sub(r'(?m)^(\s*(?:CAPTION|LTEXT|CTEXT|RTEXT|CONTROL|PUSHBUTTON|DEFPUSHBUTTON|MENUITEM|POPUP)\s+")([^"\r\n]*)(")',brand_caption,rc)
    rc=re.sub(r'(?m)^(\s*FONT\s+\d+,\s*)"[^"\r\n]+",\s*\d+,',r'\1"Microsoft YaHei", 600,',rc)
    changes[resource]=rc.encode(enc)
    for path,data in changes.items():
        path.write_bytes(data)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout')
    stage(parser.parse_args().checkout)
