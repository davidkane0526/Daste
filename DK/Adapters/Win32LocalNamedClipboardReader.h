#pragma once
#include "Win32StreamReserve.h"
#include "Win32ClipboardPayloadReader.h"
#include "Win32ClipboardPayloadWriter.h"
#include "Win32AutoCaptureHandoff.h"
#include <algorithm>
#include <array>
namespace dk::win32 {
// Local-only named capture for byte-backed formats. A strict reader remains
// the only path that can automatically publish portable sync data.
inline std::string localClipboardName(CLIPFORMAT id){
 switch(id){
 case CF_TEXT:return "CF_TEXT";case CF_OEMTEXT:return "CF_OEMTEXT";case CF_UNICODETEXT:return "CF_UNICODETEXT";
 case CF_SYLK:return "CF_SYLK";case CF_DIF:return "CF_DIF";case CF_TIFF:return "CF_TIFF";
 case CF_DIB:return "CF_DIB";case CF_DIBV5:return "CF_DIBV5";case CF_PENDATA:return "CF_PENDATA";
 case CF_RIFF:return "CF_RIFF";case CF_WAVE:return "CF_WAVE";case CF_HDROP:return "CF_HDROP";
 case CF_LOCALE:return "CF_LOCALE";case CF_DSPTEXT:return "CF_DSPTEXT";
 }
 if(id<0xc000)return {};
 wchar_t name[256]{};const int n=GetClipboardFormatNameW(id,name,256);
 if(n<=0||n>=256)return {};
 const int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,n,nullptr,0,nullptr,nullptr);
 if(size<=0)return {};
 std::string utf8(static_cast<std::size_t>(size),'\0');
 if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,n,utf8.data(),size,nullptr,nullptr)!=size)return {};
 return utf8;
}
class Win32LocalNamedClipboardReader final:public IClipboardPayloadReader{
 using Open=Win32ClipboardPayloadReader::Open;
 Open open_;bool tolerant_=false,snapshot_=false;
 template<class T> struct Release{void operator()(T* p)const noexcept{if(p)p->Release();}};
 struct Medium{STGMEDIUM value{};bool owns=false;~Medium(){if(owns)ReleaseStgMedium(&value);}};
 struct Format{FORMATETC value{};~Format(){CoTaskMemFree(value.ptd);}};
 static bool current(IClipboardCapturePort& port,const ClipboardCaptureToken& t,const std::atomic_bool* cancel)noexcept{
  return !(cancel&&cancel->load())&&port.validate(t)==ClipboardCaptureStatus::observed;
 }
public:
 explicit Win32LocalNamedClipboardReader(Open open=&OleGetClipboard,bool tolerant=false,bool snapshot=false):open_(open),tolerant_(tolerant&&!snapshot),snapshot_(snapshot){}
 ClipboardPayloadReadResult read(IClipboardCapturePort& port,const ClipboardCaptureToken& token,const std::atomic_bool* cancel)noexcept override{
  using S=ClipboardPayloadReadStatus;
  try{
   if(!current(port,token,cancel))return {S::stale,{}};
   if(!open_)return {S::unavailable,{}};
   // Ditto COleDataObjectEx::GetAvailableTypes uses EnumClipboardFormats
   // rather than OLE enumeration (which can omit CF_DIB and other formats).
   // Use the same native availability list for a real standalone clipboard;
   // injected IDataObject readers still use their explicit OLE enumeration.
   std::vector<CLIPFORMAT> nativeTypes;bool truncated=false;
   const bool nativeList=(tolerant_||snapshot_)&&open_==&OleGetClipboard;
   if(nativeList){
    if(!OpenClipboard(nullptr))return {S::unavailable,{}};
    {struct Close{~Close(){CloseClipboard();}} close;
     if(!current(port,token,cancel))return {S::stale,{}};
     UINT id=0;while((id=EnumClipboardFormats(id))!=0){
      if(id==CF_MAX||id>0xffff||clipboardInfrastructureFormat(id))continue;
      if(nativeTypes.size()>=localNamedFormatLimit){truncated=true;break;}
      nativeTypes.push_back(static_cast<CLIPFORMAT>(id));
     }
    }
    if(!current(port,token,cancel))return {S::stale,{}};
    // Prefer the description format, as Ditto does, without reading it twice.
    const auto unicode=std::find(nativeTypes.begin(),nativeTypes.end(),CF_UNICODETEXT);
    if(unicode!=nativeTypes.end())std::rotate(nativeTypes.begin(),unicode,unicode+1);
   }
   IDataObject* raw=nullptr;auto hr=open_(&raw);std::unique_ptr<IDataObject,Release<IDataObject>> object(raw);
   if(FAILED(hr)||!object)return {hr==E_ACCESSDENIED?S::permissionDenied:S::unavailable,{}};
   IEnumFORMATETC* e=nullptr;if(!nativeList)hr=object->EnumFormatEtc(DATADIR_GET,&e);std::unique_ptr<IEnumFORMATETC,Release<IEnumFORMATETC>> enumeration(e);
   if(!nativeList&&(FAILED(hr)||!enumeration))return {S::failed,{}};
   // EnumClipboardFormats can omit OLE-only formats and carries no
   // TYMED information. Inspect the provider's declarations so TYMED_ISTORAGE
   // compound objects are captured losslessly while unsupported TYMED_FILE fails closed.
   bool unsupportedMedium=false;
   std::vector<CLIPFORMAT> storageFormats,byteFormats;
   if(nativeList){
    IEnumFORMATETC* advertised=nullptr;
    const auto status=object->EnumFormatEtc(DATADIR_GET,&advertised);
    std::unique_ptr<IEnumFORMATETC,Release<IEnumFORMATETC>> formats(advertised);
    if(SUCCEEDED(status)&&formats){
     for(std::size_t i=0;i<=localNamedFormatLimit;++i){
      if(!current(port,token,cancel))return {S::stale,{}};
      Format item;ULONG count=0;
      const auto next=formats->Next(1,&item.value,&count);
      if(next==S_FALSE&&!count)break;
      if(next!=S_OK||count!=1||i==localNamedFormatLimit){truncated=true;break;}
      const auto& f=item.value;
      if(clipboardInfrastructureFormat(f.cfFormat))continue;
      if((f.tymed&(TYMED_HGLOBAL|TYMED_ISTREAM))&&f.dwAspect==DVASPECT_CONTENT&&f.lindex==-1&&!f.ptd){
       if(std::find(byteFormats.begin(),byteFormats.end(),f.cfFormat)==byteFormats.end())byteFormats.push_back(f.cfFormat);
      }
      if(f.tymed&TYMED_ISTORAGE){
       if(f.cfFormat>=0xc000&&!clipboardPrivacyMetadata(f.cfFormat)&&f.dwAspect==DVASPECT_CONTENT&&f.lindex==-1&&!f.ptd&&!storageStoredName(localClipboardName(f.cfFormat)).empty()){
        if(std::find(storageFormats.begin(),storageFormats.end(),f.cfFormat)==storageFormats.end())storageFormats.push_back(f.cfFormat);
        if(std::find(nativeTypes.begin(),nativeTypes.end(),f.cfFormat)==nativeTypes.end()){
         if(nativeTypes.size()>=localNamedFormatLimit){truncated=true;break;}
         nativeTypes.push_back(f.cfFormat);
        }
       }else if(!(f.tymed&(TYMED_HGLOBAL|TYMED_ISTREAM))||std::find(nativeTypes.begin(),nativeTypes.end(),f.cfFormat)==nativeTypes.end()){
        unsupportedMedium=true;break;
       }
      }
      if(f.tymed&TYMED_FILE){
       const bool covered=((f.tymed&(TYMED_HGLOBAL|TYMED_ISTREAM))&&std::find(nativeTypes.begin(),nativeTypes.end(),f.cfFormat)!=nativeTypes.end())||
                          std::find(storageFormats.begin(),storageFormats.end(),f.cfFormat)!=storageFormats.end();
       if(!covered){unsupportedMedium=true;break;}
      }
     }
    }
   }
   if(snapshot_&&(truncated||unsupportedMedium))return {S::unsupported,{}}; // Never replace a clipboard whose snapshot is incomplete.
   LocalNamedFormats named;std::vector<CLIPFORMAT> ids;std::size_t total=0;bool complete=false,hasVirtualContents=false,metadataOnly=false,partial=truncated||unsupportedMedium;
   for(std::size_t i=0;i<=localNamedFormatLimit;++i){
    if(!current(port,token,cancel))return {S::stale,{}};
    Format entry;ULONG fetched=0;
    if(nativeList){
     if(i>=nativeTypes.size()){complete=true;break;}
     const auto id=nativeTypes[i];
     const bool hasStorage=std::find(storageFormats.begin(),storageFormats.end(),id)!=storageFormats.end();
     const bool hasByte=std::find(byteFormats.begin(),byteFormats.end(),id)!=byteFormats.end();
     const DWORD wanted=gdiStoredName(id)?namedGdiMedium(id):(hasStorage&&!hasByte?static_cast<DWORD>(TYMED_ISTORAGE):static_cast<DWORD>(TYMED_HGLOBAL|TYMED_ISTREAM|(hasStorage?TYMED_ISTORAGE:0)));
     entry.value={id,nullptr,DVASPECT_CONTENT,-1,wanted};
     hr=S_OK;fetched=1;
    }else hr=enumeration->Next(1,&entry.value,&fetched);
    if(hr==S_FALSE&&!fetched){complete=true;break;}
    if(hr!=S_OK||fetched!=1||i==localNamedFormatLimit){if(tolerant_&&!named.empty()){partial=true;complete=true;break;}return {S::unsupported,{}};}
    auto& f=entry.value;
    // CF_OWNERDISPLAY is an owner-window rendering callback, not clipboard bytes.
    // Exclude the nonpersistent marker; never transfer its owner handle.
    if(f.cfFormat==CF_OWNERDISPLAY){if(snapshot_)return {S::unsupported,{}};continue;}
    if(tolerant_&&clipboardPrivacyMetadata(f.cfFormat)){metadataOnly=true;continue;}
    if(f.cfFormat==virtualContent()){if(f.ptd||f.dwAspect!=DVASPECT_CONTENT||!(f.tymed&(TYMED_ISTREAM|TYMED_HGLOBAL))){if(tolerant_){partial=true;continue;}return {S::unsupported,{}};}hasVirtualContents=true;continue;}
    if(std::find(ids.begin(),ids.end(),f.cfFormat)!=ids.end())continue;
    auto rawName=localClipboardName(f.cfFormat);
    auto name=rawName;
    if(auto typed=gdiStoredName(f.cfFormat))name=typed;
    if(f.cfFormat==virtualW())name=virtualDescriptorW;else if(f.cfFormat==virtualA())name=virtualDescriptorA;
    const bool allowStorage=!gdiStoredName(f.cfFormat)&&f.cfFormat!=virtualW()&&f.cfFormat!=virtualA()&&(f.tymed&TYMED_ISTORAGE)&&!storageStoredName(rawName).empty();
    const DWORD byteMask=gdiStoredName(f.cfFormat)?namedGdiMedium(f.cfFormat):static_cast<DWORD>(TYMED_HGLOBAL|TYMED_ISTREAM);
    const DWORD effectiveMask=(f.tymed&byteMask)|(allowStorage?static_cast<DWORD>(TYMED_ISTORAGE):0u);
    if(effectiveMask==TYMED_ISTORAGE)name=storageStoredName(rawName);
    // Fail closed rather than claim a partial original-format snapshot.
    if(name.empty()||(snapshot_?snapshotWriteFormat(name):localNamedWriteFormat(name))!=f.cfFormat||!effectiveMask||f.dwAspect!=DVASPECT_CONTENT||f.lindex!=-1||f.ptd){if(tolerant_){partial=true;continue;}return {S::unsupported,{}};}
    const auto budget=localNamedByteLimit-total;std::vector<std::uint8_t> bytes;
    if(effectiveMask==TYMED_ISTORAGE){
     hr=captureStorageFromObject(object.get(),f.cfFormat,budget,bytes);
     if(FAILED(hr)){
      if(tolerant_&&hr!=E_ACCESSDENIED){partial=true;continue;}
      return {hr==E_ACCESSDENIED?S::permissionDenied:hr==STG_E_MEDIUMFULL?S::tooLarge:S::failed,{}};
     }
     if(!current(port,token,cancel))return {S::stale,{}};
    }else{
     f.tymed&=byteMask;
     Medium medium;
     if(nativeList&&!gdiStoredName(f.cfFormat)){
      // Match Ditto's HGLOBAL-first, IStream fallback and bounded retry.
      const auto attempts=f.cfFormat==CF_UNICODETEXT||f.cfFormat==CF_TEXT?10u:2u;
      for(unsigned attempt=0;attempt<attempts;++attempt){
       FORMATETC request=f;request.tymed=TYMED_HGLOBAL;
       hr=object->GetData(&request,&medium.value);
       if(SUCCEEDED(hr)||hr==E_ACCESSDENIED)break;
       medium.value={};request.tymed=TYMED_ISTREAM;hr=object->GetData(&request,&medium.value);
       if(SUCCEEDED(hr)||hr==E_ACCESSDENIED)break;
       medium.value={};if(!current(port,token,cancel))return {S::stale,{}};
       if(attempt+1<attempts)Sleep(attempts==10?10:5);
      }
     }else hr=object->GetData(&f,&medium.value);
     if(FAILED(hr)&&allowStorage&&hr!=E_ACCESSDENIED){
      const auto storageName=storageStoredName(rawName);
      if(!storageName.empty()&&(snapshot_?snapshotWriteFormat(storageName):localNamedWriteFormat(storageName))==f.cfFormat){
       hr=captureStorageFromObject(object.get(),f.cfFormat,budget,bytes);
       if(SUCCEEDED(hr))name=storageName;
      }
     }
     if(FAILED(hr)){if(tolerant_&&hr!=E_ACCESSDENIED){partial=true;continue;}return {hr==E_ACCESSDENIED?S::permissionDenied:hr==STG_E_MEDIUMFULL?S::tooLarge:S::failed,{}};}
     if(bytes.empty())medium.owns=true;
     if(!current(port,token,cancel))return {S::stale,{}};
     if(!bytes.empty()){/* Structured storage fallback succeeded. */}
     else if(gdiStoredName(f.cfFormat)){
      if(!captureGdiBytes(f.cfFormat,medium.value,budget,bytes)){if(tolerant_){partial=true;continue;}return {S::unsupported,{}};}
     }else if(medium.value.tymed==TYMED_HGLOBAL){
      const auto h=medium.value.hGlobal;const auto size=GlobalSize(h);if(!h||!size||size>budget){if(tolerant_){partial=true;continue;}return {size>budget?S::tooLarge:S::failed,{}};}
      const auto* p=static_cast<const std::uint8_t*>(GlobalLock(h));if(!p){if(tolerant_){partial=true;continue;}return {S::failed,{}};}
      struct Unlock{HGLOBAL h;~Unlock(){GlobalUnlock(h);}} unlock{h};bytes.assign(p,p+size);
     }else if(medium.value.tymed==TYMED_ISTREAM){
      auto* stream=medium.value.pstm;LARGE_INTEGER zero{};if(!stream||FAILED(stream->Seek(zero,STREAM_SEEK_SET,nullptr))){if(tolerant_){partial=true;continue;}return {S::failed,{}};}
      reserveStreamRemainder(stream,bytes,budget);
      std::array<std::uint8_t,65536> buffer{};
      for(;;){
       if(!current(port,token,cancel))return {S::stale,{}};
       const auto remaining=budget-bytes.size();const auto wanted=static_cast<ULONG>(std::min<std::size_t>(remaining+1,buffer.size()));
       ULONG got=0;hr=stream->Read(buffer.data(),wanted,&got);if(FAILED(hr)||got>wanted||got>remaining){if(tolerant_){partial=true;bytes.clear();break;}return {got>remaining?S::tooLarge:S::failed,{}};}
       bytes.insert(bytes.end(),buffer.begin(),buffer.begin()+got);if(hr==S_FALSE||!got)break;
      }
     }else{if(tolerant_){partial=true;continue;}return {S::unsupported,{}};}
    }
    if(bytes.empty()){if(tolerant_){partial=true;continue;}return {S::failed,{}};}
    total+=bytes.size();ids.push_back(f.cfFormat);named.push_back({std::move(name),std::move(bytes)});
   }
   if(!complete||!current(port,token,cancel))return {S::unsupported,{}};
   std::vector<std::optional<std::uint64_t>> sizes,other;
   auto virtualRead=[&]()->S{
   for(const auto& f:named){
    if(f.name==virtualDescriptorW&&!virtualSizes<FILEDESCRIPTORW>(f.bytes,sizes))return S::unsupported;
    if(f.name==virtualDescriptorA&&!virtualSizes<FILEDESCRIPTORA>(f.bytes,other))return S::unsupported;
   }
   if(sizes.empty())sizes=other;
   if(hasVirtualContents!=!sizes.empty()||(!other.empty()&&other.size()!=sizes.size()))return S::unsupported;
   for(std::size_t i=0;i<sizes.size();++i){
    if(!current(port,token,cancel))return S::stale;
    if(named.size()>=localNamedFormatLimit||total>=localNamedByteLimit)return S::tooLarge;
    FORMATETC f{virtualContent(),nullptr,DVASPECT_CONTENT,static_cast<LONG>(i),TYMED_ISTREAM|TYMED_HGLOBAL};
    Medium medium;hr=object->GetData(&f,&medium.value);if(FAILED(hr))return S::unsupported;medium.owns=true;
    std::vector<std::uint8_t> bytes{1};const auto budget=localNamedByteLimit-total;
    if(medium.value.tymed==TYMED_HGLOBAL){
     const auto h=medium.value.hGlobal;const auto n=GlobalSize(h);if(!h||!n||n>budget-1)return S::unsupported;
     const auto* p=static_cast<const std::uint8_t*>(GlobalLock(h));if(!p)return S::failed;
     struct Unlock{HGLOBAL h;~Unlock(){GlobalUnlock(h);}} unlock{h};bytes.reserve(n+1);bytes.insert(bytes.end(),p,p+n);
    }else if(medium.value.tymed==TYMED_ISTREAM){
     auto* stream=medium.value.pstm;LARGE_INTEGER zero{};if(!stream||FAILED(stream->Seek(zero,STREAM_SEEK_SET,nullptr)))return S::failed;
     reserveStreamRemainder(stream,bytes,budget-1);
     std::array<std::uint8_t,65536> buffer{};
     for(;;){
      if(!current(port,token,cancel))return S::stale;
      const auto remaining=budget-bytes.size();const auto wanted=static_cast<ULONG>(std::min<std::size_t>(remaining+1,buffer.size()));
      ULONG got=0;hr=stream->Read(buffer.data(),wanted,&got);if(FAILED(hr)||got>wanted)return S::failed;if(got>remaining)return S::tooLarge;
      bytes.insert(bytes.end(),buffer.begin(),buffer.begin()+got);if(hr==S_FALSE||!got)break;
     }
    }else return S::unsupported;
    total+=bytes.size();named.push_back({virtualContentName(static_cast<LONG>(i)),std::move(bytes)});
   }
   if(!current(port,token,cancel))return S::stale;
   return validateVirtualFiles(named)?S::ok:S::unsupported;
   };
   const auto virtualStatus=virtualRead();
   if(virtualStatus!=S::ok){
    if(!tolerant_||virtualStatus==S::stale)return {virtualStatus,{}};
    partial=true;sizes.clear();
    for(std::size_t i=named.size();i>0;--i){const auto& name=named[i-1].name;if(name==virtualDescriptorW||name==virtualDescriptorA||virtualIndex(name)){named.erase(named.begin()+i-1);if(i-1<ids.size())ids.erase(ids.begin()+i-1);}}
   }
   if(!validLocalNamedFormats(named))return {S::unsupported,{}};
   if(snapshot_){
    // No projection, history write, or sync. Every explicit privacy marker
    // must have been enumerated and copied, even if OLE did not advertise it.
    for(auto name:restoreMetadataNames){
     const auto id=RegisterClipboardFormatW(name);
     if(!id|| (IsClipboardFormatAvailable(id)&&std::find(ids.begin(),ids.end(),id)==ids.end()))return {S::unsupported,{}};
    }
    return {S::ok,{},std::move(named),false,true};
   }
   ClipboardPayload preview;bool eligible=sizes.empty()&&!partial&&!metadataOnly;DWORD cp=0;
   for(std::size_t i=0;i<ids.size();++i)if(ids[i]==CF_LOCALE&&named[i].bytes.size()==sizeof(LCID)){LCID locale=0;std::memcpy(&locale,named[i].bytes.data(),sizeof(locale));GetLocaleInfoW(locale,LOCALE_IDEFAULTANSICODEPAGE|LOCALE_RETURN_NUMBER,reinterpret_cast<LPWSTR>(&cp),sizeof(cp)/sizeof(wchar_t));}
   for(std::size_t i=0;i<ids.size();++i){
    if(ids[i]==CF_LOCALE)continue;
    auto map=mapClipboardFormat(ids[i]);if(!map){if(ids[i]!=CF_OEMTEXT)eligible=false;continue;}
    if(map->format==ClipboardFormatId::ansiText)map->codePage=cp;
    const auto& bytes=named[i].bytes;
    if(preview.addCopy(map->format,bytes.data(),bytes.size(),map->encoding,map->codePage)!=ClipboardPayloadStatus::ok)eligible=false;
   }
   return {S::ok,std::move(preview),std::move(named),eligible,partial||metadataOnly,partial};
  }catch(...){return {S::failed,{}};}
 }
};
// Direct Win32 fallback for applications with non-enumerable or temporarily
// broken OLE data objects. Only known byte-backed formats are recovered;
// never invent a clipboard handle or widen the automatic sync envelope.
inline ClipboardPayloadReadResult readDirectLocalClipboard(IClipboardCapturePort& port,const ClipboardCaptureToken& token,const std::atomic_bool* cancel)noexcept{
 using S=ClipboardPayloadReadStatus;
 try{
  if(cancel&&cancel->load())return {S::cancelled,{}};
  if(port.validate(token)!=ClipboardCaptureStatus::observed)return {S::stale,{}};
  if(!OpenClipboard(nullptr))return {S::unavailable,{}};
  struct Close{~Close(){CloseClipboard();}} close;
  if(port.validate(token)!=ClipboardCaptureStatus::observed)return {S::stale,{}};
  ClipboardPayload preview;LocalNamedFormats named;std::size_t total=0;
  // Prefer Unicode and file paths before optional rich companions.
  std::vector<UINT> formats{CF_UNICODETEXT,CF_HDROP,RegisterClipboardFormatW(L"PNG"),CF_DIB,CF_DIBV5,CF_TEXT,RegisterClipboardFormatW(L"Rich Text Format"),RegisterClipboardFormatW(L"HTML Format"),CF_OEMTEXT,CF_LOCALE};
  UINT id=0;while((id=EnumClipboardFormats(id))!=0&&formats.size()<localNamedFormatLimit){
   if(id>0xffff||clipboardInfrastructureFormat(id)||gdiStoredName(static_cast<CLIPFORMAT>(id))||id==virtualW()||id==virtualA()||id==virtualContent()||clipboardPrivacyMetadata(id))continue;
   if(localClipboardName(static_cast<CLIPFORMAT>(id)).empty())continue;
   if(std::find(formats.begin(),formats.end(),id)==formats.end())formats.push_back(id);
  }
  DWORD cp=0;
  if(IsClipboardFormatAvailable(CF_LOCALE)){const auto h=GetClipboardData(CF_LOCALE);if(h&&GlobalSize(h)>=sizeof(LCID)){auto p=static_cast<const LCID*>(GlobalLock(h));if(p){LCID locale=*p;GlobalUnlock(h);GetLocaleInfoW(locale,LOCALE_IDEFAULTANSICODEPAGE|LOCALE_RETURN_NUMBER,reinterpret_cast<LPWSTR>(&cp),sizeof(cp)/sizeof(wchar_t));}}}
  for(const auto format:formats){
   if(cancel&&cancel->load())return {S::cancelled,{}};
   if(!format||!IsClipboardFormatAvailable(format)||clipboardPrivacyMetadata(format)||format==RegisterClipboardFormatW(L"Clipboard Viewer Ignore"))continue;
   auto h=GetClipboardData(format);if(!h)continue;
   const auto n=GlobalSize(h);if(!n||n>localNamedByteLimit-total)continue;
   auto p=static_cast<const std::uint8_t*>(GlobalLock(h));if(!p)continue;
   struct Unlock{HGLOBAL h;~Unlock(){GlobalUnlock(h);}} unlock{h};
   auto name=localClipboardName(static_cast<CLIPFORMAT>(format));if(name.empty())continue;
   std::vector<std::uint8_t> bytes(p,p+n);
   if(auto map=mapClipboardFormat(static_cast<CLIPFORMAT>(format))){if(map->format==ClipboardFormatId::ansiText)map->codePage=cp;preview.addCopy(map->format,bytes.data(),bytes.size(),map->encoding,map->codePage);}
   total+=n;named.push_back({std::move(name),std::move(bytes)});
  }
  if(port.validate(token)!=ClipboardCaptureStatus::observed)return {S::stale,{}};
  if(named.empty()||!validLocalNamedFormats(named))return {S::noFormats,{}};
  return {S::ok,std::move(preview),std::move(named),false,true,true};
 }catch(...){return {S::failed,{}};}
}
// Strict successful observations keep the old capture/sync semantics.
// Fallback requires explicit local rich-format consent and an unchanged token.
class Win32ExtendedClipboardReader final:public IClipboardPayloadReader{
 Win32ClipboardPayloadReader strict_;
 Win32LocalNamedClipboardReader named_;
 Win32ClipboardPayloadReader fallback_;bool tolerant_=false;
 std::uint64_t busyGeneration_=0;unsigned busyReads_=0;
public:
 // Reads of one clipboard generation that may find it busy before the
 // direct fallback runs. That fallback keeps the clipboard open while the
 // owner renders every format, so using it while the owner is still
 // writing is exactly what makes the owner's own next OpenClipboard fail.
 static constexpr unsigned busyReadsBeforeDirect=2;
 explicit Win32ExtendedClipboardReader(Win32ClipboardPayloadReader::Open open=&OleGetClipboard,bool tolerant=false):strict_(open,true),named_(open,tolerant),fallback_(open,false,true),tolerant_(tolerant){}
 ClipboardPayloadReadResult read(IClipboardCapturePort& p,const ClipboardCaptureToken& t,const std::atomic_bool* cancel)noexcept override{
  if(tolerant_){
   auto r=named_.read(p,t,cancel);
   if(r.status==ClipboardPayloadReadStatus::ok||r.status==ClipboardPayloadReadStatus::stale||r.status==ClipboardPayloadReadStatus::cancelled||r.status==ClipboardPayloadReadStatus::permissionDenied)return r;
   // Busy: the owner (or another program) has the clipboard open. Let the
   // capture session try again later; fall back only once it stays busy.
   if(r.status==ClipboardPayloadReadStatus::unavailable){
    if(busyGeneration_!=t.generation){busyGeneration_=t.generation;busyReads_=0;}
    if(++busyReads_<=busyReadsBeforeDirect)return r;
   }
   auto basic=fallback_.read(p,t,cancel);
   // A reduced representation must never enter automatic sync.
   if(basic.status==ClipboardPayloadReadStatus::ok){
    basic.localOnly=true;basic.partial=true;
    for(const auto& f:basic.payload.formats()){
     const char* name=nullptr;switch(f.format){
     case ClipboardFormatId::unicodeText:name="CF_UNICODETEXT";break;case ClipboardFormatId::ansiText:name="CF_TEXT";break;
     case ClipboardFormatId::richText:name="Rich Text Format";break;case ClipboardFormatId::html:name="HTML Format";break;
     case ClipboardFormatId::png:name="PNG";break;case ClipboardFormatId::dib:name="CF_DIB";break;
     case ClipboardFormatId::dibV5:name="CF_DIBV5";break;case ClipboardFormatId::fileDrop:name="CF_HDROP";break;
     }
     if(name)basic.named.push_back({name,f.bytes});
    }
   }
   if(basic.status==ClipboardPayloadReadStatus::ok||basic.status==ClipboardPayloadReadStatus::stale||basic.status==ClipboardPayloadReadStatus::cancelled||basic.status==ClipboardPayloadReadStatus::permissionDenied)return basic;
   return readDirectLocalClipboard(p,t,cancel);
  }
  auto r=strict_.read(p,t,cancel);
  if(r.status==ClipboardPayloadReadStatus::unsupported||r.status==ClipboardPayloadReadStatus::tooLarge||r.status==ClipboardPayloadReadStatus::noFormats||(r.status==ClipboardPayloadReadStatus::ok&&r.payload.contains(ClipboardFormatId::ansiText)))
   return named_.read(p,t,cancel);
  return r;
 }
};
}
