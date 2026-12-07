#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>
namespace dk::sync {
// Single-worker driver. Tls is the authenticated record provider; Socket is token/record transport.
// Neither a successful mock test nor this driver is evidence of actual TLS authentication.
template<class Socket,class Tls> class SecureChannel {
public:
 using Bytes=std::vector<std::uint8_t>;
 using Deadline=std::chrono::steady_clock::time_point;
private:
 static constexpr std::size_t cap=256*1024;
 Socket socket_;
 std::unique_ptr<Tls> tls_;
 std::function<bool()> gate_;
 Bytes encrypted_;
 bool server_,ready_=false,closed_=false;
 bool refill(Deadline deadline){
  if(!authorized()||encrypted_.size()>=cap)return false;
  std::array<std::uint8_t,16384> b{};
  auto n=socket_.receive(std::span(b).first((std::min)(b.size(),cap-encrypted_.size())),deadline);
  if(!n||!*n||*n>b.size()||*n>cap-encrypted_.size()||!authorized())return false;
  encrypted_.insert(encrypted_.end(),b.begin(),b.begin()+*n);return true;
 }
 bool consume(std::size_t n){if(n>encrypted_.size())return false;encrypted_.erase(encrypted_.begin(),encrypted_.begin()+n);return true;}
public:
 SecureChannel(Socket socket,std::unique_ptr<Tls> tls,bool server,std::function<bool()> gate):socket_(std::move(socket)),tls_(std::move(tls)),gate_(std::move(gate)),server_(server){}
 SecureChannel(const SecureChannel&)=delete;
 SecureChannel& operator=(const SecureChannel&)=delete;
 ~SecureChannel(){close();}
 void close()noexcept{if(!closed_){closed_=true;ready_=false;socket_.close();tls_.reset();encrypted_.clear();}}
 bool authorized(){if(closed_)return false;try{if(gate_&&gate_())return true;}catch(...){}close();return false;}
 // Authenticated application readiness, distinct from a pre-handshake trust gate.
 bool ready(){return ready_&&authorized();}
 bool start(Deadline deadline){
  if(!tls_||ready_||!authorized()){close();return false;}
  try{
   if(server_&&!refill(deadline)){close();return false;}
   for(unsigned rounds=0;rounds<256&&std::chrono::steady_clock::now()<deadline;++rounds){
    if(!authorized())break;
    auto s=tls_->advance(encrypted_);
    if(s.state==Tls::State::Failed||!consume(s.consumed)||!authorized())break;
    if(!s.token.empty()&&!socket_.sendAll(s.token,deadline))break;
    if(s.state==Tls::State::Complete){if(authorized()&&tls_->beginRecords(true)){ready_=true;return true;}break;}
    if(s.state==Tls::State::NeedInput||encrypted_.empty()||!s.consumed){if(!refill(deadline))break;}
   }
  }catch(...){}
  close();return false;
 }
 bool send(std::span<const std::uint8_t> bytes,Deadline deadline){
  if(!ready_||bytes.empty()||bytes.size()>2*1024*1024){close();return false;}
  try{
   while(!bytes.empty()&&std::chrono::steady_clock::now()<deadline){
    if(!authorized())break;
    auto n=(std::min)(bytes.size(),tls_->maxPlaintext());if(!n)break;
    auto sealed=tls_->seal(bytes.first(n),true);
    if(!sealed||sealed->empty()||!authorized()||!socket_.sendAll(*sealed,deadline))break;
    bytes=bytes.subspan(n);
   }
   if(bytes.empty()&&authorized())return true;
  }catch(...){}
  close();return false;
 }
 std::optional<Bytes> receive(Deadline deadline){
  if(!ready_){close();return {};}
  try{
   while(std::chrono::steady_clock::now()<deadline&&authorized()){
    if(encrypted_.empty()&&!refill(deadline))break;
    if(!authorized())break;
    auto r=tls_->open(encrypted_,true);
    if(r.state==Tls::RecordState::NeedInput){if(r.consumed||!refill(deadline))break;continue;}
    if(r.state!=Tls::RecordState::Plaintext||!r.consumed||!consume(r.consumed)||!authorized())break;
    if(!r.plain.empty())return std::move(r.plain);
   }
  }catch(...){}
  close();return {};
 }
};
}
