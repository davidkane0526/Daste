#pragma once
// Strict boundary over the pinned llhttp request parser. A socket handles
// exactly one request. Neither pipelining nor a legacy HTTP+SSE endpoint exists.
#include "../Services/McpHttpControl.h"
#include "../Services/McpProtocol.h"
#include <llhttp.h>
#include <array>
#include <algorithm>
#include <charconv>
#include <map>
#include <string>
#include <string_view>

namespace dk::app::mcp_http {
using View=std::string_view;
using Headers=std::map<std::string,std::string,std::less<>>;
constexpr std::size_t headerLimit=16384, bodyLimit=mcp::json::maxFrame;
constexpr std::size_t maxWire=headerLimit+bodyLimit+8192;
inline void wipe(std::string& s)noexcept{selected_text::erase(s.data(),s.size());s.clear();}
inline char asciiLower(char c){return c>='A'&&c<='Z'?char(c-'A'+'a'):c;}
inline std::string lower(View s){
 std::string out(s);for(char& ch:out)ch=asciiLower(ch);return out;
}
inline View trim(View s){
 while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
 while(!s.empty()&&(s.back()==' '||s.back()=='\t'))s.remove_suffix(1);
 return s;
}
inline bool decimal(View text,unsigned limit,unsigned& value){
 if(text.empty()||(text.size()>1&&text.front()=='0'))return false;
 auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),value);
 return ec==std::errc{}&&end==text.data()+text.size()&&value<=limit;
}
inline bool localAddress(View ip,HttpScope scope){
 std::array<unsigned,4> part{};
 for(unsigned i=0;i<part.size();++i){
  auto end=ip.find('.');
  if((end==View::npos)!=(i==3)||!decimal(ip.substr(0,end),255,part[i]))return false;
  if(end!=View::npos)ip.remove_prefix(end+1);
 }
 if(scope==HttpScope::tailscale)return part[0]==100&&part[1]>=64&&part[1]<=127;
 return part[0]==10||(part[0]==172&&part[1]>=16&&part[1]<=31)||(part[0]==192&&part[1]==168);
}
inline bool dnsName(View name){
 if(name.empty()||name.size()>253||name.front()=='.'||name.back()=='.')return false;
 for(;;){
  auto pos=name.find('.');auto label=name.substr(0,pos);
  if(label.empty()||label.size()>63||label.front()=='-'||label.back()=='-')return false;
  for(auto ch:label)if(!((ch>='a'&&ch<='z')||(ch>='0'&&ch<='9')||ch=='-'))return false;
  if(pos==View::npos)return true;
  name.remove_prefix(pos+1);
 }
}
inline bool normalize(McpHttpOptions& opts,std::string& origin){
 if(opts.port<1024||opts.port>65535)return false;
 if(opts.scope==HttpScope::loopback){
  if(!opts.authority.empty())return false;
  origin="http://127.0.0.1:"+std::to_string(opts.port);return true;
 }
 if((opts.scope!=HttpScope::lan&&opts.scope!=HttpScope::tailscale)||opts.authority.size()>259)return false;
 auto authority=lower(opts.authority);const auto colon=authority.find(':');
 const auto host=View(authority).substr(0,colon);
 if(!dnsName(host))return false;
 unsigned port=443;
 if(colon!=View::npos&&(!decimal(View(authority).substr(colon+1),65535,port)||!port))return false;
 if(opts.scope==HttpScope::tailscale){
  if(!host.ends_with(".ts.net")||std::count(host.begin(),host.end(),'.')<3)return false;
 }else if(!localAddress(host,opts.scope)&&!host.ends_with(".lan")&&!host.ends_with(".local")&&
          !host.ends_with(".home.arpa")&&!host.ends_with(".internal"))return false;
 opts.authority=port==443?std::string(host):authority;
 origin="https://"+opts.authority;return true;
}
inline bool mediaType(View input,View required){
 // Only a positive explicit media range is accepted, not */* or q=0.
 while(!input.empty()){
  auto pos=input.find(',');auto part=trim(input.substr(0,pos));auto sem=part.find(';');
  if(trim(part.substr(0,sem))==required){
   if(sem==View::npos)return true;
   auto q=trim(part.substr(sem+1));if(!q.starts_with("q="))return false;
   q.remove_prefix(2);
   if(q=="1")return true;
   if(q.size()<3||q.size()>5||q[1]!='.'||(q[0]!='0'&&q[0]!='1'))return false;
   bool positive=q[0]=='1';
   for(std::size_t j=2;j<q.size();++j){
    if(q[j]<'0'||q[j]>'9'||(q[0]=='1'&&q[j]!='0'))return false;
    positive|=q[j]!='0';
   }
   return positive;
  }
  if(pos==View::npos)return false;
  input.remove_prefix(pos+1);
 }
 return false;
}
inline bool jsonType(View value){
 auto sem=value.find(';');
 if(trim(value.substr(0,sem))!="application/json")return false;
 if(sem==View::npos)return true;
 auto c=trim(value.substr(sem+1));
 return c=="charset=utf-8"||c=="charset=\"utf-8\"";
}
inline bool equalSecret(View header,View secret){
 if(header.size()!=7+64||secret.size()!=64||lower(header.substr(0,7))!="bearer ")return false;
 volatile unsigned char diff=0;
 for(std::size_t i=0;i<64;++i)diff=static_cast<unsigned char>(diff|(header[i+7]^secret[i]));
 return !diff;
}
inline bool nameMatch(View header,View body){
 constexpr View tag="=?base64?";
 if(!header.starts_with(tag)||!header.ends_with("?="))return header==body;
 // Decode a complete, canonical base64 sentinel; never interpret the result
 // as a second layer of headers. Compare decoded bytes to the JSON string.
 header.remove_prefix(tag.size());header.remove_suffix(2);
 if(header.size()%4||header.empty())return false;
 constexpr View chars="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
 std::size_t n=0;
 for(std::size_t i=0;i<header.size();i+=4){
  unsigned value=0,pad=0;
  for(unsigned k=0;k<4;++k){
   char c=header[i+k];value<<=6;
   if(c=='='){if(k<2||i+4!=header.size())return false;++pad;continue;}
   const auto x=chars.find(c);
   if(pad||x==View::npos)return false;
   value|=static_cast<unsigned>(x);
  }
  if((pad==1&&(value&255))||(pad==2&&(value&65535)))return false;
  for(unsigned k=0;k<3-pad;++k)if(n>=body.size()||
     static_cast<unsigned char>(body[n++])!=((value>>(16-8*k))&255))return false;
 }
 return n==body.size();
}

