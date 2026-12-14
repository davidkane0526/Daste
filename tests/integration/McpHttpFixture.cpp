// Test-only owner on loopback. No Win32 backend, profile, clipboard or files.
// A private anonymous pipe acts as the local owner. Never installed or invoked
// by Daste; never put the ephemeral test credential on a command line.
#include "../../DK/Adapters/McpHttpServer.h"
#include "../../DK/Services/NativeMcpSession.h"
#include "../../DK/Services/McpProtocol.h"
#include "../../DK/Services/McpSelectionGrants.h"
#include <charconv>
#include <iostream>
#include <string>
#include <vector>

namespace {
using namespace dk::app;
constexpr std::string_view sample="Silver cloud over a quiet sea";
bool text(selected_text::Frame& frame){
 std::copy(sample.begin(),sample.end(),frame.bytes.data()+6);return frame.finish(sample.size());
}
bool image(selected_image::Frame& frame){
 // Synthetic, full-size opaque preview: no capture backend or screenshot.
 std::vector<std::uint8_t> pixels(256*256*4);
 for(unsigned y=0;y<256;++y)for(unsigned x=0;x<256;++x){
  const auto i=4*(y*256+x);
  pixels[i]=static_cast<std::uint8_t>(x);
  pixels[i+1]=static_cast<std::uint8_t>(y);
  pixels[i+2]=static_cast<std::uint8_t>(x^y);pixels[i+3]=255;
 }
 return frame.set(256,256,pixels);
}
struct Host final:IMcpSession {
 selected_text::Grants grants;
 std::atomic<bool> on=false;
 bool automatic=false;
 McpSharing state()const noexcept override{return on?McpSharing::live:McpSharing::disabled;}
 void enable(bool confirmed)noexcept override{if(confirmed){grants.enable();on=true;}}
 void disable()noexcept override{on=false;grants.disable();}
 bool refresh()noexcept override{return false;}
 bool recentClient()const noexcept override{return grants.recent();}
 std::uint64_t selectionRequest()const noexcept override{return grants.ticket();}
 bool selectionViaHttp(std::uint64_t id)const noexcept override{return grants.viaHttp(id);}
 bool shareSelectedText(std::uint64_t id,std::wstring_view,bool confirmed)noexcept override{
  selected_text::Frame frame;return text(frame)&&grants.approve(id,frame,confirmed);
 }
 void cancelSelection(std::uint64_t id)noexcept override{grants.cancel(id);}
 NativeDiagnosticResult diagnostic()noexcept override{
  NativeDiagnosticSnapshot s{};
  s.version=193;s.uptimeSeconds=840;s.ageMs=8;s.host=HostState::running;s.trayVisible=true;
  s.listener=ListenerState::running;s.syncKnown=true;s.syncEnabled=true;s.syncWorkers=2;s.syncOnline=1;
  s.processKnown=true;s.handles=90;s.workingSetMiB=21;
  return {on?DiagnosticStatus::live:DiagnosticStatus::unavailable,s};
 }
 bool obtain(std::string_view id,selected_text::Frame& frame,bool current)noexcept{
  if(automatic)return text(frame); // only for deterministic cross-SDK equality
  return grants.wait(selected_text::Client::http(id),frame,[&]{return on.load();},current);
 }
 bool requestText(std::string_view id,selected_text::Frame& frame)noexcept override{return obtain(id,frame,false);}
 bool requestTextForCall(std::string_view id,selected_text::Frame& frame)noexcept override{return obtain(id,frame,true);}
 bool requestImage(std::string_view id,selected_image::Frame& f)noexcept override{
  if(automatic)return image(f);
  return grants.wait(selected_text::Client::http(id),f,[&]{return on.load();});
 }
 bool requestImageForCall(std::string_view id,selected_image::Frame& f)noexcept override{
  if(automatic)return image(f);
  return grants.wait(selected_text::Client::http(id),f,[&]{return on.load();},true);
 }
 bool giveImage(){
  selected_image::Frame frame;return image(frame)&&grants.approve(grants.ticket(),frame,true);
 }
 void revokeClient(std::string_view id)noexcept override{grants.revoke(selected_text::Client::http(id));}
 void noteReply(std::string_view id)noexcept override{grants.note(selected_text::Client::http(id));}
};
int runStdio(Host& host){
 host.enable(true);
 dk::mcp::Framer framer;
 std::string line;
 while(std::getline(std::cin,line)){
  line+='\n';
  if(!framer.feed(line,[&]{return host.diagnostic();},[](std::string_view output){
   std::cout<<output<<std::flush;return bool(std::cout);
  },text,image))return 3;
 }
 return 0;
}
}
int main(int argc,char** argv){
 Host host;
 if(argc==2&&std::string_view(argv[1])=="--mcp-stdio")return runStdio(host);
 if(argc!=4&&argc!=5)return 1;
 host.automatic=std::string_view(argv[1])=="--test-parity";
 if(!host.automatic&&std::string_view(argv[1])!="--test-owner")return 1;
 McpHttpOptions opts;
 std::string_view number=argv[2],scope=argv[3];
 const auto result=std::from_chars(number.data(),number.data()+number.size(),opts.port);
 if(result.ec!=std::errc{}||result.ptr!=number.data()+number.size())return 1;
 if(scope=="lan")opts.scope=HttpScope::lan;
 else if(scope=="tailscale")opts.scope=HttpScope::tailscale;
 else if(scope!="loopback")return 1;
 if(argc==5)opts.authority=argv[4];
 McpHttpServer service(host);
 if(service.status().state!=HttpState::off||service.start(opts,true)||!service.configuration(true).empty())return 4;
 host.enable(true);
 if(service.start(opts,false)||!service.credential(true).empty())return 5;
 if(!service.start(opts,true)){std::cout<<"unavailable\n"<<std::flush;return 2;}
 if(service.start(opts,true)||service.rotate(false)||!service.configuration(false).empty()||
    !service.credential(false).empty()||service.credential(true).size()!=64)return 6;
 std::cout<<service.configuration(true)<<std::endl;
 std::string cmd;
 while(std::getline(std::cin,cmd)){
  if(cmd=="exit")break;
  if(cmd=="status"){
   const auto state=service.status();const auto ticket=host.selectionRequest();
   std::cout<<(state.state==HttpState::running)<<" "<<state.activeClients<<" "<<state.recentClients<<" "
            <<host.selectionViaHttp(ticket)<<" "<<host.on.load();
  }else if(cmd=="allow")std::cout<<host.shareSelectedText(host.selectionRequest(),L"",true);
  else if(cmd=="image")std::cout<<host.giveImage();
  else if(cmd=="deny"){host.cancelSelection(host.selectionRequest());std::cout<<"denied";}
  else if(cmd=="rotate"){if(!service.rotate(true,0))return 7;std::cout<<service.configuration(true);}
  else if(cmd=="start"){if(!service.start(opts,true))return 8;std::cout<<service.configuration(true);}
  else if(cmd=="keep"||cmd=="keep-lapsed"||cmd=="keep-malformed"){
   // Owner-selected lifetime: reuse the issued token across a restart.
   auto token=service.credential(true);if(token.size()!=64)return 10;
   if(cmd=="keep-malformed")token[0]='G';
   service.stop();
   if(service.start(opts,true,token,-1)||service.status().state==HttpState::running)return 11;
   const bool ok=service.start(opts,true,token,cmd=="keep-lapsed"?1:0);
   std::fill(token.begin(),token.end(),'\0');
   if(!ok)return 12;
   std::cout<<service.configuration(true);
  }
  else if(cmd=="stop"||cmd=="disable"){
   if(cmd=="disable")host.disable();
   service.stop();
   if(!service.configuration(true).empty()||!service.credential(true).empty())return 9;
   std::cout<<"off";
  }else return 1;
  std::cout<<std::endl;
 }
 service.stop();return 0;
}
