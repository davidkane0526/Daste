#pragma once
// Included in Ditto's MFC UI translation unit only; reuse its OLE and database.
#include <cstdint>
#include <climits>
#include <vector>
#include <cmath>
#include "OrderSwap.h"
#include "OrderInsert.h"
#include "PreviewSnapshot.h"
namespace dk::ditto {
inline bool modifiersDown(){return (GetAsyncKeyState(VK_CONTROL)&0x8000)||(GetAsyncKeyState(VK_SHIFT)&0x8000)||(GetAsyncKeyState(VK_MENU)&0x8000)||(GetAsyncKeyState(VK_LWIN)&0x8000)||(GetAsyncKeyState(VK_RWIN)&0x8000);}
struct PasteTarget {
 HWND hwnd=nullptr,focus=nullptr;
 DWORD pid=0,tid=0,focusProcess=0,focusThread=0;
 DWORD selectionStart=0,selectionEnd=0;
 bool hasSelection=false;
 void bind(HWND root,HWND child){
   *this={};
   hwnd=root;focus=child;
   tid=GetWindowThreadProcessId(hwnd,&pid);
   focusThread=GetWindowThreadProcessId(focus,&focusProcess);
   if(!focusThread||focusProcess==GetCurrentProcessId()||!validTarget()){*this={};return;}
   wchar_t cls[128]{};
   GetClassNameW(focus,cls,128);
   if(!_wcsicmp(cls,L"Edit")||!_wcsnicmp(cls,L"WindowsForms10.EDIT.",20)||!_wcsnicmp(cls,L"RichEdit",8)){
     DWORD_PTR result=0;
     hasSelection=SendMessageTimeoutW(focus,EM_GETSEL,reinterpret_cast<WPARAM>(&selectionStart),
       reinterpret_cast<LPARAM>(&selectionEnd),SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&result)!=0;
   }
 }
bool validTarget() {
    DWORD actual=0;
    return hwnd && focus && pid && tid && pid!=GetCurrentProcessId() &&
        IsWindow(hwnd) && IsWindow(focus) && GetAncestor(focus,GA_ROOT)==hwnd &&
        GetWindowThreadProcessId(hwnd,&actual)==tid && actual==pid &&
        GetWindowThreadProcessId(focus,&actual)==focusThread && actual==focusProcess;
}
bool focusedTarget() {
    GUITHREADINFO info{}; info.cbSize=sizeof(info);
    return validTarget() && GetForegroundWindow()==hwnd &&
        GetGUIThreadInfo(GetWindowThreadProcessId(focus,nullptr),&info) && info.hwndFocus==focus;
}
bool restoreFocus(){
    if(!validTarget()||GetForegroundWindow()!=hwnd)return false;
    if(focusedTarget())return true;
    DWORD focusPid=0;auto focusTid=GetWindowThreadProcessId(focus,&focusPid);
    if(focusPid!=focusProcess||focusTid!=focusThread)return false;
    auto own=GetCurrentThreadId();bool attached=focusTid!=own;
    if(attached&&!AttachThreadInput(own,focusTid,TRUE))return false;
    if(validTarget()&&GetForegroundWindow()==hwnd)SetFocus(focus);
    if(attached)AttachThreadInput(own,focusTid,FALSE);
    return focusedTarget();
}
bool activateBoundTarget(){
 if(!validTarget())return false;
 if(IsIconic(hwnd))ShowWindowAsync(hwnd,SW_RESTORE);
 SetForegroundWindow(hwnd);
 if(GetForegroundWindow()==hwnd){restoreFocus();return true;}
 auto own=GetCurrentThreadId();bool attached=own!=tid&&AttachThreadInput(own,tid,TRUE)!=FALSE;
 SetForegroundWindow(hwnd);if(attached)AttachThreadInput(own,tid,FALSE);
 if(GetForegroundWindow()==hwnd){restoreFocus();return true;}return false;
}
bool sendBoundPaste(DWORD sequence){
 if(hasSelection && focusedTarget()){
   DWORD_PTR result=0;
   if(!SendMessageTimeoutW(focus,EM_SETSEL,selectionStart,selectionEnd,SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&result))return false;
 }
 if(modifiersDown()||GetClipboardSequenceNumber()!=sequence||!focusedTarget())return false;
 // One input batch; do not use stale tracker state or release user modifiers.
 INPUT keys[4]{};for(auto& k:keys)k.type=INPUT_KEYBOARD;
 keys[0].ki.wVk=VK_CONTROL;keys[1].ki.wVk='V';keys[2].ki.wVk='V';keys[2].ki.dwFlags=KEYEVENTF_KEYUP;keys[3].ki.wVk=VK_CONTROL;keys[3].ki.dwFlags=KEYEVENTF_KEYUP;
 return SendInput(4,keys,sizeof(INPUT))==4;
}
};
inline bool exists(std::int64_t id) {
    if(id<=0 || id>INT_MAX || !theApp.m_db.IsDatabaseOpen()) return false;
    auto q=theApp.m_db.execQueryEx(_T("SELECT lID FROM Main WHERE lID=%d AND bIsGroup=0"),static_cast<int>(id));
    return !q.eof();
}
inline bool copyMany(const std::vector<std::int64_t>& ids,bool plain) {
    try {
        if(ids.empty()||ids.size()>48)return false;
        CProcessPaste paste;
        paste.m_bSendPaste=false;
        paste.m_bActivateTarget=false;
        paste.m_pasteOptions.m_pasteAsPlainText=plain;
        for(auto id:ids){if(!exists(id))return false;paste.GetClipIDs().Add(static_cast<int>(id));}
        if(!paste.DoPaste())return false;
        theApp.OnPasteCompleted();
        return true;
    } catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
inline bool copy(std::int64_t id,bool plain,const CString& scriptGuid=CString()) {
    try {
        if(!exists(id)) return false;
        CProcessPaste paste;
        paste.m_bSendPaste=false;
        paste.m_bActivateTarget=false;
        paste.m_pasteOptions.m_pasteAsPlainText=plain;
        paste.GetClipIDs().Add(static_cast<int>(id));
        paste.m_pasteOptions.m_pasteScriptGuid=scriptGuid;
        if(!paste.DoPaste()) return false;
        theApp.OnPasteCompleted();
        return true;
    } catch(CException* ex) { if(ex) ex->Delete(); return false; }
      catch(...) { return false; }
}
// UI-thread mutations through the same pinned Ditto connection and group API.
inline bool groupExists(std::int64_t id){
    if(id<=0||id>INT_MAX||!theApp.m_db.IsDatabaseOpen())return false;
    auto q=theApp.m_db.execQueryEx(_T("SELECT lID FROM Main WHERE lID=%d AND bIsGroup=1"),static_cast<int>(id));
    return !q.eof();
}
inline std::int64_t createBoard(const CString& name){
    try{if(name.IsEmpty()||name.GetLength()>128||!theApp.m_db.IsDatabaseOpen())return 0;
        auto id=NewGroupID(-1,name);return groupExists(id)?id:0;
    }catch(CException* ex){if(ex)ex->Delete();return 0;}catch(...){return 0;}
}
inline bool renameBoard(std::int64_t id,const CString& name){
    try{if(!groupExists(id)||name.IsEmpty()||name.GetLength()>128)return false;
        auto st=theApp.m_db.compileStatement(_T("UPDATE Main SET mText=? WHERE lID=? AND bIsGroup=1"));
        st.bind(1,static_cast<LPCTSTR>(name));st.bind(2,static_cast<int>(id));return st.execDML()==1;
    }catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
inline bool removeEmptyBoard(std::int64_t id){
    try{if(!groupExists(id)||theApp.m_GroupID==id||theApp.m_GroupDefaultID==id||theApp.GetActiveGroupId()==id)return false;
        auto st=theApp.m_db.compileStatement(_T("DELETE FROM Main WHERE lID=? AND bIsGroup=1 AND NOT EXISTS(SELECT 1 FROM Main AS child WHERE child.lParentID=?)"));
        st.bind(1,static_cast<int>(id));st.bind(2,static_cast<int>(id));
        if(st.execDML()!=1)return false;
        theApp.OnDeleteID(static_cast<long>(id));return true;
    }catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
inline bool moveToBoard(std::int64_t id,std::int64_t dest){
    try{if(!exists(id)||(dest!=-1&&!groupExists(dest)))return false;
        CClipIDs ids;ids.Add(static_cast<int>(id));if(!ids.MoveTo(static_cast<long>(dest)))return false;
        auto q=theApp.m_db.execQueryEx(_T("SELECT lParentID FROM Main WHERE lID=%d AND bIsGroup=0"),static_cast<int>(id));
        return !q.eof()&&q.getIntField(_T("lParentID"))==dest;
    }catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
inline bool favorite(std::int64_t id,bool enabled){
    try{if(!exists(id))return false;
        auto value=enabled?static_cast<int>(CTime::GetCurrentTime().GetTime()):0;
        theApp.m_db.execDMLEx(_T("UPDATE Main SET lDontAutoDelete=%d WHERE lID=%d AND bIsGroup=0"),value,static_cast<int>(id));
        auto q=theApp.m_db.execQueryEx(_T("SELECT lDontAutoDelete FROM Main WHERE lID=%d AND bIsGroup=0"),static_cast<int>(id));
        return !q.eof()&&(q.getIntField(_T("lDontAutoDelete"))>0)==enabled;
    }catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
// Reuse Ditto's native sticky order semantics, not the retention/favorite flag.
inline bool setPinned(std::int64_t id,std::int64_t group,bool pinned){
 try{if(!exists(id)||group<0||group>INT_MAX||(group&&!groupExists(group)))return false;
 CClip clip;if(!clip.LoadMainTable(static_cast<int>(id)))return false;
 int parent=group?static_cast<int>(group):-1;
 if(pinned)clip.MakeStickyTop(parent);else if(!clip.RemoveStickySetting(parent))return true;
 clip.ModifyMainTable();
 auto q=theApp.m_db.execQueryEx(group?_T("SELECT stickyClipGroupOrder FROM Main WHERE lID=%d"):_T("SELECT stickyClipOrder FROM Main WHERE lID=%d"),static_cast<int>(id));
 return !q.eof()&&((q.getFloatField(0)!=-2147483647.)==pinned);
 }catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
// Swap only two visible, non-sticky records; preserve all other core fields.
// Single SQL statement, compare expected orders to fail closed on stale UI.
inline bool swapOrder(std::int64_t left,std::int64_t right,std::int64_t group,double a,double b){
    try {
        if(left==right||!exists(left)||!exists(right)||group<0||group>INT_MAX||
           !std::isfinite(a)||!std::isfinite(b)||a==b||(group&&!groupExists(group)))return false;
        CString sql(dk::swapOrderSql(group!=0));
        auto st=theApp.m_db.compileStatement(sql);
        st.bind(1,static_cast<int>(left));st.bind(2,static_cast<int>(right));
        st.bind(3,a);st.bind(4,b);st.bind(5,static_cast<int>(group));
        return st.execDML()==2;
    }catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
// Current UI observes source/target ranks; one guarded UPDATE moves only the source.
inline bool insertOrder(std::int64_t source,std::int64_t target,std::int64_t group,double a,double b,bool before){
    try{
        if(source==target||!exists(source)||!exists(target)||group<0||group>INT_MAX||
           !std::isfinite(a)||!std::isfinite(b)||(group&&!groupExists(group)))return false;
        auto sql=dk::insertOrderSql(group!=0);
        CString statement(sql.c_str());
        auto st=theApp.m_db.compileStatement(statement);
        st.bind(1,static_cast<int>(source));st.bind(2,static_cast<int>(target));
        st.bind(3,a);st.bind(4,b);st.bind(5,static_cast<int>(group));st.bind(6,before?1:0);
        return st.execDML()==1;
    }catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
// Exact format bytes plus the captured CRC, checked on the write
// connection while BEGIN IMMEDIATE holds the database writer reservation.
inline bool previewRevision(std::int64_t id,bool rich,const dk::PreviewSnapshot& revision){
 try{
  if(!exists(id)||!revision.overwriteAllowed(rich))return false;
  auto q=theApp.m_db.execQueryEx(_T("SELECT CRC FROM Main WHERE lID=%d AND bIsGroup=0"),int(id));
  if(q.eof()||q.getIntField(0)!=revision.crc)return false;q.finalize();
  auto f=theApp.m_db.execQueryEx(_T("SELECT strClipBoardFormat,substr(ooData,1,65536),length(ooData),typeof(ooData) FROM Data WHERE lParentID=%d ORDER BY lID LIMIT 4"),int(id));
  std::size_t index=0;
  for(;!f.eof();f.nextRow(),++index){
   if(index>=revision.formats.size())return false;
   const auto& expected=revision.formats[index];
   CString name=f.getStringField(0),type=f.getStringField(3);
   CString expectedName(expected.name.c_str());
   if(name!=expectedName||type!=_T("blob")||f.getIntField(2)!=int(expected.bytes.size()))return false;
   int n=0;auto bytes=f.getBlobField(1,n);
   if(!bytes||n!=int(expected.bytes.size())||!std::equal(expected.bytes.begin(),expected.bytes.end(),bytes))return false;
  }
  return index==revision.formats.size();
 }catch(CException* ex){if(ex)ex->Delete();return false;}catch(...){return false;}
}
inline std::int64_t savePreviewText(std::int64_t source,bool overwrite,const dk::PreviewSnapshot& revision,const std::wstring& value,const std::string& rtf,std::int64_t& backupId){
 backupId=0;
 if(value.empty()||value.size()>1048576||rtf.size()>4194304||!theApp.m_db.IsDatabaseOpen())return 0;
 bool transaction=false;
 try{
  theApp.m_db.execDML(_T("BEGIN IMMEDIATE"));transaction=true;
  // An independent save-as-new must remain available even if the source
  // was deleted externally. Only overwrite requires a matching source.
  if(overwrite&&!previewRevision(source,!rtf.empty(),revision))throw 1;
  std::int64_t pendingBackup=0;
  CClip clip;
  if(!clip.AddFormat(CF_UNICODETEXT,const_cast<wchar_t*>(value.c_str()),UINT((value.size()+1)*sizeof(wchar_t)),true))throw 1;
  if(!rtf.empty()&&!clip.AddFormat(theApp.m_RTFFormat,const_cast<char*>(rtf.c_str()),UINT(rtf.size()+1),false))throw 1;
  int id=int(source);
  if(!overwrite){
   clip.MakeLatestOrder();clip.MakeLatestGroupOrder();
   if(!clip.AddToDB(false)||clip.ID()<=0)throw 1;
   id=clip.ID();
  }else{
   auto crc=clip.GenerateCRC();
   // Visible protected recovery copy: preserve every original format byte,
   // group and original order, but never duplicate a shortcut or pin.
   auto backup=theApp.m_db.compileStatement(_T("INSERT INTO Main(lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,globalShortCut,lastPasteDate,stickyClipOrder,stickyClipGroupOrder,MoveToGroupShortCut,GlobalMoveToGroupShortCut) SELECT lDate,'[Daste backup] '||coalesce(mText,''),0,CAST(strftime('%s','now') AS INTEGER),CRC,0,lParentID,'',clipOrder,clipGroupOrder,0,lastPasteDate,-2147483647,-2147483647,0,0 FROM Main WHERE lID=? AND bIsGroup=0"));
   backup.bind(1,id);if(backup.execDML()!=1)throw 1;
   pendingBackup=theApp.m_db.lastRowId();if(pendingBackup<=0||pendingBackup>INT_MAX||pendingBackup==id)throw 1;
   auto copy=theApp.m_db.compileStatement(_T("INSERT INTO Data(lParentID,strClipBoardFormat,ooData) SELECT ?,strClipBoardFormat,ooData FROM Data WHERE lParentID=?"));
   copy.bind(1,int(pendingBackup));copy.bind(2,id);if(copy.execDML()!=int(revision.formats.size()))throw 1;
   auto del=theApp.m_db.compileStatement(_T("DELETE FROM Data WHERE lParentID=?"));
   del.bind(1,id);if(del.execDML()<1)throw 1;
   auto insert=[&](LPCTSTR name,const unsigned char* bytes,int count){
    auto st=theApp.m_db.compileStatement(_T("INSERT INTO Data (lParentID,strClipBoardFormat,ooData) VALUES (?,?,?)"));
    st.bind(1,id);st.bind(2,name);st.bind(3,bytes,count);
    if(st.execDML()!=1)throw 1;
   };
   insert(_T("CF_UNICODETEXT"),reinterpret_cast<const unsigned char*>(value.c_str()),int((value.size()+1)*sizeof(wchar_t)));
   if(!rtf.empty())insert(_T("Rich Text Format"),reinterpret_cast<const unsigned char*>(rtf.c_str()),int(rtf.size()+1));
   auto main=theApp.m_db.compileStatement(_T("UPDATE Main SET mText=?,CRC=? WHERE lID=? AND bIsGroup=0"));
   main.bind(1,static_cast<LPCTSTR>(clip.m_Desc));main.bind(2,int(crc));main.bind(3,id);
   if(main.execDML()!=1)throw 1;
  }
  theApp.m_db.execDML(_T("COMMIT"));transaction=false;backupId=pendingBackup;return id;
 }catch(CException* ex){if(ex)ex->Delete();}catch(...){}
 if(transaction)try{theApp.m_db.execDML(_T("ROLLBACK"));}catch(...){}
 return 0;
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
