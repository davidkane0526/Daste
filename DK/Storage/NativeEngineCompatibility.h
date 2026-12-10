#pragma once
#include "NativeSettingsStore.h"
#include "../Services/EngineCompatibility.h"
namespace dk {
// Only real native capabilities; legacy counters/network are absent, and
// unsupported format preferences are rejected rather than silently ignored.
class NativeEngineCompatibility final:public IEngineCompatibility{
 std::string path_;ISettingsStore& settings_;
 using S=NativeHistoryStore;
public:
 NativeEngineCompatibility(std::string path,ISettingsStore& settings):path_(std::move(path)),settings_(settings){}
 bool panelBehavior(PanelBehavior b)override{return settings_.integer(b==PanelBehavior::confirmDelete?u"DasteNativeConfirmDelete":u"DasteNativePasteAfterSelection",1)!=0;}
 bool setPanelBehavior(PanelBehavior b,bool enabled)override{return settings_.setInteger(b==PanelBehavior::confirmDelete?u"DasteNativeConfirmDelete":u"DasteNativePasteAfterSelection",enabled?1:0);}
 bool historyContains(std::int64_t id)override{
  try{S store(path_,false);auto q=sqlite_write::prepare(store.db_.get(),"SELECT 1 FROM clips WHERE id=?");sqlite_write::integer(q.get(),1,id);return sqlite3_step(q.get())==SQLITE_ROW;}catch(...){return false;}
 }
 void previewCreated(std::int64_t,std::int32_t)override{}
 void setLanguage(bool chinese)override{if(!settings_.setInteger(u"DasteLanguage",chinese?1:0))throw std::runtime_error("settings write");}
 std::vector<std::u16string> captureFormats()override{return {u"CF_UNICODETEXT",u"CF_TEXT",u"Rich Text Format",u"HTML Format",u"PNG",u"CF_DIB",u"CF_DIBV5",u"CF_HDROP"};}
 void replaceCaptureFormats(const std::vector<std::u16string>& requested)override{if(requested!=captureFormats())throw std::invalid_argument("native format filtering not supported");}
 void reloadCaptureFormats()override{}
 std::int64_t clipCount()override{S store(path_,false);return S::scalar(store.db_.get(),"SELECT count(*) FROM clips WHERE is_group=0");}
 std::int64_t legacyReceivedCount()override{return 0;}
 std::int64_t legacySentCount()override{return 0;}
 void stopLegacyNetwork()override{}
 bool protectedBoard(std::int64_t id)override{return id<=0;}
};
}
