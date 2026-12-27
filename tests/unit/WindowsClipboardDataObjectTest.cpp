#include <cstdio>
#include "Win32ClipboardPayloadReader.h"
#include "Win32MetafileThumbnail.h"
#include "Win32NativeTools.h"
#include <commctrl.h>
#include "Win32PasteTarget.h"
#include "Win32ClipboardPayloadWriter.h"
#include "../../DK/Core/ImageComposition.h"
#include "../../DK/Adapters/Win32ClipboardSnapshot.h"
#include "Win32ClipboardChangeSource.h"
#include "Win32NativeCaptureSession.h"
#include "Win32McpSetupClipboard.h"
#include "../../DK/Storage/NativeHistoryRepository.h"
#include "../../DK/Adapters/Win32StandaloneProfile.h"
#include "../../DK/Adapters/Win32NativeHostGuard.h"
#include <shlobj.h>
#include <atomic>
#include <cassert>
#include <thread>
#include <cstring>
#include <cwchar>
#include <limits>
#include <vector>
#include <fstream>
#include <filesystem>

using namespace dk;
using namespace dk::win32;
// Privacy protection (DasteNativePrivacyProtection) is a user setting that
// defaults to off since Alpha 208. Fixtures that prove private, password
// manager and Daste MCP credential copies are excluded run with it enabled.
struct PrivacyOnSettings final:ISettingsStore{
 std::int32_t integer(std::u16string_view key,std::int32_t fallback)override{return key==u"DasteNativePrivacyProtection"?1:fallback;}
 bool setInteger(std::u16string_view,std::int32_t)override{return false;}
 std::u16string text(std::u16string_view,std::u16string_view fallback)override{return std::u16string(fallback);}
 bool setText(std::u16string_view,std::u16string_view)override{return false;}
};

namespace {
class Port final : public IClipboardCapturePort {
public:
    ClipboardCaptureToken token{1,2};
    ClipboardCaptureObservation observe() noexcept override {
        return {ClipboardCaptureStatus::observed, token, 0};
    }
    ClipboardCaptureStatus validate(const ClipboardCaptureToken& t) noexcept override {
        return token.matches(t) ? ClipboardCaptureStatus::observed : ClipboardCaptureStatus::stale;
    }
};
class Object final : public IDataObject {
public:
    ULONG refs = 1;
    CLIPFORMAT png = static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"PNG"));
    CLIPFORMAT storage = static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"Daste.CI.StructuredStorage"));
    std::vector<FORMATETC> entries;
    Port* mutate = nullptr;
    std::atomic_bool* cancel = nullptr;
    bool failPng = false;
    int reads = 0;
    Object() {
        entries = {{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL},
                   {CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL},
                   {CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL},
                   {png,nullptr,DVASPECT_CONTENT,-1,TYMED_ISTREAM}};
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid == IID_IUnknown || iid == IID_IDataObject) {
            *out = static_cast<IDataObject*>(this); AddRef(); return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* f, STGMEDIUM* m) override {
        *m = {};
        if (f->cfFormat == CF_UNICODETEXT) {
            ++reads;
            const unsigned char bytes[]{65,0,0,0};
            HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT, sizeof(bytes));
            if (!h) return E_OUTOFMEMORY;
            void* p = ::GlobalLock(h);
            if (!p) { ::GlobalFree(h); return E_FAIL; }
            std::memcpy(p,bytes,sizeof(bytes)); ::GlobalUnlock(h);
            m->tymed = TYMED_HGLOBAL; m->hGlobal = h; return S_OK;
        }
        if (f->cfFormat == storage && (f->tymed&TYMED_ISTORAGE)) {
            ILockBytes* bytes=nullptr;
            HRESULT hr=CreateILockBytesOnHGlobal(nullptr,TRUE,&bytes);
            if(FAILED(hr))return hr;
            IStorage* st=nullptr;
            hr=StgCreateDocfileOnILockBytes(bytes,STGM_CREATE|STGM_READWRITE|STGM_SHARE_EXCLUSIVE,0,&st);
            bytes->Release();
            if(FAILED(hr))return hr;
            IStream* stream=nullptr;
            hr=st->CreateStream(L"Payload",STGM_CREATE|STGM_READWRITE|STGM_SHARE_EXCLUSIVE,0,0,&stream);
            if(SUCCEEDED(hr)){
                const unsigned char payload[]{0x44,0,0xA5,0xFF};
                ULONG written=0;hr=stream->Write(payload,sizeof(payload),&written);
                if(SUCCEEDED(hr)&&written!=sizeof(payload))hr=E_FAIL;
                stream->Release();
            }
            if(SUCCEEDED(hr))hr=st->Commit(STGC_DEFAULT);
            if(FAILED(hr)){st->Release();return hr;}
            m->tymed=TYMED_ISTORAGE;m->pstg=st;return S_OK;
        }
        if (f->cfFormat == png) {
            ++reads;
            if (failPng) return E_ACCESSDENIED;
            IStream* stream = nullptr;
            HRESULT hr = ::CreateStreamOnHGlobal(nullptr, TRUE, &stream);
            if (FAILED(hr)) return hr;
            const unsigned char bytes[]{1,2,3,4,5};
            ULONG written = 0;
            hr = stream->Write(bytes,sizeof(bytes),&written);
            if (FAILED(hr) || written != sizeof(bytes)) { stream->Release(); return E_FAIL; }
            // The returned stream is deliberately at its end.
            m->tymed = TYMED_ISTREAM; m->pstm = stream;
            if (mutate) ++mutate->token.generation;
            if (cancel) cancel->store(true);
            return S_OK;
        }
        return DV_E_FORMATETC;
    }
    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* out) override {
        if (out) out->ptd = nullptr; return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*, BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction, IEnumFORMATETC** out) override {
        if (direction != DATADIR_GET) return E_NOTIMPL;
        return ::SHCreateStdEnumFmtEtc(static_cast<UINT>(entries.size()), entries.data(), out);
    }
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override { return OLE_E_ADVISENOTSUPPORTED; }
};
Object* current = nullptr;
IDataObject* writtenObject=nullptr;
HRESULT WINAPI setMock(IDataObject* object){
 if(!object)return E_POINTER;
 if(writtenObject)writtenObject->Release();
 writtenObject=object;writtenObject->AddRef();return S_OK;
}
HRESULT WINAPI failSet(IDataObject*){return E_ACCESSDENIED;}
HRESULT WINAPI openMock(IDataObject** out) {
    *out = current;
    if (!current) return CLIPBRD_E_CANT_OPEN;
    current->AddRef();
    return S_OK;
}
}

