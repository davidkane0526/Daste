#include "TextWire.h"
#include <cassert>
int main(){using namespace dk::sync::wire;
 // Shared model is independent of SQLite and native wchar_t.
 dk::core::TextEvent event{"event-1","pc-a","clip-1",42,{0x2d,0x4e,0x3d,0xd8,0x00,0xde,0,0}};
 assert(dk::core::validTextEvent(event)&&validText(event.bytes));
 auto badEvent=event;badEvent.bytes={0x3d,0xd8,0,0};assert(!dk::core::validTextEvent(badEvent)&&!validText(badEvent.bytes));
 badEvent=event;badEvent.origin="pc/a";assert(!dk::core::validTextEvent(badEvent));
 badEvent=event;badEvent.seq=-1;assert(!dk::core::validTextEvent(badEvent));
 assert(dk::core::validWireId(std::string(128,'a'))&&!dk::core::validWireId(std::string(129,'a')));
 Message m{Kind::Create,"event-1","pc-a","clip-1",42,{65,0,0,0}};
 auto b=encode(m);assert(b);auto d=decode(*b);assert(d&&d->event==m.event&&d->seq==42&&d->data==m.data);
 assert(bodyLength(std::span(*b).first(header))==b->size()-header);
 for(std::size_t i=0;i<b->size();++i)assert(!decode(std::span(*b).first(i)));
 auto bad=*b;bad.push_back(0);assert(!decode(bad));bad=*b;bad[0]=255;assert(!bodyLength(std::span(bad).first(header)));bad=*b;bad[7]=13;assert(!decode(bad));bad=*b;bad[12]=255;assert(!decode(bad));
 auto invalid=m;invalid.event="bad/id";assert(!encode(invalid));invalid=m;invalid.seq=0;assert(!encode(invalid));invalid=m;invalid.data={0,0,0,0};assert(!encode(invalid));
 Message ack{Kind::Ack,m.event,m.origin,m.object,m.seq,{},AckStage::Quarantined};auto a=encode(ack);assert(a&&decode(*a)&&!finalAck(*decode(*a),m));ack.stage=AckStage::Applied;a=encode(ack);assert(a&&finalAck(*decode(*a),m));ack.seq++;assert(!finalAck(ack,m));ack.seq--;ack.object="wrong";assert(!finalAck(ack,m));ack.data={1};assert(!encode(ack));
 m.data=Bytes(maxText,0);for(std::size_t i=0;i+2<m.data.size();i+=2)m.data[i]=65;b=encode(m);assert(b&&decode(*b));m.data.push_back(0);m.data.push_back(0);assert(!encode(m));
}
