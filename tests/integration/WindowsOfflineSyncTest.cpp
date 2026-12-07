#include "WindowsTextSession.h"
#include "WindowsCertificate.h"
#include "OfflineSyncExchange.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include <iostream>
using namespace dk::sync;
using namespace dk::sync::win;
using dk::core::DeviceIdentity;
namespace fs=std::filesystem;
struct Db {
 sqlite3* p=nullptr;
 explicit Db(const fs::path& path){assert(sqlite3_open16(path.c_str(),&p)==SQLITE_OK);}
 ~Db(){assert(sqlite3_close(p)==SQLITE_OK);}
 Db(const Db&)=delete;
 void exec(const char* sql){assert(sqlite3_exec(p,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
 int count(const char* sql){sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(p,sql,-1,&s,nullptr)==SQLITE_OK);assert(sqlite3_step(s)==SQLITE_ROW);int n=sqlite3_column_int(s,0);sqlite3_finalize(s);return n;}
};
static void setup(Db& db,const fs::path& migrations,const DeviceIdentity& local,const DeviceIdentity& peer){
 db.exec("CREATE TABLE Main(lID INTEGER PRIMARY KEY AUTOINCREMENT,lDate INTEGER,mText TEXT,lShortCut INTEGER,lDontAutoDelete INTEGER,CRC INTEGER,bIsGroup INTEGER,lParentID INTEGER,QuickPasteText TEXT,clipOrder REAL,clipGroupOrder REAL,globalShortCut INTEGER,lastPasteDate INTEGER,stickyClipOrder REAL,stickyClipGroupOrder REAL,MoveToGroupShortCut INTEGER,GlobalMoveToGroupShortCut INTEGER); CREATE TABLE Data(lID INTEGER PRIMARY KEY AUTOINCREMENT,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);");
 for(const auto* name:{"001.sql","002_inbox.sql","003_peer.sql","004_applied.sql"}){
  std::ifstream file(migrations/name);assert(file);std::stringstream data;data<<file.rdbuf();db.exec(data.str().c_str());
 }
 dk::core::PairingSession pairing;
 assert(pairing.begin(local,{peer,"Fixture device"},dk::core::PairingSession::Clock::now()));
 assert(PeerStore(db.p).approve(pairing,peer,true));
}
int main(int argc,char** argv){
 using namespace std::chrono_literals;
 using wire::Kind;using wire::AckStage;
 assert(argc==5);
 const DeviceIdentity A{"A",argv[1]},B{"B",argv[2]};
 auto a=findLocalCertificate(A.pin),b=findLocalCertificate(B.pin);assert(a&&b);
 const fs::path migrations=argv[3],dir=argv[4],pa=dir/"sender.db",pb=dir/"receiver.db";
 assert(!fs::exists(pa)&&!fs::exists(pb));
 {Db da(pa),db(pb);setup(da,migrations,A,B);setup(db,migrations,B,A);
  da.exec("INSERT INTO Main(lID,mText,bIsGroup,clipOrder) VALUES(1,'fixture',0,1); INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(1,'CF_UNICODETEXT',X'2D4E3DD800DE0000');");
  assert(PeerStore(da.p).queueText(1,A.id,B.id,B.pin,"event-a","object-a",true));
  da.exec("UPDATE Data SET ooData=X'42000000'");
 }
 WinsockRuntime runtime;assert(runtime.ok());
 // Both databases are reopened on every attempt. Each worker owns its handle.
 auto round=[&](bool reverse,int mode,std::int64_t now){
  const auto& source=reverse?B:A;const auto& destination=reverse?A:B;
  const auto& from=reverse?pb:pa;const auto& to=reverse?pa:pb;
  auto certFrom=reverse?b.get():a.get(),certTo=reverse?a.get():b.get();
  auto listener=TcpSocket::listenLoopback();assert(listener&&listener->localPort());
  auto end=std::chrono::steady_clock::now()+15s;
  ExchangeResult received=ExchangeResult::Rejected;
  std::jthread worker([&]{
   Db db(to);auto sock=listener->acceptOne(end);assert(sock);
   WindowsTextSession session(std::move(*sock),true,certTo,destination,source,[&](const DeviceIdentity& p){return p==source&&PeerStore(db.p).trusted(p.id,p.pin);});
   assert(session.start(end));
   if(mode==1){
    // Simulate receiver commit followed by connection loss before final ACK.
    auto m=session.receive(end);assert(m&&m->kind==Kind::Create);
    TextEvent e{m->event,m->origin,m->object,static_cast<std::int64_t>(m->seq),m->data};
    assert(TextInbox(db.p).receive(e,source.id,source.pin,true)==Receipt::Duplicate);
    assert(OfflineTextImport(db.p).apply(e,source.id,source.pin,100,true)==ApplyResult::Applied);
    session.close();return;
   }
   OfflineSyncExchange<WindowsTextSession> exchange(db.p,session);
   received=exchange.receiveOne(100,end,[&](const TextEvent&){assert(mode!=2);return mode==3;});
  });
  Db db(from);auto sock=TcpSocket::connectNumeric(L"127.0.0.1",listener->localPort(),end);assert(sock);
  WindowsTextSession session(std::move(*sock),false,certFrom,source,destination,[&](const DeviceIdentity& p){return p==destination&&PeerStore(db.p).trusted(p.id,p.pin);});
  assert(session.start(end));OfflineSyncExchange<WindowsTextSession> exchange(db.p,session);
  const auto sent=exchange.sendNext(now,end);
  session.close();worker.join();
  if(mode==0){assert(sent==ExchangeResult::Deferred&&received==ExchangeResult::Deferred);}
  else if(mode==1){assert(sent==ExchangeResult::Disconnected);}
  else {assert(sent==ExchangeResult::Applied&&received==ExchangeResult::Applied);}
 };
 round(false,0,0);
 {Db da(pa),db(pb);assert(da.count("SELECT count(*) FROM dk_sync_outbox")==1);assert(db.count("SELECT count(*) FROM Main")==0);assert(db.count("SELECT count(*) FROM dk_text_inbox")==1);}
 round(false,1,1000);
 {Db da(pa),db(pb);assert(da.count("SELECT count(*) FROM dk_sync_outbox")==1);assert(db.count("SELECT count(*) FROM Main")==1);}
 round(false,2,3000);
 {Db da(pa),db(pb);assert(da.count("SELECT count(*) FROM dk_sync_outbox")==0);assert(da.count("SELECT count(*) FROM dk_text_payloads")==0);assert(db.count("SELECT count(*) FROM Main")==1);assert(db.count("SELECT count(*) FROM Data WHERE ooData=X'2D4E3DD800DE0000'")==1);
  assert(!PeerStore(db.p).queueText(1,B.id,A.id,A.pin,"forwarded","forwarded-object",true));
  db.exec("INSERT INTO Main(lID,mText,bIsGroup,clipOrder) VALUES(2,'reply',0,2); INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(2,'CF_UNICODETEXT',X'43000000');");
  assert(PeerStore(db.p).queueText(2,B.id,A.id,A.pin,"event-b","object-b",true));
 }
 round(true,3,0);
 {Db da(pa),db(pb);assert(db.count("SELECT count(*) FROM dk_sync_outbox")==0);assert(da.count("SELECT count(*) FROM Main")==2);assert(da.count("SELECT count(*) FROM Data WHERE ooData=X'43000000'")==1);}
 std::cout<<"Offline two-database pinned TLS exchange: quarantine, lost ACK, replay, no forwarding and reverse delivery passed\n";
}
