#include "WindowsTcp.h"
#include <cassert>
#include <array>
int main(){
 using namespace dk::sync::win;
 using namespace std::chrono_literals;
 WinsockRuntime runtime;assert(runtime.ok());
 auto listener=TcpSocket::listenLoopback();assert(listener&&listener->localPort());
 auto deadline=std::chrono::steady_clock::now()+5s;
 auto client=TcpSocket::connectNumeric(L"127.0.0.1",listener->localPort(),deadline);assert(client);
 auto server=listener->acceptOne(deadline);assert(server);
 std::array<std::uint8_t,4> token{1,2,3,4},buffer{};
 assert(client->sendAll(token,deadline));std::size_t p=0;
 while(p<buffer.size()){auto n=server->receive(std::span(buffer).subspan(p),deadline);assert(n&&*n);p+=*n;}
 assert(token==buffer);client->close();auto eof=server->receive(buffer,deadline);assert(eof&&!*eof);
 assert(!TcpSocket::connectNumeric(L"not-an-address",1,deadline));
}
