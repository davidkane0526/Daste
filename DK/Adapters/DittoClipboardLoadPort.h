#pragma once
// Included only inside the staged MFC translation unit with the Ditto PCH.
#include "../Services/ClipboardLoadPort.h"
#include "DittoOperations.h"
namespace dk::ditto {
// A Ditto-specific script GUID is an adapter extension, not a portable
// clipboard format or an instruction to execute a script on another OS.
// Construct and invoke on the native UI/OLE owner thread.
class ClipboardLoadPort final:public dk::IClipboardLoadPort {
 const DWORD ownerThread_=GetCurrentThreadId();
 CString scriptGuid_;
 ClipboardLoadResult loadValidated(const ClipboardLoadRequest& request)noexcept override{
  using Status=ClipboardLoadStatus;
  if(GetCurrentThreadId()!=ownerThread_)return {Status::unavailable};
  try{
   if(!theApp.m_db.IsDatabaseOpen())return {Status::unavailable};
   for(auto id:request.ids)if(id>INT_MAX)return {Status::invalidRequest};
   const bool plain=request.mode==PasteMode::PlainText;
   if(request.ids.size()>1&&!scriptGuid_.IsEmpty())return {Status::unsupported};
   const bool ok=request.ids.size()==1?
      dk::ditto::copy(request.ids.front(),plain,scriptGuid_):
      dk::ditto::copyMany(request.ids,plain);
   return {ok?Status::loaded:Status::failed};
  }catch(CException* ex){if(ex)ex->Delete();return {Status::failed};}
   catch(...){return {Status::failed};}
 }
public:
 explicit ClipboardLoadPort(const CString& scriptGuid=CString()):scriptGuid_(scriptGuid){}
};
}
