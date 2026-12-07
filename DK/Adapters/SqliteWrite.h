#pragma once
#if defined(__has_include)
#  if __has_include(<sqlite3.h>)
#    include <sqlite3.h>
#  endif
#endif
// The Windows MFC host provides the same SQLite API in its PCH.
#include <cstdint>
#include <memory>
#include <stdexcept>
namespace dk::sqlite_write {
inline void require(bool condition){if(!condition)throw std::runtime_error("SQLite write transaction failed");}
using Statement=std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)>;
inline Statement prepare(sqlite3* db,const char* sql){
 sqlite3_stmt* raw=nullptr;const int rc=sqlite3_prepare_v2(db,sql,-1,&raw,nullptr);
 Statement st(raw,sqlite3_finalize);require(rc==SQLITE_OK);return st;
}
inline void integer(sqlite3_stmt* st,int index,std::int64_t value){require(sqlite3_bind_int64(st,index,value)==SQLITE_OK);}
inline void changed(sqlite3* db,sqlite3_stmt* st,int expected){
 require(sqlite3_step(st)==SQLITE_DONE&&sqlite3_changes(db)==expected);
}
}
