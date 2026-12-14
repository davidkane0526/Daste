#pragma once
#include "../Core/ClipboardPayload.h"
#include "../Sync/PassiveTextFormats.h"
#include <optional>
namespace dk::sync {
inline constexpr std::size_t autoImageLimit=8u*1024u*1024u;
// Prevent the secret invitation itself from entering automatic delivery,
// even if copied from an allowed text editor. Local history is unchanged.
inline bool containsInvitationSecret(const std::vector<std::uint8_t>& bytes)noexcept{
 // DASTE2 direct invitations and DASTE3 relay invitations (which also carry
 // the relay access key).
 for(const char* marker:{"DASTE2|","DASTE3|"}){
  constexpr std::size_t length=7;
  for(std::size_t i=0;i+2*length<=bytes.size();i+=2){
   bool match=true;
   for(std::size_t n=0;n<length;++n)if(bytes[i+2*n]!=static_cast<std::uint8_t>(marker[n])||bytes[i+2*n+1]!=0){match=false;break;}
   if(match)return true;
  }
 }
 return false;
}
inline bool autoImagePayload(const ClipboardPayload& p)noexcept{
 return p.valid()&&p.formatCount()==1&&p.totalBytes()<=autoImageLimit&&(p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::png));
}
// Project a bounded transferable representation. Unicode may accompany ANSI, HTML and RTF
// (common browser/Office copies); Unicode is the fallback; explicitly approved passive HTML/RTF may accompany it. The
// original clip retains all formats. File drops and mixed image/text,
// unknown custom formats or standalone DIBV5 remain denied.
inline std::optional<ClipboardPayload> projectAutoPayload(const ClipboardPayload& p,bool images,bool richText=false){
 if(!p.valid()||p.empty())return {};
 const bool image=p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::png);
 const auto* item=image?(p.find(ClipboardFormatId::dib)?p.find(ClipboardFormatId::dib):p.find(ClipboardFormatId::png)):p.find(ClipboardFormatId::unicodeText);
 if(!item)return {};
 if(image){
  if(!images||item->bytes.size()>autoImageLimit)return {};
  for(const auto& f:p.formats())if(f.format!=ClipboardFormatId::dib&&f.format!=ClipboardFormatId::png&&f.format!=ClipboardFormatId::dibV5)return {};
 }else{
  if(item->bytes.size()>65536||item->encoding!=ClipboardDataEncoding::utf16LittleEndian||!core::validText(item->bytes)||containsInvitationSecret(item->bytes))return {};
  for(const auto& f:p.formats())if(f.format!=ClipboardFormatId::unicodeText&&f.format!=ClipboardFormatId::ansiText&&f.format!=ClipboardFormatId::html&&f.format!=ClipboardFormatId::richText)return {};
 }
 ClipboardPayload result;
 if(result.addCopy(item->format,item->bytes.data(),item->bytes.size(),item->encoding,item->codePage)!=ClipboardPayloadStatus::ok)return {};
 if(!image&&richText&&images){
  for(auto format:{ClipboardFormatId::html,ClipboardFormatId::richText}){
   const auto* companion=p.find(format);if(!companion||companion->bytes.size()>65536)continue;
   const auto& bytes=companion->bytes;
   std::string_view value(reinterpret_cast<const char*>(bytes.data()),bytes.size());
   if(value.find("DASTE2|")!=value.npos||value.find("DASTE3|")!=value.npos||containsInvitationSecret(bytes))continue;
   if(!value.empty()&&value.back()=='\0')value.remove_suffix(1);
   const bool safe=format==ClipboardFormatId::html?
    companion->encoding==ClipboardDataEncoding::htmlClipboard&&passiveClipboardHtml(bytes):
    rich_validation::rtf(bytes)&&dk::safeTextRtf(value);
   if(safe&&result.addCopy(format,bytes.data(),bytes.size(),companion->encoding,companion->codePage)!=ClipboardPayloadStatus::ok)return {};
  }
 }
 return result;
}
inline bool autoRichTextPayload(const ClipboardPayload& p){
 if(p.formatCount()<2||!p.contains(ClipboardFormatId::unicodeText)||(!p.contains(ClipboardFormatId::html)&&!p.contains(ClipboardFormatId::richText)))return false;
 auto checked=projectAutoPayload(p,true,true);return checked&&*checked==p&&admissibleRichPayload(p);
}
}