int main(int argc,char** argv) {
    // Only the hosted runner may prepare a fresh default-profile fixture for
    // replaying the unmodified published executable. Never adopt or overwrite
    // a directory, even an empty one. The script archives this directory.
    if(argc==2&&std::strcmp(argv[1],"--ci-prepare-binary-profile")==0){
     wchar_t ci[16]{},hosted[32]{},opt[16]{};
     if(!GetEnvironmentVariableW(L"GITHUB_ACTIONS",ci,16)||wcscmp(ci,L"true")||
        !GetEnvironmentVariableW(L"RUNNER_ENVIRONMENT",hosted,32)||wcscmp(hosted,L"github-hosted")||
        !GetEnvironmentVariableW(L"DASTE_CI_BINARY_PARITY",opt,16)||wcscmp(opt,L"1"))return 90;
     if(dk::win32::nativeHostPresent()||dk::win32::otherClipboardHostRunning())return 91;
     if(FAILED(OleInitialize(nullptr)))return 92;
     struct OleGuard{~OleGuard(){OleUninitialize();}} ole;
     auto path=dk::win32::standalonePath();if(path.empty())return 93;
     wchar_t old[4]{};
     if(GetEnvironmentVariableW(L"DASTE_CI_OLD_PROFILE",old,4)==1&&old[0]==L'1')
      path=(std::filesystem::path(path).parent_path().parent_path()/L"DasteNative"/L"History.db").wstring();
     const auto dir=std::filesystem::path(path).parent_path();
     if(!CreateDirectoryW(dir.c_str(),nullptr))return 94;
     if(!dk::win32::createStandaloneProfile(path))return 95;
     dk::sync::win::HistoryFile file(path);if(!dk::win32::standaloneIdentity(file))return 96;
     wchar_t exe[32768]{};if(!GetModuleFileNameW(nullptr,exe,32768))return 97;
     auto basename=std::filesystem::path(exe).filename().wstring();
     wchar_t appFixture[8]{};
     const bool appReplay=GetEnvironmentVariableW(L"DASTE_CI_APPLICATION_CLIPBOARD",appFixture,8)&&!wcscmp(appFixture,L"1");
     wchar_t autoFixture[8]{};
     const bool automatic=appReplay&&GetEnvironmentVariableW(L"DASTE_CI_APP_AUTO",autoFixture,8)&&!wcscmp(autoFixture,L"1");
     if(appReplay)basename+=L";msedge.exe;chrome.exe;winword.exe;excel.exe";
     dk::sync::AutoCapturePolicy policy{basename,{},true};
     dk::NativeSettingsStore settings(file.path());
     if(automatic&&(!settings.setText(dk::rules::contentKey,u"msedge.exe=DasteExclude[0-9]{6}\nchrome.exe=DasteExclude[0-9]{6}")||
        !settings.setText(dk::rules::shortcutKey,u"msedge.exe=Shift+Insert\nchrome.exe=Shift+Insert")))return 98;
     if(!dk::win32::saveStandalonePolicy(file,policy)||!dk::win32::saveStandaloneNamedConsent(file,policy,true)||
        !settings.setInteger(u"DasteUiAutoUpdate",0)||!settings.setInteger(u"DastePrimaryHotkey",0)||
        !settings.setInteger(u"DasteNativeCaptureAllFormats",1)||
        !settings.setInteger(u"DasteNativePosition1",MAKEWORD(VK_F8,HOTKEYF_CONTROL|HOTKEYF_ALT))||
        !settings.setInteger(u"DasteNativeBuffer1Paste",MAKEWORD(VK_F9,HOTKEYF_CONTROL|HOTKEYF_ALT))||
        !settings.setInteger(u"DasteNativeFirstPosition",appReplay?1:4)||!settings.setInteger(u"DasteNativePasteOnPosition",appReplay&&!automatic?0:1)||
        !settings.setInteger(u"DasteNativePasteAfterSelection",1))return 98;
     for(unsigned slot=0;slot<5;++slot){
      const std::u16string prefix=u"DasteNativeBuffer"+std::u16string(1,static_cast<char16_t>(u'1'+slot));
      const auto chord=[](unsigned key){return MAKEWORD(key,HOTKEYF_CONTROL|HOTKEYF_ALT);};
      if(!settings.setInteger(prefix+u"Store",chord(VK_F1+slot))||
         !settings.setInteger(prefix+u"Cut",chord(VK_F15+slot))||
         !settings.setInteger(prefix+u"Paste",chord(slot?VK_F19+slot:VK_F9)))return 98;
     }
     return 0;
    }
    if(argc==2&&std::strcmp(argv[1],"--ci-paste-target")==0){
     wchar_t ci[16]{},hosted[32]{},expected[128]{},ready[32768]{},resultPath[32768]{},hotkey[16]{};
     if(!GetEnvironmentVariableW(L"GITHUB_ACTIONS",ci,16)||wcscmp(ci,L"true")||
        !GetEnvironmentVariableW(L"RUNNER_ENVIRONMENT",hosted,32)||wcscmp(hosted,L"github-hosted")||
        !GetEnvironmentVariableW(L"DASTE_CI_PASTE_EXPECTED",expected,128)||
        !GetEnvironmentVariableW(L"DASTE_CI_PASTE_READY",ready,32768)||
        !GetEnvironmentVariableW(L"DASTE_CI_PASTE_RESULT",resultPath,32768))return 90;
     WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=DefWindowProcW;cls.lpszClassName=L"Daste.CI.PasteTarget";
     if(!RegisterClassW(&cls))return 91;
     HWND root=CreateWindowExW(0,cls.lpszClassName,L"Daste CI actual paste target",WS_OVERLAPPEDWINDOW|WS_VISIBLE,100,100,500,180,nullptr,nullptr,cls.hInstance,nullptr);
     HWND edit=root?CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,12,12,440,40,root,nullptr,cls.hInstance,nullptr):nullptr;
     if(!root||!edit)return 92;
     std::ofstream focusTrace(std::filesystem::path(std::wstring(resultPath)+L".focus"),std::ios::binary);
     auto logState=[&](const char* phase){
      DWORD fgPid=0,clipPid=0;const auto fg=GetForegroundWindow();GetWindowThreadProcessId(fg,&fgPid);GetWindowThreadProcessId(GetClipboardOwner(),&clipPid);
      wchar_t clsName[128]{};GetClassNameW(fg,clsName,128);char clsUtf[512]{};WideCharToMultiByte(CP_UTF8,0,clsName,-1,clsUtf,512,nullptr,nullptr);
      focusTrace<<phase<<" t="<<GetTickCount64()<<" foreground_pid="<<fgPid<<" foreground_class="<<clsUtf<<" target_pid="<<GetCurrentProcessId()<<" root_focused="<<(fg==root)<<" edit_focused="<<(GetFocus()==edit)<<" clipboard_pid="<<clipPid<<" sequence="<<GetClipboardSequenceNumber()<<" edit_length="<<GetWindowTextLengthW(edit)<<"\n";focusTrace.flush();
     };
     auto pump=[](){MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}};
     auto stableFocus=[&](){
      SetWindowPos(root,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);
      ULONGLONG stable=0;const auto deadline=GetTickCount64()+4000;bool clicked=false;
      while(GetTickCount64()<deadline){
       pump();const auto now=GetTickCount64();
       if(GetForegroundWindow()==root&&GetFocus()==edit){if(!stable)stable=now;if(now-stable>=200)return true;}
       else{
        stable=0;SetForegroundWindow(root);SetFocus(edit);
        if(GetForegroundWindow()!=root&&!clicked){
         POINT point{30,20};ClientToScreen(edit,&point);
         if(WindowFromPoint(point)==edit){
          SetCursorPos(point.x,point.y);INPUT click[2]{};for(auto& item:click)item.type=INPUT_MOUSE;
          click[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;click[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;
          clicked=SendInput(2,click,sizeof(INPUT))==2;
         }
        }
       }
       Sleep(20);
      }
      return false;
     };
     ShowWindow(root,SW_SHOW);SetForegroundWindow(root);SetFocus(edit);
     if(!stableFocus()){logState("initial-focus-failed");return 94;}
     logState("initial-focus-stable");
     // A distinct ignored sentinel proves the paste came from the history,
     // not from the fixture that happened to be on the clipboard last.
     bool opened=false;for(int i=0;i<50;++i){if(OpenClipboard(root)){opened=true;break;}Sleep(20);}
     if(!opened)return 95;
     auto write=[](UINT format,const void* bytes,std::size_t n){HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,n);if(!h)return false;auto* p=GlobalLock(h);if(!p){GlobalFree(h);return false;}std::memcpy(p,bytes,n);GlobalUnlock(h);if(!SetClipboardData(format,h)){GlobalFree(h);return false;}return true;};
     wchar_t bufferMode[16]{};
     const auto bufferTest=GetEnvironmentVariableW(L"DASTE_CI_BUFFER_RESTORE",bufferMode,16)>0;
     wchar_t bufferAction[16]{},slotText[8]{};
     GetEnvironmentVariableW(L"DASTE_CI_BUFFER_ACTION",bufferAction,16);
     GetEnvironmentVariableW(L"DASTE_CI_BUFFER_SLOT",slotText,8);
     const bool localGroup=!wcscmp(bufferAction,L"local-group"),localDirect=!wcscmp(bufferAction,L"local-direct");
     const bool localTest=localGroup||localDirect;
     const bool groupTest=!wcscmp(bufferAction,L"group")||localGroup,directTest=!wcscmp(bufferAction,L"direct")||localDirect;
     const bool copyTest=!wcscmp(bufferAction,L"copy")||groupTest,cutTest=!wcscmp(bufferAction,L"cut");
     const unsigned slot=slotText[0]?static_cast<unsigned>(slotText[0]-L'0'):0;
     if(slot>=5)return 108;
     const wchar_t sentinel[]=L"Daste CI sentinel - must not be pasted";
     const char marker[]="Ignore";
     const unsigned char customBytes[]={0,0xFE,0x53,0};
     const auto customFormat=RegisterClipboardFormatW(L"Daste.CI.RestoreOriginal");
     const bool ok=EmptyClipboard()&&write(CF_UNICODETEXT,sentinel,sizeof(sentinel))&&write(RegisterClipboardFormatW(L"Clipboard Viewer Ignore"),marker,sizeof(marker))&&(!bufferTest||write(customFormat,customBytes,sizeof(customBytes)));
     CloseClipboard();if(!ok)return 96;
     const auto beforeBuffer=GetClipboardSequenceNumber();
     if(copyTest||cutTest){SetWindowTextW(edit,expected);SendMessageW(edit,EM_SETSEL,0,-1);}
     // For upstream parity, the focused target itself dispatches the pinned
     // Ditto WM_PASTE_CLIP. No controller-process launch or ready-file polling
     // between focus verification and dispatch. Never resend a paste.
     wchar_t upstreamWindow[32]{},upstreamPid[32]{},upstreamClip[32]{};
     const auto upstreamLength=GetEnvironmentVariableW(L"DASTE_CI_DITTO_HWND",upstreamWindow,32);
     if(upstreamLength){
      std::ofstream trace(std::filesystem::path(std::wstring(resultPath)+L".trace"),std::ios::binary);
      auto logFocus=[&](const char* stage){DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);trace<<stage<<" foreground_pid="<<pid<<" target_pid="<<GetCurrentProcessId()<<" edit_focus="<<(GetFocus()==edit)<<" sequence="<<GetClipboardSequenceNumber()<<"\n";trace.flush();};
      logFocus("before-upstream");
      if(upstreamLength>=32||!GetEnvironmentVariableW(L"DASTE_CI_DITTO_PID",upstreamPid,32)||!GetEnvironmentVariableW(L"DASTE_CI_DITTO_CLIP",upstreamClip,32))return 101;
      auto number=[](const wchar_t* v)->unsigned long long{wchar_t* end=nullptr;auto n=std::wcstoull(v,&end,10);return end&&end!=v&&!*end?n:0;};
      auto hwndValue=number(upstreamWindow),pidValue=number(upstreamPid),clipValue=number(upstreamClip);
      HWND upstream=reinterpret_cast<HWND>(static_cast<UINT_PTR>(hwndValue));
      DWORD actualPid=0;GetWindowThreadProcessId(upstream,&actualPid);
      if(!IsWindow(upstream)||!actualPid||actualPid!=pidValue||!clipValue||clipValue>0x7fffffffULL)return 102;
      HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,actualPid);
      if(!process)return 103;
      wchar_t image[32768]{};DWORD size=32768;const bool named=QueryFullProcessImageNameW(process,0,image,&size)!=FALSE;CloseHandle(process);
      DWORD targetSession=0,upstreamSession=0;
      if(!named||_wcsicmp(std::filesystem::path(image).filename().c_str(),L"Ditto.exe")||
         !ProcessIdToSessionId(GetCurrentProcessId(),&targetSession)||!ProcessIdToSessionId(actualPid,&upstreamSession)||targetSession!=upstreamSession)return 104;
      // The test target may be briefly displaced by the hosted runner's
      // console. Establish a stable foreground interval before the one
      // actual paste. Only click inside the fixture's own edit control.
      SetWindowPos(root,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);
      auto focused=[&]{return GetForegroundWindow()==root&&GetFocus()==edit;};
      ULONGLONG stableSince=0,focusDeadline=GetTickCount64()+4000;
      bool clicked=false;
      while(GetTickCount64()<focusDeadline){
       pump();
       if(focused()){
        if(!stableSince)stableSince=GetTickCount64();
        if(GetTickCount64()-stableSince>=200)break;
       }else{
        stableSince=0;SetForegroundWindow(root);SetFocus(edit);
        if(!focused()&&!clicked){
         POINT point{30,20};ClientToScreen(edit,&point);
         if(WindowFromPoint(point)==edit){
          SetCursorPos(point.x,point.y);INPUT click[2]{};for(auto& item:click)item.type=INPUT_MOUSE;
          click[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;click[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;
          clicked=SendInput(2,click,sizeof(INPUT))==2;
         }
        }
       }
       Sleep(20);
      }
      logFocus("dispatch");
      if(!stableSince||GetTickCount64()-stableSince<200||!focused())return 105;
      DWORD_PTR response=0;
      // Ditto Misc.h WM_PASTE_CLIP = WM_USER+233, same as /paste forwarding.
      const auto sent=SendMessageTimeoutW(upstream,WM_USER+233,static_cast<WPARAM>(clipValue),0,SMTO_ABORTIFHUNG,5000,&response);
      trace<<"message_sent="<<bool(sent)<<" response="<<response<<" error="<<(sent?0:GetLastError())<<"\n";logFocus("after-dispatch");
      if(!sent||!response)return 106;
     }
     {std::ofstream file(std::filesystem::path(ready),std::ios::binary);file<<"ready";if(!file)return 97;}
     if(GetEnvironmentVariableW(L"DASTE_CI_PASTE_HOTKEY",hotkey,16)&&wcscmp(hotkey,L"1")==0){
      // Clipboard publication and console activity may have displaced the
      // target. Validate focus immediately before the only hotkey injection.
      if(!stableFocus()){logState("pre-hotkey-focus-failed");return 94;}
      if(copyTest||cutTest)SendMessageW(edit,EM_SETSEL,0,-1);
      if(localTest){
       wchar_t pidText[32]{};if(!GetEnvironmentVariableW(L"DASTE_CI_NATIVE_PID",pidText,32))return 110;
       const auto pid=static_cast<DWORD>(std::wcstoul(pidText,nullptr,10));if(!pid||pid==GetCurrentProcessId())return 110;
       auto chord=[](WORD key){INPUT keys[6]{};const WORD vks[]={VK_CONTROL,VK_MENU,key,key,VK_MENU,VK_CONTROL};for(unsigned i=0;i<6;++i){keys[i].type=INPUT_KEYBOARD;keys[i].ki.wVk=vks[i];if(i>=3)keys[i].ki.dwFlags=KEYEVENTF_KEYUP;}return SendInput(6,keys,sizeof(INPUT))==6;};
       // The same chord must not operate on the external edit until the
       // history panel is activated. Check the unchanged sentinel.
       if(!chord(groupTest?VK_F11:VK_F10))return 111;
       const auto quiet=GetTickCount64()+500;while(GetTickCount64()<quiet){pump();Sleep(20);}
       if(GetClipboardSequenceNumber()!=beforeBuffer||GetForegroundWindow()!=root||GetFocus()!=edit||GetWindowTextLengthW(edit)!=(groupTest?static_cast<int>(wcslen(expected)):0))return 112;
       // Wait for the old panel to park on foreground loss before opening
       // it with the real global activation chord (no direct command).
       auto panelFor=[&](){struct Search{DWORD pid;HWND hwnd;};Search search{pid,nullptr};EnumWindows(+[](HWND h,LPARAM l)->BOOL{auto& s=*reinterpret_cast<Search*>(l);DWORD p=0;GetWindowThreadProcessId(h,&p);wchar_t cls[128]{};GetClassNameW(h,cls,128);if(p==s.pid&&!wcscmp(cls,L"DasteEmbeddedHistory")){s.hwnd=h;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&search));return search.hwnd;};
       auto panel=panelFor();const auto hidden=GetTickCount64()+4000;
       while(panel&&IsWindowVisible(panel)&&GetTickCount64()<hidden){pump();Sleep(20);panel=panelFor();}
       if(panel&&IsWindowVisible(panel))return 113;
       if(!stableFocus())return 94;
       if(groupTest)SendMessageW(edit,EM_SETSEL,0,-1);
       SetWindowPos(root,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
       if(!chord(VK_F14))return 114;
       const auto openDeadline=GetTickCount64()+10000;bool bound=false;
       while(GetTickCount64()<openDeadline){
        pump();panel=panelFor();DWORD fg=0;GetWindowThreadProcessId(GetForegroundWindow(),&fg);
        if(panel&&IsWindowVisible(panel)&&fg==pid&&GetPropW(panel,L"Daste.RenderRows")&&GetPropW(panel,L"Daste.BoundRoot")==root&&GetPropW(panel,L"Daste.BoundFocus")==edit){bound=true;break;}Sleep(20);
       }
       if(!bound){logState("local-panel-bind-failed");return 115;}
       logState("local-panel-bound");
      }
      logState("hotkey-dispatch");
      INPUT keys[6]{};const WORD key=groupTest?VK_F11:directTest?VK_F10:copyTest?static_cast<WORD>(VK_F1+slot):cutTest?static_cast<WORD>(VK_F15+slot):bufferTest?static_cast<WORD>(slot?VK_F19+slot:VK_F9):VK_F8;const WORD vks[]={VK_CONTROL,VK_MENU,key,key,VK_MENU,VK_CONTROL};
      for(unsigned i=0;i<6;++i){keys[i].type=INPUT_KEYBOARD;keys[i].ki.wVk=vks[i];if(i>=3)keys[i].ki.dwFlags=KEYEVENTF_KEYUP;}
      const auto sent=SendInput(6,keys,sizeof(INPUT));focusTrace<<"input_count="<<sent<<"\n";logState("hotkey-sent");if(sent!=6)return 98;
     }
     wchar_t actual[512]{};
     const auto deadline=GetTickCount64()+10000;
     HWND previousFocus=nullptr;DWORD previousSequence=0;int previousLength=-1;
     while(GetTickCount64()<deadline){
      pump();GetWindowTextW(edit,actual,512);
      auto focus=GetForegroundWindow();auto sequence=GetClipboardSequenceNumber();int length=GetWindowTextLengthW(edit);
      if(focus!=previousFocus||sequence!=previousSequence||length!=previousLength){logState("await-target");previousFocus=focus;previousSequence=sequence;previousLength=length;}
      if(cutTest?!actual[0]:actual[0]!=0)break;Sleep(20);
     }
     logState("target-final");
     char utf[2048]{};const auto n=WideCharToMultiByte(CP_UTF8,0,actual,-1,utf,sizeof(utf),nullptr,nullptr);
     {std::ofstream file(std::filesystem::path(resultPath),std::ios::binary);if(n>0)file.write(utf,n-1);if(!file)return 99;}
     const bool match=cutTest?!actual[0]:wcscmp(actual,expected)==0;
     focusTrace<<"actual_utf8="<<utf<<" match="<<match<<"\n";focusTrace.flush();
     if(match&&groupTest){
      bool copied=false;const auto end=GetTickCount64()+5000;
      while(GetTickCount64()<end){
       pump();if(OpenClipboard(root)){
        if(GetClipboardSequenceNumber()!=beforeBuffer&&!IsClipboardFormatAvailable(RegisterClipboardFormatW(L"Clipboard Viewer Ignore"))){
         auto h=GetClipboardData(CF_UNICODETEXT);auto p=h?static_cast<const wchar_t*>(GlobalLock(h)):nullptr;
         const auto bytes=(wcslen(expected)+1)*sizeof(wchar_t);copied=p&&GlobalSize(h)>=bytes&&std::memcmp(p,expected,bytes)==0;if(p)GlobalUnlock(h);
        }CloseClipboard();
       }if(copied)break;Sleep(50);
      }
      if(!copied)return 109;
      // Keep the real producer alive long enough for the worker to commit.
      const auto settle=GetTickCount64()+1000;while(GetTickCount64()<settle){pump();Sleep(20);}
     }
     if(match&&bufferTest){
      auto matches=[&](UINT format,const void* value,std::size_t bytes){auto h=GetClipboardData(format);if(!h||GlobalSize(h)<bytes)return false;auto p=GlobalLock(h);if(!p)return false;const bool same=std::memcmp(p,value,bytes)==0;GlobalUnlock(h);return same;};
      bool restored=false,textRestored=false,markerRestored=false,customRestored=false;const auto end=GetTickCount64()+5000;
      while(GetTickCount64()<end){
       pump();
       // The source edit already contains the expected text for copy.
       // Do not lock its clipboard while Daste is trying to snapshot it.
       DWORD observedOwner=0;
       GetWindowThreadProcessId(GetClipboardOwner(),&observedOwner);
       if(GetClipboardSequenceNumber()!=beforeBuffer&&observedOwner&&observedOwner!=GetCurrentProcessId()&&OpenClipboard(root)){
        textRestored=matches(CF_UNICODETEXT,sentinel,sizeof(sentinel));
        markerRestored=matches(RegisterClipboardFormatW(L"Clipboard Viewer Ignore"),marker,sizeof(marker));
        customRestored=matches(customFormat,customBytes,sizeof(customBytes));
        DWORD ownerPid=0;GetWindowThreadProcessId(GetClipboardOwner(),&ownerPid);
        restored=textRestored&&markerRestored&&customRestored&&GetClipboardSequenceNumber()!=beforeBuffer&&ownerPid&&ownerPid!=GetCurrentProcessId();
        CloseClipboard();
       }
       if(restored)break;Sleep(50);
      }
      std::fprintf(stderr,"Buffer restore: before=%lu text=%d marker=%d custom=%d sequence=%lu\n",static_cast<unsigned long>(beforeBuffer),textRestored,markerRestored,customRestored,static_cast<unsigned long>(GetClipboardSequenceNumber()));
      std::ofstream evidence(std::filesystem::path(std::wstring(resultPath)+L".restore"),std::ios::binary);
      evidence<<(restored?"original text + ignore marker + custom bytes restored":"restore failed");
      std::ofstream detail(std::filesystem::path(std::wstring(resultPath)+L".restore-detail"),std::ios::binary);
      detail<<"text="<<textRestored<<" marker="<<markerRestored<<" custom="<<customRestored<<" sequence="<<GetClipboardSequenceNumber()<<"\n";
      if(!restored){DestroyWindow(root);return 107;}
     }
     DestroyWindow(root);return match?0:100;
    }
    // Hosted-only metadata check. Never request Unicode or a clipboard body.
    if(argc==2&&std::strcmp(argv[1],"--ci-mcp-copy-veto")==0){
     wchar_t ci[32]{};
     if(!GetEnvironmentVariableW(L"GITHUB_ACTIONS",ci,32)||wcscmp(ci,L"true")||
        !GetEnvironmentVariableW(L"RUNNER_ENVIRONMENT",ci,32)||wcscmp(ci,L"github-hosted")||
        !GetEnvironmentVariableW(L"DASTE_CI_BINARY_PARITY",ci,32)||wcscmp(ci,L"1"))return 90;
     Win32ClipboardCapturePort port;PrivacyOnSettings privacyOn;NativeCaptureAdmission admission(&privacyOn);
     auto observed=port.observe();wchar_t cls[64]{};
     const auto owner=GetClipboardOwner();
     if(!observed.ready()||!observed.token.owner||!owner||!GetClassNameW(owner,cls,64)||
        wcscmp(cls,L"DasteEmbeddedHistory"))return 108;
     const auto s=admission.source(observed.token);
     return s.privacyExcluded&&s.id.empty()&&!admission.syncAllowed(observed.token)&&
            port.validate(observed.token)==ClipboardCaptureStatus::observed?0:109;
    }
    // External source process, owned HWND and normal Win32 clipboard data.
    // Only the disposable CI parent invokes this mode.
    if(argc==2&&std::strncmp(argv[1],"--ci-copy-",10)==0){
     wchar_t ci[16]{};if(!GetEnvironmentVariableW(L"GITHUB_ACTIONS",ci,16)||wcscmp(ci,L"true"))return 90;
     const bool privateCopy=std::strcmp(argv[1],"--ci-copy-private")==0;
     const bool pausedCopy=std::strcmp(argv[1],"--ci-copy-paused")==0;
     const bool lockedCopy=std::strcmp(argv[1],"--ci-copy-locked")==0;
     const bool includeCopy=std::strcmp(argv[1],"--ci-copy-include")==0;
     const bool excludeCopy=std::strcmp(argv[1],"--ci-copy-exclude")==0;
     const bool cloudCopy=std::strcmp(argv[1],"--ci-copy-cloud")==0;
     const bool parityCopy=std::strcmp(argv[1],"--ci-copy-parity")==0;
     const bool delayedCopy=std::strcmp(argv[1],"--ci-copy-delayed")==0;
     const bool burstCopy=std::strcmp(argv[1],"--ci-copy-burst")==0;
     const bool alternateIcon=std::strcmp(argv[1],"--ci-copy-alternate-icon")==0;
     const bool fallbackIcon=std::strcmp(argv[1],"--ci-copy-fallback-icon")==0;
     const bool postExplorer=std::strcmp(argv[1],"--ci-copy-post-explorer")==0;
     const bool mcpImage=std::strcmp(argv[1],"--ci-copy-mcp-image")==0;
     const bool mcpText=std::strcmp(argv[1],"--ci-copy-mcp-text")==0;
     const bool traySave=std::strcmp(argv[1],"--ci-copy-tray-save")==0;
     const bool reopenCopy=std::strcmp(argv[1],"--ci-copy-reopen")==0;
     WNDCLASSW cls{};cls.lpfnWndProc=+[](HWND hwnd,UINT message,WPARAM wp,LPARAM lp)->LRESULT{
      if(message==WM_RENDERFORMAT&&wp==CF_UNICODETEXT){const bool slow=GetPropW(hwnd,L"Daste.CI.Reopen")!=nullptr;if(slow)Sleep(80);const wchar_t* text=slow?L"Reopen fixture":GetPropW(hwnd,L"Daste.CI.Burst")?L"Daste burst 02":L"Delayed Unicode fixture";const auto size=(wcslen(text)+1)*sizeof(wchar_t);auto h=GlobalAlloc(GMEM_MOVEABLE,size);if(h){auto* ptr=GlobalLock(h);if(ptr){std::memcpy(ptr,text,size);GlobalUnlock(h);if(SetClipboardData(CF_UNICODETEXT,h))return 0;}GlobalFree(h);}return 0;}
      return DefWindowProcW(hwnd,message,wp,lp);
     };cls.hInstance=GetModuleHandleW(nullptr);cls.hIcon=fallbackIcon?nullptr:LoadIconW(nullptr,alternateIcon?IDI_WARNING:IDI_APPLICATION);cls.lpszClassName=L"Daste.CI.ClipboardOwner";
     if(!RegisterClassW(&cls))return 94;
     HWND owner=CreateWindowExW(0,cls.lpszClassName,L"External clipboard fixture",WS_POPUP,0,0,1,1,nullptr,nullptr,cls.hInstance,nullptr);
     if(!owner)return 91;
     if(!fallbackIcon){SendMessageW(owner,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(cls.hIcon));
     if(!GetClassLongPtrW(owner,GCLP_HICON)||dk::renderOwnedIcon(CopyIcon(cls.hIcon)).size()!=dk::ownerIconBytes)return 95;}
     bool opened=false;for(int i=0;i<50;++i){if(OpenClipboard(owner)){opened=true;break;}Sleep(20);}if(!opened)return 92;
     auto write=[](UINT format,const void* p,std::size_t n){auto h=GlobalAlloc(GMEM_MOVEABLE,n);if(!h)return false;auto* dst=GlobalLock(h);if(!dst){GlobalFree(h);return false;}std::memcpy(dst,p,n);GlobalUnlock(h);if(!SetClipboardData(format,h)){GlobalFree(h);return false;}return true;};
     if(burstCopy){
      if(!SetPropW(owner,L"Daste.CI.Burst",reinterpret_cast<HANDLE>(1)))return 96;
      for(unsigned i=1;i<=3;++i){
       if(i!=1){bool acquired=false;for(int j=0;j<50;++j){if(OpenClipboard(owner)){acquired=true;break;}Sleep(10);}if(!acquired)return 92;}
       const wchar_t* text=i==1?L"Daste burst 01":i==2?L"Daste burst 02":L"Daste burst 03";
       const char* ansi=i==1?"Daste burst 01":i==2?"Daste burst 02":"Daste burst 03";
       const LCID locale=0x0409;const std::uint8_t raw[]={0,255,42,static_cast<std::uint8_t>(i)};
       bool ok=EmptyClipboard();
       if(i==2){SetClipboardData(CF_UNICODETEXT,nullptr);ok=ok&&IsClipboardFormatAvailable(CF_UNICODETEXT);}
       else ok=ok&&write(CF_UNICODETEXT,text,(wcslen(text)+1)*sizeof(wchar_t));
       ok=ok&&write(CF_TEXT,ansi,std::strlen(ansi)+1)&&write(CF_OEMTEXT,ansi,std::strlen(ansi)+1)&&write(CF_LOCALE,&locale,sizeof(locale))&&write(RegisterClipboardFormatW(L"Daste.CI.External"),raw,sizeof(raw));
       CloseClipboard();if(!ok)return 93;
       const auto until=GetTickCount64()+(i==3?1800:250);
       while(GetTickCount64()<until){MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}Sleep(5);}
      }
      RemovePropW(owner,L"Daste.CI.Burst");DestroyWindow(owner);return 0;
     }
     if(reopenCopy){
      // Slow delayed text: a reader that opens the clipboard at once keeps it
      // open for the whole 80 ms render. A second thread of this program
      // opens the clipboard again 20 ms after the copy, with no retry.
      if(!SetPropW(owner,L"Daste.CI.Reopen",reinterpret_cast<HANDLE>(1)))return 96;
      const std::uint8_t raw[]{0,255,42,5};
      bool ok=EmptyClipboard();SetClipboardData(CF_UNICODETEXT,nullptr);ok=ok&&IsClipboardFormatAvailable(CF_UNICODETEXT);
      ok=ok&&write(RegisterClipboardFormatW(L"Daste.CI.External"),raw,sizeof(raw));
      CloseClipboard();if(!ok)return 93;
      std::atomic_int again{0};
      std::thread second([&]{Sleep(20);if(OpenClipboard(nullptr)){CloseClipboard();again.store(1);}else again.store(2);});
      const auto until=GetTickCount64()+1800;
      while(GetTickCount64()<until){MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}Sleep(5);}
      second.join();RemovePropW(owner,L"Daste.CI.Reopen");DestroyWindow(owner);
      return again.load()==1?0:97;
     }
     const wchar_t* value=mcpText?L"Daste MCP selected sample":traySave?L"CI tray manual save":postExplorer?L"Explorer restart copy fixture":fallbackIcon?L"Executable fallback icon fixture":alternateIcon?L"Alternate owner icon fixture":privateCopy?L"Private fixture":pausedCopy?L"Paused fixture":lockedCopy?L"Temporarily locked fixture":includeCopy?L"Allowed history fixture":excludeCopy?L"Excluded history fixture":cloudCopy?L"Local-only cloud veto fixture":parityCopy?L"Daste parity 180":L"External clipboard fixture";
     const std::uint8_t raw[]{0,255,42,5};
     bool ok=EmptyClipboard();
     if(mcpImage){
      // Valid 2x1 PNG: red, then transparent RGB; private synthetic tEXt chunk.
      const std::uint8_t image[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,2,0,0,0,1,8,6,0,0,0,244,34,127,138,0,0,0,20,116,69,88,116,67,111,109,109,101,110,116,0,68,79,45,78,79,84,45,83,72,65,82,69,83,33,253,123,0,0,0,17,73,68,65,84,120,156,99,248,207,192,240,159,65,240,63,3,0,15,45,3,15,9,231,16,170,0,0,0,0,73,69,78,68,174,66,96,130};
      ok=ok&&write(RegisterClipboardFormatW(L"PNG"),image,sizeof(image));
     }else if(delayedCopy){SetLastError(ERROR_SUCCESS);SetClipboardData(CF_UNICODETEXT,nullptr);ok=ok&&IsClipboardFormatAvailable(CF_UNICODETEXT);}
     else ok=ok&&write(CF_UNICODETEXT,value,(wcslen(value)+1)*sizeof(wchar_t));
     if(!mcpImage&&!mcpText)ok=ok&&write(RegisterClipboardFormatW(L"Daste.CI.External"),raw,sizeof(raw));
     if(privateCopy)ok=ok&&write(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"),raw,sizeof(raw));
     if(includeCopy||excludeCopy){DWORD flag=includeCopy?1:0;ok=ok&&write(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory"),&flag,sizeof(flag));}
     if(cloudCopy){DWORD flag=0;ok=ok&&write(RegisterClipboardFormatW(L"CanUploadToCloudClipboard"),&flag,sizeof(flag));}
     if(parityCopy){
      const char rtf[]="{\\rtf1\\ansi Daste parity 180}";
      const char html[]="Version:1.0\r\n<!--StartFragment--><b>Daste parity 180</b><!--EndFragment-->";
      std::vector<std::uint8_t> drop(20);drop[0]=20;drop[16]=1;
      for(auto c:std::u16string(u"C:\\DasteParity\\sample.txt")){drop.push_back(static_cast<std::uint8_t>(c));drop.push_back(static_cast<std::uint8_t>(c>>8));}drop.insert(drop.end(),{0,0,0,0});
      BITMAPINFOHEADER header{};header.biSize=sizeof(header);header.biWidth=1;header.biHeight=1;header.biPlanes=1;header.biBitCount=32;header.biSizeImage=4;
      std::vector<std::uint8_t> dib(sizeof(header)+4);std::memcpy(dib.data(),&header,sizeof(header));dib[sizeof(header)]=64;dib[sizeof(header)+1]=128;dib[sizeof(header)+2]=192;dib[sizeof(header)+3]=255;
      const char ansi[]="Daste parity 180";
      const LCID locale=0x0409;
      const char sylk[]="ID;P\nC;X1;Y1;K42\nE\n";
      const unsigned char png[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,31,21,196,137,0,0,0,13,73,68,65,84,8,215,99,248,207,192,240,31,0,5,0,1,255,137,153,61,29,0,0,0,0,73,69,78,68,174,66,96,130};
      ok=ok&&write(CF_TEXT,ansi,sizeof(ansi))&&write(CF_OEMTEXT,ansi,sizeof(ansi))&&write(CF_LOCALE,&locale,sizeof(locale))&&write(CF_SYLK,sylk,sizeof(sylk))&&write(RegisterClipboardFormatW(L"PNG"),png,sizeof(png));
      ok=ok&&write(RegisterClipboardFormatW(L"Rich Text Format"),rtf,sizeof(rtf))&&write(RegisterClipboardFormatW(L"HTML Format"),html,sizeof(html))&&write(CF_HDROP,drop.data(),drop.size())&&write(CF_DIB,dib.data(),dib.size());
     }
     CloseClipboard();if(!ok)return 93;
     if(lockedCopy&&OpenClipboard(owner)){Sleep(150);CloseClipboard();}
     const auto until=GetTickCount64()+(traySave?20000:1800);
     while(GetTickCount64()<until){MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}Sleep(20);}
     DestroyWindow(owner);return 0;
    }
    // Compiles and links without a vendor/MFC host; invalid native targets
    // fail closed and cannot dispatch paste. Full focus/paste behavior is
    // still exercised by the existing integrated cross-process UI gates.
    dk::win32::PasteTarget unbound;
    dk::IPasteTargetPort& target=unbound;
    assert(!target.validTarget()&&!target.focusedTarget()&&!target.restoreFocus());
    assert(!target.activateBoundTarget()&&!target.sendBoundPaste(0));

    const HRESULT initialized = ::OleInitialize(nullptr);
    assert(SUCCEEDED(initialized));
    Object object;
    Port port;
    current = &object;
    Win32ClipboardPayloadReader reader(openMock);
    const auto good = ClipboardCaptureCoordinator::capture(port, reader);
    assert(good.captured() && good.payload.valid() && good.payload.formatCount() == 2);
    assert(good.payload.find(ClipboardFormatId::unicodeText)->bytes == (std::vector<std::uint8_t>{65,0,0,0}));
    assert(good.payload.find(ClipboardFormatId::png)->bytes == (std::vector<std::uint8_t>{1,2,3,4,5}));
    assert(object.reads == 2 && object.refs == 1);

    object.failPng = true;
    auto result = ClipboardCaptureCoordinator::capture(port, reader);
    assert(result.outcome == ClipboardCaptureOutcome::permissionDenied && result.payload.empty());
    object.failPng = false;

    object.mutate = &port;
    result = ClipboardCaptureCoordinator::capture(port, reader);
    assert(result.outcome == ClipboardCaptureOutcome::stale && result.payload.empty());
    object.mutate = nullptr;
    std::atomic_bool cancelled{false};
    object.cancel = &cancelled;
    result = ClipboardCaptureCoordinator::capture(port, reader, &cancelled);
    assert(result.outcome == ClipboardCaptureOutcome::cancelled && result.payload.empty());
    object.cancel = nullptr;

    object.entries.resize(1);
    result = ClipboardCaptureCoordinator::capture(port, reader);
    assert(result.outcome == ClipboardCaptureOutcome::unsupported && result.payload.empty());

    object.entries={{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL},
                    {object.storage,nullptr,DVASPECT_CONTENT,-1,TYMED_ISTORAGE}};
    Win32LocalNamedClipboardReader partialReader(openMock,true),snapshotReader(openMock,false,true);
    auto mixed=ClipboardCaptureCoordinator::capture(port,partialReader);
    assert(mixed.captured()&&!mixed.partial&&!mixed.localOnly&&!mixed.namedSyncEligible&&mixed.named.size()==2);
    assert(mixed.payload.contains(ClipboardFormatId::unicodeText));
    assert(mixed.named[1].name=="Daste.Media.V1/Storage/Daste.CI.StructuredStorage"&&validCompoundDocumentBytes(mixed.named[1].bytes));
    auto snappedStorage=ClipboardCaptureCoordinator::capture(port,snapshotReader);
    assert(snappedStorage.captured()&&snappedStorage.named.size()==2);
    {
     Win32ClipboardPayloadWriter storageWriter(setMock);
     assert(storageWriter.writeLocalNamed(mixed.named).written()&&writtenObject);
     FORMATETC stgReq{object.storage,nullptr,DVASPECT_CONTENT,-1,TYMED_ISTORAGE};
     assert(writtenObject->QueryGetData(&stgReq)==S_OK);
     STGMEDIUM stgMed{};
     assert(writtenObject->GetData(&stgReq,&stgMed)==S_OK&&stgMed.tymed==TYMED_ISTORAGE&&stgMed.pstg);
     IStream* stgStream=nullptr;
     assert(SUCCEEDED(stgMed.pstg->OpenStream(L"Payload",nullptr,STGM_READ|STGM_SHARE_EXCLUSIVE,0,&stgStream)));
     unsigned char stgPayload[4]{};ULONG stgRead=0;
     assert(SUCCEEDED(stgStream->Read(stgPayload,4,&stgRead))&&stgRead==4&&stgPayload[0]==0x44&&stgPayload[1]==0&&stgPayload[2]==0xA5&&stgPayload[3]==0xFF);
     stgStream->Release();ReleaseStgMedium(&stgMed);
     ILockBytes* destLb=nullptr;IStorage* destStg=nullptr;
     assert(SUCCEEDED(CreateILockBytesOnHGlobal(nullptr,TRUE,&destLb))&&destLb);
     assert(SUCCEEDED(StgCreateDocfileOnILockBytes(destLb,STGM_CREATE|STGM_READWRITE|STGM_SHARE_EXCLUSIVE,0,&destStg))&&destStg);
     destLb->Release();
     STGMEDIUM hereMed{};hereMed.tymed=TYMED_ISTORAGE;hereMed.pstg=destStg;
     assert(writtenObject->GetDataHere(&stgReq,&hereMed)==S_OK);
     assert(SUCCEEDED(destStg->OpenStream(L"Payload",nullptr,STGM_READ|STGM_SHARE_EXCLUSIVE,0,&stgStream)));
     std::memset(stgPayload,0,sizeof(stgPayload));stgRead=0;
     assert(SUCCEEDED(stgStream->Read(stgPayload,4,&stgRead))&&stgRead==4&&stgPayload[0]==0x44&&stgPayload[2]==0xA5&&stgPayload[3]==0xFF);
     stgStream->Release();destStg->Release();
     writtenObject->Release();writtenObject=nullptr;
    }
    const auto unsupportedFileFmt=static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"Daste.CI.UnsupportedFileMedium"));
    object.entries={{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL},
                    {unsupportedFileFmt,nullptr,DVASPECT_CONTENT,-1,TYMED_FILE}};
    auto partialFile=ClipboardCaptureCoordinator::capture(port,partialReader);
    assert(partialFile.captured()&&partialFile.partial&&partialFile.localOnly&&!partialFile.namedSyncEligible&&partialFile.named.size()==1);
    assert(ClipboardCaptureCoordinator::capture(port,snapshotReader).outcome==ClipboardCaptureOutcome::unsupported);
    current = nullptr;
    result = ClipboardCaptureCoordinator::capture(port, reader);
    assert(result.outcome == ClipboardCaptureOutcome::unavailable && result.payload.empty());
    assert(object.refs == 1);
    // Exercise the independently implemented writer via a retained OLE
    // IDataObject. Do not overwrite the CI desktop clipboard.
    Win32ClipboardPayloadWriter writer(setMock);
    ClipboardPayload empty;assert(!writer.write(empty).written()&&!writtenObject);
    assert(writer.write(good.payload).written()&&writtenObject);
    FORMATETC format{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM medium{};assert(writtenObject->QueryGetData(&format)==S_OK&&writtenObject->GetData(&format,&medium)==S_OK);
    const auto* bytes=static_cast<const std::uint8_t*>(GlobalLock(medium.hGlobal));
    assert(bytes&&bytes[0]==65&&bytes[1]==0&&bytes[2]==0&&bytes[3]==0);
    GlobalUnlock(medium.hGlobal);ReleaseStgMedium(&medium);
    IEnumFORMATETC* enumeration=nullptr;assert(writtenObject->EnumFormatEtc(DATADIR_GET,&enumeration)==S_OK&&enumeration);
    FORMATETC entry{};ULONG fetched=0;assert(enumeration->Next(1,&entry,&fetched)==S_OK&&fetched==1);CoTaskMemFree(entry.ptd);enumeration->Release();
    ClipboardPayload unsupported;assert(unsupported.add(ClipboardFormatId::ansiText,{65,0})==ClipboardPayloadStatus::ok);
    assert(writer.write(unsupported).status==ClipboardWriteStatus::unsupported);
    assert(unsupported.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
    assert(writer.write(unsupported).written()&&writtenObject->QueryGetData(&format)==S_OK);
    FORMATETC ansi{CF_TEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    assert(writtenObject->QueryGetData(&ansi)!=S_OK); // OS synthesizes ANSI
    assert(unsupported.formatCount()==2); // stored bytes unchanged

    // Exact named registered data and predefined HGLOBAL formats, with no
    // dependency on session-specific IDs or the Ditto clipboard writer.
    LocalNamedFormats named{{"CF_UNICODETEXT",{65,0,0,0}},{"CF_OEMTEXT",{65,0}},{"CF_WAVE",{1,2,3,4}},{"Daste.Test.CustomFormat",{0,255,1,2}}};
    assert(writer.writeLocalNamed(named).written());
    FORMATETC custom{static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"Daste.Test.CustomFormat")),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM raw{};assert(writtenObject->GetData(&custom,&raw)==S_OK);
    const auto* exact=static_cast<const std::uint8_t*>(GlobalLock(raw.hGlobal));
    assert(exact&&std::memcmp(exact,named.back().bytes.data(),4)==0);GlobalUnlock(raw.hGlobal);ReleaseStgMedium(&raw);
    Win32LocalNamedClipboardReader localReader([](IDataObject** out)->HRESULT{if(!out)return E_POINTER;*out=writtenObject;if(!*out)return E_FAIL;(*out)->AddRef();return S_OK;});
    auto namedRead=ClipboardCaptureCoordinator::capture(port,localReader);
    assert(namedRead.captured()&&namedRead.named.size()==named.size()&&namedRead.named.back().name==named.back().name&&namedRead.named.back().bytes==named.back().bytes);
    // Compare the pinned Ditto default format list and standard name
    // resolver; registered names must round-trip independently of IDs.
    for(const auto& entry:std::vector<std::pair<std::string,CLIPFORMAT>>{
     {"CF_TEXT",CF_TEXT},{"CF_UNICODETEXT",CF_UNICODETEXT},{"CF_HDROP",CF_HDROP},{"CF_DIB",CF_DIB},
     {"Rich Text Format",static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"Rich Text Format"))},
     {"HTML Format",static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"HTML Format"))},{"PNG",static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"PNG"))},
     {"CF_SYLK",CF_SYLK},{"CF_DIF",CF_DIF},{"CF_TIFF",CF_TIFF},{"CF_OEMTEXT",CF_OEMTEXT},{"CF_PENDATA",CF_PENDATA},
     {"CF_RIFF",CF_RIFF},{"CF_WAVE",CF_WAVE},{"CF_LOCALE",CF_LOCALE},{"CF_DSPTEXT",CF_DSPTEXT},{"CF_DIBV5",CF_DIBV5}}){
      assert(entry.second&&localNamedWriteFormat(entry.first)==entry.second&&localClipboardName(entry.second)==entry.first);
    }
    LocalNamedFormats localeText{{"CF_UNICODETEXT",{65,0,0,0}},{"CF_TEXT",{65,0}},{"CF_LOCALE",{9,4,0,0}}};
    assert(writer.writeLocalNamed(localeText).written());
    auto localeRead=ClipboardCaptureCoordinator::capture(port,localReader);
    assert(localeRead.captured()&&localeRead.namedSyncEligible&&localeRead.named.size()==3&&localeRead.payload.find(ClipboardFormatId::ansiText)->codePage==1252);
    assert(virtualIndex(virtualContentName(255))==255&&!virtualIndex(virtualContentName(256)));
    assert(localNamedWriteFormat("CF_Daste.Test.Registered")==RegisterClipboardFormatW(L"CF_Daste.Test.Registered"));
    LocalNamedFormats customStream{{"Daste.Test.Stream",{1,2,3,4}}};
    assert(writer.writeLocalNamed(customStream).written());
    FORMATETC cs{static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"Daste.Test.Stream")),nullptr,DVASPECT_CONTENT,-1,TYMED_ISTREAM};STGMEDIUM sm{};
    assert(writtenObject->GetData(&cs,&sm)==S_OK&&sm.tymed==TYMED_ISTREAM);
    std::uint8_t streamBytes[4]{};ULONG streamRead=0;assert(sm.pstm->Read(streamBytes,4,&streamRead)==S_OK&&streamRead==4&&streamBytes[3]==4);ReleaseStgMedium(&sm);
    // Typed GDI data: pixels and not a process-local HBITMAP are stored.
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=2;info.bmiHeader.biHeight=-2;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;auto bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);assert(bitmap&&pixels);
    std::memset(pixels,0x4d,16);STGMEDIUM bm{};bm.tymed=TYMED_GDI;bm.hBitmap=bitmap;
    std::vector<std::uint8_t> packed;assert(captureGdiBytes(CF_BITMAP,bm,1024,packed));DeleteObject(bitmap);
    assert(writer.writeLocalNamed({{gdiStoredName(CF_BITMAP),packed}}).written());
    FORMATETC bf{CF_BITMAP,nullptr,DVASPECT_CONTENT,-1,TYMED_GDI};STGMEDIUM restored{};
    assert(writtenObject->GetData(&bf,&restored)==S_OK&&restored.tymed==TYMED_GDI&&restored.hBitmap);ReleaseStgMedium(&restored);
    auto capturedBitmap=ClipboardCaptureCoordinator::capture(port,localReader);
    assert(capturedBitmap.captured()&&capturedBitmap.named.front().name==gdiStoredName(CF_BITMAP));
    // Palette, WMF and EMF use typed media rather than global-memory handles.
    struct PaletteFixture{WORD version,count;PALETTEENTRY colors[2];} paletteFixture{0x300,2,{{10,20,30,0},{40,50,60,0}}};
    HPALETTE palette=CreatePalette(reinterpret_cast<LOGPALETTE*>(&paletteFixture));assert(palette);
    STGMEDIUM paletteMedium{};paletteMedium.tymed=TYMED_GDI;paletteMedium.hBitmap=reinterpret_cast<HBITMAP>(palette);
    std::vector<std::uint8_t> paletteBytes;assert(captureGdiBytes(CF_PALETTE,paletteMedium,1024,paletteBytes));DeleteObject(palette);
    STGMEDIUM paletteRestored{};assert(restoreGdiBytes(CF_PALETTE,paletteBytes,paletteRestored));
    PALETTEENTRY entries[2]{};assert(GetPaletteEntries(reinterpret_cast<HPALETTE>(paletteRestored.hBitmap),0,2,entries)==2&&entries[1].peBlue==60);ReleaseStgMedium(&paletteRestored);
    HDC emfDc=CreateEnhMetaFileW(nullptr,nullptr,nullptr,nullptr);assert(emfDc);MoveToEx(emfDc,0,0,nullptr);LineTo(emfDc,10,10);
    HENHMETAFILE emf=CloseEnhMetaFile(emfDc);assert(emf);
    STGMEDIUM emfMedium{};emfMedium.tymed=TYMED_ENHMF;emfMedium.hEnhMetaFile=emf;
    std::vector<std::uint8_t> emfBytes;assert(captureGdiBytes(CF_ENHMETAFILE,emfMedium,localNamedByteLimit,emfBytes));DeleteEnhMetaFile(emf);
    auto picture=metafileThumbnail(emfBytes.data(),emfBytes.size(),512,nullptr);
    assert(picture.width&&picture.height&&picture.width<=512&&picture.height<=512);
    assert(std::any_of(picture.bgra.begin(),picture.bgra.end(),[](auto b){return b!=255;}));
    assert(!metafileThumbnail(emfBytes.data(),emfBytes.size()-1,512,nullptr).width);
    std::atomic_bool cancelImage{true};
    assert(!metafileThumbnail(emfBytes.data(),emfBytes.size(),512,&cancelImage).width);
    assert(!localNamedWriteFormat("DataObject")&&!localNamedWriteFormat("Ole Private Data"));
    {
     NativeHistoryStore toolsDb(":memory:");
     auto id=toolsDb.saveLocal({{},"win32:fixture.exe",1,{{"CF_UNICODETEXT",{65,0,0,0}}}}).id;
     assert(id>0);
     assert(tools::exportCopy(toolsDb,id,tools::Action::text,true).bytes==std::vector<std::uint8_t>{65});
     assert(tools::exportCopy(toolsDb,id,tools::Action::compare,false).bytes==(std::vector<std::uint8_t>{255,254,65,0}));
     assert(tools::exportCopy(toolsDb,id,tools::Action::rtf,true).bytes.empty());
     assert(!tools::localFile(L"relative.exe",false)&&!tools::localFile(L"editor.cmd",false));
    }
    STGMEDIUM emfRestored{};assert(restoreGdiBytes(CF_ENHMETAFILE,emfBytes,emfRestored));assert(GetEnhMetaFileBits(emfRestored.hEnhMetaFile,0,nullptr)==emfBytes.size());ReleaseStgMedium(&emfRestored);
    HDC wmfDc=CreateMetaFileW(nullptr);assert(wmfDc);MoveToEx(wmfDc,0,0,nullptr);LineTo(wmfDc,10,10);
    HMETAFILE wmf=CloseMetaFile(wmfDc);assert(wmf);
    HGLOBAL wmfGlobal=GlobalAlloc(GMEM_MOVEABLE,sizeof(METAFILEPICT));assert(wmfGlobal);auto* pict=static_cast<METAFILEPICT*>(GlobalLock(wmfGlobal));assert(pict);*pict={MM_TEXT,10,10,wmf};GlobalUnlock(wmfGlobal);
    STGMEDIUM wmfMedium{};wmfMedium.tymed=TYMED_MFPICT;wmfMedium.hMetaFilePict=wmfGlobal;
    std::vector<std::uint8_t> wmfBytes;assert(captureGdiBytes(CF_METAFILEPICT,wmfMedium,localNamedByteLimit,wmfBytes));ReleaseStgMedium(&wmfMedium);
    STGMEDIUM wmfRestored{};assert(restoreGdiBytes(CF_METAFILEPICT,wmfBytes,wmfRestored));ReleaseStgMedium(&wmfRestored);
    FILEGROUPDESCRIPTORW group{};group.cItems=1;group.fgd[0].dwFlags=FD_FILESIZE;group.fgd[0].nFileSizeLow=3;wcscpy_s(group.fgd[0].cFileName,L"sample.txt");
    const auto* gp=reinterpret_cast<const std::uint8_t*>(&group);
    LocalNamedFormats virtualFiles{{std::string(virtualDescriptorW),{gp,gp+sizeof(group)}},{virtualContentName(0),{1,10,20,30}}};
    assert(writer.writeLocalNamed(virtualFiles).written());
    FORMATETC vf{virtualContent(),nullptr,DVASPECT_CONTENT,0,TYMED_ISTREAM};STGMEDIUM stream{};
    assert(writtenObject->GetData(&vf,&stream)==S_OK&&stream.tymed==TYMED_ISTREAM);
    std::uint8_t data[3]{};ULONG count=0;assert(stream.pstm->Read(data,3,&count)==S_OK&&count==3&&data[2]==30);ReleaseStgMedium(&stream);
    auto copiedFiles=ClipboardCaptureCoordinator::capture(port,localReader);
    assert(copiedFiles.captured()&&copiedFiles.named.size()==2&&copiedFiles.named.back().bytes==virtualFiles.back().bytes);
    // Pinned Ditto embedded file fixture: "abc" has this MD5.
    const char legacyFile[]="C:\\old\\sample.txt\0" "900150983cd24fb0d6963f7d28e17f72\0" "abc";
    const auto* lp=reinterpret_cast<const std::uint8_t*>(legacyFile);
    LocalNamedFormats embedded{{"Ditto File Data",{lp,lp+sizeof(legacyFile)-1}}};
    assert(writer.writeLocalNamed(embedded).written());
    assert(writtenObject->GetData(&vf,&stream)==S_OK);count=0;assert(stream.pstm->Read(data,3,&count)==S_OK&&count==3&&data[0]=='a'&&data[2]=='c');ReleaseStgMedium(&stream);
    auto* prior=writtenObject;
    embedded[0].bytes.back()='x';assert(writer.writeLocalNamed(embedded).status==ClipboardWriteStatus::unsupported&&writtenObject==prior);
    auto broken=virtualFiles;broken.back().bytes.pop_back();assert(writer.writeLocalNamed(broken).status==ClipboardWriteStatus::unsupported&&writtenObject==prior);
    assert(writer.writeLocalNamed({{"CF_BITMAP",{1,2}}}).status==ClipboardWriteStatus::unsupported&&writtenObject==prior);
    assert(writer.writeLocalNamed({{"CanIncludeInClipboardHistory",{1,2}}}).status==ClipboardWriteStatus::unsupported&&writtenObject==prior);
    assert(writer.writeLocalNamed({named.front(),named.front()}).status==ClipboardWriteStatus::unsupported&&writtenObject==prior);
    ClipboardPayload files;std::vector<std::uint8_t> drop(20,0);drop[0]=20;drop[16]=1;
    for(char16_t c:std::u16string(u"C:\\sample.txt")){drop.push_back(static_cast<std::uint8_t>(c));drop.push_back(static_cast<std::uint8_t>(c>>8));}drop.insert(drop.end(),{0,0,0,0});
    assert(files.add(ClipboardFormatId::fileDrop,std::move(drop))==ClipboardPayloadStatus::ok&&writer.write(files).written());
    FORMATETC fileFormat{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};assert(writtenObject->QueryGetData(&fileFormat)==S_OK);
    static int busyCalls=0;
    Win32ClipboardPayloadWriter busy([](IDataObject*)->HRESULT{return ++busyCalls<3?CLIPBRD_E_CANT_OPEN:S_OK;});
    assert(busy.write(good.payload).written()&&busyCalls==3);
    Win32ClipboardPayloadWriter denied(failSet);assert(denied.write(good.payload).status==ClipboardWriteStatus::permissionDenied);
    writtenObject->Release();writtenObject=nullptr;
    Win32ClipboardChangeSource source;assert(!source.start(nullptr)&&!source.accepts(WM_CLIPBOARDUPDATE)&&!source.snapshot().captured());
    // Independent HWND host dispatches owner-thread notifications without
    // MFC and without registering a clipboard listener in CI.
    HostWindow host;unsigned messages=0;
    assert(host.start([](void* context,UINT message)noexcept{if(message==WM_APP+51)++*static_cast<unsigned*>(context);},&messages,false));
    assert(host.window()&&host.wake()&&host.pump()&&messages==1);
    assert(host.stop()&&!host.window()&&!host.pump());
    struct Store final:ILocalClipboardStore{LocalSaveResult saveLocal(const LocalClipboardRecord&)override{return {};}} store;
    NativeCaptureSession session(store,{{"win32:notepad.exe"},{},false});
    // Ditto's 100 ms settle wait by default; busy retries back off to ~1.9 s.
    static_assert(NativeCaptureSession::defaultSaveDelayMs==100);
    static_assert(NativeCaptureSession::retryDelayMs(5)==60&&NativeCaptureSession::retryDelayMs(4)==120&&NativeCaptureSession::retryDelayMs(1)==960);
    static_assert(Win32ExtendedClipboardReader::busyReadsBeforeDirect==2);
    assert(!session.start(false)&&session.stop()); // no implicit capture
    // Deliberately opt in only on the disposable GitHub Actions desktop.
    // This path exercises the real OLE clipboard instead of the mock setter.
    wchar_t ci[16]{}, opt[16]{};
    if(GetEnvironmentVariableW(L"GITHUB_ACTIONS",ci,16)&&wcscmp(ci,L"true")==0&&
       GetEnvironmentVariableW(L"DASTE_REAL_CLIPBOARD_TEST",opt,16)&&wcscmp(opt,L"1")==0){
     struct Clear{~Clear(){OleSetClipboard(nullptr);}} clear;
     // Real Win32 publication, on the disposable runner only. No tokens,
     // user clip reads, or app-only grants. Repeat in the existing OLE gate.
     wchar_t runner[32]{};
     if(GetEnvironmentVariableW(L"RUNNER_ENVIRONMENT",runner,32)&&wcscmp(runner,L"github-hosted")==0){
      const auto window=[](){return CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);};
      auto ours=window(),other=window();assert(ours&&other);
      McpSetupClipboard clip;
      assert(!clip.copy(ours,{},true));
      auto publish=[&]{
       assert(clip.copy(ours,L"Synthetic private MCP config",true));
       assert(GetClipboardOwner()==ours&&IsClipboardFormatAvailable(CF_UNICODETEXT));
      };
      publish();clip.clear(ours);assert(!IsClipboardFormatAvailable(CF_UNICODETEXT));
      for(auto replacement:{other,ours}){
       publish();
       assert(OpenClipboard(replacement)&&EmptyClipboard());
       constexpr wchar_t sample[]=L"Ordinary replacement";
       auto data=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(sample));assert(data);
       auto bytes=GlobalLock(data);assert(bytes);std::memcpy(bytes,sample,sizeof(sample));GlobalUnlock(data);
       assert(SetClipboardData(CF_UNICODETEXT,data)&&CloseClipboard());
       const auto generation=GetClipboardSequenceNumber();
       clip.clear(ours);
       assert(GetClipboardOwner()==replacement&&GetClipboardSequenceNumber()==generation);
       assert(OpenClipboard(replacement));auto retained=GetClipboardData(CF_UNICODETEXT);
       assert(retained&&GlobalSize(retained)>=sizeof(sample));auto view=GlobalLock(retained);
       assert(view&&!std::memcmp(view,sample,sizeof(sample)));GlobalUnlock(retained);
       assert(CloseClipboard());
      }
      publish();clip.clear(ours);assert(!IsClipboardFormatAvailable(CF_UNICODETEXT));
      DestroyWindow(ours);DestroyWindow(other);
      std::fprintf(stderr,"MCP private copy: cleared after publication; other-owner and same-owner replacements preserved\n");
     }
     // Real OLE clipboard, synthetic provider: verify structured-storage
     // compound-document round trip, snapshot preservation, and fail-closed TYMED_FILE.
     {
      Object structured;
      structured.entries={{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL},
                          {structured.storage,nullptr,DVASPECT_CONTENT,-1,TYMED_ISTORAGE}};
      assert(SUCCEEDED(OleSetClipboard(&structured)));
      IDataObject* real=nullptr;assert(SUCCEEDED(OleGetClipboard(&real))&&real);
      FORMATETC request{structured.storage,nullptr,DVASPECT_CONTENT,-1,TYMED_ISTORAGE};
      STGMEDIUM medium{};assert(SUCCEEDED(real->GetData(&request,&medium))&&medium.tymed==TYMED_ISTORAGE&&medium.pstg);
      IStream* read=nullptr;assert(SUCCEEDED(medium.pstg->OpenStream(L"Payload",nullptr,STGM_READ|STGM_SHARE_EXCLUSIVE,0,&read)));
      unsigned char bytes[4]{};ULONG count=0;assert(SUCCEEDED(read->Read(bytes,sizeof(bytes),&count))&&count==4&&bytes[0]==0x44&&bytes[2]==0xA5&&bytes[3]==0xFF);
      read->Release();ReleaseStgMedium(&medium);real->Release();
      Win32ClipboardCapturePort port;Win32LocalNamedClipboardReader tolerant(&OleGetClipboard,true);
      auto full=ClipboardCaptureCoordinator::capture(port,tolerant);
      if(full.outcome==ClipboardCaptureOutcome::stale)full=ClipboardCaptureCoordinator::capture(port,tolerant);
      std::fprintf(stderr,"Structured OLE capture outcome=%u localOnly=%d unicode=%d named=%zu syncEligible=%d\n",
       static_cast<unsigned>(full.outcome),full.localOnly,full.payload.contains(ClipboardFormatId::unicodeText),
       full.named.size(),full.namedSyncEligible);
      for(const auto& item:full.named)std::fprintf(stderr,"  named format: %s (%zu bytes)\n",item.name.c_str(),item.bytes.size());
      // The real clipboard also lists the text formats Windows synthesizes from
      // CF_UNICODETEXT (CF_TEXT, CF_OEMTEXT, CF_LOCALE); the mock above does not.
      // Require both provider formats and allow only those synthesized extras.
      assert(full.captured()&&!full.partial&&!full.localOnly&&!full.namedSyncEligible);
      {
       bool unicode=false,storage=false;
       for(const auto& item:full.named){
        if(item.name=="CF_UNICODETEXT")unicode=true;
        else if(item.name=="Daste.Media.V1/Storage/Daste.CI.StructuredStorage"){storage=validCompoundDocumentBytes(item.bytes);}
        else assert(item.name=="CF_TEXT"||item.name=="CF_OEMTEXT"||item.name=="CF_LOCALE");
       }
       assert(unicode&&storage&&full.named.size()>=2&&full.named.size()<=5);
      }
      assert(full.payload.contains(ClipboardFormatId::unicodeText));
      ClipboardSnapshot snapshot;assert(snapshot.capture());
      snapshot.clear();
      const auto fileFmt=static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"Daste.CI.UnsupportedFileMedium"));
      structured.entries={{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL},
                          {fileFmt,nullptr,DVASPECT_CONTENT,-1,TYMED_FILE}};
      assert(SUCCEEDED(OleSetClipboard(&structured)));
      ClipboardSnapshot rejectFile;assert(!rejectFile.capture());
      assert(SUCCEEDED(OleSetClipboard(nullptr)));
      std::fprintf(stderr,"Structured IStorage: real OLE storage capture, GetData/GetDataHere replay, snapshot capture, and TYMED_FILE rejection verified\n");
     }
     Win32ClipboardPayloadWriter actual;
     for(bool horizontal:{false,true}){
      ImageComposition canvas(horizontal);
      assert(canvas.append({1,1,{11,22,33,255}})&&canvas.append({1,1,{44,55,66,255}}));
      auto joined=canvas.finish();
      assert(actual.write(joined).written()&&OpenClipboard(nullptr));
      auto handle=GetClipboardData(CF_DIB);
      const auto& expected=joined.find(ClipboardFormatId::dib)->bytes;
      assert(handle&&GlobalSize(handle)>=expected.size());
      auto* pixels=GlobalLock(handle);
      assert(pixels&&std::memcmp(pixels,expected.data(),expected.size())==0);
      GlobalUnlock(handle);CloseClipboard();
     }
     std::fprintf(stderr,"Joined horizontal and vertical bitmap bytes verified via GetClipboardData\n");
     // Browser consumers use GetClipboardData, not only IDataObject::GetData.
     {
      LocalNamedFormats browser{{"CF_UNICODETEXT",{65,0,0,0}},{"HTML Format",{60,98,62,65,60,47,98,62,0}}};
      assert(actual.writeLocalNamed(browser).written());
      assert(OpenClipboard(nullptr));
      for(const auto& f:browser){
       const auto id=localNamedWriteFormat(f.name);
       assert(IsClipboardFormatAvailable(id));
       auto h=GetClipboardData(id);assert(h&&GlobalSize(h)>=f.bytes.size());
       const auto* data=GlobalLock(h);assert(data&&std::memcmp(data,f.bytes.data(),f.bytes.size())==0);
       GlobalUnlock(h);
      }
      CloseClipboard();
     }
     LocalNamedFormats fixture{{"CF_UNICODETEXT",{65,0,0,0}},{"Daste.CI.NativeFormat",{0,255,34,12}}};
     assert(actual.writeLocalNamed(fixture).written());
     IDataObject* received=nullptr;assert(SUCCEEDED(OleGetClipboard(&received))&&received);
     FORMATETC cf{static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"Daste.CI.NativeFormat")),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
     STGMEDIUM data{};assert(received->GetData(&cf,&data)==S_OK&&data.tymed==TYMED_HGLOBAL);
     auto* actualBytes=static_cast<const std::uint8_t*>(GlobalLock(data.hGlobal));
     assert(actualBytes&&GlobalSize(data.hGlobal)>=4&&std::memcmp(actualBytes,fixture.back().bytes.data(),4)==0);
     GlobalUnlock(data.hGlobal);ReleaseStgMedium(&data);received->Release();
     Win32ClipboardCapturePort observed;Win32LocalNamedClipboardReader live;
     auto captured=ClipboardCaptureCoordinator::capture(observed,live);
     if(captured.outcome==ClipboardCaptureOutcome::stale)captured=ClipboardCaptureCoordinator::capture(observed,live);
     assert(captured.captured());
     auto item=std::find_if(captured.named.begin(),captured.named.end(),[](const auto& f){return f.name=="Daste.CI.NativeFormat";});
     assert(item!=captured.named.end()&&item->bytes.size()>=4&&std::equal(fixture.back().bytes.begin(),fixture.back().bytes.end(),item->bytes.begin()));
     // Actual OLE object identity remains valid when native delayed rendering
     // advances the sequence. A subsequent distinct publication must revoke it.
     {
      LocalNamedFormats original{{"CF_UNICODETEXT",{65,0,0,0}},{"Clipboard Viewer Ignore",{73,0}},{"Daste.CI.SnapshotBytes",{0,255,13,0}}};
      auto* saved=prepareNamedClipboard(original,true);assert(saved&&SUCCEEDED(OleSetClipboard(saved)));saved->Release();
      HWND restoreOwner=CreateWindowExW(0,L"STATIC",L"Daste CI restore owner",WS_POPUP,0,0,1,1,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);assert(restoreOwner);
      struct RestoreOwner{HWND hwnd;~RestoreOwner(){DestroyWindow(hwnd);}} ownerGuard{restoreOwner};
      ClipboardSnapshot snapshot;assert(snapshot.capture()&&snapshot.originalIntact());
      actual.watchPublication();assert(actual.writeLocalNamed(fixture).written()&&snapshot.markReplacement(actual.takePublication()));
      assert(OpenClipboard(nullptr));assert(GetClipboardData(CF_UNICODETEXT));CloseClipboard();
      assert(snapshot.replacementIntact()&&snapshot.restore(restoreOwner)==ClipboardSnapshot::Restore::restored);
      // The previous test only read via OLE and missed native interoperability.
      assert(OpenClipboard(nullptr));
      for(const auto& f:original){
       auto h=GetClipboardData(snapshotWriteFormat(f.name));assert(h);
       auto p=static_cast<const std::uint8_t*>(GlobalLock(h));
       assert(p&&GlobalSize(h)>=f.bytes.size()&&std::equal(f.bytes.begin(),f.bytes.end(),p));GlobalUnlock(h);
      }
      CloseClipboard();
      IDataObject* restored=nullptr;assert(SUCCEEDED(OleGetClipboard(&restored))&&restored);
      for(const auto& f:original){
       FORMATETC req{snapshotWriteFormat(f.name),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM m{};
       assert(SUCCEEDED(restored->GetData(&req,&m))&&m.tymed==TYMED_HGLOBAL);
       auto* bytes=static_cast<const std::uint8_t*>(GlobalLock(m.hGlobal));assert(bytes&&GlobalSize(m.hGlobal)>=f.bytes.size()&&std::equal(f.bytes.begin(),f.bytes.end(),bytes));GlobalUnlock(m.hGlobal);ReleaseStgMedium(&m);
      }
      restored->Release();
      assert(snapshot.capture());actual.watchPublication();assert(actual.writeLocalNamed(fixture).written()&&snapshot.markReplacement(actual.takePublication()));
      LocalNamedFormats newer{{"CF_UNICODETEXT",{90,0,0,0}}};assert(actual.writeLocalNamed(newer).written());
      assert(!snapshot.replacementIntact()&&snapshot.restore(restoreOwner)==ClipboardSnapshot::Restore::changed);
      assert(OpenClipboard(nullptr));auto h=GetClipboardData(CF_UNICODETEXT);auto p=static_cast<const wchar_t*>(GlobalLock(h));assert(p&&p[0]==L'Z');GlobalUnlock(h);CloseClipboard();
     }
     // Taking the bytes: the data object serves the same bytes, the source keeps
     // its names but no longer holds a second copy. A rejected set is untouched.
     {
      LocalNamedFormats owned{{"CF_UNICODETEXT",{66,0,0,0}},{"Daste.CI.MovedBytes",{1,2,3,4,5}}};
      const auto expected=owned;
      auto* moved=prepareNamedClipboard(std::move(owned),true);assert(moved);
      assert(owned.size()==expected.size());
      for(std::size_t i=0;i<owned.size();++i)assert(owned[i].name==expected[i].name&&owned[i].bytes.empty());
      for(const auto& f:expected){
       FORMATETC req{snapshotWriteFormat(f.name),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM m{};
       assert(SUCCEEDED(moved->GetData(&req,&m))&&m.tymed==TYMED_HGLOBAL);
       auto* bytes=static_cast<const std::uint8_t*>(GlobalLock(m.hGlobal));assert(bytes&&GlobalSize(m.hGlobal)>=f.bytes.size()&&std::equal(f.bytes.begin(),f.bytes.end(),bytes));GlobalUnlock(m.hGlobal);ReleaseStgMedium(&m);
      }
      moved->Release();
      LocalNamedFormats rejected{{"CF_UNICODETEXT",{66,0,0}},{"Daste.CI.Kept",{9,9}}};
      assert(!prepareNamedClipboard(std::move(rejected),true));
      assert(rejected[0].bytes.size()==3&&rejected[1].bytes.size()==2);
      LocalNamedFormats pasted{{"CF_UNICODETEXT",{67,0,0,0}}};
      assert(actual.consumeLocalNamed(std::move(pasted)).written()&&pasted[0].bytes.empty());
      assert(OpenClipboard(nullptr));auto h=GetClipboardData(CF_UNICODETEXT);auto p=static_cast<const wchar_t*>(GlobalLock(h));assert(p&&p[0]==L'C');GlobalUnlock(h);CloseClipboard();
     }
     OleSetClipboard(nullptr);
     wchar_t temp[MAX_PATH]{},fixtureDb[MAX_PATH]{};
     assert(GetTempPathW(MAX_PATH,temp)&&GetTempFileNameW(temp,L"dcp",0,fixtureDb));
     struct FixtureCleanup{std::filesystem::path path;~FixtureCleanup(){std::error_code ec;std::filesystem::remove(path,ec);auto wal=path;wal+=L"-wal";std::filesystem::remove(wal,ec);auto shm=path;shm+=L"-shm";std::filesystem::remove(shm,ec);}} cleanup{fixtureDb};
     const auto utf8=cleanup.path.u8string();const std::string dbPath(utf8.begin(),utf8.end());
     struct LiveStore final:ILocalClipboardStore{
      NativeHistoryStore store;
      std::vector<LocalClipboardRecord> records;std::vector<ClipId> ids;
      explicit LiveStore(const std::string& path):store(path){}
      bool prepareLocal(LocalClipboardRecord& r)override{return store.prepareLocal(r);}
      LocalSaveResult saveLocal(const LocalClipboardRecord& r)override{auto result=store.saveLocal(r);if(result.status==LocalSaveStatus::inserted){records.push_back(r);ids.push_back(result.id);}return result;}
     } liveStore(dbPath);
     sync::AutoCapturePolicy all{L"*",{},true};
     assert(sync::standalonePolicyValid(all)&&!sync::autoPolicyValid(all));
     auto localPolicy=sync::windowsStandaloneCapturePolicy(all);
     assert(localPolicy.allLocalApplications&&sync::sourceAllowed(localPolicy,sync::windowsCaptureSource(L"chrome.exe")));
     auto excluded=all;excluded.excluded=L"chrome.exe";
     assert(!sync::sourceAllowed(sync::windowsStandaloneCapturePolicy(excluded),sync::windowsCaptureSource(L"chrome.exe")));
     std::atomic_bool enabled{true};
     // Privacy protection is opt-in since Alpha 208; this replay turns it on.
     PrivacyOnSettings privacyOn;
     NativeCaptureSession listener(liveStore,localPolicy,nullptr,nullptr,nullptr,{},true,&enabled,nullptr,nullptr,&privacyOn);
     struct CaptureSink final:ILocalClipboardStore{
      NativeHistoryStore connection;
      LiveStore& observed;
      CaptureSink(const std::string& path,LiveStore& target):connection(path,false),observed(target){}
      LocalSaveResult saveLocal(const LocalClipboardRecord& r)override{
       auto result=connection.saveLocal(r);
       if(result.status==LocalSaveStatus::inserted){observed.records.push_back(r);observed.ids.push_back(result.id);}
       return result;
      }
     };
     listener.startWriter([&]{return std::make_unique<CaptureSink>(dbPath,liveStore);});
     assert(listener.start(true));
     auto copy=[&](const wchar_t* arg){
      wchar_t exe[32768]{};assert(GetModuleFileNameW(nullptr,exe,32768));
      std::wstring cmd=L"\""+std::wstring(exe)+L"\" "+arg;STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
      assert(CreateProcessW(exe,cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi));
      CloseHandle(pi.hThread);const auto deadline=GetTickCount64()+7000;
      while(WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT&&GetTickCount64()<deadline){assert(listener.pump());MsgWaitForMultipleObjects(0,nullptr,FALSE,20,QS_ALLINPUT);}
      assert(WaitForSingleObject(pi.hProcess,0)==WAIT_OBJECT_0);DWORD code=99;assert(GetExitCodeProcess(pi.hProcess,&code)&&code==0);CloseHandle(pi.hProcess);assert(listener.pump());listener.flush();
     };
     copy(L"--ci-copy-public");
     assert(liveStore.records.size()==1);
     const auto& record=liveStore.records.front();
     assert(record.payload.contains(ClipboardFormatId::unicodeText)&&std::any_of(record.named.begin(),record.named.end(),[](const auto& f){return f.name=="Daste.CI.External";}));
     assert(record.sourceIcon.size()==dk::ownerIconBytes);
     // The real source path uses Win32 format enumeration and individual
     // HGLOBAL/IStream queries. Preserve the actual custom bytes as well.
     const auto external=std::find_if(record.named.begin(),record.named.end(),[](const auto& f){return f.name=="Daste.CI.External";});
     assert(external!=record.named.end()&&external->bytes.size()>=4&&external->bytes[0]==0&&external->bytes[1]==255&&external->bytes[2]==42&&external->bytes[3]==5);
     copy(L"--ci-copy-locked");assert(liveStore.records.size()==2);
     {Win32ClipboardCapturePort directPort;auto observed=directPort.observe();assert(observed.ready());auto direct=readDirectLocalClipboard(directPort,observed.token,nullptr);assert(direct.status==ClipboardPayloadReadStatus::ok&&direct.localOnly&&direct.payload.contains(ClipboardFormatId::unicodeText));}
     copy(L"--ci-copy-private");assert(liveStore.records.size()==2);
     copy(L"--ci-copy-include");assert(liveStore.records.size()==3&&liveStore.records.back().localOnly);
     copy(L"--ci-copy-exclude");assert(liveStore.records.size()==3);
     copy(L"--ci-copy-cloud");assert(liveStore.records.size()==4&&liveStore.records.back().localOnly);
     enabled.store(false);copy(L"--ci-copy-paused");assert(liveStore.records.size()==4);
     enabled.store(true);copy(L"--ci-copy-delayed");assert(liveStore.records.size()==5);
     {const auto* text=liveStore.records.back().payload.find(ClipboardFormatId::unicodeText);const wchar_t expected[]=L"Delayed Unicode fixture";assert(text&&text->bytes.size()>=sizeof(expected)&&std::memcmp(text->bytes.data(),expected,sizeof(expected))==0);}
     copy(L"--ci-copy-parity");assert(liveStore.records.size()==6);
     const auto& parity=liveStore.records.back();
     const std::vector<std::string> compare{"CF_UNICODETEXT","Rich Text Format","HTML Format","CF_HDROP","CF_DIB","Daste.CI.External","CF_TEXT","CF_OEMTEXT","CF_LOCALE","CF_SYLK","PNG"};
     wchar_t output[32768]{};
     const auto length=GetEnvironmentVariableW(L"DASTE_PARITY_OUTPUT",output,32768);
     std::ofstream report;
     if(length&&length<32768){report.open(std::filesystem::path(output),std::ios::binary|std::ios::trunc);assert(report);}
     const char* hex="0123456789abcdef";
     for(const auto& name:compare){
      const auto f=std::find_if(parity.named.begin(),parity.named.end(),[&](const auto& entry){return entry.name==name;});
      assert(f!=parity.named.end()&&!f->bytes.empty());
      if(report.is_open()){report<<name<<'\t';for(auto b:f->bytes)report<<hex[b>>4]<<hex[b&15];report<<'\n';}
     }
     if(report.is_open()){report.close();assert(report);}
     // All eleven original formats are selected before appending more records.
     // The vector can reallocate during the next capture.
     LocalNamedFormats parityNamed=parity.named;
     const auto firstIcon=liveStore.records.front().sourceIcon;
     const auto beforeBurst=liveStore.records.size();
     copy(L"--ci-copy-burst");
     const auto burstCount=liveStore.records.size()-beforeBurst;
     std::fprintf(stderr,"Burst: expected 3, captured %zu\n",burstCount);
     for(std::size_t i=beforeBurst;i<liveStore.records.size();++i){
      const auto* value=liveStore.records[i].payload.find(ClipboardFormatId::unicodeText);
      if(value){std::fprintf(stderr,"Burst record %zu UTF16LE:",i-beforeBurst+1);for(auto b:value->bytes)std::fprintf(stderr,"%02x",static_cast<unsigned>(b));std::fprintf(stderr,"\n");}
     }
     std::ofstream burstReport;
     if(length&&length<32768){burstReport.open(std::filesystem::path(output).parent_path()/L"native-burst.tsv",std::ios::binary|std::ios::trunc);assert(burstReport);}
     for(std::size_t i=beforeBurst;i<liveStore.records.size();++i){
      const auto& capturedRecord=liveStore.records[i];
      auto stored=liveStore.store.readLocalNamed(liveStore.ids[i]);assert(stored&&stored->size()==capturedRecord.named.size());
      for(const auto& format:*stored)if(burstReport.is_open()){
       burstReport<<(i-beforeBurst+1)<<'\t'<<format.name<<'\t';for(auto b:format.bytes)burstReport<<hex[b>>4]<<hex[b&15];burstReport<<'\n';
      }
     }
     if(burstReport.is_open()){burstReport.close();assert(burstReport);}
     assert(burstCount==3&&liveStore.store.count()==liveStore.records.size());
     {NativeHistoryRepository reopened(dbPath,true);auto page=reopened.queryLayers("Daste burst ",0,10,0).second;
      assert(page.rows.size()==3);for(unsigned i=0;i<3;++i)assert(page.rows[i].id==liveStore.ids[beforeBurst+2-i]);}
     for(unsigned i=0;i<3;++i){
      auto expected=std::wstring(L"Daste burst 0")+wchar_t(L'1'+i);
      const auto* text=liveStore.records[beforeBurst+i].payload.find(ClipboardFormatId::unicodeText);
      assert(text&&text->bytes.size()>=(expected.size()+1)*sizeof(wchar_t)&&std::memcmp(text->bytes.data(),expected.c_str(),(expected.size()+1)*sizeof(wchar_t))==0);
     }
     copy(L"--ci-copy-alternate-icon");
     assert(liveStore.records.size()==beforeBurst+4);
     assert(liveStore.records.back().sourceIcon.size()==dk::ownerIconBytes);
     // Different live windows of the same executable must not inherit the
     // first window's cached icon. This fails on the published basename cache.
     assert(liveStore.records.back().sourceIcon!=firstIcon);
     copy(L"--ci-copy-fallback-icon");assert(liveStore.records.size()==beforeBurst+5);
     wchar_t self[32768]{};assert(GetModuleFileNameW(nullptr,self,32768));
     auto executablePixels=dk::renderOwnedIcon(dk::iconFromExecutable(self));
     assert(executablePixels.size()==dk::ownerIconBytes&&liveStore.records.back().sourceIcon==executablePixels);
     // A program that opens the clipboard again right after its copy (Office
     // and Explorer write in more than one step) must get it: Daste waits for
     // the clipboard to settle before reading. The fixture exits 97 when its
     // second OpenClipboard fails, which copy() turns into a failed assert.
     copy(L"--ci-copy-reopen");assert(liveStore.records.size()==beforeBurst+6);
     {const auto* text=liveStore.records.back().payload.find(ClipboardFormatId::unicodeText);const wchar_t expected[]=L"Reopen fixture";assert(text&&text->bytes.size()>=sizeof(expected)&&std::memcmp(text->bytes.data(),expected,sizeof(expected))==0);}
     assert(listener.stop());
     // Actual native history loader -> OLE -> readback, from the saved IDs.
     PayloadClipboardLoader historyLoader(liveStore.store,actual);
     for(unsigned i=0;i<3;++i){
      assert(historyLoader.load({{liveStore.ids[beforeBurst+i]},PasteMode::Original}).loaded());
      auto stored=liveStore.store.readLocalNamed(liveStore.ids[beforeBurst+i]);assert(stored);
      IDataObject* object=nullptr;assert(SUCCEEDED(OleGetClipboard(&object))&&object);
      for(const auto& format:*stored){
       FORMATETC request{localNamedWriteFormat(format.name),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
       STGMEDIUM medium{};assert(SUCCEEDED(object->GetData(&request,&medium))&&medium.tymed==TYMED_HGLOBAL);
       auto bytes=static_cast<const std::uint8_t*>(GlobalLock(medium.hGlobal));assert(bytes&&GlobalSize(medium.hGlobal)>=format.bytes.size()&&std::equal(format.bytes.begin(),format.bytes.end(),bytes));GlobalUnlock(medium.hGlobal);ReleaseStgMedium(&medium);
      }
      object->Release();
     }
     // Actual round trip of the compared formats, independent of the
     // application's history display or any synthetic clipboard owner.
     LocalNamedFormats selected;
     for(const auto& name:compare){auto f=std::find_if(parityNamed.begin(),parityNamed.end(),[&](const auto& entry){return entry.name==name;});selected.push_back(*f);}
     assert(actual.writeLocalNamed(selected).written());
     IDataObject* round=nullptr;assert(SUCCEEDED(OleGetClipboard(&round))&&round);
     for(const auto& f:selected){
      FORMATETC request{localNamedWriteFormat(f.name),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
      STGMEDIUM medium{};assert(SUCCEEDED(round->GetData(&request,&medium))&&medium.tymed==TYMED_HGLOBAL);
      auto bytes=static_cast<const std::uint8_t*>(GlobalLock(medium.hGlobal));assert(bytes&&GlobalSize(medium.hGlobal)>=f.bytes.size()&&std::equal(f.bytes.begin(),f.bytes.end(),bytes));GlobalUnlock(medium.hGlobal);ReleaseStgMedium(&medium);
     }
     round->Release();
    }
    ::OleUninitialize();
}
