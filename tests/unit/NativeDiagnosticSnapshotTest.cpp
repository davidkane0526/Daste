#define DASTE_DIAGNOSTIC_BRIDGE_TEST 1
#include "../../DK/Adapters/Win32NativeDiagnosticBridge.h"
#include "../../DK/Services/NativeMcpSession.h"
#include "../../DK/Services/McpSelectionGrants.h"
#include <atomic>
#include <thread>
#include <iostream>
#include <string_view>

using namespace dk::app;
#define CHECK(expr) do{if(!(expr)){std::cerr<<"diagnostic check failed at "<<__LINE__<<": "<<#expr<<'\n';return 1;}}while(false)

static NativeDiagnosticSnapshot fixture(){
 NativeDiagnosticSnapshot s{};
 s.version=191;s.uptimeSeconds=721;s.host=HostState::running;s.listener=ListenerState::running;
 s.listenerRestarts=1;s.syncKnown=true;s.syncEnabled=true;s.syncWorkers=8;
 s.syncOnline=3;s.syncFault=true;s.trayVisible=true;
 return s;
}
static int sessionPolicy(){
 struct FakeBridge {
  bool ready=false,allow=false;
  int starts=0,updates=0,stops=0;
  bool start(bool consent,const NativeDiagnosticSnapshot&)noexcept{
   ++starts;ready=consent&&allow;return ready;
  }
  bool recentClient()const noexcept{return false;}
  std::uint64_t selectionRequest()const noexcept{return 0;}
  bool selectionViaHttp(std::uint64_t)const noexcept{return false;}
  bool selectionWantsImage(std::uint64_t)const noexcept{return false;}
  bool shareSelectedImage(std::uint64_t,unsigned,unsigned,std::span<const std::uint8_t>,bool)noexcept{return false;}
  bool requestImage(std::string_view,selected_image::Frame&)noexcept{return false;}
  bool requestImageForCall(std::string_view,selected_image::Frame&)noexcept{return false;}
  bool shareSelectedText(std::uint64_t,std::wstring_view,bool)noexcept{return false;}
  void cancelSelection(std::uint64_t)noexcept{}
  NativeDiagnosticResult diagnostic()noexcept{return {};}
  bool requestText(std::string_view,selected_text::Frame&)noexcept{return false;}
  bool requestTextForCall(std::string_view,selected_text::Frame&)noexcept{return false;}
  void revokeClient(std::string_view)noexcept{}
  void noteReply(std::string_view)noexcept{}
  bool running()const noexcept{return ready;}
  void publish(const NativeDiagnosticSnapshot&)noexcept{++updates;}
  void stop()noexcept{++stops;ready=false;}
 } bridge;
 unsigned samples=0;
 auto sample=[&]()noexcept{++samples;return fixture();};
 {
  NativeMcpSession locked(bridge,sample,McpLaunch::restricted);
  locked.enable(true);locked.disable();
  CHECK(locked.state()==McpSharing::restricted&&!locked.refresh()&&!samples&&!bridge.starts);
 }
 {
  NativeMcpSession session(bridge,sample,McpLaunch::off);
  session.enable(false); // decline
  CHECK(session.state()==McpSharing::disabled&&!session.refresh()&&!samples&&!bridge.starts);
  session.enable(true); // failed start, no automatic retry or cached permission
  CHECK(session.state()==McpSharing::failed&&samples==1&&bridge.starts==1&&!bridge.ready);
  bridge.allow=true;
  for(int i=0;i<1000;++i)CHECK(!session.refresh());
  session.enable(false);CHECK(samples==1&&!bridge.ready);
  session.enable(true);session.enable(true);
  CHECK(session.state()==McpSharing::live&&bridge.ready&&samples==2&&bridge.starts==2);
  CHECK(!session.refresh()&&bridge.updates==1&&samples==3);
  bridge.ready=false; // worker exited
  CHECK(session.refresh()&&session.state()==McpSharing::failed&&!session.refresh());
  CHECK(samples==3&&bridge.starts==2);
  for(int i=0;i<10000;++i){
   session.enable(true);CHECK(bridge.ready&&session.state()==McpSharing::live);
   session.disable();session.disable();
   CHECK(!bridge.ready&&session.state()==McpSharing::disabled&&!session.refresh());
  }
  CHECK(samples==10003&&bridge.updates==1&&bridge.stops==10002);
  session.enable(true);CHECK(bridge.ready);
 }
 CHECK(!bridge.ready);
 {
  NativeMcpSession restart(bridge,sample,McpLaunch::off);
  CHECK(restart.state()==McpSharing::disabled&&!restart.refresh()&&!bridge.ready);
 }
 {
  NativeMcpSession cli(bridge,sample,McpLaunch::commandLine);
  CHECK(cli.state()==McpSharing::live&&bridge.ready);
  cli.disable();CHECK(!bridge.ready&&!cli.refresh());
 }
 CHECK(!bridge.ready);return 0;
}
static int selectionPolicy(){
 using namespace selected_text;
 using namespace std::chrono;
 Consent state;
 CHECK(!state.open(100,true)&&!state.recent(100));
 state.replied(100);
 CHECK(state.recent(100)&&!state.recent(99)&&!state.recent(30100));
 CHECK(!state.open(110,false));
 auto id=state.open(120,true);
 CHECK(id&&state.pending(120)==id&&!state.open(121,true));
 CHECK(!state.consume(id+1,122,true)&&state.pending(122)==id);
 CHECK(state.consume(id,123,true)&&!state.consume(id,124,true)&&!state.open(125,true));
 state.replied(150);CHECK(!state.open(151,true)); // cooldown
 state.replied(200);
 id=state.open(30000,true);CHECK(id&&state.pending(30199)==id&&!state.pending(30200));
 CHECK(!state.consume(id,30200,true));
 state.replied(30300);state.revoke();CHECK(!state.open(30350,true));
 CHECK(!state.recent(30350));
 id=state.currentCall(30900);CHECK(id&&!state.recent(30901)&&!state.consume(id,50900,true));
 CHECK(!state.currentCall(51000));
 constexpr std::string_view content="Daste sample \xe6\xb5\x8b\xe8\xaf\x95\nGuest prose.";
 CHECK(allowed(content));
 for(auto s:{"","   ","https://invalid","a@example.org","C:\\x","/a/b","test.txt","TOKEN test","paSsWoRd foo",
             "verify 1234","ghp_example","\xc0\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xe2\x80\xae",
             "\xf0\x80\x80\x80","\xe2\x80","\x7f"})CHECK(!allowed(s));
 CHECK(!allowed({"a\0b",3}));
 std::string maximum(maxBytes,' ');maximum.front()='x';
 CHECK(allowed(maximum)&&!allowed(maximum+"x"));
 Frame sample,out;
 CHECK(!sample.finish(0)&&!sample.finish(maxBytes+1));
 std::copy(content.begin(),content.end(),sample.bytes.begin()+6);
 CHECK(sample.finish(content.size())&&sample.text()==content);
 sample.bytes.back()='x';CHECK(sample.text().empty());
 CHECK(sample.finish(content.size()));sample.bytes[3]=2;CHECK(sample.text().empty());
 CHECK(sample.finish(content.size()));
 auto id1=Client::http(std::string(64,'a')),id2=Client::http(std::string(64,'b'));
 CHECK(id1&&id2&&id1.viaHttp()&&!(id1==id2)&&!Client::http("a")&&!Client::http(std::string(64,'g')));
 Client broker{101,300,{}};
 CHECK(broker&&!broker.viaHttp());
 const auto alive=[](){return true;};
 Grants grants;
 CHECK(!grants.note(id1)&&!grants.recent()&&!grants.ticket()&&!grants.wait(id1,out,alive,true));
 grants.enable();
 CHECK(!grants.wait(broker,out,alive,true)&&!grants.wait(id1,out,alive)&&!grants.wait(id1,out,[]{return false;},true));
 auto poll=[&]{
  const auto limit=steady_clock::now()+seconds(2);
  do{if(const auto t=grants.ticket())return t;std::this_thread::yield();}while(steady_clock::now()<limit);
  return std::uint64_t{};
 };
 auto ask=[&](Client client,bool stateless,bool& accepted){
  return std::thread([&,client,stateless]{accepted=grants.wait(client,out,alive,stateless);});
 };
 bool ok=false;
 auto modern=ask(id1,true,ok);
 auto ticket=poll();
 const bool isolated=ticket&&grants.viaHttp(ticket)&&!grants.recent()&&!grants.approve(ticket+1,sample,true);
 grants.revoke(id2);
 Frame different;
 const bool guarded=!grants.wait(id2,different,alive,true)&&grants.ticket()==ticket;
 if(!grants.approve(ticket,sample,true))grants.disable();
 modern.join();CHECK(isolated&&guarded&&ok&&out.text()==content&&!grants.recent());
 CHECK(!grants.approve(ticket,sample,true)&&!grants.wait(id1,out,alive)&&out.text().empty());
 CHECK(grants.note(id1)&&grants.recent()&&!grants.wait(id2,out,alive));
 auto legacy=ask(id1,false,ok);auto next=poll();
 grants.revoke(id1);legacy.join();
 CHECK(next&&next!=ticket&&!ok&&out.text().empty()&&!grants.approve(next,sample,true));
 CHECK(!grants.wait(id1,out,alive)&&grants.recent()); // past activity, not live authority
 CHECK(grants.note(broker)&&!grants.wait(Client{101,301,{}},out,alive));
 auto local=ask(broker,false,ok);ticket=poll();
 const bool localOnly=ticket&&!grants.viaHttp(ticket);
 grants.cancel(ticket);local.join();CHECK(localOnly&&!ok&&out.text().empty()&&!grants.ticket());
 auto decline=ask(id1,true,ok);ticket=poll();
 const bool declined=!grants.approve(ticket,sample,false);
 decline.join();CHECK(ticket&&declined&&!ok&&out.text().empty());
 auto stopped=ask(id1,true,ok);ticket=poll();const auto before=steady_clock::now();
 grants.disable();stopped.join();
 CHECK(ticket&&!ok&&out.text().empty()&&!grants.recent()&&!grants.ticket()&&steady_clock::now()-before<seconds(2));
 grants.enable();CHECK(!grants.wait(id1,out,alive)&&!grants.approve(ticket,sample,true));
 selected_image::Frame image,copy;
 std::array<std::uint8_t,8> pixels={3,2,1,255,6,5,4,255};
 CHECK(image.data()&&copy.data()&&!image.valid());
 CHECK(!image.set(0,1,pixels)&&!image.set(1,0,pixels)&&!image.set(2,2,pixels));
 CHECK(!image.set(257,1,pixels)&&!image.set(1,257,pixels)&&!image.set(~0u,~0u,pixels));
 pixels[7]=254;CHECK(!image.set(2,1,pixels)&&image.rgb().empty());pixels[7]=255;
 CHECK(image.set(2,1,pixels)&&image.valid()&&image.width()==2&&image.height()==1);
 for(unsigned j=0;j<6;++j)CHECK(image.rgb()[j]==j+1);
 image.data()[image.wireBytes()-1]=42;CHECK(!image.valid()&&selected_image::pngBase64(image).empty());
 CHECK(image.set(2,1,pixels));image.data()[3]=0;CHECK(!image.valid());CHECK(image.set(2,1,pixels));
 auto picture=[&]{ok=grants.wait(id1,copy,alive,true);};
 std::thread wrong(picture);ticket=poll();
 const bool safe=ticket&&grants.wantsImage(ticket)&&!grants.approve(ticket,sample,true);
 wrong.join();CHECK(safe&&!ok&&!copy.valid());
 auto mismatch=ask(id1,true,ok);ticket=poll();
 const bool rejected=ticket&&!grants.wantsImage(ticket)&&!grants.approve(ticket,image,true);
 mismatch.join();CHECK(rejected&&!ok&&out.text().empty());
 std::thread approve(picture);ticket=poll();
 const bool expected=ticket&&grants.wantsImage(ticket)&&grants.viaHttp(ticket);
 if(!grants.approve(ticket,image,true))grants.disable();
 approve.join();CHECK(expected&&ok&&copy.valid()&&copy.width()==2&&copy.height()==1);
 CHECK(!grants.approve(ticket,image,true)&&!grants.wantsImage(ticket));
 // The check immediately after approval observes a disconnect. A
 // hypothetical replacement reader must not inherit that approved data.
 unsigned probes=0;std::atomic_bool decided=false;
 std::thread reconnected([&]{
  ok=grants.wait(id1,copy,[&]{
   if(++probes!=2)return true;
   while(!decided)std::this_thread::yield();
   return false;
  },true);
 });
 ticket=poll();
 const bool approved=grants.approve(ticket,image,true);
 if(!approved)grants.cancel(ticket);
 decided=true;reconnected.join();
 CHECK(ticket&&approved&&probes==2&&!ok&&!copy.valid());
 std::thread disconnected(picture);ticket=poll();grants.revoke(id1);disconnected.join();
 CHECK(ticket&&!ok&&!copy.valid());
 for(unsigned n=1;n<=16;n++)CHECK(grants.note(Client{n,1,{}}));
 CHECK(!grants.note(Client{17,1,{}}));grants.revoke(Client{1,1,{}});CHECK(grants.note(Client{17,1,{}}));
 grants.disable();
 return 0;
}
static int portable(){
 CHECK(!selectionPolicy());
 CHECK(!sessionPolicy());
 using namespace diagnostic_wire;
 CHECK(diagnosticListener(false,false,false)==ListenerState::stopped);
 CHECK(diagnosticListener(true,false,true)==ListenerState::paused);
 CHECK(diagnosticListener(true,true,false)==ListenerState::unknown);
 CHECK(diagnosticListener(true,true,true)==ListenerState::running);
 CHECK(bounded(0x100000000ULL)==0xffffffffu);
 constexpr auto tick=0x100000001ULL;
 auto s=fixture();s.processKnown=true;s.handles=233;s.workingSetMiB=117;
 s.privateMiB=88;s.privateWorkingSetMiB=64;s.peakWorkingSetMiB=140;s.cardPreviewKiB=3072;s.openPreviewKiB=9216;s.renderCacheKiB=4096;
 const auto f=encode(s,tick);
 const auto result=decode(f,tick+maxAgeMs);
 const auto& value=result.snapshot;
 CHECK(result.status==DiagnosticStatus::live&&value.ageMs==maxAgeMs);
 CHECK(value.version==191&&value.uptimeSeconds==721&&value.host==HostState::running);
 CHECK(value.listener==ListenerState::running&&value.listenerRestarts==1&&value.trayVisible);
 CHECK(value.syncKnown&&value.syncEnabled&&value.syncFault&&value.syncWorkers==8&&value.syncOnline==3);
 CHECK(value.processKnown&&value.handles==233&&value.workingSetMiB==117);
 CHECK(value.privateMiB==88&&value.privateWorkingSetMiB==64&&value.peakWorkingSetMiB==140);
 CHECK(value.cardPreviewKiB==3072&&value.openPreviewKiB==9216&&value.renderCacheKiB==4096);
 const auto old=decode(f,tick+maxAgeMs+1);
 CHECK(old.status==DiagnosticStatus::stale&&!old.snapshot.version&&!old.snapshot.syncKnown&&!old.snapshot.processKnown);
 CHECK(decode(f,tick-1).status==DiagnosticStatus::invalid);
 CHECK(decode(encode(s,0),tick).status==DiagnosticStatus::invalid);
 auto rejects=[&](unsigned index,std::uint32_t replacement){
  auto malformed=f;malformed[index]=replacement;
  const auto bad=decode(malformed,tick);
  return bad.status==DiagnosticStatus::invalid&&!bad.snapshot.version&&!bad.snapshot.syncKnown&&!bad.snapshot.processKnown;
 };
 CHECK(rejects(0,0)&&rejects(1,1)&&rejects(1,3)&&rejects(2,0)&&rejects(2,1000001));
 CHECK(rejects(6,0)&&rejects(6,3)&&rejects(7,4)&&rejects(8,2));
 CHECK(rejects(9,9)&&rejects(10,9)&&rejects(11,32));
 CHECK(rejects(11,30)&&rejects(11,29)&&rejects(11,15));
 {
  // Memory sizes are only valid with process counters.
  auto hidden=s;hidden.processKnown=false;hidden.handles=hidden.workingSetMiB=0;
  for(unsigned i=14;i<20;++i){auto frame=encode(hidden,tick);frame[i]=1;CHECK(decode(frame,tick).status==DiagnosticStatus::invalid);}
  CHECK(memory_counters::kib(0)==0&&memory_counters::kib(1)==1&&memory_counters::kib(2048)==2&&memory_counters::kib(~0ull)==0xffffffffu);
 }
 NativeDiagnosticSnapshot minimal{};minimal.host=HostState::running;minimal.version=191;
 CHECK(decode(encode(minimal,tick),tick).status==DiagnosticStatus::live);
 minimal.syncKnown=true;minimal.syncEnabled=true;
 CHECK(decode(encode(minimal,tick),tick).status==DiagnosticStatus::invalid);
 return 0;
}

