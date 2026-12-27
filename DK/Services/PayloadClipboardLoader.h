#pragma once
#include "ClipboardLoadPort.h"
#include "ClipboardPayloadWriter.h"
#include "MultiFileDrop.h"
#include "RichClipboardCompose.h"
#include <optional>
#include <algorithm>
#include <stdexcept>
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
 // A marked partial archive can contain legacy formats kept for inspection only.
 virtual std::optional<LocalNamedFormats> readPasteFormats(ClipId id){return readLocalNamed(id);}
 // Explicit plain-text requests may select only the stored Unicode representation.
 virtual HistoryPayloadResult readPlainPayload(ClipId id){return readPayload(id);}
 virtual HistoryPayloadResult readCompositionPayload(ClipId id){return readPayload(id);}
 // ANSI DROPFILES uses the originating system's ANSI code page; only a platform adapter may decode it.
 virtual std::optional<std::u16string> decodeAnsiFileDropName(std::string_view){return std::nullopt;}
 virtual void saveCombined(const ClipboardPayload&){}
};
// Native backend loading: single original formats and multi-selection
// text, file drops, HTML and bounded text RTF. Scripts remain unsupported.
class PayloadClipboardLoader final:public IClipboardLoadPort{
 IHistoryPayloadSource& source_;IClipboardPayloadWriter& writer_;
 std::u16string separator_;bool reverse_=false,save_=false;
 static ClipboardLoadResult translate(ClipboardWriteStatus status)noexcept{
  using L=ClipboardLoadStatus;using W=ClipboardWriteStatus;
  switch(status){case W::written:return {L::loaded};case W::unsupported:return {L::unsupported};case W::permissionDenied:return {L::permissionDenied};case W::unavailable:return {L::unavailable};default:return {L::failed};}
 }
 ClipboardLoadResult loadValidated(const ClipboardLoadRequest& request)noexcept override{
  using L=ClipboardLoadStatus;

  try{
   if(request.ids.size()>1){
    ClipboardPayload combined;std::vector<std::uint8_t> bytes;
    auto ids=request.ids;if(reverse_)std::reverse(ids.begin(),ids.end());bool first=true;
    if(request.mode==PasteMode::Original){
     // Ditto CClipIDs::GetTypes intersects formats common to all entries.
     // Preserve file lists; rich-text composition needs its own aggregator
     // and must not silently be advertised as original rich paste.
     bool allFiles=true,allText=true,allRich=true,allHtml=true;
     std::vector<std::vector<std::uint8_t>> files,rich,html;
     std::size_t collected=0;
     for(auto id:ids){
      auto read=source_.readCompositionPayload(id);if(read.status!=L::loaded)return {read.status};
      const auto* drop=read.payload.find(ClipboardFormatId::fileDrop);
      allFiles=allFiles&&drop;if(drop)files.push_back(drop->bytes);
      allText=allText&&read.payload.contains(ClipboardFormatId::unicodeText);
      const auto* r=read.payload.find(ClipboardFormatId::richText);const auto* h=read.payload.find(ClipboardFormatId::html);
      allRich=allRich&&r;allHtml=allHtml&&h;
      if(read.payload.totalBytes()>ClipboardPayload::maxBytes-collected)return {L::unsupported};collected+=read.payload.totalBytes();
      if(r)rich.push_back(r->bytes);if(h)html.push_back(h->bytes);
     }
     if(allRich){auto data=composeTextRtf(rich,separator_);if(!data||combined.add(ClipboardFormatId::richText,std::move(*data))!=ClipboardPayloadStatus::ok)return {L::unsupported};}
     if(allHtml){auto data=composeHtml(html,separator_);if(!data||combined.add(ClipboardFormatId::html,std::move(*data))!=ClipboardPayloadStatus::ok)return {L::unsupported};}
     if(allFiles){
      auto joined=composeMixedFileDrops(files,[&](std::string_view name){return source_.decodeAnsiFileDropName(name);});if(!joined)return {L::unsupported};
      if(combined.add(ClipboardFormatId::fileDrop,std::move(*joined))!=ClipboardPayloadStatus::ok)return {L::failed};
     }
     if(!allText){if(combined.empty())return {L::unsupported};auto result=translate(writer_.write(combined).status);if(result.loaded()&&save_)try{source_.saveCombined(combined);}catch(...){}return result;}
    }
    for(auto id:ids){
     auto read=source_.readPlainPayload(id);if(read.status!=L::loaded)return {read.status};
     const auto* text=read.payload.find(ClipboardFormatId::unicodeText);if(!text||text->bytes.size()<2||text->bytes.size()%2||text->bytes[text->bytes.size()-1]||text->bytes[text->bytes.size()-2])return {L::unsupported};
     std::size_t n=0;while(n+1<text->bytes.size()&&(text->bytes[n]||text->bytes[n+1]))n+=2;
     const auto sep=first?0:separator_.size()*2;
     if(n>ClipboardPayload::maxBytes-2||sep>ClipboardPayload::maxBytes-2-n||bytes.size()>ClipboardPayload::maxBytes-2-n-sep)return {L::unsupported};
     if(!first)for(auto c:separator_){bytes.push_back(static_cast<std::uint8_t>(c));bytes.push_back(static_cast<std::uint8_t>(c>>8));}
     first=false;bytes.insert(bytes.end(),text->bytes.begin(),text->bytes.begin()+n);
    }
    bytes.insert(bytes.end(),{0,0});if(combined.add(ClipboardFormatId::unicodeText,std::move(bytes))!=ClipboardPayloadStatus::ok)return {L::failed};
    auto result=translate(writer_.write(combined).status);if(result.loaded()&&save_)try{source_.saveCombined(combined);}catch(...){}return result;
   }
   if(request.mode==PasteMode::Original){
    auto named=source_.readPasteFormats(request.ids.front());
    if(named){if(!validLocalNamedFormats(*named))return {L::unsupported};return translate(writer_.consumeLocalNamed(std::move(*named)).status);}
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
 PayloadClipboardLoader(IHistoryPayloadSource& source,IClipboardPayloadWriter& writer,std::u16string separator=u"\r\n",bool reverse=false,bool save=false):source_(source),writer_(writer),separator_(std::move(separator)),reverse_(reverse),save_(save){if(separator_.size()>2048)throw std::invalid_argument("separator too long");}
};
}
