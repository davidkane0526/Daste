#pragma once
#include "NativeHistoryStore.h"
#include "../Services/SettingsStore.h"
namespace dk {
// Typed, independent durable settings. A fresh native profile has no
// inherited consent or credentials. A connection per operation permits UI
// and worker access without sharing an SQLite handle.
class NativeSettingsStore final:public ISettingsStore{
 std::string path_;
 using S=NativeHistoryStore;
 static bool valid(std::u16string_view key){return appSettingKey(key);}
public:
 explicit NativeSettingsStore(std::string path):path_(std::move(path)){
  S store(path_,false);S::exec(store.db_.get(),"CREATE TABLE IF NOT EXISTS native_settings(key TEXT PRIMARY KEY,kind INTEGER NOT NULL CHECK(kind IN(0,1)),number INTEGER,value TEXT)");
 }
 std::int32_t integer(std::u16string_view key,std::int32_t fallback)override{
  if(!valid(key))return fallback;
  try{S store(path_,false);auto q=sqlite_write::prepare(store.db_.get(),"SELECT number FROM native_settings WHERE key=? AND kind=0");S::text16(q.get(),1,key);if(sqlite3_step(q.get())!=SQLITE_ROW)return fallback;const auto n=sqlite3_column_int64(q.get(),0);return n>=INT32_MIN&&n<=INT32_MAX?static_cast<std::int32_t>(n):fallback;}catch(...){return fallback;}
 }
 bool setInteger(std::u16string_view key,std::int32_t value)override{
  if(!valid(key))return false;
  try{S store(path_,false);auto* db=store.db_.get();S::Tx tx(db);auto q=sqlite_write::prepare(db,"INSERT INTO native_settings VALUES(?,0,?,NULL) ON CONFLICT(key) DO UPDATE SET kind=0,number=excluded.number,value=NULL");S::text16(q.get(),1,key);sqlite_write::integer(q.get(),2,value);sqlite_write::changed(db,q.get(),1);q.reset();tx.commit();return true;}catch(...){return false;}
 }
 std::u16string text(std::u16string_view key,std::u16string_view fallback)override{
  if(!valid(key))return std::u16string(fallback);
  try{S store(path_,false);auto q=sqlite_write::prepare(store.db_.get(),"SELECT value FROM native_settings WHERE key=? AND kind=1");S::text16(q.get(),1,key);if(sqlite3_step(q.get())!=SQLITE_ROW)return std::u16string(fallback);auto* p=static_cast<const char16_t*>(sqlite3_column_text16(q.get(),0));const int n=sqlite3_column_bytes16(q.get(),0);if(!p||n<0||n>131072||n%2)return std::u16string(fallback);return {p,static_cast<std::size_t>(n/2)};}catch(...){return std::u16string(fallback);}
 }
 bool setText(std::u16string_view key,std::u16string_view value)override{
  if(!valid(key)||value.size()>65536||value.find(u'\0')!=value.npos)return false;
  try{S store(path_,false);auto* db=store.db_.get();S::Tx tx(db);auto q=sqlite_write::prepare(db,"INSERT INTO native_settings VALUES(?,1,NULL,?) ON CONFLICT(key) DO UPDATE SET kind=1,number=NULL,value=excluded.value");S::text16(q.get(),1,key);S::text16(q.get(),2,value);sqlite_write::changed(db,q.get(),1);q.reset();tx.commit();return true;}catch(...){return false;}
 }
};
class NativeHistoryLocation final:public IHistoryLocation{
 std::u16string path_;
public:
 explicit NativeHistoryLocation(std::u16string path):path_(std::move(path)){}
 std::u16string activeLocation()override{return path_;}
};
}
