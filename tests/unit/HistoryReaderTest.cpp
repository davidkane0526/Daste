#include "HistoryReader.h"
#include "OrderSwap.h"
#include "OrderInsert.h"
#include <cassert>
#include <filesystem>
int main(int argc,char** argv) {
    assert(argc==2);
    std::string visual;
    assert(dk::visualSearchQuery("Meeting notes",1,{},visual)&&visual=="? \"Meeting notes\" is:favorite");
    assert(dk::visualSearchQuery(visual,2,{},visual));
    auto built=dk::parseAdvancedSearch(visual);assert(built.favorite&&built.pinned&&built.terms.size()==1&&built.terms[0]=="Meeting notes");
    assert(dk::visualSearchQuery(visual,3,"notepad.exe",visual)&&dk::parseAdvancedSearch(visual).app=="notepad.exe");
    assert(dk::visualSearchQuery(visual,6,"iphone",visual)&&dk::parseAdvancedSearch(visual).from=="iphone");
    assert(dk::visualSearchQuery(visual,6,"android",visual)&&dk::parseAdvancedSearch(visual).from=="android");
    assert(dk::visualSearchQuery(visual,6,"sync:abcd1234",visual)&&dk::parseAdvancedSearch(visual).from=="sync:abcd1234");
    assert(!dk::visualSearchQuery(visual,6,"elsewhere",visual)&&!dk::visualSearchQuery(visual,6,"sync:ab cd",visual));
    assert(dk::visualSearchQuery(visual,7,{},visual)&&dk::parseAdvancedSearch(visual).from.empty());
    assert(dk::parseAdvancedSearch("? from:LOCAL").from=="local"&&!dk::parseAdvancedSearch("? from:local from:iphone").valid);
    assert(!dk::parseAdvancedSearch("? from:").valid&&!dk::parseAdvancedSearch("? from:sync:").valid);
    assert(dk::visualSearchQuery(visual,6,"local",visual)&&dk::visualSearchQuery(visual,5,{},visual)&&dk::parseAdvancedSearch(visual).from.empty());
    assert(dk::visualSearchQuery(visual,5,{},visual)&&visual=="? \"Meeting notes\"");
    assert(!dk::visualSearchQuery("literal \"quote\"",1,{},visual));
    assert(!dk::visualSearchQuery("? type:invalid",1,{},visual));
    const std::string path=argv[1];
    assert(!std::filesystem::exists(path));
    sqlite3* db=nullptr;
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"CREATE TABLE Main(lID INTEGER PRIMARY KEY,mText TEXT,bIsGroup INTEGER); INSERT INTO Main VALUES(1,'alpha',0),(2,'中文',0),(3,'group',1),(4,'100%_ literal',0),(5,NULL,0);",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_close(db)==SQLITE_OK);
    {
        dk::HistoryReader reader(path);
        auto p=reader.query({},0,2); assert(p.more && p.rows.size()==2 && p.rows[0].id==5 && p.rows[1].id==4);
        auto q=reader.query({},p.rows.back().id,2); assert(!q.more && q.rows.size()==2 && q.rows[0].id==2);
        assert(reader.query("中文").rows.size()==1);
        assert(reader.query("%_").rows.size()==1);
        assert(reader.query("' OR 1=1 --").rows.empty());
        bool rejected=false; try { reader.query({},0,201); } catch(const std::invalid_argument&) { rejected=true; } assert(rejected);
    }
    // Real stored-format classification; no live clipboard DB involved.
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"ALTER TABLE Main ADD COLUMN lDate INTEGER DEFAULT 1700000000; CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB); INSERT INTO Main VALUES(6,'https://example.org',0,1700000001),(7,'picture',0,1700000002),(8,'file',0,1700000003),(9,'rich',0,1700000004); INSERT INTO Data VALUES(1,7,'CF_DIB',X'2800000001000000010000000100180000000000000000000000000000000000000000000000000001020300'),(2,8,'CF_HDROP',NULL),(3,9,'HTML Format',NULL);",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_exec(db,"ALTER TABLE Main ADD COLUMN clipOrder REAL DEFAULT 0; ALTER TABLE Main ADD COLUMN clipGroupOrder REAL DEFAULT 0; ALTER TABLE Main ADD COLUMN stickyClipOrder REAL DEFAULT -2147483647; ALTER TABLE Main ADD COLUMN stickyClipGroupOrder REAL DEFAULT -2147483647; UPDATE Main SET clipOrder=lID,clipGroupOrder=lID; ALTER TABLE Main ADD COLUMN lParentID INTEGER DEFAULT -1; ALTER TABLE Main ADD COLUMN lDontAutoDelete INTEGER DEFAULT 0; UPDATE Main SET lDontAutoDelete=1700000000 WHERE lID=7; UPDATE Main SET lParentID=3 WHERE lID=7; INSERT INTO Data VALUES(4,4,'CF_UNICODETEXT',X'41002D4E0000');",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_exec(db,"ALTER TABLE Main ADD COLUMN CRC INTEGER DEFAULT 0; UPDATE Main SET CRC=12345 WHERE lID=4;",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_close(db)==SQLITE_OK);
    {
        dk::HistoryReader reader(path);
        auto boards=reader.boards();assert(boards.size()==1&&boards[0].id==3);
        auto group=reader.queryPanel({},0,20,0,3);assert(group.rows.size()==1&&group.rows[0].id==7&&group.rows[0].favorite);
        auto starred=reader.queryPanel({},0,20,0,0,true);assert(starred.rows.size()==1&&starred.rows[0].id==7&&starred.rows[0].favorite);
        assert(reader.queryPanel({},0,20,1,0,true).rows.empty());
        auto detail=reader.detail(4);assert(detail.id==4&&detail.text==u"A\u4e2d"&&!detail.truncated);
        assert(detail.revision.overwriteAllowed(false)&&detail.revision.crc==12345&&detail.revision.formats.size()==1);
        assert(detail.revision.formats[0].bytes==std::vector<std::uint8_t>({0x41,0,0x2d,0x4e,0,0}));
        assert(!reader.detail(9).revision.overwriteAllowed(true));
        assert(reader.detail(999).id==0&&reader.detail(7).image.width==1&&!reader.detail(7).revision.overwriteAllowed(false));
        auto images=reader.queryPanel({},0,20,2);assert(images.rows.size()==1&&images.rows[0].id==7&&images.rows[0].preview.width==1&&images.rows[0].preview.bgra[2]==3);
        auto links=reader.queryPanel({},0,20,3);assert(links.rows.size()==1&&links.rows[0].id==6&&links.rows[0].date==1700000001);
        assert(reader.queryPanel({},0,20,4).rows[0].id==8);
        assert(reader.queryPanel({},0,20,5).rows[0].id==9);
        assert(reader.queryPanel("picture",0,20,1).rows.empty());
        assert(reader.queryPanel("PICTURE",0,20,0).rows.empty()); // literal unchanged
        assert(reader.queryPanel("? PICTURE type:image is:favorite",0,20,0).rows[0].id==7);
        assert(reader.queryPanel("? type:text picture",0,20,0).rows.empty());
        assert(reader.queryPanel("? app:notepad",0,20,0).rows.empty()); // old schema
        assert(reader.queryPanel("? \"100%_ literal\"",0,20,0).rows[0].id==4);
        assert(reader.queryPanel("? \"' OR 1=1 --\"",0,20,0).rows.empty());
        assert(reader.queryPanel("? type:unknown",0,20,0).rows.empty());
        assert(reader.queryPanel("? \"unclosed",0,20,0).rows.empty());
        auto p=reader.queryPanel({},0,2,0);assert(p.more&&p.rows.size()==2&&p.rows[0].id==9&&p.rows[1].id==8);
    }
    // Old databases without provenance remain readable. New local labels are data, never paths.
    {
        dk::HistoryReader reader(path);
        assert(reader.queryPanel({},0,20,0).rows[0].ownerExe.empty());
    }
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS daste_ui_source(clip_id INTEGER PRIMARY KEY,owner_exe TEXT NOT NULL CHECK(length(owner_exe) BETWEEN 1 AND 128)); CREATE TRIGGER IF NOT EXISTS daste_ui_source_delete AFTER DELETE ON Main BEGIN DELETE FROM daste_ui_source WHERE clip_id=OLD.lID; END; INSERT INTO daste_ui_source VALUES(9,'notepad.exe'),(8,'C:/untrusted.exe'); INSERT OR IGNORE INTO daste_ui_source VALUES(9,'other.exe');",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_close(db)==SQLITE_OK);
    {
        dk::HistoryReader reader(path);
        auto result=reader.queryPanel({},0,20,0);
        assert(result.rows[0].id==9&&result.rows[0].ownerExe=="notepad.exe");
        assert(result.rows[1].id==8&&result.rows[1].ownerExe.empty());
        assert(result.rows[2].ownerExe.empty());
    }
    // One case-insensitive application icon, multiple historical records.
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"CREATE TABLE daste_ui_app_icon(owner_exe TEXT COLLATE NOCASE PRIMARY KEY NOT NULL,pixels BLOB NOT NULL CHECK(typeof(pixels)='blob' AND length(pixels)=16384)) WITHOUT ROWID; INSERT INTO daste_ui_source VALUES(7,'NOTEPAD.EXE'),(6,'legacy.exe'); CREATE TABLE daste_ui_icon(clip_id INTEGER PRIMARY KEY,pixels BLOB NOT NULL);",nullptr,nullptr,nullptr)==SQLITE_OK);
    std::vector<std::uint8_t> icon(16384,255);icon[0]=77;
    sqlite3_stmt* put=nullptr;
    assert(sqlite3_prepare_v2(db,"INSERT OR IGNORE INTO daste_ui_app_icon VALUES(?1,?2)",-1,&put,nullptr)==SQLITE_OK);
    sqlite3_bind_text(put,1,"notepad.exe",-1,SQLITE_STATIC);sqlite3_bind_blob(put,2,icon.data(),static_cast<int>(icon.size()),SQLITE_TRANSIENT);
    assert(sqlite3_step(put)==SQLITE_DONE&&sqlite3_changes(db)==1);sqlite3_reset(put);sqlite3_bind_text(put,1,"NOTEPAD.EXE",-1,SQLITE_STATIC);assert(sqlite3_step(put)==SQLITE_DONE&&sqlite3_changes(db)==0);sqlite3_finalize(put);
    assert(sqlite3_prepare_v2(db,"INSERT INTO daste_ui_icon VALUES(6,?1)",-1,&put,nullptr)==SQLITE_OK);sqlite3_bind_blob(put,1,icon.data(),4096,SQLITE_TRANSIENT);assert(sqlite3_step(put)==SQLITE_DONE);sqlite3_finalize(put);
    assert(sqlite3_close(db)==SQLITE_OK);
    {
        dk::HistoryReader reader(path);auto result=reader.queryPanel({},0,20,0);
        assert(result.rows[0].id==9&&result.rows[0].appIcon&&result.rows[0].appIcon->width==64&&result.rows[0].appIcon->bgra[0]==77);
        assert(result.rows[2].id==7&&result.rows[2].appIcon==result.rows[0].appIcon);
        assert(result.rows[3].id==6&&result.rows[3].appIcon&&result.rows[3].appIcon->width==32);
        auto app=reader.queryPanel("? app:NOTEPAD",0,20,0);assert(app.rows.size()==2&&app.rows[0].id==9&&app.rows[1].id==7);
        auto filtered=reader.queryPanel("? app:notepad type:image is:favorite PIC TURE",0,20,0,3);assert(filtered.rows.size()==1&&filtered.rows[0].id==7);
        assert(reader.queryPanel("? app:untrusted",0,20,0).rows.empty());
        assert(reader.queryPanel("? app:notepad",0,20,3).rows.empty());
    }
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"DELETE FROM Main WHERE lID=9;",nullptr,nullptr,nullptr)==SQLITE_OK);
    sqlite3_stmt* check=nullptr;
    assert(sqlite3_prepare_v2(db,"SELECT count(*) FROM daste_ui_source WHERE clip_id=9",-1,&check,nullptr)==SQLITE_OK);
    assert(sqlite3_step(check)==SQLITE_ROW&&sqlite3_column_int(check,0)==0);
    sqlite3_finalize(check);assert(sqlite3_prepare_v2(db,"SELECT count(*) FROM daste_ui_app_icon WHERE owner_exe='NOTEPAD.EXE'",-1,&check,nullptr)==SQLITE_OK);assert(sqlite3_step(check)==SQLITE_ROW&&sqlite3_column_int(check,0)==1);sqlite3_finalize(check);assert(sqlite3_close(db)==SQLITE_OK);
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"INSERT INTO Main(lID,mText,bIsGroup,clipOrder,clipGroupOrder,lParentID) VALUES(10,'def f():'||char(10)||'    return 1',0,10,10,-1);",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto swap=[&](bool group,int a,int b,double x,double y,int parent){
        sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,dk::swapOrderSql(group),-1,&s,nullptr)==SQLITE_OK);
        sqlite3_bind_int(s,1,a);sqlite3_bind_int(s,2,b);sqlite3_bind_double(s,3,x);sqlite3_bind_double(s,4,y);sqlite3_bind_int(s,5,parent);
        assert(sqlite3_step(s)==SQLITE_DONE);auto n=sqlite3_changes(db);sqlite3_finalize(s);return n;
    };
    assert(swap(false,10,8,10,8,0)==2);
    assert(swap(false,10,8,10,8,0)==0); // stale UI
    assert(swap(true,7,8,7,8,3)==0); // other group
    assert(sqlite3_exec(db,"UPDATE Main SET stickyClipOrder=100 WHERE lID=6",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(swap(false,6,8,6,10,0)==0); // sticky
    assert(sqlite3_close(db)==SQLITE_OK);
    {
        dk::HistoryReader reader(path);
        auto code=reader.queryPanel({},0,20,6);assert(code.rows.size()==1&&code.rows[0].id==10);
        auto p=reader.queryPanel({},0,2,0);assert(p.rows[0].id==6&&p.rows[1].id==8&&p.more);
        auto q=reader.queryPanel({},p.rows.back().id,2,0);assert(q.rows[0].id==10&&q.rows[1].id==7);
        auto pin=reader.queryPanel({},0,200,0,0,false,dk::HistoryLayer::pinned);assert(pin.rows.size()==1&&pin.rows[0].id==6);
        auto normal=reader.queryPanel({},0,2,0,0,false,dk::HistoryLayer::ordinary);assert(normal.rows.size()==2&&normal.rows[0].id==8&&normal.rows[1].id==10&&normal.more);
        auto next=reader.queryPanel({},normal.rows.back().id,2,0,0,false,dk::HistoryLayer::ordinary);assert(next.rows[0].id==7);
        auto again=reader.queryPanel({},normal.rows.back().id,200,0,0,false,dk::HistoryLayer::pinned);assert(again.rows.size()==1&&again.rows[0].id==6);
        auto layers=reader.queryLayers({},normal.rows.back().id,2,0);assert(layers.first.rows.size()==1&&layers.first.rows[0].id==6&&layers.second.rows[0].id==7);
        assert(reader.queryPanel("picture",0,200,0,0,false,dk::HistoryLayer::pinned).rows.empty());
        auto advanced=reader.queryLayers("? is:pinned type:link EXAMPLE",0,2,0);assert(advanced.first.rows.size()==1&&advanced.first.rows[0].id==6&&advanced.second.rows.empty());
        auto literal=dk::parseAdvancedSearch("? \"app:note\"");assert(literal.valid&&literal.app.empty()&&literal.terms.size()==1&&literal.terms[0]=="app:note");
    }
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    auto insert=[&](bool group,int a,int b,double x,double y,int parent,bool before){
        auto sql=dk::insertOrderSql(group);sqlite3_stmt* s=nullptr;
        assert(sqlite3_prepare_v2(db,sql.c_str(),-1,&s,nullptr)==SQLITE_OK);
        sqlite3_bind_int(s,1,a);sqlite3_bind_int(s,2,b);sqlite3_bind_double(s,3,x);sqlite3_bind_double(s,4,y);sqlite3_bind_int(s,5,parent);sqlite3_bind_int(s,6,before);
        assert(sqlite3_step(s)==SQLITE_DONE);auto n=sqlite3_changes(db);sqlite3_finalize(s);return n;
    };
    assert(insert(false,10,8,8,10,0,true)==1); // before first unpinned, sticky remains first
    assert(insert(false,10,8,8,10,0,false)==0); // stale source
    assert(insert(false,10,7,11,7,0,false)==1); // between 7 and 5, preserves neighbors
    assert(insert(false,6,8,6,10,0,true)==0); // sticky source
    assert(insert(true,7,8,7,8,3,true)==0); // different board
    assert(sqlite3_close(db)==SQLITE_OK);
    {
        dk::HistoryReader reader(path);
        auto p=reader.queryPanel({},0,4,0);assert(p.rows[0].id==6&&p.rows[1].id==8&&p.rows[2].id==7&&p.rows[3].id==10);
    }
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"UPDATE Main SET clipOrder=7 WHERE lID=5",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(insert(false,10,7,6,7,0,true)==0); // target tied
    assert(sqlite3_close(db)==SQLITE_OK);
    std::filesystem::remove(path);
    bool rejected=false; try { dk::HistoryReader reader(path); } catch(const std::runtime_error&) { rejected=true; } assert(rejected && !std::filesystem::exists(path));
}
