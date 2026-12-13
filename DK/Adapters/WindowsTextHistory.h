#pragma once
#include "../Sync/PayloadOutbox.h"
#include "../Core/TextModel.h"
#include "../Sync/WindowsIdentity.h"
#include "RichHistoryPolicy.h"
#include "SqliteWrite.h"
#ifndef DASTE_NATIVE_BACKEND_ONLY
#include "ReceivedTextHistory.h"
#endif
#include "../Services/AutoCapturePolicy.h"
#include <climits>
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment(lib,"windowscodecs.lib")

namespace dk::sync::win {
// Hold an existing ordinary local file open for the worker's lifetime. Refuse
// aliases and reparse-point final components, missing files and remote volumes.
class HistoryFile {
 HANDLE h_=INVALID_HANDLE_VALUE;
 std::string identity_,path_;
public:
 explicit HistoryFile(const std::wstring& path){
  if(path.empty()||path.size()>32760||path.find(L'\0')!=std::wstring::npos)return;
  wchar_t volume[MAX_PATH]{};
  if(!GetVolumePathNameW(path.c_str(),volume,MAX_PATH)||GetDriveTypeW(volume)!=DRIVE_FIXED)return;
  HANDLE h=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
                      nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
  if(h==INVALID_HANDLE_VALUE)return;
  struct Guard{HANDLE h;~Guard(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}} guard{h};
  BY_HANDLE_FILE_INFORMATION info{};
  if(!GetFileInformationByHandle(h,&info)||info.nNumberOfLinks!=1||
     (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return;
  std::wstring finalPath(32768,L'\0');
  const auto n=GetFinalPathNameByHandleW(h,finalPath.data(),static_cast<DWORD>(finalPath.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
  if(!n||n>=finalPath.size())return;
  finalPath.resize(n);
  if(finalPath.rfind(L"\\\\?\\",0)==0)finalPath.erase(0,4);
  if(finalPath.size()<3||finalPath[1]!=L':'||finalPath[2]!=L'\\')return;
  const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,finalPath.data(),static_cast<int>(finalPath.size()),nullptr,0,nullptr,nullptr);
  if(bytes<=0)return;
  path_.resize(bytes);
  if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,finalPath.data(),static_cast<int>(finalPath.size()),path_.data(),bytes,nullptr,nullptr)!=bytes){path_.clear();return;}
  identity_=std::to_string(info.dwVolumeSerialNumber)+":"+std::to_string(info.nFileIndexHigh)+":"+std::to_string(info.nFileIndexLow);
  h_=h;guard.h=INVALID_HANDLE_VALUE;
 }
 ~HistoryFile(){if(h_!=INVALID_HANDLE_VALUE)CloseHandle(h_);}
 HistoryFile(const HistoryFile&)=delete;
 HistoryFile& operator=(const HistoryFile&)=delete;
 explicit operator bool()const noexcept{return h_!=INVALID_HANDLE_VALUE;}
 const std::string& identity()const noexcept{return identity_;}
 const std::string& path()const noexcept{return path_;}
};
using HistoryDb=std::unique_ptr<sqlite3,decltype(&sqlite3_close)>;
 #ifndef DASTE_NATIVE_BACKEND_ONLY
inline HistoryDb openTextHistory(const HistoryFile& file){
 HistoryDb db(nullptr,sqlite3_close);
 if(!file)return db;
 sqlite3* raw=nullptr;
 const int rc=sqlite3_open_v2(file.path().c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOMUTEX,nullptr);
 db.reset(raw);if(rc!=SQLITE_OK){db.reset();return db;}
 sqlite3_busy_timeout(raw,1500);
 try{
  using namespace dk::sqlite_write;
  for(const auto* sql:{
    "SELECT lID,lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,globalShortCut,lastPasteDate,stickyClipOrder,stickyClipGroupOrder,MoveToGroupShortCut,GlobalMoveToGroupShortCut FROM Main LIMIT 0",
    "SELECT lID,lParentID,strClipBoardFormat,ooData FROM Data LIMIT 0",
    "SELECT lID,TypeText FROM Types LIMIT 0",
    "SELECT lID,lClipID,lCopyBuffer FROM CopyBuffers LIMIT 0",
    "SELECT clipID,modifiedDate FROM MainDeletes LIMIT 0"}){
   auto q=prepare(raw,sql);require(sqlite3_step(q.get())==SQLITE_DONE);
  }
  // Require a durable journal mode; don't change the running host's mode.
  auto mode=prepare(raw,"PRAGMA journal_mode");require(sqlite3_step(mode.get())==SQLITE_ROW);
  const auto* p=sqlite3_column_text(mode.get(),0);require(p!=nullptr);
  const std::string journal(reinterpret_cast<const char*>(p));
  require(journal!="off"&&journal!="memory");mode.reset();
  require(sqlite3_exec(raw,"PRAGMA synchronous=FULL;PRAGMA trusted_schema=OFF;",nullptr,nullptr,nullptr)==SQLITE_OK);
 }catch(...){db.reset();}
 return db;
}
 #endif
// Pin one sidecar to one physical history file before any transfer. A profile
// replacement requires explicit future rebind; never silently reuse clip IDs.
inline bool bindTextHistory(sqlite3* sidecar,const HistoryFile& file){
 using namespace dk::sqlite_write;
 if(!sidecar||!file||!sqlite3_get_autocommit(sidecar))return false;
 if(sqlite3_exec(sidecar,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)!=SQLITE_OK)return false;
 try{
  require(sqlite3_exec(sidecar,"CREATE TABLE IF NOT EXISTS dk_text_history_binding(singleton INTEGER PRIMARY KEY CHECK(singleton=1),file_identity TEXT NOT NULL)",nullptr,nullptr,nullptr)==SQLITE_OK);
  auto q=prepare(sidecar,"INSERT OR IGNORE INTO dk_text_history_binding VALUES(1,?)");
  require(sqlite3_bind_text(q.get(),1,file.identity().c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK);
  require(sqlite3_step(q.get())==SQLITE_DONE);q.reset();
  auto check=prepare(sidecar,"SELECT 1 FROM dk_text_history_binding WHERE singleton=1 AND file_identity=?");
  require(sqlite3_bind_text(check.get(),1,file.identity().c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK);
  require(sqlite3_step(check.get())==SQLITE_ROW);check.reset();
  require(sqlite3_exec(sidecar,"COMMIT",nullptr,nullptr,nullptr)==SQLITE_OK);return true;
 }catch(...){sqlite3_exec(sidecar,"ROLLBACK",nullptr,nullptr,nullptr);return false;}
}
inline bool matchesTextHistoryBinding(sqlite3* sidecar,const HistoryFile& file){
 if(!sidecar||!file)return false;
 try{
  auto q=dk::sqlite_write::prepare(sidecar,"SELECT 1 FROM dk_text_history_binding WHERE singleton=1 AND file_identity=?");
  return sqlite3_bind_text(q.get(),1,file.identity().c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK&&sqlite3_step(q.get())==SQLITE_ROW;
 }catch(...){return false;}
}
// Decode every PNG pixel on the owning worker before history insertion.
// The structural admission policy bounds dimensions and compressed bytes.
inline bool decodeHistoryPng(const wire::Bytes& b){
 if(!rich_validation::png(b))return false;
 const HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);if(FAILED(hr))return false;
 struct End{~End(){CoUninitialize();}} end;
 using Microsoft::WRL::ComPtr;
 ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;ComPtr<IWICBitmapDecoder> decoder;
 ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICFormatConverter> converter;
 if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())))||
    FAILED(factory->CreateStream(stream.GetAddressOf()))||
    FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(b.data()),static_cast<DWORD>(b.size())))||
    FAILED(factory->CreateDecoder(GUID_ContainerFormatPng,nullptr,decoder.GetAddressOf()))||
    FAILED(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand)))return false;
 UINT frames=0,w=0,h=0;
 if(FAILED(decoder->GetFrameCount(&frames))||frames!=1||FAILED(decoder->GetFrame(0,frame.GetAddressOf()))||
    FAILED(frame->GetSize(&w,&h))||w!=rich_validation::be(b,16)||h!=rich_validation::be(b,20)||
    !rich_validation::dimensions(w,h))return false;
 if(FAILED(factory->CreateFormatConverter(converter.GetAddressOf()))||
    FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
 std::vector<BYTE> pixels(std::size_t(w)*h*4);
 return SUCCEEDED(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(pixels.size()),pixels.data()));
}
// Explicitly selected single-format snapshot. Refuse imported IDs, changed CRC,
// groups, mixed formats, invalid UTF-16 and unknown provenance from this importer.
 #ifndef DASTE_NATIVE_BACKEND_ONLY
