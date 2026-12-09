#include "LiveFramePort.h"
#include <cassert>
#include <chrono>
#include <deque>
using namespace dk::sync;
struct Channel{
 using Deadline=std::chrono::steady_clock::time_point;
 std::deque<wire::Bytes> chunks;
 bool ready(){return true;}
 bool send(std::span<const std::uint8_t> data,Deadline){chunks.emplace_back(data.begin(),data.end());return true;}
 std::optional<wire::Bytes> receive(Deadline){if(chunks.empty())return {};auto b=std::move(chunks.front());chunks.pop_front();return b;}
};
int main(){
 Channel c;LiveFramePort<Channel> port(c,3*1024*1024);const auto end=Channel::Deadline{};
 wire::Bytes data(2*1024*1024+5,42);assert(port.send(data,end)&&port.receive(end)==std::optional<wire::Bytes>(data));
 assert(port.send({},end)&&port.receive(end)==std::optional<wire::Bytes>(wire::Bytes{}));
 LiveFramePort<Channel> small(c,4);assert(!small.send({1,2,3,4,5},end));
 c.chunks.push_back({0,0,0,5});assert(!small.receive(end));
 c.chunks.push_back({0,0,0,2});c.chunks.push_back({1});assert(!small.receive(end));
}
