#pragma once
#include "SyncRuntimeTypes.h"
#include "../Sync/TextWire.h"
#include <chrono>
#include <memory>
namespace dk::sync {
// Authenticated channel owns native socket, TLS and credential handles.
class AuthenticatedChannelPort {
public:
 using Deadline=std::chrono::steady_clock::time_point;
 virtual ~AuthenticatedChannelPort()=default;
 virtual bool start(Deadline)=0;
 virtual bool ready()=0;
 virtual bool send(std::span<const std::uint8_t>,Deadline)=0;
 virtual std::optional<wire::Bytes> receive(Deadline)=0;
 virtual void close()noexcept=0;
};
class SyncConnectionPort{
public:
 using Deadline=AuthenticatedChannelPort::Deadline;
 virtual ~SyncConnectionPort()=default;
 // Only the owning worker closes/reopens a listener. A normal accept timeout
 // is not a broken socket and must not cause a rebind.
 virtual SyncFault listenerFault()const noexcept{return SyncFault::bindFailed;}
 virtual bool lostListener()const noexcept{return false;}
 // May prepare a preferred path at a completed bidirectional turn. A true
 // result means the next session can use a reserved replacement channel.
 virtual bool preparePreferred(Deadline){return false;}
 virtual void resetListener()noexcept{}
 virtual std::optional<std::uint16_t> ensureListener(const RuntimeEndpoint&)=0;
 virtual std::unique_ptr<AuthenticatedChannelPort> accept(Deadline)=0;
 virtual std::unique_ptr<AuthenticatedChannelPort> connect(const RuntimeEndpoint&,Deadline)=0;
};
}
