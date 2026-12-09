#include "../../DK/Standalone/Win32Clipboard.h"
#include <chrono>
#include <cstdio>
#include <shlobj.h>
#include <sqlite3.h>

namespace {
using namespace std::chrono_literals;
constexpr wchar_t fixtureText[]=L"Daste native paste fixture";
constexpr char fixtureUtf8[]="Daste native paste fixture";

template<class Predicate> bool waitFor(Predicate condition) {
    const auto end=std::chrono::steady_clock::now()+8s;
    do{
        MSG message{};
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){
            TranslateMessage(&message);DispatchMessageW(&message);
        }
        if(condition())return true;
        Sleep(20);
    }while(std::chrono::steady_clock::now()<end);
    return false;
}

std::string utf8(const std::wstring& value) {
    const int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    if(size<=0)return {};
    std::string result(size,'\0');
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),result.data(),size,nullptr,nullptr))
        return {};
    return result;
}

bool captured(const std::string& path) {
    sqlite3* db=nullptr;sqlite3_stmt* query=nullptr;
    const auto opened=sqlite3_open_v2(path.c_str(),&db,SQLITE_OPEN_READONLY,nullptr);
    const bool found=opened==SQLITE_OK&&sqlite3_prepare_v2(db,"SELECT 1 FROM clips WHERE preview=?1",-1,&query,nullptr)==SQLITE_OK
        &&sqlite3_bind_text(query,1,fixtureUtf8,-1,SQLITE_STATIC)==SQLITE_OK&&sqlite3_step(query)==SQLITE_ROW;
    sqlite3_finalize(query);if(db)sqlite3_close(db);
    return found;
}

bool send(std::initializer_list<std::pair<WORD,bool>> keys) {
    std::vector<INPUT> messages;
    for(const auto& [key,up]:keys){
        INPUT event{};event.type=INPUT_KEYBOARD;event.ki.wVk=key;
        event.ki.dwFlags=up?KEYEVENTF_KEYUP:0;messages.push_back(event);
    }
    return SendInput(static_cast<UINT>(messages.size()),messages.data(),sizeof(INPUT))==messages.size();
}

struct Target {
    HWND window=CreateWindowExW(0,L"EDIT",L"",WS_OVERLAPPEDWINDOW|WS_VISIBLE|ES_MULTILINE,
                               60,60,560,220,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~Target(){if(window)DestroyWindow(window);}
};

struct Child {
    PROCESS_INFORMATION process{};
    HWND window=nullptr;
    ~Child(){
        if(!process.hProcess)return;
        if(window)PostMessageW(window,WM_ENDSESSION,TRUE,0);
        if(WaitForSingleObject(process.hProcess,3000)==WAIT_TIMEOUT)TerminateProcess(process.hProcess,1);
        CloseHandle(process.hThread);CloseHandle(process.hProcess);
    }
};

int fail(const char* reason) {
    std::fprintf(stderr,"Standalone paste fixture: %s\n",reason);return 1;
}
}

int wmain(int argc,wchar_t** argv) {
    if(argc!=2)return fail("missing standalone executable");
    PWSTR directory=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&directory)))return fail("local app data unavailable");
    const std::wstring profile=std::wstring(directory)+L"\\Daste\\history-v1.db";
    CoTaskMemFree(directory);
    if(GetFileAttributesW(profile.c_str())!=INVALID_FILE_ATTRIBUTES||
       FindWindowW(L"Daste.Standalone.Main.1",L"Daste"))return 77;
    const auto path=utf8(profile);
    if(path.empty())return fail("profile path could not be encoded");

    Target target;
    if(!target.window)return fail("could not open native target");
    SetForegroundWindow(target.window);SetFocus(target.window);
    if(!waitFor([&]{return GetForegroundWindow()==target.window&&GetFocus()==target.window;}))
        return fail("could not focus native target");

    Child child;
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    if(!CreateProcessW(argv[1],nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&child.process))
        return fail("standalone process launch failed");
    if(!AllowSetForegroundWindow(child.process.dwProcessId))return fail("could not grant foreground activation");
    if(!waitFor([&]{
        const HWND candidate=FindWindowW(L"Daste.Standalone.Main.1",L"Daste");
        DWORD owner=0;
        if(!candidate||!GetWindowThreadProcessId(candidate,&owner)||owner!=child.process.dwProcessId)return false;
        child.window=candidate;
        DWORD_PTR ready=0;
        return SendMessageTimeoutW(candidate,WM_NULL,0,0,SMTO_ABORTIFHUNG,200,&ready)&&
            GetFileAttributesW(profile.c_str())!=INVALID_FILE_ATTRIBUTES;
    }))return fail("standalone window did not start");

    dk::ClipboardPayload payload;
    if(payload.addCopy(dk::ClipboardFormatId::unicodeText,reinterpret_cast<const std::uint8_t*>(fixtureText),sizeof(fixtureText))!=dk::ClipboardPayloadStatus::ok||
       !waitFor([&]{return dk::standalone::Win32Clipboard::restore(target.window,payload);}))
        return fail("could not seed native clipboard");
    if(!waitFor([&]{return captured(path);}))return fail("native capture did not reach standalone history");
    if(!send({{VK_CONTROL,false},{VK_SHIFT,false},{'V',false},{'V',true},{VK_SHIFT,true},{VK_CONTROL,true}}))
        return fail("could not deliver activation shortcut");
    if(!waitFor([&]{
        const HWND list=GetDlgItem(child.window,102);
        if(!list||!IsWindowVisible(child.window)||GetForegroundWindow()!=child.window)return false;
        DWORD_PTR count=0;
        return SendMessageTimeoutW(list,LB_GETCOUNT,0,0,SMTO_ABORTIFHUNG,150,&count)&&count==1;
    }))return fail("standalone did not present a selected captured item");
    if(!send({{VK_RETURN,false},{VK_RETURN,true}}))return fail("could not deliver paste selection");
    if(!waitFor([&]{
        wchar_t received[128]{};
        GetWindowTextW(target.window,received,static_cast<int>(std::size(received)));
        return std::wstring_view(received)==fixtureText&&GetForegroundWindow()==target.window;
    }))return fail("selected clip did not paste back into the native target");
    std::puts("PASS: standalone global activation, previous target focus and cross-process Unicode paste.");
    return 0;
}
