#pragma once
#include "../Core/ClipboardPayload.h"
#include "../Core/TextModel.h"
#include "../UI/Renderer/DibThumbnail.h"
#include "../UI/Renderer/PreviewContent.h"
#include "../UI/Renderer/ReadableHtml.h"
#include <functional>
namespace dk::standalone {
struct ClipPreview {
 std::u16string text;
 std::string utf8;
 Thumbnail image;
 bool editableText=false;
};
inline constexpr std::size_t previewTextLimit=65536;
inline std::optional<ClipboardPayload> makeEditedText(std::u16string_view text){
 if(text.empty()||text.size()>previewTextLimit)return {};
 std::vector<std::uint8_t> bytes;
 bytes.reserve((text.size()+1)*2);
 for(const char16_t unit:text){
  bytes.push_back(static_cast<std::uint8_t>(unit));
  bytes.push_back(static_cast<std::uint8_t>(unit>>8));
 }
 bytes.insert(bytes.end(),2,0);
 if(!core::validText(bytes))return {};
 ClipboardPayload payload;
 if(payload.add(ClipboardFormatId::unicodeText,std::move(bytes))!=ClipboardPayloadStatus::ok)return {};
 return payload;
}
using ImageDecoder=std::function<Thumbnail(const std::uint8_t*,std::size_t,unsigned)>;
inline ClipPreview makeClipPreview(const ClipboardPayload& payload,const ImageDecoder& png={}){
 ClipPreview out;
 if(const auto* data=payload.find(ClipboardFormatId::png);data&&png)
  out.image=png(data->bytes.data(),data->bytes.size(),480);
 if(!out.image.width)for(auto id:{ClipboardFormatId::dib,ClipboardFormatId::dibV5}){
  if(const auto* data=payload.find(id)){out.image=dibThumbnail(data->bytes.data(),data->bytes.size(),480);if(out.image.width)break;}
 }
 if(out.image.width)return out;
 if(const auto* files=payload.find(ClipboardFormatId::fileDrop)){
  auto list=dropFiles(files->bytes.data(),files->bytes.size());
  for(const auto& name:list.names){if(out.text.size()+name.size()+2>65536)break;if(!out.text.empty())out.text+=u"\r\n";out.text+=name;}
  if(list.truncated)out.text+=u"\r\n[More files]";
  if(!out.text.empty())return out;
 }
 if(const auto* data=payload.find(ClipboardFormatId::unicodeText)){
  const auto& b=data->bytes;bool truncated=false;
  for(std::size_t i=0;i+1<b.size();i+=2){
   const auto c=char16_t(unsigned(b[i])|(unsigned(b[i+1])<<8));if(!c)break;
   if(out.text.size()>=65536){truncated=true;break;}
   if(c>=0xd800&&c<=0xdbff){
    if(i+3<b.size()){
     const auto low=char16_t(unsigned(b[i+2])|(unsigned(b[i+3])<<8));
     if(low>=0xdc00&&low<=0xdfff){if(out.text.size()+2>65536){truncated=true;break;}out.text.push_back(c);out.text.push_back(low);i+=2;continue;}
    }
    out.text.push_back(u'\ufffd');
   }else if(c>=0xdc00&&c<=0xdfff)out.text.push_back(u'\ufffd');
   else out.text.push_back(c);
  }
  if(truncated)out.text+=u"\r\n[Preview truncated]";
  out.editableText=!truncated&&core::validText(b);
  if(!out.text.empty())return out;
 }
 if(const auto* data=payload.find(ClipboardFormatId::html)){
  if(data->bytes.size()<=65536){
   out.utf8=readableHtml(std::string_view(reinterpret_cast<const char*>(data->bytes.data()),data->bytes.size()));
   if(!out.utf8.empty())return out;
  }
 }
 out.text=u"[Preview unavailable for this format]";
 return out;
}
}