inline std::optional<ClipboardPayload> selectedText(sqlite3* history,std::int64_t id,std::int64_t expectedCrc,bool rich=false,bool automatic=false,bool images=false,bool automaticRich=false){
 using namespace dk::sqlite_write;
 if(!history||id<=0||id>INT_MAX||!sqlite3_get_autocommit(history))return {};
 if(sqlite3_exec(history,"BEGIN",nullptr,nullptr,nullptr)!=SQLITE_OK)return {};
 struct End{sqlite3* db;~End(){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);}} end{history};
 try{
  for(const auto* table:{"daste_received_text_v1","daste_received_payload_v2"}){
   auto has=prepare(history,"SELECT 1 FROM sqlite_master WHERE type='table' AND name=?");
   require(sqlite3_bind_text(has.get(),1,table,-1,SQLITE_STATIC)==SQLITE_OK);
   const auto rc=sqlite3_step(has.get());require(rc==SQLITE_ROW||rc==SQLITE_DONE);has.reset();
   if(rc==SQLITE_ROW){
    auto remote=prepare(history,(std::string("SELECT 1 FROM ")+table+" WHERE local_clip_id=? LIMIT 1").c_str());
    integer(remote.get(),1,id);if(sqlite3_step(remote.get())!=SQLITE_DONE)return {};
   }
  }
  if(rich||automatic){
   auto q=prepare(history,"SELECT d.strClipBoardFormat,d.ooData FROM Main m JOIN Data d ON d.lParentID=m.lID WHERE m.lID=?1 AND m.CRC=?2 AND m.bIsGroup=0 ORDER BY d.lID");
   integer(q.get(),1,id);integer(q.get(),2,expectedCrc);
   ClipboardPayload payload;int rc=SQLITE_OK;
   while((rc=sqlite3_step(q.get()))==SQLITE_ROW){
    const auto* name=sqlite3_column_text(q.get(),0);
    if(!name||sqlite3_column_type(q.get(),1)!=SQLITE_BLOB)return {};
    const std::string_view fmt(reinterpret_cast<const char*>(name),sqlite3_column_bytes(q.get(),0));
    if(automatic&&fmt=="CF_LOCALE")continue;
    std::optional<ClipboardFormatId> format;
    for(auto candidate:{ClipboardFormatId::unicodeText,ClipboardFormatId::dib,ClipboardFormatId::png,ClipboardFormatId::html,ClipboardFormatId::richText})
     if(fmt==nativeHistoryFormat(candidate)){format=candidate;break;}
    if(automatic&&fmt=="CF_TEXT")format=ClipboardFormatId::ansiText;
    if(automatic&&fmt=="CF_DIBV5")format=ClipboardFormatId::dibV5;
    if(!format)return {};
    const auto n=sqlite3_column_bytes(q.get(),1);
    const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),1));
    if(n<=0||!p||payload.addCopy(*format,p,n)!=ClipboardPayloadStatus::ok)return {};
   }
   if(automatic){
    if(rc!=SQLITE_DONE)return {};
    auto projected=projectAutoPayload(payload,images,automaticRich);
    if(!projected||!safeHistoryPayload(*projected,decodeHistoryPng))return {};
    return projected;
   }
   // Pure Unicode keeps the original TextV1 identity/protocol. Do not switch
   // an existing pending text event between protocols.
   if(rc!=SQLITE_DONE||payload.empty()||(payload.formatCount()==1&&payload.contains(ClipboardFormatId::unicodeText))||
      !safeHistoryPayload(payload,decodeHistoryPng))return {};
   const auto envelope=encodeClip(payload);if(!envelope||envelope->size()>wire::maxPayload)return {};
   return payload;
  }
  auto q=prepare(history,"SELECT d.ooData FROM Main m JOIN Data d ON d.lParentID=m.lID WHERE m.lID=?1 AND m.CRC=?2 AND m.bIsGroup=0 AND d.strClipBoardFormat='CF_UNICODETEXT' AND typeof(d.ooData)='blob' AND length(d.ooData) BETWEEN 4 AND 1048576 AND (SELECT count(*) FROM Data WHERE lParentID=m.lID)=1");
  integer(q.get(),1,id);integer(q.get(),2,expectedCrc);
  if(sqlite3_step(q.get())!=SQLITE_ROW)return {};
  const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),0));
  const int n=sqlite3_column_bytes(q.get(),0);
  if(!p||n<4||n>static_cast<int>(core::textLimit)||!core::validText(std::span<const std::uint8_t>(p,n)))return {};
  ClipboardPayload payload;
  if(payload.addCopy(ClipboardFormatId::unicodeText,p,n)!=ClipboardPayloadStatus::ok)return {};
  return payload;
 }catch(...){return {};}
}
 #endif
