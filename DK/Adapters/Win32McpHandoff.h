#pragma once
#include "Win32McpReadOnlyPipe.h"
#ifdef _WIN32
namespace dk::win32::diagnostic_pipe {
inline constexpr DWORD receiptMagic=0x314b4341;

// No command parser or GUI callback lives here. A successful diagnostics
// response is acknowledged by opening a separately authenticated reader from
// exactly the same, still-live broker process. The two content slots can ONLY send
// an owner-approved pending item back to that broker. No inbound payloads.
class Handoff {
 app::selected_text::Grants grants_;
 Handle receipt_,selected_,image_;
 std::thread worker_,imageWorker_;
 std::atomic_bool active_{false};
 template<class Output>void serve(Identity& local,HANDLE stop,HANDLE pipe)noexcept{
  while(WaitForSingleObject(stop,0)==WAIT_TIMEOUT){
   Operation connect;if(!connect.event)break;
   const BOOL started=ConnectNamedPipe(pipe,&connect.io);
   if(!connect.finish(pipe,started,stop,INFINITE,true)){
    DisconnectNamedPipe(pipe);WaitForSingleObject(stop,15);continue;
   }
   bool sent=false;
   try{
    Handle peer;
    if(local.verify(pipe,true,peer)){
     const auto alive=[&]()noexcept{return active_&&WaitForSingleObject(peer.value,0)==WAIT_TIMEOUT;};
     Output frame;
     if(frame.data()&&grants_.wait(clientKey(peer.value),frame,alive)&&alive()){
      Operation write;
      if(write.event){
       const auto size=static_cast<DWORD>(frame.wireBytes());
       const BOOL ready=WriteFile(pipe,frame.data(),size,nullptr,&write.io);
       sent=write.finish(pipe,ready,stop,200,false,size);
      }
     }
    }
   }catch(...){/* discard the request, never a peer's data or error message */}
   WaitForSingleObject(stop,sent?150:15);
   DisconnectNamedPipe(pipe);
  }
  active_=false;grants_.disable();
 }
public:
 bool start(Identity& self,HANDLE stop){
  receipt_.reset(self.createServer(Endpoint::receipt));
  selected_.reset(self.createServer(Endpoint::selected));
  image_.reset(self.createServer(Endpoint::image));
  if(!receipt_||!selected_||!image_)return false;
  grants_.enable();active_=true;
  worker_=std::thread([this,local=self,stop]()mutable noexcept{serve<app::selected_text::Frame>(local,stop,selected_.value);});
  imageWorker_=std::thread([this,local=self,stop]()mutable noexcept{serve<app::selected_image::Frame>(local,stop,image_.value);});
  return true;
 }
 bool running()const noexcept{return active_.load();}
 void stop()noexcept{
  active_=false;grants_.disable();
  if(worker_.joinable())worker_.join();
  if(imageWorker_.joinable())imageWorker_.join();
  image_.reset();selected_.reset();receipt_.reset();
 }
 // The caller joins the diagnostic worker before destroying the receipt pipe.
 void receipt(Identity& local,HANDLE broker,HANDLE stop)noexcept{
  try{
   Operation connect;if(!connect.event)return;
   const BOOL waiting=ConnectNamedPipe(receipt_.value,&connect.io);
   if(connect.finish(receipt_.value,waiting,stop,150,true)){
    Handle peer;
    if(local.verify(receipt_.value,true,peer)&&GetProcessId(peer.value)==GetProcessId(broker)&&
       WaitForSingleObject(broker,0)==WAIT_TIMEOUT&&grants_.note(clientKey(peer.value))){
     Operation write;
     if(write.event&&active_){
      const BOOL sent=WriteFile(receipt_.value,&receiptMagic,sizeof(receiptMagic),nullptr,&write.io);
      if(write.finish(receipt_.value,sent,stop,100,false,sizeof(receiptMagic)))WaitForSingleObject(stop,75);
     }
    }
   }
  }catch(...){}
  DisconnectNamedPipe(receipt_.value);
 }
 bool recentClient()const noexcept{return running()&&grants_.recent();}
 std::uint64_t selectionRequest()const noexcept{return running()?grants_.ticket():0;}
 bool selectionViaHttp(std::uint64_t t)const noexcept{return running()&&grants_.viaHttp(t);}
 bool selectionWantsImage(std::uint64_t t)const noexcept{return running()&&grants_.wantsImage(t);}
 bool shareSelectedImage(std::uint64_t ticket,unsigned w,unsigned h,std::span<const std::uint8_t> bgra,bool confirmed)noexcept{
  if(!confirmed||!selectionWantsImage(ticket)){grants_.cancel(ticket);return false;}
  app::selected_image::Frame frame;
  if(!frame.set(w,h,bgra)){grants_.cancel(ticket);return false;}
  return grants_.approve(ticket,frame,true);
 }
 bool shareSelectedText(std::uint64_t id,std::wstring_view text,bool confirmed)noexcept{
  app::selected_text::Frame frame;
  if(!confirmed||!id||!active_||text.empty()||text.size()>app::selected_text::maxBytes){
   grants_.cancel(id);return false;
  }
  const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),
   frame.bytes.data()+6,static_cast<int>(app::selected_text::maxBytes),nullptr,nullptr);
  if(n<=0||!frame.finish(static_cast<std::size_t>(n))){grants_.cancel(id);return false;}
  return grants_.approve(id,frame,true);
 }
 void cancelSelection(std::uint64_t ticket)noexcept{grants_.cancel(ticket);}
 void noteReply(std::string_view id)noexcept{grants_.note(app::selected_text::Client::http(id));}
 void revokeClient(std::string_view id)noexcept{grants_.revoke(app::selected_text::Client::http(id));}
 bool requestText(std::string_view id,app::selected_text::Frame& out,bool stateless=false)noexcept{
  return grants_.wait(app::selected_text::Client::http(id),out,[this]{return running();},stateless);
 }
 bool requestImage(std::string_view id,app::selected_image::Frame& out,bool stateless=false)noexcept{
  return out.data()&&grants_.wait(app::selected_text::Client::http(id),out,[this]{return running();},stateless);
 }
 bool requestImageForCall(std::string_view id,app::selected_image::Frame& out)noexcept{return requestImage(id,out,true);}
 bool requestTextForCall(std::string_view id,app::selected_text::Frame& out)noexcept{return requestText(id,out,true);}
};

