#pragma once

namespace dk::app {
// Local, owner-thread control only. Neither stdio nor the read-only snapshot
// receives this interface. It has no settings, profile or clipboard dependency.
enum class McpLaunch { restricted, off, commandLine };
enum class McpSharing { restricted, disabled, live, failed };
class IMcpSession {
public:
 virtual ~IMcpSession()=default;
 virtual McpSharing state()const noexcept=0;
 virtual void enable(bool confirmed)noexcept=0;
 virtual void disable()noexcept=0;
};

// The host owns the sampler and bridge for exactly one message loop. A
// failure never retries on a timer, and an ordinary restart has no consent.
template<class Bridge,class Sampler> class NativeMcpSession final:public IMcpSession {
 Bridge& bridge_;
 Sampler& sample_;
 McpSharing state_;
public:
 NativeMcpSession(Bridge& bridge,Sampler& sample,McpLaunch mode)noexcept
  :bridge_(bridge),sample_(sample),state_(mode==McpLaunch::restricted?McpSharing::restricted:McpSharing::disabled){
  if(mode==McpLaunch::commandLine)enable(true);
 }
 NativeMcpSession(const NativeMcpSession&)=delete;
 NativeMcpSession& operator=(const NativeMcpSession&)=delete;
 ~NativeMcpSession()override{disable();}
 McpSharing state()const noexcept override{return state_;}
 void enable(bool confirmed)noexcept override{
  if(!confirmed||state_==McpSharing::restricted||state_==McpSharing::live)return;
  if(bridge_.start(true,sample_())&&bridge_.running()){state_=McpSharing::live;return;}
  bridge_.stop();state_=McpSharing::failed;
 }
 void disable()noexcept override{
  if(state_==McpSharing::restricted||state_==McpSharing::disabled)return;
  bridge_.stop();state_=McpSharing::disabled;
 }
 // True only when the visible state changed. Never sample while disabled.
 bool refresh()noexcept{
  if(state_!=McpSharing::live)return false;
  if(!bridge_.running()){bridge_.stop();state_=McpSharing::failed;return true;}
  bridge_.publish(sample_());return false;
 }
};
}
