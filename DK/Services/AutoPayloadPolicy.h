#pragma once
#include "../Core/ClipboardPayload.h"
#include <optional>
namespace dk::sync {
inline constexpr std::size_t autoImageLimit=8u*1024u*1024u;
inline bool autoImagePayload(const ClipboardPayload& p)noexcept{
 return p.valid()&&p.formatCount()==1&&p.totalBytes()<=autoImageLimit&&(p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::png));
}
// Deliberately project one format: Unicode with ANSI companion, OR a single
// PNG/DIB with other known bitmap representations. No HTML, RTF, files,
// unknown custom formats or standalone DIBV5. Never transform the local clip.
inline std::optional<ClipboardPayload> projectAutoPayload(const ClipboardPayload& p,bool images){
 if(!p.valid()||p.empty())return {};
 const bool image=p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::png);
 const auto* item=image?(p.find(ClipboardFormatId::dib)?p.find(ClipboardFormatId::dib):p.find(ClipboardFormatId::png)):p.find(ClipboardFormatId::unicodeText);
 if(!item)return {};
 if(image){
  if(!images||item->bytes.size()>autoImageLimit)return {};
  for(const auto& f:p.formats())if(f.format!=ClipboardFormatId::dib&&f.format!=ClipboardFormatId::png&&f.format!=ClipboardFormatId::dibV5)return {};
 }else{
  if(item->bytes.size()>65536||item->encoding!=ClipboardDataEncoding::utf16LittleEndian)return {};
  for(const auto& f:p.formats())
   if(f.format!=ClipboardFormatId::unicodeText&&f.format!=ClipboardFormatId::ansiText&&f.format!=ClipboardFormatId::windowsLocale)return {};
 }
 ClipboardPayload result;
 if(result.addCopy(item->format,item->bytes.data(),item->bytes.size(),item->encoding,item->codePage)!=ClipboardPayloadStatus::ok)return {};
 return result;
}
}