// The raw socket peer is always 127.0.0.1. A forwarded address is only an
// additional constraint on an explicitly configured local TLS proxy, never
// authentication. Keep identity headers and access tokens out of diagnostics.
bool validForwardedIp(View address,HttpScope scope)noexcept;

struct Request {
 llhttp_t parser{};
 llhttp_settings_t callbacks{};
 Headers fields;
 std::string target,key,value,body;
 bool headers=false,complete=false;
 int problem=400;
 Request(const Request&)=delete;
 Request& operator=(const Request&)=delete;
 ~Request(){
  wipe(target);wipe(value);wipe(body);
  for(auto& entry:fields)wipe(entry.second);
 }
 static Request& self(llhttp_t* p){return *static_cast<Request*>(p->data);}
 static int append(std::string& text,const char* data,std::size_t n,std::size_t limit)noexcept{
  if(n>limit-text.size())return HPE_USER;
  try{text.append(data,n);return 0;}catch(...){return HPE_USER;}
 }
 Request(){
  llhttp_settings_init(&callbacks);
  callbacks.on_url=[](llhttp_t* p,const char* s,std::size_t n){return append(self(p).target,s,n,256);};
  callbacks.on_header_field=[](llhttp_t* p,const char* s,std::size_t n){
   if(self(p).headers)return int(HPE_USER); // no trailer may redefine a decision
   return append(self(p).key,s,n,96);
  };
  callbacks.on_header_value=[](llhttp_t* p,const char* s,std::size_t n){return append(self(p).value,s,n,4096);};
  callbacks.on_header_value_complete=[](llhttp_t* p)->int{
   auto& r=self(p);
   if(r.fields.size()>=64||r.key.empty()||r.key.find('_')!=std::string::npos)return HPE_USER;
   if(std::any_of(r.value.begin(),r.value.end(),[](unsigned char c){return (c<32&&c!='\t')||c>=127;}))return HPE_USER;
   try{
    auto k=lower(r.key);
    if(k=="origin"&&r.fields.contains(k))r.problem=403;
    if(!r.fields.try_emplace(std::move(k),trim(r.value)).second)return HPE_USER;
    r.key.clear();wipe(r.value);return 0;
   }catch(...){return HPE_USER;}
  };
  callbacks.on_headers_complete=[](llhttp_t* p)->int{self(p).headers=true;return 0;};
  callbacks.on_body=[](llhttp_t* p,const char* s,std::size_t n)->int{
   auto& r=self(p);
   if(n>bodyLimit-r.body.size()){r.problem=413;return HPE_USER;}
   return append(r.body,s,n,bodyLimit);
  };
  callbacks.on_message_complete=[](llhttp_t* p)->int{self(p).complete=true;return HPE_PAUSED;};
  llhttp_init(&parser,HTTP_REQUEST,&callbacks);parser.data=this;
 }
 bool consume(View chunk){
  const auto status=llhttp_execute(&parser,chunk.data(),chunk.size());
  return status==HPE_OK||(status==HPE_PAUSED&&complete&&llhttp_get_error_pos(&parser)==chunk.data()+chunk.size());
 }
 View get(View k)const{
  const auto it=fields.find(k);return it==fields.end()?View{}:View(it->second);
 }
 bool has(View k)const{return fields.find(k)!=fields.end();}
 int check(const McpHttpOptions& opts,View origin,View secret)const{
  if(!headers||parser.http_major!=1||parser.http_minor!=1||parser.upgrade)return 400;
  if(has("origin")&&get("origin")!=origin)return 403;
  if(has("sec-fetch-site")&&get("sec-fetch-site")!="same-origin"&&get("sec-fetch-site")!="none")return 403;
  if(has("forwarded")||has("via")||has("x-original-url")||has("x-rewrite-url"))return 403;
  const auto remote=opts.scope!=HttpScope::loopback;
  const View authority=origin.substr(remote?8:7);
  if(lower(get("host"))!=authority)return 403;
  for(auto& e:fields)if(e.first.starts_with("x-forwarded-")&&
    (!remote||(e.first!="x-forwarded-proto"&&e.first!="x-forwarded-host"&&e.first!="x-forwarded-for")))return 403;
  if(remote&&(get("x-forwarded-proto")!="https"||lower(get("x-forwarded-host"))!=authority||
              !validForwardedIp(get("x-forwarded-for"),opts.scope)))return 403;
  if(!equalSecret(get("authorization"),secret))return 401;
  if(target!="/mcp")return 404;
  if(has("expect"))return 417;
  if(has("content-encoding")||has("trailer")||has("upgrade"))return 415;
  if(parser.method!=HTTP_POST&&parser.method!=HTTP_DELETE)return 405;
  if(parser.method==HTTP_DELETE)return has("transfer-encoding")||parser.content_length!=0?400:0;
  auto accept=lower(get("accept"));
  if(!mediaType(accept,"application/json")||!mediaType(accept,"text/event-stream"))return 406;
  if(!jsonType(lower(get("content-type"))))return 415;
  if(has("transfer-encoding")){
   if(has("content-length")||lower(get("transfer-encoding"))!="chunked"||!(parser.flags&F_CHUNKED))return 400;
  }else{
   if(!has("content-length"))return 411;
   if(parser.content_length>bodyLimit)return 413;
  }
  return 0;
 }
};
}
