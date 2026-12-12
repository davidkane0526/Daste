#pragma once
#include "ApplicationRules.h"
#include "NativeCapturePipeline.h"

namespace dk::rules {
inline std::string sourceBasename(std::string_view source){
 if(!source.starts_with("win32:"))return {};
 source.remove_prefix(6);
 std::string name;
 const bool encoded=source.starts_with("%");
 while(!source.empty()){
  unsigned char c=source.front();
  if(encoded){
   constexpr std::string_view digits="0123456789abcdef";
   if(source.size()<3||c!='%')return {};
   auto hi=digits.find(source[1]),lo=digits.find(source[2]);
   if(hi==digits.npos||lo==digits.npos)return {};
   c=static_cast<unsigned char>(hi*16+lo);source.remove_prefix(3);
  }else source.remove_prefix(1);
  name.push_back(static_cast<char>(c>='A'&&c<='Z'?c+32:c));
 }
 return name;
}

// Inspect the complete Unicode representation before applying format choices.
// A scoped text rule cannot safely admit an unreadable text representation.
inline bool allows(std::u16string_view config,const LocalClipboardRecord& record){
 if(config.empty())return true;
 const auto lines=split(config);
 if(!lines)return false;
 const auto source=sourceBasename(record.source);
 std::vector<ContentPattern> applicable;
 for(const auto& line:*lines)if(!line.empty()){
  auto rule=Exclusion::parse(line);
  if(!rule)return false;
  if(record.uncertainSource||source.empty()||sync::localGlob(rule->app,source))
   applicable.push_back(std::move(rule->pattern));
 }
 if(applicable.empty())return true;
 const auto* item=record.payload.find(ClipboardFormatId::unicodeText);
 if(item&&item->encoding!=ClipboardDataEncoding::utf16LittleEndian)return false;
 const auto* bytes=item?&item->bytes:nullptr;
 bool textual=record.payload.contains(ClipboardFormatId::ansiText)||record.payload.contains(ClipboardFormatId::richText)||record.payload.contains(ClipboardFormatId::html);
 for(const auto& f:record.named){
  if(f.name=="CF_UNICODETEXT"){
   if(bytes&&*bytes!=f.bytes)return false;
   bytes=&f.bytes;
  }
  if(f.name=="CF_TEXT"||f.name=="CF_OEMTEXT"||f.name=="HTML Format"||f.name=="Rich Text Format")textual=true;
 }
 if(!bytes)return !textual&&!record.partial;
 if(bytes->size()<2||bytes->size()%2||bytes->size()>2*1024*1024)return false;
 std::u16string text;
 text.reserve(bytes->size()/2);
 bool terminated=false;
 for(std::size_t i=0;i<bytes->size();i+=2){
  const auto unit=static_cast<char16_t>((*bytes)[i]|((*bytes)[i+1]<<8));
  if(!unit){terminated=true;continue;}
  if(terminated)return false;
  text.push_back(unit);
 }
 if(!terminated)return false;
 std::size_t budget=16*1024*1024;
 for(const auto& pattern:applicable){
  const auto match=pattern.search(text,budget);
  if(!match||*match)return false;
 }
 return true;
}
}
