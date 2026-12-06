#pragma once
#include <string>
#include <string_view>
namespace dk {
// Strict, bounded JSON lexical formatting. Never evaluate, convert numbers,
// reorder keys, decode strings, resolve references or discard duplicate keys.
class JsonTextFormatter {
 std::wstring_view input;
 std::size_t pos=0;
 std::wstring out;
 bool pretty;
 static constexpr std::size_t maxOutput=1048576;
 bool append(std::wstring_view v){
  if(v.size()>maxOutput-out.size())return false;
  out.append(v);return true;
 }
 bool emit(wchar_t c){return append(std::wstring_view(&c,1));}
 void ws(){while(pos<input.size()&&(input[pos]==L' '||input[pos]==L'\t'||input[pos]==L'\r'||input[pos]==L'\n'))++pos;}
 bool take(wchar_t c){ws();if(pos>=input.size()||input[pos]!=c)return false;++pos;return true;}
 bool line(unsigned depth){return !pretty||(append(L"\r\n")&&append(std::wstring(depth*2,L' ')));}
 static bool digit(wchar_t c){return c>=L'0'&&c<=L'9';}
 static bool hex(wchar_t c){return digit(c)||(c>=L'a'&&c<=L'f')||(c>=L'A'&&c<=L'F');}
 bool string(){
  ws();if(pos>=input.size()||input[pos]!=L'"')return false;
  const auto begin=pos++;
  while(pos<input.size()){
   const auto c=input[pos++];
   if(c==L'"')return append(input.substr(begin,pos-begin));
   if(c<32)return false;
   if(c!=L'\\')continue;
   if(pos>=input.size())return false;
   const auto escape=input[pos++];
   if(escape==L'u'){
    for(int j=0;j<4;++j)if(pos>=input.size()||!hex(input[pos++]))return false;
   }else if(std::wstring_view(L"\"\\/bfnrt").find(escape)==std::wstring_view::npos)return false;
  }
  return false;
 }
 bool number(){
  const auto begin=pos;
  if(pos<input.size()&&input[pos]==L'-')++pos;
  if(pos>=input.size()||!digit(input[pos]))return false;
  if(input[pos]==L'0')++pos;
  else while(pos<input.size()&&digit(input[pos]))++pos;
  if(pos<input.size()&&input[pos]==L'.'){
   ++pos;const auto first=pos;while(pos<input.size()&&digit(input[pos]))++pos;if(first==pos)return false;
  }
  if(pos<input.size()&&(input[pos]==L'e'||input[pos]==L'E')){
   ++pos;if(pos<input.size()&&(input[pos]==L'+'||input[pos]==L'-'))++pos;
   const auto first=pos;while(pos<input.size()&&digit(input[pos]))++pos;if(first==pos)return false;
  }
  return append(input.substr(begin,pos-begin));
 }
 bool value(unsigned depth){
  ws();if(depth>32||pos>=input.size())return false;
  const auto c=input[pos];
  if(c==L'"')return string();
  if(c==L'{'||c==L'['){
   const bool object=c==L'{';const auto end=object?L'}':L']';
   ++pos;if(!emit(c))return false;
   if(take(end))return emit(end);
   for(;;){
    if(!line(depth+1))return false;
    if(object&&(!string()||!take(L':')||!emit(L':')||(pretty&&!emit(L' '))))return false;
    if(!value(depth+1))return false;
    if(take(end))return line(depth)&&emit(end);
    if(!take(L',')||!emit(L','))return false;
   }
  }
  for(auto word:{std::wstring_view(L"true"),std::wstring_view(L"false"),std::wstring_view(L"null")}){
   if(input.substr(pos,word.size())==word){pos+=word.size();return append(word);}
  }
  return number();
 }
public:
 JsonTextFormatter(std::wstring_view text,bool indent):input(text),pretty(indent){}
 bool run(std::wstring& result){
  if(input.empty()||input.size()>65536||!value(0))return false;
  ws();if(pos!=input.size())return false;
  result=std::move(out);return true;
 }
};
inline bool formatJsonText(std::wstring_view input,bool pretty,std::wstring& output){
 return JsonTextFormatter(input,pretty).run(output);
}
}
