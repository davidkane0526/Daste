#pragma once
#include "../Adapters/SqliteWrite.h"
#include <string>

namespace dk::history_usage {
// Optional extension to native v2. Old snapshots remain readable without DDL.
inline constexpr auto schema =
 "CREATE TABLE IF NOT EXISTS native_clip_usage("
 "clip_id INTEGER PRIMARY KEY REFERENCES clips(id) ON DELETE CASCADE,"
 "last_paste_ms INTEGER NOT NULL DEFAULT 0 CHECK(last_paste_ms>=0),"
 "quick_paste TEXT NOT NULL DEFAULT '')";

inline bool available(sqlite3* db){
 auto q=sqlite_write::prepare(db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='native_clip_usage'");
 sqlite_write::require(sqlite3_step(q.get())==SQLITE_ROW);
 return sqlite3_column_int(q.get(),0)!=0;
}

inline std::string searchPredicate(sqlite3* db){
 std::string sql="(?2='' OR instr(lower(title),lower(?2))>0";
 if(available(db))sql+=" OR EXISTS(SELECT 1 FROM native_clip_usage u WHERE u.clip_id=clips.id AND instr(lower(u.quick_paste),lower(?2))>0)";
 return sql+")";
}

// Source columns are always timestamp followed by the alias. Called inside
// the import transaction after remapping the clip ID.
inline void importRow(sqlite3* db,std::int64_t id,sqlite3_stmt* row,int col,bool seconds){
 using namespace sqlite_write;
 const auto time=sqlite3_column_int64(row,col);
 require(sqlite3_column_type(row,col)==SQLITE_INTEGER && time>=0 && (!seconds||time<=INT64_MAX/1000));
 require(sqlite3_column_type(row,col+1)==SQLITE_TEXT && sqlite3_column_bytes(row,col+1)<=1048576);
 if(!time&&!sqlite3_column_bytes(row,col+1))return;
 auto q=prepare(db,"INSERT INTO native_clip_usage(clip_id,last_paste_ms,quick_paste) VALUES(?,?,?)");
 integer(q.get(),1,id);
 integer(q.get(),2,seconds?time*1000:time);
 require(sqlite3_bind_value(q.get(),3,sqlite3_column_value(row,col+1))==SQLITE_OK);
 changed(db,q.get(),1);
}
}
