#include "SecureChannel.h"
#include <cassert>
#include <deque>
using Bytes=std::vector<std::uint8_t>;
// Synthetic byte transport/record provider, NOT a TLS or encryption test.
struct Pipe {std::deque<std::uint8_t> input;Bytes output;bool closed=false,failWrite=false;unsigned reads=0;};
struct Socket {
 std::shared_ptr<Pipe> p;
 bool sendAll(std::span<const std::uint8_t> b,std::chrono::steady_clock::time_point){if(p->failWrite)return false;p->output.insert(p->output.end(),b.begin(),b.end());return true;}
 std::optional<std::size_t> receive(std::span<std::uint8_t> b,std::chrono::steady_clock::time_point){++p->reads;if(p->input.empty())return 0;auto n=(std::min)(b.size(),std::size_t(2));n=(std::min)(n,p->input.size());for(std::size_t i=0;i<n;++i){b[i]=p->input.front();p->input.pop_front();}return n;}
 void close()noexcept{p->closed=true;}
};
struct FakeTls {
 enum class State{NeedInput,Continue,Complete,Failed};
 enum class RecordState{NeedInput,Plaintext,Closed,Failed};
 struct Step{State state;std::size_t consumed;Bytes token;};
 struct Record{RecordState state;std::size_t consumed;Bytes plain;};
 unsigned step=0;bool fail=false;
 Step advance(std::span<const std::uint8_t> b){if(fail)return {State::Failed,0,{}};if(!step++){return {State::Continue,0,{9}};}if(b.size()<3)return {State::NeedInput,0,{}};return {State::Complete,3,{8}};}
 bool beginRecords(bool a){return a;}
 std::size_t maxPlaintext(){return 3;}
 std::optional<Bytes> seal(std::span<const std::uint8_t> b,bool a){if(!a)return {};Bytes out{static_cast<std::uint8_t>(b.size())};out.insert(out.end(),b.begin(),b.end());return out;}
 Record open(std::span<const std::uint8_t> b,bool){if(b.empty()||b.size()<std::size_t(b[0])+1)return {RecordState::NeedInput,0,{}};return {RecordState::Plaintext,std::size_t(b[0])+1,{b.begin()+1,b.begin()+1+b[0]}};}
};
int main(){
 using C=dk::sync::SecureChannel<Socket,FakeTls>;
 auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 auto p=std::make_shared<Pipe>();p->input={1,2,3,2,7,8,1,6};bool allowed=true;
 C c(Socket{p},std::make_unique<FakeTls>(),false,[&]{return allowed;});assert(c.start(end));assert(p->output==Bytes({9,8}));
 auto a=c.receive(end);assert(a&&*a==Bytes({7,8}));a=c.receive(end);assert(a&&*a==Bytes({6}));assert(c.send(Bytes{1,2,3,4},end));assert(p->output==Bytes({9,8,3,1,2,3,1,4}));allowed=false;assert(!c.send(Bytes{1},end)&&p->closed);
 auto q=std::make_shared<Pipe>();C denied(Socket{q},std::make_unique<FakeTls>(),false,[]{return false;});assert(!denied.start(end)&&q->output.empty()&&q->closed);
 auto r=std::make_shared<Pipe>();r->input={1,2};C incomplete(Socket{r},std::make_unique<FakeTls>(),false,[]{return true;});assert(!incomplete.start(end)&&r->closed);
 auto t=std::make_shared<Pipe>();t->input={1,2,3};C failedWrite(Socket{t},std::make_unique<FakeTls>(),false,[]{return true;});assert(failedWrite.start(end));t->failWrite=true;assert(!failedWrite.send(Bytes{1},end)&&t->closed);
 auto u=std::make_shared<Pipe>();auto fake=std::make_unique<FakeTls>();fake->fail=true;C failedHandshake(Socket{u},std::move(fake),false,[]{return true;});assert(!failedHandshake.start(end)&&u->closed&&u->output.empty());
}
