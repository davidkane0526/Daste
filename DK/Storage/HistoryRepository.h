#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace dk {
enum class HistoryMutationKind { favorite, pin, remove, createBoard, renameBoard, moveBoard, insertOrder, swapOrder, removeBoard, insertPinnedOrder };
enum class RepositoryStatus { committed, invalidRequest, failed };
struct HistoryQueryRequest { std::string text; std::int64_t before=0; std::size_t limit=50; };
struct HistoryRecord { std::int64_t id=0; std::string summary; };
struct RepositoryPage { std::vector<HistoryRecord> records; bool hasMore=false; };
struct HistoryMutationRequest {
 HistoryMutationKind kind=HistoryMutationKind::favorite;
 std::vector<std::int64_t> ids;
 std::int64_t group=0;
 bool enabled=false;
 std::u16string name;
 double sourceRank=0,targetRank=0;
};
struct HistoryMutationResult {
 RepositoryStatus status=RepositoryStatus::failed;
 std::size_t count=0;
 std::int64_t createdId=0;
 bool committed()const noexcept{return status==RepositoryStatus::committed;}
};
inline bool validHistoryQuery(const HistoryQueryRequest& r)noexcept{
 return r.text.size()<=4096&&r.before>=0&&r.limit>0&&r.limit<=200;
}
inline bool validHistoryMutation(const HistoryMutationRequest& r)noexcept{
 using K=HistoryMutationKind;
 switch(r.kind){case K::favorite:case K::pin:case K::remove:case K::createBoard:case K::renameBoard:case K::moveBoard:case K::insertOrder:case K::swapOrder:case K::removeBoard:case K::insertPinnedOrder:break;default:return false;}
 const bool create=r.kind==K::createBoard,rename=r.kind==K::renameBoard,removeBoard=r.kind==K::removeBoard;
 const bool move=r.kind==K::moveBoard,reorder=r.kind==K::insertOrder||r.kind==K::swapOrder||r.kind==K::insertPinnedOrder;
 if(r.ids.size()>48||r.group<(move?-1:0))return false;
 if(create?!r.ids.empty():r.ids.empty())return false;
 if(reorder&&r.ids.size()!=2)return false;
 if((r.kind==K::pin||r.kind==K::remove||rename||removeBoard)&&r.ids.size()!=1)return false;
 if(move&&r.group==0)return false;
 if((create||rename)&&(r.name.empty()||r.name.size()>128||r.name.find(u'\0')!=std::u16string::npos))return false;
 if(!create&&!rename&&!r.name.empty())return false;
 if(reorder&&(!std::isfinite(r.sourceRank)||!std::isfinite(r.targetRank)))return false;
 for(std::size_t i=0;i<r.ids.size();++i){
  if(r.ids[i]<=0)return false;
  for(std::size_t j=0;j<i;++j)if(r.ids[j]==r.ids[i])return false;
 }
 return true;
}
// No SQLite handle crosses this interface. Queries and mutations have
// separate ownership/lifetimes in the platform storage adapter.
class IHistoryRepository {
public:
 virtual ~IHistoryRepository()=default;
 virtual RepositoryPage query(const HistoryQueryRequest& request)=0;
 virtual HistoryMutationResult mutate(const HistoryMutationRequest& request)=0;
};
}
