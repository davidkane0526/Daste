#include "../../DK/Standalone/Win32Clipboard.h"
#include <cassert>
#include <cwchar>
#include <cstdio>
int main(){
 using namespace dk;using namespace dk::standalone;
 HWND owner=CreateWindowExW(0,L"STATIC",L"Daste clipboard test",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 assert(owner);
 ClipboardPayload p;const wchar_t marker[]=L"Daste native roundtrip";
 assert(p.addCopy(ClipboardFormatId::unicodeText,reinterpret_cast<const std::uint8_t*>(marker),sizeof(marker))==ClipboardPayloadStatus::ok);
 const auto seq=GetClipboardSequenceNumber();DWORD output=0;
 const DWORD wrong=seq+1;
 assert(!Win32Clipboard::restore(owner,p,&wrong,&output)&&output==0&&GetClipboardSequenceNumber()==seq);
 assert(Win32Clipboard::restore(owner,p,&seq,&output));
 const auto committed=GetClipboardSequenceNumber();
 std::printf("Clipboard committed: returned=%lu actual=%lu owner=%p expected=%p\n",static_cast<unsigned long>(output),static_cast<unsigned long>(committed),static_cast<void*>(GetClipboardOwner()),static_cast<void*>(owner));
 std::fflush(stdout);
 assert(output&&GetClipboardOwner()==owner&&output==committed);
 DWORD rejected=123;const DWORD stale=committed+1;
 assert(!Win32Clipboard::restore(owner,p,&stale,&rejected)&&rejected==0);
 assert(GetClipboardSequenceNumber()==committed&&GetClipboardOwner()==owner);
 assert(OpenClipboard(owner));
 auto h=GetClipboardData(CF_UNICODETEXT);assert(h);
 auto bytes=static_cast<const wchar_t*>(GlobalLock(h));assert(bytes&&GlobalSize(h)>=sizeof(marker)&&std::wmemcmp(bytes,marker,std::size(marker))==0);
 GlobalUnlock(h);CloseClipboard();DestroyWindow(owner);
}
