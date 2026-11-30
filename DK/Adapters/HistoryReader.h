#pragma once
#ifndef DASTE_EMBEDDED_SQLITE
#include <sqlite3.h>
#endif
#include "../UI/Renderer/DibThumbnail.h"
#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
namespace dk {
struct HistoryRow { std::int64_t id; std::string summary; };
struct PanelRow { std::int64_t id; std::string summary; std::int64_t date; int kind; Thumbnail preview; };
struct PanelPage { std::vector<PanelRow> rows; bool more=false; };
struct HistoryPage { std::vector<HistoryRow> rows; bool more=false; };
// Worker-owned read-only connection, never shares Ditto's SQLite handle.
class HistoryReader {
    struct Close { void operator()(sqlite3* p) const { sqlite3_close(p); } };
    struct Finalize { void operator()(sqlite3_stmt* p) const { sqlite3_finalize(p); } };
    std::unique_ptr<sqlite3,Close> db_;
    static void check(int rc) { if(rc!=SQLITE_OK) throw std::runtime_error("History SQLite operation failed"); }
    Thumbnail preview(std::int64_t id) {
        sqlite3_stmt* raw=nullptr;
        auto rc=sqlite3_prepare_v2(db_.get(),"SELECT ooData FROM Data WHERE lParentID=?1 AND strClipBoardFormat IN ('CF_DIB','CF_DIBV5') AND typeof(ooData)='blob' AND length(ooData) BETWEEN 40 AND 8388608 ORDER BY CASE strClipBoardFormat WHEN 'CF_DIB' THEN 0 ELSE 1 END LIMIT 2",-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);check(rc);check(sqlite3_bind_int64(raw,1,id));
        while((rc=sqlite3_step(raw))==SQLITE_ROW){
            const auto n=sqlite3_column_bytes(raw,0);
            const auto* b=static_cast<const std::uint8_t*>(sqlite3_column_blob(raw,0));
            if(n>0){auto t=dibThumbnail(b,static_cast<std::size_t>(n));if(!t.bgra.empty())return t;}
        }
        if(rc!=SQLITE_DONE)throw std::runtime_error("Image query failed");
        return {};
    }
public:
    explicit HistoryReader(const std::string& path) {
        sqlite3* raw=nullptr;
        int rc=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READONLY,nullptr);
        db_.reset(raw); check(rc); check(sqlite3_busy_timeout(raw,250));
    }
    // Classification uses real stored formats; text/link is a summary-only heuristic.
    PanelPage queryPanel(std::string_view text, std::int64_t before, std::size_t limit,int kind){
        if(text.size()>4096||before<0||!limit||limit>200||kind<0||kind>5)throw std::invalid_argument("Invalid panel query");
        const char* sql=R"SQL(WITH clips AS (
SELECT m.lID,m.mText,m.lDate,CASE
 WHEN EXISTS(SELECT 1 FROM Data d WHERE d.lParentID=m.lID AND d.strClipBoardFormat IN ('CF_DIB','CF_DIBV5','CF_BITMAP','PNG')) THEN 2
 WHEN EXISTS(SELECT 1 FROM Data d WHERE d.lParentID=m.lID AND d.strClipBoardFormat='CF_HDROP') THEN 4
 WHEN lower(trim(coalesce(m.mText,''))) LIKE 'https://%' OR lower(trim(coalesce(m.mText,''))) LIKE 'http://%' THEN 3
 WHEN EXISTS(SELECT 1 FROM Data d WHERE d.lParentID=m.lID AND d.strClipBoardFormat IN ('HTML Format','Rich Text Format')) THEN 5
 ELSE 1 END AS kind
FROM Main m WHERE m.bIsGroup=0 AND m.lID>0 AND (?1=0 OR m.lID<?1) AND instr(coalesce(m.mText,''),?2)>0)
SELECT lID,substr(coalesce(mText,''),1,512),coalesce(lDate,0),kind FROM clips WHERE (?4=0 OR kind=?4) ORDER BY lID DESC LIMIT ?3)SQL";
        sqlite3_stmt* raw=nullptr;auto rc=sqlite3_prepare_v2(db_.get(),sql,-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);check(rc);
        check(sqlite3_bind_int64(raw,1,before));check(sqlite3_bind_text(raw,2,text.empty()?"":text.data(),static_cast<int>(text.size()),SQLITE_TRANSIENT));check(sqlite3_bind_int(raw,3,static_cast<int>(limit+1)));check(sqlite3_bind_int(raw,4,kind));
        PanelPage p;while((rc=sqlite3_step(raw))==SQLITE_ROW){
            if(p.rows.size()==limit){p.more=true;return p;}
            auto v=reinterpret_cast<const char*>(sqlite3_column_text(raw,1));if(!v)throw std::runtime_error("Panel summary unavailable");
            PanelRow item{sqlite3_column_int64(raw,0),std::string(v,sqlite3_column_bytes(raw,1)),sqlite3_column_int64(raw,2),sqlite3_column_int(raw,3),{}};
            if(item.kind==2)item.preview=preview(item.id);
            p.rows.push_back(std::move(item));
        }
        if(rc!=SQLITE_DONE)throw std::runtime_error("Panel query failed");return p;
    }
    HistoryPage query(std::string_view text={},std::int64_t before=0,std::size_t limit=50) {
        if(text.size()>4096 || before<0 || !limit || limit>200) throw std::invalid_argument("Invalid history query");
        sqlite3_stmt* raw=nullptr;
        const char* sql="SELECT lID,substr(coalesce(mText,''),1,512) FROM Main WHERE bIsGroup=0 AND lID>0 AND (?1=0 OR lID<?1) AND instr(coalesce(mText,''),?2)>0 ORDER BY lID DESC LIMIT ?3";
        int rc=sqlite3_prepare_v2(db_.get(),sql,-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw); check(rc);
        check(sqlite3_bind_int64(raw,1,before));
        check(sqlite3_bind_text(raw,2,text.empty()?"":text.data(),static_cast<int>(text.size()),SQLITE_TRANSIENT));
        check(sqlite3_bind_int(raw,3,static_cast<int>(limit+1)));
        HistoryPage page;
        while((rc=sqlite3_step(raw))==SQLITE_ROW) {
            if(page.rows.size()==limit) { page.more=true; return page; }
            const auto* value=reinterpret_cast<const char*>(sqlite3_column_text(raw,1));
            if(!value) throw std::runtime_error("History summary unavailable");
            page.rows.push_back({sqlite3_column_int64(raw,0),std::string(value,sqlite3_column_bytes(raw,1))});
        }
        if(rc!=SQLITE_DONE) throw std::runtime_error("History query failed");
        return page;
    }
};
}
