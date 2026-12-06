#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "JsonTextFormatter.h"
namespace dk {
struct FileList{std::vector<std::u16string> names;bool truncated=false;};
// DROPFILES is a 20-byte little-endian header followed by double-NUL UTF-16 paths.
// Never resolve, stat, open or extract icons from paths (including UNC paths).
inline FileList dropFiles(const std::uint8_t* data,std::size_t size){
 FileList out;
 if(!data||size<24||size>65536)return out;
 auto u32=[&](std::size_t p){return std::uint32_t(data[p])|(std::uint32_t(data[p+1])<<8)|(std::uint32_t(data[p+2])<<16)|(std::uint32_t(data[p+3])<<24);};
 auto p=std::size_t(u32(0));if(p<20||p>size-4||p%2||u32(16)==0||(size-p)%2)return {};
 std::u16string path;bool terminated=false;
 for(;p+1<size;p+=2){
   auto c=char16_t(unsigned(data[p])|(unsigned(data[p+1])<<8));
   if(!c){if(path.empty()){terminated=true;break;}if(out.names.size()<128)out.names.push_back(std::move(path));else out.truncated=true;path.clear();continue;}
   if(c<32||c==127)return {};
   if(c>=0xd800&&c<=0xdbff){if(p+3>=size)return {};auto next=char16_t(unsigned(data[p+2])|(unsigned(data[p+3])<<8));if(next<0xdc00||next>0xdfff)return {};path.push_back(c);path.push_back(next);p+=2;}
   else if(c>=0xdc00&&c<=0xdfff)return {};
   else path.push_back(c);
 }
 if(!terminated)return {};
 return out;
}
// Explicit local transformations, never automatic storage or transmission.
// Preserve non-ASCII text and surrogate pairs; do not infer that masking
// digits alone removes all sensitive information.
enum class TextTransform{trim=5,upper=6,lower=7,maskDigits=8};
inline std::wstring transformSelection(std::wstring_view value,TextTransform mode){
 auto space=[](wchar_t c){return c==L' '||c==L'\t'||c==L'\r'||c==L'\n';};
 if(mode==TextTransform::trim){
  while(!value.empty()&&space(value.front()))value.remove_prefix(1);
  while(!value.empty()&&space(value.back()))value.remove_suffix(1);
 }
 std::wstring result(value);
 for(auto& c:result){
  if(mode==TextTransform::upper&&c>=L'a'&&c<=L'z')c=wchar_t(c-L'a'+L'A');
  else if(mode==TextTransform::lower&&c>=L'A'&&c<=L'Z')c=wchar_t(c-L'A'+L'a');
  else if(mode==TextTransform::maskDigits&&((c>=L'0'&&c<=L'9')||(c>=0xff10&&c<=0xff19)))c=L'*';
 }
 return result;
}
struct CodeSpan{unsigned start,length;bool comment;};
// Conservative lexical accent only. No parser, execution, network or language autodetection.
inline std::vector<CodeSpan> codeSpans(std::wstring_view text){
 std::vector<CodeSpan> out;
 auto word=[](wchar_t c){return (c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'_';};
 constexpr std::wstring_view keys[]={L"def",L"class",L"return",L"if",L"else",L"for",L"while",L"import",L"from",L"const",L"function",L"let",L"var",L"int",L"void",L"auto",L"SELECT",L"FROM",L"WHERE",L"select",L"from",L"where",L"true",L"false",L"None",L"nullptr"};
 const auto size=(text.size()>8192?8192:text.size());
 for(std::size_t i=0;i<size&&out.size()<128;){
   auto c=text[i];
   if(c==L'\''||c==L'"'){auto quote=c;++i;while(i<size&&text[i]!=L'\n'){if(text[i]==L'\\'&&i+1<size){i+=2;continue;}if(text[i++]==quote)break;}continue;}
   if((c==L'#'&&text.substr(i,8)!=L"#include")||(c==L'/'&&i+1<size&&text[i+1]==L'/')){auto begin=i;while(i<size&&text[i]!=L'\n')++i;out.push_back({static_cast<unsigned>(begin),static_cast<unsigned>(i-begin),true});continue;}
   if(!word(c)){++i;continue;}
   auto begin=i;while(i<size&&word(text[i]))++i;auto token=text.substr(begin,i-begin);
   for(auto k:keys)if(token==k){out.push_back({static_cast<unsigned>(begin),static_cast<unsigned>(i-begin),false});break;}
 }
 return out;
}
}
