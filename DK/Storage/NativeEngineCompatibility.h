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
 std::vector<std::u16string> captureFormats()override{
  auto text=settings_.text(u"DasteNativeCaptureFormats",u"CF_UNICODETEXT\nCF_TEXT\nRich Text Format\nHTML Format\nPNG\nCF_DIB\nCF_DIBV5\nCF_HDROP\n");std::vector<std::u16string> list;
  std::u16string_view rest=text;while(!rest.empty()){auto n=rest.find(u'\n');auto value=rest.substr(0,n);if(!value.empty())list.emplace_back(value);if(n==rest.npos)break;rest.remove_prefix(n+1);}return list;
 }
 void replaceCaptureFormats(const std::vector<std::u16string>& requested)override{
  if(requested.empty()||requested.size()>512)throw std::invalid_argument("native format list");
  std::u16string value;for(const auto& name:requested){if(name.empty()||name.size()>255||name.find_first_of(u"\r\n")!=name.npos||name.find(u'\0')!=name.npos)throw std::invalid_argument("format name");value+=name;value+=u'\n';}
  if(!settings_.setText(u"DasteNativeCaptureFormats",value)||!settings_.setInteger(u"DasteNativeCaptureAllFormats",0))throw std::runtime_error("format settings");
 }
 void reloadCaptureFormats()override{}
 std::int64_t clipCount()override{S store(path_,false);return S::scalar(store.db_.get(),"SELECT count(*) FROM clips WHERE is_group=0");}
 std::int64_t legacyReceivedCount()override{return 0;}
 std::int64_t legacySentCount()override{return 0;}
 void stopLegacyNetwork()override{}
 bool protectedBoard(std::int64_t id)override{return id<=0;}
 void pasteDispatched(const std::vector<std::int64_t>& ids)override{try{S store(path_,false);store.recordPaste(ids);}catch(...){}}
 std::size_t cleanupNativeHistory()override{S store(path_,false);return store.cleanupHistory(static_cast<std::int64_t>(std::time(nullptr))*1000);}
};
}
