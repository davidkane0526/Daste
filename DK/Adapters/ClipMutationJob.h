#pragma once
#include "SqliteWrite.h"
#include <climits>
#include <ctime>
#include <string>
#include "OrderInsert.h"
#include "../Storage/PinnedOrderStore.h"
#include "OrderSwap.h"
#include <cmath>
#include <set>
#include <vector>
namespace dk {
enum class ClipMutationKind { favorite, pin, remove, createBoard, renameBoard, moveBoard, insertOrder, swapOrder, removeBoard, insertPinnedOrder };
struct ClipMutationRequest {
 std::string path;
 ClipMutationKind kind=ClipMutationKind::favorite;
 std::vector<std::int64_t> ids;
 std::int64_t group=0;
 bool enabled=false;
 std::u16string name;
 double sourceRank=0,targetRank=0;
};
struct ClipMutationResult { bool committed=false; std::size_t count=0; std::int64_t createdId=0; };
inline ClipMutationResult mutateClips(const ClipMutationRequest& r){
 using namespace sqlite_write;
 using K=ClipMutationKind;
 const bool creating=r.kind==K::createBoard,renaming=r.kind==K::renameBoard,removingBoard=r.kind==K::removeBoard;
 const bool moving=r.kind==K::moveBoard,reordering=r.kind==K::insertOrder||r.kind==K::swapOrder||r.kind==K::insertPinnedOrder;
 if(r.path.empty()||r.ids.size()>48||r.group>INT_MAX||r.group<(moving?-1:0)||
    (moving&&r.group==0)||(creating?!r.ids.empty():r.ids.empty())||
    (reordering&&r.ids.size()!=2)||(!creating&&!moving&&!reordering&&r.kind!=K::favorite&&r.ids.size()!=1)||
    ((creating||renaming)&&(r.name.empty()||r.name.size()>128||r.name.find(u'\0')!=std::u16string::npos))||
    (reordering&&(!std::isfinite(r.sourceRank)||!std::isfinite(r.targetRank))))return {};
 std::set<std::int64_t> unique;
 for(auto id:r.ids)if(id<=0||id>INT_MAX||!unique.insert(id).second)return {};
 sqlite3* raw=nullptr;
 int rc=sqlite3_open_v2(r.path.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOMUTEX,nullptr);
 std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
 if(rc!=SQLITE_OK)return {};
 sqlite3_busy_timeout(raw,1500);
 if(sqlite3_exec(raw,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)!=SQLITE_OK)return {};
 try{
  // Validate every target while the writer reservation is held.
  std::int64_t createdId=0;
  for(auto id:r.ids){
   auto q=prepare(raw,(renaming||removingBoard)?"SELECT lParentID FROM Main WHERE lID=? AND bIsGroup=1":"SELECT lParentID FROM Main WHERE lID=? AND bIsGroup=0");
   integer(q.get(),1,id);require(sqlite3_step(q.get())==SQLITE_ROW);
   if(r.kind==ClipMutationKind::pin&&r.group)require(sqlite3_column_int64(q.get(),0)==r.group);
  }
  if((moving||reordering)&&r.group>0){
   auto q=prepare(raw,"SELECT 1 FROM Main WHERE lID=? AND bIsGroup=1");
   integer(q.get(),1,r.group);require(sqlite3_step(q.get())==SQLITE_ROW);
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
   case ClipMutationKind::removeBoard:{
    // Empty-only guard is evaluated in the same writer transaction.
    auto s=prepare(raw,"DELETE FROM Main WHERE lID=? AND bIsGroup=1 AND NOT EXISTS(SELECT 1 FROM Main AS child WHERE child.lParentID=?)");
    integer(s.get(),1,r.ids.front());integer(s.get(),2,r.ids.front());changed(raw,s.get(),1);
    break;
   }
   case K::createBoard:{
    // Match Ditto NewGroupID: protected root group, no clipboard formats.
    auto s=prepare(raw,"INSERT INTO Main(lDate,mText,lDontAutoDelete,bIsGroup,lParentID,stickyClipOrder,stickyClipGroupOrder) VALUES(?,?,?,1,-1,-2147483647,-2147483647)");
    const auto now=static_cast<std::int64_t>(std::time(nullptr));require(now>0);
    integer(s.get(),1,now);
    require(sqlite3_bind_text16(s.get(),2,r.name.data(),static_cast<int>(r.name.size()*sizeof(char16_t)),SQLITE_TRANSIENT)==SQLITE_OK);
    integer(s.get(),3,now);changed(raw,s.get(),1);
    createdId=sqlite3_last_insert_rowid(raw);require(createdId>0&&createdId<=INT_MAX);
    break;
   }
   case K::renameBoard:{
    auto s=prepare(raw,"UPDATE Main SET mText=? WHERE lID=? AND bIsGroup=1");
    require(sqlite3_bind_text16(s.get(),1,r.name.data(),static_cast<int>(r.name.size()*sizeof(char16_t)),SQLITE_TRANSIENT)==SQLITE_OK);
    integer(s.get(),2,r.ids.front());changed(raw,s.get(),1);break;
   }
   case K::moveBoard:{
    // Same iteration order as the former UI loop of single-clip MoveTo calls.
    // Preserve global rank and sticky flags; ungrouping only changes parent.
    for(auto id:r.ids){
     if(r.group>0){
      auto q=prepare(raw,"SELECT clipGroupOrder FROM Main WHERE lParentID=? ORDER BY clipGroupOrder DESC LIMIT 1");
      integer(q.get(),1,r.group);const int step=sqlite3_step(q.get());
      double rank=0.;
      if(step==SQLITE_ROW){const double top=sqlite3_column_double(q.get(),0);rank=top+1.;require(std::isfinite(rank)&&rank>top);}
      else require(step==SQLITE_DONE);
      q.reset();
      auto s=prepare(raw,"UPDATE Main SET lParentID=?,clipGroupOrder=? WHERE lID=? AND bIsGroup=0");
      integer(s.get(),1,r.group);require(sqlite3_bind_double(s.get(),2,rank)==SQLITE_OK);
      integer(s.get(),3,id);changed(raw,s.get(),1);
     }else{
      auto s=prepare(raw,"UPDATE Main SET lParentID=-1 WHERE lID=? AND bIsGroup=0");
      integer(s.get(),1,id);changed(raw,s.get(),1);
     }
    }
    break;
   }
   case K::insertPinnedOrder:{insertPinnedOrder(raw,PinnedOrderSchema::ditto,r.group,r.ids[0],r.ids[1],r.sourceRank,r.targetRank,r.enabled);break;}
   case K::insertOrder:case K::swapOrder:{
    // Reuse the existing guarded rank SQL without changing its stale/tie policy.
    const auto sql=r.kind==K::insertOrder?insertOrderSql(r.group!=0):std::string(swapOrderSql(r.group!=0));
    auto s=prepare(raw,sql.c_str());integer(s.get(),1,r.ids[0]);integer(s.get(),2,r.ids[1]);
    require(sqlite3_bind_double(s.get(),3,r.sourceRank)==SQLITE_OK);
    require(sqlite3_bind_double(s.get(),4,r.targetRank)==SQLITE_OK);integer(s.get(),5,r.group);
    if(r.kind==K::insertOrder)integer(s.get(),6,r.enabled?1:0);
    changed(raw,s.get(),r.kind==K::insertOrder?1:2);break;
   }
   default:throw std::runtime_error("Unsupported mutation");
  }
  require(sqlite3_exec(raw,"COMMIT",nullptr,nullptr,nullptr)==SQLITE_OK);
  return {true,creating?1:r.ids.size(),createdId};
 }catch(...){sqlite3_exec(raw,"ROLLBACK",nullptr,nullptr,nullptr);return {};}
}
}
