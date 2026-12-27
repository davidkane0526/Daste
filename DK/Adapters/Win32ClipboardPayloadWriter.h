#pragma once
#include <optional>
#include "Win32ClipboardFormatMap.h"
#include "Win32ClipboardGdiMedia.h"
#include "Win32StructuredStorageMedia.h"
#include "Win32VirtualFileMedia.h"
#include "Win32LegacyEmbeddedFile.h"
#include "../Core/FileDrop.h"
#include "../Services/ClipboardPayloadWriter.h"
#include <shlobj.h>
#include <cstring>
#include <algorithm>
#include <atomic>
#include <memory>
#include <cwchar>
#include <string>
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
// Ditto stores predefined symbolic names and registered format names,
// not the session-specific registered numeric IDs. Resolve on paste.
inline CLIPFORMAT localNamedWriteFormat(std::string_view name){
 if(auto typed=gdiStoredId(name))return typed;
 if(auto storage=storageWriteFormat(name))return storage;
 if(name==virtualDescriptorW)return virtualW();if(name==virtualDescriptorA)return virtualA();if(virtualIndex(name))return virtualContent();
 if(name.rfind("Daste.Media.V1/",0)==0)return 0;
 if(name.empty()||name.size()>1024||name.find('\0')!=name.npos)return 0;
 const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),nullptr,0);
 if(n<=0||n>255)return 0;
 std::wstring wide(static_cast<std::size_t>(n),L'\0');
 if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),wide.data(),n)!=n)return 0;
 for(auto c:wide)if(c<32||c==127)return 0;
 struct Standard{const wchar_t* name;CLIPFORMAT id;};
 static constexpr Standard standard[]={{L"CF_TEXT",CF_TEXT},{L"CF_OEMTEXT",CF_OEMTEXT},{L"CF_UNICODETEXT",CF_UNICODETEXT},
  {L"CF_SYLK",CF_SYLK},{L"CF_DIF",CF_DIF},{L"CF_TIFF",CF_TIFF},{L"CF_DIB",CF_DIB},{L"CF_DIBV5",CF_DIBV5},
  {L"CF_PENDATA",CF_PENDATA},{L"CF_RIFF",CF_RIFF},{L"CF_WAVE",CF_WAVE},{L"CF_HDROP",CF_HDROP},{L"CF_LOCALE",CF_LOCALE},{L"CF_DSPTEXT",CF_DSPTEXT}};
 for(const auto& f:standard)if(wide==f.name)return f.id;
 // Handle-based GDI/owner-display formats require their own serialization.
 // Do not register a misleading custom name or replay a stale native handle.
 // CF_ is not itself a reserved registered-name prefix. Only deny the
 // actual legacy handle/display symbols whose raw byte interpretation is unsafe.
 for(auto handleName:{L"CF_BITMAP",L"CF_PALETTE",L"CF_METAFILEPICT",L"CF_ENHMETAFILE",L"CF_DSPBITMAP",
  L"CF_DSPMETAFILEPICT",L"CF_DSPENHMETAFILE",L"CF_OWNERDISPLAY"})
  if(_wcsicmp(wide.c_str(),handleName)==0)return 0;
 for(auto blocked:{L"DataObject",L"Ole Private Data",L"ERROR",L"Ditto File Data",L"Ditto Ignore Clipboard",L"DittoIgnoreClipboard",
  L"Clipboard Viewer Ignore",L"Ditto Ping Format",L"Ditto Delay Saving Data",L"Ditto Remote CF_HDROP",
  L"CanIncludeInClipboardHistory",L"CanUploadToCloudClipboard",L"ExcludeClipboardContentFromMonitorProcessing",
  L"FileContents",L"FileGroupDescriptor",L"FileGroupDescriptorW"})
  if(_wcsicmp(wide.c_str(),blocked)==0)return 0;
 return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(wide.c_str()));
}
// Clipboard restoration is transient and explicitly requested by a buffer
// shortcut. Preserve ignore/privacy formats in this memory-only path; they
// remain forbidden in the history writer and are never persisted or synced.
inline constexpr const wchar_t* restoreMetadataNames[]={L"Clipboard Viewer Ignore",L"Ditto Ignore Clipboard",L"DittoIgnoreClipboard",L"Ditto Delay Saving Data",L"CanIncludeInClipboardHistory",L"CanUploadToCloudClipboard",L"ExcludeClipboardContentFromMonitorProcessing"};
inline CLIPFORMAT restoreMetadataFormat(std::string_view name){
 for(auto wide:restoreMetadataNames){std::string ascii;for(auto p=wide;*p;++p)ascii.push_back(static_cast<char>(*p));if(ascii==name)return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(wide));}
 return 0;
}
inline CLIPFORMAT snapshotWriteFormat(std::string_view name){auto f=restoreMetadataFormat(name);return f?f:localNamedWriteFormat(name);}
inline bool clipboardInfrastructureFormat(UINT id)noexcept{
 return id==RegisterClipboardFormatW(L"DataObject")||id==RegisterClipboardFormatW(L"Ole Private Data");
}
struct NativeLocalFormat{CLIPFORMAT format;std::vector<std::uint8_t> bytes;LONG index=-1;bool structuredStorage=false;
 DWORD medium()const noexcept{
  if(structuredStorage)return TYMED_ISTORAGE;
  if(index>=0)return TYMED_ISTREAM;
  if(format>=0xc000&&format!=virtualW()&&format!=virtualA())return TYMED_HGLOBAL|TYMED_ISTREAM;
  return namedGdiMedium(format);
 }
};
class PayloadDataObject final:public IDataObject{
 std::atomic<ULONG> refs_{1};
 std::vector<NativeLocalFormat> formats_;
 const NativeLocalFormat* find(const FORMATETC* f)const noexcept{
  if(!f||f->ptd||f->dwAspect!=DVASPECT_CONTENT )return nullptr;
  for(const auto& item:formats_)if(item.format==f->cfFormat&&item.index==f->lindex&&(f->tymed&item.medium()))return &item;
  return nullptr;
 }
public:
 explicit PayloadDataObject(const ClipboardPayload& p){for(const auto& item:p.formats())formats_.push_back({nativeWriteFormat(item.format),item.bytes});}
 explicit PayloadDataObject(std::vector<NativeLocalFormat> formats):formats_(std::move(formats)){}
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
  if(item->structuredStorage)return restoreStorageBytes(item->bytes,*medium)?S_OK:DV_E_FORMATETC;
  if(item->index>=0)return restoreVirtualStream(item->bytes,*medium)?S_OK:DV_E_FORMATETC;
  if(gdiStoredName(item->format))return restoreGdiBytes(item->format,item->bytes,*medium)?S_OK:DV_E_FORMATETC;
  if(!(f->tymed&TYMED_HGLOBAL)&&(f->tymed&TYMED_ISTREAM))return restoreNamedStream(item->bytes,*medium,false)?S_OK:DV_E_FORMATETC;
  HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,item->bytes.size());if(!h)return E_OUTOFMEMORY;
  auto* bytes=GlobalLock(h);if(!bytes){GlobalFree(h);return E_OUTOFMEMORY;}
  std::memcpy(bytes,item->bytes.data(),item->bytes.size());GlobalUnlock(h);
  medium->tymed=TYMED_HGLOBAL;medium->hGlobal=h;return S_OK;
 }
 HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC* f,STGMEDIUM* medium)override{
  if(!medium)return E_POINTER;
  auto* item=find(f);if(!item)return DV_E_FORMATETC;
  if(item->structuredStorage){
   if(medium->tymed!=TYMED_ISTORAGE||!medium->pstg)return DV_E_TYMED;
   return copyStorageBytesTo(item->bytes,medium->pstg)?S_OK:E_FAIL;
  }
  if(item->index>=0||gdiStoredName(item->format))return DV_E_TYMED;
  if(medium->tymed==TYMED_ISTREAM&&medium->pstm){
   ULONG written=0;
   const HRESULT hr=medium->pstm->Write(item->bytes.data(),static_cast<ULONG>(item->bytes.size()),&written);
   return SUCCEEDED(hr)&&written==item->bytes.size()?S_OK:STG_E_MEDIUMFULL;
  }
  if(medium->tymed==TYMED_HGLOBAL&&medium->hGlobal){
   if(GlobalSize(medium->hGlobal)<item->bytes.size())return STG_E_MEDIUMFULL;
   auto* dst=GlobalLock(medium->hGlobal);if(!dst)return E_FAIL;
   std::memcpy(dst,item->bytes.data(),item->bytes.size());GlobalUnlock(medium->hGlobal);
   return S_OK;
  }
  return DV_E_TYMED;
 }
 HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*,FORMATETC* out)override{if(out)out->ptd=nullptr;return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE SetData(FORMATETC*,STGMEDIUM*,BOOL)override{return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction,IEnumFORMATETC** out)override{
  if(!out)return E_POINTER;*out=nullptr;if(direction!=DATADIR_GET)return E_NOTIMPL;
  try{std::vector<FORMATETC> entries;
   for(const auto& item:formats_){
    // Advertise the preferred byte medium explicitly for Win32 delayed
    // rendering. OLE clients can still request IStream via QueryGetData.
    const DWORD offered=item.medium();
    const DWORD preferred=(offered&TYMED_HGLOBAL)?static_cast<DWORD>(TYMED_HGLOBAL):offered;
    entries.push_back({item.format,nullptr,DVASPECT_CONTENT,item.index,preferred});
   }
   return SHCreateStdEnumFmtEtc(static_cast<UINT>(entries.size()),entries.data(),out);
  }catch(...){return E_OUTOFMEMORY;}
 }
 HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*,DWORD,IAdviseSink*,DWORD*)override{return OLE_E_ADVISENOTSUPPORTED;}
 HRESULT STDMETHODCALLTYPE DUnadvise(DWORD)override{return OLE_E_ADVISENOTSUPPORTED;}
 HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**)override{return OLE_E_ADVISENOTSUPPORTED;}
};
// Validates every format and returns its native write metadata (bytes left
// empty), or nothing. Nothing is copied or moved until all formats pass, so a
// rejection leaves the caller's formats untouched.
inline std::optional<std::vector<NativeLocalFormat>> namedClipboardLayout(const LocalNamedFormats& selected,bool snapshot){
 if(!validateVirtualFiles(selected))return std::nullopt;
 std::vector<NativeLocalFormat> native;native.reserve(selected.size());
 for(const auto& item:selected){
  const auto id=snapshot?snapshotWriteFormat(item.name):localNamedWriteFormat(item.name);
  if(!id)return std::nullopt;
  const bool isStorage=storageWriteFormat(item.name)!=0;
  const LONG index=virtualIndex(item.name).value_or(-1);
  for(const auto& previous:native)if(previous.format==id&&previous.index==index)return std::nullopt;
  const auto n=item.bytes.size();
  if(isStorage){STGMEDIUM check{};if(!restoreStorageBytes(item.bytes,check))return std::nullopt;ReleaseStgMedium(&check);}
  if(gdiStoredName(id)){STGMEDIUM check{};if(!restoreGdiBytes(id,item.bytes,check))return std::nullopt;ReleaseStgMedium(&check);}
  if(id==CF_UNICODETEXT&&(n<2||n%2||item.bytes[n-1]||item.bytes[n-2]))return std::nullopt;
  if(id==CF_LOCALE&&n!=sizeof(LCID))return std::nullopt;
  if(id==CF_HDROP&&!validNamedFileDrop(item.bytes))return std::nullopt;
  native.push_back({id,{},index,isStorage});
 }
 return native;
}
inline IDataObject* prepareNamedClipboard(const LocalNamedFormats& formats,bool snapshot=false){
 if(!validLocalNamedFormats(formats))return nullptr;
 LocalNamedFormats projected;
 const bool embedded=std::any_of(formats.begin(),formats.end(),[](const auto& f){return f.name=="Ditto File Data";});
 if(embedded&&(snapshot||!projectLegacyEmbeddedFiles(formats,projected)))return nullptr;
 auto native=namedClipboardLayout(embedded?projected:formats,snapshot);
 if(!native)return nullptr;
 // The projection is ours; the caller's formats are only read.
 for(std::size_t i=0;i<native->size();++i)(*native)[i].bytes=embedded?std::move(projected[i].bytes):formats[i].bytes;
 return new PayloadDataObject(std::move(*native));
}
// Same object, but takes the format bytes instead of copying them. Names stay
// in place. Used where the caller discards the formats afterwards, so a large
// image is not held twice while the clipboard object is built.
inline IDataObject* prepareNamedClipboard(LocalNamedFormats&& formats,bool snapshot=false){
 if(!validLocalNamedFormats(formats))return nullptr;
 if(std::any_of(formats.begin(),formats.end(),[](const auto& f){return f.name=="Ditto File Data";}))
  return prepareNamedClipboard(static_cast<const LocalNamedFormats&>(formats),snapshot);
 auto native=namedClipboardLayout(formats,snapshot);
 if(!native)return nullptr;
 for(std::size_t i=0;i<native->size();++i)(*native)[i].bytes=std::move(formats[i].bytes);
 return new PayloadDataObject(std::move(*native));
}
class Win32ClipboardPayloadWriter final:public IClipboardPayloadWriter{
public:
 using Set=HRESULT(WINAPI*)(IDataObject*);
 explicit Win32ClipboardPayloadWriter(Set set=&OleSetClipboard)noexcept:set_(set){}
 // Only a buffer transaction requests the exact object published by its load.
 // Retaining this pointer, rather than OleGetClipboard's returned proxy,
 // lets OleIsCurrentClipboard identify delayed rendering of the same object.
 void watchPublication()noexcept{publication_.reset();watch_=true;}
 void cancelPublication()noexcept{watch_=false;publication_.reset();}
 IDataObject* takePublication()noexcept{watch_=false;return publication_.release();}
 ClipboardWriteResult writeLocalNamed(const LocalNamedFormats& formats)noexcept override{
  using S=ClipboardWriteStatus;
  if(GetCurrentThreadId()!=owner_||!set_)return {S::unavailable};
  if(!validLocalNamedFormats(formats))return {S::invalidPayload};
  try{
   auto* prepared=prepareNamedClipboard(formats,false);if(!prepared)return {S::unsupported};
   return publish(prepared);
  }catch(...){return {S::failed};}
 }
 ClipboardWriteResult consumeLocalNamed(LocalNamedFormats&& formats)noexcept override{
  using S=ClipboardWriteStatus;
  if(GetCurrentThreadId()!=owner_||!set_)return {S::unavailable};
  if(!validLocalNamedFormats(formats))return {S::invalidPayload};
  try{
   auto* prepared=prepareNamedClipboard(std::move(formats),false);if(!prepared)return {S::unsupported};
   return publish(prepared);
  }catch(...){return {S::failed};}
 }
private:
 struct ObjectRelease{void operator()(IDataObject* p)const noexcept{if(p)p->Release();}};
 DWORD owner_=GetCurrentThreadId();Set set_;
 std::unique_ptr<IDataObject,ObjectRelease> publication_;bool watch_=false;
 ClipboardWriteResult publish(IDataObject* object)noexcept{
  using S=ClipboardWriteStatus;
  struct Release{void operator()(IDataObject* p)const noexcept{p->Release();}};
  std::unique_ptr<IDataObject,Release> owned(object);
  auto rc=set_(object);
  // Another program may hold the clipboard for a few milliseconds.
  for(int retry=0;rc==CLIPBRD_E_CANT_OPEN&&retry<5;++retry){Sleep(15);rc=set_(object);}
  if(SUCCEEDED(rc)){if(watch_){object->AddRef();publication_.reset(object);watch_=false;}return {S::written};}
  if(rc==E_ACCESSDENIED)return {S::permissionDenied};
  if(rc==CLIPBRD_E_CANT_OPEN||rc==CO_E_NOTINITIALIZED)return {S::unavailable};
  return {S::failed};
 }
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
   return publish(new PayloadDataObject(output));
  }catch(...){return {S::failed};}
 }
};
}
