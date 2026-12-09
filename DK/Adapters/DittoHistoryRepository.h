#pragma once
#include "../Storage/HistoryViewRepository.h"
#include "HistoryReader.h"
#include "PreviewOverwriteJob.h"
#include "ClipMutationJob.h"
#include <climits>
#include <stdexcept>
#include <utility>
namespace dk {
// Ditto storage adapter. Reads use worker-owned read-only connections;
// writes use a short-lived connection and one BEGIN IMMEDIATE transaction.
class DittoHistoryRepository final:public IHistoryViewRepository {
 std::string path_;
 const std::atomic<bool>* cancelled_=nullptr;
 ThumbnailSourceCache* thumbnailCache_=nullptr;
 static ClipMutationKind nativeKind(HistoryMutationKind kind){
  switch(kind){
   case HistoryMutationKind::favorite:return ClipMutationKind::favorite;
   case HistoryMutationKind::pin:return ClipMutationKind::pin;
   case HistoryMutationKind::remove:return ClipMutationKind::remove;
   case HistoryMutationKind::createBoard:return ClipMutationKind::createBoard;
   case HistoryMutationKind::renameBoard:return ClipMutationKind::renameBoard;
   case HistoryMutationKind::moveBoard:return ClipMutationKind::moveBoard;
   case HistoryMutationKind::insertOrder:return ClipMutationKind::insertOrder;
   case HistoryMutationKind::swapOrder:return ClipMutationKind::swapOrder;
   case HistoryMutationKind::removeBoard:return ClipMutationKind::removeBoard;
   case HistoryMutationKind::insertPinnedOrder:return ClipMutationKind::insertPinnedOrder;
  }
  throw std::invalid_argument("Unknown history mutation");
 }
public:
 explicit DittoHistoryRepository(std::string path,const std::atomic<bool>* cancelled=nullptr,ThumbnailSourceCache* cache=nullptr)
  :path_(std::move(path)),cancelled_(cancelled),thumbnailCache_(cache){}
 RepositoryPage query(const HistoryQueryRequest& request)override{
  if(!validHistoryQuery(request))throw std::invalid_argument("Invalid history query");
  HistoryReader reader(path_,cancelled_,thumbnailCache_);
  auto source=reader.query(request.text,request.before,request.limit);
  RepositoryPage page;page.hasMore=source.more;page.records.reserve(source.rows.size());
  for(auto& row:source.rows)page.records.push_back({row.id,std::move(row.summary)});
  return page;
 }
 HistoryMutationResult mutate(const HistoryMutationRequest& request)override{
  if(path_.empty()||!validHistoryMutation(request)||request.group>INT_MAX)
   return {RepositoryStatus::invalidRequest};
  for(auto id:request.ids)if(id>INT_MAX)return {RepositoryStatus::invalidRequest};
  ClipMutationRequest native;
  native.path=path_;native.kind=nativeKind(request.kind);native.ids=request.ids;
  native.group=request.group;native.enabled=request.enabled;native.name=request.name;
  native.sourceRank=request.sourceRank;native.targetRank=request.targetRank;
  auto result=mutateClips(native);
  return {result.committed?RepositoryStatus::committed:RepositoryStatus::failed,result.count,result.createdId};
 }
 // Rich view and edit operations now implement the shared repository seam.
 std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board=0,bool favorites=false)override{
  HistoryReader reader(path_,cancelled_,thumbnailCache_);
  return reader.queryLayers(text,before,limit,kind,board,favorites);
 }
 ClipDetail detail(std::int64_t id)override{
  HistoryReader reader(path_,cancelled_,thumbnailCache_);
  return reader.detail(id);
 }
 HistoryEditResult saveEdit(const HistoryEditRequest& edit,bool overwrite)override{
  PreviewOverwriteRequest request{path_,edit.source,edit.revision,edit.description,edit.text,edit.rtf,edit.crc};
  return overwrite?overwritePreview(request):savePreviewAsNew(request);
 }
};
inline HistoryMutationRequest historyMutation(const ClipMutationRequest& request){
 HistoryMutationRequest result;
 switch(request.kind){
  case ClipMutationKind::favorite:result.kind=HistoryMutationKind::favorite;break;
  case ClipMutationKind::pin:result.kind=HistoryMutationKind::pin;break;
  case ClipMutationKind::remove:result.kind=HistoryMutationKind::remove;break;
  case ClipMutationKind::createBoard:result.kind=HistoryMutationKind::createBoard;break;
  case ClipMutationKind::renameBoard:result.kind=HistoryMutationKind::renameBoard;break;
  case ClipMutationKind::moveBoard:result.kind=HistoryMutationKind::moveBoard;break;
  case ClipMutationKind::insertOrder:result.kind=HistoryMutationKind::insertOrder;break;
  case ClipMutationKind::swapOrder:result.kind=HistoryMutationKind::swapOrder;break;
  case ClipMutationKind::removeBoard:result.kind=HistoryMutationKind::removeBoard;break;
  case ClipMutationKind::insertPinnedOrder:result.kind=HistoryMutationKind::insertPinnedOrder;break;
 }
 result.ids=request.ids;result.group=request.group;result.enabled=request.enabled;
 result.name=request.name;result.sourceRank=request.sourceRank;result.targetRank=request.targetRank;
 return result;
}
}
