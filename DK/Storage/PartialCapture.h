#pragma once
#include "../Adapters/SqliteWrite.h"
namespace dk::partial_capture {
inline constexpr auto schema=
 "CREATE TABLE IF NOT EXISTS native_partial_clips("
 "clip_id INTEGER PRIMARY KEY REFERENCES clips(id) ON DELETE CASCADE)";
inline void mark(sqlite3* db,std::int64_t id){
 auto q=sqlite_write::prepare(db,"INSERT INTO native_partial_clips VALUES(?)");
 sqlite_write::integer(q.get(),1,id);
 sqlite_write::changed(db,q.get(),1);
}
inline bool available(sqlite3* db){
 auto q=sqlite_write::prepare(db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='native_partial_clips'");
 sqlite_write::require(sqlite3_step(q.get())==SQLITE_ROW);
 return sqlite3_column_int(q.get(),0)!=0;
}
}
