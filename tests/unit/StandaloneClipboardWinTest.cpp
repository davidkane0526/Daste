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
 const LCID locale=0x0419;
 assert(p.addCopy(ClipboardFormatId::windowsLocale,reinterpret_cast<const std::uint8_t*>(&locale),sizeof(locale))==ClipboardPayloadStatus::ok);
 assert(p.add(ClipboardFormatId::ansiText,{0xc0,0},ClipboardDataEncoding::legacyCodePage,1251)==ClipboardPayloadStatus::ok);
 const char rtf[]="{\\rtf1 Daste}",html[]="Version:0.9\r\n<html>Daste</html>";
 assert(p.addCopy(ClipboardFormatId::richText,reinterpret_cast<const std::uint8_t*>(rtf),sizeof(rtf))==ClipboardPayloadStatus::ok);
 assert(p.addCopy(ClipboardFormatId::html,reinterpret_cast<const std::uint8_t*>(html),sizeof(html))==ClipboardPayloadStatus::ok);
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
 GlobalUnlock(h);
 const auto checkBytes=[](UINT format,const void* expected,std::size_t size){
  const HANDLE data=GetClipboardData(format);assert(data&&GlobalSize(data)>=size);
  const auto* buffer=GlobalLock(data);assert(buffer&&std::memcmp(buffer,expected,size)==0);
  GlobalUnlock(data);
 };
 const std::uint8_t ansi[]={0xc0,0};
 checkBytes(CF_LOCALE,&locale,sizeof(locale));
 checkBytes(CF_TEXT,ansi,sizeof(ansi));
 checkBytes(RegisterClipboardFormatW(L"Rich Text Format"),rtf,sizeof(rtf));
 checkBytes(RegisterClipboardFormatW(L"HTML Format"),html,sizeof(html));
 CloseClipboard();DestroyWindow(owner);
}
