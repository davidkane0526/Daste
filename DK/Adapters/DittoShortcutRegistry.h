#pragma once
// Vendor types are confined to this host adapter. Existing registration,
// persistence, conflict checks and rollback semantics remain unchanged.
#include "../Services/ShortcutRegistry.h"
#include "../Services/DasteHotkeyManager.h"
#include "DittoSettingsStore.h"
namespace dk::ditto {
class ShortcutRegistry final:public IShortcutRegistry{
 static CHotKey* native(ShortcutSlot s){
  if(!validShortcutSlot(s))return nullptr;
  CHotKey* activation[]={theApp.m_pDittoHotKey2,theApp.m_pDittoHotKey3};
  CHotKey* positions[]={theApp.m_pPosOne,theApp.m_pPosTwo,theApp.m_pPosThree,theApp.m_pPosFour,theApp.m_pPosFive,theApp.m_pPosSix,theApp.m_pPosSeven,theApp.m_pPosEight,theApp.m_pPosNine,theApp.m_pPosTen};
  CHotKey* saves[]={theApp.m_pSaveClipboard,theApp.m_pCopyAndSaveClipboard};
  CHotKey* buffers[]={theApp.m_pCopyBuffer1,theApp.m_pPasteBuffer1,theApp.m_pCutBuffer1,theApp.m_pCopyBuffer2,theApp.m_pPasteBuffer2,theApp.m_pCutBuffer2,theApp.m_pCopyBuffer3,theApp.m_pPasteBuffer3,theApp.m_pCutBuffer3,theApp.m_pCopyBuffer4,theApp.m_pPasteBuffer4,theApp.m_pCutBuffer4,theApp.m_pCopyBuffer5,theApp.m_pPasteBuffer5,theApp.m_pCutBuffer5};
  switch(s.group){
   case ShortcutGroup::primary:return theApp.m_pDittoHotKey;
   case ShortcutGroup::activation:return activation[s.index];
   case ShortcutGroup::position:return positions[s.index];
   case ShortcutGroup::save:return saves[s.index];
   case ShortcutGroup::buffer:return buffers[s.index];
   case ShortcutGroup::textOnly:return theApp.m_pTextOnlyPaste;
   case ShortcutGroup::positionPlain:return nullptr;
  }return nullptr;
 }
 static ShortcutReport report(CHotKey* key){
  return key?shortcutReport(key->GetKey()!=0,key->IsRegistered()!=FALSE,false,ShortcutFailure::other,0):ShortcutReport{};
 }
 static bool conflict(CHotKey* key,DWORD proposed){
  for(INT_PTR i=0;i<g_HotKeys.GetSize();++i){auto* other=g_HotKeys.ElementAt(i);if(proposed&&other&&other!=key&&other->GetKey()==proposed)return true;}
  return false;
 }
public:
 std::u16string describe(std::uint32_t code)override{return settingText(CHotKey::GetHotKeyDisplayStatic(LOWORD(code)));}
 ShortcutBinding binding(ShortcutSlot s)override{
  if(!validShortcutSlot(s))return {};
  auto* key=native(s);
  if(s.group==ShortcutGroup::primary&&primaryHotkey.active()){
   auto code=primaryHotkey.key();return {true,code,describe(code),primaryHotkey.report()};
  }
  if(!key)return {};
  return {true,static_cast<std::uint32_t>(key->GetKey()),settingText(key->GetHotKeyDisplay()),report(key)};
 }
 ShortcutEditResult change(ShortcutSlot s,std::uint32_t code)override{
  using S=ShortcutEditStatus;
  if(!validShortcutSlot(s))return {S::unavailable};
  auto* key=native(s);const DWORD proposed=code;
  if(s.group==ShortcutGroup::primary){
   if(conflict(key,LOWORD(proposed)))return {S::conflict};
   DWORD failure=0;
   if(!primaryHotkey.change(proposed,failure))return {DasteHotkeyManager::classifyFailure(failure)==ShortcutFailure::conflict?S::conflict:S::failed,failure};
   CGetSetOptions::SetProfileLong(_T("DastePrimaryHotkey"),proposed);
   if(key)key->SetKey(LOWORD(proposed),true);
   return {S::applied};
  }
  if(!key)return {S::unavailable};
  const DWORD old=key->GetKey();if(old==proposed)return {S::unchanged};
  if(conflict(key,proposed))return {S::conflict};
  if(key->IsRegistered()&&!key->Unregister())return {S::failed};
  key->SetKey(proposed);
  if((proposed&&!key->Register())||!key->SaveKey()){
   key->SetKey(old);if(old)key->Register();key->SaveKey();return {S::failed};
  }
  return {S::applied};
 }
 std::vector<ShortcutDiagnostic> diagnostics(bool chinese)override{
  std::vector<ShortcutDiagnostic> result;
  auto primary=binding({ShortcutGroup::primary,0});
  result.push_back({u"Daste",primary.code?describe(primary.code):std::u16string{},primary.report,!primary.code});
  for(INT_PTR i=0;i<g_HotKeys.GetSize();++i){
   auto* k=g_HotKeys.ElementAt(i);if(!k||k==theApp.m_pDittoHotKey||!k->GetKey())continue;
   auto label=k->m_Name;
   if(k->m_clipId>0){label=k->m_description;label.Insert(0,k->m_hkType==CHotKey::PASTE_OPEN_CLIP?(chinese?L"\u526a\u8d34\u6761\u76ee / ":L"Clip / "):(chinese?L"\u79fb\u52a8\u5230\u7ec4 / ":L"Move to group / "));}
   result.push_back({settingText(label),describe(k->GetKey()),report(k),false});
  }
  return result;
 }
};
}
