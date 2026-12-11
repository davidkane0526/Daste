#pragma once
#include "../Core/ClipboardPayload.h"
#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <map>
#include <limits>
namespace dk {
inline std::optional<std::string> richSeparator(std::u16string_view value){
 std::string out;
 for(std::size_t i=0;i<value.size();++i){
  auto c=static_cast<std::uint32_t>(value[i]);
  if(c>=0xd800&&c<=0xdbff){if(i+1==value.size())return {};auto low=static_cast<std::uint32_t>(value[++i]);if(low<0xdc00||low>0xdfff)return {};c=0x10000+((c-0xd800)<<10)+(low-0xdc00);}
  if(!c||(c>=0xdc00&&c<=0xdfff))return {};
  if(c<0x80)out.push_back(static_cast<char>(c));
  else if(c<0x800){out.push_back(static_cast<char>(0xc0|(c>>6)));out.push_back(static_cast<char>(0x80|(c&63)));}
  else if(c<0x10000){out.push_back(static_cast<char>(0xe0|(c>>12)));out.push_back(static_cast<char>(0x80|((c>>6)&63)));out.push_back(static_cast<char>(0x80|(c&63)));}
  else{out.push_back(static_cast<char>(0xf0|(c>>18)));out.push_back(static_cast<char>(0x80|((c>>12)&63)));out.push_back(static_cast<char>(0x80|((c>>6)&63)));out.push_back(static_cast<char>(0x80|(c&63)));}
 }
 return out;
}
inline std::optional<std::string_view> terminatedRich(const std::vector<std::uint8_t>& b){
 auto end=std::find(b.begin(),b.end(),0);if(b.empty()||end==b.end()||end==b.begin())return {};
 return std::string_view(reinterpret_cast<const char*>(b.data()),static_cast<std::size_t>(end-b.begin()));
}
inline std::optional<std::size_t> htmlOffset(std::string_view header,std::string_view key){
 auto at=header.find(key);if(at==header.npos||(at&&header[at-1]!='\n'))return {};
 at+=key.size();std::size_t n=0,count=0;
 while(at<header.size()&&header[at]>='0'&&header[at]<='9'){if(n>ClipboardPayload::maxBytes/10)return {};n=n*10+header[at++]-'0';++count;}
 if(!count||at>=header.size()||(header[at]!='\r'&&header[at]!='\n'))return {};
 return n;
}
inline std::optional<std::string_view> htmlFragment(const std::vector<std::uint8_t>& b){
 auto data=terminatedRich(b);if(!data||data->rfind("Version:",0)!=0)return {};
 auto header=data->substr(0,std::min<std::size_t>(data->size(),65536));
 auto start=htmlOffset(header,"StartFragment:"),end=htmlOffset(header,"EndFragment:");
 if(!start||!end||*start>=*end||*end>data->size())return {};
 const auto htmlStart=htmlOffset(header,"StartHTML:"),htmlEnd=htmlOffset(header,"EndHTML:");
 if(bool(htmlStart)!=bool(htmlEnd))return {};
 if(htmlStart&&(*htmlStart>*start||*htmlEnd<*end||*htmlEnd>data->size()))return {};
 for(auto key:{"StartFragment:","EndFragment:"}){
  const auto pos=header.find(key);const auto lineEnd=header.find('\n',pos);
  if(lineEnd==header.npos||lineEnd>=*start)return {};
 }
 return data->substr(*start,*end-*start);
}
inline std::optional<std::vector<std::uint8_t>> composeHtml(const std::vector<std::vector<std::uint8_t>>& inputs,std::u16string_view separator){
 auto utf=richSeparator(separator);if(!utf||inputs.empty())return {};
 std::string sep;for(std::size_t i=0;i<utf->size();++i){char c=(*utf)[i];if(c=='\r'&&i+1<utf->size()&&(*utf)[i+1]=='\n'){sep+="<br>";++i;}else if(c=='\n')sep+="<br>";else if(c=='&')sep+="&amp;";else if(c=='<')sep+="&lt;";else if(c=='>')sep+="&gt;";else sep+=c;}
 std::string body,sourceUrl,version;
 for(const auto& item:inputs){
  auto frag=htmlFragment(item);auto full=terminatedRich(item);if(!frag||!full)return {};
  // Keep the first valid version and SourceURL, matching the pinned
  // Ditto aggregator. Never fetch the URL. Read header fields only.
  auto header=full->substr(0,static_cast<std::size_t>(frag->data()-full->data()));
  auto field=[&](std::string_view key)->std::string_view{
   const auto at=header.find(key);if(at==header.npos||(at&&header[at-1]!='\n'))return {};
   const auto end=header.find_first_of("\r\n",at+key.size());if(end==header.npos)return {};
   return header.substr(at+key.size(),end-at-key.size());
  };
  if(version.empty()){auto v=field("Version:");if(v=="0.9"||v=="1.0")version=v;}
  if(sourceUrl.empty()){
   auto url=field("SourceURL:");
   if(url.size()<=2048&&std::all_of(url.begin(),url.end(),[](unsigned char c){return c>=32&&c!=127;}))sourceUrl=url;
  }
  if(body.size()+sep.size()+frag->size()>ClipboardPayload::maxBytes-4096)return {};
  if(!body.empty())body+=sep;body+=*frag;
 }
 std::string header="Version:"+(version.empty()?std::string("1.0"):version)+"\r\nStartHTML:0000000000\r\nEndHTML:0000000000\r\nStartFragment:0000000000\r\nEndFragment:0000000000\r\n";
 if(!sourceUrl.empty())header+="SourceURL:"+sourceUrl+"\r\n";
 std::string prefix="<html><body>\r\n<!--StartFragment-->",suffix="<!--EndFragment-->\r\n</body></html>";
 auto put=[&](std::string_view key,std::size_t n){auto digits=std::to_string(n);header.replace(header.find(key)+key.size(),10,std::string(10-digits.size(),'0')+digits);};
 auto start=header.size()+prefix.size(),end=start+body.size();
 put("StartHTML:",header.size());put("StartFragment:",start);put("EndFragment:",end);put("EndHTML:",end+suffix.size());
 auto result=header+prefix+body+suffix;std::vector<std::uint8_t> bytes(result.begin(),result.end());bytes.push_back(0);return bytes;
}
// Conservative RTF subset: same ANSI header, no resource-table remapping.
// Each source body stays in a separate group; reject unknown resources rather
// than silently corrupt fonts, colours, list IDs, embedded objects or binary data.
inline std::optional<std::string_view> simpleRtfBody(const std::vector<std::uint8_t>& bytes){
 auto data=terminatedRich(bytes);constexpr std::string_view head="{\\rtf1\\ansi ";
 if(!data||data->rfind(head,0)!=0||data->back()!='}')return {};
 auto body=data->substr(head.size(),data->size()-head.size()-1);
 int depth=0;
 for(std::size_t i=0;i<body.size();++i){
  const char c=body[i];
  if(c=='{'){if(++depth>128)return {};}
  else if(c=='}'){if(--depth<0)return {};}
  else if(c=='\\'){
   if(++i==body.size())return {};
   if(body[i]=='\\'||body[i]=='{'||body[i]=='}'||body[i]=='~'||body[i]=='-'||body[i]=='_')continue;
   if(body[i]=='\''){if(i+2>=body.size())return {};auto hex=[](char h){return (h>='0'&&h<='9')||(h>='a'&&h<='f')||(h>='A'&&h<='F');};if(!hex(body[i+1])||!hex(body[i+2]))return {};i+=2;continue;}
   auto first=i;while(i<body.size()&&((body[i]>='a'&&body[i]<='z')||(body[i]>='A'&&body[i]<='Z')))++i;
   auto word=body.substr(first,i-first);
   constexpr std::string_view allowed[]={"b","i","ul","ulnone","strike","plain","par","line","tab","fs","super","sub","nosupersub","u","uc","pard","ql","qr","qc","qj"};
   if(std::find(std::begin(allowed),std::end(allowed),word)==std::end(allowed))return {};
   if(i<body.size()&&body[i]=='-')++i;while(i<body.size()&&body[i]>='0'&&body[i]<='9')++i;
   if(i==body.size()||body[i]!=' ')--i;
  }
 }
 if(depth)return {};return body;
}
inline std::optional<std::vector<std::uint8_t>> composeSimpleRtf(const std::vector<std::vector<std::uint8_t>>& inputs,std::u16string_view separator){
 if(inputs.empty())return {};std::string sep;
 for(std::size_t i=0;i<separator.size();++i){auto c=separator[i];if(c=='\r'&&i+1<separator.size()&&separator[i+1]=='\n'){sep+="\\par ";++i;}else if(c=='\n')sep+="\\par ";else if(c=='\\'||c=='{'||c=='}'){sep+='\\';sep+=static_cast<char>(c);}else if(c>=32&&c<127)sep+=static_cast<char>(c);else sep+="\\u"+std::to_string(static_cast<std::int16_t>(c))+"?";}
 std::string result="{\\rtf1\\ansi ";bool first=true;
 for(const auto& item:inputs){auto body=simpleRtfBody(item);if(!body||result.size()+sep.size()+body->size()+4>ClipboardPayload::maxBytes)return {};if(!first)result+=sep;first=false;result+='{';result+=*body;result+='}';}
 result+='}';std::vector<std::uint8_t> bytes(result.begin(),result.end());bytes.push_back(0);return bytes;
}

// Text RTF with font/color resource tables. Parse only known document,
// resource and text controls. Do not concatenate nested \rtf documents;
// the upstream aggregator does not remap independent resource indices.
namespace rtf_compose {
inline bool alpha(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
inline bool digit(char c){return c>='0'&&c<='9';}
inline bool oneOf(std::string_view word,std::string_view allowed){
 for(std::size_t p=0;p<allowed.size();){auto e=allowed.find(' ',p);if(e==allowed.npos)e=allowed.size();if(word==allowed.substr(p,e-p))return true;p=e+1;}return false;
}
struct Control{std::string_view word;int number=0;bool has=false;std::size_t end=0;};
inline std::optional<Control> control(std::string_view s,std::size_t p){
 if(p>=s.size()||s[p]!='\\'||++p>=s.size()||!alpha(s[p]))return {};
 const auto start=p;while(p<s.size()&&alpha(s[p]))++p;
 Control c{s.substr(start,p-start)};if(c.word.size()>32)return {};
 const bool neg=p<s.size()&&s[p]=='-';if(neg)++p;
 std::uint64_t n=0;unsigned count=0;while(p<s.size()&&digit(s[p])){if(++count>10)return {};n=n*10+unsigned(s[p++]-'0');}
 if(n>2147483647||(neg&&!count))return {};
 c.number=neg?-static_cast<int>(n):static_cast<int>(n);c.has=count!=0;
 if(p<s.size()&&s[p]==' ')++p;c.end=p;return c;
}
inline void whitespace(std::string_view s,std::size_t& p){while(p<s.size()&&(s[p]==' '||s[p]=='\r'||s[p]=='\n'||s[p]=='\t'))++p;}
inline std::optional<std::size_t> groupEnd(std::string_view s,std::size_t p){
 if(p>=s.size()||s[p]!='{')return {};int depth=0;
 for(;p<s.size();++p){
  if(s[p]=='\\'){if(++p>=s.size())return {};continue;}
  if(s[p]=='{'){if(++depth>32)return {};}
  else if(s[p]=='}'&&!--depth)return p+1;
 }return {};
}
struct Document{
 int codepage=1252,defaultFont=0,uc=1,language=0,languageFe=0;
 std::map<int,std::string> fonts;
 std::vector<std::string> colors;
 std::string_view listTable,overrideTable,body;
};
// A font entry is a known text font definition, no destinations or nested
// tables. Store all font attributes/name verbatim after its source index.
inline bool fontTable(Document& doc,std::string_view table){
 std::size_t p=9; // "{\fonttbl"
 while(p+1<table.size()){
  whitespace(table,p);if(p+1==table.size())break;
  auto end=groupEnd(table,p);if(!end||*end>=table.size())return false;
  auto entry=table.substr(p,*end-p);auto index=control(entry,1);
  if(!index||index->word!="f"||!index->has||index->number<0||doc.fonts.size()>=256)return false;
  auto rest=entry.substr(index->end,entry.size()-index->end-1);
  if(rest.empty()||rest.back()!=';')return false;
  for(std::size_t j=0;j<rest.size();){
   if(rest[j]=='\\'){
    auto c=control(rest,j);if(!c||!oneOf(c->word,"fnil froman fswiss fmodern fscript fdecor ftech fbidi fcharset fprq cpg"))return false;
    if(c->has&&(c->number<0||c->number>65535))return false;j=c->end;
   }else{unsigned char v=rest[j++];if(v=='{'||v=='}'||v<32||v>=127)return false;}
  }
  if(!doc.fonts.emplace(index->number,std::string(rest)).second)return false;p=*end;
 }return !doc.fonts.empty()&&p+1==table.size();
}
inline bool colorTable(Document& doc,std::string_view table){
 std::size_t p=10; // "{\colortbl"
 while(p+1<table.size()){
  whitespace(table,p);if(p+1==table.size())break;
  if(doc.colors.size()>=256)return false;
  int r=-1,g=-1,b=-1;
  while(p<table.size()&&table[p]!=';'){
   auto c=control(table,p);if(!c||!c->has||c->number<0||c->number>255)return false;
   int* v=c->word=="red"?&r:c->word=="green"?&g:c->word=="blue"?&b:nullptr;
   if(!v||*v!=-1)return false;*v=c->number;p=c->end;
  }
  if(p>=table.size()||table[p++]!=';')return false;
  if(r<0&&g<0&&b<0){if(!doc.colors.empty())return false;doc.colors.emplace_back();}
  else if(r<0||g<0||b<0)return false;
  else doc.colors.push_back("\\red"+std::to_string(r)+"\\green"+std::to_string(g)+"\\blue"+std::to_string(b));
 }return !doc.colors.empty()&&p+1==table.size();
}
inline std::optional<Document> parse(const std::vector<std::uint8_t>& bytes){
 auto s=terminatedRich(bytes);if(!s||s->size()>2u*1024u*1024u||s->rfind("{\\rtf1\\ansi",0)!=0||s->back()!='}')return {};
 Document doc;std::size_t p=11; // after "{\rtf1\ansi"
 while(p<s->size()-1){
  // Header control delimiters are not displayed. Do not strip arbitrary
  // spaces at the start of the body (they are real text).
  if((*s)[p]=='\r'||(*s)[p]=='\n'){++p;continue;}
  if((*s)[p]==' '){++p;break;}
  if(s->substr(p,13)=="{\\*\\listtable"||s->substr(p,21)=="{\\*\\listoverridetable"){
   auto end=groupEnd(*s,p);if(!end||*end>=s->size())return {};
   auto& table=s->substr(p,13)=="{\\*\\listtable"?doc.listTable:doc.overrideTable;
   if(!table.empty())return {};table=s->substr(p,*end-p);p=*end;continue;
  }
  if(s->substr(p,9)=="{\\fonttbl"||s->substr(p,10)=="{\\colortbl"){
   auto end=groupEnd(*s,p);if(!end||*end>=s->size())return {};
   auto group=s->substr(p,*end-p);
   if(group.rfind("{\\fonttbl",0)==0){if(!doc.fonts.empty()||!fontTable(doc,group))return {};}
   else if(!doc.colors.empty()||!colorTable(doc,group))return {};
   p=*end;continue;
  }
  auto c=control(*s,p);if(!c||!oneOf(c->word,"ansicpg deff deflang deflangfe uc viewkind"))break;
  if(!c->has||c->number<0)return {};
  if(c->word=="ansicpg")doc.codepage=c->number;
  else if(c->word=="deff")doc.defaultFont=c->number;
  else if(c->word=="deflang")doc.language=c->number;
  else if(c->word=="deflangfe")doc.languageFe=c->number;
  else if(c->word=="uc"){if(c->number>4)return {};doc.uc=c->number;}
  p=c->end;
 }
 if(!doc.codepage||(!doc.fonts.empty()&&!doc.fonts.count(doc.defaultFont)))return {};
 doc.body=s->substr(p,s->size()-p-1);return doc;
}
inline std::string separatorRtf(std::u16string_view value){
 std::string result;
 for(std::size_t i=0;i<value.size();++i){auto c=value[i];
  if(c=='\r'&&i+1<value.size()&&value[i+1]=='\n'){result+="\\par ";++i;}
  else if(c=='\n')result+="\\par ";
  else if(c=='\\'||c=='{'||c=='}'){result+='\\';result+=static_cast<char>(c);}
  else if(c>=32&&c<127)result+=static_cast<char>(c);
  else result+="\\u"+std::to_string(static_cast<std::int16_t>(c))+"?";
 }return result;
}
// Resource-independent hexadecimal picture. Preserve the encoded bytes
// without decoding or expanding the image during composition.
inline bool picture(std::string_view group){
 if(group.rfind("{\\pict",0)!=0||group.size()<9||group.back()!='}'||group.size()>2u*1024u*1024u)return false;
 std::size_t p=6;unsigned kind=0;std::vector<unsigned char> signature;int half=-1;std::size_t bytes=0;
 auto hex=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;};
 while(p+1<group.size()){
  whitespace(group,p);if(p+1==group.size())break;
  if(group[p]=='\\'&&!bytes&&half<0){
   auto c=control(group,p);if(!c)return false;
   if(c->word=="pngblip"||c->word=="jpegblip"){if(kind||c->has)return false;kind=c->word=="pngblip"?1:2;}
   else if(!oneOf(c->word,"picw pich picwgoal pichgoal picscalex picscaley piccropt piccropb piccropl piccropr bliptag")||!c->has)return false;
   p=c->end;continue;
  }
  int n=hex(group[p++]);if(n<0||!kind)return false;
  if(half<0)half=n;else{if(signature.size()<8)signature.push_back(static_cast<unsigned char>((half<<4)|n));++bytes;half=-1;}
 }
 if(half>=0||bytes<8)return false;
 static const std::vector<unsigned char> png{137,80,78,71,13,10,26,10};
 return kind==1?signature==png:signature.size()>=3&&signature[0]==255&&signature[1]==216&&signature[2]==255;
}
// List definitions and override tables are document-local resources. Map
// listid, listtemplateid and ls independently for each input, including
// font and color references inside level definitions.
struct Lists{std::map<int,int> ids,overrides,templates;};
inline std::optional<std::vector<std::string_view>> tableEntries(std::string_view table,std::string_view prefix,std::string_view entryPrefix){
 std::vector<std::string_view> entries;if(table.empty())return entries;
 if(table.rfind(prefix,0)!=0||table.back()!='}')return {};
 std::size_t p=prefix.size();
 while(p+1<table.size()){
  whitespace(table,p);if(p+1==table.size())break;
  auto end=groupEnd(table,p);if(!end||*end>=table.size())return {};
  auto entry=table.substr(p,*end-p);if(entry.rfind(entryPrefix,0)!=0||entries.size()>=256)return {};
  entries.push_back(entry);p=*end;
 }return entries;
}
inline std::optional<int> uniqueControl(std::string_view entry,std::string_view word){
 std::optional<int> result;int depth=0;
 for(std::size_t p=0;p<entry.size();){
  char c=entry[p];if(c=='{'){++depth;++p;continue;}if(c=='}'){--depth;++p;continue;}
  if(c!='\\'){++p;continue;}
  auto k=control(entry,p);
  if(!k){p+=2;continue;}
  if(depth==1&&k->word==word){if(result||!k->has)return {};result=k->number;}
  p=k->end;
 }return result;
}
inline bool collectLists(const Document& doc,Lists& mapping,int& nextList,int& nextOverride,int& nextTemplate){
 if(doc.listTable.empty()!=doc.overrideTable.empty())return false;
 auto definitions=tableEntries(doc.listTable,"{\\*\\listtable","{\\list");
 auto overrides=tableEntries(doc.overrideTable,"{\\*\\listoverridetable","{\\listoverride");
 if(!definitions||!overrides)return false;
 for(auto entry:*definitions){
  auto id=uniqueControl(entry,"listid");if(!id||!mapping.ids.emplace(*id,nextList++).second)return false;
  if(auto tid=uniqueControl(entry,"listtemplateid")){if(!mapping.templates.count(*tid))mapping.templates.emplace(*tid,nextTemplate++);}
 }
 for(auto entry:*overrides){
  auto id=uniqueControl(entry,"listid"),ls=uniqueControl(entry,"ls");
  if(!id||!ls||*ls<=0||!mapping.ids.count(*id)||!mapping.overrides.emplace(*ls,nextOverride++).second)return false;
 }
 return nextList<=1024&&nextOverride<=1024&&nextTemplate<=1024;
}
inline std::optional<std::string> listEntry(std::string_view s,const Lists& lists,const std::map<int,int>& fonts,const std::vector<int>& colors){
 std::string out;int depth=0;
 for(std::size_t p=0;p<s.size();){
  char c=s[p];
  if(c=='{'){if(++depth>24)return {};out+=c;++p;continue;}
  if(c=='}'){if(--depth<0)return {};out+=c;++p;continue;}
  if(c!='\\'){if(static_cast<unsigned char>(c)<32&&c!='\r'&&c!='\n'&&c!='\t')return {};out+=c;++p;continue;}
  if(p+1>=s.size())return {};
  char next=s[p+1];
  if(next=='\\'||next=='{'||next=='}'||next=='*'){out.append(s.substr(p,2));p+=2;continue;}
  if(next=='\''){auto hex=[](char x){return digit(x)||(x>='a'&&x<='f')||(x>='A'&&x<='F');};if(p+3>=s.size()||!hex(s[p+2])||!hex(s[p+3]))return {};out.append(s.substr(p,4));p+=4;continue;}
  auto k=control(s,p);
  if(!k||!oneOf(k->word,"list listid listtemplateid listhybrid listsimple listrestarthdn listname listlevel levelnfc levelnfcn leveljc leveljcn levelfollow levelstartat levelspace levelindent leveltext levelnumbers levellegal levelnorestart listoverride listoverridecount lfolevel listoverridestartat listoverrideformat ls f cf b i ul fs fi li ri lin rin tx jclisttab pnstart u uc"))return {};
  const std::map<int,int>* ids=k->word=="listid"?&lists.ids:k->word=="ls"?&lists.overrides:k->word=="listtemplateid"?&lists.templates:k->word=="f"?&fonts:nullptr;
  if(ids){if(!k->has)return {};auto i=ids->find(k->number);if(i==ids->end())return {};out+="\\"+std::string(k->word)+std::to_string(i->second)+" ";}
  else if(k->word=="cf"){if(!k->has||k->number<0||static_cast<std::size_t>(k->number)>=colors.size())return {};out+="\\cf"+std::to_string(colors[k->number])+" ";}
  else out.append(s.substr(p,k->end-p));
  p=k->end;
 }if(depth)return {};return out;
}
inline std::optional<std::string> rewrite(const Document& doc,const std::map<int,int>& fonts,const std::vector<int>& colors,const Lists& lists,unsigned nesting=0){
 if(nesting>8)return {};

 std::string out;int depth=0;
 const auto defaultFont=fonts.find(doc.defaultFont);
 auto defaults=[&](){std::string v;if(defaultFont!=fonts.end())v+="\\f"+std::to_string(defaultFont->second)+" ";return v;};
 out+="\\uc"+std::to_string(doc.uc)+" ";out+=defaults();
 if(doc.language)out+="\\lang"+std::to_string(doc.language)+" ";
 if(doc.languageFe)out+="\\langfe"+std::to_string(doc.languageFe)+" ";
 auto s=doc.body;
 for(std::size_t p=0;p<s.size();){
  char c=s[p];
  if(c=='{'&&s.substr(p,6)=="{\\pict"){
   auto end=groupEnd(s,p);if(!end)return {};auto image=s.substr(p,*end-p);if(!picture(image))return {};
   out.append(image);p=*end;continue;
  }
  if(c=='{'&&(s.substr(p,7)=="{\\field"||s.substr(p,8)=="{\\object")){
   auto end=groupEnd(s,p);if(!end)return {};auto container=s.substr(p,*end-p);
   const bool field=container.rfind("{\\field",0)==0;
   std::size_t at=field?7:8;std::string raw=field?"{\\field":"{\\object";bool instruction=false,result=false,objectClass=false,objectData=false,embedded=false;
   while(at+1<container.size()){
    whitespace(container,at);if(at+1==container.size())break;
    if(container[at]=='\\'){
     auto k=control(container,at);if(!k)return {};
     if(field){if(!oneOf(k->word,"flddirty fldedit fldlock fldpriv"))return {};}
     else{if(k->word=="objemb"){if(embedded)return {};embedded=true;}else if(!oneOf(k->word,"objw objh objscalex objscaley objcropt objcropb objcropl objcropr"))return {};}
     raw.append(container.substr(at,k->end-at));at=k->end;continue;
    }
    auto stop=groupEnd(container,at);if(!stop||*stop>=container.size())return {};auto child=container.substr(at,*stop-at);
    auto plain=[&](std::string_view prefix,bool hexOnly){
     if(child.rfind(prefix,0)!=0)return false;auto value=child.substr(prefix.size(),child.size()-prefix.size()-1);
     std::size_t count=0;for(char x:value){if(x==' '||x=='\r'||x=='\n'||x=='\t')continue;
      if(hexOnly){if(!digit(x)&&!(x>='a'&&x<='f')&&!(x>='A'&&x<='F'))return false;}
      else if(static_cast<unsigned char>(x)<32||x=='{'||x=='}'||x=='\\')return false;
      ++count;
     }return count&&(!hexOnly||count%2==0);
    };
    if(field&&child.rfind("{\\*\\fldinst",0)==0){
     if(instruction||!plain("{\\*\\fldinst",false))return {};
     instruction=true;raw.append(child);
    }else if(!field&&child.rfind("{\\*\\objclass",0)==0){
     if(objectClass||!plain("{\\*\\objclass",false))return {};objectClass=true;raw.append(child);
    }else if(!field&&child.rfind("{\\*\\objdata",0)==0){
     if(objectData||!plain("{\\*\\objdata",true))return {};objectData=true;raw.append(child);
    }else{
     const std::string_view prefix=field?"{\\fldrslt":"{\\result";
     if(result||child.rfind(prefix,0)!=0)return {};
     result=true;Document sub=doc;auto start=prefix.size();if(start<child.size()&&child[start]==' ')++start;
     sub.body=child.substr(start,child.size()-start-1);
     auto rendered=rewrite(sub,fonts,colors,lists,nesting+1);if(!rendered)return {};
     raw.append(prefix);raw+=' ';raw+=*rendered;raw+='}';
    }
    at=*stop;
   }
   if(field?(!instruction||!result):(!embedded||!objectClass||!objectData||!result))return {};
   raw+='}';out+=raw;p=*end;continue;
  }
  if(c=='{'){if(++depth>32)return {};out+=c;++p;continue;}
  if(c=='}'){if(--depth<0)return {};out+=c;++p;continue;}
  if(c!='\\'){unsigned char v=c;if(v<32&&c!='\r'&&c!='\n'&&c!='\t')return {};out+=c;++p;continue;}
  if(p+1>=s.size())return {};
  char next=s[p+1];if(next=='\\'||next=='{'||next=='}'||next=='~'||next=='-'||next=='_'){out.append(s.substr(p,2));p+=2;continue;}
  if(next=='\''){auto hex=[](char h){return digit(h)||(h>='a'&&h<='f')||(h>='A'&&h<='F');};if(p+3>=s.size()||!hex(s[p+2])||!hex(s[p+3]))return {};out.append(s.substr(p,4));p+=4;continue;}
  auto k=control(s,p);
  if(!k||!oneOf(k->word,"f cf highlight b i ul ulnone strike plain par line tab fs super sub nosupersub u uc pard ql qr qc qj li ri fi sb sa sl slmult lang langfe ltrch rtlch ltrpar rtlpar ls ilvl lin rin tx jclisttab"))return {};
  if(k->word=="ls"){
   if(!k->has||k->number<0)return {};if(k->number==0)out+="\\ls0 ";else{auto it=lists.overrides.find(k->number);if(it==lists.overrides.end())return {};out+="\\ls"+std::to_string(it->second)+" ";}
  }else if(k->word=="f"||k->word=="cf"||k->word=="highlight"){
   if(!k->has||k->number<0)return {};int mapped=0;
   if(k->word=="f"){auto it=fonts.find(k->number);if(it==fonts.end())return {};mapped=it->second;}
   else{if(static_cast<std::size_t>(k->number)>=colors.size())return {};mapped=colors[k->number];}
   out+='\\';out+=k->word;out+=std::to_string(mapped);out+=' ';
  }else{
   if(k->word=="uc"&&(!k->has||k->number<0||k->number>4))return {};
   if(k->word=="fs"&&(!k->has||k->number<2||k->number>144))return {};
   out.append(s.substr(p,k->end-p));
   if(k->word=="plain"){out+=' ';out+=defaults();}
  }
  p=k->end;
 }
 if(depth)return {};return out;
}
}
inline std::optional<std::vector<std::uint8_t>> composeTextRtf(const std::vector<std::vector<std::uint8_t>>& inputs,std::u16string_view separator){
 if(auto simple=composeSimpleRtf(inputs,separator))return simple;
 if(inputs.empty())return {};
 using namespace rtf_compose;
 std::vector<Document> docs;std::vector<std::string> fonts,colors{""};
 for(const auto& input:inputs){auto d=parse(input);if(!d||(!docs.empty()&&d->codepage!=docs.front().codepage))return {};docs.push_back(std::move(*d));}
 // When some sources have explicit fonts, a source with an implicit font
 // cannot be faithfully mapped onto a different document default.
 const bool explicitFonts=std::any_of(docs.begin(),docs.end(),[](const auto& d){return !d.fonts.empty();});
 std::string body,listTable,overrideTable;int nextList=1,nextOverride=1,nextTemplate=1;bool first=true;const auto sep=separatorRtf(separator);
 auto remap=[](std::vector<std::string>& target,const std::string& value)->int{
  auto i=std::find(target.begin(),target.end(),value);if(i!=target.end())return static_cast<int>(i-target.begin());
  if(target.size()>=256)return -1;target.push_back(value);return static_cast<int>(target.size()-1);
 };
 for(const auto& doc:docs){
  if(explicitFonts&&doc.fonts.empty())return {};
  std::map<int,int> fm;std::vector<int> cm;
  for(const auto& [id,font]:doc.fonts){auto index=remap(fonts,font);if(index<0)return {};fm.emplace(id,index);}
  for(const auto& color:doc.colors){auto index=remap(colors,color);if(index<0)return {};cm.push_back(index);}
  if(cm.empty())cm.push_back(0);
  Lists lists;if(!collectLists(doc,lists,nextList,nextOverride,nextTemplate))return {};
  auto defs=tableEntries(doc.listTable,"{\\*\\listtable","{\\list"),ovs=tableEntries(doc.overrideTable,"{\\*\\listoverridetable","{\\listoverride");
  if(!defs||!ovs)return {};
  for(auto entry:*defs){auto value=listEntry(entry,lists,fm,cm);if(!value||listTable.size()+value->size()>2u*1024u*1024u)return {};listTable+=*value;}
  for(auto entry:*ovs){auto value=listEntry(entry,lists,fm,cm);if(!value||overrideTable.size()+value->size()>2u*1024u*1024u)return {};overrideTable+=*value;}
  auto text=rewrite(doc,fm,cm,lists);if(!text||body.size()+sep.size()+text->size()+4>ClipboardPayload::maxBytes-65536)return {};
  if(!first)body+="{\\uc1 "+sep+"}";first=false;body+='{';body+=*text;body+='}';
 }
 std::string out="{\\rtf1\\ansi\\ansicpg"+std::to_string(docs.front().codepage)+"\\uc1";
 if(!fonts.empty()){
  out+="\\deff0{\\fonttbl";for(std::size_t i=0;i<fonts.size();++i)out+="{\\f"+std::to_string(i)+" "+fonts[i]+"}";out+='}';
 }
 if(colors.size()>1){out+="{\\colortbl";for(const auto& color:colors)out+=color+";";out+='}';}
 if(!listTable.empty())out+="{\\*\\listtable"+listTable+"}";
 if(!overrideTable.empty())out+="{\\*\\listoverridetable"+overrideTable+"}";
 out+=' ';out+=body;out+='}';
 if(out.size()>=ClipboardPayload::maxBytes)return {};
 std::vector<std::uint8_t> bytes(out.begin(),out.end());bytes.push_back(0);return bytes;
}
}
