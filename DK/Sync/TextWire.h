#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace dk::sync::wire {
using Bytes=std::vector<std::uint8_t>;
inline constexpr std::size_t maxText=1024*1024, maxMeta=3*129+8, header=12;
enum class Kind:std::uint16_t { Create=4, Ack=12 };
enum class AckStage:std::uint8_t { Quarantined=1, Applied=2 };
struct Message { Kind kind; std::string event, origin, object; std::uint64_t seq=0; Bytes data; AckStage stage=AckStage::Quarantined; };
inline bool id(std::string_view s) {
 if(s.empty()||s.size()>128)return false;
 for(unsigned char c:s)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;
 return true;
}
inline void put(Bytes& b,std::uint64_t n,unsigned count){for(unsigned i=count;i>0;--i)b.push_back(static_cast<std::uint8_t>(n>>((i-1)*8)));}
inline std::uint64_t get(std::span<const std::uint8_t> b,std::size_t p,unsigned count){std::uint64_t n=0;for(unsigned i=0;i<count;++i)n=(n<<8)|b[p+i];return n;}
inline void field(Bytes& b,std::string_view s){b.push_back(static_cast<std::uint8_t>(s.size()));b.insert(b.end(),s.begin(),s.end());}
inline bool field(std::span<const std::uint8_t> b,std::size_t& p,std::string& s){if(p>=b.size())return false;auto n=b[p++];if(n>b.size()-p)return false;s.assign(reinterpret_cast<const char*>(b.data()+p),n);p+=n;return id(s);}
inline bool validText(std::span<const std::uint8_t> b){
 if(b.size()<4||b.size()>maxText||b.size()%2||b[b.size()-1]||b[b.size()-2])return false;
 for(std::size_t i=0;i+2<b.size();i+=2){unsigned u=b[i]|(unsigned(b[i+1])<<8);if(!u)return false;if(u>=0xd800&&u<=0xdbff){if(i+4>=b.size())return false;unsigned v=b[i+2]|(unsigned(b[i+3])<<8);if(v<0xdc00||v>0xdfff)return false;i+=2;}else if(u>=0xdc00&&u<=0xdfff)return false;}
 return true;
}
inline std::optional<Bytes> encode(const Message& m){
 if(!id(m.event)||!id(m.origin)||!id(m.object)||!m.seq||m.seq>INT64_MAX)return {};
 Bytes meta;field(meta,m.event);field(meta,m.origin);field(meta,m.object);put(meta,m.seq,8);
 if(m.kind==Kind::Create){if(!validText(m.data))return {};}
 else if(m.kind==Kind::Ack){if(!m.data.empty()||(m.stage!=AckStage::Quarantined&&m.stage!=AckStage::Applied))return {};meta.push_back(static_cast<std::uint8_t>(m.stage));}
 else return {};
 Bytes out;out.reserve(header+meta.size()+m.data.size());put(out,meta.size()+m.data.size(),4);put(out,1,2);put(out,static_cast<std::uint16_t>(m.kind),2);put(out,meta.size(),4);out.insert(out.end(),meta.begin(),meta.end());out.insert(out.end(),m.data.begin(),m.data.end());return out;
}
// Read only the fixed header first. No body allocation for unsupported type/size.
inline std::optional<std::size_t> bodyLength(std::span<const std::uint8_t> b){
 if(b.size()!=header||get(b,4,2)!=1)return {};
 auto body=get(b,0,4),kind=get(b,6,2),meta=get(b,8,4);
 if(meta<14||meta>maxMeta+1||body<meta||body-meta>maxText)return {};
 if(kind==4){if(meta>maxMeta||body-meta<4)return {};}
 else if(kind==12){if(body!=meta)return {};}
 else return {};
 return static_cast<std::size_t>(body);
}
inline std::optional<Message> decode(std::span<const std::uint8_t> b){
 if(b.size()<header)return {};
 auto n=bodyLength(b.first(header));if(!n||b.size()-header!=*n)return {};
 auto meta=b.subspan(header,static_cast<std::size_t>(get(b,8,4)));auto data=b.subspan(header+meta.size());
 Message m{};m.kind=static_cast<Kind>(get(b,6,2));std::size_t p=0;
 if(!field(meta,p,m.event)||!field(meta,p,m.origin)||!field(meta,p,m.object)||meta.size()-p<8)return {};
 m.seq=get(meta,p,8);p+=8;if(!m.seq||m.seq>INT64_MAX)return {};
 if(m.kind==Kind::Create){if(p!=meta.size()||!validText(data))return {};m.data.assign(data.begin(),data.end());}
 else {if(meta.size()-p!=1||(meta[p]!=1&&meta[p]!=2))return {};m.stage=static_cast<AckStage>(meta[p]);}
 return m;
}
inline bool finalAck(const Message& ack,const Message& sent){return ack.kind==Kind::Ack&&sent.kind==Kind::Create&&ack.stage==AckStage::Applied&&ack.event==sent.event&&ack.origin==sent.origin&&ack.object==sent.object&&ack.seq==sent.seq;}
}
