#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "JsonTextFormatter.h"
#include "../../Core/FileDrop.h"
namespace dk {
// Explicit local transformations, never automatic storage or transmission.
// Preserve non-ASCII text and surrogate pairs; do not infer that masking
// digits alone removes all sensitive information.
enum class TextTransform{trim=5,upper=6,lower=7,maskDigits=8,titleCase=14,singleLine=15,slugify=16,posixPath=17};
inline std::wstring transformSelection(std::wstring_view value,TextTransform mode){
 auto space=[](wchar_t c){return c==L' '||c==L'\t'||c==L'\r'||c==L'\n';};
 if(mode==TextTransform::trim||mode==TextTransform::singleLine||mode==TextTransform::slugify){
  while(!value.empty()&&space(value.front()))value.remove_prefix(1);
  while(!value.empty()&&space(value.back()))value.remove_suffix(1);
 }
 if(mode==TextTransform::singleLine){
  std::wstring out;out.reserve(value.size());
  bool prevBreak=false;
  for(wchar_t c:value){
   if(c==L'\r'||c==L'\n'){if(!prevBreak&&!out.empty()&&out.back()!=L' ')out.push_back(L' ');prevBreak=true;}
   else{prevBreak=false;out.push_back(c);}
  }
  return out;
 }
 if(mode==TextTransform::slugify){
  std::wstring out;out.reserve(value.size());
  bool dash=false;
  for(wchar_t c:value){
   if(c>=L'A'&&c<=L'Z')c=wchar_t(c-L'A'+L'a');
   if((c>=L'a'&&c<=L'z')||(c>=L'0'&&c<=L'9')||(c>=0x80&&c!=0x3000)){out.push_back(c);dash=false;}
   else if(!out.empty()&&!dash){out.push_back(L'-');dash=true;}
  }
  if(!out.empty()&&out.back()==L'-')out.pop_back();
  return out;
 }
 std::wstring result(value);
 bool wordBoundary=true;
 for(auto& c:result){
  if(mode==TextTransform::upper&&c>=L'a'&&c<=L'z')c=wchar_t(c-L'a'+L'A');
  else if(mode==TextTransform::lower&&c>=L'A'&&c<=L'Z')c=wchar_t(c-L'A'+L'a');
  else if(mode==TextTransform::maskDigits&&((c>=L'0'&&c<=L'9')||(c>=0xff10&&c<=0xff19)))c=L'*';
  else if(mode==TextTransform::posixPath&&c==L'\\')c=L'/';
  else if(mode==TextTransform::titleCase){
   const bool alpha=(c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z');
   if(alpha){
    if(wordBoundary&&c>=L'a'&&c<=L'z')c=wchar_t(c-L'a'+L'A');
    else if(!wordBoundary&&c>=L'A'&&c<=L'Z')c=wchar_t(c-L'A'+L'a');
    wordBoundary=false;
   }else wordBoundary=!(c>=L'0'&&c<=L'9')&&c!=L'\'';
  }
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
enum class ReadingStyle{heading,code,keyword,comment};
struct ReadingSpan{unsigned start,length;ReadingStyle style;unsigned level=0;};
struct ReadingView{std::wstring text;std::vector<ReadingSpan> spans;};
// Render a small safe Markdown block subset. No HTML engine, link activation,
// external resources, filesystem access or code execution. CR is the native
// RichEdit paragraph separator, so formatting ranges use its actual indices.
inline ReadingView makeReadingView(std::wstring_view source,bool markdown){
 ReadingView view;if(source.size()>65536)return view;
 bool fenced=false;
 for(std::size_t pos=0;pos<source.size();){
  auto end=source.find_first_of(L"\r\n",pos);if(end==source.npos)end=source.size();
  auto line=source.substr(pos,end-pos);bool newline=end<source.size();
  pos=end;if(newline){if(source[pos++]==L'\r'&&pos<source.size()&&source[pos]==L'\n')++pos;}
  if(markdown&&line.substr(0,3)==L"\x60\x60\x60"){fenced=!fenced;continue;}
  unsigned level=0;
  if(markdown&&!fenced){
   while(level<6&&level<line.size()&&line[level]==L'#')++level;
   if(level&&level<line.size()&&line[level]==L' ')line.remove_prefix(level+1);else level=0;
  }
  const auto start=static_cast<unsigned>(view.text.size());
  if(markdown&&!fenced&&!level&&line.size()>=2&&(line[0]==L'-'||line[0]==L'*'||line[0]==L'+')&&line[1]==L' '){view.text+=L"\u2022 ";line.remove_prefix(2);}
  view.text.append(line);
  const auto length=static_cast<unsigned>(view.text.size())-start;
  if(length&&view.spans.size()<2048){
   if(level)view.spans.push_back({start,length,ReadingStyle::heading,level});
   else if(fenced||!markdown){
    view.spans.push_back({start,length,ReadingStyle::code,0});
    for(auto span:codeSpans(line)){
     if(view.spans.size()>=2048)break;
     view.spans.push_back({start+span.start,span.length,span.comment?ReadingStyle::comment:ReadingStyle::keyword,0});
    }
   }
  }
  if(newline)view.text+=L'\r';
 }
 return view;
}

}
