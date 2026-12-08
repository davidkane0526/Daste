#pragma once
#include <cstdint>
#include <mutex>
namespace dk {
// A bounded cross-thread signal for committed history, not clipboard data.
// Receiver and epoch are validated on delivery. A single pending wakeup
// represents any number of commits; consumers refresh the repository.
// The post function must be nonblocking and must never reenter this object.
template<class Receiver> class HistoryCommitSignal {
 std::mutex mutex_;
 Receiver receiver_{};
 std::uintptr_t epoch_=0;
 bool pending_=false;
public:
 void bind(Receiver receiver){
  std::lock_guard<std::mutex> lock(mutex_);
  receiver_=receiver;
  if(++epoch_==0)++epoch_;
  pending_=false;
 }
 void unbind(Receiver receiver){
  std::lock_guard<std::mutex> lock(mutex_);
  if(receiver_==receiver){receiver_={};pending_=false;}
 }
 template<class Post> bool notify(Post&& post){
  std::lock_guard<std::mutex> lock(mutex_);
  if(receiver_==Receiver{}||pending_)return false;
  pending_=post(receiver_,epoch_);
  return pending_;
 }
 bool consume(Receiver receiver,std::uintptr_t epoch){
  std::lock_guard<std::mutex> lock(mutex_);
  if(receiver==Receiver{}||receiver_!=receiver||epoch_!=epoch||!pending_)return false;
  pending_=false;return true;
 }
};
}