#ifdef _WIN32
using namespace dk::win32;
using namespace dk::win32::diagnostic_pipe;
static int client(std::string_view mode){
 if(mode=="--ignore"){
  Identity local;CHECK(local.load(GetCurrentProcess()));
  const auto name=local.name();
  CHECK(WaitNamedPipeW(name.c_str(),800));
  Handle pipe(CreateFileW(name.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,
    SECURITY_SQOS_PRESENT|SECURITY_ANONYMOUS|FILE_FLAG_OVERLAPPED,nullptr));
  CHECK(pipe);
  // A peer which never reads must be detached rather than blocking service.
  Sleep(750);Frame f{};Operation op;CHECK(op.event);
  const BOOL done=ReadFile(pipe.value,f.data(),sizeof(f),nullptr,&op.io);
  CHECK(!op.finish(pipe.value,done,nullptr,300));
  return 0;
 }
 BrokerProof proof;
 const auto result=readNativeDiagnosticSnapshot(&proof);
 if(mode=="--image"){
  CHECK(result.status==DiagnosticStatus::live);
  selected_image::Frame image;
  CHECK(!proof.selectedImage(image)&&!image.valid());
  proof.replied();CHECK(proof.selectedImage(image)&&image.valid()&&image.width()==2&&image.height()==1);
  for(unsigned j=0;j<6;++j)CHECK(image.rgb()[j]==j+1);
  CHECK(!proof.selectedImage(image)&&!image.valid());return 0;
 }
 if(mode=="--selection"){
  CHECK(result.status==DiagnosticStatus::live);
  selected_text::Frame text;
  CHECK(!proof.selected(text)&&text.text().empty());
  proof.replied();
  CHECK(proof.selected(text)&&text.text()=="Daste sample");
  CHECK(!proof.selected(text)&&text.text().empty());
  return 0;
 }
 if(mode=="--stale"){CHECK(result.status==DiagnosticStatus::stale&&!result.snapshot.version);return 0;}
 if(mode=="--timeout"){CHECK(result.status==DiagnosticStatus::unavailable&&!result.snapshot.version);return 0;}
 const auto& s=result.snapshot;
 CHECK(result.status==DiagnosticStatus::live&&s.host==HostState::running&&s.version==191);
 CHECK(s.listener==(mode=="--paused"?ListenerState::paused:ListenerState::running));
 CHECK(s.syncKnown&&s.syncWorkers==8&&s.syncOnline==3&&s.syncEnabled&&s.syncFault&&s.trayVisible);
 CHECK(s.processKnown&&s.handles);
 return 0;
}
static int child(const wchar_t* option,NativeDiagnosticBridge* owner=nullptr,const NativeDiagnosticSnapshot* sample=nullptr){
 std::wstring exe(32768,L'\0');
 const DWORD n=GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()));
 CHECK(n&&n<exe.size());exe.resize(n);
 std::wstring command=L"\""+exe+L"\" "+option;
 STARTUPINFOW startup{};startup.cb=sizeof(startup);
 PROCESS_INFORMATION info{};
 CHECK(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&info));
 Handle thread(info.hThread),process(info.hProcess);
 const auto start=GetTickCount64();
 while(WaitForSingleObject(process.value,80)==WAIT_TIMEOUT){
  CHECK(GetTickCount64()-start<6500);
  if(owner&&sample)owner->publish(*sample);
  if(owner)if(const auto ticket=owner->selectionRequest()){
   CHECK(owner->recentClient()&&!owner->selectionViaHttp(ticket));
   if(owner->selectionWantsImage(ticket)){
    CHECK(std::wstring_view(option)==L"--image");
    constexpr std::array<std::uint8_t,8> bgra={3,2,1,255,6,5,4,255};
    CHECK(owner->shareSelectedImage(ticket,2,1,bgra,true));
   }else{
    CHECK(std::wstring_view(option)==L"--selection");
    CHECK(owner->shareSelectedText(ticket,L"Daste sample",true));
   }
   CHECK(!owner->shareSelectedText(ticket,L"Repeated",true));
  }
 }
 DWORD code=0;CHECK(GetExitCodeProcess(process.value,&code)&&code==0);
 return 0;
}
static int windows(){
 {
  HANDLE in=nullptr,out=nullptr;CHECK(CreatePipe(&in,&out,nullptr,0));
  Handle reader(in),writer(out);
  CHECK(inputOpen(reader.value));writer.reset();CHECK(!inputOpen(reader.value));
 }

 Identity self;CHECK(self.load(GetCurrentProcess()));
 auto other=self;CHECK(self.matches(other));
 other.session^=1;CHECK(!self.matches(other));
 other=self;other.authentication.HighPart^=1;CHECK(!self.matches(other));
 other=self;other.image+=L".different";CHECK(!self.matches(other));
 other=self;
 for(auto* sid:{other.account,other.logon,other.integrity}){
  DWORD size=SECURITY_MAX_SID_SIZE;
  CHECK(CreateWellKnownSid(WinNullSid,nullptr,sid,&size)&&!self.matches(other));
  other=self;
 }
 auto sample=fixture();
 NativeDiagnosticBridge host;
 CHECK(!host.start(false,sample)&&!host.running());
 CHECK(readNativeDiagnosticSnapshot().status==DiagnosticStatus::unavailable);
 {
  // Separate test namespace, no connection to an installed Daste.
  Handle existing(self.createServer());CHECK(existing);
  CHECK(!host.start(true,sample)&&!host.running()); // reject a pre-existing name
  auto take=[&]()noexcept{return sample;};
  NativeMcpSession unavailable(host,take,McpLaunch::off);
  unavailable.enable(true);CHECK(unavailable.state()==McpSharing::failed&&!host.running());
  Handle writer(CreateFileW(self.name().c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr));
  CHECK(!writer);
  CHECK(readNativeDiagnosticSnapshot().status==DiagnosticStatus::denied); // same PID
 }
 {
  Handle silent(self.createServer());CHECK(silent);
  Operation op;CHECK(op.event);
  const BOOL connected=ConnectNamedPipe(silent.value,&op.io);
  CHECK(!connected&&GetLastError()==ERROR_IO_PENDING);
  const int rc=child(L"--timeout"); // legitimate same-image peer, no frame sent
  SetLastError(ERROR_IO_PENDING);
  CHECK(op.finish(silent.value,connected,nullptr,300,true));
  CHECK(!rc);
 }
 for(auto endpoint:{Endpoint::receipt,Endpoint::selected,Endpoint::image}){
  Handle existing(self.createServer(endpoint));CHECK(existing);
  CHECK(!host.start(true,sample)&&!host.running());
  Handle writer(CreateFileW(self.name(endpoint).c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr));
  CHECK(!writer);
 }
 CHECK(host.start(true,sample)&&host.running());
 CHECK(!host.recentClient()&&!host.selectionRequest());
 CHECK(!child(L"--selection",&host,&sample));
 CHECK(!child(L"--image",&host,&sample));
 CHECK(host.recentClient()&&!host.selectionRequest());
 CHECK(!child(L"--live",&host,&sample));
 CHECK(!child(L"--ignore",&host,&sample));
 sample.listener=ListenerState::paused;host.publish(sample);
 CHECK(!child(L"--paused",&host,&sample));
 Sleep(diagnostic_wire::maxAgeMs+100);
 CHECK(!child(L"--stale"));
 const auto then=GetTickCount64();
 host.stop();host.stop();
 CHECK(GetTickCount64()-then<2000&&!host.running());
 auto take=[&]()noexcept{return sample;};
 {
  NativeMcpSession ui(host,take,McpLaunch::off);
  ui.enable(false);CHECK(!host.running());
  for(int i=0;i<2;++i){
   ui.enable(true);CHECK(host.running()&&ui.state()==McpSharing::live);
   CHECK(!child(L"--paused",&host,&sample));
   ui.disable();CHECK(!host.running()&&readNativeDiagnosticSnapshot().status==DiagnosticStatus::unavailable);
  }
  ui.enable(true);CHECK(host.running());
 }
 CHECK(!host.running());
 CHECK(readNativeDiagnosticSnapshot().status==DiagnosticStatus::unavailable);
 try{NativeDiagnosticBridge owner;CHECK(owner.start(true,sample));throw 1;}catch(int){}
 CHECK(readNativeDiagnosticSnapshot().status==DiagnosticStatus::unavailable);
 return 0;
}
int main(int argc,char** argv){
 if(argc==2)return client(argv[1]);
 CHECK(!portable());
 return windows();
}
#else
int main(){return portable();}
#endif
