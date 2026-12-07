#include "ClipboardLoadPort.h"
#include <cassert>
#include <limits>
namespace {
class RecordingPort final:public dk::IClipboardLoadPort {
public:
 int calls=0;
 dk::ClipboardLoadStatus next=dk::ClipboardLoadStatus::loaded;
 dk::ClipId first=0,last=0;
 std::size_t count=0;
 dk::PasteMode mode=dk::PasteMode::Original;
private:
 dk::ClipboardLoadResult loadValidated(const dk::ClipboardLoadRequest& r)noexcept override{
  ++calls;first=r.ids.front();last=r.ids.back();count=r.ids.size();mode=r.mode;
  return {next};
 }
};
}
int main(){
 using namespace dk;
 RecordingPort adapter;IClipboardLoadPort& port=adapter;
 assert(!port.load({{},PasteMode::Original}).loaded());
 assert(port.load({{0},PasteMode::Original}).status==ClipboardLoadStatus::invalidRequest);
 assert(port.load({{-1},PasteMode::Original}).status==ClipboardLoadStatus::invalidRequest);
 assert(port.load({{4,4},PasteMode::Original}).status==ClipboardLoadStatus::invalidRequest);
 assert(port.load({{1},static_cast<PasteMode>(99)}).status==ClipboardLoadStatus::invalidRequest);
 ClipboardLoadRequest batch;
 for(ClipId i=1;i<=static_cast<ClipId>(clipboardLoadLimit)+1;++i)batch.ids.push_back(i);
 assert(port.load(batch).status==ClipboardLoadStatus::invalidRequest&&adapter.calls==0);
 batch.ids.pop_back();
 assert(port.load(batch).loaded()&&adapter.count==clipboardLoadLimit&&adapter.first==1&&adapter.last==48);
 assert(port.load({{9,3,7},PasteMode::PlainText}).loaded());
 assert(adapter.first==9&&adapter.last==7&&adapter.count==3&&adapter.mode==PasteMode::PlainText);
 // The common contract uses 64-bit IDs; native Ditto alone limits to INT_MAX.
 assert(port.load({{std::numeric_limits<ClipId>::max()},PasteMode::Original}).loaded());
 for(auto code:{ClipboardLoadStatus::permissionDenied,ClipboardLoadStatus::unsupported,ClipboardLoadStatus::unavailable,ClipboardLoadStatus::failed}){
  adapter.next=code;const auto r=port.load({{1},PasteMode::Original});
  assert(r.status==code&&!r.loaded());
 }
 assert(adapter.calls==7);
}
