#pragma once
#include "TextWire.h"
#include <algorithm>
#include <string_view>

namespace dk::sync {
// Conservative native-format admission policy for quarantine. This is not an
// image decoder, HTML sanitizer or RTF renderer. Unsupported variants fail
// closed. No content is executed/rendered by the receiving service.
namespace rich_validation {
using B=std::span<const std::uint8_t>;
inline std::uint32_t le(B b,std::size_t p,unsigned n){
 std::uint32_t v=0;for(unsigned i=0;i<n;++i)v|=std::uint32_t(b[p+i])<<(8*i);return v;
}
inline std::uint32_t be(B b,std::size_t p){return static_cast<std::uint32_t>(wire::get(b,p,4));}
inline bool dimensions(std::uint32_t w,std::uint32_t h){
 return w&&h&&w<=8192&&h<=8192&&std::uint64_t(w)*h<=16u*1024u*1024u;
}
inline std::uint32_t crc(B b){
 std::uint32_t c=0xffffffffu;for(auto v:b){c^=v;for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320u:0u);}return ~c;
}
inline bool png(B b){
 static constexpr std::uint8_t sig[]={137,80,78,71,13,10,26,10};
 if(b.size()<45||!std::equal(std::begin(sig),std::end(sig),b.begin()))return false;
 std::size_t p=8;bool ihdr=false,idat=false,idatEnded=false;unsigned count=0;
 while(p<b.size()){
  if(++count>4096||b.size()-p<12)return false;
  const auto n=be(b,p);if(n>b.size()-p-12)return false;
  auto type=std::string_view(reinterpret_cast<const char*>(b.data()+p+4),4);
  for(char c:type)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')))return false;
  if(type[2]>='a'&&type[2]<='z')return false;
  if(crc(b.subspan(p+4,4+std::size_t(n)))!=be(b,p+8+n))return false;
  auto d=b.subspan(p+8,n);
  if(!ihdr){
   if(type!="IHDR"||n!=13||!dimensions(be(d,0),be(d,4))||d[8]!=8||
      (d[9]!=2&&d[9]!=6)||d[10]||d[11]||d[12])return false;
   ihdr=true;
  }else if(type=="IDAT"){
   if(idatEnded||!n)return false;idat=true;
  }else if(type=="IEND")return idat&&n==0&&p+12==b.size();
  else{
   // No APNG, embedded profiles, text chunks or unknown critical chunks in
   // the initial supported subset; allow only bounded common color metadata.
   if(type=="sRGB"){if(n!=1||d[0]>3)return false;}
   else if(type=="gAMA"){if(n!=4||!be(d,0))return false;}
   else if(type=="pHYs"){if(n!=9||d[8]>1)return false;}
   else return false;
   if(idat)idatEnded=true;
  }
  p+=12+std::size_t(n);
 }
 return false;
}
inline bool dib(B b){
 if(b.size()<40||le(b,0,4)!=40)return false;
 const auto w=le(b,4,4),rawHeight=le(b,8,4);
 const auto h=(rawHeight&0x80000000u)?0u-rawHeight:rawHeight;
 const auto depth=le(b,14,2);
 if(!dimensions(w,h)||le(b,12,2)!=1||(depth!=24&&depth!=32)||
    le(b,16,4)!=0||le(b,32,4)!=0||le(b,36,4)!=0)return false;
 const auto stride=((std::uint64_t(w)*depth+31)/32)*4;
 const auto size=stride*h,declared=std::uint64_t(le(b,20,4));
 return (!declared||declared==size)&&size==b.size()-40;
}
inline bool utf8(B b){
 for(std::size_t i=0;i<b.size();){
  auto c=b[i++];if(!c)return false;if(c<128)continue;
  unsigned n=0;std::uint32_t v=0,min=0;
  if(c>=0xc2&&c<=0xdf){n=1;v=c&31;min=128;}
  else if(c>=0xe0&&c<=0xef){n=2;v=c&15;min=2048;}
  else if(c>=0xf0&&c<=0xf4){n=3;v=c&7;min=65536;}
  else return false;
  if(n>b.size()-i)return false;
  while(n--){auto d=b[i++];if((d&0xc0)!=0x80)return false;v=(v<<6)|(d&63);}
  if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;
 }
 return true;
}
inline bool html(B b){
 if(b.size()>2u*1024u*1024u||b.empty())return false;
 if(!b.back())b=b.first(b.size()-1);
 if(b.empty()||!utf8(b))return false;
 std::string_view s(reinterpret_cast<const char*>(b.data()),b.size());
 if(s.rfind("Version:",0)!=0)return false;
 const auto head=s.substr(0,(std::min)(s.size(),std::size_t(4096)));
 auto offset=[&](std::string_view name)->std::optional<std::size_t>{
  auto p=head.find(name);if(p==head.npos||(p&&head[p-1]!='\n'))return {};
  p+=name.size();std::size_t value=0,digits=0;
  while(p<head.size()&&head[p]>='0'&&head[p]<='9'){
   if(++digits>10||value>b.size()/10)return {};
   value=value*10+static_cast<unsigned>(head[p++]-'0');
  }
  if(!digits||p==head.size()||(head[p]!='\r'&&head[p]!='\n')||value>b.size())return {};
  return value;
 };
 const auto a=offset("StartHTML:"),z=offset("EndHTML:"),c=offset("StartFragment:"),d=offset("EndFragment:");
 if(!a||!z||!c||!d||!*a||*a>*c||*c>=*d||*d>*z||*z>b.size())return false;
 for(auto name:{"StartHTML:","EndHTML:","StartFragment:","EndFragment:"}){
  const auto p=head.find(name);if(p>=*a)return false;
  const auto e=head.find('\n',p);if(e==head.npos||e>=*a)return false;
 }
 return utf8(b.subspan(*c,*d-*c));
}
inline bool rtf(B b){
 if(b.empty()||b.size()>2u*1024u*1024u)return false;
 if(!b.back())b=b.first(b.size()-1);
 std::string_view s(reinterpret_cast<const char*>(b.data()),b.size());
 if(s.rfind("{\\rtf1",0)!=0||s.back()!='}')return false;
 int depth=0;
 for(std::size_t i=0;i<s.size();++i){
  const unsigned char c=s[i];if(!c||c>=128)return false;
  if(c=='{'){if(++depth>128)return false;}
  else if(c=='}'){if(--depth<0||(!depth&&i+1!=s.size()))return false;}
  else if(c=='\\'){
   if(++i>=s.size())return false;
   const char t=s[i];
   if((t>='a'&&t<='z')||(t>='A'&&t<='Z')){
    const auto start=i;
    while(i+1<s.size()&&((s[i+1]>='a'&&s[i+1]<='z')||(s[i+1]>='A'&&s[i+1]<='Z')))++i;
    std::string word(s.substr(start,i-start+1));if(word.size()>64)return false;
    for(auto& x:word)if(x>='A'&&x<='Z')x=char(x+32);
    if(word=="bin"||word=="object"||word=="objdata"||word=="pict"||word=="field"||word=="filetbl"||word=="datastore")return false;
   }else if(t=='\''){
    auto hex=[](char x){return (x>='0'&&x<='9')||(x>='a'&&x<='f')||(x>='A'&&x<='F');};
    if(i+2>=s.size()||!hex(s[i+1])||!hex(s[i+2]))return false;i+=2;
   }
  }
 }
 return depth==0;
}
}
inline bool admissibleRichPayload(const ClipboardPayload& payload){
 using namespace rich_validation;
 if(!payload.valid()||payload.empty())return false;
 for(const auto& item:payload.formats()){
  const B b(item.bytes);
  switch(item.format){
   case ClipboardFormatId::unicodeText:
    if(item.encoding!=ClipboardDataEncoding::utf16LittleEndian||!core::validText(b))return false;break;
   case ClipboardFormatId::png:if(!png(b))return false;break;
   case ClipboardFormatId::dib:if(!dib(b))return false;break;
   case ClipboardFormatId::html:
    if(item.encoding!=ClipboardDataEncoding::htmlClipboard||!html(b))return false;break;
   case ClipboardFormatId::richText:if(!rtf(b))return false;break;
   default:return false;
  }
 }
 return true;
}
inline bool admissibleRichEnvelope(const wire::Bytes& bytes){
 if(bytes.size()>wire::maxPayload)return false;
 const auto payload=decodeClip(bytes);return payload&&admissibleRichPayload(*payload);
}
}
