#pragma once
#ifndef DASTE_EMBEDDED_SQLITE
#include <sqlite3.h>
#endif
#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace dk {
struct HistoryRow { std::int64_t id; std::string summary; };
struct HistoryPage { std::vector<HistoryRow> rows; bool more=false; };
// Worker-owned read-only connection, never shares Ditto's SQLite handle.
class HistoryReader {
    struct Close { void operator()(sqlite3* p) const { sqlite3_close(p); } };
    struct Finalize { void operator()(sqlite3_stmt* p) const { sqlite3_finalize(p); } };
    std::unique_ptr<sqlite3,Close> db_;
    static void check(int rc) { if(rc!=SQLITE_OK) throw std::runtime_error("History SQLite operation failed"); }
public:
    explicit HistoryReader(const std::string& path) {
        sqlite3* raw=nullptr;
        int rc=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READONLY,nullptr);
        db_.reset(raw); check(rc); check(sqlite3_busy_timeout(raw,250));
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
