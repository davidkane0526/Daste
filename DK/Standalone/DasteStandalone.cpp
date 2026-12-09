#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <shellapi.h>
#include <dwmapi.h>
#include "HistoryWorker.h"
#include "LegacyImportScan.h"
#include "Win32DittoArchive.h"
#include "SyncDialog.h"
#include "Win32Clipboard.h"
#include "Win32PasteTarget.h"
#include "CardRenderer.h"
#include "PanelBackdrop.h"
#include "Win32PanelSettings.h"
#include "SettingsResource.h"
#include "../UI/Renderer/PngThumbnail.h"
#include "../UI/Renderer/PanelTheme.h"
#include "../Services/BackgroundTask.h"
#include "../Services/HistoryCommitSignal.h"
namespace {
constexpr UINT WM_TRAY=WM_APP+20,WM_SHOW_INSTANCE=WM_APP+21,WM_HISTORY_READY=WM_APP+22;
constexpr int ID_HOTKEY=1,ID_ALTERNATE_HOTKEY=2;
constexpr UINT ID_SEARCH=101,ID_LIST=102,ID_STATUS=103,ID_PINNED_LIST=104;
constexpr UINT_PTR PASTE_TIMER=1,CAPTURE_RETRY=2,LEGACY_TIMER=3;
constexpr UINT ID_SHOW=110,ID_EXIT=111,ID_PREVIEW=112,ID_PIN=113,ID_FAVORITE=114,ID_DELETE=115,ID_IMAGE=116,ID_SETTINGS=117,ID_FAVORITES_VIEW=118;
constexpr UINT ID_EDIT_PREVIEW=119;
constexpr UINT ID_BOARDS=120,ID_NEW_BOARD=121,ID_RENAME_BOARD=122,ID_DELETE_BOARD=123;
constexpr UINT ID_ALL_BOARDS=124,ID_REMOVE_FROM_BOARD=125,ID_FIRST_BOARD=1000;
constexpr UINT ID_CHECK_LEGACY=126;
constexpr UINT ID_SECURE_SYNC=127;
constexpr UINT ID_CHECK_UPDATE=128;
UINT taskbarCreated=0;
COLORREF panelColor(std::uint32_t c){return RGB((c>>16)&255,(c>>8)&255,c&255);}
const wchar_t* MainClass=L"Daste.Standalone.Main.1";
const wchar_t* CaptureClass=L"Daste.Standalone.Capture.1";
std::string wideToUtf8(std::wstring_view value){
 if(value.empty())return {};
 const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
 if(n<=0)return {};
 std::string out(static_cast<std::size_t>(n),'\0');
 if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n,nullptr,nullptr))return {};
 return out;
}
std::wstring utf8ToWide(std::string_view value){
 if(value.empty())return {};
 const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
 if(n<=0)return L"[Unsupported text]";
 std::wstring out(static_cast<std::size_t>(n),L'\0');
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n))return L"[Unsupported text]";
 return out;
}
std::wstring boardMenuLabel(std::string_view name){
 auto label=utf8ToWide(name);
 for(std::size_t i=0;(i=label.find(L'&',i))!=label.npos;i+=2)label.insert(i,1,L'&');
 return label;
}
std::wstring databasePath(){
 PWSTR base=nullptr;
 if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_CREATE,nullptr,&base)))return {};
 std::wstring folder=base;CoTaskMemFree(base);folder+=L"\\Daste";
 const int status=SHCreateDirectoryExW(nullptr,folder.c_str(),nullptr);
 if(status!=ERROR_SUCCESS&&status!=ERROR_ALREADY_EXISTS&&status!=ERROR_FILE_EXISTS)return {};
 return folder+L"\\history-v1.db";
}
std::wstring updaterPath(){
 std::wstring executable(32768,L'\0');
 const auto length=GetModuleFileNameW(nullptr,executable.data(),static_cast<DWORD>(executable.size()));
 if(!length||length>=executable.size())return {};
 executable.resize(length);
 const auto separator=executable.find_last_of(L"\\/");
 if(separator==executable.npos)return {};
 auto script=executable.substr(0,separator+1)+L"DasteStandaloneUpdate.ps1";
 const DWORD attributes=GetFileAttributesW(script.c_str());
 if(attributes==INVALID_FILE_ATTRIBUTES||attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return {};
 return script;
}
class App;
class ClipboardListener{
 App& app_;std::thread thread_;std::mutex mutex_;std::condition_variable readyCv_;
 HWND hwnd_=nullptr;bool ready_=false,started_=false;
 DWORD observed_=0;unsigned retries_=0;
 std::uint64_t syncTicket_=0;
 void capture(HWND window);
 static LRESULT CALLBACK windowProc(HWND,UINT,WPARAM,LPARAM);
 void run();
public:
 explicit ClipboardListener(App& app):app_(app){}
 ~ClipboardListener(){stop();}
 bool start();void stop();
};
class App{
public:
 dk::standalone::HistoryWorker history;
 dk::HistoryCommitSignal<HWND> historySignal;
 std::wstring historyPath;
 HWND hwnd=nullptr,search=nullptr,list=nullptr,pinnedList=nullptr,pinnedTitle=nullptr,activeList=nullptr;
 HWND status=nullptr,favoritesButton=nullptr,boardsButton=nullptr,previewButton=nullptr,previewText=nullptr,previewImage=nullptr;
 HWND textEditor=nullptr;
 dk::standalone::CardRenderer cards;
 dk::standalone::PanelSettings settings=dk::standalone::readPanelSettings();
 bool backdropActive=false;
 const dk::PanelTheme& theme()const noexcept{return settings.color==dk::standalone::PanelColorMode::light?dk::lightPanel:dk::darkPanel;}
 std::vector<dk::standalone::ClipSummary> visibleRows,pinnedRows;
 std::vector<dk::standalone::BoardSummary> boards;
 std::int64_t activeBoard=0;
 dk::BackgroundTaskGate legacyScanGate;
 dk::BackgroundTaskSlot<std::optional<dk::standalone::LegacyImportScan>> legacyScan{legacyScanGate};
 dk::BackgroundTaskSlot<std::optional<dk::standalone::DittoArchive>> legacyArchive{legacyScanGate};
 std::atomic_bool legacyScanStop{false};
 std::wstring legacySource;
 bool importingLegacy=false;
 dk::standalone::ClipPreview previewData;
 bool previewOpen=false,mutationPending=false,favoritesOnly=false;
 std::uint64_t previewToken=0,mutationToken=0;
 std::int64_t previewId=0;
 HFONT font=nullptr;HBRUSH background=nullptr,fieldBrush=nullptr;
 dk::standalone::PasteTarget target,pasteTarget;
 std::unique_ptr<ClipboardListener> listener;int hotkey=0;
 bool tray=false,exiting=false,menuOpen=false;
 bool queryPending=false,pastePending=false,pasteHidden=false;
 std::uint64_t queryToken=0,pasteToken=0,seenRevision=0,queryRevision=0,pasteStarted=0;
 DWORD pasteSequence=0;
 std::optional<dk::ClipboardPayload> pastePayload;
 dk::FocusPastePolicy pastePolicy;
 void notice(const wchar_t* text){if(status)SetWindowTextW(status,text);}
 bool addTray(){
  NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=hwnd;n.uID=1;
  n.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;n.uCallbackMessage=WM_TRAY;
  n.hIcon=LoadIconW(nullptr,IDI_APPLICATION);wcscpy_s(n.szTip,L"Daste - clipboard history");
  tray=Shell_NotifyIconW(NIM_ADD,&n)!=FALSE;
  if(tray){n.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&n);}
  return tray;
 }
 void removeTray(){
  if(!tray)return;NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=hwnd;n.uID=1;Shell_NotifyIconW(NIM_DELETE,&n);tray=false;
 }
 void trayMenu(){
  menuOpen=true;HMENU menu=CreatePopupMenu();if(menu){
   AppendMenuW(menu,MF_STRING,ID_SHOW,L"Open Daste");
   AppendMenuW(menu,MF_STRING,ID_SETTINGS,L"Settings");
   AppendMenuW(menu,MF_STRING,ID_SECURE_SYNC,L"Secure clipboard sync...");
   if(!updaterPath().empty())AppendMenuW(menu,MF_STRING,ID_CHECK_UPDATE,L"Check for updates...");
   AppendMenuW(menu,MF_STRING|(legacyScanGate.occupied()||importingLegacy?MF_GRAYED:0),ID_CHECK_LEGACY,L"Import Ditto history...");
   AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,ID_EXIT,L"Exit Daste");
   POINT p{};GetCursorPos(&p);SetForegroundWindow(hwnd);
   const auto cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,nullptr);
   DestroyMenu(menu);PostMessageW(hwnd,WM_NULL,0,0);
   menuOpen=false;if(cmd==ID_SHOW)show();else if(cmd==ID_SETTINGS)openSettings();else if(cmd==ID_SECURE_SYNC)openSync(0);else if(cmd==ID_CHECK_UPDATE)checkForUpdate();else if(cmd==ID_CHECK_LEGACY)checkLegacyHistory();else if(cmd==ID_EXIT){exiting=true;DestroyWindow(hwnd);}return;
  }menuOpen=false;
 }
 void checkForUpdate(){
  if(pastePending)return;
  const auto script=updaterPath();
  wchar_t system[MAX_PATH]{};
  const auto length=GetSystemDirectoryW(system,static_cast<UINT>(std::size(system)));
  if(script.empty()||!length||length>=std::size(system))return;
  const auto program=std::wstring(system)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
  const auto arguments=L"-NoLogo -NoProfile -File \""+script+L"\"";
  if(reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd,L"open",program.c_str(),arguments.c_str(),nullptr,SW_HIDE))<=32)
   notice(L"Could not start the update check.");
 }
 void openSync(std::int64_t clip){
  if(menuOpen||pastePending||history.openFailed())return;
  if(historyPath.empty())return;
  menuOpen=true;
  dk::standalone::SyncDialog(historyPath,clip,[this]{history.notifyExternalCommit();}).run(hwnd);
  menuOpen=false;
 }
 void checkLegacyHistory(){
  if(pastePending||legacyScanGate.occupied()||importingLegacy)return;
  wchar_t filename[4096]{};
  OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=hwnd;
  dialog.lpstrFilter=L"SQLite history files\0*.db;*.sqlite;*.sqlite3\0All files\0*.*\0";
  dialog.lpstrFile=filename;dialog.nMaxFile=static_cast<DWORD>(std::size(filename));
  dialog.lpstrTitle=L"Select an existing Ditto history database";
  dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
  menuOpen=true;const bool chosen=GetOpenFileNameW(&dialog)!=FALSE;menuOpen=false;
  if(!chosen)return;
  legacySource=filename;
  if(!SetTimer(hwnd,LEGACY_TIMER,100,nullptr))return;
  legacyScanStop.store(false);
  if(legacyScan.start([path=wideToUtf8(legacySource),stop=&legacyScanStop]{return dk::standalone::inspectLegacyHistory(path,stop);}))
   notice(L"Checking Ditto history...");
  else{
   KillTimer(hwnd,LEGACY_TIMER);
   MessageBoxW(hwnd,L"Could not start the history check.",L"Daste",MB_OK|MB_ICONERROR);
  }
 }
 void showLegacyScanResult(){
  std::optional<dk::standalone::LegacyImportScan> result;
  try{result=legacyScan.get();}catch(...){}
  std::wstring text=L"Could not read a compatible Ditto history database.";
  if(result){
   text=L"Clips: "+std::to_wstring(result->clips)+L"\nPinboards: "+std::to_wstring(result->boards)
    +L"\nPinned clips: "+std::to_wstring(result->pinned)+L"\nFavorites: "+std::to_wstring(result->favorites)
    +L"\nClips with unsupported or missing data: "+std::to_wstring(result->unsupportedClips);
  }
  menuOpen=true;
  bool confirmed=false;
  if(result&&!result->unsupportedClips){
   text+=L"\n\nImport these entries and keep database backups?";
   confirmed=MessageBoxW(hwnd,text.c_str(),L"Import Ditto history",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;
  }else{
   if(result)text+=L"\n\nImport requires supported data in every clip.";
   MessageBoxW(hwnd,text.c_str(),L"Ditto history check",MB_OK|MB_ICONWARNING);
  }
  menuOpen=false;
  if(!confirmed)return;
  if(legacyArchive.start([source=std::move(legacySource),destination=historyPath]{return dk::standalone::archiveLegacyHistory(source,destination);})){
   notice(L"Creating a Ditto history snapshot...");
  }else notice(L"Could not start the history import.");
 }
 void finishLegacyArchive(){
  std::optional<dk::standalone::DittoArchive> report;
  try{report=legacyArchive.get();}catch(...){}
  if(report&&history.importLegacy(++mutationToken,std::move(*report))){
   importingLegacy=true;mutationPending=true;notice(L"Importing Ditto history...");
   return;
  }
  menuOpen=true;
  MessageBoxW(hwnd,L"Could not create or queue the Ditto history snapshot.",L"Import Ditto history",MB_OK|MB_ICONERROR);
  menuOpen=false;
 }
 void cancelPaste(const wchar_t* reason=nullptr){
  KillTimer(hwnd,PASTE_TIMER);
  ++pasteToken;pastePending=false;pasteHidden=false;pastePayload.reset();if(reason)notice(reason);
 }
 bool registerShortcut(int id,dk::standalone::PanelShortcut shortcut){
  using dk::standalone::PanelShortcut;
  const UINT modifiers=MOD_CONTROL|MOD_NOREPEAT|(shortcut==PanelShortcut::ctrlAltV?MOD_ALT:MOD_SHIFT);
  const UINT key=shortcut==PanelShortcut::ctrlShiftSpace?VK_SPACE:'V';
  return RegisterHotKey(hwnd,id,modifiers,key)!=FALSE;
 }
 bool saveSettings(HWND dialog,const dk::standalone::PanelSettings& draft){
  const bool rebind=draft.shortcut!=settings.shortcut;
  const int proposed=hotkey==ID_HOTKEY?ID_ALTERNATE_HOTKEY:ID_HOTKEY;
  if(rebind&&!registerShortcut(proposed,draft.shortcut)){
   MessageBoxW(dialog,L"That shortcut is unavailable. Choose another shortcut.",L"Daste",MB_OK|MB_ICONINFORMATION);
   return false;
  }
  if(!dk::standalone::writePanelSettings(draft)){
   if(rebind)UnregisterHotKey(hwnd,proposed);
   MessageBoxW(dialog,L"Could not save settings.",L"Daste",MB_OK|MB_ICONERROR);return false;
  }
  if(rebind){
   if(hotkey)UnregisterHotKey(hwnd,hotkey);
   hotkey=proposed;
  }
  return true;
 }
 struct SettingsDialog{App& app;dk::standalone::PanelSettings draft;};
 static INT_PTR CALLBACK settingsProc(HWND d,UINT m,WPARAM w,LPARAM l){
  using namespace dk::standalone;
  auto* state=reinterpret_cast<SettingsDialog*>(GetWindowLongPtrW(d,DWLP_USER));
  if(m==WM_INITDIALOG){
   state=reinterpret_cast<SettingsDialog*>(l);SetWindowLongPtrW(d,DWLP_USER,reinterpret_cast<LONG_PTR>(state));
   auto* draft=&state->draft;
   CheckRadioButton(d,IDC_THEME_DARK,IDC_THEME_LIGHT,draft->color==PanelColorMode::light?IDC_THEME_LIGHT:IDC_THEME_DARK);
   for(const auto* s:{L"360",L"460",L"560"})SendDlgItemMessageW(d,IDC_WIDTH,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));
   SendDlgItemMessageW(d,IDC_WIDTH,CB_SETCURSEL,draft->width==360?0:draft->width==560?2:1,0);
   for(const auto* s:{L"Solid",L"Acrylic",L"Mica"})SendDlgItemMessageW(d,IDC_MATERIAL,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));
   SendDlgItemMessageW(d,IDC_MATERIAL,CB_SETCURSEL,static_cast<WPARAM>(draft->material),0);
   for(const auto* s:{L"Ctrl+Shift+V",L"Ctrl+Alt+V",L"Ctrl+Shift+Space"})SendDlgItemMessageW(d,IDC_SHORTCUT,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));
   SendDlgItemMessageW(d,IDC_SHORTCUT,CB_SETCURSEL,static_cast<WPARAM>(draft->shortcut),0);
   CheckDlgButton(d,IDC_AUTOHIDE,draft->hideOnDeactivate?BST_CHECKED:BST_UNCHECKED);return TRUE;
  }
  if(m==WM_COMMAND&&state){
   auto* draft=&state->draft;
   if(LOWORD(w)==IDCANCEL){EndDialog(d,IDCANCEL);return TRUE;}
   if(LOWORD(w)==IDOK){
    const auto i=SendDlgItemMessageW(d,IDC_WIDTH,CB_GETCURSEL,0,0);if(i<0||i>2)return TRUE;
    const auto material=SendDlgItemMessageW(d,IDC_MATERIAL,CB_GETCURSEL,0,0);if(material<0||material>2)return TRUE;
    const auto shortcut=SendDlgItemMessageW(d,IDC_SHORTCUT,CB_GETCURSEL,0,0);if(shortcut<0||shortcut>2)return TRUE;
    draft->material=static_cast<PanelMaterial>(material);
    draft->shortcut=static_cast<PanelShortcut>(shortcut);
    draft->width=i==0?360u:i==2?560u:460u;
    draft->color=IsDlgButtonChecked(d,IDC_THEME_LIGHT)==BST_CHECKED?PanelColorMode::light:PanelColorMode::dark;
    draft->hideOnDeactivate=IsDlgButtonChecked(d,IDC_AUTOHIDE)==BST_CHECKED;
    if(!state->app.saveSettings(d,*draft))return TRUE;
    EndDialog(d,IDOK);return TRUE;
   }
  }
  return FALSE;
 }
 static INT_PTR CALLBACK textEditorProc(HWND dialog,UINT message,WPARAM command,LPARAM context){
  auto* self=reinterpret_cast<App*>(GetWindowLongPtrW(dialog,DWLP_USER));
  if(message==WM_INITDIALOG){
   self=reinterpret_cast<App*>(context);
   SetWindowLongPtrW(dialog,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
   self->textEditor=dialog;
   SendDlgItemMessageW(dialog,IDC_EDIT_TEXT,EM_SETLIMITTEXT,dk::standalone::previewTextLimit,0);
   const auto& preview=self->previewData.text;
   const auto text=dk::previewNewlines(std::wstring(preview.begin(),preview.end()));
   SetDlgItemTextW(dialog,IDC_EDIT_TEXT,text.c_str());
   return TRUE;
  }
  if(!self)return FALSE;
  if(message==WM_CLOSE||(message==WM_COMMAND&&LOWORD(command)==IDCANCEL)){
   if(!self->mutationPending)EndDialog(dialog,IDCANCEL);
   return TRUE;
  }
  if(message==WM_COMMAND&&LOWORD(command)==IDOK&&!self->mutationPending){
   const HWND edit=GetDlgItem(dialog,IDC_EDIT_TEXT);
   const int length=GetWindowTextLengthW(edit);
   if(length<=0||static_cast<std::size_t>(length)>dk::standalone::previewTextLimit){
    MessageBoxW(dialog,L"Enter text within the 65,536-character limit.",L"Daste",MB_OK|MB_ICONINFORMATION);
    return TRUE;
   }
   std::wstring text(static_cast<std::size_t>(length)+1,L'\0');
   const int read=GetWindowTextW(edit,text.data(),length+1);
   if(read<=0)return TRUE;
   if(self->history.saveText(++self->mutationToken,std::u16string(text.begin(),text.begin()+read))){
    self->mutationPending=true;
    for(const auto id:{IDOK,IDCANCEL,IDC_EDIT_TEXT})EnableWindow(GetDlgItem(dialog,id),FALSE);
   }else MessageBoxW(dialog,L"Could not queue the save.",L"Daste",MB_OK|MB_ICONERROR);
   return TRUE;
  }
  return FALSE;
 }
 void editPreview(){
  if(!previewOpen||!previewData.editableText||previewId!=selectedId()||pastePending||mutationPending)return;
  menuOpen=true;
  DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_EDIT_TEXT),hwnd,textEditorProc,reinterpret_cast<LPARAM>(this));
  textEditor=nullptr;menuOpen=false;
 }
 void refreshBackdrop(){
  backdropActive=dk::standalone::applyPanelBackdrop(hwnd,settings.material);
  RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
 }
 void applyTheme(){
  HBRUSH bg=CreateSolidBrush(panelColor(theme().bg)),field=CreateSolidBrush(panelColor(theme().search));
  if(bg&&field){if(background)DeleteObject(background);if(fieldBrush)DeleteObject(fieldBrush);background=bg;fieldBrush=field;}
  else {if(bg)DeleteObject(bg);if(field)DeleteObject(field);}
  const DWORD dark=settings.color==dk::standalone::PanelColorMode::dark?1u:0u;
  DwmSetWindowAttribute(hwnd,20,&dark,sizeof(dark));
  refreshBackdrop();
 }
 void openSettings(){
  if(pastePending||menuOpen)return;
  SettingsDialog dialog{*this,settings};menuOpen=true;
  const auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_PANEL_SETTINGS),hwnd,settingsProc,reinterpret_cast<LPARAM>(&dialog));
  menuOpen=false;
  if(result!=IDOK)return;
  settings=dialog.draft;applyTheme();
  if(IsWindowVisible(hwnd)){
   const int width=MulDiv(static_cast<int>(settings.width),GetDpiForWindow(hwnd),96);
   RECT r{};GetWindowRect(hwnd,&r);MONITORINFO mi{};mi.cbSize=sizeof(mi);
   int x=r.left;
   if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi))
    x=(std::max)(static_cast<int>(mi.rcWork.left),(std::min)(x,static_cast<int>(mi.rcWork.right)-width));
   SetWindowPos(hwnd,nullptr,x,r.top,width,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);layout();
  }
 }
 bool initialize(HWND window){
  hwnd=window;
  font=CreateFontW(-17,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Microsoft YaHei UI");
  applyTheme();if(!background||!fieldBrush)return false;
  const DWORD rounded=2;DwmSetWindowAttribute(hwnd,33,&rounded,sizeof(rounded));
  HWND title=CreateWindowExW(0,L"STATIC",L"Daste",WS_CHILD|WS_VISIBLE,18,14,90,28,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
  search=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,18,54,404,36,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_SEARCH)),GetModuleHandleW(nullptr),nullptr);
  const auto listStyle=WS_CHILD|WS_VSCROLL|LBS_NOTIFY|LBS_HASSTRINGS|LBS_OWNERDRAWFIXED|LBS_NOINTEGRALHEIGHT;
  auto makeList=[&](UINT id,DWORD style){
   return CreateWindowExW(0,L"LISTBOX",L"",listStyle|style,18,102,404,460,hwnd,
    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
  };
  list=makeList(ID_LIST,WS_VISIBLE);
  pinnedList=makeList(ID_PINNED_LIST,0);
  pinnedTitle=CreateWindowExW(0,L"STATIC",L"Pinned",WS_CHILD,0,0,0,0,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
  activeList=list;
  status=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE,18,580,404,24,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
  previewButton=CreateWindowExW(0,L"BUTTON",L"Preview",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,320,10,100,32,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_PREVIEW)),GetModuleHandleW(nullptr),nullptr);
  favoritesButton=CreateWindowExW(0,L"BUTTON",L"Favorites",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,0,0,0,0,hwnd,
   reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_FAVORITES_VIEW)),GetModuleHandleW(nullptr),nullptr);
  boardsButton=CreateWindowExW(0,L"BUTTON",L"Pinboards",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,0,0,0,0,hwnd,
   reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BOARDS)),GetModuleHandleW(nullptr),nullptr);
  previewText=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL,18,330,404,220,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
  previewImage=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_OWNERDRAW,18,330,404,220,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_IMAGE)),GetModuleHandleW(nullptr),nullptr);
  if(!title||!search||!list||!pinnedList||!pinnedTitle||!status||!favoritesButton||!boardsButton||!previewButton||!previewText||!previewImage)return false;
  SendMessageW(boardsButton,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(favoritesButton,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(previewButton,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);SendMessageW(previewText,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(list,LB_SETITEMHEIGHT,0,MulDiv(94,GetDpiForWindow(hwnd),96));
  SendMessageW(status,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(search,EM_SETLIMITTEXT,256,0);
  SendMessageW(title,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(search,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(list,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(pinnedTitle,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SetWindowSubclass(list,listProc,1,reinterpret_cast<DWORD_PTR>(this));
  SetWindowSubclass(pinnedList,listProc,1,reinterpret_cast<DWORD_PTR>(this));
  SetWindowSubclass(search,editProc,2,reinterpret_cast<DWORD_PTR>(this));
  if(registerShortcut(ID_HOTKEY,settings.shortcut))hotkey=ID_HOTKEY;
  addTray();if(!hotkey&&!tray)return false;
  historySignal.bind(hwnd);
  const auto notify=[this]{
   historySignal.notify([](HWND receiver,std::uintptr_t epoch){return PostMessageW(receiver,WM_HISTORY_READY,epoch,0)!=FALSE;});
  };
  if(!history.start(wideToUtf8(historyPath),[](const std::uint8_t* data,std::size_t size,unsigned edge){
   return dk::pngThumbnail(data,size,edge);
  },notify))return false;
  listener=std::make_unique<ClipboardListener>(*this);
  if(!listener->start())return false;
  if(!hotkey)notice(L"The history shortcut is unavailable. Open it from the tray.");
  return true;
 }
 void shutdown(){
  KillTimer(hwnd,LEGACY_TIMER);cancelPaste();removeTray();historySignal.unbind(hwnd);
  legacyScanStop.store(true);legacyScan.drain();legacyArchive.drain();
  if(listener){listener->stop();listener.reset();}
  history.stop();
  if(hotkey){UnregisterHotKey(hwnd,hotkey);hotkey=0;}
  cards.reset();
  if(font){DeleteObject(font);font=nullptr;}
  if(background){DeleteObject(background);background=nullptr;}
  if(fieldBrush){DeleteObject(fieldBrush);fieldBrush=nullptr;}
 }
 void refresh(){
  if(!list||!search||!IsWindowVisible(hwnd))return;
  const int length=(std::min)(256,(std::max)(0,GetWindowTextLengthW(search)));
  std::wstring q(static_cast<std::size_t>(length)+1,L'\0');
  if(length)GetWindowTextW(search,q.data(),length+1);
  q.resize(static_cast<std::size_t>(length));
  queryRevision=history.revision();queryPending=true;
  history.search(++queryToken,wideToUtf8(q),favoritesOnly,activeBoard);
 }
 void toggleFavorites(){
  if(pastePending)return;
  favoritesOnly=!favoritesOnly;
  SetWindowTextW(favoritesButton,favoritesOnly?L"All history":L"Favorites");
  clearPreview();
  refresh();
 }
 static INT_PTR CALLBACK boardNameProc(HWND dialog,UINT message,WPARAM command,LPARAM context){
  auto* name=reinterpret_cast<std::wstring*>(GetWindowLongPtrW(dialog,DWLP_USER));
  if(message==WM_INITDIALOG){
   name=reinterpret_cast<std::wstring*>(context);
   SetWindowLongPtrW(dialog,DWLP_USER,reinterpret_cast<LONG_PTR>(name));
   SendDlgItemMessageW(dialog,IDC_BOARD_NAME,EM_SETLIMITTEXT,80,0);
   SetDlgItemTextW(dialog,IDC_BOARD_NAME,name->c_str());
   return TRUE;
  }
  if(message==WM_COMMAND&&LOWORD(command)==IDCANCEL){EndDialog(dialog,IDCANCEL);return TRUE;}
  if(message==WM_COMMAND&&LOWORD(command)==IDOK&&name){
   wchar_t value[81]{};
   GetDlgItemTextW(dialog,IDC_BOARD_NAME,value,static_cast<int>(std::size(value)));
   std::wstring text(value);
   const auto first=text.find_first_not_of(L" ");
   if(first==std::wstring::npos)return TRUE;
   *name=text.substr(first,text.find_last_not_of(L" ")-first+1);
   EndDialog(dialog,IDOK);return TRUE;
  }
  return FALSE;
 }
 void selectBoard(std::int64_t id){
  activeBoard=id;clearPreview();refresh();
 }
 void showBoardMenu(){
  if(pastePending||mutationPending||menuOpen)return;
  const auto choices=boards;
  const HMENU menu=CreatePopupMenu();if(!menu)return;
  AppendMenuW(menu,MF_STRING|(!activeBoard?MF_CHECKED:0),ID_ALL_BOARDS,L"All history");
  for(std::size_t index=0;index<choices.size();++index){
   const auto& board=choices[index];
   const auto label=boardMenuLabel(board.name);
   AppendMenuW(menu,MF_STRING|(board.id==activeBoard?MF_CHECKED:0),ID_FIRST_BOARD+index,label.c_str());
  }
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  AppendMenuW(menu,MF_STRING,ID_NEW_BOARD,L"New Pinboard...");
  if(activeBoard){
   AppendMenuW(menu,MF_STRING,ID_RENAME_BOARD,L"Rename this Pinboard...");
   AppendMenuW(menu,MF_STRING,ID_DELETE_BOARD,L"Delete empty Pinboard...");
  }
  RECT button{};GetWindowRect(boardsButton,&button);
  menuOpen=true;
  const UINT command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,button.left,button.bottom,0,hwnd,nullptr);
  DestroyMenu(menu);
  if(command==ID_ALL_BOARDS)selectBoard(0);
  else if(command>=ID_FIRST_BOARD&&command-ID_FIRST_BOARD<choices.size())selectBoard(choices[command-ID_FIRST_BOARD].id);
  else if(command==ID_NEW_BOARD||command==ID_RENAME_BOARD){
   const auto id=command==ID_NEW_BOARD?0:activeBoard;
   const auto current=std::find_if(choices.begin(),choices.end(),[id](const auto& board){return board.id==id;});
   std::wstring name=current==choices.end()?std::wstring{}:utf8ToWide(current->name);
   if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_BOARD_NAME),hwnd,boardNameProc,reinterpret_cast<LPARAM>(&name))==IDOK){
    mutationPending=history.saveBoard(++mutationToken,id,wideToUtf8(name));
   }
  }else if(command==ID_DELETE_BOARD&&activeBoard){
   if(MessageBoxW(hwnd,L"Delete this Pinboard if it is empty?",L"Daste",MB_YESNO|MB_ICONQUESTION)==IDYES)
    mutationPending=history.removeBoard(++mutationToken,activeBoard);
  }
  menuOpen=false;
 }
 std::int64_t selectedId()const{
  const auto* row=selectedRow();return row?row->id:0;
 }
 const dk::standalone::ClipSummary* selectedRow()const{
  const auto index=SendMessageW(activeList,LB_GETCURSEL,0,0);
  const auto& rows=activeList==pinnedList?pinnedRows:visibleRows;
  return index>=0&&static_cast<std::size_t>(index)<rows.size()?&rows[index]:nullptr;
 }
 void activateList(HWND control){
  if(activeList!=control){
   SendMessageW(activeList,LB_SETCURSEL,static_cast<WPARAM>(-1),0);activeList=control;
  }
  if(SendMessageW(control,LB_GETCURSEL,0,0)==LB_ERR)SendMessageW(control,LB_SETCURSEL,0,0);
  requestPreview();
 }
 void layout(){
  RECT r{};GetClientRect(hwnd,&r);const int w=static_cast<int>(r.right),h=static_cast<int>(r.bottom);
  const UINT dpi=GetDpiForWindow(hwnd);auto px=[&](int v){return MulDiv(v,dpi,96);};
  const int left=px(14),width=(std::max)(1,w-2*left),top=px(94),bottom=(std::max)(top+1,h-px(40));
  const int split=previewOpen?(std::max)(top+1,bottom-px(210)):bottom;
  if(search)MoveWindow(search,left,px(50),(std::max)(1,width-px(116)),px(34),TRUE);
  if(boardsButton)MoveWindow(boardsButton,left+width-px(110),px(50),px(110),px(34),TRUE);
  if(previewButton)MoveWindow(previewButton,(std::max)(left,w-px(114)),px(12),px(100),px(30),TRUE);
  if(favoritesButton)MoveWindow(favoritesButton,(std::max)(left,w-px(220)),px(12),px(100),px(30),TRUE);
  int historyTop=top;
  if(pinnedList){
   const int pinnedHeight=px(72)*static_cast<int>((std::min)(pinnedRows.size(),std::size_t{2}));
   const bool showPins=pinnedHeight>0;
   if(showPins){
    MoveWindow(pinnedTitle,left,top,px(90),px(22),TRUE);
    MoveWindow(pinnedList,left,top+px(24),width,pinnedHeight,TRUE);
    SendMessageW(pinnedList,LB_SETITEMHEIGHT,0,px(72));
    historyTop=top+px(30)+pinnedHeight;
   }
   ShowWindow(pinnedTitle,showPins?SW_SHOWNA:SW_HIDE);
   ShowWindow(pinnedList,showPins?SW_SHOWNA:SW_HIDE);
  }
  if(list){MoveWindow(list,left,historyTop,width,(std::max)(1,split-historyTop),TRUE);SendMessageW(list,LB_SETITEMHEIGHT,0,px(94));}
  if(previewText)MoveWindow(previewText,left,split+px(6),width,(std::max)(1,bottom-split-px(6)),TRUE);
  if(previewImage)MoveWindow(previewImage,left,split+px(6),width,(std::max)(1,bottom-split-px(6)),TRUE);
  if(status)MoveWindow(status,left,bottom+px(5),width,px(28),TRUE);
 }
 void clearPreview(){++previewToken;previewId=0;previewData={};if(previewText)SetWindowTextW(previewText,L"");if(previewImage)ShowWindow(previewImage,SW_HIDE);if(previewText)ShowWindow(previewText,SW_HIDE);}
 void requestPreview(){
  if(!previewOpen||!IsWindowVisible(hwnd))return;
  const auto id=selectedId();if(id==previewId&&id>0)return;
  clearPreview();previewId=id;
  SetWindowTextW(previewText,id>0?L"Loading preview...":L"No item selected");ShowWindow(previewText,SW_SHOW);
  if(id>0)history.preview(previewToken,id);
 }
 void togglePreview(){
  if(pastePending)return;previewOpen=!previewOpen;
  SetWindowTextW(previewButton,previewOpen?L"Close preview":L"Preview");
  if(!previewOpen)clearPreview();layout();if(previewOpen)requestPreview();SetFocus(activeList);
 }
 void mutateSelected(dk::standalone::HistoryWorker::MutationKind kind){
  if(queryPending||pastePending||mutationPending)return;const auto* row=selectedRow();if(!row)return;
  const auto id=row->id;const bool value=kind==dk::standalone::HistoryWorker::MutationKind::pin?!row->pinned:!row->favorite;
  if(kind==dk::standalone::HistoryWorker::MutationKind::remove){menuOpen=true;const auto result=MessageBoxW(hwnd,L"Delete this history item?",L"Daste",MB_YESNO|MB_ICONQUESTION);menuOpen=false;if(result!=IDYES)return;}
  if(history.mutate(++mutationToken,id,kind,value)){mutationPending=true;notice(L"Saving change...");}
 }
 void cardMenu(POINT p){
  const auto* row=selectedRow();if(!row||queryPending||pastePending||mutationPending)return;
  const auto clipId=row->id,boardId=activeBoard;
  const auto choices=boards;
  HMENU m=CreatePopupMenu();if(!m)return;
  AppendMenuW(m,MF_STRING,ID_PREVIEW,previewOpen?L"Close preview":L"Preview");
  if(previewOpen&&previewData.editableText&&previewId==row->id)AppendMenuW(m,MF_STRING,ID_EDIT_PREVIEW,L"Edit preview text...");
  AppendMenuW(m,MF_STRING,ID_PIN,row->pinned?L"Unpin":L"Pin");
  AppendMenuW(m,MF_STRING,ID_FAVORITE,row->favorite?L"Remove favorite":L"Favorite");
  AppendMenuW(m,MF_STRING,ID_SECURE_SYNC,L"Send to paired device...");
  if(!choices.empty()){
   const HMENU destinations=CreatePopupMenu();
   if(destinations){
    for(std::size_t index=0;index<choices.size();++index){
     const auto label=boardMenuLabel(choices[index].name);
     AppendMenuW(destinations,MF_STRING,ID_FIRST_BOARD+index,label.c_str());
    }
    if(!AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(destinations),L"Add to Pinboard"))DestroyMenu(destinations);
   }
  }
  if(boardId)AppendMenuW(m,MF_STRING,ID_REMOVE_FROM_BOARD,L"Remove from this Pinboard");
  AppendMenuW(m,MF_SEPARATOR,0,nullptr);AppendMenuW(m,MF_STRING,ID_DELETE,L"Delete");
  AppendMenuW(m,MF_STRING,ID_SETTINGS,L"Settings");
  menuOpen=true;const auto command=TrackPopupMenu(m,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,nullptr);menuOpen=false;DestroyMenu(m);
  using K=dk::standalone::HistoryWorker::MutationKind;
  if(command==ID_SECURE_SYNC){openSync(clipId);return;}
  if(command>=ID_FIRST_BOARD&&command-ID_FIRST_BOARD<choices.size()){
   mutationPending=history.setBoardMember(++mutationToken,choices[command-ID_FIRST_BOARD].id,clipId,true);
   return;
  }
  if(command==ID_REMOVE_FROM_BOARD){
   mutationPending=history.setBoardMember(++mutationToken,boardId,clipId,false);return;
  }
  if(command==ID_PREVIEW)togglePreview();else if(command==ID_EDIT_PREVIEW)editPreview();else if(command==ID_PIN)mutateSelected(K::pin);else if(command==ID_FAVORITE)mutateSelected(K::favorite);else if(command==ID_DELETE)mutateSelected(K::remove);else if(command==ID_SETTINGS)openSettings();
 }
 void drawCard(const DRAWITEMSTRUCT& item){
  const auto& rows=item.hwndItem==pinnedList?pinnedRows:visibleRows;
  if(item.itemID>=rows.size()){FillRect(item.hDC,&item.rcItem,background);return;}
  const auto& row=rows[item.itemID];const auto body=utf8ToWide(row.preview),source=utf8ToWide(row.source);
  if(cards.draw(item.hDC,item.rcItem,GetDpiForWindow(hwnd),body,source,row.pinned,row.favorite,(item.itemState&ODS_SELECTED)!=0,theme()))return;
  FillRect(item.hDC,&item.rcItem,fieldBrush);RECT r=item.rcItem;InflateRect(&r,-12,-6);SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,panelColor(theme().foreground));
  DrawTextW(item.hDC,body.c_str(),static_cast<int>(body.size()),&r,DT_WORDBREAK|DT_END_ELLIPSIS|DT_NOPREFIX);
 }
 void drawPreview(const DRAWITEMSTRUCT& item){
  FillRect(item.hDC,&item.rcItem,fieldBrush);const auto& im=previewData.image;if(!im.width||!im.height||im.bgra.size()!=std::size_t(im.width)*im.height*4)return;
  const int w=static_cast<int>(item.rcItem.right-item.rcItem.left),h=static_cast<int>(item.rcItem.bottom-item.rcItem.top);if(w<=0||h<=0)return;
  const double scale=(std::min)(double(w)/im.width,double(h)/im.height);const int iw=(std::max)(1,static_cast<int>(im.width*scale)),ih=(std::max)(1,static_cast<int>(im.height*scale));
  BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=static_cast<LONG>(im.width);bi.bmiHeader.biHeight=-static_cast<LONG>(im.height);bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  SetStretchBltMode(item.hDC,HALFTONE);StretchDIBits(item.hDC,item.rcItem.left+(w-iw)/2,item.rcItem.top+(h-ih)/2,iw,ih,0,0,im.width,im.height,im.bgra.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
 }
 void renderRows(const std::vector<dk::standalone::ClipSummary>& rows){
  const auto selected=selectedId();LRESULT restoreIndex=LB_ERR;
  const bool listFocused=GetFocus()==list||GetFocus()==pinnedList;
  const auto topId=[](HWND control,const auto& previous){
   const auto top=SendMessageW(control,LB_GETTOPINDEX,0,0);
   return top>0&&static_cast<std::size_t>(top)<previous.size()?previous[top].id:0;
  };
  const auto pinnedTop=topId(pinnedList,pinnedRows),historyTop=topId(list,visibleRows);
  for(HWND control:{list,pinnedList}){
   SendMessageW(control,WM_SETREDRAW,FALSE,0);
   SendMessageW(control,LB_RESETCONTENT,0,0);
  }
  visibleRows.clear();pinnedRows.clear();
  for(const auto& row:rows){
   std::wstring label;
   if(row.pinned)label+=L"[PIN] ";
   if(row.favorite)label+=L"[STAR] ";
   label+=utf8ToWide(row.preview);
   const HWND control=row.pinned?pinnedList:list;
   const auto index=SendMessageW(control,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
   if(index!=LB_ERR&&index!=LB_ERRSPACE){
    (row.pinned?pinnedRows:visibleRows).push_back(row);
    if(row.id==selected){restoreIndex=index;activeList=control;}
   }
  }
  if(restoreIndex==LB_ERR)activeList=pinnedRows.empty()?list:pinnedList;
  SendMessageW(activeList,LB_SETCURSEL,restoreIndex==LB_ERR?0:restoreIndex,0);
  const auto restoreTop=[](HWND control,const auto& current,std::int64_t id){
   const auto row=std::find_if(current.begin(),current.end(),[id](const auto& clip){return clip.id==id;});
   if(row!=current.end())SendMessageW(control,LB_SETTOPINDEX,static_cast<WPARAM>(row-current.begin()),0);
  };
  restoreTop(pinnedList,pinnedRows,pinnedTop);
  restoreTop(list,visibleRows,historyTop);
  for(HWND control:{list,pinnedList}){
   SendMessageW(control,WM_SETREDRAW,TRUE,0);
   InvalidateRect(control,nullptr,TRUE);
  }
  layout();
  if(listFocused)SetFocus(activeList);
  requestPreview();
 }
 void show(){
  if(pastePending)cancelPaste();
  if(!IsWindowVisible(hwnd))target=dk::standalone::PasteTarget::snapshot(hwnd);
  POINT point{};GetCursorPos(&point);
  HMONITOR monitor=MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST);
  MONITORINFO info{};info.cbSize=sizeof(info);GetMonitorInfoW(monitor,&info);
  const UINT dpi=GetDpiForWindow(hwnd);const int width=MulDiv(static_cast<int>(settings.width),dpi,96),height=MulDiv(620,dpi,96);
  int x=(std::min)(point.x,info.rcWork.right-width),y=(std::min)(point.y,info.rcWork.bottom-height);
  x=(std::max)(x,static_cast<int>(info.rcWork.left));y=(std::max)(y,static_cast<int>(info.rcWork.top));
  SetWindowPos(hwnd,HWND_TOPMOST,x,y,width,height,SWP_SHOWWINDOW);
  layout();SetForegroundWindow(hwnd);SetFocus(activeList);refresh();
 }
 void hide(){cancelPaste();clearPreview();++queryToken;queryPending=false;ShowWindow(hwnd,SW_HIDE);}
 void pasteSelected(){
  if(pastePending||queryPending||mutationPending||!IsWindowVisible(hwnd))return;
  const auto id=selectedId();if(id<=0)return;
  if(!target.valid()){notice(L"No valid paste target. Open Daste from the target app.");return;}
  if(!SetTimer(hwnd,PASTE_TIMER,35,nullptr)){notice(L"Could not start paste.");return;}
  pasteTarget=target;pasteSequence=GetClipboardSequenceNumber();pasteStarted=GetTickCount64();
  pastePending=true;pasteHidden=false;pastePolicy.begin(pasteStarted);
  history.load(++pasteToken,id);notice(L"Preparing paste...");
 }
 void poll(){
  if(history.openFailed()){
   KillTimer(hwnd,PASTE_TIMER);
   menuOpen=true;
   MessageBoxW(hwnd,L"Daste could not open or upgrade its history database.",L"Daste",MB_ICONERROR|MB_OK);
   exiting=true;DestroyWindow(hwnd);return;
  }
  if(!menuOpen&&!pastePending&&legacyScan.valid()&&legacyScan.wait_for(std::chrono::milliseconds(0))==std::future_status::ready)
   showLegacyScanResult();
  if(!menuOpen&&!pastePending&&!mutationPending&&legacyArchive.valid()
     &&legacyArchive.wait_for(std::chrono::milliseconds(0))==std::future_status::ready)
   finishLegacyArchive();
  if(!legacyScanGate.occupied()&&!importingLegacy)KillTimer(hwnd,LEGACY_TIMER);
  std::optional<dk::standalone::HistoryWorker::MutationResult> mutation;
  if(!importingLegacy||!menuOpen)mutation=history.takeMutation();
  if(auto& result=mutation;result){
   if(result->token==mutationToken){
    mutationPending=false;notice(result->ok?L"Saved.":L"Change failed.");
    if(importingLegacy){
     importingLegacy=false;
     std::wstring message=L"Import could not preserve every entry. No clips were added.";
     if(result->imported){
      const auto& summary=*result->imported;
      message=L"Imported "+std::to_wstring(summary.clips)+L" clips and "+std::to_wstring(summary.boards)
       +L" Pinboards.\nAlready imported: "+std::to_wstring(summary.previouslyImported)+L".";
     }
     menuOpen=true;
     MessageBoxW(hwnd,message.c_str(),L"Import Ditto history",MB_OK|(result->ok?MB_ICONINFORMATION:MB_ICONWARNING));
     menuOpen=false;
    }
    if(textEditor){
     if(result->ok)EndDialog(textEditor,IDOK);
     else{
      const HWND dialog=textEditor;
      for(const auto id:{IDOK,IDCANCEL,IDC_EDIT_TEXT})EnableWindow(GetDlgItem(dialog,id),TRUE);
      MessageBoxW(dialog,L"Could not save. Check the text and try again.",L"Daste",MB_OK|MB_ICONERROR);
      SetFocus(GetDlgItem(dialog,IDC_EDIT_TEXT));
     }
    }
    if(IsWindowVisible(hwnd))refresh();
   }
  }
  if(auto result=history.takePreview()){
   if(previewOpen&&IsWindowVisible(hwnd)&&result->token==previewToken&&result->id==previewId&&result->id==selectedId()){
    previewData=std::move(result->preview);
    const bool image=previewData.image.width&&previewData.image.height;
    if(image){ShowWindow(previewText,SW_HIDE);ShowWindow(previewImage,SW_SHOW);InvalidateRect(previewImage,nullptr,TRUE);}
    else{
     std::wstring text=previewData.text.empty()?utf8ToWide(previewData.utf8):std::wstring(previewData.text.begin(),previewData.text.end());
     text=dk::previewNewlines(text);SetWindowTextW(previewText,text.c_str());ShowWindow(previewImage,SW_HIDE);ShowWindow(previewText,SW_SHOW);
    }
   }
  }
  if(auto result=history.takeQuery()){
   if(result->token==queryToken&&IsWindowVisible(hwnd)){
    boards=std::move(result->boards);
    const auto board=std::find_if(boards.begin(),boards.end(),[this](const auto& item){return item.id==activeBoard;});
    SetWindowTextW(boardsButton,board==boards.end()?L"Pinboards":utf8ToWide(board->name).c_str());
    if(activeBoard&&board==boards.end()){selectBoard(0);return;}
    renderRows(result->rows);queryPending=false;seenRevision=queryRevision;
   }
  }
  if(auto result=history.takeLoad()){
   if(pastePending&&result->token==pasteToken){
    if(!result->payload){cancelPaste(L"Clipboard item unavailable.");}
    else pastePayload=std::move(result->payload);
   }
  }
  if(!pastePending){
   if(IsWindowVisible(hwnd)&&!queryPending&&seenRevision!=history.revision())refresh();
   return;
  }
  const auto now=GetTickCount64();
  const bool intact=GetClipboardSequenceNumber()==pasteSequence;
  if(!pasteTarget.valid()||!intact||now-pasteStarted>=dk::FocusPastePolicy::timeoutMs){cancelPaste(L"Paste cancelled: target or clipboard changed, or timed out.");return;}
  if(!pasteHidden&&GetForegroundWindow()!=hwnd){hide();return;}
  if(!pastePayload||!dk::standalone::pasteKeysReleased())return;
  if(!pasteHidden){
   pasteHidden=true;clearPreview();ShowWindow(hwnd,SW_HIDE);pasteTarget.activate();return;
  }
  // Do not steal focus back after the user switches to a different app.
  if(GetForegroundWindow()!=pasteTarget.root){cancelPaste(L"Paste cancelled: focus changed.");return;}
  const auto decision=pastePolicy.observe({pasteTarget.valid(),intact,true,pasteTarget.focused(),now});
  if(decision==dk::PasteDecision::restoreTarget){pasteTarget.activate();return;}
  if(decision==dk::PasteDecision::wait)return;
  if(decision!=dk::PasteDecision::send){cancelPaste(L"Paste cancelled.");return;}
  if(!pasteTarget.focused()||GetClipboardSequenceNumber()!=pasteSequence){cancelPaste(L"Paste cancelled: focus or clipboard changed.");return;}
  DWORD restored=0;
  if(!dk::standalone::Win32Clipboard::restore(hwnd,*pastePayload,&pasteSequence,&restored)){cancelPaste(L"Could not restore clipboard.");return;}
  const bool sent=restored&&GetClipboardOwner()==hwnd&&pasteTarget.focused()&&dk::standalone::pasteKeysReleased()&&GetClipboardSequenceNumber()==restored&&dk::standalone::injectPaste();
  cancelPaste(sent?L"Paste sent.":L"Paste failed; the restored item is on the clipboard.");
 }
 static LRESULT CALLBACK listProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
  auto* self=reinterpret_cast<App*>(data);
  if(self&&m==WM_KEYDOWN){
   if(w==VK_RETURN){self->pasteSelected();return 0;}
   if(w==VK_ESCAPE){self->hide();return 0;}
   if(w==VK_SPACE){self->togglePreview();return 0;}
   const auto index=SendMessageW(h,LB_GETCURSEL,0,0);
   if(w==VK_UP&&h==self->list&&index<=0&&!self->pinnedRows.empty()){
    SetFocus(self->pinnedList);
    SendMessageW(self->pinnedList,LB_SETCURSEL,self->pinnedRows.size()-1,0);self->requestPreview();return 0;
   }
   if(w==VK_DOWN&&h==self->pinnedList&&!self->visibleRows.empty()&&index+1==static_cast<LRESULT>(self->pinnedRows.size())){
    SetFocus(self->list);return 0;
   }
  }
  if(self&&m==WM_CONTEXTMENU){
   POINT p{};if(l==static_cast<LPARAM>(-1)){GetCursorPos(&p);}else{p.x=static_cast<short>(LOWORD(l));p.y=static_cast<short>(HIWORD(l));POINT local=p;ScreenToClient(h,&local);const auto hit=SendMessageW(h,LB_ITEMFROMPOINT,0,MAKELPARAM(local.x,local.y));if(HIWORD(hit))return 0;SendMessageW(h,LB_SETCURSEL,LOWORD(hit),0);}
   self->activateList(h);self->cardMenu(p);return 0;
  }
  return DefSubclassProc(h,m,w,l);
 }
 static LRESULT CALLBACK editProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
  auto* self=reinterpret_cast<App*>(data);
  if(self&&m==WM_KEYDOWN){if(w==VK_ESCAPE){self->hide();return 0;}if(w==VK_RETURN){self->pasteSelected();return 0;}if(w==VK_DOWN){SetFocus(self->activeList);return 0;}}
  return DefSubclassProc(h,m,w,l);
 }
 static LRESULT CALLBACK windowProc(HWND h,UINT m,WPARAM w,LPARAM l){
  App* self=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if(m==WM_NCCREATE){
   auto* cs=reinterpret_cast<CREATESTRUCTW*>(l);self=static_cast<App*>(cs->lpCreateParams);
   SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));self->hwnd=h;
  }
  if(!self)return DefWindowProcW(h,m,w,l);
  if(taskbarCreated&&m==taskbarCreated){self->tray=false;self->addTray();return 0;}
  switch(m){
  case WM_CREATE:if(!self->initialize(h)){self->shutdown();return -1;}return 0;
  case WM_SIZE:self->layout();return 0;
  case WM_DWMCOMPOSITIONCHANGED:case WM_SETTINGCHANGE:case WM_THEMECHANGED:
   self->refreshBackdrop();break;
  case WM_DPICHANGED:{auto* r=reinterpret_cast<RECT*>(l);SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);self->layout();return 0;}
  case WM_MEASUREITEM:{auto* item=reinterpret_cast<MEASUREITEMSTRUCT*>(l);if(item&&(item->CtlID==ID_LIST||item->CtlID==ID_PINNED_LIST)){item->itemHeight=MulDiv(item->CtlID==ID_PINNED_LIST?72:94,GetDpiForWindow(h),96);return TRUE;}break;}
  case WM_DRAWITEM:{auto* item=reinterpret_cast<DRAWITEMSTRUCT*>(l);if(item&&(item->CtlID==ID_LIST||item->CtlID==ID_PINNED_LIST)){self->drawCard(*item);return TRUE;}if(item&&item->CtlID==ID_IMAGE){self->drawPreview(*item);return TRUE;}break;}
  case WM_HOTKEY:if(self->hotkey&&w==static_cast<WPARAM>(self->hotkey)&&!self->menuOpen){if(IsWindowVisible(h))self->hide();else self->show();}return 0;
  case WM_SHOW_INSTANCE:self->show();return 0;
  case WM_HISTORY_READY:if(self->historySignal.consume(h,w))self->poll();return 0;
  case WM_TIMER:if(w==PASTE_TIMER||w==LEGACY_TIMER)self->poll();return 0;
  case WM_TRAY:
   if(LOWORD(l)==NIN_SELECT||LOWORD(l)==NIN_KEYSELECT||LOWORD(l)==WM_LBUTTONUP)self->show();
   else if(LOWORD(l)==WM_CONTEXTMENU||LOWORD(l)==WM_RBUTTONUP)self->trayMenu();
   return 0;
  case WM_ACTIVATE:
   if(LOWORD(w)==WA_INACTIVE&&self->settings.hideOnDeactivate&&!self->menuOpen&&!self->pasteHidden&&IsWindowVisible(h))self->hide();
   return 0;
  case WM_COMMAND:
   if(LOWORD(w)==ID_SEARCH&&HIWORD(w)==EN_CHANGE)self->refresh();
   if(LOWORD(w)==ID_LIST||LOWORD(w)==ID_PINNED_LIST){
    if(HIWORD(w)==LBN_SELCHANGE||HIWORD(w)==LBN_SETFOCUS||HIWORD(w)==LBN_DBLCLK)
     self->activateList(reinterpret_cast<HWND>(l));
    if(HIWORD(w)==LBN_DBLCLK)self->pasteSelected();
   }
   if(LOWORD(w)==ID_PREVIEW&&HIWORD(w)==BN_CLICKED)self->togglePreview();
   if(LOWORD(w)==ID_FAVORITES_VIEW&&HIWORD(w)==BN_CLICKED)self->toggleFavorites();
   if(LOWORD(w)==ID_BOARDS&&HIWORD(w)==BN_CLICKED)self->showBoardMenu();
   return 0;

  case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{
   HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,panelColor(self->theme().foreground));SetBkColor(dc,panelColor(self->theme().search));
   return reinterpret_cast<LRESULT>(self->fieldBrush);
  }
  case WM_ERASEBKGND:{
   RECT r{};GetClientRect(h,&r);
   const auto brush=self->backdropActive?static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)):self->background;
   FillRect(reinterpret_cast<HDC>(w),&r,brush);return 1;
  }
  case WM_CLOSE:if(self->exiting||(!self->tray&&!self->hotkey))DestroyWindow(h);else self->hide();return 0;
  case WM_ENDSESSION:if(w){self->exiting=true;DestroyWindow(h);}return 0;
  case WM_DESTROY:self->shutdown();PostQuitMessage(0);return 0;
  }
  return DefWindowProcW(h,m,w,l);
 }
};
LRESULT CALLBACK ClipboardListener::windowProc(HWND hwnd,UINT message,WPARAM w,LPARAM l){
 auto* self=reinterpret_cast<ClipboardListener*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
 if(message==WM_NCCREATE){
  auto* cs=reinterpret_cast<CREATESTRUCTW*>(l);self=static_cast<ClipboardListener*>(cs->lpCreateParams);
  SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
 }
 if(!self)return DefWindowProcW(hwnd,message,w,l);
 if(message==WM_CREATE)return AddClipboardFormatListener(hwnd)?0:-1;
 if(message==WM_CLIPBOARDUPDATE){
  self->observed_=GetClipboardSequenceNumber();self->retries_=0;
  self->syncTicket_=dk::sync::autoCaptureMailbox.epoch();
  KillTimer(hwnd,CAPTURE_RETRY);self->capture(hwnd);return 0;
 }
 if(message==WM_TIMER&&w==CAPTURE_RETRY){KillTimer(hwnd,CAPTURE_RETRY);if(self->observed_==GetClipboardSequenceNumber())self->capture(hwnd);return 0;}
 if(message==WM_CLOSE){DestroyWindow(hwnd);return 0;}
 if(message==WM_DESTROY){KillTimer(hwnd,CAPTURE_RETRY);RemoveClipboardFormatListener(hwnd);PostQuitMessage(0);return 0;}
 return DefWindowProcW(hwnd,message,w,l);
}
void ClipboardListener::capture(HWND window){
 try{
  dk::ClipboardPayload payload;std::string source;bool busy=false;
  bool nativeFormatsKnown=false;
  if(dk::standalone::Win32Clipboard::capture(window,payload,source,&busy,&nativeFormatsKnown)){
   if(observed_==GetClipboardSequenceNumber())app_.history.submit(std::move(payload),std::move(source),syncTicket_,nativeFormatsKnown);
  }else if(busy&&observed_==GetClipboardSequenceNumber()&&++retries_<=8)SetTimer(window,CAPTURE_RETRY,25,nullptr);
 }catch(...){}
}
void ClipboardListener::run(){
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=windowProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=CaptureClass;
 RegisterClassExW(&wc);
 MSG queued{};PeekMessageW(&queued,nullptr,WM_USER,WM_USER,PM_NOREMOVE);
 HWND window=CreateWindowExW(0,CaptureClass,L"",0,0,0,0,0,nullptr,nullptr,wc.hInstance,this);
 {std::lock_guard<std::mutex> lock(mutex_);hwnd_=window;ready_=true;}
 readyCv_.notify_all();if(!window)return;
 MSG message;while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}
}
bool ClipboardListener::start(){
 if(started_)return hwnd_!=nullptr;
 started_=true;thread_=std::thread([this]{run();});
 std::unique_lock<std::mutex> lock(mutex_);readyCv_.wait(lock,[&]{return ready_;});return hwnd_!=nullptr;
}
void ClipboardListener::stop(){
 if(!started_)return;HWND window=nullptr;
 {std::lock_guard<std::mutex> lock(mutex_);window=hwnd_;}
 if(window)PostMessageW(window,WM_CLOSE,0,0);
 if(thread_.joinable())thread_.join();started_=false;hwnd_=nullptr;
}

}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR arguments,int){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 HANDLE mutex=CreateMutexW(nullptr,TRUE,L"Local\\Daste.Standalone.Instance");
 if(!mutex)return 1;
 if(GetLastError()==ERROR_ALREADY_EXISTS){if(HWND existing=FindWindowW(MainClass,nullptr))PostMessageW(existing,WM_SHOW_INSTANCE,0,0);CloseHandle(mutex);return 0;}
 taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
 INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES};InitCommonControlsEx(&controls);
 App app;app.historyPath=databasePath();
 if(app.historyPath.empty()){
  MessageBoxW(nullptr,L"Daste could not open its own history database.",L"Daste",MB_ICONERROR|MB_OK);CloseHandle(mutex);return 1;
 }
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=App::windowProc;wc.hInstance=instance;
 wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=nullptr;wc.lpszClassName=MainClass;
 if(!RegisterClassExW(&wc)){CloseHandle(mutex);return 1;}
 HWND hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,MainClass,L"Daste",WS_POPUP|WS_BORDER,
  CW_USEDEFAULT,CW_USEDEFAULT,460,620,nullptr,nullptr,instance,&app);
 if(!hwnd){CloseHandle(mutex);return 1;}
 if(!app.tray||(arguments&&std::wstring_view(arguments)==L"--open"))app.show();
 MSG message;while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}
 app.history.stop();CloseHandle(mutex);return static_cast<int>(message.wParam);
}
