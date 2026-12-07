#pragma once
#if defined(__has_include)
#  if __has_include(<sqlite3.h>)
#    include <sqlite3.h>
#  endif
#endif
// The Windows MFC host supplies SQLite through its precompiled header.
#include "PreviewSnapshot.h"
#include <algorithm>
#include <climits>
#include <ctime>
#include <memory>
#include <stdexcept>
#include <utility>
namespace dk {
// sqlite3 API supplied by the embedding translation unit. All connections,
// statements and transaction state belong to the calling worker thread.
struct PreviewOverwriteRequest {
    std::string path;
    std::int64_t source=0;
    PreviewSnapshot revision;
    std::u16string description, text;
    std::string rtf;
    int crc=0;
};
struct PreviewOverwriteResult {
    std::int64_t saved=0, backup=0;
    bool conflict=false;
    int crc=0;
};
namespace preview_write {
inline void require(bool condition) { if(!condition)throw std::runtime_error("Preview transaction failed"); }
using Statement=std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)>;
inline Statement prepare(sqlite3* db,const char* sql) {
    sqlite3_stmt* raw=nullptr;
    int rc=sqlite3_prepare_v2(db,sql,-1,&raw,nullptr);
    Statement st(raw,sqlite3_finalize);require(rc==SQLITE_OK);return st;
}
inline void integer(sqlite3_stmt* st,int i,std::int64_t n) {require(sqlite3_bind_int64(st,i,n)==SQLITE_OK);}
inline void changed(sqlite3* db,sqlite3_stmt* st,int n) {
    require(sqlite3_step(st)==SQLITE_DONE && sqlite3_changes(db)==n);
}
inline bool revisionMatches(sqlite3* db,const PreviewOverwriteRequest& r) {
    auto q=prepare(db,"SELECT CRC FROM Main WHERE lID=? AND bIsGroup=0");
    integer(q.get(),1,r.source);
    auto rc=sqlite3_step(q.get());
    if(rc==SQLITE_DONE)return false;
    require(rc==SQLITE_ROW);
    if(sqlite3_column_int(q.get(),0)!=r.revision.crc)return false;
    auto f=prepare(db,"SELECT strClipBoardFormat,substr(ooData,1,65536),length(ooData),typeof(ooData) FROM Data WHERE lParentID=? ORDER BY lID LIMIT 4");
    integer(f.get(),1,r.source);
    std::size_t i=0;
    while((rc=sqlite3_step(f.get()))==SQLITE_ROW){
        if(i>=r.revision.formats.size())return false;
        const auto& expected=r.revision.formats[i++];
        const auto* name=reinterpret_cast<const char*>(sqlite3_column_text(f.get(),0));
        const auto* type=reinterpret_cast<const char*>(sqlite3_column_text(f.get(),3));
        if(!name||!type||expected.name!=name||std::string(type)!="blob"||
           sqlite3_column_int64(f.get(),2)!=static_cast<std::int64_t>(expected.bytes.size()))return false;
        const auto* bytes=static_cast<const std::uint8_t*>(sqlite3_column_blob(f.get(),1));
        if(!bytes||sqlite3_column_bytes(f.get(),1)!=static_cast<int>(expected.bytes.size())||
           !std::equal(expected.bytes.begin(),expected.bytes.end(),bytes))return false;
    }
    require(rc==SQLITE_DONE);
    return i==r.revision.formats.size();
}
}
inline PreviewOverwriteResult overwritePreview(const PreviewOverwriteRequest& r) {
    using namespace preview_write;
    if(r.path.empty()||r.source<=0||r.source>INT_MAX||r.text.empty()||r.text.size()>1048576||
       r.rtf.size()>4194304||!r.revision.overwriteAllowed(!r.rtf.empty()))return {};
    sqlite3* raw=nullptr;
    int rc=sqlite3_open_v2(r.path.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOMUTEX,nullptr);
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
    if(rc!=SQLITE_OK)return {};
    sqlite3_busy_timeout(raw,1500);
    if(sqlite3_exec(raw,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)!=SQLITE_OK)return {};
    try {
        if(!revisionMatches(raw,r)){
            sqlite3_exec(raw,"ROLLBACK",nullptr,nullptr,nullptr);
            return {0,0,true};
        }
        auto backup=prepare(raw,"INSERT INTO Main(lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,globalShortCut,lastPasteDate,stickyClipOrder,stickyClipGroupOrder,MoveToGroupShortCut,GlobalMoveToGroupShortCut) SELECT lDate,'[Daste backup] '||coalesce(mText,''),0,CAST(strftime('%s','now') AS INTEGER),CRC,0,lParentID,'',clipOrder,clipGroupOrder,0,lastPasteDate,-2147483647,-2147483647,0,0 FROM Main WHERE lID=? AND bIsGroup=0");
        integer(backup.get(),1,r.source);changed(raw,backup.get(),1);
        auto backupId=sqlite3_last_insert_rowid(raw);require(backupId>0&&backupId<=INT_MAX&&backupId!=r.source);
        auto copy=prepare(raw,"INSERT INTO Data(lParentID,strClipBoardFormat,ooData) SELECT ?,strClipBoardFormat,ooData FROM Data WHERE lParentID=?");
        integer(copy.get(),1,backupId);integer(copy.get(),2,r.source);changed(raw,copy.get(),static_cast<int>(r.revision.formats.size()));
        auto del=prepare(raw,"DELETE FROM Data WHERE lParentID=?");
        integer(del.get(),1,r.source);changed(raw,del.get(),static_cast<int>(r.revision.formats.size()));
        auto insert=[&](const char* name,const void* data,int count){
            auto st=prepare(raw,"INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES (?,?,?)");
            integer(st.get(),1,r.source);
            require(sqlite3_bind_text(st.get(),2,name,-1,SQLITE_STATIC)==SQLITE_OK);
            require(sqlite3_bind_blob(st.get(),3,data,count,SQLITE_TRANSIENT)==SQLITE_OK);
            changed(raw,st.get(),1);
        };
        insert("CF_UNICODETEXT",r.text.c_str(),static_cast<int>((r.text.size()+1)*sizeof(char16_t)));
        if(!r.rtf.empty())insert("Rich Text Format",r.rtf.c_str(),static_cast<int>(r.rtf.size()+1));
        auto update=prepare(raw,"UPDATE Main SET mText=?,CRC=? WHERE lID=? AND bIsGroup=0");
        require(sqlite3_bind_text16(update.get(),1,r.description.c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK);
        integer(update.get(),2,r.crc);integer(update.get(),3,r.source);changed(raw,update.get(),1);
        require(sqlite3_exec(raw,"COMMIT",nullptr,nullptr,nullptr)==SQLITE_OK);
        return {r.source,backupId,false};
    } catch(...) {
        sqlite3_exec(raw,"ROLLBACK",nullptr,nullptr,nullptr);
        return {};
    }
}

inline PreviewOverwriteResult savePreviewAsNew(const PreviewOverwriteRequest& r) {
    using namespace preview_write;
    if(r.path.empty()||r.text.empty()||r.text.size()>1048576||r.rtf.size()>4194304)return {};
    sqlite3* raw=nullptr;
    int rc=sqlite3_open_v2(r.path.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOMUTEX,nullptr);
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
    if(rc!=SQLITE_OK)return {};
    sqlite3_busy_timeout(raw,1500);
    if(sqlite3_exec(raw,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)!=SQLITE_OK)return {};
    try {
        double order=0.0;
        auto latest=prepare(raw,"SELECT clipOrder FROM Main ORDER BY clipOrder DESC LIMIT 1");
        rc=sqlite3_step(latest.get());
        if(rc==SQLITE_ROW)order=sqlite3_column_double(latest.get(),0)+1.0;
        else require(rc==SQLITE_DONE);
        latest.reset();
        const auto now=static_cast<sqlite3_int64>(std::time(nullptr));
        auto main=prepare(raw,
            "INSERT INTO Main(lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,globalShortCut,lastPasteDate,stickyClipOrder,stickyClipGroupOrder,MoveToGroupShortCut,GlobalMoveToGroupShortCut) "
            "VALUES(?,?,0,0,?,0,-1,'',?,0,0,?,-2147483647,-2147483647,0,0)");
        integer(main.get(),1,now);
        require(sqlite3_bind_text16(main.get(),2,r.description.c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK);
        integer(main.get(),3,r.crc);
        require(sqlite3_bind_double(main.get(),4,order)==SQLITE_OK);
        integer(main.get(),5,now);
        changed(raw,main.get(),1);
        const auto id=sqlite3_last_insert_rowid(raw);
        require(id>0&&id<=INT_MAX);
        auto insert=[&](const char* name,const void* data,int count){
            auto st=prepare(raw,"INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES (?,?,?)");
            integer(st.get(),1,id);
            require(sqlite3_bind_text(st.get(),2,name,-1,SQLITE_STATIC)==SQLITE_OK);
            require(sqlite3_bind_blob(st.get(),3,data,count,SQLITE_TRANSIENT)==SQLITE_OK);
            changed(raw,st.get(),1);
        };
        // CClip::AddToDataTable stores formats in reverse insertion order.
        if(!r.rtf.empty())insert("Rich Text Format",r.rtf.c_str(),static_cast<int>(r.rtf.size()+1));
        insert("CF_UNICODETEXT",r.text.c_str(),static_cast<int>((r.text.size()+1)*sizeof(char16_t)));
        require(sqlite3_exec(raw,"COMMIT",nullptr,nullptr,nullptr)==SQLITE_OK);
        return {id,0,false,r.crc};
    } catch(...) {
        sqlite3_exec(raw,"ROLLBACK",nullptr,nullptr,nullptr);
        return {};
    }
}

}
