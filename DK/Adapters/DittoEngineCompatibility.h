#pragma once
#include "../Services/EngineCompatibility.h"
#include "DittoOperations.h"
#include "DittoSettingsStore.h"
#include <mmsystem.h>
namespace dk::ditto {
class EngineCompatibility final:public IEngineCompatibility{
public:
 bool panelBehavior(PanelBehavior b)override{return b==PanelBehavior::confirmDelete?CGetSetOptions::GetPromptWhenDeletingClips()!=FALSE:CGetSetOptions::GetSendPasteAfterSelection()!=FALSE;}
 bool setPanelBehavior(PanelBehavior b,bool enabled)override{if(b==PanelBehavior::confirmDelete)CGetSetOptions::SetPromptWhenDeletingClips(enabled);else CGetSetOptions::SetSendPasteAfterSelection(enabled);return panelBehavior(b)==enabled;}
 bool historyContains(std::int64_t id)override{return exists(id);}
 void previewCreated(std::int64_t id,std::int32_t crc)override{
  CClip::m_LastAddedCRC=static_cast<DWORD>(crc);CClip::m_lastAddedID=static_cast<int>(id);
  if(!CGetSetOptions::m_csPlaySoundOnCopy.IsEmpty())PlaySound(CGetSetOptions::m_csPlaySoundOnCopy,NULL,SND_FILENAME|SND_ASYNC);
 }
 void setLanguage(bool chinese)override{
  CString desired=chinese?_T("Chinese Simplified"):_T("English");
  if(theApp.m_Language.LoadLanguageFile(desired))CGetSetOptions::SetLanguageFile(desired);
 }
 std::vector<std::u16string> captureFormats()override{
  std::vector<std::u16string> result;auto q=theApp.m_db.execQuery(_T("SELECT TypeText FROM Types"));
  while(!q.eof()){CString s=q.getStringField(0);result.push_back(settingText(s));q.nextRow();}
  if(result.empty())result={u"CF_TEXT",u"Rich Text Format",u"CF_UNICODETEXT",u"CF_HDROP",u"CF_DIB",u"HTML Format",u"PNG"};
  return result;
 }
 void replaceCaptureFormats(const std::vector<std::u16string>& formats)override{
  theApp.m_db.execDML(_T("BEGIN IMMEDIATE TRANSACTION"));
  try{
   theApp.m_db.execDML(_T("DELETE FROM Types"));
   for(const auto& name:formats){CString escaped(nativeSettingText(name).c_str());escaped.Replace(_T("'"),_T("''"));CString sql;sql.Format(_T("INSERT INTO Types VALUES(NULL, '%s')"),escaped.GetString());theApp.m_db.execDML(sql);}
   theApp.m_db.execDML(_T("COMMIT"));
  }catch(...){try{theApp.m_db.execDML(_T("ROLLBACK"));}catch(...){}throw;}
  theApp.ReloadTypes();
 }
 void reloadCaptureFormats()override{theApp.ReloadTypes();}
 std::int64_t clipCount()override{return theApp.m_db.execScalar(_T("SELECT COUNT(lID) FROM Main WHERE bIsGroup=0"));}
 std::int64_t legacyReceivedCount()override{return theApp.m_lClipsRecieved;}
 std::int64_t legacySentCount()override{return theApp.m_lClipsSent;}
 void stopLegacyNetwork()override{theApp.StopServerThread();}
 bool protectedBoard(std::int64_t id)override{return id==theApp.m_GroupID||id==theApp.m_GroupDefaultID||id==theApp.GetActiveGroupId();}
};
// Window fallback is a native host concern, not a portable engine type.
inline void resolvePasteTarget(HWND& root,HWND& child,DWORD pid){
 if(!root||pid==GetCurrentProcessId()||theApp.m_activeWnd.NotifyTrayhWnd(root)){
  root=theApp.m_activeWnd.ActiveWnd();child=theApp.m_activeWnd.FocusWnd();
 }
}
}
