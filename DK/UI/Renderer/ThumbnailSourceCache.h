#pragma once
#include "DibThumbnail.h"
#include <deque>
#include <string>
#include <string_view>
namespace dk {
// Worker-owned bounded CPU cache. Validate exact source bytes, not just ID/CRC.
class ThumbnailSourceCache {
 struct Entry {
  std::int64_t id; unsigned edge; std::string format;
  std::vector<std::uint8_t> source; Thumbnail image;
  std::size_t bytes()const{return source.size()+image.storageBytes();}
 };
 std::deque<Entry> entries_;
 std::size_t bytes_=0,budget_;
 std::uint64_t hits_=0,misses_=0;
public:
 explicit ThumbnailSourceCache(std::size_t budget=8u*1024u*1024u):budget_(budget){}
 const Thumbnail* find(std::int64_t id,unsigned edge,std::string_view format,const std::uint8_t* source,std::size_t size){
  for(auto it=entries_.begin();it!=entries_.end();++it){
   if(it->id!=id||it->edge!=edge||std::string_view(it->format)!=format)continue;
   if(source&&it->source.size()==size&&std::equal(it->source.begin(),it->source.end(),source)){
    ++hits_;std::rotate(it,it+1,entries_.end());return &entries_.back().image;
   }
   bytes_-=it->bytes();entries_.erase(it);break;
  }
  ++misses_;return nullptr;
 }
 void store(std::int64_t id,unsigned edge,std::string_view format,const std::uint8_t* source,std::size_t size,const Thumbnail& image){
  if(!source||!size||image.bgra.empty()||size>budget_||image.storageBytes()>budget_-size)return;
  const auto bytes=size+image.storageBytes();
  if(bytes>budget_/2)return; // Large images still decode, without evicting the entire cache.
  try{
   for(auto it=entries_.begin();it!=entries_.end();++it)if(it->id==id&&it->edge==edge&&std::string_view(it->format)==format){bytes_-=it->bytes();entries_.erase(it);break;}
   while(!entries_.empty()&&(entries_.size()>=48||bytes_>budget_-bytes)){bytes_-=entries_.front().bytes();entries_.pop_front();}
   entries_.push_back({id,edge,std::string(format),std::vector<std::uint8_t>(source,source+size),image});bytes_+=bytes;
  }catch(...){/* Optional cache; result remains valid. */}
 }
 // Idle trim: evict oldest entries until within the given budget.
 void trimTo(std::size_t budget){
  while(!entries_.empty()&&bytes_>budget){bytes_-=entries_.front().bytes();entries_.pop_front();}
 }
 std::size_t bytes()const{return bytes_;}
 std::size_t count()const{return entries_.size();}
 std::uint64_t hits()const{return hits_;}
 std::uint64_t misses()const{return misses_;}
};
}
