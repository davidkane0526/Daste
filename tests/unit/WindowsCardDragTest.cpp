// The dragged tile, the data offered to other programs, the drop source and
// their resource use. The pointer, the clipboard and other windows stay untouched.
#include "../../DK/Adapters/Win32CardFileDrag.h"
#include "../../DK/Adapters/Win32DropInput.h"
#include "../../DK/UI/Renderer/CardDragImage.h"
#include <psapi.h>
#include <cassert>
#include <cstdio>
using namespace dk;
using namespace dk::win32;
namespace {
CardDragVisual sample(bool dark=false){
 CardDragVisual v;v.label=L"iTunes.lnk";v.badge=L"LNK";v.dark=dark;v.count=3;
 v.picture={64,64,std::vector<std::uint8_t>(64*64*4,0xff),64,64,true};return v;
}
std::uint32_t pixel(const CardDragImage::Bitmap& b,int x,int y){return static_cast<const std::uint32_t*>(b.bits)[y*b.width+x];}
std::vector<std::uint8_t> utf16(std::wstring s){s.push_back(0);std::vector<std::uint8_t> b(s.size()*2);std::memcpy(b.data(),s.data(),b.size());return b;}
bool has(IDataObject* o,CLIPFORMAT id){FORMATETC f{id,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};return o->QueryGetData(&f)==S_OK;}
std::vector<std::uint8_t> read(IDataObject* o,CLIPFORMAT id){
 FORMATETC f{id,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM m{};if(FAILED(o->GetData(&f,&m)))return {};
 const auto* p=static_cast<const std::uint8_t*>(GlobalLock(m.hGlobal));std::vector<std::uint8_t> out(p,p+GlobalSize(m.hGlobal));GlobalUnlock(m.hGlobal);ReleaseStgMedium(&m);return out;
}
struct Usage{DWORD gdi,user,handles;SIZE_T bytes;};
Usage usage(){
 PROCESS_MEMORY_COUNTERS_EX m{sizeof(m)};DWORD handles=0;
 assert(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof(m))&&GetProcessHandleCount(GetCurrentProcess(),&handles));
 return {GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS),handles,m.PrivateUsage};
}
void tile(){
 for(UINT dpi:{96u,144u,192u})for(bool dark:{false,true}){
  CardDragImage::Bitmap b(sample(dark),dpi);assert(b);const auto at=[&](float x,float y){return pixel(b,int(x*dpi/96),int(y*dpi/96));};
  assert(at(1,1)==0);                                  // outside the tile
  const auto glass=at(20,60)>>24;assert(glass>100&&glass<220); // translucent tile
  assert(at(64,45)>>24==255);                           // icon
  assert(at(52,65)>>24==255);                           // badge
 }
 POINT p{200,200};CardDragImage image;assert(image.show(sample(),p));
 const HWND h=image.window();assert(IsWindowVisible(h));
 assert(WindowFromPoint(p)!=h);                         // drops pass through
 image.move({260,240});RECT r{};GetWindowRect(h,&r);assert(r.left<260&&r.right>260&&r.top<240&&r.bottom>240);
 image.hide();assert(!IsWindow(h)&&!image.visible());
}
void payload(const std::filesystem::path& dir){
 const auto db=(dir/"drag.db").string();ClipId text=0,rich=0,files=0;
 std::vector<std::uint8_t> drop(sizeof(DROPFILES));reinterpret_cast<DROPFILES*>(drop.data())->pFiles=sizeof(DROPFILES);reinterpret_cast<DROPFILES*>(drop.data())->fWide=TRUE;
 for(auto b:utf16(L"C:\\Windows\\notepad.exe"))drop.push_back(b);drop.insert(drop.end(),{0,0});
 {NativeHistoryStore store(db);
  text=store.saveLocal({{},"win32:fixture.exe",1,{{"CF_UNICODETEXT",utf16(L"alpha")}}}).id;
  rich=store.saveLocal({{},"win32:fixture.exe",2,{{"CF_UNICODETEXT",utf16(L"beta")},{"HTML Format",{'<','b','>',0}}}}).id;
  files=store.saveLocal({{},"win32:fixture.exe",3,{{"CF_HDROP",drop}}}).id;}
 assert(text>0&&rich>0&&files>0);
 NativeHistoryStore store(db,false,true);const auto sequence=GetClipboardSequenceNumber();
 const auto load=[&](std::vector<ClipId> ids){return loadDragPayload(store,ids,u"\r\n",false);};
 auto* o=cardDragObject(load({rich}));
 assert(has(o,CF_UNICODETEXT)&&has(o,static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"HTML Format")))&&read(o,CF_UNICODETEXT)==utf16(L"beta"));assert(o->Release()==0);
 o=cardDragObject(load({text,rich}));assert(read(o,CF_UNICODETEXT)==utf16(L"alpha\r\nbeta"));assert(o->Release()==0);
 const auto missing=load({999});assert(missing.empty()&&load({}).empty());
 o=cardDragObject(missing);assert(!has(o,CF_UNICODETEXT));IEnumFORMATETC* e=nullptr;assert(SUCCEEDED(o->EnumFormatEtc(DATADIR_GET,&e)));e->Release();assert(o->Release()==0);
 tools::CardDragData data;data.payload=load({files});tools::describeFiles(data);
 assert(data.label==L"notepad.exe"&&data.badge==L"EXE"&&data.icon.width==ownerIconEdge);
 // Exported file: written once, only when a target reads it.
 assert(setCustomProfileDirectory(dir.wstring()));
 auto* file=new tools::CardFileObject(tools::cardFileExport(db,text,1));
 assert(has(file,CF_HDROP)&&file->path().empty()&&!std::filesystem::exists(dir/"Exports"));
 assert(!read(file,CF_HDROP).empty());const auto path=file->path();assert(std::filesystem::file_size(path)==5);
 assert(!read(file,CF_HDROP).empty()&&file->path()==path);file->discard();assert(!std::filesystem::exists(path));assert(file->Release()==0);
 assert(GetClipboardSequenceNumber()==sequence);
}
void source(){
 bool inside=true;int moves=0;
 const auto make=[&]{return new CardDropSource({[&](POINT){return inside;},[&](POINT){++moves;},[](POINT){return true;}});};
 auto* s=make();assert(s->QueryContinueDrag(FALSE,MK_LBUTTON)==S_OK&&s->own()&&!s->released()&&moves==1);
 assert(s->GiveFeedback(DROPEFFECT_NONE)==S_OK);
 assert(s->QueryContinueDrag(FALSE,0)==DRAGDROP_S_CANCEL&&s->released()&&s->own());s->Release();
 inside=false;s=make();assert(s->QueryContinueDrag(FALSE,MK_LBUTTON)==S_OK);
 assert(s->GiveFeedback(DROPEFFECT_COPY)==DRAGDROP_S_USEDEFAULTCURSORS&&s->GiveFeedback(DROPEFFECT_NONE)==S_OK);
 assert(s->QueryContinueDrag(TRUE,MK_LBUTTON)==DRAGDROP_S_CANCEL&&!s->released());
 assert(s->QueryContinueDrag(FALSE,MK_LBUTTON|MK_RBUTTON)==DRAGDROP_S_CANCEL&&!s->released());s->Release();
}
void leaks(const std::filesystem::path& dir){
 const auto db=(dir/"drag.db").string();
 const auto cycle=[&](int n){for(int i=0;i<n;++i){
  CardDragImage image;assert(image.show(sample(i&1),{300,300}));for(int k=0;k<5;++k)image.move({300+k,300});image.update(sample(),{300,300});
  NativeHistoryStore store(db,false,true);auto* o=cardDragObject(loadDragPayload(store,{2},u"\n",false));assert(!read(o,CF_UNICODETEXT).empty());o->Release();
  if(i%20==0){DropInputProbe probe;probe.editableAt({300,300},300);}
 }};
 cycle(40);const auto a=usage();cycle(200);const auto b=usage();
 std::printf("card drag x200: GDI %lu->%lu, USER %lu->%lu, handles %lu->%lu, private %lld KB\n",a.gdi,b.gdi,a.user,b.user,a.handles,b.handles,(static_cast<long long>(b.bytes)-static_cast<long long>(a.bytes))/1024);
 assert(b.gdi<=a.gdi+3&&b.user<=a.user+3&&b.handles<=a.handles+25);
 // Text and drawing heaps settle a few MB up and down; keeping even one
 // small tile bitmap per redraw (1400 here) would exceed 80 MB.
 assert(b.bytes<a.bytes+12*1024*1024);
}
}
int main(){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 assert(SUCCEEDED(OleInitialize(nullptr)));
 const auto dir=std::filesystem::temp_directory_path()/(L"DasteCardDrag"+std::to_wstring(GetCurrentProcessId()));
 std::filesystem::create_directories(dir);
 tile();source();payload(dir);leaks(dir);
 std::error_code ec;std::filesystem::remove_all(dir,ec);OleUninitialize();
 std::puts("card drag tests passed");
}
