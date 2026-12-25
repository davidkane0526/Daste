#pragma once
#include "Win32NativeTools.h"
#include "Win32CardDrag.h"
#include "../Services/DragPayload.h"
#include "../UI/Renderer/WindowsOwnerIcon.h"
#include <commoncontrols.h>

namespace dk::win32::tools {
// Everything one drag needs, prepared on a worker.
struct CardDragData{DragPayload payload;Export file;std::wstring label,badge;Thumbnail icon;};
inline Export cardFileExport(const std::string& db,ClipId id,int kind)noexcept{
 try{
  NativeHistoryStore store(db,false,true);
  if(kind==4)return {};
  if(kind==2)return exportCopy(store,id,Action::image,true);
  if(kind==5){auto rich=exportCopy(store,id,Action::rtf,true);if(!rich.bytes.empty())return rich;}
  return exportCopy(store,id,Action::text,true);
 }catch(...){return {};}
}
// Icon of the copied file itself on a local fixed disk. Any other path is
// only looked up by extension and never opened.
inline Thumbnail fileIcon(const std::wstring& path)noexcept{
 try{
  const wchar_t root[]={path.size()>2?path[0]:L'?',L':',L'\\',0};
  const bool local=path.size()>3&&path[1]==L':'&&path[2]==L'\\'&&GetDriveTypeW(root)==DRIVE_FIXED;
  const DWORD attributes=local?GetFileAttributesW(path.c_str()):INVALID_FILE_ATTRIBUTES;
  const auto slash=path.find_last_of(L"\\/");
  const std::wstring name=slash==path.npos?path:path.substr(slash+1);
  const bool com=SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE));
  std::vector<std::uint8_t> pixels;SHFILEINFOW info{};
  const bool real=attributes!=INVALID_FILE_ATTRIBUTES;
  if(SHGetFileInfoW(real?path.c_str():name.c_str(),real?attributes:FILE_ATTRIBUTE_NORMAL,&info,sizeof(info),SHGFI_SYSICONINDEX|(real?0:SHGFI_USEFILEATTRIBUTES))){
   IImageList* list=nullptr;HICON icon=nullptr;
   if(SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE,IID_PPV_ARGS(&list)))){list->GetIcon(info.iIcon,ILD_TRANSPARENT,&icon);list->Release();}
   pixels=renderOwnedIcon(icon); // Destroys the icon.
  }
  if(com)CoUninitialize();
  return sharedOwnerIcon(pixels.data(),pixels.size());
 }catch(...){return {};}
}
inline void describeFiles(CardDragData& out){
 const std::vector<std::uint8_t>* bytes=nullptr;
 if(const auto* f=out.payload.payload.find(ClipboardFormatId::fileDrop))bytes=&f->bytes;
 for(const auto& f:out.payload.named)if(f.name=="CF_HDROP")bytes=&f.bytes;
 if(!bytes)return;
 const auto files=dropFiles(bytes->data(),bytes->size());if(files.names.empty())return;
 const std::wstring path(files.names.front().begin(),files.names.front().end());
 const auto slash=path.find_last_of(L"\\/");out.label=slash==path.npos||slash+1==path.size()?path:path.substr(slash+1);
 const auto dot=out.label.find_last_of(L'.');
 if(files.names.size()>1)out.badge=L"\u00d7"+std::to_wstring(files.names.size());
 else if(dot!=out.label.npos&&dot&&out.label.size()-dot<=6){out.badge=out.label.substr(dot+1);CharUpperW(out.badge.data());}
 out.icon=fileIcon(path);
}
// CF_HDROP whose file is written only when a target really reads it, so
// sorting cards inside the panel leaves nothing in Exports.
class CardFileObject final:public IDataObject{
 std::atomic<ULONG> refs_{1};Export item_;std::filesystem::path path_;
 static bool wanted(const FORMATETC* f)noexcept{return f&&f->cfFormat==CF_HDROP&&!f->ptd&&f->dwAspect==DVASPECT_CONTENT&&f->lindex==-1&&(f->tymed&TYMED_HGLOBAL);}
public:
 explicit CardFileObject(Export item):item_(std::move(item)){}
 const std::filesystem::path& path()const noexcept{return path_;}
 void discard()noexcept{if(!path_.empty()){DeleteFileW(path_.c_str());path_.clear();}}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{
  if(!out)return E_POINTER;*out=nullptr;if(iid!=IID_IUnknown&&iid!=IID_IDataObject)return E_NOINTERFACE;
  *out=static_cast<IDataObject*>(this);AddRef();return S_OK;
 }
 ULONG STDMETHODCALLTYPE AddRef()override{return ++refs_;}
 ULONG STDMETHODCALLTYPE Release()override{const auto n=--refs_;if(!n)delete this;return n;}
 HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* f)override{return wanted(f)?S_OK:DV_E_FORMATETC;}
 HRESULT STDMETHODCALLTYPE GetData(FORMATETC* f,STGMEDIUM* medium)override{
  if(!medium)return E_POINTER;*medium={};if(!wanted(f))return DV_E_FORMATETC;
  try{
   if(path_.empty()){path_=writeExport(item_);if(path_.empty())return E_FAIL;item_={};}
   const auto text=path_.wstring();const auto bytes=sizeof(DROPFILES)+(text.size()+2)*sizeof(wchar_t);
   HGLOBAL h=GlobalAlloc(GHND,bytes);if(!h)return E_OUTOFMEMORY;
   auto* drop=static_cast<DROPFILES*>(GlobalLock(h));if(!drop){GlobalFree(h);return E_OUTOFMEMORY;}
   drop->pFiles=sizeof(DROPFILES);drop->fWide=TRUE;std::memcpy(drop+1,text.data(),text.size()*sizeof(wchar_t));GlobalUnlock(h);
   medium->tymed=TYMED_HGLOBAL;medium->hGlobal=h;return S_OK;
  }catch(...){return E_FAIL;}
 }
 HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*,STGMEDIUM*)override{return DV_E_TYMED;}
 HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*,FORMATETC* out)override{if(out)out->ptd=nullptr;return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE SetData(FORMATETC*,STGMEDIUM*,BOOL)override{return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction,IEnumFORMATETC** out)override{
  if(!out)return E_POINTER;*out=nullptr;if(direction!=DATADIR_GET)return E_NOTIMPL;
  FORMATETC f{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};return SHCreateStdEnumFmtEtc(1,&f,out);
 }
 HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*,DWORD,IAdviseSink*,DWORD*)override{return OLE_E_ADVISENOTSUPPORTED;}
 HRESULT STDMETHODCALLTYPE DUnadvise(DWORD)override{return OLE_E_ADVISENOTSUPPORTED;}
 HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**)override{return OLE_E_ADVISENOTSUPPORTED;}
};
}
