#include "BackendOwner.h"
#include "../../DK/Services/ClipMutationRequest.h"
#include "PayloadClipboardLoader.h"
#include "../../DK/App/NativeBackend.h"
#include "../../DK/Services/PanelBackendAccess.h"
#include "../../DK/Services/FocusPastePolicy.h"
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include "../../DK/App/Win32NativeRuntime.h"
#include "../../DK/App/Win32NativePlatform.h"
#include "../../DK/App/Win32NativeAppHost.h"
#endif
#include <cassert>
#include <map>
#include <stdexcept>
using namespace dk;
namespace {
#ifdef _WIN32
// In-memory shell API; no real tray icon, clipboard or Explorer changes.
struct TrayFixture{
 static inline int addCalls=0,modifyCalls=0,failures=0;
 static BOOL WINAPI notify(DWORD op,PNOTIFYICONDATAW){
  if(op==NIM_ADD){++addCalls;if(failures>0){--failures;return FALSE;}return TRUE;}
  if(op==NIM_MODIFY){++modifyCalls;return FALSE;}
  return op==NIM_DELETE;
 }
 static void run(){
  win32::HostWindow owner;assert(owner.start([](void*,UINT)noexcept{},nullptr));
  unsigned resumes=0;
  assert(owner.attachShell([](void* ptr,UINT msg,WPARAM,LPARAM)noexcept{
   if(msg==WM_POWERBROADCAST)++*static_cast<unsigned*>(ptr);
  },&resumes));
  SendMessageW(owner.window(),WM_POWERBROADCAST,PBT_APMSUSPEND,0);assert(resumes==0);
  SendMessageW(owner.window(),WM_POWERBROADCAST,PBT_APMRESUMEAUTOMATIC,0);
  SendMessageW(owner.window(),WM_POWERBROADCAST,PBT_APMRESUMESUSPEND,0);assert(resumes==2);
  auto icon=LoadIconW(nullptr,IDI_APPLICATION);assert(icon);
  win32::NativeTray tray(notify);failures=1;
  // Without an activation shortcut do not start an inaccessible host.
  assert(!tray.start(owner.window(),icon,true,false));failures=2;
  assert(tray.start(owner.window(),icon,true,true)&&!tray.visible());
  assert(tray.retryRecovery()&&!tray.visible());
  assert(tray.retryRecovery()&&tray.visible());
  failures=2;assert(!tray.recover()&&tray.retryRecovery()&&!tray.visible());
  assert(tray.retryRecovery()&&tray.visible());
  failures=20;assert(!tray.recover());
  for(int i=0;i<5;++i)assert(tray.retryRecovery());
  assert(!tray.retryRecovery()&&!tray.visible());
  const int before=addCalls;for(int i=0;i<20;++i)assert(tray.retryRecovery());
  assert(addCalls==before&&modifyCalls>0);
  failures=0;assert(tray.recover()&&tray.visible());
  failures=1;assert(!tray.recover()&&tray.setVisible(false));
  const int hidden=addCalls;assert(tray.retryRecovery()&&tray.recover()&&!tray.visible()&&addCalls==hidden);
  assert(tray.stop()&&owner.stop());
 }
};
#endif
// Deliberately independent of Ditto, OS APIs, or the live database. An
// alternate provider with a single in-memory clip exercises the real public
// composition and native-loader-independent path. Not a shipping backend.
struct State{
 std::map<std::u16string,std::int32_t> numbers;
 std::map<std::u16string,std::u16string> strings;
 std::u16string text=u"alpha";
 bool favorite=false,requested=true,startup=false,chinese=false;
 std::vector<std::u16string> formats{u"text.unicode"};
 std::uint32_t shortcut=0;
 int writes=0;
 ClipboardPayload last;
};
struct Settings final:ISettingsStore{
 State& s;explicit Settings(State& state):s(state){}
 std::int32_t integer(std::u16string_view key,std::int32_t fallback)override{auto i=s.numbers.find(std::u16string(key));return i==s.numbers.end()?fallback:i->second;}
 bool setInteger(std::u16string_view key,std::int32_t value)override{if(!appSettingKey(key))return false;s.numbers[std::u16string(key)]=value;return true;}
 std::u16string text(std::u16string_view key,std::u16string_view fallback)override{auto i=s.strings.find(std::u16string(key));return i==s.strings.end()?std::u16string(fallback):i->second;}
 bool setText(std::u16string_view key,std::u16string_view value)override{if(!appSettingKey(key))return false;s.strings[std::u16string(key)]=value;return true;}
};
struct Location final:IHistoryLocation{std::u16string activeLocation()override{return u"fixture";}};
struct Shortcuts final:IShortcutRegistry{
 State& s;explicit Shortcuts(State& state):s(state){}
 ShortcutBinding binding(ShortcutSlot slot)override{return validShortcutSlot(slot)?ShortcutBinding{true,s.shortcut,describe(s.shortcut),shortcutReport(s.shortcut!=0,s.shortcut!=0,false,ShortcutFailure::other,0)}:ShortcutBinding{};}
 std::u16string describe(std::uint32_t code)override{return code?u"fixture chord":u"";}
 ShortcutEditResult change(ShortcutSlot slot,std::uint32_t code)override{if(!validShortcutSlot(slot))return {ShortcutEditStatus::unavailable};s.shortcut=code;return {ShortcutEditStatus::applied};}
 std::vector<ShortcutDiagnostic> diagnostics(bool)override{auto b=binding({});return {{u"fixture",b.display,b.report,!b.code}};}
};
struct Startup final:IStartupPort{
 State& s;explicit Startup(State& state):s(state){}
 StartupState state()override{return s.startup?StartupState::enabled:StartupState::disabled;}
 StartupChange setEnabled(bool value)override{s.startup=value;return StartupChange::changed;}
};
struct Capture final:ICaptureControl{
 State& s;explicit Capture(State& state):s(state){}
 bool requested()override{return s.requested;}bool connected()override{return s.requested;}
 void setRequested(bool value)override{s.requested=value;}
};
struct Engine final:IEngineCompatibility{
 State& s;explicit Engine(State& state):s(state){}
 bool historyContains(std::int64_t id)override{return id==1;}
 void previewCreated(std::int64_t,std::int32_t)override{}
 void setLanguage(bool chinese)override{s.chinese=chinese;}
 std::vector<std::u16string> captureFormats()override{return s.formats;}
 void replaceCaptureFormats(const std::vector<std::u16string>& formats)override{s.formats=formats;}
 void reloadCaptureFormats()override{}
 std::int64_t clipCount()override{return 1;}
 std::int64_t legacyReceivedCount()override{return 0;}
 std::int64_t legacySentCount()override{return 0;}
 void stopLegacyNetwork()override{}
 bool protectedBoard(std::int64_t id)override{return id==0;}
};
struct Repository final:IHistoryViewRepository{
 State& s;explicit Repository(State& state):s(state){}
 RepositoryPage query(const HistoryQueryRequest& q)override{if(!validHistoryQuery(q))throw std::invalid_argument("query");return {{{1,"fixture"}},false};}
 HistoryMutationResult mutate(const HistoryMutationRequest& r)override{
  if(!validHistoryMutation(r)||r.kind!=HistoryMutationKind::favorite||r.ids!=std::vector<std::int64_t>{1})return {RepositoryStatus::invalidRequest};
  s.favorite=r.enabled;return {RepositoryStatus::committed,1,0};
 }
 std::pair<PanelPage,PanelPage> queryLayers(std::string_view,std::int64_t,std::size_t,int,std::int64_t,bool favorites)override{
  PanelPage p;if(!favorites||s.favorite){PanelRow r{};r.id=1;r.summary="fixture";r.favorite=s.favorite;p.rows.push_back(std::move(r));}return {{},std::move(p)};
 }
 ClipDetail detail(std::int64_t id)override{ClipDetail d;if(id==1){d.id=id;d.text=s.text;}return d;}
 HistoryEditResult saveEdit(const HistoryEditRequest& edit,bool overwrite)override{if(edit.source!=1||!overwrite||edit.text.empty())return {};s.text=edit.text;return {1,0,false,0};}
};
struct ReadSession final:IHistoryReadSession{
 State& s;explicit ReadSession(State& state):s(state){}
 std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board,bool favorites,const std::atomic_bool& cancel)override{
  if(cancel.load())return {};return Repository(s).queryLayers(text,before,limit,kind,board,favorites);
 }
 ClipDetail detail(std::int64_t id,const std::atomic_bool& cancel)override{return cancel.load()?ClipDetail{}:Repository(s).detail(id);}
 HistoryReadStats stats()const noexcept override{return {};}
};
struct Payload final:IHistoryPayloadSource{
 State& s;explicit Payload(State& state):s(state){}
 HistoryPayloadResult readPayload(ClipId id)override{
  if(id!=1)return {ClipboardLoadStatus::unavailable,{}};
  ClipboardPayload p;std::vector<std::uint8_t> text;
  for(auto c:s.text){text.push_back(static_cast<std::uint8_t>(c));text.push_back(static_cast<std::uint8_t>(c>>8));}
  text.insert(text.end(),{0,0});
  assert(p.add(ClipboardFormatId::unicodeText,std::move(text))==ClipboardPayloadStatus::ok);
  assert(p.add(ClipboardFormatId::richText,{123,125,0})==ClipboardPayloadStatus::ok);
  return {ClipboardLoadStatus::loaded,std::move(p)};
 }
};
struct Writer final:IClipboardPayloadWriter{
 State& s;explicit Writer(State& state):s(state){}
 ClipboardWriteResult writeValid(const ClipboardPayload& p)noexcept override{try{s.last=p;++s.writes;return {ClipboardWriteStatus::written};}catch(...){return {};}}
};
struct Provider final:IApplicationBackend{
 State& s;Settings setting;Location location;Shortcuts keys;Startup run;Capture capture;Engine engine;Payload payload;Writer writer;
 explicit Provider(State& state):s(state),setting(s),keys(s),run(s),capture(s),engine(s),payload(s),writer(s){}
 ISettingsStore& settings()noexcept override{return setting;}
 IHistoryLocation& historyLocation()noexcept override{return location;}
 IShortcutRegistry& shortcuts()noexcept override{return keys;}
 IStartupPort& startup()noexcept override{return run;}
 ICaptureControl& captureControl()noexcept override{return capture;}
 IEngineCompatibility& engineCompatibility()noexcept override{return engine;}
 std::unique_ptr<IHistoryViewRepository> openHistory(std::string scope)override{if(scope!="fixture")throw std::invalid_argument("scope");return std::make_unique<Repository>(s);}
 std::shared_ptr<IHistoryReadSession> openReadSession(std::string scope)override{if(scope!="fixture")throw std::invalid_argument("scope");return std::make_shared<ReadSession>(s);}
 std::unique_ptr<IClipboardLoadPort> clipboardLoader(std::u16string_view script)override{if(!script.empty())throw std::invalid_argument("unsupported script");return std::make_unique<PayloadClipboardLoader>(payload,writer);}
 std::optional<HistoryEditRequest> prepareHistoryEdit(std::int64_t source,std::u16string_view text,const std::string& rtf,const PreviewSnapshot& revision)override{HistoryEditRequest r;r.source=source;r.text=text;r.rtf=rtf;r.revision=revision;return r;}
};
struct Tray final:ITrayCommandPort{unsigned calls=0;bool dispatch(std::uint32_t)noexcept override{++calls;return true;}};
}
int main(int argc,char** argv){
 using K=dk::HistoryMutationKind;
 for(auto kind:{K::favorite,K::pin,K::remove,K::createBoard,K::renameBoard,K::moveBoard,K::insertOrder,K::swapOrder,K::removeBoard,K::insertPinnedOrder}){
  dk::ClipMutationRequest request{"fixture",kind,{1,2},3,true,u"fixture",4.0,5.0};
  const auto result=dk::historyMutation(request);
  assert(result.kind==kind&&result.ids==request.ids&&result.group==3&&result.enabled&&result.name==request.name&&result.sourceRank==4.0&&result.targetRank==5.0);
 }
 const auto invalid=dk::historyMutation({"fixture",static_cast<K>(999),{1}});
 assert(!dk::validHistoryMutation(invalid));
 assert(argc==2);const std::string nativePath=argv[1];std::filesystem::remove(nativePath);
 State first,second;
 BackendOwner a(std::make_unique<Provider>(first)),b(std::make_unique<Provider>(second));
 auto exercise=[](IApplicationBackend& api){
  assert(api.settings().setInteger(u"DasteLanguage",1)&&api.settings().integer(u"DasteLanguage",0)==1);
  assert(api.settings().setText(u"DasteSyncDisplayName",u"\u4e2d\u6587")&&api.settings().text(u"DasteSyncDisplayName",u"")==u"\u4e2d\u6587");
  assert(api.historyLocation().activeLocation()==u"fixture");
  assert(api.shortcuts().change({},42).status==ShortcutEditStatus::applied&&api.shortcuts().binding({}).report.bound());
  assert(!api.shortcuts().binding({ShortcutGroup::buffer,15}).available);
  assert(api.startup().setEnabled(true)==StartupChange::changed&&api.startup().state()==StartupState::enabled);
  api.captureControl().setRequested(false);assert(!api.captureControl().connected());
  auto& engine=api.engineCompatibility();assert(engine.historyContains(1)&&!engine.historyContains(2)&&engine.clipCount()==1);
  engine.setLanguage(true);engine.replaceCaptureFormats({u"text.unicode",u"image.png"});assert(engine.captureFormats().size()==2);
  auto history=api.openHistory("fixture");auto session=api.openReadSession("fixture");
  assert(history->mutate({HistoryMutationKind::favorite,{1},0,true}).committed());
  std::atomic_bool cancel=false;assert(session->queryLayers("",0,48,0,0,true,cancel).second.rows.size()==1);
  auto edit=api.prepareHistoryEdit(1,u"updated",{},{});assert(edit&&history->saveEdit(*edit,true).saved==1);
  assert(session->detail(1,cancel).text==u"updated");cancel=true;assert(session->detail(1,cancel).id==0);
  auto loader=api.clipboardLoader({});assert(loader->load({{1},PasteMode::Original}).loaded());
  assert(loader->load({{1},PasteMode::PlainText}).loaded());
  assert(loader->load({{1,2},PasteMode::Original}).status==ClipboardLoadStatus::unavailable);
  assert(loader->load({{2},PasteMode::Original}).status==ClipboardLoadStatus::unavailable);
  assert(loader->load({{},PasteMode::Original}).status==ClipboardLoadStatus::invalidRequest);
 };
 exercise(a.backend());assert(first.writes==2&&first.last.formatCount()==1&&first.last.contains(ClipboardFormatId::unicodeText));
 assert(first.chinese&&first.formats.size()==2);
 assert(second.writes==0&&!second.favorite&&!second.startup&&!second.chinese&&second.formats.size()==1&&second.text==u"alpha");
 exercise(b.backend());assert(second.writes==2);
 HostLifecycle lifecycle;int started=0,stopped=0;
 assert(lifecycle.start([&]{++started;assert(lifecycle.phase()==HostPhase::starting);}));
 assert(!lifecycle.start([&]{++started;}));assert(lifecycle.stop([&]{++stopped;assert(lifecycle.phase()==HostPhase::stopping);}));
 assert(!lifecycle.stop([&]{++stopped;})&&started==1&&stopped==1);
 Tray tray;assert(!dispatchTraySelection(tray,0)&&dispatchTraySelection(tray,42)&&tray.calls==1);
 bool missing=false;try{BackendOwner none(nullptr);}catch(const std::invalid_argument&){missing=true;}assert(missing);
 {
  State state;Provider platform(state);
  app::NativeBackendPorts ports{platform.setting,platform.location,platform.keys,platform.run,platform.capture,platform.engine,platform.writer};
  NativeHistoryStore capture(nativePath);ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
  const auto saved=capture.saveLocal({p,"win32:notepad.exe",1000});assert(saved.status==LocalSaveStatus::inserted);
  BackendOwner native(std::make_unique<app::NativeBackend>(nativePath,ports));PanelBackendAccess panel(native.backend());
  auto* book=native.backend().applicationRules();
  assert(book&&!a.backend().applicationRules());
  using namespace dk::rules;
  assert(book->replace(List::keys,0,u"Terminal.exe=Ctrl+Shift+V")==Update::saved);
  assert(book->replace(List::keys,1,u"*.exe=Shift+Insert")==Update::saved);
  assert(book->replace(List::keys,2,u"*.exe=Ctrl+Insert")==Update::saved);
  assert(book->replace(List::keys,3,u"*.exe=Shift+Delete")==Update::saved);
  assert(book->replace(List::keys,1,u"*.exe=Alt+F4")==Update::invalid);
  const auto& bindings=*book->lines(List::keys);
  assert(resolve(bindings,"terminal.exe",Action::paste)==Chord::ctrlShift);
  assert(resolve(bindings,"editor.exe",Action::paste)==Chord::insertKey);
  assert(resolve(bindings,"editor.exe",Action::copy)==Chord::insertKey);
  assert(resolve(bindings,"editor.exe",Action::cut)==Chord::insertKey);
  assert(book->replace(List::keys,1,u"")==Update::saved);
  assert(resolve(*book->lines(List::keys),"editor.exe",Action::paste)==Chord::standard);
  assert(resolve(*book->lines(List::keys),"editor.exe",Action::paste,Chord::ctrlShift)==Chord::ctrlShift);
  assert(parseActionChord(Action::copy,u"^{INS}")==Chord::insertKey&&describeActionChord(Action::copy,Chord::insertKey)==u"Ctrl+Insert");
  assert(parseActionChord(Action::cut,u"+{DEL}")==Chord::insertKey&&describeActionChord(Action::cut,Chord::insertKey)==u"Shift+Delete");
  assert(parseActionChord(Action::paste,u"^+v")==Chord::ctrlShift&&describeActionChord(Action::paste,Chord::ctrlShift)==u"Ctrl+Shift+V");
  {
   FocusPastePolicy customSettle;
   customSettle.begin(100,200);
   assert(customSettle.observe({true,true,true,true,250})==PasteDecision::wait);
   assert(customSettle.observe({true,true,true,true,440})==PasteDecision::wait);
   assert(customSettle.observe({true,true,true,true,450})==PasteDecision::send);
  }
  assert(!native.backend().capabilities().pasteScripts);
  bool rejectedScript=false;
  try{native.backend().clipboardLoader(u"unsupported");}catch(const std::invalid_argument&){rejectedScript=true;}
  assert(rejectedScript);
  auto reader=panel.reader(nativePath);std::atomic_bool cancel=false;assert(reader->detail(saved.id,cancel).text==u"A");
  auto repository=panel.history(nativePath);assert(repository->mutate({HistoryMutationKind::favorite,{saved.id},0,true}).committed());
  auto loader=panel.loader();assert(loader->load({{saved.id},PasteMode::PlainText}).loaded()&&state.last==p);
  ClipboardPayload secondPayload;assert(secondPayload.add(ClipboardFormatId::unicodeText,{66,0,0,0})==ClipboardPayloadStatus::ok);
  auto second=capture.saveLocal({secondPayload,"win32:notepad.exe",2000});assert(second.status==LocalSaveStatus::inserted);
  assert(loader->load({{saved.id,second.id},PasteMode::PlainText}).loaded());
  assert(state.last.find(ClipboardFormatId::unicodeText)->bytes==(std::vector<std::uint8_t>{65,0,13,0,10,0,66,0,0,0}));
  assert(loader->load({{saved.id,second.id},PasteMode::Original}).loaded());
  assert(state.last.find(ClipboardFormatId::unicodeText)->bytes==(std::vector<std::uint8_t>{65,0,13,0,10,0,66,0,0,0}));
  assert(platform.setting.setText(u"DasteNativeMultiPasteSeparator",u" | ")&&platform.setting.setInteger(u"DasteNativeReverseMultiPaste",1));
  auto reverse=panel.loader();assert(reverse->load({{saved.id,second.id},PasteMode::PlainText}).loaded());
  assert(state.last.find(ClipboardFormatId::unicodeText)->bytes==(std::vector<std::uint8_t>{66,0,32,0,124,0,32,0,65,0,0,0}));
  assert(platform.setting.setText(u"DasteNativeMultiPasteSeparator",u""));auto noSeparator=panel.loader();assert(noSeparator->load({{saved.id,second.id},PasteMode::PlainText}).loaded());
  assert(state.last.find(ClipboardFormatId::unicodeText)->bytes==(std::vector<std::uint8_t>{66,0,65,0,0,0}));
  // Same common-format aggregation contract as Ditto's CF_HDROP aggregator.
  auto drop=[](char16_t suffix){std::vector<std::uint8_t> b(20);b[0]=20;b[16]=1;for(auto c:std::u16string{u'C',u':',u'\\',suffix}){b.push_back(static_cast<std::uint8_t>(c));b.push_back(static_cast<std::uint8_t>(c>>8));}b.insert(b.end(),{0,0,0,0});return b;};
  auto files=composeFileDrops({drop(u'a'),drop(u'b')});assert(files&&files->size()==42&&(*files)[26]=='a'&&(*files)[36]=='b');
  auto malformed=drop(u'a');malformed.resize(22);assert(!composeFileDrops({malformed,drop(u'b')}));
  std::vector<std::uint8_t> ansiDrop(20);ansiDrop[0]=20;ansiDrop.insert(ansiDrop.end(),{'C',':','\\','a',0,0});
  auto decode=[](std::string_view value)->std::optional<std::u16string>{if(value!="C:\\a")return {};return u"C:\\a";};
  auto reject=[](std::string_view)->std::optional<std::u16string>{return {};};
  assert(!composeFileDrops({ansiDrop,drop(u'b')}));
  assert(composeMixedFileDrops({ansiDrop,drop(u'b')},decode)==files);
  assert(composeMixedFileDrops({drop(u'b'),ansiDrop},decode)==composeFileDrops({drop(u'b'),drop(u'a')}));
  assert(!composeMixedFileDrops({ansiDrop,drop(u'b')},reject));
  assert(!composeMixedFileDrops({ansiDrop,malformed},decode));
  assert(composeMixedFileDrops({ansiDrop},reject)==composeFileDrops({ansiDrop}));
  struct FileSource final:IHistoryPayloadSource{
   std::vector<std::uint8_t> ansi,wide;
   HistoryPayloadResult readPayload(ClipId id)override{
    ClipboardPayload p;if(id!=1&&id!=2)return {ClipboardLoadStatus::unavailable,{}};
    if(p.addCopy(ClipboardFormatId::fileDrop,(id==1?ansi:wide).data(),(id==1?ansi:wide).size())!=ClipboardPayloadStatus::ok)return {ClipboardLoadStatus::failed,{}};
    return {ClipboardLoadStatus::loaded,std::move(p)};
   }
   std::optional<std::u16string> decodeAnsiFileDropName(std::string_view value)override{
    if(value!="C:\\a")return {};return u"C:\\a";
   }
  } fileSource;
  fileSource.ansi=ansiDrop;fileSource.wide=drop(u'b');
  PayloadClipboardLoader fileLoader(fileSource,platform.writer);
  assert(fileLoader.load({{1,2},PasteMode::Original}).loaded());
  assert(state.last.find(ClipboardFormatId::fileDrop)->bytes==*files);
#ifdef _WIN32
  assert(capture.decodeAnsiFileDropName("C:\\a")==std::optional<std::u16string>(u"C:\\a"));
  assert(composeMixedFileDrops({ansiDrop,drop(u'b')},[&](std::string_view name){return capture.decodeAnsiFileDropName(name);})==files);
#endif
  struct RichSource final:IHistoryPayloadSource{
   HistoryPayloadResult readPayload(ClipId id)override{ClipboardPayload p;p.add(ClipboardFormatId::unicodeText,{static_cast<std::uint8_t>(64+id),0,0,0});p.add(ClipboardFormatId::richText,{123,125,0});return {ClipboardLoadStatus::loaded,std::move(p)};}
  } richSource;
  PayloadClipboardLoader richLoader(richSource,platform.writer);
  assert(richLoader.load({{1,2},PasteMode::Original}).status==ClipboardLoadStatus::unsupported);
  assert(richLoader.load({{1,2},PasteMode::PlainText}).loaded());
  auto rtf=[](std::string_view value){std::vector<std::uint8_t> v(value.begin(),value.end());v.push_back(0);return v;};
  auto rich=composeSimpleRtf({rtf("{\\rtf1\\ansi \\b A}"),rtf("{\\rtf1\\ansi \\i B}")},u"\r\n");
  assert(rich&&simpleRtfBody(*rich)&&!composeSimpleRtf({rtf("{\\rtf1\\ansi {\\fonttbl X}A}")},u""));
  // Different documents use the same source resource IDs for different
  // fonts and colors. The merged document must retain both associations.
  auto aRtf=rtf("{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}{\\colortbl;\\red255\\green0\\blue0;}\\f0\\cf1\\b A}");
  auto bRtf=rtf("{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0\\froman Times New Roman;}}{\\colortbl;\\red0\\green0\\blue255;}\\f0\\cf1\\i B}");
  auto resourceRich=composeTextRtf({aRtf,bRtf},u"\r\n");
  assert(resourceRich);std::string rendered(resourceRich->begin(),resourceRich->end()-1);
  assert(rendered.find("{\\f0 \\fswiss Arial;}")!=rendered.npos&&rendered.find("{\\f1 \\froman Times New Roman;}")!=rendered.npos);
  assert(rendered.find("\\f0 \\cf1 \\b A")!=rendered.npos&&rendered.find("\\f1 \\cf2 \\i B")!=rendered.npos);
  assert(rendered.find("{\\uc1 \\par }")!=rendered.npos);
  assert(!composeTextRtf({aRtf,rtf("{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0\\fnil Arial;}}\\f9 A}")},u""));
  assert(!composeTextRtf({aRtf,rtf("{\\rtf1\\ansi\\ansicpg936{\\fonttbl{\\f0\\fnil Arial;}}\\f0 A}")},u""));
  assert(!composeTextRtf({aRtf,rtf("{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0\\fnil Arial;}}{\\object X}}")},u""));
  assert(!composeTextRtf({aRtf,rtf("{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0\\fnil Arial;}}\\cf9 A}")},u""));
  auto pictureRtf=rtf("{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}\\f0 {\\pict\\pngblip\\picw1\\pich1 89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000d4944415408d763f8cfc0f01f00050001ff89993d1d0000000049454e44ae426082}}");
  auto pictures=composeTextRtf({aRtf,pictureRtf},u"\r\n");assert(pictures);
  std::string picOut(pictures->begin(),pictures->end()-1);
  assert(picOut.find("{\\pict\\pngblip\\picw1\\pich1 89504e470d0a1a0a")!=picOut.npos);
  assert(!composeTextRtf({aRtf,rtf("{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}{\\pict\\pngblip 0000000000000000}}")},u""));
  assert(!composeTextRtf({aRtf,rtf("{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}{\\pict\\pngblip\\bin8 abcdefgh}}")},u""));
  // Same source list ID/override ID in independent documents must not
  // alias after composition. Result field formatting uses remapped fonts.
  auto numbered=rtf("{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}{\\*\\listtable{\\list\\listtemplateid123{\\listlevel\\levelnfc0\\levelstartat1{\\leveltext\\'02\\'00.;}{\\levelnumbers\\'01;}\\f0\\fi-360\\li720}\\listid900001}}{\\*\\listoverridetable{\\listoverride\\listid900001\\listoverridecount0\\ls1}}\\pard\\ls1\\ilvl0 Number\\par}");
  auto numberedAgain=composeTextRtf({numbered,numbered},u"\r\n");assert(numberedAgain);
  std::string listOut(numberedAgain->begin(),numberedAgain->end()-1);
  assert(listOut.find("\\listid1 ")!=listOut.npos&&listOut.find("\\listid2 ")!=listOut.npos&&listOut.find("\\ls2 \\ilvl0")!=listOut.npos);
  auto field=rtf("{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\froman Times New Roman;}}{\\field{\\*\\fldinst HYPERLINK \"https://example.invalid\"}{\\fldrslt\\f0 Link}}}");
  auto fields=composeTextRtf({aRtf,field},u" ");assert(fields);std::string fieldOut(fields->begin(),fields->end()-1);
  assert(fieldOut.find("HYPERLINK \"https://example.invalid\"")!=fieldOut.npos&&fieldOut.find("\\f1 Link")!=fieldOut.npos);
  auto embedded=rtf("{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}{\\object\\objemb{\\*\\objclass Package}{\\*\\objdata 0105000002000000}{\\result\\f0 Object}}}");
  auto objects=composeTextRtf({aRtf,embedded},u" ");assert(objects);std::string objectOut(objects->begin(),objects->end()-1);
  assert(objectOut.find("{\\*\\objdata 0105000002000000}")!=objectOut.npos);
  assert(!composeTextRtf({aRtf,rtf("{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}\\ls9 Missing list}")},u""));
  assert(!composeTextRtf({aRtf,rtf("{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fswiss Arial;}}{\\object\\objlink{\\*\\objclass Package}{\\*\\objdata 0105}{\\result X}}}")},u""));
  // Build valid CF_HTML with byte offsets (not character indices).
  std::string h="Version:1.0\r\nStartFragment:0000000000\r\nEndFragment:0000000000\r\n";
  auto start=h.size(),end=start+8;auto digits=[](std::size_t n){auto x=std::to_string(n);return std::string(10-x.size(),'0')+x;};
  h.replace(h.find("StartFragment:")+14,10,digits(start));h.replace(h.find("EndFragment:")+12,10,digits(end));h+="<b>A</b>";
  auto joined=composeHtml({rtf(h),rtf(h)},u"\r\n");
  assert(joined&&htmlFragment(*joined)==std::optional<std::string_view>("<b>A</b><br><b>A</b>"));
  assert(!composeHtml({rtf("Version:1.0\r\nStartFragment:9999999999\r\nEndFragment:9999999999\r\n")},u""));
  std::string urlHtml="Version:0.9\r\nStartFragment:0000000000\r\nEndFragment:0000000000\r\nSourceURL:https://example.invalid/a\r\n";
  auto hs=urlHtml.size();urlHtml.replace(urlHtml.find("StartFragment:")+14,10,digits(hs));urlHtml.replace(urlHtml.find("EndFragment:")+12,10,digits(hs+8));urlHtml+="<i>B</i>";
  auto withUrl=composeHtml({rtf(urlHtml),rtf(h)},u"\r\n");assert(withUrl);
  std::string metadata(withUrl->begin(),withUrl->end()-1);
  assert(metadata.rfind("Version:0.9\r\n",0)==0&&metadata.find("SourceURL:https://example.invalid/a\r\n")!=metadata.npos);
  assert(htmlFragment(*withUrl)==std::optional<std::string_view>("<i>B</i><br><b>A</b>"));
  assert(!composeHtml({rtf("Version:1.0\r\nStartFragment:0000000000\r\nEndFragment:0000000001\r\n")},u""));
  bool wrong=false;try{panel.reader("wrong");}catch(const std::invalid_argument&){wrong=true;}assert(wrong);
#ifdef _WIN32
  TrayFixture::run();
  // Validate the actual Windows argv parser without touching HKCU.
  {
   const std::wstring exe=L"C:\\Program Files\\Daste\\Daste.exe";
   const std::wstring profile=L"D:\\Test space\\\u4e34\u65f6";
   const auto cmd=app::nativeStartupCommand(exe,profile+L"\\",false);
   int argc=0;auto args=CommandLineToArgvW(cmd.c_str(),&argc);
   assert(args&&argc==3&&exe==args[0]&&std::wstring_view(args[1])==L"--profile-dir"&&profile==args[2]);
   LocalFree(args);
  }
  app::Win32NativeRuntime runtime(nativePath,ports,{{"win32:notepad.exe"},{},false});
  assert(!runtime.start(false,true)&&!runtime.start(true,false)&&runtime.stop());
  // A destroyed message-only HWND is not a functioning listener. Keep
  // this test on a private thread so a queued WM_QUIT cannot exit CTest.
  std::thread([]{
   win32::HostWindow host;unsigned wakes=0;
   auto onWake=[](void* count,UINT msg)noexcept{if(msg==WM_APP+51)++*static_cast<unsigned*>(count);};
   assert(host.start(onWake,&wakes));
   for(unsigned n=0;n<256;++n)assert(host.wake());
   assert(host.pump()&&wakes>0&&wakes<256);
   for(unsigned pass=0;pass<16&&wakes<256;++pass)assert(host.pump());
   assert(wakes==256);
   assert(PostMessageW(host.window(),WM_CLOSE,0,0));
   assert(!host.pump()&&!host.window()&&!host.wake()&&host.lostWithoutQuit());
   // The previous OLE reference must be released before another start.
   assert(!host.start(onWake,&wakes)&&host.stop()&&host.start(onWake,&wakes));
   PostQuitMessage(17);assert(!host.pump());
   MSG quit{};assert(PeekMessageW(&quit,nullptr,WM_QUIT,WM_QUIT,PM_REMOVE)&&quit.message==WM_QUIT&&quit.wParam==17);
   assert(host.stop()&&host.start(onWake,&wakes));
   assert(PostMessageW(host.window(),WM_CLOSE,0,0));
   assert(PostThreadMessageW(GetCurrentThreadId(),WM_QUIT,23,0));
   assert(!host.pump()&&!host.window()&&!host.lostWithoutQuit());
   assert(PeekMessageW(&quit,nullptr,WM_QUIT,WM_QUIT,PM_REMOVE)&&quit.message==WM_QUIT&&quit.wParam==23);
   assert(host.stop()&&host.stop());
  }).join();
  // Only the disposable CI desktop registers a listener. Capture is
  // paused throughout; no clipboard content is requested or changed.
  wchar_t ci[16]{};
  if(GetEnvironmentVariableW(L"GITHUB_ACTIONS",ci,16)==4&&wcscmp(ci,L"true")==0){
   std::atomic_bool enabled{false};
   sync::CaptureMailbox mailbox;sync::MailboxCaptureCommitPort commit(mailbox);
   sync::CapturePolicy policy{{"win32:daste-fixture.exe"},{},false};
   const auto lease=mailbox.begin(nativePath,std::make_shared<std::atomic_bool>(false),policy);
   const auto epoch=commit.observation();assert(lease&&epoch);
   app::Win32NativeRuntime worker(nativePath,ports,policy,nullptr,nullptr,&commit,false,&enabled);
   assert(worker.start(true,true));
   auto loseListener=[&]{
    HWND hwnd=nullptr;DWORD pid=0;
    while((hwnd=FindWindowExW(HWND_MESSAGE,hwnd,L"Daste.NativeHost.Message.1",nullptr))!=nullptr){
     const auto thread=GetWindowThreadProcessId(hwnd,&pid);
     if(thread&&thread!=GetCurrentThreadId()&&pid==GetCurrentProcessId())break;
    }
    assert(hwnd&&PostMessageW(hwnd,WM_CLOSE,0,0));
    const auto deadline=GetTickCount64()+5000;
    while(worker.running()&&GetTickCount64()<deadline)Sleep(5);
    assert(!worker.running()&&!enabled.load());
   };
   for(int id:{41,42})assert(commit.committed({sync::LocalCommitKind::newLocal,epoch,nativePath,id,1,{"win32:daste-fixture.exe"}},p));
   loseListener();
   assert(!worker.recoverLostListener(false)); // exclusivity is mandatory
   assert(worker.recoverLostListener(true)&&worker.running()&&!enabled.load());
   assert(commit.observation()==epoch);
   for(int id:{41,42}){auto item=mailbox.take(lease);assert(item&&item->id==id&&item->payload==p);}
   assert(!mailbox.take(lease));
   loseListener();
   assert(!worker.recoverLostListener(true)&&worker.stop()); // one attempt per session
   assert(!worker.recoverLostListener(true));
  }
  app::Win32NativePlatform nativePlatform(nativePath,std::u16string(nativePath.begin(),nativePath.end()));
  auto nativePorts=nativePlatform.ports();assert(nativePorts.settings.setInteger(u"DasteLanguage",1)&&nativePorts.engine.clipCount()==2);
  assert(nativePorts.engine.panelBehavior(PanelBehavior::confirmDelete));
  assert(nativePorts.engine.setPanelBehavior(PanelBehavior::confirmDelete,false));
  app::Win32NativePlatform reopenedPlatform(nativePath,std::u16string(nativePath.begin(),nativePath.end()));
  assert(!reopenedPlatform.ports().engine.panelBehavior(PanelBehavior::confirmDelete));
  // Exercise the actual session-local lease without installing a listener.
  { win32::NativeHostLease firstLease;
    assert(firstLease&&win32::nativeHostPresent());
    win32::NativeHostLease secondLease;assert(!secondLease);
  }
  assert(!win32::nativeHostPresent());
  app::NativeStartupSelection persistent(nativePorts.settings);BackendTrialGates reviewGates{true,true,true,true,true,true,false};
  assert(persistent.selectReview(u"fixture-source:fixture-archive:policy",BackendTrialPhase::prepared,reviewGates,true));
  app::NativeStartupSelection restored(reopenedPlatform.ports().settings);
  assert(restored.decideReview(u"fixture-source:fixture-archive:policy",BackendTrialPhase::prepared,reviewGates)==app::NativeStartupDecision::review);
  assert(restored.decideReview(u"fixture-source:fixture-archive:other",BackendTrialPhase::prepared,reviewGates)==app::NativeStartupDecision::denied);
  assert(restored.clearReview());
  // All five native buffer slots now expose copy, paste and cut. Check
  // every logical action, plus the out-of-range boundary, not just slot 1.
  for(unsigned slot=0;slot<15;++slot)assert(nativePorts.shortcuts.binding({ShortcutGroup::buffer,slot}).available);
  assert(!nativePorts.shortcuts.binding({ShortcutGroup::buffer,15}).available);
  assert(nativePorts.shortcuts.binding({ShortcutGroup::save,1}).available);
  for(unsigned slot=0;slot<10;++slot)assert(nativePorts.shortcuts.binding({ShortcutGroup::positionPlain,slot}).available);
  assert(!nativePorts.shortcuts.binding({ShortcutGroup::positionPlain,10}).available);
  assert(nativePorts.shortcuts.diagnostics(false).size()==41);
  // Validate persisted chord mapping and dispatch for all fifteen actions
  // on a disposable host, without installing any clipboard listener.
  {
   win32::HostWindow host;
   assert(host.start([](void*,UINT)noexcept{},nullptr,false));
   win32::NativeShortcutRegistry registry(nativePorts.settings,nativePath);
   assert(registry.start(host.window()));
   for(unsigned slot=0;slot<15;++slot){
    const auto chord=MAKEWORD(VK_F1+slot,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT);
    const ShortcutSlot action{ShortcutGroup::buffer,slot};
    assert(registry.change(action,chord).status==ShortcutEditStatus::applied);
    auto binding=registry.binding(action);assert(binding.available&&binding.code==chord&&binding.report.bound());
    const auto actual=registry.command(0x5b10+15+slot);assert(actual&&actual->group==action.group&&actual->index==action.index);
    const auto key=u"DasteNativeBuffer"+std::u16string(1,static_cast<char16_t>(u'1'+slot/3))+(slot%3==0?u"Store":slot%3==1?u"Paste":u"Cut");
    assert(nativePorts.settings.integer(key,0)==chord);
   }
   assert(!registry.command(0x5b10+41));
   assert(registry.change({ShortcutGroup::save,1},MAKEWORD(VK_F16,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT)).status==ShortcutEditStatus::applied);
   auto saveAndCopyCmd=registry.command(0x5b10+30);assert(saveAndCopyCmd&&saveAndCopyCmd->group==ShortcutGroup::save&&saveAndCopyCmd->index==1);
   assert(registry.change({ShortcutGroup::save,1},0).status==ShortcutEditStatus::applied);
   assert(registry.change({ShortcutGroup::positionPlain,0},MAKEWORD(VK_F17,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT)).status==ShortcutEditStatus::applied);
   auto plainPosCmd=registry.command(0x5b10+31);assert(plainPosCmd&&plainPosCmd->group==ShortcutGroup::positionPlain&&plainPosCmd->index==0);
   assert(registry.change({ShortcutGroup::positionPlain,0},0).status==ShortcutEditStatus::applied);
   auto clipKey=MAKEWORD(VK_F20,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT);
   assert(registry.changeHistory(saved.id,HistoryShortcutAction::pasteOrOpen,clipKey).status==ShortcutEditStatus::applied);
   assert(registry.historyBinding(saved.id,HistoryShortcutAction::pasteOrOpen).report.bound());
   assert(registry.changeHistory(second.id,HistoryShortcutAction::pasteOrOpen,clipKey).status==ShortcutEditStatus::conflict);
   assert(registry.changeHistory(second.id,HistoryShortcutAction::pasteOrOpen,MAKEWORD(VK_F1,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT)).status==ShortcutEditStatus::conflict);
   auto direct=registry.historyCommand(0x6000,MAKELPARAM(MOD_CONTROL|MOD_ALT|MOD_SHIFT,VK_F20));assert(direct&&direct->id==saved.id&&!direct->group);
   assert(!registry.historyCommand(0x6000,MAKELPARAM(MOD_CONTROL,VK_F20)));
   const auto localKey=MAKEWORD(VK_F21,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT);
   assert(registry.changeHistory(second.id,HistoryShortcutAction::pasteOrOpen,localKey,false).status==ShortcutEditStatus::applied);
   auto local=registry.panelHistoryCommand(localKey);assert(local&&local->id==second.id&&!local->global);
   assert(!registry.panelHistoryCommand(clipKey)&&!registry.historyBinding(second.id,HistoryShortcutAction::pasteOrOpen).global);
   assert(!registry.historyCommand(0x6001,MAKELPARAM(MOD_CONTROL|MOD_ALT|MOD_SHIFT,VK_F21)));
   assert(registry.stop());
   assert(registry.start(host.window()));
   for(unsigned slot=0;slot<15;++slot){
    const auto chord=MAKEWORD(VK_F1+slot,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT);
    const ShortcutSlot action{ShortcutGroup::buffer,slot};auto binding=registry.binding(action);
    assert(binding.code==chord&&binding.report.bound());
    assert(registry.change(action,0).status==ShortcutEditStatus::applied);
   }
   assert(registry.historyBinding(saved.id,HistoryShortcutAction::pasteOrOpen).code==clipKey&&registry.historyBinding(saved.id,HistoryShortcutAction::pasteOrOpen).report.bound());
   assert(registry.changeHistory(saved.id,HistoryShortcutAction::pasteOrOpen,0).status==ShortcutEditStatus::applied);
   assert(!registry.historyCommand(0x6001,MAKELPARAM(MOD_CONTROL|MOD_ALT|MOD_SHIFT,VK_F20)));
   assert(registry.panelHistoryCommand(localKey)&&!registry.historyBinding(second.id,HistoryShortcutAction::pasteOrOpen).global);
   assert(registry.changeHistory(second.id,HistoryShortcutAction::pasteOrOpen,0,false).status==ShortcutEditStatus::applied);
   assert(!registry.panelHistoryCommand(localKey));
   assert(registry.stop()&&host.stop());
  }
  assert(nativePorts.shortcuts.binding({ShortcutGroup::position,9}).available&&nativePorts.shortcuts.binding({ShortcutGroup::textOnly,0}).available&&nativePorts.shortcuts.binding({ShortcutGroup::save,0}).available&&nativePorts.shortcuts.binding({ShortcutGroup::save,1}).available&&!nativePorts.shortcuts.binding({ShortcutGroup::save,2}).available);
  assert(nativePorts.engine.historyPosition(0)==second.id&&nativePorts.engine.historyPosition(1)==saved.id);
  auto backupPath=nativePath+".backup";std::filesystem::remove(backupPath);{std::ofstream empty(backupPath,std::ios::binary);}assert(nativePorts.engine.backupNativeHistory(backupPath));assert(!nativePorts.engine.backupNativeHistory(backupPath));{NativeHistoryStore backup(backupPath,false,true);assert(backup.count()==2&&backup.readPayload(saved.id).payload==p);}std::filesystem::remove(backupPath);
  assert(nativePorts.shortcuts.change({},42).status==ShortcutEditStatus::unavailable);
  assert(!nativePlatform.shell().start(false,nullptr,nullptr,nullptr)&&nativePlatform.shell().stop());
#endif
  auto savePicture=[&](unsigned width,unsigned height,unsigned char blue){
   std::vector<std::uint8_t> dib(40+4*width*height);
   dib[0]=40;dib[4]=static_cast<unsigned char>(width);dib[8]=static_cast<unsigned char>(height);dib[12]=1;dib[14]=32;
   for(unsigned j=0;j<width*height;++j)dib[40+4*j]=static_cast<unsigned char>(blue+j);
   ClipboardPayload data;
   assert(data.add(ClipboardFormatId::dib,std::move(dib))==ClipboardPayloadStatus::ok);
   auto row=capture.saveLocal({data,"win32:paint.exe",3000u+blue});
   assert(row.status==LocalSaveStatus::inserted);return row.id;
  };
  auto left=savePicture(1,2,10),right=savePicture(2,1,20);
  auto& api=native.backend();
  assert(api.capabilities().imageComposition&&!a.backend().capabilities().imageComposition);
  auto result=api.composeImages({left,right},true);
  assert(api.stageImage(result));
  auto& pixels=result.find(ClipboardFormatId::dib)->bytes;
  assert(pixels.size()==64&&pixels[4]==3&&pixels[8]==2);
  assert(pixels[40]==10&&pixels[44]==255&&pixels[48]==255&&pixels[52]==11&&pixels[56]==20&&pixels[60]==21);
  auto stacked=api.composeImages({right,left},false);
  auto& rows=stacked.find(ClipboardFormatId::dib)->bytes;
  assert(rows[4]==2&&rows[8]==3&&rows[40]==10&&rows[44]==255&&rows[48]==11&&rows[56]==20&&rows[60]==21);
  assert(api.composeImages({left,left},true).empty()&&api.composeImages({left,saved.id},true).empty());
  assert(!api.stageImage(p));
  ImageComposition oversized(true);
  assert(oversized.append({1,8192,std::vector<std::uint8_t>(8192*4)}));
  assert(!oversized.append({8192,1,std::vector<std::uint8_t>(8192*4)}));
  assert(oversized.finish().empty());
 }
 std::filesystem::remove(nativePath);
}
