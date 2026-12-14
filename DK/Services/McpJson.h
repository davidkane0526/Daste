#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace dk::mcp::json {
// This decoder is for bounded, line-framed protocol envelopes only. Do not
// pass an untrusted document to a general evaluator or through SQLite.
// Objects, strings and integer IDs are the only values the broker consumes.
inline constexpr std::size_t maxFrame = 65536;
struct Value {
 enum Kind { missing, object, string, integer, other } kind = missing;
 std::string text;
 std::map<std::string,Value,std::less<>> fields;
 bool is(Kind expected) const noexcept { return kind==expected; }
 bool is(std::string_view s) const noexcept { return kind==string && text==s; }
 const Value& operator[](std::string_view key) const {
  static const Value absent;
  const auto it=fields.find(key);
  return it==fields.end()?absent:it->second;
 }
};

inline std::string quote(std::string_view value) {
 constexpr char hex[]="0123456789abcdef";
 std::string out="\"";
 for(unsigned char c:value) {
  if(c=='"'||c=='\\'){out+='\\';out+=static_cast<char>(c);}
  else if(c<0x20){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
  else out+=static_cast<char>(c);
 }
 return out+'"';
}

class Decoder {
 std::string_view in;
 std::size_t p=0, left=2048;
 struct Invalid {};
 static void check(bool ok) { if(!ok)throw Invalid{}; }
 char peek() const { return p<in.size()?in[p]:'\0'; }
 char next() { check(p<in.size());return in[p++]; }
 bool eat(char c) { if(peek()!=c)return false;++p;return true; }
 void ws() { while(eat(' ')||eat('\t')||eat('\r')||eat('\n')){} }
 bool digit() const { return peek()>='0'&&peek()<='9'; }
 void digits() { check(digit());do{++p;}while(digit()); }
 std::uint32_t hex4() {
  std::uint32_t value=0;
  for(int i=0;i<4;++i) {
   const char c=next();
   int n=c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:-1;
   check(n>=0);value=value*16+static_cast<unsigned>(n);
  }
  return value;
 }
 static void append(std::string& out,std::uint32_t u) {
  check(u<=0x10ffff && (u<0xd800 || u>0xdfff));
  if(u<128){out+=static_cast<char>(u);return;}
  const int count=u<0x800?1:u<0x10000?2:3;
  out+=static_cast<char>((count==1?0xc0:count==2?0xe0:0xf0)|(u>>(6*count)));
  for(int i=count-1;i>=0;--i)out+=static_cast<char>(0x80|((u>>(6*i))&63));
 }
 std::string str() {
  check(eat('"'));
  std::string out;
  while(!eat('"')) {
   const auto c=static_cast<unsigned char>(next());
   check(c>=0x20);
   if(c>=128) {
    check(c>=0xc2 && c<=0xf4);
    const int count=c<0xe0?1:c<0xf0?2:3;
    std::uint32_t u=c & (0x3f>>count);
    for(int i=0;i<count;++i) {
     auto b=static_cast<unsigned char>(next());
     check((b&0xc0)==0x80);u=(u<<6)|(b&63);
    }
    check(u>=(count==1?0x80u:count==2?0x800u:0x10000u));
    append(out,u);
   } else if(c=='\\') {
    const char esc=next();
    if(esc=='u') {
     auto u=hex4();
     if(u>=0xd800 && u<=0xdbff) {
      check(eat('\\')&&eat('u'));const auto low=hex4();
      check(low>=0xdc00 && low<=0xdfff);
      u=0x10000+((u-0xd800)<<10)+(low-0xdc00);
     }
     append(out,u);
    } else {
     constexpr std::string_view tokens="\"\\/bfnrt";
     const auto i=tokens.find(esc);
     check(i!=std::string_view::npos);out+="\"\\/\b\f\n\r\t"[i];
    }
   } else out+=static_cast<char>(c);
  }
  return out;
 }
 Value parse(unsigned depth) {
  check(depth<=24 && left>0);--left;ws();
  Value v;v.kind=Value::other;
  if(eat('{')) {
   v.kind=Value::object;ws();
   if(!eat('}')) {
    do {
     ws();auto key=str();ws();check(eat(':'));
     auto child=parse(depth+1);
     check(v.fields.emplace(std::move(key),std::move(child)).second);
     ws();
    }while(eat(','));
    check(eat('}'));
   }
  } else if(eat('[')) {
   ws();if(!eat(']')) {
    do {parse(depth+1);ws();}while(eat(','));
    check(eat(']'));
   }
  } else if(peek()=='"') {v.kind=Value::string;v.text=str();}
  else if(in.substr(p,4)=="true"||in.substr(p,4)=="null")p+=4;
  else if(in.substr(p,5)=="false")p+=5;
  else {
   const auto begin=p;eat('-');
   if(!eat('0'))digits();
   bool integer=true;
   if(eat('.')){digits();integer=false;}
   if(eat('e')||eat('E')){if(!eat('+'))eat('-');digits();integer=false;}
   if(integer){v.kind=Value::integer;v.text=in.substr(begin,p-begin);}
  }
  return v;
 }
public:
 explicit Decoder(std::string_view line):in(line){}
 bool decode(Value& value) {
  if(in.size()>maxFrame)return false;
  try{value=parse(0);ws();return p==in.size();}
  catch(const Invalid&){return false;}
 }
};
}
