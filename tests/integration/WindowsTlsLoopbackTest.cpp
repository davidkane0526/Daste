#include "WindowsTextSession.h"
#include "WindowsCertificate.h"
#include <cassert>
#include <thread>
#include <atomic>
#include <iostream>
int main(int argc,char** argv){
 using namespace dk::sync::win;
 using namespace dk::sync::wire;
 using dk::core::DeviceIdentity;
 using namespace std::chrono_literals;
 // Explicit disposable identities, synthetic data, no production clipboard or database.
 assert(argc==3);DeviceIdentity A{"A",argv[1]},B{"B",argv[2]};assert(A.pin!=B.pin);
 auto a=findLocalCertificate(A.pin),b=findLocalCertificate(B.pin);assert(a&&b);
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
}
