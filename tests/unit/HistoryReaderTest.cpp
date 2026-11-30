#include "HistoryReader.h"
#include <cassert>
#include <filesystem>
int main(int argc,char** argv) {
    assert(argc==2);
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
    assert(sqlite3_exec(db,"ALTER TABLE Main ADD COLUMN lParentID INTEGER DEFAULT -1; ALTER TABLE Main ADD COLUMN lDontAutoDelete INTEGER DEFAULT 0; UPDATE Main SET lDontAutoDelete=1700000000 WHERE lID=7; UPDATE Main SET lParentID=3 WHERE lID=7; INSERT INTO Data VALUES(4,4,'CF_UNICODETEXT',X'41002D4E0000');",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_close(db)==SQLITE_OK);
    {
        dk::HistoryReader reader(path);
        auto boards=reader.boards();assert(boards.size()==1&&boards[0].id==3);
        auto group=reader.queryPanel({},0,20,0,3);assert(group.rows.size()==1&&group.rows[0].id==7&&group.rows[0].favorite);
        auto starred=reader.queryPanel({},0,20,0,0,true);assert(starred.rows.size()==1&&starred.rows[0].id==7&&starred.rows[0].favorite);
        assert(reader.queryPanel({},0,20,1,0,true).rows.empty());
        auto detail=reader.detail(4);assert(detail.id==4&&detail.text==u"A\u4e2d"&&!detail.truncated);
        assert(reader.detail(999).id==0&&reader.detail(7).image.width==1);
        auto images=reader.queryPanel({},0,20,2);assert(images.rows.size()==1&&images.rows[0].id==7&&images.rows[0].preview.width==1&&images.rows[0].preview.bgra[2]==3);
        auto links=reader.queryPanel({},0,20,3);assert(links.rows.size()==1&&links.rows[0].id==6&&links.rows[0].date==1700000001);
        assert(reader.queryPanel({},0,20,4).rows[0].id==8);
        assert(reader.queryPanel({},0,20,5).rows[0].id==9);
        assert(reader.queryPanel("picture",0,20,1).rows.empty());
        auto p=reader.queryPanel({},0,2,0);assert(p.more&&p.rows.size()==2&&p.rows[0].id==9&&p.rows[1].id==8);
    }
    std::filesystem::remove(path);
    bool rejected=false; try { dk::HistoryReader reader(path); } catch(const std::runtime_error&) { rejected=true; } assert(rejected && !std::filesystem::exists(path));
}
