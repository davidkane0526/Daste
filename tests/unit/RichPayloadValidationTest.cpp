#include "RichPayloadValidation.h"
#include <cassert>
#include <cstdio>
using namespace dk;
using namespace dk::sync;
int main(){
 using namespace rich_validation;
 std::vector<std::uint8_t> dibBytes(44,0);dibBytes[0]=40;dibBytes[4]=1;dibBytes[8]=1;dibBytes[12]=1;dibBytes[14]=24;
 assert(dib(dibBytes));auto bad=dibBytes;bad[4]=2;assert(!dib(bad));bad=dibBytes;bad[16]=1;assert(!dib(bad));
 const std::string goodRtf="{\\rtf1 hello \\u20013?}";
 const std::string badRtf="{\\rtf1{\\object forbidden}}";
 auto bytes=[](const std::string& s){return wire::Bytes(s.begin(),s.end());};
 assert(rtf(bytes(goodRtf))&&!rtf(bytes(badRtf)));assert(!rtf(bytes("{\\rtf1 unclosed")));
 const std::string body="<html><body><!--StartFragment--><p>x</p><!--EndFragment--></body></html>";
 auto make=[&](int a,int z,int c,int d){
  char buf[256]{};std::snprintf(buf,sizeof(buf),"Version:1.0\r\nStartHTML:%010d\r\nEndHTML:%010d\r\nStartFragment:%010d\r\nEndFragment:%010d\r\n",a,z,c,d);return std::string(buf);
 };
 const auto a=static_cast<int>(make(0,0,0,0).size()),c=a+static_cast<int>(body.find("<p>")),d=a+static_cast<int>(body.find("</p>"))+4,z=a+static_cast<int>(body.size());
 auto htmlBytes=bytes(make(a,z,c,d)+body);assert(html(htmlBytes));assert(!html(bytes(make(a,z,c,z+1)+body)));
 ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 assert(p.add(ClipboardFormatId::dib,std::move(dibBytes))==ClipboardPayloadStatus::ok);
 assert(p.add(ClipboardFormatId::richText,bytes(goodRtf))==ClipboardPayloadStatus::ok);
 assert(p.add(ClipboardFormatId::html,std::move(htmlBytes))==ClipboardPayloadStatus::ok);
 auto envelope=encodeClip(p);assert(envelope&&admissibleRichEnvelope(*envelope));
 assert(p.add(ClipboardFormatId::png,{1,2,3})==ClipboardPayloadStatus::ok);assert(!admissibleRichPayload(p));
 // Structural PNG fixture with CRCs; compressed pixels are deliberately not decoded.
 wire::Bytes pngBytes{137,80,78,71,13,10,26,10};
 auto chunk=[&](const char* name,const wire::Bytes& data){
  put32(pngBytes,static_cast<std::uint32_t>(data.size()));auto start=pngBytes.size();
  pngBytes.insert(pngBytes.end(),name,name+4);pngBytes.insert(pngBytes.end(),data.begin(),data.end());
  put32(pngBytes,crc(B(pngBytes).subspan(start)));
 };
 chunk("IHDR",{0,0,0,1,0,0,0,1,8,2,0,0,0});chunk("IDAT",{0x78,0x9c,0x63,0x60,0x60,0x60,0,0,4,0,1});chunk("IEND",{});
 assert(png(pngBytes));pngBytes.back()^=1;assert(!png(pngBytes));
}
