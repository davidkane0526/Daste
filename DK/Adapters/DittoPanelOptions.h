#pragma once
#include "../Services/LegacyPanelOptions.h"
#include "../../src/GroupName.h"
namespace dk::app {
// Only this adapter (in the legacy host) sees MFC/Ditto option types.
class DittoPanelOptions final:public ILegacyPanelOptions{
 static std::wstring wide(const CString& v){return {v.GetString(),static_cast<std::size_t>(v.GetLength())};}
 template<class List> static LegacyScripts convert(const List& list){LegacyScripts out;for(const auto& item:list)out.m_list.push_back({wide(item.m_guid),wide(item.m_name),wide(item.m_description),wide(item.m_script),item.m_active!=FALSE});return out;}
public:
 bool GetCheckForExpiredEntries()override{return CGetSetOptions::GetCheckForExpiredEntries();}
 void SetCheckForExpiredEntries(bool v)override{CGetSetOptions::SetCheckForExpiredEntries(v);}
 bool GetCheckForMaxEntries()override{return CGetSetOptions::GetCheckForMaxEntries();}
 void SetCheckForMaxEntries(bool v)override{CGetSetOptions::SetCheckForMaxEntries(v);}
 bool GetDisableExpireClipsConfig()override{return CGetSetOptions::GetDisableExpireClipsConfig();}
 bool GetSupportAllTypes()override{return CGetSetOptions::GetSupportAllTypes();}
 void SetSupportAllTypes(bool v)override{CGetSetOptions::SetSupportAllTypes(v);}
 bool GetEnforceClipboardIgnoreFormats()override{return CGetSetOptions::GetEnforceClipboardIgnoreFormats();}
 void SetEnforceClipboardIgnoreFormats(bool v)override{CGetSetOptions::SetEnforceClipboardIgnoreFormats(v);}
 bool GetEnsureConnectToClipboard()override{return CGetSetOptions::GetEnsureConnectToClipboard();}
 void SetEnsureConnectToClipboard(bool v)override{CGetSetOptions::SetEnsureConnectToClipboard(v);}
 bool GetUpdateDescWhenSavingClip()override{return CGetSetOptions::GetUpdateDescWhenSavingClip();}
 void SetUpdateDescWhenSavingClip(bool v)override{CGetSetOptions::SetUpdateDescWhenSavingClip(v);}
 bool GetUpdateClipOrderOnCtrlC()override{return CGetSetOptions::GetUpdateClipOrderOnCtrlC();}
 void SetUpdateClipOrderOnCtrlC(bool v)override{CGetSetOptions::SetUpdateClipOrderOnCtrlC(v);}
 bool GetAddCFHDROP_OnDrag()override{return CGetSetOptions::GetAddCFHDROP_OnDrag();}
 void SetAddCFHDROP_OnDrag(bool v)override{CGetSetOptions::SetAddCFHDROP_OnDrag(v);}
 bool GetAllowFriends()override{return CGetSetOptions::GetAllowFriends();}
 void SetAllowFriends(bool v)override{CGetSetOptions::SetAllowFriends(v);}
 bool GetDisableRecieve()override{return CGetSetOptions::GetDisableRecieve();}
 void SetDisableRecieve(bool v)override{CGetSetOptions::SetDisableRecieve(v);}
 bool GetLogSendReceiveErrors()override{return CGetSetOptions::GetLogSendReceiveErrors();}
 void SetLogSendReceiveErrors(bool v)override{CGetSetOptions::SetLogSendReceiveErrors(v);}
 bool GetPreferUtf8ForCompare()override{return CGetSetOptions::GetPreferUtf8ForCompare();}
 void SetPreferUtf8ForCompare(bool v)override{CGetSetOptions::SetPreferUtf8ForCompare(v);}
 bool GetEnableDebugLogging()override{return CGetSetOptions::GetEnableDebugLogging();}
 void SetEnableDebugLogging(bool v)override{CGetSetOptions::SetEnableDebugLogging(v);}
 bool GetRequestFilesUsingIP()override{return CGetSetOptions::GetRequestFilesUsingIP();}
 void SetRequestFilesUsingIP(bool v)override{CGetSetOptions::SetRequestFilesUsingIP(v);}
 bool GetShowMsgWhenReceivingManualSentClip()override{return CGetSetOptions::GetShowMsgWhenReceivingManualSentClip();}
 void SetShowMsgWhenReceivingManualSentClip(bool v)override{CGetSetOptions::SetShowMsgWhenReceivingManualSentClip(v);}
 bool GetAppendRemoveComputerNameAndIPToDescription()override{return CGetSetOptions::GetAppendRemoveComputerNameAndIPToDescription();}
 void SetAppendRemoveComputerNameAndIPToDescription(bool v)override{CGetSetOptions::SetAppendRemoveComputerNameAndIPToDescription(v);}
 bool GetMoveClipsOnGlobal10()override{return CGetSetOptions::GetMoveClipsOnGlobal10();}
 void SetMoveClipsOnGlobal10(bool v)override{CGetSetOptions::SetMoveClipsOnGlobal10(v);}
 bool GetUseUISelectedGroupForLastTenCopies()override{return CGetSetOptions::GetUseUISelectedGroupForLastTenCopies();}
 void SetUseUISelectedGroupForLastTenCopies(bool v)override{CGetSetOptions::SetUseUISelectedGroupForLastTenCopies(v);}
 bool GetHideDittoOnHotKeyIfAlreadyShown()override{return CGetSetOptions::GetHideDittoOnHotKeyIfAlreadyShown();}
 void SetHideDittoOnHotKeyIfAlreadyShown(bool v)override{CGetSetOptions::SetHideDittoOnHotKeyIfAlreadyShown(v);}
 bool GetUpdateTimeOnPaste()override{return CGetSetOptions::GetUpdateTimeOnPaste();}
 void SetUpdateTimeOnPaste(bool v)override{CGetSetOptions::SetUpdateTimeOnPaste(v);}
 bool GetShowIconInSysTray()override{return CGetSetOptions::GetShowIconInSysTray();}
 void SetShowIconInSysTray(bool v)override{CGetSetOptions::SetShowIconInSysTray(v);}
 bool GetShowStartupMessage()override{return CGetSetOptions::GetShowStartupMessage();}
 void SetShowStartupMessage(bool v)override{CGetSetOptions::SetShowStartupMessage(v);}
 bool GetAllowDuplicates()override{return CGetSetOptions::GetAllowDuplicates();}
 void SetAllowDuplicates(bool v)override{CGetSetOptions::SetAllowDuplicates(v);}
 bool GetAllowBackToBackDuplicates()override{return CGetSetOptions::GetAllowBackToBackDuplicates();}
 void SetAllowBackToBackDuplicates(bool v)override{CGetSetOptions::SetAllowBackToBackDuplicates(v);}
 bool GetSaveMultiPaste()override{return CGetSetOptions::GetSaveMultiPaste();}
 void SetSaveMultiPaste(bool v)override{CGetSetOptions::SetSaveMultiPaste(v);}
 bool GetMultiPasteReverse()override{return CGetSetOptions::GetMultiPasteReverse();}
 void SetMultiPasteReverse(bool v)override{CGetSetOptions::SetMultiPasteReverse(v);}
 bool GetSendPasteOnFirstTenHotKeys()override{return CGetSetOptions::GetSendPasteOnFirstTenHotKeys();}
 void SetSendPasteOnFirstTenHotKeys(bool v)override{CGetSetOptions::SetSendPasteOnFirstTenHotKeys(v);}
 long long GetExpiredEntries()override{return CGetSetOptions::GetExpiredEntries();}
 void SetExpiredEntries(long long v)override{CGetSetOptions::SetExpiredEntries(v);}
 long long GetMaxEntries()override{return CGetSetOptions::GetMaxEntries();}
 void SetMaxEntries(long long v)override{CGetSetOptions::SetMaxEntries(v);}
 long long GetCopyAndSveDelay()override{return CGetSetOptions::GetCopyAndSveDelay();}
 void SetCopyAndSveDelay(long long v)override{CGetSetOptions::SetCopyAndSveDelay(v);}
 long long GetPort()override{return CGetSetOptions::GetPort();}
 void SetPort(long long v)override{CGetSetOptions::SetPort(v);}
 long long GetFirstTenHotKeysStart()override{return CGetSetOptions::GetFirstTenHotKeysStart();}
 void SetFirstTenHotKeysStart(long long v)override{CGetSetOptions::SetFirstTenHotKeysStart(v);}
 long long GetDoubleKeyStrokeTimeout()override{return CGetSetOptions::GetDoubleKeyStrokeTimeout();}
 void SetDoubleKeyStrokeTimeout(long long v)override{CGetSetOptions::SetDoubleKeyStrokeTimeout(v);}
 long long GetMaxClipSizeInBytes()override{return CGetSetOptions::GetMaxClipSizeInBytes();}
 void SetMaxClipSizeInBytes(long long v)override{CGetSetOptions::SetMaxClipSizeInBytes(v);}
 long long GetSaveClipDelay()override{return CGetSetOptions::GetSaveClipDelay();}
 void SetSaveClipDelay(long long v)override{CGetSetOptions::SetSaveClipDelay(v);}
 long long GetProcessDrawClipboardDelay()override{return CGetSetOptions::GetProcessDrawClipboardDelay();}
 void SetProcessDrawClipboardDelay(long long v)override{CGetSetOptions::SetProcessDrawClipboardDelay(v);}
 long long GetDittoRestoreClipboardDelay()override{return CGetSetOptions::GetDittoRestoreClipboardDelay();}
 void SetDittoRestoreClipboardDelay(long long v)override{CGetSetOptions::SetDittoRestoreClipboardDelay(v);}
 long long GetTotalCopyCount()override{return CGetSetOptions::GetTotalCopyCount();}
 long long GetTotalPasteCount()override{return CGetSetOptions::GetTotalPasteCount();}
 long long GetTripCopyCount()override{return CGetSetOptions::GetTripCopyCount();}
 void SetTripCopyCount(long long v)override{CGetSetOptions::SetTripCopyCount(v);}
 long long GetTripPasteCount()override{return CGetSetOptions::GetTripPasteCount();}
 void SetTripPasteCount(long long v)override{CGetSetOptions::SetTripPasteCount(v);}
 std::wstring GetCopyAppExclude()override{return wide(CGetSetOptions::GetCopyAppExclude());}
 void SetCopyAppExclude(const std::wstring& v)override{CGetSetOptions::SetCopyAppExclude(CString(v.c_str()));}
 std::wstring GetCopyAppInclude()override{return wide(CGetSetOptions::GetCopyAppInclude());}
 void SetCopyAppInclude(const std::wstring& v)override{CGetSetOptions::SetCopyAppInclude(CString(v.c_str()));}
 std::wstring GetNetworkBindIPAddress()override{return wide(CGetSetOptions::GetNetworkBindIPAddress());}
 void SetNetworkBindIPAddress(const std::wstring& v)override{CGetSetOptions::SetNetworkBindIPAddress(CString(v.c_str()));}
 std::wstring GetIgnoreAnnoyingCFDIB()override{return wide(CGetSetOptions::GetIgnoreAnnoyingCFDIB());}
 void SetIgnoreAnnoyingCFDIB(const std::wstring& v)override{CGetSetOptions::SetIgnoreAnnoyingCFDIB(CString(v.c_str()));}
 std::wstring GetDefaultCopyString()override{return wide(CGetSetOptions::GetDefaultCopyString());}
 void SetDefaultCopyString(const std::wstring& v)override{CGetSetOptions::SetDefaultCopyString(CString(v.c_str()));}
 std::wstring GetDefaultPasteString()override{return wide(CGetSetOptions::GetDefaultPasteString());}
 void SetDefaultPasteString(const std::wstring& v)override{CGetSetOptions::SetDefaultPasteString(CString(v.c_str()));}
 std::wstring GetTextEditorPath()override{return wide(CGetSetOptions::GetTextEditorPath());}
 void SetTextEditorPath(const std::wstring& v)override{CGetSetOptions::SetTextEditorPath(CString(v.c_str()));}
 std::wstring GetImageEditorPath()override{return wide(CGetSetOptions::GetImageEditorPath());}
 void SetImageEditorPath(const std::wstring& v)override{CGetSetOptions::SetImageEditorPath(CString(v.c_str()));}
 std::wstring GetRTFEditorPath()override{return wide(CGetSetOptions::GetRTFEditorPath());}
 void SetRTFEditorPath(const std::wstring& v)override{CGetSetOptions::SetRTFEditorPath(CString(v.c_str()));}
 std::wstring GetDiffApp()override{return wide(CGetSetOptions::GetDiffApp());}
 void SetDiffApp(const std::wstring& v)override{CGetSetOptions::SetDiffApp(CString(v.c_str()));}
 std::wstring GetPlaySoundOnCopy()override{return wide(CGetSetOptions::GetPlaySoundOnCopy());}
 void SetPlaySoundOnCopy(const std::wstring& v)override{CGetSetOptions::SetPlaySoundOnCopy(CString(v.c_str()));}
 std::wstring GetListToPutOnClipboard()override{return wide(CGetSetOptions::GetListToPutOnClipboard());}
 void SetListToPutOnClipboard(const std::wstring& v)override{CGetSetOptions::SetListToPutOnClipboard(CString(v.c_str()));}
 std::wstring GetDefaultCutString()override{return wide(CGetSetOptions::GetDefaultCutString());}
 void SetDefaultCutString(const std::wstring& v)override{CGetSetOptions::SetDefaultCutString(CString(v.c_str()));}
 long long SendKeysDelay()override{return CGetSetOptions::SendKeysDelay();}
 void SetSendKeysDelay(long long v)override{CGetSetOptions::SetSendKeysDelay(v);}
 long long RealSendKeysDelay()override{return CGetSetOptions::RealSendKeysDelay();}
 void SetRealSendKeysDelay(long long v)override{CGetSetOptions::SetRealSendKeysDelay(v);}
 void SetTripDate(long long v)override{CGetSetOptions::SetTripDate(v);}
 void SetExtraNetworkPassword(const std::wstring& v)override{CGetSetOptions::SetExtraNetworkPassword(CString(v.c_str()));}
 void SetNetworkPassword(const std::wstring& v)override{CGetSetOptions::SetNetworkPassword(CString(v.c_str()));}
 void GetExtraNetworkPassword(bool reload)override{CGetSetOptions::GetExtraNetworkPassword(reload);}
 bool SetDBPath(const std::wstring& v)override{return CGetSetOptions::SetDBPath(CString(v.c_str()))!=FALSE;}
 std::wstring GetMultiPasteSeparator(bool parsed)override{return wide(CGetSetOptions::GetMultiPasteSeparator(parsed));}
 void SetMultiPasteSeparator(const std::wstring& v)override{CGetSetOptions::SetMultiPasteSeparator(CString(v.c_str()));}
 std::wstring GetRegexFilter(int slot)override{return wide(CGetSetOptions::GetRegexFilter(slot));}
 void SetRegexFilter(const std::wstring& v,int slot)override{CGetSetOptions::SetRegexFilter(CString(v.c_str()),slot);}
 std::wstring GetRegexFilterByProcessName(int slot)override{return wide(CGetSetOptions::GetRegexFilterByProcessName(slot));}
 void SetRegexFilterByProcessName(const std::wstring& v,int slot)override{CGetSetOptions::SetRegexFilterByProcessName(CString(v.c_str()),slot);}
 int friendCount()override{return MAX_SEND_CLIENTS;}
 LegacyFriend GetSendClients(int slot)override{if(slot<0||slot>=MAX_SEND_CLIENTS)return {};auto c=CGetSetOptions::GetSendClients(slot);return {wide(c.csIP),wide(c.csDescription),c.bSendAll!=FALSE,false};}
 void SetSendClients(const LegacyFriend& value,int slot)override{if(slot<0||slot>=MAX_SEND_CLIENTS)return;auto c=CGetSetOptions::GetSendClients(slot);if(value.reset)c=CSendClients();else{c.csIP=CString(value.csIP.c_str());c.csDescription=CString(value.csDescription.c_str());c.bSendAll=value.bSendAll;}CGetSetOptions::SetSendClients(c,slot);CGetSetOptions::GetClientSendCount();}
 bool bufferSound(int slot)override{CCopyBufferItem item;CGetSetOptions::GetCopyBufferItem(slot,item);return item.m_bPlaySoundOnCopy!=FALSE;}
 void toggleBufferSound(int slot)override{CCopyBufferItem item;CGetSetOptions::GetCopyBufferItem(slot,item);item.m_bPlaySoundOnCopy=!item.m_bPlaySoundOnCopy;CGetSetOptions::SetCopyBufferItem(slot,item);}
 LegacyScripts readScripts(bool paste)override{CChaiScriptXml xml;xml.Load(paste?CGetSetOptions::GetPasteScriptsXml():CGetSetOptions::GetCopyScriptsXml());return convert(xml.m_list);}
 LegacyScripts activePasteScripts()override{return convert(CGetSetOptions::m_pasteScripts.m_list);}
 bool saveScripts(bool paste,const LegacyScripts& value)override{CChaiScriptXml xml;xml.Load(paste?CGetSetOptions::GetPasteScriptsXml():CGetSetOptions::GetCopyScriptsXml());auto previous=xml.m_list;xml.m_list.clear();for(const auto& v:value.m_list){CDittoChaiScriptXmlItem item;for(const auto& old:previous)if(wide(old.m_guid)==v.m_guid){item=old;break;}item.m_guid=CString(v.m_guid.c_str());item.m_name=CString(v.m_name.c_str());item.m_description=CString(v.m_description.c_str());item.m_script=CString(v.m_script.c_str());item.m_active=v.m_active;xml.m_list.push_back(item);}return CGetSetOptions::SetProfileString(paste?_T("PasteScriptsXml"):_T("CopyScriptsXml"),xml.Save())!=FALSE;}
};
inline ILegacyPanelOptions& legacyOptions(){static DittoPanelOptions options;return options;}
inline void discardPanelException()noexcept{try{throw;}catch(CException* ex){if(ex)ex->Delete();}catch(...){}}
}