// Process-local STDIO state. Never set based on an initialize, tool listing,
// malformed request, disconnected snapshot or unsuccessful stdout write.
class BrokerProof {
 Handle owner_;
 bool pending_{},eligible_{};
public:
 Handle* begin()noexcept{owner_.reset();pending_=eligible_=false;return &owner_;}
 void sampled(bool live)noexcept{pending_=live&&owner_;}
 void replied()noexcept{
  if(!pending_)return;
  pending_=false;
  try{
   Identity self;Handle pipe,peer;
   if(!self.load(GetCurrentProcess())||!openReader(self,Endpoint::receipt,pipe,peer,owner_.value))return;
   Operation op;if(!op.event)return;
   DWORD value=0;
   const BOOL done=ReadFile(pipe.value,&value,sizeof(value),nullptr,&op.io);
   eligible_=op.finish(pipe.value,done,nullptr,300,false,sizeof(value))&&value==receiptMagic;
  }catch(...){eligible_=false;}
 }
 template<class Output>bool receive(Output& frame,HANDLE input,Endpoint endpoint)noexcept{
  frame.clear();
  if(!std::exchange(eligible_,false)||!inputOpen(input)||!frame.data())return false;
  try{
   Identity self;Handle pipe,peer;
   if(!self.load(GetCurrentProcess())||!openReader(self,endpoint,pipe,peer,owner_.value))return false;
   Operation read;if(!read.event)return false;
   const auto size=static_cast<DWORD>(frame.wireBytes());
   const BOOL done=ReadFile(pipe.value,frame.data(),size,nullptr,&read.io);
   if(read.finish(pipe.value,done,peer.value,static_cast<DWORD>(app::selected_text::waitMs+500),false,size,input)&&inputOpen(input)&&
      WaitForSingleObject(peer.value,0)==WAIT_TIMEOUT&&frame.valid())return true;
  }catch(...){}
  frame.clear();return false;
 }
 bool selected(app::selected_text::Frame& frame,HANDLE input=nullptr)noexcept{
  return receive(frame,input,Endpoint::selected);
 }
 bool selectedImage(app::selected_image::Frame& frame,HANDLE input=nullptr)noexcept{
  return receive(frame,input,Endpoint::image);
 }
};
}
#endif
