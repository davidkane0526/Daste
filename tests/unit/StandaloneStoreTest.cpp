#include "../../DK/Standalone/DasteStore.h"
#include <cassert>
#include <filesystem>
#include "../../DK/Standalone/PanelSettings.h"
#include "../../DK/Standalone/LegacyImportScan.h"
#include "../../DK/Standalone/DittoHistoryImport.h"
#include "../../DK/Standalone/StandaloneHistoryRepository.h"
#include "../../DK/Standalone/StandaloneSyncPort.h"
#include "TestPayloadProtector.h"
int main(){
 using namespace dk::standalone;
 const PanelSettings custom{PanelColorMode::light,360,false,PanelMaterial::mica,PanelShortcut::ctrlAltV};
 const auto decoded=decodePanelSettings(encodePanelSettings(custom));
 assert(decoded.color==PanelColorMode::light&&decoded.width==360&&!decoded.hideOnDeactivate);
 assert(decoded.material==PanelMaterial::mica&&decoded.shortcut==PanelShortcut::ctrlAltV);
 const auto legacy=decodePanelSettings(std::array<std::uint32_t,4>{1,1,360,0});
 assert(legacy.color==PanelColorMode::light&&legacy.width==360&&!legacy.hideOnDeactivate);
 assert(legacy.material==PanelMaterial::solid);
 const auto v2=decodePanelSettings(std::array<std::uint32_t,5>{2,1,360,0,1});
 assert(v2.material==PanelMaterial::acrylic&&v2.shortcut==PanelShortcut::ctrlShiftV);
 assert(decodePanelSettings(PanelSettingsRecord{3,1,360,0,99,0}).width==460);
 assert(decodePanelSettings(PanelSettingsRecord{3,9,360,0,1,0}).color==PanelColorMode::dark);
 assert(decodePanelSettings(PanelSettingsRecord{3,1,999,0,1,0}).width==460);
 assert(decodePanelSettings(PanelSettingsRecord{3,1,360,2,1,0}).hideOnDeactivate);
 assert(decodePanelSettings(PanelSettingsRecord{3,1,360,0,1,99}).width==460);

 using namespace dk;using namespace dk::standalone;DasteStore store;assert(store.open(":memory:"));assert(store.ready());
 ClipboardPayload text;const std::uint8_t bytes[]={0x44,0x00,0x61,0x00,0x73,0x00,0x74,0x00,0x65,0x00,0x00,0x00};
 assert(text.addCopy(ClipboardFormatId::unicodeText,bytes,sizeof(bytes))==ClipboardPayloadStatus::ok);
 auto first=store.save(text,"test.exe");assert(first&&*first>0);auto saved=store.load(*first);assert(saved&&*saved==text);
 auto rows=store.list();assert(rows.size()==1&&rows[0].id==*first&&rows[0].preview=="Daste");
 assert(store.setPinned(*first,true));assert(store.setFavorite(*first,true));rows=store.list("ast");assert(rows.size()==1&&rows[0].pinned&&rows[0].favorite);
 auto duplicate=store.save(text,"test.exe");assert(duplicate&&*duplicate==*first);assert(store.list().size()==1);
 ClipboardPayload image;assert(image.add(ClipboardFormatId::png,std::vector<std::uint8_t>{1,2,3,4})==ClipboardPayloadStatus::ok);
 auto second=store.save(image,"paint.exe");assert(second&&*second!=*first);auto imageData=store.load(*second);assert(imageData&&*imageData==image);
 const auto pinned=store.list({},1,true),recent=store.list({},1,false);
 assert(pinned.size()==1&&pinned.front().id==*first);
 assert(recent.size()==1&&recent.front().id==*second);
 assert(store.list("Daste",1,false).empty());
 const auto favorites=store.list({},10,{},true);
 assert(favorites.size()==1&&favorites.front().id==*first);
 assert(store.list({},10,false,true).empty());
 assert(store.saveBoard(0,"Work")&&!store.saveBoard(0,"work"));
 const auto boards=store.boards();assert(boards.size()==1&&boards.front().name=="Work");
 const auto board=boards.front().id;
 assert(store.saveBoard(board,"Projects")&&store.boards().front().name=="Projects");
 assert(store.setBoardMember(board,*first,true)&&store.setBoardMember(board,*first,true));
 assert(!store.setBoardMember(board,99999,true)&&!store.removeBoard(board));
 const auto boardClips=store.list({},100,{},false,board);
 assert(boardClips.size()==1&&boardClips.front().id==*first);
 assert(store.setBoardMember(board,*first,false)&&store.removeBoard(board));
 assert(store.load(*first)==text);
 StandaloneHistoryRepository adapter(store);
 IHistoryRepository& history=adapter;
 IPanelHistoryRepository& panel=adapter;
 const auto [pinnedLayer,recentLayer]=panel.queryLayers("",0,10,0,0,false);
 assert(pinnedLayer.rows.size()==1&&pinnedLayer.rows.front().id==*first);
 assert(recentLayer.rows.size()==1&&recentLayer.rows.front().id==*second&&recentLayer.rows.front().kind==2);
 assert(panel.detail(*first).text==u"Daste");
 const auto head=history.query({"",0,1});
 assert(head.hasMore&&head.records.size()==1&&head.records.front().id==*second);
 const auto tail=history.query({"",head.records.front().id,1});
 assert(!tail.hasMore&&tail.records.size()==1&&tail.records.front().id==*first);
 assert(history.query({"%",0,1}).records.empty());
 HistoryMutationRequest batch;
 batch.kind=HistoryMutationKind::favorite;batch.ids={*second,99999};batch.enabled=true;
 assert(history.mutate(batch).status==RepositoryStatus::failed);
 assert(store.list({},10,false,true).empty());
 batch.ids={*first,*second};
 assert(history.mutate(batch).count==2);
 assert(store.list({},10,false,true).size()==1);
 assert(store.remove(*first));assert(store.list().size()==1);assert(store.integrityCheck());store.close();assert(!store.ready());
 const auto fixture=std::filesystem::path("board-migration-"+std::to_string(
  std::chrono::steady_clock::now().time_since_epoch().count()));
 assert(std::filesystem::create_directory(fixture));
 const auto file=(fixture/"history.db").string();
 assert(store.open(file));const auto original=store.save(text);assert(original);store.close();
 sqlite3* raw=nullptr;
 assert(sqlite3_open(file.c_str(),&raw)==SQLITE_OK);
 assert(sqlite3_exec(raw,"DROP TABLE board_clips;DROP TABLE boards;PRAGMA user_version=1;",nullptr,nullptr,nullptr)==SQLITE_OK);
 assert(sqlite3_close(raw)==SQLITE_OK);
 assert(store.open(file)&&store.load(*original)==text&&store.boards().empty());
 assert(store.integrityCheck());store.close();
 std::filesystem::path backup;
 for(const auto& entry:std::filesystem::directory_iterator(fixture)){
  if(entry.path().filename().string().starts_with("history.db.pre-pinboards-")){
   assert(backup.empty());backup=entry.path();
  }
 }
 assert(!backup.empty());
 assert(sqlite3_open_v2(backup.string().c_str(),&raw,SQLITE_OPEN_READONLY,nullptr)==SQLITE_OK);
 sqlite3_stmt* query=nullptr;
 assert(sqlite3_prepare_v2(raw,"SELECT user_version,(SELECT count(*) FROM clips) FROM pragma_user_version",-1,&query,nullptr)==SQLITE_OK);
 assert(sqlite3_step(query)==SQLITE_ROW&&sqlite3_column_int(query,0)==1&&sqlite3_column_int(query,1)==1);
 assert(sqlite3_finalize(query)==SQLITE_OK&&sqlite3_close(raw)==SQLITE_OK);
 assert(!std::filesystem::exists(backup.string()+"-wal")&&!std::filesystem::exists(backup.string()+"-shm"));
 const auto legacyFile=(fixture/"legacy.db").string();
 assert(sqlite3_open(legacyFile.c_str(),&raw)==SQLITE_OK);
 assert(sqlite3_exec(raw,
  "CREATE TABLE Main(lID INTEGER PRIMARY KEY,bIsGroup INTEGER,lDontAutoDelete INTEGER,"
  "stickyClipOrder INTEGER,stickyClipGroupOrder INTEGER,mText TEXT,lDate INTEGER,lParentID INTEGER);"
  "CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);"
  "INSERT INTO Main VALUES(1,1,0,NULL,NULL,'Legacy group',0,0),(2,0,1,1,NULL,'A',123,1),"
  "(3,0,0,NULL,NULL,'X',0,0),(4,0,0,NULL,NULL,'Missing',0,0);"
  "INSERT INTO Data VALUES(1,2,'CF_UNICODETEXT',x'41000000'),(2,3,'Custom format',x'01');",
  nullptr,nullptr,nullptr)==SQLITE_OK);
 assert(sqlite3_close(raw)==SQLITE_OK);
 const auto scan=inspectLegacyHistory(legacyFile);
 assert(scan&&scan->clips==3&&scan->boards==1&&scan->pinned==1&&scan->favorites==1&&scan->unsupportedClips==2);
 assert(!inspectLegacyHistory(file));
 DasteStore imported;
 assert(imported.open(":memory:"));
 assert(!DittoHistoryImport::apply(imported,":memory:",legacyFile,"fixture"));
 assert(imported.list().empty()&&imported.boards().empty());
 assert(sqlite3_open(legacyFile.c_str(),&raw)==SQLITE_OK);
 assert(sqlite3_exec(raw,"DELETE FROM Data WHERE lParentID=3;DELETE FROM Main WHERE lID>=3;",nullptr,nullptr,nullptr)==SQLITE_OK);
 assert(sqlite3_close(raw)==SQLITE_OK);
 const auto applied=DittoHistoryImport::apply(imported,":memory:",legacyFile,"fixture");
 assert(applied&&applied->clips==1&&applied->boards==1);
 const auto importedBoards=imported.boards();assert(importedBoards.size()==1);
 const auto importedClips=imported.list({},10,{},false,importedBoards.front().id);
 assert(importedClips.size()==1&&importedClips.front().pinned&&importedClips.front().favorite);
 const auto payload=imported.load(importedClips.front().id);assert(payload&&payload->formats().front().bytes==std::vector<std::uint8_t>({65,0,0,0}));
 const auto repeated=DittoHistoryImport::apply(imported,":memory:",legacyFile,"fixture");
 assert(repeated&&repeated->clips==0&&repeated->boards==0&&repeated->previouslyImported==2);
 const core::DeviceIdentity peer{"peer",std::string(64,'a')};
 sync::test::TestPayloadProtector protector;
 StandaloneSyncHistory receiver(imported,":memory:",protector);
 const sync::wire::Message incoming{sync::wire::Kind::Create,"event","peer","object",1,{66,0,0,0}};
 using Receipt=sync::ReceiveCommit;
 assert(receiver.apply(incoming,peer,sync::wire::Protocol::TextV1,false)==Receipt::rejected);
 assert(receiver.apply(incoming,peer,sync::wire::Protocol::TextV1,true)==Receipt::applied);
 assert(receiver.apply(incoming,peer,sync::wire::Protocol::TextV1,true)==Receipt::replay);
 auto conflict=incoming;conflict.event="different";
 assert(receiver.apply(conflict,peer,sync::wire::Protocol::TextV1,true)==Receipt::rejected);
 const auto received=imported.list("B");assert(received.size()==1&&received.front().source=="Synced");
 assert(imported.remove(received.front().id));
 assert(receiver.apply(incoming,peer,sync::wire::Protocol::TextV1,true)==Receipt::replay);
 assert(imported.list("B").empty());
 const auto afterSync=DittoHistoryImport::apply(imported,":memory:",legacyFile,"fixture");
 assert(afterSync&&afterSync->previouslyImported==2);
 std::filesystem::remove(legacyFile);
 std::filesystem::remove(file+"-wal");std::filesystem::remove(file+"-shm");
 std::filesystem::remove(backup);std::filesystem::remove(file);std::filesystem::remove(fixture);
}
