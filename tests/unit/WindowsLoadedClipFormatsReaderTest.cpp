#include "Win32LoadedClipFormatsReader.h"
#include <atomic>
#include <cassert>
#include <cstring>
#include <vector>
#include <string>
using namespace dk;using namespace dk::win32;
namespace{
struct Entry{CLIPFORMAT m_cfType=0;HGLOBAL m_hgData=nullptr;};
class FormatSet{
public:
 std::vector<Entry> values;
 ~FormatSet(){for(auto& v:values)if(v.m_hgData)::GlobalFree(v.m_hgData);}
 INT_PTR GetSize()const noexcept{return static_cast<INT_PTR>(values.size());}
 const Entry& ElementAt(INT_PTR i)const{return values[static_cast<std::size_t>(i)];}
 void add(CLIPFORMAT f,const std::vector<std::uint8_t>& b){HGLOBAL h=::GlobalAlloc(GMEM_MOVEABLE,b.size());assert(h);void* p=::GlobalLock(h);assert(p);std::memcpy(p,b.data(),b.size());::GlobalUnlock(h);values.push_back({f,h});}
};
class Port final:public IClipboardCapturePort{
public:ClipboardCaptureToken token{8,4};int validations=0;int staleAt=0;
 ClipboardCaptureObservation observe()noexcept override{return {ClipboardCaptureStatus::observed,token,0};}
 ClipboardCaptureStatus validate(const ClipboardCaptureToken& t)noexcept override{++validations;if(staleAt&&validations>=staleAt)return ClipboardCaptureStatus::stale;return token.matches(t)?ClipboardCaptureStatus::observed:ClipboardCaptureStatus::stale;}
};
std::vector<std::uint8_t> textBytes(const char* s){const auto* p=reinterpret_cast<const std::uint8_t*>(s);return std::vector<std::uint8_t>(p,p+std::strlen(s)+1);}
std::vector<std::uint8_t> localeBytes(LCID l){std::vector<std::uint8_t>b(sizeof(l));std::memcpy(b.data(),&l,sizeof(l));return b;}
std::uint32_t expectedCodePage(LCID l){DWORD cp=0;assert(::GetLocaleInfoW(l,LOCALE_IDEFAULTANSICODEPAGE|LOCALE_RETURN_NUMBER,reinterpret_cast<LPWSTR>(&cp),sizeof(cp)/sizeof(wchar_t))!=0);return cp;}
}
int main(){
 const HRESULT ole=::OleInitialize(nullptr);assert(SUCCEEDED(ole));
 const auto rtf=static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"Rich Text Format"));
 const auto html=static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"HTML Format"));
 const auto png=static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"PNG"));assert(rtf&&html&&png);
 const std::vector<std::uint8_t> unicode{65,0,0,0};
 FormatSet formats;formats.add(CF_UNICODETEXT,unicode);formats.add(CF_TEXT,textBytes("ansi"));formats.add(CF_LOCALE,localeBytes(LOCALE_USER_DEFAULT));
 formats.add(rtf,textBytes("{\\\\rtf1 x}"));formats.add(html,textBytes("Version:0.9"));formats.add(png,{1,2,3,4});formats.add(CF_DIB,{5,6,7,8});formats.add(static_cast<CLIPFORMAT>(17),{9,10,11,12});formats.add(CF_HDROP,{0,0,0,0});
 Port port;Win32LoadedClipFormatsReader<FormatSet> reader(formats);auto result=ClipboardCaptureCoordinator::capture(port,reader);
 assert(result.captured()&&result.payload.valid()&&result.payload.formatCount()==7);
 assert(!result.payload.contains(ClipboardFormatId::fileDrop));
 assert(result.payload.find(ClipboardFormatId::unicodeText)->bytes==unicode);
 assert(result.payload.find(ClipboardFormatId::ansiText)->codePage==expectedCodePage(LOCALE_USER_DEFAULT));
 assert(result.payload.find(ClipboardFormatId::richText)->encoding==ClipboardDataEncoding::rtf);
 assert(result.payload.find(ClipboardFormatId::html)->encoding==ClipboardDataEncoding::htmlClipboard);
 assert(result.payload.find(ClipboardFormatId::png)->bytes==(std::vector<std::uint8_t>{1,2,3,4}));
 assert(result.payload.find(ClipboardFormatId::dib)->bytes==(std::vector<std::uint8_t>{5,6,7,8}));
 assert(result.payload.find(ClipboardFormatId::dibV5)->bytes==(std::vector<std::uint8_t>{9,10,11,12}));
 auto* source=static_cast<std::uint8_t*>(::GlobalLock(formats.values[0].m_hgData));assert(source);source[0]=66;::GlobalUnlock(formats.values[0].m_hgData);
 assert(result.payload.find(ClipboardFormatId::unicodeText)->bytes==unicode);
 FormatSet unknown;unknown.add(CF_TEXT,textBytes("unknown"));Win32LoadedClipFormatsReader<FormatSet> unknownReader(unknown);
 auto unknownResult=ClipboardCaptureCoordinator::capture(port,unknownReader);assert(unknownResult.captured()&&unknownResult.payload.find(ClipboardFormatId::ansiText)->codePage==0);
 FormatSet files;std::vector<std::uint8_t> drop(20,0);drop[0]=20;drop[16]=1;
 for(char16_t c:std::u16string(u"C:\\sample.txt")){drop.push_back(static_cast<std::uint8_t>(c));drop.push_back(static_cast<std::uint8_t>(c>>8));}drop.insert(drop.end(),{0,0,0,0});
 files.add(CF_HDROP,drop);Win32LoadedClipFormatsReader<FormatSet> fileReader(files);
 auto fileOnly=ClipboardCaptureCoordinator::capture(port,fileReader);assert(fileOnly.outcome==ClipboardCaptureOutcome::unsupported&&fileOnly.payload.empty());
 FormatSet empty;Win32LoadedClipFormatsReader<FormatSet> emptyReader(empty);auto none=ClipboardCaptureCoordinator::capture(port,emptyReader);
 assert(none.outcome==ClipboardCaptureOutcome::unsupported&&none.payload.empty());
 FormatSet oversized;oversized.add(CF_DIB,std::vector<std::uint8_t>(ClipboardPayload::maxBytes+1,1));Win32LoadedClipFormatsReader<FormatSet> oversizedReader(oversized);
 auto tooLarge=ClipboardCaptureCoordinator::capture(port,oversizedReader);assert(tooLarge.outcome==ClipboardCaptureOutcome::tooLarge&&tooLarge.payload.empty());
 FormatSet staleSet;staleSet.add(CF_UNICODETEXT,unicode);Win32LoadedClipFormatsReader<FormatSet> staleReader(staleSet);port.validations=0;port.staleAt=4;
 auto stale=ClipboardCaptureCoordinator::capture(port,staleReader);assert(stale.outcome==ClipboardCaptureOutcome::stale&&stale.payload.empty());port.staleAt=0;
 std::atomic_bool cancelled{true};auto cancelledResult=ClipboardCaptureCoordinator::capture(port,staleReader,&cancelled);
 assert(cancelledResult.outcome==ClipboardCaptureOutcome::cancelled&&cancelledResult.payload.empty());
 ::OleUninitialize();
}
