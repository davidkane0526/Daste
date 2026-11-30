#include "WindowsTextSession.h"
#include "WindowsCertificate.h"
#include <cassert>
#include <thread>
#include <atomic>
int main(int argc,char** argv){
 using namespace dk::sync::win;
 using namespace dk::sync::wire;
 using namespace std::chrono_literals;
 // Explicit pre-created test identities, never use actual clipboard or production data.
 assert(argc==3);std::string aPin=argv[1],bPin=argv[2];assert(aPin!=bPin);
 auto a=findLocalCertificate(aPin),b=findLocalCertificate(bPin);assert(a&&b);
 WinsockRuntime runtime;assert(runtime.ok());
 auto listener=TcpSocket::listenLoopback();assert(listener&&listener->localPort());
 auto deadline=std::chrono::steady_clock::now()+20s;
 std::atomic<bool> allowed=true;
 std::jthread server([&]{
  auto sock=listener->acceptOne(deadline);assert(sock);
  WindowsTextSession session(std::move(*sock),true,b.get(),aPin,"B","A",[&]{return allowed.load();});
  assert(session.start(deadline));auto msg=session.receive(deadline);assert(msg&&msg->kind==Kind::Create&&msg->data.size()==1024*1024&&msg->data[0]==65);
  Message ack{Kind::Ack,msg->event,msg->origin,msg->object,msg->seq,{},AckStage::Quarantined};assert(session.send(ack,deadline));
 });
 auto sock=TcpSocket::connectNumeric(L"127.0.0.1",listener->localPort(),deadline);assert(sock);
 WindowsTextSession client(std::move(*sock),false,a.get(),bPin,"A","B",[&]{return allowed.load();});
 assert(client.start(deadline));Message m{Kind::Create,"event","A","object",1,Bytes(maxText,0)};
 for(std::size_t i=0;i+2<m.data.size();i+=2)m.data[i]=65;
 assert(client.send(m,deadline));auto ack=client.receive(deadline);assert(ack&&ack->event==m.event&&!finalAck(*ack,m));allowed=false;assert(!client.send(m,deadline));server.join();
}
