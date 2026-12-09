#include "TextStream.h"
#include <cassert>
using namespace dk::sync::wire;
int main(){
 using P=Protocol;using S=TextStream::State;
 dk::ClipboardPayload payload;
 assert(payload.add(dk::ClipboardFormatId::unicodeText,{65,0,0,0})==dk::ClipboardPayloadStatus::ok);
 assert(payload.add(dk::ClipboardFormatId::richText,{'{','\\','r','t','f','1','}',0})==dk::ClipboardPayloadStatus::ok);
 assert(payload.add(dk::ClipboardFormatId::html,{'<','p','>','x','<','/','p','>',0})==dk::ClipboardPayloadStatus::ok);
 // Opaque structural fixture, not a decoded/validated image.
 assert(payload.add(dk::ClipboardFormatId::png,Bytes(3*1024*1024,0x7b))==dk::ClipboardPayloadStatus::ok);
 const auto envelope=dk::sync::encodeClip(payload);assert(envelope);
 Message m{Kind::PayloadCreate,"event","source","object",5,*envelope};
 assert(!encode(m));const auto frame=encode(m,P::PayloadV2);assert(frame);
 assert(!decode(*frame));auto decoded=decode(*frame,P::PayloadV2);
 assert(decoded&&decoded->data==m.data&&decoded->kind==m.kind&&decoded->event==m.event);
 assert(dk::sync::decodeClip(decoded->data)==payload);
 TextStream legacy;assert(legacy.feed(*frame).state==S::Failed);
 TextStream s(P::PayloadV2);
 for(std::size_t p=0;p<frame->size();){
  const auto n=(std::min)(std::size_t(16381),frame->size()-p);
  auto r=s.feed(std::span(*frame).subspan(p,n));assert(r.consumed==n);p+=n;
  assert(r.state==(p==frame->size()?S::MessageReady:S::NeedInput));
  if(r.message)assert(r.message->data==m.data);
 }
 assert(s.cleanEnd());
 auto invalid=*frame;invalid[0]=255;TextStream oversized(P::PayloadV2);
 auto fail=oversized.feed(invalid);assert(fail.state==S::Failed&&fail.consumed==header);
 invalid=*frame;invalid.back()=0; // opaque bytes are still legal
 invalid[header+static_cast<std::size_t>(get(invalid,8,4))]='X';
 assert(!decode(invalid,P::PayloadV2));
 auto malformed=m;malformed.data={1,2,3};assert(!encode(malformed,P::PayloadV2));
 Message old{Kind::Create,"event","source","object",5,{65,0,0,0}};
 assert(!encode(old,P::PayloadV2));assert(!decode(*encode(old),P::PayloadV2));
 Message ack{Kind::PayloadAck,m.event,m.origin,m.object,m.seq,{},AckStage::Applied};
 auto a=encode(ack,P::PayloadV2);assert(a&&decode(*a,P::PayloadV2));
 assert(finalAck(ack,m,P::PayloadV2)&&!finalAck(ack,m));
 ack.kind=Kind::Ack;assert(!finalAck(ack,m,P::PayloadV2));ack.kind=Kind::PayloadAck;ack.seq++;
 assert(!finalAck(ack,m,P::PayloadV2));
 dk::ClipboardPayload large;
 assert(large.add(dk::ClipboardFormatId::png,Bytes(maxPayload-18,7))==dk::ClipboardPayloadStatus::ok);
 auto limit=dk::sync::encodeClip(large);assert(limit&&limit->size()==maxPayload);
 m.data=std::move(*limit);assert(encode(m,P::PayloadV2));
 dk::ClipboardPayload excess;
 assert(excess.add(dk::ClipboardFormatId::png,Bytes(maxPayload-17,7))==dk::ClipboardPayloadStatus::ok);
 auto over=dk::sync::encodeClip(excess);assert(over);m.data=std::move(*over);assert(!encode(m,P::PayloadV2));
}
