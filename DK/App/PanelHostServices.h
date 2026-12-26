#pragma once
#include <windows.h>
#include <cwchar>
#include <stdexcept>
#include "../Services/PanelBackendAccess.h"
#include "../Services/NativeMcpSession.h"
namespace dk { namespace win32 { class WindowsIPhoneClipboard; class WindowsAndroidClipboard; } }
namespace dk::panel {
// Host owns the backend and the native shell capabilities. The
// owner thread binds once, drains all panel work, then unbinds.
class IPanelHostServices{
public:
 virtual ~IPanelHostServices()=default;
 virtual IApplicationBackend& backend()noexcept=0;
 virtual bool allowsPersistentNativeSync()const noexcept{return false;}
 virtual app::IMcpSession* mcpSession()const noexcept{return nullptr;}
 virtual win32::WindowsIPhoneClipboard* iphoneSync()const noexcept{return nullptr;}
 virtual bool iphoneSyncEnabled()const noexcept{return false;}
 virtual bool setIPhoneSyncEnabled(bool)noexcept{return false;}
 virtual bool iphoneIncludePrivacy()const noexcept{return true;}
 virtual void setIPhoneIncludePrivacy(bool)noexcept{}
 virtual void applyIPhoneSyncSettings()noexcept{}
 virtual win32::WindowsAndroidClipboard* androidSync()const noexcept{return nullptr;}
 virtual bool androidSyncEnabled()const noexcept{return false;}
 virtual bool setAndroidSyncEnabled(bool)noexcept{return false;}
 virtual bool androidIncludePrivacy()const noexcept{return true;}
 virtual void setAndroidIncludePrivacy(bool)noexcept{}
 virtual void applyAndroidSyncSettings()noexcept{}
 virtual bool localCaptureSettings(HWND)noexcept{return false;}
 virtual bool resetLocalCaptureFilters(HWND)noexcept{return false;}
 virtual std::wstring localCaptureSummary()noexcept{return {};}
 virtual bool openLocalImport(HWND)noexcept{return false;}
 virtual bool manageLocalHistory(HWND)noexcept{return false;}
 virtual bool copySelectionToGroup(HWND,std::int64_t)noexcept{return false;}
 virtual bool setTrayIconVisible(bool)noexcept{return false;}
 virtual bool trayIconVisible()const noexcept{return true;}
 virtual void notifySyncClipReceived(std::int64_t)noexcept{}
 virtual void notifySyncStatus(const wchar_t*,const wchar_t*)noexcept{}
 virtual void resolvePasteTarget(HWND&,HWND&,DWORD)noexcept=0;
 virtual void notifyHistoryDeleted(std::int64_t)noexcept=0;
 virtual bool darkSystem()noexcept=0;
 virtual HICON windowIcon()noexcept=0; // shared, not destroyed
 virtual HICON ownedBrandIcon()noexcept=0; // caller destroys
 virtual void discardException()noexcept=0;
 virtual void stopHotkeys()noexcept=0;
 virtual bool hotkeyBound()noexcept=0;
 virtual bool hotkeyRegistered()noexcept=0;
 virtual DWORD hotkeyError()noexcept=0;
};
inline IPanelHostServices* boundHost=nullptr;
inline bool bindHost(IPanelHostServices& host)noexcept{if(boundHost&&boundHost!=&host)return false;boundHost=&host;return true;}
inline bool unbindHost(IPanelHostServices& host)noexcept{if(boundHost!=&host)return false;boundHost=nullptr;return true;}
inline IPanelHostServices& services(){if(!boundHost)throw std::logic_error("panel host not bound");return *boundHost;}
inline IApplicationBackend& backend(){return services().backend();}
inline PanelBackendAccess panelBackend(){return PanelBackendAccess(backend());}
inline std::wstring nativeText(std::u16string_view text){return {text.begin(),text.end()};}
inline IEngineCompatibility& engineCompatibility(){return backend().engineCompatibility();}
inline void resolvePasteTarget(HWND& root,HWND& child,DWORD pid){services().resolvePasteTarget(root,child,pid);}
inline void notifyHistoryDeleted(std::int64_t id){services().notifyHistoryDeleted(id);}
inline void discardPanelException()noexcept{if(boundHost)boundHost->discardException();}
inline bool hideOnActivation(){return backend().settings().integer(u"DasteNativeHideOnActivation",1)!=0;}
inline bool setHideOnActivation(bool value){return backend().settings().setInteger(u"DasteNativeHideOnActivation",value?1:0);}
struct PanelProfile{
 static std::u16string key(const wchar_t* value){return {value,value+wcslen(value)};}
 static long GetProfileLong(const wchar_t* name,long fallback){return backend().settings().integer(key(name),static_cast<std::int32_t>(fallback));}
 static void SetProfileLong(const wchar_t* name,long value){backend().settings().setInteger(key(name),static_cast<std::int32_t>(value));}
 // Material settings keep one value per appearance. Light uses the original
 // key, so older profiles and fixtures keep working; dark uses name+"Dark"
 // and falls back to the original key until it has its own value.
 static std::u16string darkKey(const wchar_t* name){return key(name)+u"Dark";}
 static long GetThemedLong(const wchar_t* name,bool dark,long fallback){
  const long base=GetProfileLong(name,fallback);
  return dark?backend().settings().integer(darkKey(name),static_cast<std::int32_t>(base)):base;
 }
 static void SetThemedLong(const wchar_t* name,bool dark,long value,long fallback){
  auto& settings=backend().settings();
  if(dark){settings.setInteger(darkKey(name),static_cast<std::int32_t>(value));return;}
  // Changing light must not move dark while dark still inherits the old key.
  constexpr std::int32_t missing=INT32_MIN;
  if(settings.integer(darkKey(name),missing)==missing)settings.setInteger(darkKey(name),settings.integer(key(name),static_cast<std::int32_t>(fallback)));
  settings.setInteger(key(name),static_cast<std::int32_t>(value));
 }
 static void SetBothThemesLong(const wchar_t* name,long value){
  backend().settings().setInteger(key(name),static_cast<std::int32_t>(value));
  backend().settings().setInteger(darkKey(name),static_cast<std::int32_t>(value));
 }
 static std::wstring GetProfileString(const wchar_t* name,const wchar_t* fallback){return nativeText(backend().settings().text(key(name),key(fallback)));}
 static bool SetProfileString(const wchar_t* name,const std::wstring& value){return backend().settings().setText(key(name),std::u16string(value.begin(),value.end()));}
 static std::wstring GetDBPath(){return nativeText(backend().historyLocation().activeLocation());}
};
inline std::unique_ptr<IClipboardLoadPort> clipboardLoader(const std::wstring& script){return panelBackend().loader(std::u16string(script.begin(),script.end()));}
inline std::optional<HistoryEditRequest> prepareHistoryEdit(std::int64_t source,const std::wstring& value,const std::string& rtf,const PreviewSnapshot& revision){
 return backend().prepareHistoryEdit(source,std::u16string(value.begin(),value.end()),rtf,revision);
}
}
