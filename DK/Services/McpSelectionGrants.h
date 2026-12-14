#pragma once
#include "McpSelectedImage.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace dk::app::selected_text {
// Private peer routing only. A broker key comes from the verified process
// handle. HTTP passes a per-session nonce, never the server bearer token.
// Neither kind appears in an MCP result, UI label, settings or log.
struct Client {
 std::uint32_t pid{};
 std::uint64_t created{};
 std::array<char,64> id{};
 static Client http(std::string_view nonce)noexcept{
  Client c;
  if(nonce.size()!=c.id.size()||nonce.find_first_not_of("0123456789abcdef")!=std::string_view::npos)return c;
  std::copy(nonce.begin(),nonce.end(),c.id.begin());return c;
 }
 bool viaHttp()const noexcept{return id[0]!=0;}
 explicit operator bool()const noexcept{return viaHttp()||(pid&&created);}
 bool operator==(const Client&)const=default;
};

class Grants {
 struct Slot {Client client;Consent grant;};
 struct Request {
  Slot* slot;
  Frame* text=nullptr;
  selected_image::Frame* image=nullptr;
  std::uint64_t id,serial;
  bool done{},accepted{};
  Request(Slot* s,Frame& f,std::uint64_t n,std::uint64_t t):slot(s),text(&f),id(n),serial(t){}
  Request(Slot* s,selected_image::Frame& f,std::uint64_t n,std::uint64_t t):slot(s),image(&f),id(n),serial(t){}
  void clear()noexcept{if(text)text->clear();if(image)image->clear();}
 };
 std::array<Slot,16> slots_{};
 mutable std::mutex lock_;
 std::condition_variable ready_;
 Request* pending_{}; // borrowed from a waiting transport worker only
 std::uint64_t next_{},lastReply_{};
 bool enabled_{};
 static std::uint64_t now()noexcept{
  using namespace std::chrono;
  return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count())+1;
 }
 Slot* find(const Client& key)noexcept{
  for(auto& s:slots_)if(s.client==key)return &s;
  return nullptr;
 }
 void reject()noexcept{
  if(!pending_)return;
  pending_->clear();pending_->done=true;pending_->accepted=false;
  ready_.notify_all();
 }
 bool open(std::uint64_t ticket)const noexcept{
  return enabled_&&pending_&&!pending_->done&&ticket&&pending_->serial==ticket&&
   pending_->slot->grant.pending(now())==pending_->id;
 }
public:
 void enable()noexcept{std::lock_guard hold(lock_);enabled_=true;}
 void disable()noexcept{
  std::lock_guard hold(lock_);enabled_=false;reject();slots_={};lastReply_=0;
 }
 bool note(const Client& key)noexcept{
  if(!key)return false;
  std::lock_guard hold(lock_);
  if(!enabled_)return false;
  const auto at=now();lastReply_=at;Slot* slot=find(key);
  if(!slot)for(auto& s:slots_)if((!pending_||pending_->slot!=&s)&&!s.grant.recent(at)){
   slot=&s;s.grant.revoke();s.client=key;break;
  }
  if(!slot)return false;
  slot->grant.replied(at);return true;
 }
 void revoke(const Client& key)noexcept{
  if(!key)return;
  std::lock_guard hold(lock_);
  if(pending_&&pending_->slot->client==key)reject();
  if(auto* s=find(key))*s={};
 }
 bool recent()const noexcept{
  std::unique_lock hold(lock_,std::try_to_lock);
  if(!hold||!enabled_)return false;
  const auto at=now();
  return lastReply_&&at>=lastReply_&&at-lastReply_<recentMs;
 }
 // No lock is held while waiting for a human or when calling a transport.
 // Only one request may be visible at once. New requests never replace it.
 template<class Output,class Alive>bool wait(const Client& key,Output& out,Alive alive,bool currentCall=false)noexcept{
  out.clear();if(!key||!alive())return false;
  std::unique_lock hold(lock_);
  Slot one{key,{}};
  auto* slot=currentCall?&one:find(key);
  if(!enabled_||!slot||(currentCall&&!key.viaHttp()))return false;
  const auto id=currentCall?slot->grant.currentCall(now()):slot->grant.open(now(),true);
  if(!id)return false;
  if(pending_){slot->grant.consume(id,now(),false);return false;}
  if(!++next_)++next_;
  Request item{slot,out,id,next_};pending_=&item;
  while(!item.done&&open(item.serial)){
   ready_.wait_for(hold,std::chrono::milliseconds(100));
   hold.unlock();const bool connected=alive();hold.lock();
   // Once this request sees a disconnect, a later reconnect must not
   // revalidate it, even if consent and disconnect arrived together.
   if(!connected){reject();break;}
  }
  slot->grant.consume(id,now(),false);
  pending_=nullptr;
  const bool ok=enabled_&&item.done&&item.accepted;
  hold.unlock();
  if(ok&&alive())return true;
  out.clear();return false;
 }
 std::uint64_t ticket()const noexcept{
  std::unique_lock hold(lock_,std::try_to_lock);
  return hold&&pending_&&open(pending_->serial)?pending_->serial:0;
 }
 bool viaHttp(std::uint64_t ticket)const noexcept{
  std::lock_guard hold(lock_);
  return open(ticket)&&pending_->slot->client.viaHttp();
 }
 bool wantsImage(std::uint64_t ticket)const noexcept{
  std::lock_guard hold(lock_);
  return open(ticket)&&pending_->image;
 }
 bool approve(std::uint64_t ticket,const Frame& value,bool confirmed)noexcept{
  const bool valid=confirmed&&!value.text().empty();
  std::unique_lock hold(lock_,std::try_to_lock);
  if(!hold||!open(ticket))return false;
  if(!pending_->text||!pending_->slot->grant.consume(pending_->id,now(),valid)){reject();return false;}
  pending_->text->bytes=value.bytes;
  pending_->done=pending_->accepted=true;ready_.notify_all();return true;
 }
 bool approve(std::uint64_t ticket,const selected_image::Frame& value,bool confirmed)noexcept{
  const bool valid=confirmed&&value.valid();
  std::unique_lock hold(lock_,std::try_to_lock);
  if(!hold||!open(ticket))return false;
  if(!pending_->image||!pending_->slot->grant.consume(pending_->id,now(),valid)||
     !pending_->image->receive(value)){reject();return false;}
  pending_->done=pending_->accepted=true;ready_.notify_all();return true;
 }
 void cancel(std::uint64_t ticket)noexcept{
  std::lock_guard hold(lock_);if(open(ticket))reject();
 }
};
}
