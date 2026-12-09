#pragma once
#include "../Core/ClipboardPayload.h"
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace dk::sync {
// A deliberately narrow first automatic capture policy: only a positively
// identified Notepad owner, one Unicode format, no explicit exclusion marker.
// It cannot detect secrets typed into Notepad; opt-in is required.
inline bool autoCaptureAllowed(std::wstring_view owner,const ClipboardPayload& p,bool excluded){
 if(excluded||owner.size()!=11||p.formatCount()!=1||p.totalBytes()>65536||!p.valid())return false;
 constexpr std::wstring_view allowed=L"notepad.exe";
 for(std::size_t i=0;i<owner.size();++i){auto c=owner[i];if(c>=L'A'&&c<=L'Z')c+=32;if(c!=allowed[i])return false;}
 const auto* text=p.find(ClipboardFormatId::unicodeText);
 return text&&text->encoding==ClipboardDataEncoding::utf16LittleEndian;
}
struct AutoCaptureItem{
 std::int64_t id=0,crc=0;
 ClipboardPayload payload;
};
// Short producer lock, bounded memory; only the owning service worker accesses
// the database and performs DPAPI. An epoch prevents old captured clips from
// being queued under a newly approved service.
class AutoCaptureMailbox{
 std::mutex mutex_;
 std::atomic<std::uint64_t> epoch_{0};
 std::uint64_t next_=0;
 std::wstring path_;
 std::shared_ptr<const std::atomic_bool> stop_;
 std::deque<AutoCaptureItem> items_;
public:
 std::uint64_t begin(std::wstring path,std::shared_ptr<const std::atomic_bool> stop){
  std::lock_guard<std::mutex> lock(mutex_);
  if(epoch_.load()||!stop||stop->load()||path.empty()||next_==UINT64_MAX)return 0;
  path_=std::move(path);stop_=std::move(stop);items_.clear();epoch_.store(++next_);return next_;
 }
 std::uint64_t epoch()const noexcept{return epoch_.load();}
 void end(std::uint64_t ticket){
  std::lock_guard<std::mutex> lock(mutex_);
  if(!ticket||epoch_.load()!=ticket)return;
  epoch_.store(0);items_.clear();path_.clear();stop_.reset();
 }
 bool submit(std::uint64_t ticket,std::wstring_view path,std::int64_t id,std::int64_t crc,
             std::wstring_view owner,const ClipboardPayload& payload) noexcept{
  try{
   if(!ticket||id<=0||!autoCaptureAllowed(owner,payload,false))return false;
   std::lock_guard<std::mutex> lock(mutex_);
   if(ticket!=epoch_.load()||!stop_||stop_->load()||path!=path_||items_.size()>=32)return false;
   items_.push_back({id,crc,payload});return true;
  }catch(...){return false;}
 }
 std::optional<AutoCaptureItem> take(std::uint64_t ticket){
  std::lock_guard<std::mutex> lock(mutex_);
  if(!ticket||ticket!=epoch_.load()||!stop_||stop_->load()||items_.empty())return {};
  auto item=std::move(items_.front());items_.pop_front();return item;
 }
};
inline AutoCaptureMailbox autoCaptureMailbox;
}
