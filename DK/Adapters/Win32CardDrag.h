#pragma once
#include <windows.h>
#include <ole2.h>
#include <functional>
#include "Win32ClipboardPayloadWriter.h"
#include "../Services/DragPayload.h"
namespace dk::win32 {
// UI STA only. An unsupported or empty payload still gives a valid object, so
// the card can be dropped inside the panel; other programs see no known format.
inline IDataObject* cardDragObject(const DragPayload& drag){
 if(!drag.named.empty()){if(auto* object=prepareNamedClipboard(drag.named,false))return object;}
 else if(!drag.payload.empty()){
  ClipboardPayload output=drag.payload;
  if(output.contains(ClipboardFormatId::ansiText)&&output.contains(ClipboardFormatId::unicodeText))output.remove(ClipboardFormatId::ansiText);
  bool writable=true;for(const auto& item:output.formats())writable=writable&&nativeWritable(item);
  if(writable)return new PayloadDataObject(output);
 }
 return new PayloadDataObject(std::vector<NativeLocalFormat>{{static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"Daste.CardDrag")),{1}}});
}
struct CardDragHooks{
 std::function<bool(POINT)> own;               // over our panel; also draws its drop marker
 std::function<void(POINT)> moved;             // move the tile
 std::function<bool(POINT)> pasteable;         // a refusing window that can take a paste
};
class CardDropSource final:public IDropSource{
 std::atomic<ULONG> refs_{1};CardDragHooks hooks_;
 POINT at_{};DWORD effect_=DROPEFFECT_NONE;bool own_=false,released_=false;
 void track(){POINT p{};if(GetCursorPos(&p)){at_=p;if(hooks_.moved)hooks_.moved(p);own_=hooks_.own&&hooks_.own(p);}}
public:
 explicit CardDropSource(CardDragHooks hooks):hooks_(std::move(hooks)){}
 POINT point()const noexcept{return at_;}
 bool released()const noexcept{return released_;}
 bool own()const noexcept{return own_;}
 DWORD effect()const noexcept{return effect_;}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{
  if(!out)return E_POINTER;*out=nullptr;if(iid!=IID_IUnknown&&iid!=IID_IDropSource)return E_NOINTERFACE;
  *out=static_cast<IDropSource*>(this);AddRef();return S_OK;
 }
 ULONG STDMETHODCALLTYPE AddRef()override{return ++refs_;}
 ULONG STDMETHODCALLTYPE Release()override{const auto n=--refs_;if(!n)delete this;return n;}
 HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape,DWORD keys)override{
  if(escape||(keys&(MK_RBUTTON|MK_MBUTTON)))return DRAGDROP_S_CANCEL;
  track();
  if(keys&MK_LBUTTON)return S_OK;
  released_=true;
  // The program that receives the card may come forward, as after a system drag.
  if(const HWND under=own_?nullptr:WindowFromPoint(at_)){DWORD pid=0;if(GetWindowThreadProcessId(under,&pid)&&pid)AllowSetForegroundWindow(pid);}
  // The panel is not an OLE target: end the drag and let it handle the drop.
  return own_?DRAGDROP_S_CANCEL:DRAGDROP_S_DROP;
 }
 HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD effect)override{
  effect_=effect;
  if(own_||(!(effect&~DROPEFFECT_SCROLL)&&hooks_.pasteable&&hooks_.pasteable(at_))){SetCursor(LoadCursorW(nullptr,IDC_ARROW));return S_OK;}
  return DRAGDROP_S_USEDEFAULTCURSORS;
 }
};
enum class CardDragEnd{cancelled,panel,accepted,refused};
struct CardDragResult{CardDragEnd end=CardDragEnd::cancelled;POINT point{};};
// Copy only: a move could delete the user's own files behind a file clip.
inline CardDragResult runCardDrag(IDataObject* data,CardDragHooks hooks){
 auto* source=new CardDropSource(std::move(hooks));DWORD effect=DROPEFFECT_NONE;
 const HRESULT hr=DoDragDrop(data,source,DROPEFFECT_COPY,&effect);
 CardDragResult out{CardDragEnd::cancelled,source->point()};
 if(source->released()){
  if(source->own())out.end=CardDragEnd::panel;
  else if(hr==DRAGDROP_S_DROP)out.end=(effect|(source->effect()&~DROPEFFECT_SCROLL))?CardDragEnd::accepted:CardDragEnd::refused;
  else if(hr==DRAGDROP_S_CANCEL)out.end=CardDragEnd::refused;
 }
 source->Release();return out;
}
}
