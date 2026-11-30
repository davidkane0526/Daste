#pragma once
// Included in Ditto's MFC UI translation unit only; reuse its OLE and database.
#include <cstdint>
#include <climits>
namespace dk::ditto {
inline bool validTarget(HWND hwnd,HWND focus,DWORD pid,DWORD tid) {
    DWORD actual=0;
    return hwnd && focus && pid && tid && pid!=GetCurrentProcessId() &&
        IsWindow(hwnd) && IsWindow(focus) && GetAncestor(focus,GA_ROOT)==hwnd &&
        GetWindowThreadProcessId(hwnd,&actual)==tid && actual==pid;
}
inline bool focusedTarget(HWND hwnd,HWND focus,DWORD pid,DWORD tid) {
    GUITHREADINFO info{}; info.cbSize=sizeof(info);
    return validTarget(hwnd,focus,pid,tid) && GetForegroundWindow()==hwnd &&
        GetGUIThreadInfo(tid,&info) && info.hwndFocus==focus;
}
inline bool exists(std::int64_t id) {
    if(id<=0 || id>INT_MAX || !theApp.m_db.IsDatabaseOpen()) return false;
    auto q=theApp.m_db.execQueryEx(_T("SELECT lID FROM Main WHERE lID=%d AND bIsGroup=0"),static_cast<int>(id));
    return !q.eof();
}
inline bool copy(std::int64_t id,bool plain) {
    try {
        if(!exists(id)) return false;
        CProcessPaste paste;
        paste.m_bSendPaste=false;
        paste.m_bActivateTarget=false;
        paste.m_pasteOptions.m_pasteAsPlainText=plain;
        paste.GetClipIDs().Add(static_cast<int>(id));
        if(!paste.DoPaste()) return false;
        theApp.OnPasteCompleted();
        return true;
    } catch(CException* ex) { if(ex) ex->Delete(); return false; }
      catch(...) { return false; }
}
inline bool remove(std::int64_t id) {
    try {
        if(!exists(id)) return false;
        CClipIDs ids; ids.Add(static_cast<int>(id));
        if(!ids.DeleteIDs(false,theApp.m_db)) return false;
        return !exists(id);
    } catch(CException* ex) { if(ex) ex->Delete(); return false; }
      catch(...) { return false; }
}
}
