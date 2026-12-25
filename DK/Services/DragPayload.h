#pragma once
#include "PayloadClipboardLoader.h"
namespace dk {
// Owned bytes for one drag. The clipboard is never read or replaced.
struct DragPayload{
 ClipboardPayload payload;
 LocalNamedFormats named;
 bool empty()const noexcept{return payload.empty()&&named.empty();}
};
// Runs the ordinary paste loader but keeps the result instead of publishing it.
class DragPayloadCollector final:public IClipboardPayloadWriter{
public:
 DragPayload value;
 ClipboardWriteResult writeLocalNamed(const LocalNamedFormats& formats)noexcept override{
  try{value.named=formats;return {ClipboardWriteStatus::written};}catch(...){return {ClipboardWriteStatus::failed};}
 }
private:
 ClipboardWriteResult writeValid(const ClipboardPayload& payload)noexcept override{
  try{value.payload=payload;return {ClipboardWriteStatus::written};}catch(...){return {ClipboardWriteStatus::failed};}
 }
};
// Same formats as a paste; mixed selections without a common original
// format fall back to plain text. A drag never saves a combined clip.
inline DragPayload loadDragPayload(IHistoryPayloadSource& source,const std::vector<ClipId>& ids,std::u16string separator,bool reverse){
 if(ids.empty())return {};
 DragPayloadCollector out;
 PayloadClipboardLoader loader(source,out,std::move(separator),reverse,false);
 if(!loader.load({ids,PasteMode::Original}).loaded()){
  out.value={};
  if(!loader.load({ids,PasteMode::PlainText}).loaded())return {};
 }
 return std::move(out.value);
}
}
