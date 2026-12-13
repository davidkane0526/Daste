#pragma once
#include "../Sync/PassiveTextFormats.h"
#include "../UI/Renderer/SafeTextRtf.h"
#include <functional>

namespace dk::sync {
// History admission is intentionally narrower than quarantine. Only passive,
// attribute-free HTML, the existing allowlisted text RTF, and decoded PNG.
// Preserve admitted native bytes; never execute or rewrite arbitrary markup.
using PngDecodeCheck=std::function<bool(const wire::Bytes&)>;
inline bool safeHistoryPayload(const ClipboardPayload& payload,const PngDecodeCheck& pngCheck={}){
 if(!admissibleRichPayload(payload))return false;
 for(const auto& item:payload.formats()){
  if(item.format==ClipboardFormatId::png){
   if(!pngCheck||!pngCheck(item.bytes))return false;
  }else if(item.format==ClipboardFormatId::html){
   if(!passiveClipboardHtml(item.bytes))return false;
  }else if(item.format==ClipboardFormatId::richText){
   auto s=std::string_view(reinterpret_cast<const char*>(item.bytes.data()),item.bytes.size());
   if(!s.empty()&&s.back()=='\0')s.remove_suffix(1);
   if(!safeTextRtf(s))return false;
  }
 }
 return true;
}
inline const char* nativeHistoryFormat(ClipboardFormatId f){
 switch(f){
 case ClipboardFormatId::unicodeText:return "CF_UNICODETEXT";
 case ClipboardFormatId::dib:return "CF_DIB";
 case ClipboardFormatId::png:return "PNG";
 case ClipboardFormatId::richText:return "Rich Text Format";
 case ClipboardFormatId::html:return "HTML Format";
 default:return nullptr;
 }
}
}
