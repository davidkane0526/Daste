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
 HistoryWorker worker;assert(worker.start(":memory:"));
 ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 assert(worker.submit(p,"test.exe"));assert(until([&]{return worker.revision()==1;}));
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
 ClipboardPayload second;assert(second.add(ClipboardFormatId::unicodeText,{66,0,0,0})==ClipboardPayloadStatus::ok);
 assert(worker.submit(second,"test.exe"));worker.stop();assert(worker.revision()==2);
 assert(!worker.submit(p,"test.exe"));
}
