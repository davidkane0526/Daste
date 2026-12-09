#include "../../DK/Adapters/ReceivedTextHistory.h"
#include "TestPayloadProtector.h"
#include <cassert>
using namespace dk::sync;
int main(){
 sqlite3* raw=nullptr;assert(sqlite3_open(":memory:",&raw)==SQLITE_OK);
 std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
 auto exec=[&](const char* sql){assert(sqlite3_exec(raw,sql,nullptr,nullptr,nullptr)==SQLITE_OK);};
 auto scalar=[&](const char* sql){auto q=dk::sqlite_write::prepare(raw,sql);assert(sqlite3_step(q.get())==SQLITE_ROW);return sqlite3_column_int64(q.get(),0);};
 exec("CREATE TABLE Main(lID INTEGER PRIMARY KEY AUTOINCREMENT,lDate INTEGER,mText TEXT,lShortCut INTEGER,lDontAutoDelete INTEGER,CRC INTEGER,bIsGroup INTEGER,lParentID INTEGER,QuickPasteText TEXT,clipOrder REAL,clipGroupOrder REAL,globalShortCut INTEGER,lastPasteDate INTEGER,stickyClipOrder REAL,stickyClipGroupOrder REAL,MoveToGroupShortCut INTEGER,GlobalMoveToGroupShortCut INTEGER); CREATE TABLE Data(lID INTEGER PRIMARY KEY AUTOINCREMENT,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);");
 test::TestPayloadProtector protector;ReceivedTextHistory h(raw,protector);
 const dk::core::DeviceIdentity peer{"peer",std::string(64,'a')};
 wire::Message m{wire::Kind::Create,"event","peer","object",1,{0x2d,0x4e,0x3d,0xd8,0,0xde,0,0}};
 assert(h.apply(m,peer,100,false)==HistoryApplyResult::rejected);
 assert(scalar("SELECT count(*) FROM Main")==0);
 exec("CREATE TRIGGER fail_data BEFORE INSERT ON Data BEGIN SELECT RAISE(ABORT,'fixture'); END");
 assert(h.apply(m,peer,100,true)==HistoryApplyResult::rejected);
 assert(scalar("SELECT count(*) FROM Main")==0);
 assert(scalar("SELECT count(*) FROM sqlite_master WHERE name='daste_received_text_v1'")==0);
 exec("DROP TRIGGER fail_data");
 assert(h.apply(m,peer,100,true)==HistoryApplyResult::applied);
 assert(h.apply(m,peer,100,true)==HistoryApplyResult::duplicate);
 assert(scalar("SELECT count(*) FROM Main")==1);
 assert(scalar("SELECT count(*) FROM Data WHERE ooData=X'2D4E3DD800DE0000'")==1);
 assert(scalar("SELECT count(*) FROM daste_received_text_v1 WHERE local_clip_id=1 AND substr(envelope,1,1)=x'D5'")==1);
 auto conflict=m;conflict.data={66,0,0,0};
 assert(h.apply(conflict,peer,100,true)==HistoryApplyResult::rejected);
 conflict=m;conflict.event="different";assert(h.apply(conflict,peer,100,true)==HistoryApplyResult::rejected);
 auto wrong=peer;wrong.pin=std::string(64,'b');assert(h.apply(m,wrong,100,true)==HistoryApplyResult::rejected);
 exec("DELETE FROM Data;DELETE FROM Main;");
 assert(h.apply(m,peer,100,true)==HistoryApplyResult::duplicate);
 assert(scalar("SELECT count(*) FROM Main")==0);
 // Rich record uses the same transactional writer, with separate receipt
 // storage and cross-protocol identity conflict checks.
 dk::ClipboardPayload payload;
 assert(payload.add(dk::ClipboardFormatId::unicodeText,{65,0,0,0})==dk::ClipboardPayloadStatus::ok);
 std::vector<std::uint8_t> dib(44,0);dib[0]=40;dib[4]=1;dib[8]=1;dib[12]=1;dib[14]=24;
 assert(payload.add(dk::ClipboardFormatId::dib,std::move(dib))==dk::ClipboardPayloadStatus::ok);
 auto data=encodeClip(payload);assert(data);
 wire::Message rich{wire::Kind::PayloadCreate,"rich","peer","rich-object",2,*data};
 assert(h.apply(rich,peer,100,true,wire::Protocol::PayloadV2)==HistoryApplyResult::applied);
 assert(h.apply(rich,peer,100,true,wire::Protocol::PayloadV2)==HistoryApplyResult::duplicate);
 assert(scalar("SELECT count(*) FROM Main")==1&&scalar("SELECT count(*) FROM Data")==2);
 assert(scalar("SELECT count(*) FROM Data WHERE strClipBoardFormat='CF_DIB' AND length(ooData)=44")==1);
 auto cross=m;cross.event=rich.event;cross.object=rich.object;cross.seq=rich.seq;
 assert(h.apply(cross,peer,100,true)==HistoryApplyResult::rejected);
 rich.event=m.event;rich.object=m.object;rich.seq=m.seq;
 assert(h.apply(rich,peer,100,true,wire::Protocol::PayloadV2)==HistoryApplyResult::rejected);
 assert(scalar("SELECT count(*) FROM Main")==1);
}
