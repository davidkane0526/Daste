#include "HistoryReader.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <sqlite3.h>

int main(int argc,char** argv){
    assert(argc==2);
    const std::string path=argv[1];
    std::filesystem::remove(path);
    sqlite3* db=nullptr;
    assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
    const char* schema=
      "CREATE TABLE Main("
      "lID INTEGER PRIMARY KEY,mText TEXT,bIsGroup INTEGER NOT NULL DEFAULT 0,"
      "lDate INTEGER DEFAULT 0,clipOrder REAL DEFAULT 0,clipGroupOrder REAL DEFAULT 0,"
      "stickyClipOrder REAL DEFAULT -2147483647,stickyClipGroupOrder REAL DEFAULT -2147483647,"
      "lParentID INTEGER DEFAULT -1,lDontAutoDelete INTEGER DEFAULT 0,CRC INTEGER DEFAULT 0);"
      "CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);"
      "CREATE INDEX idx_scale_data_parent ON Data(lParentID);"
      "BEGIN;";
    assert(sqlite3_exec(db,schema,nullptr,nullptr,nullptr)==SQLITE_OK);
    sqlite3_stmt* insert=nullptr;
    assert(sqlite3_prepare_v2(db,"INSERT INTO Main(lID,mText,bIsGroup,lDate,clipOrder,clipGroupOrder,stickyClipOrder,stickyClipGroupOrder,lParentID,lDontAutoDelete) VALUES(?1,?2,0,1700000000,?1,?1,-2147483647,-2147483647,-1,0)",-1,&insert,nullptr)==SQLITE_OK);
    constexpr int records=100000;
    for(int i=1;i<=records;++i){
        const auto text=std::string("clipboard record ")+std::to_string(i)+(i%997==0?" needle searchable":" ordinary text");
        assert(sqlite3_bind_int(insert,1,i)==SQLITE_OK);
        assert(sqlite3_bind_text(insert,2,text.data(),static_cast<int>(text.size()),SQLITE_TRANSIENT)==SQLITE_OK);
        assert(sqlite3_step(insert)==SQLITE_DONE);
        assert(sqlite3_reset(insert)==SQLITE_OK);
        assert(sqlite3_clear_bindings(insert)==SQLITE_OK);
    }
    sqlite3_finalize(insert);
    assert(sqlite3_exec(db,"COMMIT;",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_close(db)==SQLITE_OK);
    {
        dk::HistoryReader reader(path);
        const auto browse=reader.queryLayers({},0,48,0);
        assert(browse.first.rows.empty()&&browse.second.rows.size()==48&&browse.second.more);
        const auto start=std::chrono::steady_clock::now();
        auto first=reader.queryLayers("needle",0,48,0);
        const auto searchMs=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
        assert(first.first.rows.empty());
        assert(first.second.rows.size()==48&&first.second.more);
        assert(first.second.rows.front().id>first.second.rows.back().id);
        auto second=reader.queryLayers("needle",first.second.rows.back().id,48,0);
        assert(second.second.rows.size()==48&&second.second.more);
        auto third=reader.queryLayers("needle",second.second.rows.back().id,48,0);
        assert(third.second.rows.size()==4&&!third.second.more);
        const auto missStart=std::chrono::steady_clock::now();
        auto miss=reader.queryLayers("token-that-does-not-exist",0,48,0);
        const auto missMs=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-missStart).count();
        assert(miss.first.rows.empty()&&miss.second.rows.empty());
        std::cout<<"HistoryReader scale: "<<records<<" rows; substring search "<<searchMs<<" ms; no-match scan "<<missMs<<" ms\n";
    }
    {
        std::atomic<bool> cancelled{true};
        dk::HistoryReader reader(path,&cancelled);
        bool interrupted=false;
        try{(void)reader.queryLayers("token-that-does-not-exist",0,48,0);}
        catch(const std::runtime_error&){interrupted=true;}
        assert(interrupted);
        cancelled.store(false,std::memory_order_release);
        auto recovered=reader.queryLayers("needle",0,48,0);
        assert(recovered.second.rows.size()==48&&recovered.second.more);
    }
    std::filesystem::remove(path);
}
