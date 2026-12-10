#pragma once
// Composition root for the existing Windows app. Native code and types
// stay behind the provider. No replacement of the MFC message loop yet.
#include "../Services/ApplicationBackend.h"
#include "../Adapters/DittoSettingsStore.h"
#include "../Adapters/DittoHistoryRepository.h"
#include "../Adapters/DittoClipboardLoadPort.h"
#include "../Adapters/DittoShortcutRegistry.h"
#include "../Adapters/DittoEngineCompatibility.h"
#include "../Adapters/Win32StartupPort.h"
#include "../Services/BackendOwner.h"
#include "../Services/PanelBackendAccess.h"
namespace dk::app {
class DittoReadSession final:public IHistoryReadSession{
 std::string scope_;
 ThumbnailSourceCache cache_;
public:
 explicit DittoReadSession(std::string scope):scope_(std::move(scope)){}
 std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board,bool favorites,const std::atomic_bool& cancel)override{
  return DittoHistoryRepository(scope_,&cancel,&cache_).queryLayers(text,before,limit,kind,board,favorites);
 }
 ClipDetail detail(std::int64_t id,const std::atomic_bool& cancel)override{
  return DittoHistoryRepository(scope_,&cancel,&cache_).detail(id);
 }
 HistoryReadStats stats()const noexcept override{return {cache_.hits(),cache_.misses(),cache_.bytes()};}
};
class DittoCaptureControl final:public ICaptureControl{
public:
 bool requested()override{return theApp.GetConnectCV()!=FALSE;}
 bool connected()override{return theApp.IsClipboardViewerConnected()!=FALSE;}
 void setRequested(bool enabled)override{theApp.SetConnectCV(enabled);}
};
class DittoBackend final:public IApplicationBackend{
 ditto::SettingsStore settings_;
 ditto::HistoryLocation location_;
 ditto::ShortcutRegistry shortcuts_;
 win32::StartupPort startup_;
 DittoCaptureControl capture_;
 ditto::EngineCompatibility engine_;
public:
 ISettingsStore& settings()noexcept override{return settings_;}
 IHistoryLocation& historyLocation()noexcept override{return location_;}
 IShortcutRegistry& shortcuts()noexcept override{return shortcuts_;}
 IStartupPort& startup()noexcept override{return startup_;}
 ICaptureControl& captureControl()noexcept override{return capture_;}
 IEngineCompatibility& engineCompatibility()noexcept override{return engine_;}
 std::unique_ptr<IHistoryViewRepository> openHistory(std::string scope)override{
  return std::make_unique<DittoHistoryRepository>(std::move(scope));
 }
 std::shared_ptr<IHistoryReadSession> openReadSession(std::string scope)override{
  return std::make_shared<DittoReadSession>(std::move(scope));
 }
 std::unique_ptr<IClipboardLoadPort> clipboardLoader(std::u16string_view script)override{
  return std::make_unique<ditto::ClipboardLoadPort>(CString(ditto::nativeSettingText(script).c_str()));
 }
 std::optional<HistoryEditRequest> prepareHistoryEdit(std::int64_t source,std::u16string_view text,const std::string& rtf,const PreviewSnapshot& revision)override{
  const auto value=ditto::nativeSettingText(text);
  CClip clip;
  if(!clip.AddFormat(CF_UNICODETEXT,const_cast<wchar_t*>(value.c_str()),UINT((value.size()+1)*sizeof(wchar_t)),true))return {};
  if(!rtf.empty()&&!clip.AddFormat(theApp.m_RTFFormat,const_cast<char*>(rtf.c_str()),UINT(rtf.size()+1),false))return {};
  HistoryEditRequest request;request.source=source;request.revision=revision;
  request.description.assign(clip.m_Desc.GetString(),clip.m_Desc.GetString()+clip.m_Desc.GetLength());
  request.text.assign(text.begin(),text.end());request.rtf=rtf;request.crc=int(clip.GenerateCRC());
  return request;
 }
};
// Select exactly one provider for this host. Future native or Rust-backed
// providers implement IApplicationBackend; UI workers don't own vendor objects.
inline IApplicationBackend& backend(){static BackendOwner owner(std::make_unique<DittoBackend>());return owner.backend();}
inline PanelBackendAccess& panelBackend(){static PanelBackendAccess access(backend());return access;}
inline std::wstring nativeText(std::u16string_view text){return {text.begin(),text.end()};}
inline IEngineCompatibility& engineCompatibility(){return backend().engineCompatibility();}
inline void resolvePasteTarget(HWND& root,HWND& child,DWORD pid){ditto::resolvePasteTarget(root,child,pid);}
inline void notifyHistoryDeleted(std::int64_t id){theApp.OnDeleteID(static_cast<long>(id));}
inline void requestLegacyEdit(HWND owner,std::int64_t id){PostMessageW(owner,WM_EDIT_CLIP,static_cast<WPARAM>(id),0);}
// Transitional MFC string bridge; keep profile keys and defaults unchanged.
struct Profile{
 static long GetProfileLong(const wchar_t* key,long fallback){
  return backend().settings().integer(ditto::settingText(CString(key)),static_cast<std::int32_t>(fallback));
 }
 static void SetProfileLong(const wchar_t* key,long value){
  backend().settings().setInteger(ditto::settingText(CString(key)),static_cast<std::int32_t>(value));
 }
 static CString GetProfileString(const wchar_t* key,const wchar_t* fallback){
  auto value=backend().settings().text(ditto::settingText(CString(key)),ditto::settingText(CString(fallback)));
  return CString(ditto::nativeSettingText(value).c_str());
 }
 static bool SetProfileString(const wchar_t* key,const CString& value){
  return backend().settings().setText(ditto::settingText(CString(key)),ditto::settingText(value));
 }
 static CString GetDBPath(){return CString(ditto::nativeSettingText(backend().historyLocation().activeLocation()).c_str());}
};
inline std::unique_ptr<IClipboardLoadPort> clipboardLoader(const CString& script=CString()){
 return panelBackend().loader(ditto::settingText(script));
}
inline std::optional<HistoryEditRequest> prepareHistoryEdit(std::int64_t source,const std::wstring& value,const std::string& rtf,const PreviewSnapshot& revision){
 return backend().prepareHistoryEdit(source,std::u16string(value.begin(),value.end()),rtf,revision);
}
}

namespace dk::app {
// Windows UI text boundary; no MFC string in the panel.
struct PanelProfile{
 static long GetProfileLong(const wchar_t* key,long fallback){return backend().settings().integer(std::u16string(key,key+wcslen(key)),static_cast<std::int32_t>(fallback));}
 static void SetProfileLong(const wchar_t* key,long value){backend().settings().setInteger(std::u16string(key,key+wcslen(key)),static_cast<std::int32_t>(value));}
 static std::wstring GetProfileString(const wchar_t* key,const wchar_t* fallback){return nativeText(backend().settings().text(std::u16string(key,key+wcslen(key)),std::u16string(fallback,fallback+wcslen(fallback))));}
 static bool SetProfileString(const wchar_t* key,const std::wstring& value){return backend().settings().setText(std::u16string(key,key+wcslen(key)),std::u16string(value.begin(),value.end()));}
 static std::wstring GetDBPath(){return nativeText(backend().historyLocation().activeLocation());}
};
inline std::unique_ptr<IClipboardLoadPort> clipboardLoader(const std::wstring& script){return panelBackend().loader(std::u16string(script.begin(),script.end()));}
}
