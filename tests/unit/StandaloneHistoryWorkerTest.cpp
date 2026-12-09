#include "../../DK/Standalone/HistoryWorker.h"
#include <cassert>
#include <chrono>
#include <thread>
using namespace dk;using namespace dk::standalone;
template<class P> bool until(P p){
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 do{if(p())return true;std::this_thread::sleep_for(std::chrono::milliseconds(5));}while(std::chrono::steady_clock::now()<deadline);
 return false;
}
int main(){
 std::atomic<unsigned> wakeups{0};
 HistoryWorker worker;assert(worker.start(":memory:",{},[&]{wakeups.fetch_add(1);}));
 ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 assert(worker.submit(p,"test.exe"));assert(until([&]{return worker.revision()==1;}));
 assert(until([&]{return wakeups.load()>0;}));
 for(std::uint64_t token=1;token<50;++token)worker.search(token,"missing");
 worker.search(50,"A");
 std::optional<HistoryWorker::QueryResult> rows;
 assert(until([&]{auto r=worker.takeQuery();if(r&&r->token==50){rows=std::move(r);return true;}return false;}));
 assert(rows&&rows->rows.size()==1&&rows->rows.front().preview=="A");
 worker.load(7,rows->rows.front().id);
 std::optional<HistoryWorker::LoadResult> loaded;
 assert(until([&]{auto r=worker.takeLoad();if(r){loaded=std::move(r);return true;}return false;}));
 assert(loaded->token==7&&loaded->payload&&*loaded->payload==p);
 worker.load(8,-1);assert(until([&]{auto r=worker.takeLoad();return r&&r->token==8&&!r->payload;}));
 const auto id=rows->rows.front().id;
 worker.preview(15,id);
 assert(until([&]{auto r=worker.takePreview();return r&&r->token==15&&r->id==id&&r->preview.text==u"A"&&r->preview.editableText;}));
 assert(worker.mutate(1,id,HistoryWorker::MutationKind::pin,true));
 assert(until([&]{auto r=worker.takeMutation();return r&&r->token==1&&r->ok;}));
 assert(worker.mutate(2,id,HistoryWorker::MutationKind::favorite,true));
 assert(until([&]{auto r=worker.takeMutation();return r&&r->token==2&&r->ok;}));
 worker.search(51,"A");
 assert(until([&]{auto r=worker.takeQuery();return r&&r->token==51&&r->rows.size()==1&&r->rows[0].pinned&&r->rows[0].favorite;}));
 assert(worker.saveText(3,u"A"));
 assert(until([&]{auto r=worker.takeMutation();return r&&r->token==3&&r->ok;}));
 worker.search(52,"A");
 assert(until([&]{auto r=worker.takeQuery();return r&&r->token==52&&r->rows.size()==2
   &&r->rows[0].id==id&&r->rows[0].pinned&&r->rows[0].favorite&&r->rows[1].id!=id;}));
 assert(!makeEditedText(std::u16string(1,0xd800)));
 ClipboardPayload second;assert(second.add(ClipboardFormatId::unicodeText,{66,0,0,0})==ClipboardPayloadStatus::ok);
 assert(worker.submit(second,"test.exe"));worker.stop();assert(worker.revision()==5);
 assert(!worker.submit(p,"test.exe"));
}
