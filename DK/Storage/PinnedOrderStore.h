#pragma once
#include "../Adapters/SqliteWrite.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>
namespace dk {
// Caller owns BEGIN IMMEDIATE. Use only these two fixed schemas; no
// user-provided SQL. Normalize the pinned ranks in current display order,
// including old ties, without changing ordinary order or other scopes.
enum class PinnedOrderSchema{ditto,native};
inline void insertPinnedOrder(sqlite3* db,PinnedOrderSchema schema,std::int64_t board,std::int64_t source,std::int64_t target,double observedSource,double observedTarget,bool before){
 using namespace sqlite_write;
 require(db&&!sqlite3_get_autocommit(db)&&board>=0&&source>0&&target>0&&source!=target&&std::isfinite(observedSource)&&std::isfinite(observedTarget));
 const bool legacy=schema==PinnedOrderSchema::ditto;
 const std::string table=legacy?"Main":"clips",id=legacy?"lID":"id",group=legacy?"bIsGroup":"is_group",parent=legacy?"lParentID":"parent_id";
 const std::string rank=legacy?(board?"stickyClipGroupOrder":"stickyClipOrder"):(board?"group_pin":"pin");
 const std::string ordinary=legacy?(board?"clipGroupOrder":"clipOrder"):(board?"group_rank":"rank");
 const std::string scope=group+"=0 AND coalesce("+rank+",-2147483647)<>-2147483647"+(board?" AND "+parent+"=?1":"");
 auto q=prepare(db,("SELECT "+id+","+rank+" FROM "+table+" WHERE "+scope+" ORDER BY "+rank+" DESC,coalesce("+ordinary+",0) DESC,"+id+" DESC LIMIT 10001").c_str());
 if(board)integer(q.get(),1,board);
 std::vector<std::int64_t> ordered;bool src=false,dst=false;int rc;
 while((rc=sqlite3_step(q.get()))==SQLITE_ROW){
  const auto item=sqlite3_column_int64(q.get(),0);const auto value=sqlite3_column_double(q.get(),1);require(std::isfinite(value)&&item>0&&ordered.size()<10000);
  if(item==source){require(value==observedSource);src=true;}if(item==target){require(value==observedTarget);dst=true;}
  ordered.push_back(item);
 }
 require(rc==SQLITE_DONE&&src&&dst);q.reset();
 ordered.erase(std::find(ordered.begin(),ordered.end(),source));
 auto pos=std::find(ordered.begin(),ordered.end(),target);require(pos!=ordered.end());if(!before)++pos;ordered.insert(pos,source);
 const std::string sql="UPDATE "+table+" SET "+rank+"=?1 WHERE "+id+"=?2 AND "+group+"=0 AND coalesce("+rank+",-2147483647)<>-2147483647"+(board?" AND "+parent+"=?3":"");
 auto write=prepare(db,sql.c_str());
 for(std::size_t i=0;i<ordered.size();++i){
  require(sqlite3_reset(write.get())==SQLITE_OK&&sqlite3_clear_bindings(write.get())==SQLITE_OK);
  integer(write.get(),1,static_cast<std::int64_t>(ordered.size()-i));integer(write.get(),2,ordered[i]);if(board)integer(write.get(),3,board);changed(db,write.get(),1);
 }
}
}
