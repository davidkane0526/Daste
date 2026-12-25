#pragma once
#include "../Services/BackendOwner.h"
#include "../Core/ImageComposition.h"
#ifdef _WIN32
#include "../Adapters/Win32PngPixels.h"
#endif
#include "../Storage/NativeHistoryRepository.h"
#include "../Services/PayloadClipboardLoader.h"
namespace dk::app {
// Real persistent repository selection. Host supplies settings, lifecycle,
// shortcut, clipboard and other platform adapters. Their lifetimes must
// extend through worker drain. No legacy fallback or profile switch.
struct NativeBackendPorts{
 ISettingsStore& settings;IHistoryLocation& location;IShortcutRegistry& shortcuts;
 IStartupPort& startup;ICaptureControl& capture;IEngineCompatibility& engine;
 IClipboardPayloadWriter& writer;
};
class NativeBackend final:public IApplicationBackend{
 std::string path_;NativeBackendPorts ports_;rules::Book rules_;
 void checkScope(const std::string& scope){if(scope!=path_)throw std::invalid_argument("native history scope mismatch");}
 class ReadSession final:public IHistoryReadSession{
  std::string path_;
 public:
  explicit ReadSession(std::string path):path_(std::move(path)){}
  std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board,bool favorites,const std::atomic_bool& cancel)override{
   if(cancel.load())return {};NativeHistoryRepository repo(path_,true,&cancel);auto result=repo.queryLayers(text,before,limit,kind,board,favorites);return cancel.load()?std::pair<PanelPage,PanelPage>{}:std::move(result);
  }
  ClipDetail detail(std::int64_t id,const std::atomic_bool& cancel)override{
   if(cancel.load())return {};NativeHistoryRepository repo(path_,true,&cancel);auto d=repo.detail(id);return cancel.load()?ClipDetail{}:std::move(d);
  }
  bool matchesLocalRaster(std::int64_t id,std::int64_t revision)override{
   NativeHistoryRepository repo(path_,true);return repo.matchesLocalRaster(id,revision);
  }
  bool matchesLocalPlainText(std::int64_t id,std::int64_t revision,std::u16string_view text)override{
   NativeHistoryRepository repo(path_,true);return repo.matchesLocalPlainText(id,revision,text);
  }
  HistoryReadStats stats()const noexcept override{return {};}
 };
 class Loader final:public IClipboardLoadPort{
  NativeHistoryStore store_;PayloadClipboardLoader loader_;
  ClipboardLoadResult loadValidated(const ClipboardLoadRequest& request)noexcept override{return loader_.load(request);}
 public:
  Loader(const std::string& path,IClipboardPayloadWriter& writer,ISettingsStore& settings):store_(path),loader_(store_,writer,separator(settings),settings.integer(u"DasteNativeReverseMultiPaste",0)!=0,settings.integer(u"DasteNativeSaveMultiPaste",0)!=0){}
  static std::u16string separator(ISettingsStore& settings){auto value=settings.text(u"DasteNativeMultiPasteSeparator",u"[LF]");std::size_t at=0;while((at=value.find(u"[LF]",at))!=value.npos){value.replace(at,4,u"\r\n");at+=2;}return value;}
 };
public:
 NativeBackend(std::string path,NativeBackendPorts ports):path_(std::move(path)),ports_(ports),rules_(ports.settings){
  if(path_.empty()||path_==":memory:")throw std::invalid_argument("native backend needs persistent scope");
  NativeHistoryStore check(path_);
 }
 BackendCapabilities capabilities()const noexcept override{return {.searchModes=true,.imageComposition=true};}
 ClipboardPayload composeImages(const std::vector<ClipId>& ids,bool horizontal)override{
  if(ids.size()<2||!validClipboardLoad({ids}))return {};
  NativeHistoryStore source(path_,false,true);
  ImageComposition canvas(horizontal);
  for(auto id:ids){
   if(!canvas.remaining())return {};
   auto read=source.readCompositionPayload(id);
   if(read.status!=ClipboardLoadStatus::loaded)return {};
   Thumbnail image;
#ifdef _WIN32
   if(auto png=read.payload.find(ClipboardFormatId::png))
    image=pngThumbnail(png->bytes.data(),png->bytes.size(),160,nullptr,canvas.remaining());
#endif
   for(auto format:{ClipboardFormatId::dib,ClipboardFormatId::dibV5}){
    if(image.width)break;
    if(auto dib=read.payload.find(format))
     image=dibThumbnail(dib->bytes.data(),dib->bytes.size(),160,nullptr,canvas.remaining());
   }
   if(!canvas.append(std::move(image)))return {};
  }
  return canvas.finish();
 }
 std::function<DragPayload()> dragLoader(std::vector<ClipId> ids)override{
  return [path=path_,ids=std::move(ids),separator=Loader::separator(ports_.settings),reverse=ports_.settings.integer(u"DasteNativeReverseMultiPaste",0)!=0]{
   NativeHistoryStore source(path,false,true);return loadDragPayload(source,ids,separator,reverse);
  };
 }
 bool stageImage(const ClipboardPayload& image)noexcept override{
  return image.formatCount()==1&&image.contains(ClipboardFormatId::dib)&&ports_.writer.write(image).written();
 }
 bool stagePayload(const ClipboardPayload& payload)noexcept override{
  return !payload.empty()&&payload.valid()&&ports_.writer.write(payload).written();
 }
 rules::Book* applicationRules()noexcept override{return &rules_;}
 ISettingsStore& settings()noexcept override{return ports_.settings;}
 IHistoryLocation& historyLocation()noexcept override{return ports_.location;}
 IShortcutRegistry& shortcuts()noexcept override{return ports_.shortcuts;}
 IStartupPort& startup()noexcept override{return ports_.startup;}
 ICaptureControl& captureControl()noexcept override{return ports_.capture;}
 IEngineCompatibility& engineCompatibility()noexcept override{return ports_.engine;}
 std::unique_ptr<IHistoryViewRepository> openHistory(std::string scope)override{checkScope(scope);return std::make_unique<NativeHistoryRepository>(path_);}
 std::shared_ptr<IHistoryReadSession> openReadSession(std::string scope)override{checkScope(scope);return std::make_shared<ReadSession>(path_);}
 std::unique_ptr<IClipboardLoadPort> clipboardLoader(std::u16string_view script)override{if(!script.empty())throw std::invalid_argument("native scripts unsupported");return std::make_unique<Loader>(path_,ports_.writer,ports_.settings);}
 std::optional<HistoryEditRequest> prepareHistoryEdit(std::int64_t source,std::u16string_view text,const std::string& rtf,const PreviewSnapshot& revision)override{
  if(source<=0||text.empty()||text.size()>32768||rtf.size()>65536||(!rtf.empty()&&!safeTextRtf(rtf)))return {};HistoryEditRequest edit;edit.source=source;edit.text=text;edit.rtf=rtf;edit.description=text.substr(0,1024);edit.revision=revision;return edit;
 }
};
}
