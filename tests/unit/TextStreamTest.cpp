#include "TextStream.h"
#include <cassert>
int main(){
 using namespace dk::sync::wire;
 using S=TextStream::State;
 Message m{Kind::Create,"e","pc","obj",1,{65,0,0,0}};
 auto b=*encode(m);
 for(std::size_t i=0;i<b.size();++i){
   TextStream s;auto x=s.feed(std::span(b).first(i));assert(x.state==S::NeedInput&&x.consumed==i);
   assert(s.cleanEnd()==(i==0));auto y=s.feed(std::span(b).subspan(i));assert(y.state==S::MessageReady&&y.message->data==m.data&&s.cleanEnd());
 }
 TextStream s;Bytes both=b;both.insert(both.end(),b.begin(),b.end());
 auto x=s.feed(both);assert(x.state==S::MessageReady&&x.consumed==b.size());
 auto y=s.feed(std::span(both).subspan(x.consumed));assert(y.state==S::MessageReady&&s.cleanEnd());
 auto bad=b;bad[0]=255;TextStream invalid;auto z=invalid.feed(bad);assert(z.state==S::Failed&&z.consumed==header&&!invalid.cleanEnd());assert(invalid.feed(b).state==S::Failed);
 bad=b;bad.back()=1;TextStream malformed;assert(malformed.feed(bad).state==S::Failed);
 m.data=Bytes(maxText,0);for(std::size_t i=0;i+2<m.data.size();i+=2)m.data[i]=65;b=*encode(m);
 TextStream big;std::size_t p=0;while(p<b.size()){auto n=(std::min)(std::size_t(16384),b.size()-p);auto a=big.feed(std::span(b).subspan(p,n));assert(a.consumed==n);p+=n;assert(a.state==(p==b.size()?S::MessageReady:S::NeedInput));if(a.message)assert(a.message->data==m.data);}
 assert(big.cleanEnd());
}
