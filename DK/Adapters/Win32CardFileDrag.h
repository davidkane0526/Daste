#pragma once
#include "Win32NativeTools.h"

namespace dk::win32::tools {
// Worker only. Never drag the source file of a copied file list.
inline std::filesystem::path prepareCardFile(const std::string& db,ClipId id,int kind)noexcept{
 try{
  NativeHistoryStore store(db,false,true);
  if(kind==4)return {};
  if(kind==2)return writeExport(exportCopy(store,id,Action::image,true));
  if(kind==5){
   auto rich=exportCopy(store,id,Action::rtf,true);
   if(!rich.bytes.empty())return writeExport(rich);
  }
  return writeExport(exportCopy(store,id,Action::text,true));
 }catch(...){return {};}
}
// UI STA only. The shell supplies CF_HDROP without replacing the clipboard.
inline bool dragCardFile(HWND owner,const std::filesystem::path& path)noexcept{
 IShellItem* item=nullptr;
 if(path.empty()||FAILED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item))))return false;
 IDataObject* data=nullptr;
 auto hr=item->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&data));
 item->Release();
 if(FAILED(hr))return false;
 DWORD effect=0;
 hr=SHDoDragDrop(owner,data,nullptr,DROPEFFECT_COPY,&effect);
 data->Release();
 return hr==DRAGDROP_S_DROP&&effect==DROPEFFECT_COPY;
}
}
