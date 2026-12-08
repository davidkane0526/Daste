#include "WindowsTextSession.h"
#include "WindowsPeerProbe.h"
#include "WindowsCertificate.h"
#include <cassert>
#include <thread>
#include <atomic>
#include <iostream>
#include <cstdio>
int main(int argc,char** argv){
 using namespace dk::sync::win;
 using namespace dk::sync::wire;
 using dk::core::DeviceIdentity;
 using namespace std::chrono_literals;
 // Explicit disposable identities, synthetic data, no production clipboard or database.
 assert(argc==3);DeviceIdentity A{"A",argv[1]},B{"B",argv[2]};assert(A.pin!=B.pin);
 auto a=findLocalCertificate(A.pin),b=findLocalCertificate(B.pin);assert(a&&b);
 // First ClientHello must be generated before involving TCP or the peer.
 {
  SchannelHandshake hello(false,a.get(),B.pin);
  const auto first=hello.advance({});
  if(first.state!=SchannelHandshake::State::Continue||first.token.empty()){
   // Test-only differential diagnosis: no sockets, no credential contents logged,
   // no fallback in the actual session. Fresh handles for each experiment.
   for(bool withCert:{false,true})for(bool withName:{false,true})for(bool manualRequest:{false,true}){
    CredHandle cred{};CtxtHandle ctx{};SecInvalidateHandle(&cred);SecInvalidateHandle(&ctx);
    PCCERT_CONTEXT cert=a.get();
    SCHANNEL_CRED settings{};settings.dwVersion=SCHANNEL_CRED_VERSION;
    settings.grbitEnabledProtocols=SP_PROT_TLS1_2_CLIENT;
    settings.dwFlags=SCH_CRED_MANUAL_CRED_VALIDATION|SCH_CRED_NO_DEFAULT_CREDS;
    if(withCert){settings.cCreds=1;settings.paCred=&cert;}
    TimeStamp expiry{};
    auto rc=AcquireCredentialsHandleW(nullptr,const_cast<wchar_t*>(UNISP_NAME_W),SECPKG_CRED_OUTBOUND,nullptr,&settings,nullptr,nullptr,&cred,&expiry);
    std::fprintf(stderr,"ClientHello diagnostic cert=%d target=%d manual-request=%d acquire=0x%08lx",withCert,withName,manualRequest,static_cast<unsigned long>(rc));
    if(rc==SEC_E_OK){
     SecBuffer outputs[2]{{0,SECBUFFER_TOKEN,nullptr},{0,SECBUFFER_ALERT,nullptr}};
     SecBufferDesc desc{SECBUFFER_VERSION,2,outputs};ULONG attrs=0;
     ULONG flags=ISC_REQ_SEQUENCE_DETECT|ISC_REQ_REPLAY_DETECT|ISC_REQ_CONFIDENTIALITY|ISC_REQ_ALLOCATE_MEMORY|ISC_REQ_STREAM|ISC_REQ_USE_SUPPLIED_CREDS;
     if(manualRequest)flags|=ISC_REQ_MANUAL_CRED_VALIDATION;
     wchar_t target[]=L"daste-peer.invalid";
     rc=InitializeSecurityContextW(&cred,nullptr,withName?target:nullptr,flags,0,0,nullptr,0,&ctx,&desc,&attrs,nullptr);
     std::fprintf(stderr," initial=0x%08lx token-size=%lu",static_cast<unsigned long>(rc),static_cast<unsigned long>(outputs[0].cbBuffer));
     if(outputs[1].pvBuffer&&outputs[1].pvBuffer!=outputs[0].pvBuffer)FreeContextBuffer(outputs[1].pvBuffer);
     if(outputs[0].pvBuffer)FreeContextBuffer(outputs[0].pvBuffer);
    }
    if(SecIsValidHandle(&ctx))DeleteSecurityContext(&ctx);
    if(SecIsValidHandle(&cred))FreeCredentialsHandle(&cred);
    std::fprintf(stderr,"\n");std::fflush(stderr);
   }
  }
  assert(first.state==SchannelHandshake::State::Continue&&!first.token.empty());
 }
 WinsockRuntime runtime;assert(runtime.ok());
 auto listener=TcpSocket::listenLoopback();assert(listener&&listener->localPort());
 auto deadline=std::chrono::steady_clock::now()+20s;
 std::atomic<bool> allowed=true,clientDone=false;
 std::jthread server([&]{
  auto sock=listener->acceptOne(deadline);assert(sock);
  WindowsTextSession session(std::move(*sock),true,b.get(),B,A,[&](const DeviceIdentity& p){return p==A;});
  assert(session.start(deadline));auto msg=session.receive(deadline);assert(msg&&msg->kind==Kind::Create&&msg->data.size()==maxText&&msg->data[0]==65);
  for(std::size_t i=0;i+2<msg->data.size();i+=2)assert(msg->data[i]==65&&msg->data[i+1]==0);
  Message ack{Kind::Ack,msg->event,msg->origin,msg->object,msg->seq,{},AckStage::Quarantined};assert(session.send(ack,deadline));
  Message reply{Kind::Create,"reply","B","reply-clip",1,{66,0,0,0}};assert(session.send(reply,deadline));
  clientDone.wait(false);
 });
 auto sock=TcpSocket::connectNumeric(L"127.0.0.1",listener->localPort(),deadline);assert(sock);
 WindowsTextSession client(std::move(*sock),false,a.get(),A,B,[&](const DeviceIdentity& p){return p==B&&allowed.load();});
 assert(client.start(deadline));Message m{Kind::Create,"event","A","object",1,Bytes(maxText,0)};
 for(std::size_t i=0;i+2<m.data.size();i+=2)m.data[i]=65;
 assert(client.send(m,deadline));auto ack=client.receive(deadline);assert(ack&&ack->event==m.event&&!finalAck(*ack,m));
 auto reply=client.receive(deadline);assert(reply&&reply->origin=="B"&&reply->data==Bytes({66,0,0,0}));
 allowed=false;assert(!client.send(m,deadline));assert(!client.receive(deadline));clientDone=true;clientDone.notify_one();server.join();
 std::cout<<"Mutually pinned TLS loopback, bidirectional payload and revoked gate passed\n";
 // A valid but different expected certificate pin must fail on the verifying endpoint.
 auto badPin=[](std::string pin){pin[0]=pin[0]=='a'?'b':'a';return pin;};
 for(bool wrongServerPin:{false,true}){
  auto l=TcpSocket::listenLoopback();assert(l&&l->localPort());auto end=std::chrono::steady_clock::now()+10s;
  DeviceIdentity expectedA=A,expectedB=B;
  if(wrongServerPin)expectedB.pin=badPin(B.pin);else expectedA.pin=badPin(A.pin);
  std::atomic<bool> serverStarted=false;
  std::jthread worker([&]{auto s=l->acceptOne(end);assert(s);
   WindowsTextSession session(std::move(*s),true,b.get(),B,expectedA,[&](const DeviceIdentity& p){return p==expectedA;});
   serverStarted=session.start(end);
  });
  auto s=TcpSocket::connectNumeric(L"127.0.0.1",l->localPort(),end);assert(s);
  WindowsTextSession bad(std::move(*s),false,a.get(),A,expectedB,[&](const DeviceIdentity& p){return p==expectedB;});
  bool started=bad.start(end);bad.close();worker.join();
  if(wrongServerPin)assert(!started);else assert(!serverStarted.load());
 }
 // Local identity mismatch or a denied trust gate cannot start an application session.
 {auto wrong=A;wrong.pin=badPin(A.pin);
  WindowsTextSession bad(TcpSocket{},false,a.get(),wrong,B,[](const DeviceIdentity&){return true;});
  assert(!bad.start(std::chrono::steady_clock::now()+1s));}
 {WindowsTextSession denied(TcpSocket{},false,a.get(),A,B,[](const DeviceIdentity&){return false;});
  assert(!denied.start(std::chrono::steady_clock::now()+1s));}
 std::cout<<"Wrong peer pins, local identity mismatch and denied gate rejected\n";
 // The production-candidate probe uses explicit interface binding and a separate
 // authenticated control protocol, not synthetic clipboard messages.
 for(int mode=0;mode<3;++mode){
  auto l=TcpSocket::listenNumeric(L"127.0.0.1",0);assert(l&&l->localPort());
  auto end=std::chrono::steady_clock::now()+10s;
  DeviceIdentity serverPeer=A;if(mode==1)serverPeer.pin=badPin(A.pin);
  PeerProbeResult sr=PeerProbeResult::failed;
  std::jthread worker([&]{auto s=l->acceptOne(end);assert(s);
   sr=probePeer(std::move(*s),true,b.get(),B,serverPeer,[&](const DeviceIdentity& p){return p==serverPeer&&mode!=2;},end);
  });
  auto s=TcpSocket::connectNumeric(L"127.0.0.1",l->localPort(),end);assert(s);
  auto cr=probePeer(std::move(*s),false,a.get(),A,B,[&](const DeviceIdentity& p){return p==B;},end);
  worker.join();
  if(mode==0){assert(cr==PeerProbeResult::authenticated&&sr==PeerProbeResult::authenticated);}
  else{assert(cr!=PeerProbeResult::authenticated&&sr!=PeerProbeResult::authenticated);}
 }
 std::cout<<"Explicit interface probe, wrong pin and denied peer passed\n";
}
