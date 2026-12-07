#pragma once
#include "PreviewOverwriteJob.h"
#include <cmath>
#include <set>
#include <vector>
namespace dk {
enum class ClipMutationKind { favorite, pin, remove };
struct ClipMutationRequest {
 std::string path;
 ClipMutationKind kind=ClipMutationKind::favorite;
 std::vector<std::int64_t> ids;
 std::int64_t group=0;
 bool enabled=false;
};
struct ClipMutationResult { bool committed=false; std::size_t count=0; };
inline ClipMutationResult mutateClips(const ClipMutationRequest& r){
 using namespace preview_write;
 if(r.path.empty()||r.ids.empty()||r.ids.size()>48||r.group<0||r.group>INT_MAX||
    (r.kind!=ClipMutationKind::favorite&&r.ids.size()!=1))return {};
 std::set<std::int64_t> unique;
 for(auto id:r.ids)if(id<=0||id>INT_MAX||!unique.insert(id).second)return {};
 sqlite3* raw=nullptr;
 int rc=sqlite3_open_v2(r.path.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOMUTEX,nullptr);
 std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
 if(rc!=SQLITE_OK)return {};
 sqlite3_busy_timeout(raw,1500);
 if(sqlite3_exec(raw,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)!=SQLITE_OK)return {};
 try{
  // Validate every target while the writer reservation is held. Never mutate a group.
  for(auto id:r.ids){
   auto q=prepare(raw,"SELECT lParentID FROM Main WHERE lID=? AND bIsGroup=0");
   integer(q.get(),1,id);require(sqlite3_step(q.get())==SQLITE_ROW);
   if(r.kind==ClipMutationKind::pin&&r.group)require(sqlite3_column_int64(q.get(),0)==r.group);
  }
  switch(r.kind){
   case ClipMutationKind::favorite:{
    const auto value=r.enabled?static_cast<std::int64_t>(std::time(nullptr)):0;
    require(!r.enabled||value>0);
    for(auto id:r.ids){
     auto s=prepare(raw,"UPDATE Main SET lDontAutoDelete=? WHERE lID=? AND bIsGroup=0");
     integer(s.get(),1,value);integer(s.get(),2,id);changed(raw,s.get(),1);
    }
    break;
   }
   case ClipMutationKind::pin:{
    if(r.group){
     auto q=prepare(raw,"SELECT 1 FROM Main WHERE lID=? AND bIsGroup=1");
     integer(q.get(),1,r.group);require(sqlite3_step(q.get())==SQLITE_ROW);
    }
    constexpr double unpinned=-2147483647.;
    double rank=unpinned;
    if(r.enabled){
     auto q=prepare(raw,r.group?
      "SELECT max(stickyClipGroupOrder) FROM Main WHERE lParentID=? AND stickyClipGroupOrder<>-2147483647":
      "SELECT max(stickyClipOrder) FROM Main WHERE stickyClipOrder<>-2147483647");
     if(r.group)integer(q.get(),1,r.group);
     require(sqlite3_step(q.get())==SQLITE_ROW);
     rank=1.;
     if(sqlite3_column_type(q.get(),0)!=SQLITE_NULL){
      const double top=sqlite3_column_double(q.get(),0);
      rank=top+1.;if(rank==0.)rank=1.;
      require(std::isfinite(rank)&&rank>top&&rank!=unpinned);
     }
    }
    auto s=prepare(raw,r.group?
      "UPDATE Main SET stickyClipGroupOrder=? WHERE lID=? AND bIsGroup=0 AND lParentID=?":
      "UPDATE Main SET stickyClipOrder=? WHERE lID=? AND bIsGroup=0");
    require(sqlite3_bind_double(s.get(),1,rank)==SQLITE_OK);
    integer(s.get(),2,r.ids.front());if(r.group)integer(s.get(),3,r.group);
    changed(raw,s.get(),1);break;
   }
   case ClipMutationKind::remove:{
    // Native Ditto deletes Main first; its trigger queues MainDeletes.
    // Data and CopyBuffers are intentionally left to the native cleanup worker.
    auto s=prepare(raw,"DELETE FROM Main WHERE lID=? AND bIsGroup=0");
    integer(s.get(),1,r.ids.front());changed(raw,s.get(),1);
    auto q=prepare(raw,"SELECT 1 FROM MainDeletes WHERE clipID=? LIMIT 1");
    integer(q.get(),1,r.ids.front());require(sqlite3_step(q.get())==SQLITE_ROW);
    break;
   }
   default:throw std::runtime_error("Unsupported mutation");
  }
  require(sqlite3_exec(raw,"COMMIT",nullptr,nullptr,nullptr)==SQLITE_OK);
  return {true,r.ids.size()};
 }catch(...){sqlite3_exec(raw,"ROLLBACK",nullptr,nullptr,nullptr);return {};}
}
}
