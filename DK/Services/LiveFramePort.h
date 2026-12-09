#pragma once
#include "../Sync/TextWire.h"
#include <algorithm>

namespace dk::sync {
// Portable authenticated-frame adapter. The transport must provide bounded
// send/receive, deadlines and a verified trust gate; no Win32 or SQLite.
template<class Channel> class LiveFramePort {
 Channel& channel_;
 std::size_t limit_;
 using Deadline=typename Channel::Deadline;
 bool readExact(wire::Bytes& dst,std::size_t n,Deadline end){
  dst.clear();dst.reserve(n);
  while(dst.size()<n){
   auto part=channel_.receive(end);
   if(!part||part->empty()||part->size()>n-dst.size())return false;
   dst.insert(dst.end(),part->begin(),part->end());
  }
  return true;
 }
public:
 LiveFramePort(Channel& channel,std::size_t limit):channel_(channel),limit_(limit){}
 bool send(const wire::Bytes& bytes,Deadline end){
  if(bytes.size()>limit_||bytes.size()>UINT32_MAX||!channel_.ready())return false;
  wire::Bytes len;wire::put(len,bytes.size(),4);if(!channel_.send(len,end))return false;
  auto rest=std::span<const std::uint8_t>(bytes);
  while(!rest.empty()){
   const auto n=(std::min)(rest.size(),std::size_t(1024*1024));
   if(!channel_.send(rest.first(n),end))return false;rest=rest.subspan(n);
  }
  return true;
 }
 std::optional<wire::Bytes> receive(Deadline end){
  wire::Bytes len,data;
  if(!channel_.ready()||!readExact(len,4,end))return {};
  const auto n=wire::get(len,0,4);if(n>limit_)return {};
  if(!readExact(data,static_cast<std::size_t>(n),end)||!channel_.ready())return {};
  return data;
 }
};
}
