#pragma once
#include "ClipboardLoadPort.h"
#include "ClipboardPayloadWriter.h"
namespace dk {
// A history provider returns owned payloads. Missing/unavailable and
// unsupported are explicit; no silent conversion or legacy fallback.
struct HistoryPayloadResult{
 ClipboardLoadStatus status=ClipboardLoadStatus::failed;
 ClipboardPayload payload;
};
class IHistoryPayloadSource{
public:
 virtual ~IHistoryPayloadSource()=default;
 virtual HistoryPayloadResult readPayload(ClipId)=0;
};
// Candidate native backend building block. Multi-copy/script composition
// is not implemented: reject it before touching the system clipboard.
class PayloadClipboardLoader final:public IClipboardLoadPort{
 IHistoryPayloadSource& source_;IClipboardPayloadWriter& writer_;
 ClipboardLoadResult loadValidated(const ClipboardLoadRequest& request)noexcept override{
  using L=ClipboardLoadStatus;using W=ClipboardWriteStatus;
  if(request.ids.size()!=1)return {L::unsupported};
  try{
   auto read=source_.readPayload(request.ids.front());
   if(read.status!=L::loaded)return {read.status};
   if(!read.payload.valid()||read.payload.empty())return {L::failed};
   if(request.mode==PasteMode::PlainText){
    const auto* text=read.payload.find(ClipboardFormatId::unicodeText);
    if(!text)return {L::unsupported};
    ClipboardPayload plain;
    if(plain.addCopy(text->format,text->bytes.data(),text->bytes.size(),text->encoding,text->codePage)!=ClipboardPayloadStatus::ok)return {L::failed};
    read.payload=std::move(plain);
   }
   switch(writer_.write(read.payload).status){
    case W::written:return {L::loaded};case W::unsupported:return {L::unsupported};
    case W::permissionDenied:return {L::permissionDenied};case W::unavailable:return {L::unavailable};
    default:return {L::failed};
   }
  }catch(...){return {L::failed};}
 }
public:
 PayloadClipboardLoader(IHistoryPayloadSource& source,IClipboardPayloadWriter& writer):source_(source),writer_(writer){}
};
}
