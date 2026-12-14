#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace dk::app::selected_text {
inline constexpr std::size_t maxBytes=1024;
inline constexpr std::uint64_t recentMs=30000,waitMs=20000,cooldownMs=1000;

// The grant refers to a single already-waiting reader, not a history ID.
// All times are monotonic local milliseconds. Caller serializes access.
class Consent {
 std::uint64_t next_{},ticket_{},reply_{},deadline_{},lastRequest_{};
 bool eligible_{};
public:
 void revoke()noexcept{ticket_=reply_=deadline_=lastRequest_=0;eligible_=false;}
 void replied(std::uint64_t now)noexcept{reply_=now;eligible_=true;}
 bool recent(std::uint64_t now)const noexcept{return reply_&&now>=reply_&&now-reply_<recentMs;}
 std::uint64_t open(std::uint64_t now,bool sameLiveBroker)noexcept{
  if(!sameLiveBroker||ticket_||!eligible_||!recent(now))return 0;
  eligible_=false;
  if(lastRequest_&&(now<lastRequest_||now-lastRequest_<cooldownMs))return 0;
  lastRequest_=now;deadline_=now+waitMs;
  if(reply_+recentMs<deadline_)deadline_=reply_+recentMs;
  ticket_=++next_;if(!ticket_)ticket_=++next_;
  return ticket_;
 }
 std::uint64_t pending(std::uint64_t now)const noexcept{
  return now>=lastRequest_&&now<deadline_?ticket_:0;
 }
 // Used only by an isolated request-local slot for authenticated stateless
 // HTTP. Never records an earlier reply or qualifies another request.
 std::uint64_t currentCall(std::uint64_t now)noexcept{
  if(ticket_||lastRequest_)return 0;
  lastRequest_=now;deadline_=now+waitMs;ticket_=++next_;return ticket_;
 }
 bool consume(std::uint64_t id,std::uint64_t now,bool consent)noexcept{
  if(!id||ticket_!=id)return false;
  const bool valid=consent&&pending(now)==id;
  ticket_=0;return valid;
 }
};

inline void erase(char* p,std::size_t bytes)noexcept{
 volatile char* v=p;while(bytes--)*v++=0;
}

// Conservative extra guard, never a substitute for local review. Restrict
// this channel to short prose; do not convert files, links or rich formats.
inline bool allowed(std::string_view s)noexcept{
 if(s.empty()||s.size()>maxBytes)return false;
 auto alnum=[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');};
 unsigned run=0,digits=0;
 bool visible=false;
 for(std::size_t i=0;i<s.size();){
  const auto c=static_cast<unsigned char>(s[i++]);
  if(c<128){
   if((c<32&&c!='\t'&&c!='\r'&&c!='\n')||c==127||
      std::string_view{"\\/:@=<>%$"}.find(static_cast<char>(c))!=std::string_view::npos)return false;
   if(c=='.'&&i<s.size()&&alnum(static_cast<unsigned char>(s[i])))return false;
   if(c>32)visible=true;
   run=alnum(c)||c=='-'||c=='_'?run+1:0;
   digits=c>='0'&&c<='9'?digits+1:0;
   if(run>32||digits>=4)return false;
   continue;
  }
  run=digits=0;
  if(c<0xc2||c>0xf4)return false;
  const unsigned n=c<0xe0?1:c<0xf0?2:3;
  std::uint32_t u=c&(0x7f>>(n+1));
  for(unsigned k=0;k<n;++k){
   if(i==s.size())return false;
   const auto b=static_cast<unsigned char>(s[i++]);if((b&0xc0)!=0x80)return false;
   u=(u<<6)|(b&63);
  }
  if((n==2&&u<0x800)||(n==3&&u<0x10000)||u>0x10ffff||
     (u>=0xd800&&u<=0xdfff)||u<0xa0||(u>=0x200b&&u<=0x200f)||
     (u>=0x2028&&u<=0x202e)||(u>=0x2060&&u<=0x206f)||u==0xfeff)return false;
  visible=true;
 }
 if(!visible)return false;
 constexpr std::string_view blocked[]={"password","passwd","passphrase","secret","token","apikey","api key","api-key","api_key","bearer","credential","private key","recovery key","seed phrase","otp","sk-","ghp_","github_pat_","akia","\xe9\xaa\x8c\xe8\xaf\x81\xe7\xa0\x81","\xe5\xaf\x86\xe7\xa0\x81","\xe5\xaf\x86\xe9\x92\xa5","\xe7\xa7\x81\xe9\x92\xa5","\xe5\x8f\xa3\xe4\xbb\xa4","\xe4\xbb\xa4\xe7\x89\x8c","\xe5\x8a\xa9\xe8\xae\xb0\xe8\xaf\x8d"};
 for(const auto word:blocked)for(std::size_t i=0;i+word.size()<=s.size();++i){
  std::size_t j=0;
  for(;j<word.size();++j){
   const char c=s[i+j];if((c>='A'&&c<='Z'?c+32:c)!=word[j])break;
  }
  if(j==word.size())return false;
 }
 return true;
}

// Separate from the 56-byte diagnostic frame. Never overlay a native
// struct: magic/version, little-endian byte count and zero-padded UTF-8.
struct Frame {
 std::array<char,6+maxBytes> bytes{};
 char* data()noexcept{return bytes.data();}
 std::size_t wireBytes()const noexcept{return bytes.size();}
 bool valid()const noexcept{return !text().empty();}
 Frame()=default;
 Frame(const Frame&)=delete;
 Frame& operator=(const Frame&)=delete;
 ~Frame(){clear();}
 void clear()noexcept{erase(bytes.data(),bytes.size());}
 bool finish(std::size_t n)noexcept{
  if(!n||n>maxBytes||!allowed({bytes.data()+6,n})){clear();return false;}
  bytes[0]='D';bytes[1]='S';bytes[2]='T';bytes[3]=1;
  bytes[4]=static_cast<char>(n&255);bytes[5]=static_cast<char>(n>>8);
  erase(bytes.data()+6+n,maxBytes-n);return true;
 }
 std::string_view text()const noexcept{
  const auto n=static_cast<unsigned char>(bytes[4])+256u*static_cast<unsigned char>(bytes[5]);
  if(bytes[0]!='D'||bytes[1]!='S'||bytes[2]!='T'||bytes[3]!=1||!n||n>maxBytes)return {};
  for(std::size_t i=6+n;i<bytes.size();++i)if(bytes[i])return {};
  const std::string_view value{bytes.data()+6,n};
  return allowed(value)?value:std::string_view{};
 }
};
}
