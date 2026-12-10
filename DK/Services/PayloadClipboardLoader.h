#pragma once
#include "ClipboardLoadPort.h"
#include "ClipboardPayloadWriter.h"
#include <optional>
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
 // nullopt means this record uses the portable payload; present empty means denied.
 virtual std::optional<LocalNamedFormats> readLocalNamed(ClipId){return std::nullopt;}
 // Explicit plain-text requests may select only the stored Unicode representation.
 virtual HistoryPayloadResult readPlainPayload(ClipId id){return readPayload(id);}
};
// Native backend loading: explicit multi-selection plain text only.
// Original multi-format composition and scripts remain unsupported.
class PayloadClipboardLoader final:public IClipboardLoadPort{
 IHistoryPayloadSource& source_;IClipboardPayloadWriter& writer_;
 static ClipboardLoadResult translate(ClipboardWriteStatus status)noexcept{
  using L=ClipboardLoadStatus;using W=ClipboardWriteStatus;
  switch(status){case W::written:return {L::loaded};case W::unsupported:return {L::unsupported};case W::permissionDenied:return {L::permissionDenied};case W::unavailable:return {L::unavailable};default:return {L::failed};}
 }
 ClipboardLoadResult loadValidated(const ClipboardLoadRequest& request)noexcept override{
  using L=ClipboardLoadStatus;
  if(request.ids.size()!=1&&request.mode!=PasteMode::PlainText)return {L::unsupported};
  try{
   if(request.ids.size()>1){
    ClipboardPayload combined;std::vector<std::uint8_t> bytes;
    for(auto id:request.ids){
     auto read=source_.readPlainPayload(id);if(read.status!=L::loaded)return {read.status};
     const auto* text=read.payload.find(ClipboardFormatId::unicodeText);if(!text||text->bytes.size()<2||text->bytes.size()%2||text->bytes[text->bytes.size()-1]||text->bytes[text->bytes.size()-2])return {L::unsupported};
     const auto n=text->bytes.size()-2;if(n>ClipboardPayload::maxBytes-6||bytes.size()>ClipboardPayload::maxBytes-6-n)return {L::unsupported};
     if(!bytes.empty())bytes.insert(bytes.end(),{13,0,10,0});bytes.insert(bytes.end(),text->bytes.begin(),text->bytes.end()-2);
    }
    bytes.insert(bytes.end(),{0,0});if(combined.add(ClipboardFormatId::unicodeText,std::move(bytes))!=ClipboardPayloadStatus::ok)return {L::failed};
    return translate(writer_.write(combined).status);
   }
   if(request.mode==PasteMode::Original){
    auto named=source_.readLocalNamed(request.ids.front());
    if(named){if(!validLocalNamedFormats(*named))return {L::unsupported};return translate(writer_.writeLocalNamed(*named).status);}
   }
   auto read=request.mode==PasteMode::PlainText?source_.readPlainPayload(request.ids.front()):source_.readPayload(request.ids.front());
   if(read.status!=L::loaded)return {read.status};
   if(!read.payload.valid()||read.payload.empty())return {L::failed};
   if(request.mode==PasteMode::PlainText){
    const auto* text=read.payload.find(ClipboardFormatId::unicodeText);
    if(!text)return {L::unsupported};
    ClipboardPayload plain;
    if(plain.addCopy(text->format,text->bytes.data(),text->bytes.size(),text->encoding,text->codePage)!=ClipboardPayloadStatus::ok)return {L::failed};
    read.payload=std::move(plain);
   }
   return translate(writer_.write(read.payload).status);
  }catch(...){return {L::failed};}
 }
public:
 PayloadClipboardLoader(IHistoryPayloadSource& source,IClipboardPayloadWriter& writer):source_(source),writer_(writer){}
};
}
