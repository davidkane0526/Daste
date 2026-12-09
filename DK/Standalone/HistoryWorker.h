#pragma once
#include "DasteStore.h"
#include "ClipPreview.h"
#include "DittoHistoryImport.h"
#include "StandaloneHistoryRepository.h"
#include "../Services/AutoCaptureMailbox.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <thread>
namespace dk::standalone {
// Single storage owner. Opening and upgrading SQLite also run on the worker.
// Search coalesces to the latest request. A wakeup carries no payload. The
// consumer takes ready results from the worker's bounded slots.
class HistoryWorker {
 struct Capture {ClipboardPayload payload;std::string source;std::uint64_t syncTicket;bool nativeFormatsKnown;};
 struct Query {std::uint64_t token;std::string text;bool favoritesOnly;std::int64_t board;};
 struct Load {std::uint64_t token;std::int64_t id;};
public:
 enum class MutationKind { pin,favorite,remove,saveText,saveBoard,removeBoard,boardMembership,importLegacy };
private:
 struct Mutation {
  std::uint64_t token;std::int64_t id;MutationKind kind;bool value=false;
  std::u16string text;std::int64_t board=0;std::string boardName;
  DittoArchive archive;
 };
public:
 struct QueryResult {std::uint64_t token;std::vector<ClipSummary> rows;std::vector<BoardSummary> boards;};
 struct LoadResult {std::uint64_t token;std::optional<ClipboardPayload> payload;};
 struct PreviewResult {std::uint64_t token;std::int64_t id;ClipPreview preview;};
 struct MutationResult {std::uint64_t token;bool ok;std::optional<DittoImportResult> imported;};
private:
 DasteStore store_;
 std::thread thread_;
 std::mutex mutex_;std::condition_variable cv_;
 bool running_=false,stopping_=false;
 std::deque<Capture> captures_;
 std::size_t captureBytes_=0;
 std::optional<Query> query_;
 std::optional<Load> load_,preview_;
 std::optional<Mutation> mutation_;
 std::optional<PreviewResult> previewResult_;
 std::optional<MutationResult> mutationResult_;
 bool mutationBusy_=false;
 ImageDecoder pngDecoder_;
 std::function<void()> wake_;
 std::atomic_bool importStop_{false};
 std::optional<QueryResult> queryResult_;
 std::optional<LoadResult> loadResult_;
 std::atomic<std::uint64_t> revision_{0},dropped_{0};
 std::atomic<bool> openFailed_{false};
 void notify()const noexcept{try{if(wake_)wake_();}catch(...){}}
 void run(std::string_view destinationPath){
  StandaloneHistoryRepository repository(store_);
  for(;;){
   std::optional<Capture> capture;std::optional<Query> query;std::optional<Load> load,preview;
   std::optional<Mutation> mutation;
   {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock,[&]{return stopping_||query_||load_||preview_||mutation_||!captures_.empty();});
    if(stopping_&&captures_.empty()&&!mutation_)break;
    if(mutation_){mutation=std::move(mutation_);mutation_.reset();}
    else if(!stopping_&&load_){load=std::move(load_);load_.reset();}
    else if(!stopping_&&query_){query=std::move(query_);query_.reset();}
    else if(!captures_.empty()){
     capture=std::move(captures_.front());captureBytes_-=capture->payload.totalBytes();captures_.pop_front();
    }else if(!stopping_&&preview_){preview=std::move(preview_);preview_.reset();}
   }
   if(mutation){
    bool ok=false;std::optional<DittoImportResult> imported;
    try{
     switch(mutation->kind){
      case MutationKind::pin:case MutationKind::favorite:case MutationKind::remove:{
       HistoryMutationRequest request;
       request.kind=mutation->kind==MutationKind::pin?HistoryMutationKind::pin:
        mutation->kind==MutationKind::favorite?HistoryMutationKind::favorite:HistoryMutationKind::remove;
       request.ids={mutation->id};request.enabled=mutation->value;
       ok=repository.mutate(request).committed();break;
      }
      case MutationKind::saveText:{
       const auto payload=makeEditedText(mutation->text);
       ok=payload&&store_.save(*payload,"Daste",false).has_value();break;
      }
      case MutationKind::saveBoard:ok=store_.saveBoard(mutation->board,mutation->boardName);break;
      case MutationKind::removeBoard:ok=store_.removeBoard(mutation->board);break;
      case MutationKind::boardMembership:ok=store_.setBoardMember(mutation->board,mutation->id,mutation->value);break;
      case MutationKind::importLegacy:
       imported=DittoHistoryImport::apply(store_,destinationPath,mutation->archive.path,
          mutation->archive.sourceKey,&importStop_);
       ok=imported.has_value();break;
     }
    }catch(...){}
    if(ok)revision_.fetch_add(1);
    std::lock_guard<std::mutex> lock(mutex_);mutationBusy_=false;
    if(!stopping_)mutationResult_=MutationResult{mutation->token,ok,std::move(imported)};
   }
   if(preview){
    ClipPreview data;try{if(auto p=store_.load(preview->id))data=makeClipPreview(*p,pngDecoder_);else data.text=u"[Item unavailable]";}catch(...){data.text=u"[Preview unavailable]";}
    std::lock_guard<std::mutex> lock(mutex_);
    if(!stopping_&&(!preview_||preview_->token<=preview->token))previewResult_=PreviewResult{preview->token,preview->id,std::move(data)};
   }
   if(load){
    std::optional<ClipboardPayload> payload;
    try{payload=store_.load(load->id);}catch(...){}
    std::lock_guard<std::mutex> lock(mutex_);if(!stopping_)loadResult_=LoadResult{load->token,std::move(payload)};
   }
   if(query){
    QueryResult result{query->token,{},{}};
     try{
      result.boards=store_.boards();
      result.rows=store_.list(query->text,150,true,query->favoritesOnly,query->board);
      auto recent=store_.list(query->text,150,false,query->favoritesOnly,query->board);
      result.rows.reserve(result.rows.size()+recent.size());
      for(auto& row:recent)result.rows.push_back(std::move(row));
     }catch(...){}
    std::lock_guard<std::mutex> lock(mutex_);
    if(!stopping_&&(!query_||query_->token<=query->token))queryResult_=std::move(result);
   }
   if(capture){
    try{
     const auto id=store_.save(capture->payload,capture->source);
     if(id){
      revision_.fetch_add(1);
      if(capture->syncTicket&&capture->nativeFormatsKnown){
       // Source names eligible for the Windows capture policy are ASCII.
       const std::wstring owner(capture->source.begin(),capture->source.end());
       sync::autoCaptureMailbox.core().submit(capture->syncTicket,destinationPath,*id,0,
          sync::windowsCaptureSource(owner),capture->payload);
      }
     }else dropped_.fetch_add(1);
    }
    catch(...){dropped_.fetch_add(1);}
   }
   notify();
  }
  store_.close();
 }
 bool queueMutation(Mutation request){
  std::lock_guard<std::mutex> lock(mutex_);
  if(!running_||stopping_||mutationBusy_)return false;
  mutation_=std::move(request);mutationBusy_=true;mutationResult_.reset();cv_.notify_one();return true;
 }
public:
 ~HistoryWorker(){stop();}
 bool start(std::string_view path,ImageDecoder png={},std::function<void()> wake={}){
  if(running_||path.empty()||path.size()>4096)return false;
  pngDecoder_=std::move(png);
  wake_=std::move(wake);
  stopping_=false;running_=true;openFailed_.store(false);importStop_.store(false);
  try{
   thread_=std::thread([this,path=std::string(path)]{
    bool opened=false;try{opened=store_.open(path);}catch(...){}
    if(!opened){store_.close();openFailed_.store(true);notify();return;}
    run(path);
   });
  }catch(...){running_=false;return false;}
  return true;
 }
 bool submit(ClipboardPayload payload,std::string source,std::uint64_t syncTicket=0,bool nativeFormatsKnown=false){
  try{
   const auto bytes=payload.totalBytes();
   std::lock_guard<std::mutex> lock(mutex_);
   if(!running_||stopping_||openFailed_.load()||captures_.size()>=32||bytes>32u*1024u*1024u-captureBytes_){dropped_.fetch_add(1);return false;}
   captures_.push_back({std::move(payload),std::move(source),syncTicket,nativeFormatsKnown});captureBytes_+=bytes;cv_.notify_one();return true;
  }catch(...){dropped_.fetch_add(1);return false;}
 }
 void search(std::uint64_t token,std::string text,bool favoritesOnly=false,std::int64_t board=0){
  std::lock_guard<std::mutex> lock(mutex_);if(!running_||stopping_)return;
  query_=Query{token,std::move(text),favoritesOnly,board};queryResult_.reset();cv_.notify_one();
 }
 void load(std::uint64_t token,std::int64_t id){
  std::lock_guard<std::mutex> lock(mutex_);if(!running_||stopping_)return;
  load_=Load{token,id};loadResult_.reset();cv_.notify_one();
 }
 void preview(std::uint64_t token,std::int64_t id){
  std::lock_guard<std::mutex> lock(mutex_);if(!running_||stopping_)return;
  preview_=Load{token,id};previewResult_.reset();cv_.notify_one();
 }
 bool mutate(std::uint64_t token,std::int64_t id,MutationKind kind,bool value=false){
  if(id<=0||(kind!=MutationKind::pin&&kind!=MutationKind::favorite&&kind!=MutationKind::remove))return false;
  return queueMutation(Mutation{token,id,kind,value,{},0,{},{}});
 }
 bool saveText(std::uint64_t token,std::u16string text){
  if(text.empty()||text.size()>previewTextLimit)return false;
  return queueMutation(Mutation{token,0,MutationKind::saveText,false,std::move(text),0,{},{}});
 }
 bool saveBoard(std::uint64_t token,std::int64_t board,std::string name){
  return queueMutation(Mutation{token,0,MutationKind::saveBoard,false,{},board,std::move(name),{}});
 }
 bool removeBoard(std::uint64_t token,std::int64_t board){
  return queueMutation(Mutation{token,0,MutationKind::removeBoard,false,{},board,{},{}});
 }
 bool setBoardMember(std::uint64_t token,std::int64_t board,std::int64_t clip,bool member){
  return queueMutation(Mutation{token,clip,MutationKind::boardMembership,member,{},board,{},{}});
 }
 bool importLegacy(std::uint64_t token,DittoArchive archive){
  return queueMutation(Mutation{token,0,MutationKind::importLegacy,false,{},0,{},std::move(archive)});
 }
 std::optional<PreviewResult> takePreview(){
  std::lock_guard<std::mutex> lock(mutex_);auto result=std::move(previewResult_);previewResult_.reset();return result;
 }
 std::optional<MutationResult> takeMutation(){
  std::lock_guard<std::mutex> lock(mutex_);auto result=std::move(mutationResult_);mutationResult_.reset();return result;
 }
 std::optional<QueryResult> takeQuery(){
  std::lock_guard<std::mutex> lock(mutex_);auto result=std::move(queryResult_);queryResult_.reset();return result;
 }
 std::optional<LoadResult> takeLoad(){
  std::lock_guard<std::mutex> lock(mutex_);auto result=std::move(loadResult_);loadResult_.reset();return result;
 }
 std::uint64_t revision()const noexcept{return revision_.load();}
 void notifyExternalCommit()noexcept{revision_.fetch_add(1);notify();}
 bool openFailed()const noexcept{return openFailed_.load();}
 std::uint64_t dropped()const noexcept{return dropped_.load();}
 // Stop capture first; drain accepted captures before closing the DB.
 void stop(){
  importStop_.store(true);
  {std::lock_guard<std::mutex> lock(mutex_);if(!running_)return;stopping_=true;query_.reset();load_.reset();preview_.reset();queryResult_.reset();loadResult_.reset();previewResult_.reset();mutationResult_.reset();}
  cv_.notify_one();if(thread_.joinable())thread_.join();
  std::lock_guard<std::mutex> lock(mutex_);running_=false;
  captures_.clear();captureBytes_=0;mutation_.reset();mutationBusy_=false;
 }
};
}
