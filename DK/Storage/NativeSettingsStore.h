#pragma once
#include "NativeHistoryStore.h"
#include "../Services/SettingsStore.h"
#include <optional>
namespace dk {
// Typed, independent durable settings. A fresh native profile has no
// inherited consent or credentials. A connection per operation permits UI
// and worker access without sharing an SQLite handle.
class NativeSettingsStore final:public ISettingsStore{
 std::string path_;
 using S=NativeHistoryStore;
 static bool valid(std::u16string_view key){return appSettingKey(key);}
public:
 explicit NativeSettingsStore(std::string path):path_(std::move(path)){
  S store(path_,false);S::exec(store.db_.get(),"CREATE TABLE IF NOT EXISTS native_settings(key TEXT PRIMARY KEY,kind INTEGER NOT NULL CHECK(kind IN(0,1)),number INTEGER,value TEXT)");
 }
 // Explicit import of user-selected legacy preferences. The source is a
 // list of raw INI entries, never an executable or registry hive.
 struct PreferencesReport{bool committed=false;unsigned imported=0,existing=0,rejected=0,shortcutConflicts=0;};
 PreferencesReport importLegacyPreferences(const std::vector<std::pair<std::u16string,std::u16string>>& values,bool includeShortcuts=false){
  if(values.empty()||values.size()>4096)return {};
  auto equal=[](std::u16string_view a,std::u16string_view b){
   if(a.size()!=b.size())return false;auto lower=[](char16_t c){return c>=u'A'&&c<=u'Z'?static_cast<char16_t>(c+32):c;};
   for(std::size_t i=0;i<a.size();++i)if(lower(a[i])!=lower(b[i]))return false;return true;
  };
  return importLegacyPreferencesFrom([&](std::u16string_view key)->std::optional<std::u16string>{
   for(const auto& [name,value]:values)if(equal(name,key))return value;return {};
  },includeShortcuts);
 }
 // Ask the source only for whitelisted names. In particular, a registry
 // reader never enumerates or reads unrelated credential/trust values.
 template<class Lookup> PreferencesReport importLegacyPreferencesFrom(Lookup lookup,bool includeShortcuts=false){
  struct NumberRule{const char16_t* old;const char16_t* key;int min,max;};
  // The legacy aliases below are verified against pinned Ditto Options.cpp.
  // Do not import consent, DB paths, credentials, autostart, scripts,
  // deletion policies, updater state or live global shortcut registrations.
  // Explicitly opted-in shortcut preferences are staged for the next launch.
  static constexpr NumberRule rules[]={
   {u"DasteLanguage",u"DasteLanguage",0,1},{u"DasteAppearance",u"DasteAppearance",0,2},
   {u"DasteAnimations",u"DasteAnimations",0,1},{u"DasteAnimationSpeed",u"DasteAnimationSpeed",25,400},{u"DasteAcrylic",u"DasteAcrylic",0,1},
   {u"DasteMaterialMode",u"DasteMaterialMode",1,8},{u"DasteAcrylicTint",u"DasteAcrylicTint",0,100},
   {u"DasteSystemAcrylicTint",u"DasteSystemAcrylicTint",0,100},{u"DasteSystemAcrylicLuminosity",u"DasteSystemAcrylicLuminosity",0,100},
   {u"DasteAccentColor",u"DasteAccentColor",0,5},{u"DasteHoverAccent",u"DasteHoverAccent",0,6},{u"DasteGlowPercent",u"DasteGlowPercent",0,200},{u"DastePanelWidth",u"DastePanelWidth",72,100},
   {u"DastePanelHeight",u"DastePanelHeight",0,1200},{u"DasteCardWidth",u"DasteCardWidth",184,268},
   {u"DastePanelDock",u"DastePanelDock",0,2},{u"DasteSideWidth",u"DasteSideWidth",320,480},{u"DasteCardDensity",u"DasteCardDensity",0,1},
   {u"DasteUiScale",u"DasteUiScale",80,125},{u"DastePinnedStack",u"DastePinnedStack",0,1},{u"DasteRenderDevice",u"DasteRenderDevice",0,1},
   {u"DasteNativeRestoreClipboardDelay",u"DasteNativeRestoreClipboardDelay",0,600000},
   {u"RestoreClipboardDelay",u"DasteNativeRestoreClipboardDelay",0,600000},
   {u"DasteNativeFirstPosition",u"DasteNativeFirstPosition",1,1000000},
   {u"FirstTenHotKeysStart",u"DasteNativeFirstPosition",1,1000000},
   {u"DasteNativeReverseMultiPaste",u"DasteNativeReverseMultiPaste",0,1},
   {u"MultiPasteReverse",u"DasteNativeReverseMultiPaste",0,1},
   {u"DasteNativeSaveMultiPaste",u"DasteNativeSaveMultiPaste",0,1},
   {u"SaveMultiPaste",u"DasteNativeSaveMultiPaste",0,1},
   {u"DasteNativePasteAfterSelection",u"DasteNativePasteAfterSelection",0,1},
   {u"SendPasteMessageAfterSelection",u"DasteNativePasteAfterSelection",0,1},
   {u"DasteNativeUpdateOrderOnPaste",u"DasteNativeUpdateOrderOnPaste",0,1},
   {u"UpdateTimeOnPaste",u"DasteNativeUpdateOrderOnPaste",0,1},
   {u"DasteNativeHideOnActivation",u"DasteNativeHideOnActivation",0,1},
   {u"HideDittoOnHotKeyIfAlreadyShown",u"DasteNativeHideOnActivation",0,1},
   {u"DasteNativeUpdateOrderOnCopy",u"DasteNativeUpdateOrderOnCopy",0,1},
   {u"UpdateClipOrderOnCtrlC",u"DasteNativeUpdateOrderOnCopy",0,1},
   {u"DasteNativeAllowDuplicates",u"DasteNativeAllowDuplicates",0,1},
   {u"AllowDuplicates",u"DasteNativeAllowDuplicates",0,1},
   {u"DasteNativePasteOnPosition",u"DasteNativePasteOnPosition",0,1},
   {u"SendPasteOnFirstTenHotKeys",u"DasteNativePasteOnPosition",0,1},
   {u"DasteNativeSendPasteKeyDelay",u"DasteNativeSendPasteKeyDelay",0,5000},
   {u"RealSendKeysDelay",u"DasteNativeSendPasteKeyDelay",0,5000},
   {u"DasteNativeWindowActivationDelay",u"DasteNativeWindowActivationDelay",0,5000},
   {u"SendKeysDelay",u"DasteNativeWindowActivationDelay",0,5000},
   {u"DasteNativeIgnoreRapidCopiesMs",u"DasteNativeIgnoreRapidCopiesMs",0,5000},
   {u"SaveClipDelay",u"DasteNativeIgnoreRapidCopiesMs",0,5000},
   {u"DasteNativeClipboardSaveDelayMs",u"DasteNativeClipboardSaveDelayMs",0,5000},
   {u"ProcessDrawClipboardDelay",u"DasteNativeClipboardSaveDelayMs",0,5000},
   {u"DasteNativeMoveClipsOnPosition",u"DasteNativeMoveClipsOnPosition",0,1},
   {u"MoveClipsOnGlobal10",u"DasteNativeMoveClipsOnPosition",0,1},
   {u"DasteNativePositionUseSelectedGroup",u"DasteNativePositionUseSelectedGroup",0,1},
   {u"UseUISelectedGroupForLastTenCopies",u"DasteNativePositionUseSelectedGroup",0,1},
   {u"DasteNativeDoubleShortcutTimeout",u"DasteNativeDoubleShortcutTimeout",50,5000},
   {u"DoubleKeyStrokeTimeout",u"DasteNativeDoubleShortcutTimeout",50,5000},
   {u"DasteNativeShowTrayIcon",u"DasteNativeShowTrayIcon",0,1},
   {u"ShowIconInSysTray",u"DasteNativeShowTrayIcon",0,1},
   {u"DasteNativeStartupTooltip",u"DasteNativeStartupTooltip",0,1},
   {u"ShowStartupMessage",u"DasteNativeStartupTooltip",0,1}
  };
  auto numeric=[](std::u16string_view value)->std::optional<int>{
   if(value.empty()||value.size()>10)return {};std::int64_t n=0;
   for(auto c:value){if(c<u'0'||c>u'9')return {};n=n*10+(c-u'0');if(n>INT32_MAX)return {};}return static_cast<int>(n);
  };

  try{
   S store(path_,false);auto* db=store.db_.get();S::Tx tx(db);PreferencesReport report;

   auto putNumber=[&](std::u16string_view key,int n){
    auto q=sqlite_write::prepare(db,"INSERT OR IGNORE INTO native_settings(key,kind,number,value) VALUES(?,0,?,NULL)");
    S::text16(q.get(),1,key);sqlite_write::integer(q.get(),2,n);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);
    if(sqlite3_changes(db))++report.imported;else ++report.existing;
   };
   for(const auto& rule:rules){
    const auto value=lookup(rule.old);if(!value)continue;
    // Prefer a native Daste name to a legacy alias even when both exist.
    if(std::u16string_view(rule.old)!=rule.key&&lookup(rule.key))continue;
    auto n=numeric(*value);
    if(!n||*n<rule.min||*n>rule.max||(std::u16string_view(rule.key)==u"DastePanelHeight"&&*n!=0&&*n<240)){++report.rejected;continue;}
    putNumber(rule.key,*n);
   }
   auto separator=lookup(u"DasteNativeMultiPasteSeparator");if(!separator)separator=lookup(u"MultiPasteSeparator");
   if(separator){
    if(separator->size()>2048||separator->find(u'\0')!=separator->npos)++report.rejected;
    else{auto q=sqlite_write::prepare(db,"INSERT OR IGNORE INTO native_settings(key,kind,number,value) VALUES('DasteNativeMultiPasteSeparator',1,NULL,?)");
     S::text16(q.get(),1,*separator);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);if(sqlite3_changes(db))++report.imported;else ++report.existing;}
   }
   if(includeShortcuts){
    // Pinned CP_Main.cpp constructs these exact legacy CHotKey names.
    // HOTKEYF_EXT is Win in both implementations, not the extended-key bit.
    auto number=[](unsigned n){auto v=std::to_string(n);return std::u16string(v.begin(),v.end());};
    std::vector<std::pair<std::u16string,std::u16string>> bindings{
     {u"DastePrimaryHotkey",u"DittoHotKey"},{u"DasteNativeActivation2",u"DittoHotKey2"},
     {u"DasteNativeActivation3",u"DittoHotKey3"},{u"DasteNativeTextOnly",u"TextOnlyPaste"},
     {u"DasteNativeSaveClipboard",u"SaveClipboard"},{u"DasteNativeCopyAndSaveClipboard",u"CopyAndSaveClipboard"}
    };
    // Activation1 has no separate legacy counterpart; reserve any native value.
    bindings.emplace_back(u"DasteNativeActivation1",u"");
    for(unsigned i=1;i<=10;++i){
     bindings.emplace_back(u"DasteNativePosition"+number(i),u"Position"+number(i));
     bindings.emplace_back(u"DasteNativePositionPlain"+number(i),u"");
    }
    for(unsigned i=0;i<5;++i)for(unsigned action=0;action<3;++action){
     bindings.emplace_back(u"DasteNativeBuffer"+number(i+1)+(action==0?u"Store":action==1?u"Paste":u"Cut"),
      std::u16string(action==0?u"CopyBufferCopyHotKey_":action==1?u"CopyBufferPasteHotKey_":u"CopyBufferCutHotKey_")+number(i));
    }
    std::set<int> used;std::set<std::u16string> occupied;
    for(const auto& [key,alias]:bindings){
     auto q=sqlite_write::prepare(db,"SELECT kind,number FROM native_settings WHERE key=?");S::text16(q.get(),1,key);
     const auto rc=sqlite3_step(q.get());if(rc==SQLITE_ROW){
      occupied.insert(key);const auto n=sqlite3_column_int64(q.get(),1);
      if(sqlite3_column_int(q.get(),0)==0&&n>0&&n<=65535)used.insert(static_cast<int>(n));
     }else sqlite_write::require(rc==SQLITE_DONE);
    }
    for(const auto& [key,alias]:bindings){
     auto value=lookup(key);if(!value&&!alias.empty())value=lookup(alias);if(!value)continue;
     if(occupied.count(key)){++report.existing;continue;}
     auto n=numeric(*value);
     // 0 is explicitly disabled. Reject unknown flags and zero virtual keys.
     if(!n||*n>65535||(*n&&(!(*n&255)||((*n>>8)&~15)))){++report.rejected;continue;}
     if(*n&&!used.insert(*n).second){++report.shortcutConflicts;continue;}
     putNumber(key,*n);
    }
   }
   tx.commit();report.committed=true;return report;
  }catch(...){return {};}
 }
 std::int32_t integer(std::u16string_view key,std::int32_t fallback)override{
  if(!valid(key))return fallback;
  try{S store(path_,false);auto q=sqlite_write::prepare(store.db_.get(),"SELECT number FROM native_settings WHERE key=? AND kind=0");S::text16(q.get(),1,key);if(sqlite3_step(q.get())!=SQLITE_ROW)return fallback;const auto n=sqlite3_column_int64(q.get(),0);return n>=INT32_MIN&&n<=INT32_MAX?static_cast<std::int32_t>(n):fallback;}catch(...){return fallback;}
 }
 bool setInteger(std::u16string_view key,std::int32_t value)override{
  if(!valid(key))return false;
  try{S store(path_,false);auto* db=store.db_.get();S::Tx tx(db);auto q=sqlite_write::prepare(db,"INSERT INTO native_settings VALUES(?,0,?,NULL) ON CONFLICT(key) DO UPDATE SET kind=0,number=excluded.number,value=NULL");S::text16(q.get(),1,key);sqlite_write::integer(q.get(),2,value);sqlite_write::changed(db,q.get(),1);q.reset();tx.commit();return true;}catch(...){return false;}
 }
 std::u16string text(std::u16string_view key,std::u16string_view fallback)override{
  if(!valid(key))return std::u16string(fallback);
  try{S store(path_,false);auto q=sqlite_write::prepare(store.db_.get(),"SELECT value FROM native_settings WHERE key=? AND kind=1");S::text16(q.get(),1,key);if(sqlite3_step(q.get())!=SQLITE_ROW)return std::u16string(fallback);auto* p=static_cast<const char16_t*>(sqlite3_column_text16(q.get(),0));const int n=sqlite3_column_bytes16(q.get(),0);if(!p||n<0||n>131072||n%2)return std::u16string(fallback);return {p,static_cast<std::size_t>(n/2)};}catch(...){return std::u16string(fallback);}
 }
 bool setText(std::u16string_view key,std::u16string_view value)override{
  if(!valid(key)||value.size()>65536||value.find(u'\0')!=value.npos)return false;
  try{S store(path_,false);auto* db=store.db_.get();S::Tx tx(db);auto q=sqlite_write::prepare(db,"INSERT INTO native_settings VALUES(?,1,NULL,?) ON CONFLICT(key) DO UPDATE SET kind=1,number=NULL,value=excluded.value");S::text16(q.get(),1,key);S::text16(q.get(),2,value);sqlite_write::changed(db,q.get(),1);q.reset();tx.commit();return true;}catch(...){return false;}
 }
};
class NativeHistoryLocation final:public IHistoryLocation{
 std::u16string path_;
public:
 explicit NativeHistoryLocation(std::u16string path):path_(std::move(path)){}
 std::u16string activeLocation()override{return path_;}
};
}
