#pragma once
#include "../Core/TextModel.h"
#include "ClipPayload.h"
#include <cstdint>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace dk::sync::wire {
using core::Bytes;
inline constexpr std::size_t maxText=core::textLimit, maxMeta=3*129+8, header=12;
// Separate protocol version and message kinds; never auto-detect or downgrade
// inside an authenticated session. A future host must select this mode explicitly.
enum class Protocol { TextV1, PayloadV2 };
enum class Kind:std::uint16_t { Create=4, Ack=12, PayloadCreate=5, PayloadAck=13 };
inline constexpr std::size_t maxPayload=payloadLimit-4096;
inline bool isCreate(Kind kind,Protocol protocol){return kind==(protocol==Protocol::PayloadV2?Kind::PayloadCreate:Kind::Create);}
inline bool isAck(Kind kind,Protocol protocol){return kind==(protocol==Protocol::PayloadV2?Kind::PayloadAck:Kind::Ack);}
inline unsigned version(Protocol protocol){return protocol==Protocol::PayloadV2?2:1;}
inline std::size_t dataLimit(Protocol protocol){return protocol==Protocol::PayloadV2?maxPayload:maxText;}
inline bool validPayload(std::span<const std::uint8_t> b){
 if(b.size()>maxPayload)return false;auto p=decodeClip(b.data(),b.size());return p&&!p->contains(ClipboardFormatId::fileDrop);
}
inline bool validData(std::span<const std::uint8_t> b,Protocol protocol){
 return protocol==Protocol::PayloadV2?validPayload(b):core::validText(b);
}
enum class AckStage:std::uint8_t { Quarantined=1, Applied=2 };
struct Message { Kind kind; std::string event, origin, object; std::uint64_t seq=0; Bytes data; AckStage stage=AckStage::Quarantined; };
inline bool id(std::string_view s) { return core::validWireId(s); }
inline void put(Bytes& b,std::uint64_t n,unsigned count){for(unsigned i=count;i>0;--i)b.push_back(static_cast<std::uint8_t>(n>>((i-1)*8)));}
inline std::uint64_t get(std::span<const std::uint8_t> b,std::size_t p,unsigned count){std::uint64_t n=0;for(unsigned i=0;i<count;++i)n=(n<<8)|b[p+i];return n;}
inline void field(Bytes& b,std::string_view s){b.push_back(static_cast<std::uint8_t>(s.size()));b.insert(b.end(),s.begin(),s.end());}
inline bool field(std::span<const std::uint8_t> b,std::size_t& p,std::string& s){if(p>=b.size())return false;auto n=b[p++];if(n>b.size()-p)return false;s.assign(reinterpret_cast<const char*>(b.data()+p),n);p+=n;return id(s);}
inline bool validText(std::span<const std::uint8_t> b) { return core::validText(b); }
inline std::optional<Bytes> encode(const Message& m,Protocol protocol=Protocol::TextV1){
 if(!id(m.event)||!id(m.origin)||!id(m.object)||!m.seq||m.seq>INT64_MAX)return {};
 Bytes meta;field(meta,m.event);field(meta,m.origin);field(meta,m.object);put(meta,m.seq,8);
 if(isCreate(m.kind,protocol)){if(!validData(m.data,protocol))return {};}
 else if(isAck(m.kind,protocol)){if(!m.data.empty()||(m.stage!=AckStage::Quarantined&&m.stage!=AckStage::Applied))return {};meta.push_back(static_cast<std::uint8_t>(m.stage));}
 else return {};
 Bytes out;out.reserve(header+meta.size()+m.data.size());put(out,meta.size()+m.data.size(),4);put(out,version(protocol),2);put(out,static_cast<std::uint16_t>(m.kind),2);put(out,meta.size(),4);out.insert(out.end(),meta.begin(),meta.end());out.insert(out.end(),m.data.begin(),m.data.end());return out;
}
// Read only the fixed header first. No body allocation for unsupported type/size.
inline std::optional<std::size_t> bodyLength(std::span<const std::uint8_t> b,Protocol protocol=Protocol::TextV1){
 if(b.size()!=header||get(b,4,2)!=version(protocol))return {};
 auto body=get(b,0,4),kind=get(b,6,2),meta=get(b,8,4);
 if(meta<14||meta>maxMeta+1||body<meta||body-meta>dataLimit(protocol))return {};
 if(isCreate(static_cast<Kind>(kind),protocol)){if(meta>maxMeta||body-meta<(protocol==Protocol::PayloadV2?19u:4u))return {};}
 else if(isAck(static_cast<Kind>(kind),protocol)){if(body!=meta)return {};}
 else return {};
 return static_cast<std::size_t>(body);
}
inline std::optional<Message> decode(std::span<const std::uint8_t> b,Protocol protocol=Protocol::TextV1){
 if(b.size()<header)return {};
 auto n=bodyLength(b.first(header),protocol);if(!n||b.size()-header!=*n)return {};
 auto meta=b.subspan(header,static_cast<std::size_t>(get(b,8,4)));auto data=b.subspan(header+meta.size());
 Message m{};m.kind=static_cast<Kind>(get(b,6,2));std::size_t p=0;
 if(!field(meta,p,m.event)||!field(meta,p,m.origin)||!field(meta,p,m.object)||meta.size()-p<8)return {};
 m.seq=get(meta,p,8);p+=8;if(!m.seq||m.seq>INT64_MAX)return {};
 if(isCreate(m.kind,protocol)){if(p!=meta.size()||!validData(data,protocol))return {};m.data.assign(data.begin(),data.end());}
 else {if(meta.size()-p!=1||(meta[p]!=1&&meta[p]!=2))return {};m.stage=static_cast<AckStage>(meta[p]);}
 return m;
}
inline bool finalAck(const Message& ack,const Message& sent,Protocol protocol=Protocol::TextV1){return isAck(ack.kind,protocol)&&isCreate(sent.kind,protocol)&&ack.data.empty()&&ack.stage==AckStage::Applied&&ack.event==sent.event&&ack.origin==sent.origin&&ack.object==sent.object&&ack.seq==sent.seq;}
}
