#pragma once
#include "Win32ClipboardFormatMap.h"
#include "../UI/Renderer/PreviewContent.h"
#include "../Services/ClipboardPayloadWriter.h"
#include <shlobj.h>
#include <cstring>
#include <atomic>
#include <memory>
namespace dk::win32 {
// Native OLE writer, not tied to history schema or Ditto. The owner must
// initialize OLE, decide capture suppression and retain its message loop.
// This candidate is not selected as the production provider yet.
inline CLIPFORMAT nativeWriteFormat(ClipboardFormatId f)noexcept{
 switch(f){
 case ClipboardFormatId::unicodeText:return CF_UNICODETEXT;
 case ClipboardFormatId::ansiText:return CF_TEXT;
 case ClipboardFormatId::dib:return CF_DIB;
 case ClipboardFormatId::dibV5:return static_cast<CLIPFORMAT>(17);
 case ClipboardFormatId::fileDrop:return CF_HDROP;
 case ClipboardFormatId::richText:return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"Rich Text Format"));
 case ClipboardFormatId::html:return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"HTML Format"));
 case ClipboardFormatId::png:return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"PNG"));
 }return 0;
}
inline bool nativeWritable(const ClipboardFormatData& item)noexcept{
 if(!nativeWriteFormat(item.format)||item.bytes.empty())return false;
 if(item.format==ClipboardFormatId::unicodeText){
  const auto n=item.bytes.size();return n>=2&&!(n%2)&&!item.bytes[n-1]&&!item.bytes[n-2];
 }
 // Unknown/source-specific ANSI locales cannot be reconstructed faithfully.
 // Keep the legacy writer for these payloads rather than silently changing text.
 if(item.format==ClipboardFormatId::ansiText)return false;
 if(item.format==ClipboardFormatId::fileDrop){try{auto list=dropFiles(item.bytes.data(),item.bytes.size());return !list.names.empty()&&!list.truncated;}catch(...){return false;}}
 return true;
}
class PayloadDataObject final:public IDataObject{
 std::atomic<ULONG> refs_{1};
 ClipboardPayload payload_;
 const ClipboardFormatData* find(const FORMATETC* f)const noexcept{
  if(!f||f->ptd||f->dwAspect!=DVASPECT_CONTENT||f->lindex!=-1||!(f->tymed&TYMED_HGLOBAL))return nullptr;
  for(const auto& item:payload_.formats())if(nativeWriteFormat(item.format)==f->cfFormat)return &item;
  return nullptr;
 }
public:
 explicit PayloadDataObject(const ClipboardPayload& p):payload_(p){}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{
  if(!out)return E_POINTER;*out=nullptr;
  if(iid!=IID_IUnknown&&iid!=IID_IDataObject)return E_NOINTERFACE;
  *out=static_cast<IDataObject*>(this);AddRef();return S_OK;
 }
 ULONG STDMETHODCALLTYPE AddRef()override{return ++refs_;}
 ULONG STDMETHODCALLTYPE Release()override{auto n=--refs_;if(!n)delete this;return n;}
 HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* f)override{return find(f)?S_OK:DV_E_FORMATETC;}
 HRESULT STDMETHODCALLTYPE GetData(FORMATETC* f,STGMEDIUM* medium)override{
  if(!medium)return E_POINTER;*medium={};auto* item=find(f);if(!item)return DV_E_FORMATETC;
  HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,item->bytes.size());if(!h)return E_OUTOFMEMORY;
  auto* bytes=GlobalLock(h);if(!bytes){GlobalFree(h);return E_OUTOFMEMORY;}
  std::memcpy(bytes,item->bytes.data(),item->bytes.size());GlobalUnlock(h);
  medium->tymed=TYMED_HGLOBAL;medium->hGlobal=h;return S_OK;
 }
 HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*,STGMEDIUM*)override{return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*,FORMATETC* out)override{if(out)out->ptd=nullptr;return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE SetData(FORMATETC*,STGMEDIUM*,BOOL)override{return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction,IEnumFORMATETC** out)override{
  if(!out)return E_POINTER;*out=nullptr;if(direction!=DATADIR_GET)return E_NOTIMPL;
  try{std::vector<FORMATETC> entries;for(const auto& item:payload_.formats())entries.push_back({nativeWriteFormat(item.format),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL});
   return SHCreateStdEnumFmtEtc(static_cast<UINT>(entries.size()),entries.data(),out);
  }catch(...){return E_OUTOFMEMORY;}
 }
 HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*,DWORD,IAdviseSink*,DWORD*)override{return OLE_E_ADVISENOTSUPPORTED;}
 HRESULT STDMETHODCALLTYPE DUnadvise(DWORD)override{return OLE_E_ADVISENOTSUPPORTED;}
 HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**)override{return OLE_E_ADVISENOTSUPPORTED;}
};
class Win32ClipboardPayloadWriter final:public IClipboardPayloadWriter{
public:
 using Set=HRESULT(WINAPI*)(IDataObject*);
 explicit Win32ClipboardPayloadWriter(Set set=&OleSetClipboard)noexcept:set_(set){}
private:
 DWORD owner_=GetCurrentThreadId();Set set_;
 ClipboardWriteResult writeValid(const ClipboardPayload& p)noexcept override{
  using S=ClipboardWriteStatus;
  if(GetCurrentThreadId()!=owner_||!set_)return {S::unavailable};
  try{
   // Windows synthesizes CF_TEXT from Unicode. Do not emit unknown-locale
   // ANSI bytes as authoritative data when the Unicode representation exists.
   ClipboardPayload output=p;
   if(output.contains(ClipboardFormatId::ansiText)&&output.contains(ClipboardFormatId::unicodeText))
    output.remove(ClipboardFormatId::ansiText);
   for(const auto& item:output.formats())if(!nativeWritable(item))return {S::unsupported};
   auto* object=new PayloadDataObject(output);
   struct Release{void operator()(IDataObject* p)const noexcept{p->Release();}};
   std::unique_ptr<IDataObject,Release> owned(object);
   const auto rc=set_(object);
   if(SUCCEEDED(rc))return {S::written};
   if(rc==E_ACCESSDENIED)return {S::permissionDenied};
   if(rc==CLIPBRD_E_CANT_OPEN||rc==CO_E_NOTINITIALIZED)return {S::unavailable};
   return {S::failed};
  }catch(...){return {S::failed};}
 }
};
}
