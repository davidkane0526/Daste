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
    std::filesystem::remove(path);
    bool rejected=false; try { dk::HistoryReader reader(path); } catch(const std::runtime_error&) { rejected=true; } assert(rejected && !std::filesystem::exists(path));
}