inline std::optional<std::string> queueSelectedText(sqlite3* sidecar,const PayloadProtector& protector,
 const ClipboardPayload& payload,std::int64_t id,const core::DeviceIdentity& local,const core::DeviceIdentity& peer){
 using namespace dk::sqlite_write;
 const auto encoded=encodeClip(payload);if(!encoded)return {};
 // Retry only an existing snapshot with the same current bytes and exact
 // selected clip/peer, never send a different queued item by accident.
 auto q=prepare(sidecar,"SELECT e.event_uuid,b.envelope FROM dk_clip_metadata m JOIN dk_sync_events e ON e.object_uuid=m.clip_uuid JOIN dk_payload_blobs b ON b.event_uuid=e.event_uuid JOIN dk_payload_outbox o ON o.event_uuid=e.event_uuid WHERE m.local_clip_id=?1 AND m.origin_device_id=?2 AND o.peer_id=?3 AND o.peer_pin=?4 AND e.origin_device_id=?2 AND e.event_type=4");
 integer(q.get(),1,id);
 auto bind=[&](int i,const std::string& s){require(sqlite3_bind_text(q.get(),i,s.c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK);};
 bind(2,local.id);bind(3,peer.id);bind(4,peer.pin);
 const auto rc=sqlite3_step(q.get());
 if(rc==SQLITE_ROW){
  const auto* e=sqlite3_column_text(q.get(),0);const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),1));
  const auto n=sqlite3_column_bytes(q.get(),1);
  if(!e||!p||n<=0||n>static_cast<int>(PayloadOutbox::storedPayloadLimit))return {};
  const std::string event(reinterpret_cast<const char*>(e));
  const auto old=protector.unprotect(std::vector<std::uint8_t>(p,p+n));
  return core::validWireId(event)&&old&&*old==*encoded?std::optional<std::string>(event):std::nullopt;
 }
 require(rc==SQLITE_DONE);q.reset();
 const auto event=randomId(),object=randomId();if(!event||!object)return {};
 if(!PayloadOutbox(sidecar,protector).enqueue({*event,local.id,*object,peer,true,true,true,id},payload))return {};
 return event;
}
}
