#pragma once
#include "NativeDiagnosticSnapshot.h"
#include "McpSelectedImage.h"
#include "McpHttpControl.h"
#include "McpTools.h"
#include <atomic>

namespace dk::app {
// Local owner controls; neither transport receives a generic action dispatcher.
// Only the final narrow callbacks are designed for authenticated workers.
enum class McpLaunch { restricted, off, commandLine };
enum class McpSharing { restricted, disabled, live, failed };
class IMcpSession {
public:
 virtual ~IMcpSession()=default;
 virtual McpSharing state()const noexcept=0;
 virtual void enable(bool confirmed)noexcept=0;
 virtual void disable()noexcept=0;
 virtual bool refresh()noexcept=0;
 virtual IMcpHttpControl* http()noexcept{return nullptr;}
 virtual bool recentClient()const noexcept=0;
 virtual std::uint64_t selectionRequest()const noexcept=0;
 virtual bool selectionViaHttp(std::uint64_t)const noexcept=0;
 virtual bool selectionWantsImage(std::uint64_t)const noexcept{return false;}
 virtual bool shareSelectedImage(std::uint64_t,unsigned,unsigned,std::span<const std::uint8_t>,bool)noexcept{return false;}
 virtual bool shareSelectedText(std::uint64_t,std::wstring_view,bool confirmed)noexcept=0;
 virtual void cancelSelection(std::uint64_t)noexcept=0;
 virtual NativeDiagnosticResult diagnostic()noexcept=0;
 virtual bool requestText(std::string_view,selected_text::Frame&)noexcept=0;
 virtual bool requestTextForCall(std::string_view,selected_text::Frame&)noexcept{return false;}
 virtual bool requestImage(std::string_view,selected_image::Frame&)noexcept{return false;}
 virtual bool requestImageForCall(std::string_view,selected_image::Frame&)noexcept{return false;}
 virtual void revokeClient(std::string_view)noexcept=0;
 virtual void noteReply(std::string_view)noexcept=0;
 virtual bool hasKernel()const noexcept{return false;}
 virtual mcp::ValueResult invokeKernelTool(std::string_view,const mcp::json::Value&)noexcept{
  return {false,"Kernel diagnostics unavailable in this host."};
 }
};

// The host owns the sampler and bridge for exactly one message loop. A
// failure never retries on a timer, and an ordinary restart has no consent.
template<class Bridge,class Sampler> class NativeMcpSession final:public IMcpSession {
 Bridge& bridge_;
 Sampler& sample_;
 std::atomic<McpSharing> state_;
 IMcpHttpControl* http_=nullptr;
 mcp::KernelInvoke kernel_{};
 bool recent_=false;
 std::uint64_t ticket_=0;
 HttpState httpState_=HttpState::off;
 unsigned activeClients_=0,recentClients_=0;
 void close()noexcept{
  bridge_.stop(); // cancels any content wait before joining HTTP workers
  if(http_)http_->stop();
  recent_=false;ticket_=0;
  httpState_=HttpState::off;activeClients_=recentClients_=0;
 }
public:
 NativeMcpSession(Bridge& bridge,Sampler& sample,McpLaunch mode)noexcept
  :bridge_(bridge),sample_(sample),state_(mode==McpLaunch::restricted?McpSharing::restricted:McpSharing::disabled){
  if(mode==McpLaunch::commandLine)enable(true);
 }
 NativeMcpSession(const NativeMcpSession&)=delete;
 NativeMcpSession& operator=(const NativeMcpSession&)=delete;
 ~NativeMcpSession()override{http_=nullptr;disable();}
 void bindHttp(IMcpHttpControl* control)noexcept{http_=control;}
 void bindKernel(mcp::KernelInvoke kernel)noexcept{kernel_=std::move(kernel);}
 IMcpHttpControl* http()noexcept override{return http_;}
 bool hasKernel()const noexcept override{return static_cast<bool>(kernel_);}
 mcp::ValueResult invokeKernelTool(std::string_view name,const mcp::json::Value& args)noexcept override{
  if(state_!=McpSharing::live||!kernel_)return {false,"Kernel diagnostics unavailable."};
  try{return kernel_(name,args);}catch(...){return {false,"Kernel tool invocation failed."};}
 }
 bool recentClient()const noexcept override{return state_==McpSharing::live&&bridge_.recentClient();}
 std::uint64_t selectionRequest()const noexcept override{return state_==McpSharing::live?bridge_.selectionRequest():0;}
 bool selectionViaHttp(std::uint64_t ticket)const noexcept override{return ticket&&bridge_.selectionViaHttp(ticket);}
 bool selectionWantsImage(std::uint64_t ticket)const noexcept override{return ticket&&bridge_.selectionWantsImage(ticket);}
 bool shareSelectedImage(std::uint64_t ticket,unsigned w,unsigned h,std::span<const std::uint8_t> bgra,bool confirmed)noexcept override{
  return state_==McpSharing::live&&bridge_.shareSelectedImage(ticket,w,h,bgra,confirmed);
 }
 bool shareSelectedText(std::uint64_t ticket,std::wstring_view text,bool confirmed)noexcept override{
  return state_==McpSharing::live&&bridge_.shareSelectedText(ticket,text,confirmed);
 }
 void cancelSelection(std::uint64_t ticket)noexcept override{bridge_.cancelSelection(ticket);}
 NativeDiagnosticResult diagnostic()noexcept override{
  return state_==McpSharing::live?bridge_.diagnostic():NativeDiagnosticResult{};
 }
 bool requestText(std::string_view id,selected_text::Frame& out)noexcept override{
  return state_==McpSharing::live&&bridge_.requestText(id,out);
 }
 bool requestTextForCall(std::string_view id,selected_text::Frame& out)noexcept override{
  return state_==McpSharing::live&&bridge_.requestTextForCall(id,out);
 }
 bool requestImage(std::string_view id,selected_image::Frame& out)noexcept override{
  return state_==McpSharing::live&&bridge_.requestImage(id,out);
 }
 bool requestImageForCall(std::string_view id,selected_image::Frame& out)noexcept override{
  return state_==McpSharing::live&&bridge_.requestImageForCall(id,out);
 }
 void revokeClient(std::string_view id)noexcept override{bridge_.revokeClient(id);}
 void noteReply(std::string_view id)noexcept override{if(state_==McpSharing::live)bridge_.noteReply(id);}
 McpSharing state()const noexcept override{return state_;}
 void enable(bool confirmed)noexcept override{
  if(!confirmed||state_==McpSharing::restricted||state_==McpSharing::live)return;
  if(bridge_.start(true,sample_())&&bridge_.running()){state_=McpSharing::live;return;}
  state_=McpSharing::failed;close();
 }
 void disable()noexcept override{
  if(state_==McpSharing::restricted||state_==McpSharing::disabled)return;
  state_=McpSharing::disabled;close();
 }
 // True only when the visible state changed. Never sample while disabled.
 bool refresh()noexcept override{
  if(state_!=McpSharing::live)return false;
  if(!bridge_.running()){state_=McpSharing::failed;close();return true;}
  bridge_.publish(sample_());
  const bool recent=recentClient();
  const auto ticket=selectionRequest();
  const auto status=http_?http_->status():McpHttpStatus{};
  const bool changed=recent!=recent_||ticket!=ticket_||status.state!=httpState_||
   status.activeClients!=activeClients_||status.recentClients!=recentClients_;
  httpState_=status.state;activeClients_=status.activeClients;recentClients_=status.recentClients;
  recent_=recent;ticket_=ticket;return changed;
 }
};
}
