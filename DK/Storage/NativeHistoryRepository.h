#pragma once
#include "NativeHistoryStore.h"
#include "HistoryViewRepository.h"
#include "HistorySearch.h"
#include "PinnedOrderStore.h"
#include "../Core/TextModel.h"
#include "../UI/Renderer/DibThumbnail.h"
#include "../UI/Renderer/PngThumbnail.h"
#include "../UI/Renderer/SafeTextRtf.h"
#include <ctime>
#include <atomic>
#include <unordered_map>
#include "../UI/Renderer/OwnerIcon.h"
#ifdef _WIN32
#include "../UI/Renderer/WindowsOwnerIcon.h"
#include "../UI/Renderer/WindowsOwnerName.h"
#include "../UI/Renderer/WindowsAppNames.h"
#include "../Adapters/Win32MetafileThumbnail.h"
#include "../Adapters/Win32ExtendedHdrPixels.h"
#endif
namespace dk {
// Card preview edge in pixels for the panel's current card size and DPI, with
// headroom. The UI sets it before each page query. It only lowers the first
// budget tier (512): card previews are never decoded larger than they draw.
inline std::atomic<unsigned> cardPreviewEdge{512};
inline unsigned cardPreviewTier(std::size_t remaining)noexcept{
 const unsigned top=(std::min)(512u,(std::max)(160u,cardPreviewEdge.load(std::memory_order_relaxed)));
 return remaining>=4*1024*1024?top:remaining>=2*1024*1024?(std::min)(top,320u):160u;
}
// Independent repository; no vendor table names. One worker owns the
// connection, read snapshots and mutations. Unsupported edits fail closed.
class NativeHistoryRepository final:public IHistoryViewRepository{
 NativeHistoryStore store_;
 const std::atomic_bool* cancelled_=nullptr;
 std::unordered_map<std::string,std::shared_ptr<const Thumbnail>> icons_;
 std::unordered_map<std::string,std::string> names_,registered_;
 static std::string ownerName(std::string source){
  if(source.rfind("sync:",0)==0){
   source.erase(0,5);
   for(unsigned char c:source)if(c<32||c==127)return {};
   return source.empty()?std::string{}:("Sync · "+source);
  }
  if(source=="local:unknown")return "来源未知";
  const bool iphone=source.rfind("iphone:",0)==0,phone=iphone||source.rfind("android:",0)==0;
  if(!phone&&source.rfind("win32:",0)!=0)return {};
  source.erase(0,iphone?7:phone?8:6);if(source.empty())return {};
  if(source.front()=='%'){std::string decoded;auto digit=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};for(std::size_t i=0;i<source.size();i+=3){if(i+2>=source.size()||source[i]!='%'||digit(source[i+1])<0||digit(source[i+2])<0)return {};decoded.push_back(static_cast<char>(digit(source[i+1])*16+digit(source[i+2])));}source=std::move(decoded);}
  for(unsigned char c:source)if(c<32||c==127||c=='/'||c==92||(c==':'&&!phone))return {};
  return iphone?"iPhone · "+source:phone?"Android · "+source:source;
 }
 std::shared_ptr<const Thumbnail> applicationIcon(const std::string& source,const std::string& name){
  if(name.empty()||source=="local:unknown"||source.rfind("sync:",0)==0||source.rfind("iphone:",0)==0||source.rfind("android:",0)==0)return {};auto it=icons_.find(source);if(it!=icons_.end())return it->second;
  Thumbnail image;try{auto q=sqlite_write::prepare(db(),"SELECT pixels FROM native_source_icons WHERE source=?");S::text(q.get(),1,source);if(sqlite3_step(q.get())==SQLITE_ROW)image=sharedOwnerIcon(static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),0)),sqlite3_column_bytes(q.get(),0));}catch(...){}
#ifdef _WIN32
  if(image.bgra.empty())image=registeredOwnerIcon(name);
#endif
  std::shared_ptr<const Thumbnail> result;if(!image.bgra.empty())result=std::make_shared<const Thumbnail>(std::move(image));if(result)icons_.emplace(source,result);return result;
 }
 // The name recorded at capture (resolved from the full program path), else
 // the name Windows shows for this file name (Start menu, installed
 // programs), else the file's own description through App Paths. Empty means
 // the card shows the file name instead.
 std::string applicationName(const std::string& source,const std::string& name){
  if(name.empty()||source.rfind("win32:",0)!=0)return {};
#ifdef _WIN32
  // Older captures may already contain a folder shortcut's misleading name.
  if(_stricmp(name.c_str(),"explorer.exe")==0){
   const auto label=explorerDisplayName();
   const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,label.data(),static_cast<int>(label.size()),nullptr,0,nullptr,nullptr);
   if(n>0){std::string utf(n,'\0');if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,label.data(),static_cast<int>(label.size()),utf.data(),n,nullptr,nullptr))return utf;}
  }
#endif
  auto it=names_.find(source);if(it!=names_.end())return it->second;
  std::string label;try{auto q=sqlite_write::prepare(db(),"SELECT name FROM native_app_names WHERE source=?");S::text(q.get(),1,source);if(sqlite3_step(q.get())==SQLITE_ROW)label=S::columnText(q.get(),0);}catch(...){}
#ifdef _WIN32
  bool settled=true;
  if(label.empty()){if(auto known=registered_.find(name);known!=registered_.end()){label=known->second;}else try{
   int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),nullptr,0);
   if(n>0&&n<=128){std::wstring exe(n,L'\0');if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),exe.data(),n)){
    std::wstring wideName;
    if(auto index=dk::appnames::Catalog::get().current())wideName=dk::appnames::nameForFile(*index,exe);else settled=false;
    if(wideName.empty())wideName=registeredOwnerName(exe);
    int m=wideName.empty()?0:WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wideName.data(),static_cast<int>(wideName.size()),nullptr,0,nullptr,nullptr);
    if(m>0&&m<=256){label.resize(m);if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wideName.data(),static_cast<int>(wideName.size()),label.data(),m,nullptr,nullptr))label.clear();}
   }}
   // Until the shell's names are read, do not remember a fallback.
   if(settled){if(registered_.size()>=512)registered_.clear();registered_.emplace(name,label);}
  }catch(...){label.clear();}}
#endif
  for(unsigned char c:label)if(c<32||c==127){label.clear();break;}
  if(names_.size()>=512)names_.clear();names_.emplace(source,label);return label;
 }
 using S=NativeHistoryStore;
 sqlite3* db()const{return store_.db_.get();}
 static constexpr double unpinned=-2147483647.;
 static std::string_view revisionName(ClipboardFormatId f){
  switch(f){case ClipboardFormatId::unicodeText:return "CF_UNICODETEXT";case ClipboardFormatId::ansiText:return "CF_TEXT";case ClipboardFormatId::richText:return "Rich Text Format";default:return {};}
 }
 Thumbnail thumbnail(const ClipboardPayload& p,unsigned edge,bool retainHdr=false)const{
#ifdef _WIN32
  if(auto* item=p.find(ClipboardFormatId::png)){auto image=pngThumbnail(item->bytes.data(),item->bytes.size(),edge,cancelled_,0,retainHdr);if(image.width)return image;}
#endif
  for(auto f:{ClipboardFormatId::dib,ClipboardFormatId::dibV5})if(auto* item=p.find(f)){auto image=dibThumbnail(item->bytes.data(),item->bytes.size(),edge,cancelled_);if(image.width)return image;}
  return {};
 }
 // Fetch only presentation data on the repository worker. Large archive
 // images can exceed the portable clipboard payload budget.
 Thumbnail imagePreview(ClipId id,unsigned edge,bool hasEnvelope,const ClipboardPayload* loaded=nullptr){
  auto q=archive_image::candidates(db(),id);
  Thumbnail pngFallback;
  while(!thumbnailCancelled(cancelled_)&&sqlite3_step(q.get())==SQLITE_ROW){
   const auto name=S::columnText(q.get(),0);
   const auto* bytes=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),1));
   const auto n=sqlite3_column_bytes(q.get(),1);
   Thumbnail image;
   if(extendedHdrName(name)){
#ifdef _WIN32
    image=extendedHdrThumbnail(name,bytes,n,edge,cancelled_);
#endif
   }else if(clipboardImageCodec(name)==ClipboardImageCodec::png||name.ends_with("Metafile")){
#ifdef _WIN32
    image=name.ends_with("Metafile")?win32::metafileThumbnail(bytes,n,edge,cancelled_):pngThumbnail(bytes,n,edge,cancelled_,0,true);
#endif
   }else if(name=="CF_DIB"||name=="CF_DIBV5"||name=="Daste.Media.V1/Bitmap"||name=="Daste.Media.V1/DisplayBitmap"){
    image=dibThumbnail(bytes,n,edge,cancelled_);
   }
   if(image.width){
    // A valid SDR PNG must not hide a later tagged PNG alias. Preserve the
    // first valid fallback and never load a lower-priority bitmap for it.
    if(clipboardImageCodec(name)==ClipboardImageCodec::png&&!image.hdrPixels){
     if(!pngFallback.width)pngFallback=std::move(image);
    }else return image;
   }
   if(pngFallback.width&&!sqlite3_column_int(q.get(),2))return pngFallback;
  }
  q.reset();
  if(pngFallback.width&&!thumbnailCancelled(cancelled_))return pngFallback;
  // Do not reload an unsupported local archive through the portable path.
  if(!hasEnvelope||thumbnailCancelled(cancelled_))return {};
  if(loaded)return thumbnail(*loaded,edge,true);
  auto data=store_.readPayload(id);
  return data.status==ClipboardLoadStatus::loaded?thumbnail(data.payload,edge,true):Thumbnail{};
 }
 static bool editable(const ClipboardPayload& p){
  if(!p.contains(ClipboardFormatId::unicodeText))return false;if(p.formatCount()==1)return true;
  const auto* rich=p.find(ClipboardFormatId::richText);if(p.formatCount()!=2||!rich)return false;
  std::string_view text(reinterpret_cast<const char*>(rich->bytes.data()),rich->bytes.size());if(!text.empty()&&text.back()=='\0')text.remove_suffix(1);return safeTextRtf(text);
 }
 static PreviewSnapshot revision(const ClipboardPayload& p,int crc){
  PreviewSnapshot r;r.crc=crc;r.complete=true;
  for(const auto& item:p.formats()){
   auto name=revisionName(item.format);if(name.empty()||item.bytes.size()>previewFormatLimit){r.complete=false;break;}
   r.formats.push_back({std::string(name),item.bytes});
  }
  return r;
 }
 static bool sameRevision(const PreviewSnapshot& a,const PreviewSnapshot& b){
  if(!a.complete||!b.complete||a.crc!=b.crc||a.formats.size()!=b.formats.size())return false;
  for(std::size_t i=0;i<a.formats.size();++i)if(a.formats[i].name!=b.formats[i].name||a.formats[i].bytes!=b.formats[i].bytes)return false;return true;
 }
 static std::int64_t now(){return static_cast<std::int64_t>(std::time(nullptr))*1000;}
 bool exists(std::int64_t id,bool group){
  auto q=sqlite_write::prepare(db(),"SELECT 1 FROM clips WHERE id=? AND is_group=?");sqlite_write::integer(q.get(),1,id);sqlite_write::integer(q.get(),2,group);return sqlite3_step(q.get())==SQLITE_ROW;
 }
 PanelPage page(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board,bool favorite,bool pinned){
  using namespace sqlite_write;PanelPage p;
  const char* rank=board?"group_rank":"rank";const char* pin=board?"group_pin":"pin";
  history_search::Query search(db(),text,board!=0);
  const std::string partial=partial_capture::available(db())
   ?"EXISTS(SELECT 1 FROM native_partial_clips p WHERE p.clip_id=clips.id)":"0";
  std::string sql="SELECT id,substr(title,1,512),captured_ms/1000,kind,favorite,source,"+std::string(rank)+","+pin+",legacy_crc,"+partial+",payload IS NOT NULL FROM clips WHERE is_group=0 AND (?1=0 OR parent_id=?1) AND "+search.predicate+" AND (?3=0 OR kind=?3) AND (?4=0 OR favorite>0) AND "+pin+(pinned?"<>-2147483647":"=-2147483647");
  if(!pinned)sql+=" AND (?5=0 OR ("+std::string(rank)+",id)<(SELECT "+rank+",id FROM clips WHERE id=?5))";
  sql+=" ORDER BY "+std::string(pin)+" DESC,"+rank+" DESC,id DESC LIMIT ?6";
  std::size_t thumbnailBytes=0;
  auto q=prepare(db(),sql.c_str());integer(q.get(),1,board);search.bind(q.get());integer(q.get(),3,kind);integer(q.get(),4,favorite);
  if(!pinned)integer(q.get(),5,before);integer(q.get(),6,static_cast<std::int64_t>(limit+1));int rc;
  while((rc=sqlite3_step(q.get()))==SQLITE_ROW){
   if(p.rows.size()==limit){p.more=true;break;}
   PanelRow r{};r.id=sqlite3_column_int64(q.get(),0);r.summary=S::columnText(q.get(),1);r.date=sqlite3_column_int64(q.get(),2);r.kind=sqlite3_column_int(q.get(),3);r.favorite=sqlite3_column_int64(q.get(),4)>0;const auto source=S::columnText(q.get(),5);r.ownerExe=ownerName(source);r.appIcon=applicationIcon(source,r.ownerExe);r.ownerLabel=applicationName(source,r.ownerExe);r.sortOrder=sqlite3_column_double(q.get(),6);r.stickyOrder=sqlite3_column_double(q.get(),7);r.crc=sqlite3_column_int64(q.get(),8);r.partial=sqlite3_column_int(q.get(),9)!=0;r.summaryChars=static_cast<int>(r.summary.size());
   if(r.partial){
    auto formats=prepare(db(),"SELECT substr(format_name,1,80),length(bytes) FROM imported_formats WHERE clip_id=? ORDER BY ordinal");
    integer(formats.get(),1,r.id);
    int status;
    while((status=sqlite3_step(formats.get()))==SQLITE_ROW){
     r.bytes+=sqlite3_column_int64(formats.get(),1);
     if(r.savedFormats.size()>480)continue;
     auto name=S::columnText(formats.get(),0);
     for(auto& c:name)if(static_cast<unsigned char>(c)<32)c=' ';
     if(!r.savedFormats.empty())r.savedFormats+=", ";
     r.savedFormats+=name;
     if(r.savedFormats.size()>480)r.savedFormats+=" ...";
    }
    require(status==SQLITE_DONE);
   }
   constexpr std::size_t budget=8*1024*1024;
   if(r.kind==2&&thumbnailBytes<budget){
    // Prioritize visible cards. Reserve room for later thumbnails.
    const auto remaining=budget-thumbnailBytes;
    const auto edge=cardPreviewTier(remaining);
    auto image=imagePreview(r.id,edge,sqlite3_column_int(q.get(),10)!=0);
    if(image.storageBytes()>remaining){image.hdrPixels.reset();image.hdrWidth=image.hdrHeight=0;} // retain tone-mapped SDR when budget is exhausted
    if(image.storageBytes()<=remaining){thumbnailBytes+=image.storageBytes();r.preview=std::move(image);}
   }
   p.rows.push_back(std::move(r));
  }require(rc==SQLITE_DONE||p.more);return p;
 }
public:
 explicit NativeHistoryRepository(std::string path,bool readOnly=false,const std::atomic_bool* cancel=nullptr,bool allowCreate=true):store_(path,!readOnly&&allowCreate,readOnly),cancelled_(cancel){
  history_search::install(db(),cancelled_);
  if(cancelled_)sqlite3_progress_handler(db(),1000,[](void* p)->int{return static_cast<const std::atomic_bool*>(p)->load(std::memory_order_relaxed)?1:0;},const_cast<std::atomic_bool*>(cancelled_));
 }
 ~NativeHistoryRepository()override{sqlite3_progress_handler(db(),0,nullptr,nullptr);}
 // Check provenance and the displayed revision only. A thumbnail grant
 // must never fetch or decode the original file, pixels, or metadata.
 bool matchesLocalRaster(std::int64_t id,std::int64_t revision)noexcept{
  using namespace sqlite_write;
  if(id<=0||revision<=0)return false;
  try{
   auto q=prepare(db(),"SELECT 1 FROM clips WHERE id=?1 AND legacy_crc=?2 AND "
    "origin=0 AND legacy_id IS NULL AND kind=2 AND is_group=0 AND payload IS NOT NULL "
    "AND NOT EXISTS(SELECT 1 FROM native_partial_clips WHERE clip_id=?1) "
    "AND EXISTS(SELECT 1 FROM imported_formats WHERE clip_id=?1) "
    "AND NOT EXISTS(SELECT 1 FROM imported_formats WHERE clip_id=?1 "
    "AND format_name NOT IN('PNG','CF_DIB','CF_DIBV5'))");
   integer(q.get(),1,id);integer(q.get(),2,revision);
   return sqlite3_step(q.get())==SQLITE_ROW;
  }catch(...){return false;}
 }
 // Called on a worker only after a one-request approval. Return a boolean,
 // not the DB contents. A truncated/edited card must never authorize a
 // different payload. Never use the lossy plain-paste projection here.
 bool matchesLocalPlainText(std::int64_t id,std::int64_t revision,std::u16string_view shown)noexcept{
  using namespace sqlite_write;
  if(id<=0||revision<=0||shown.empty()||shown.size()>1024||shown.find(u'\0')!=shown.npos)return false;
  try{
   auto q=prepare(db(),"SELECT payload FROM clips WHERE id=?1 AND legacy_crc=?2 AND title=?3 "
    "AND origin=0 AND legacy_id IS NULL AND kind=1 AND is_group=0 AND length(payload) BETWEEN 22 AND 8192 "
    "AND NOT EXISTS(SELECT 1 FROM native_partial_clips WHERE clip_id=?1) "
    "AND NOT EXISTS(SELECT 1 FROM imported_formats WHERE clip_id=?1 "
    "AND format_name NOT IN('CF_UNICODETEXT','CF_TEXT','CF_OEMTEXT','CF_LOCALE'))");
   integer(q.get(),1,id);integer(q.get(),2,revision);S::text16(q.get(),3,shown);
   if(sqlite3_step(q.get())!=SQLITE_ROW||sqlite3_column_type(q.get(),0)!=SQLITE_BLOB)return false;
   auto p=sync::decodeClip(static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),0)),sqlite3_column_bytes(q.get(),0));
   if(!p)return false;
   for(const auto& f:p->formats())if(f.format!=ClipboardFormatId::unicodeText&&f.format!=ClipboardFormatId::ansiText)return false;
   const auto* u=p->find(ClipboardFormatId::unicodeText);
   if(!u||u->bytes.size()%2||u->bytes.size()<2*(shown.size()+1))return false;
   for(std::size_t i=0;i<shown.size();++i)if((u->bytes[2*i]+(unsigned(u->bytes[2*i+1])<<8))!=unsigned(shown[i]))return false;
   // Zero-filled Win32 allocation padding is not extra text.
   for(std::size_t i=2*shown.size();i<u->bytes.size();++i)if(u->bytes[i])return false;
   return core::validText(std::span<const std::uint8_t>(u->bytes.data(),2*(shown.size()+1)));
  }catch(...){return false;}
 }
 RepositoryPage query(const HistoryQueryRequest& request)override{
  using namespace sqlite_write;if(!validHistoryQuery(request))throw std::invalid_argument("query");
  history_search::Query search(db(),request.text);
  auto q=prepare(db(),("SELECT id,substr(title,1,512) FROM clips WHERE is_group=0 AND (?1=0 OR id<?1) AND "+search.predicate+" ORDER BY id DESC LIMIT ?3").c_str());
  integer(q.get(),1,request.before);search.bind(q.get());integer(q.get(),3,request.limit+1);
  RepositoryPage p;int rc;while((rc=sqlite3_step(q.get()))==SQLITE_ROW){if(p.records.size()==request.limit){p.hasMore=true;break;}p.records.push_back({sqlite3_column_int64(q.get(),0),S::columnText(q.get(),1)});}require(rc==SQLITE_DONE||p.hasMore);return p;
 }
 std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board=0,bool favorites=false)override{
  using namespace sqlite_write;
  if(!validHistoryQuery({std::string(text),before,limit})||kind<0||kind>6||board<0)throw std::invalid_argument("panel query");
  // Share icons only within a coherent view snapshot. A separate capture
   // connection may have updated pixels since the previous query.
   icons_.clear();names_.clear();
   S::Tx tx(db(),"BEGIN");auto pins=page(text,0,200,kind,board,favorites,true),ordinary=page(text,before,limit,kind,board,favorites,false);
  auto q=prepare(db(),"SELECT id,substr(title,1,128) FROM clips WHERE is_group=1 ORDER BY title COLLATE NOCASE,id LIMIT 100");int rc;while((rc=sqlite3_step(q.get()))==SQLITE_ROW)ordinary.boards.push_back({sqlite3_column_int64(q.get(),0),S::columnText(q.get(),1)});require(rc==SQLITE_DONE);q.reset();pins.boards=ordinary.boards;tx.commit();return {std::move(pins),std::move(ordinary)};
 }
 ClipDetail detail(std::int64_t id)override{
  using namespace sqlite_write;S::Tx tx(db(),"BEGIN");ClipDetail d;
  auto q=prepare(db(),"SELECT title,legacy_crc,(payload IS NOT NULL AND NOT EXISTS(SELECT 1 FROM imported_formats WHERE clip_id=clips.id)),payload IS NOT NULL,kind FROM clips WHERE id=? AND is_group=0");integer(q.get(),1,id);int rc=sqlite3_step(q.get());if(rc==SQLITE_DONE)return d;require(rc==SQLITE_ROW);d.id=id;d.summary=S::columnText(q.get(),0);const int crc=sqlite3_column_int(q.get(),1);const bool native=sqlite3_column_int(q.get(),2)!=0,hasEnvelope=sqlite3_column_int(q.get(),3)!=0;
  const bool archivedImage=!hasEnvelope&&sqlite3_column_int(q.get(),4)==2;q.reset();
  auto data=store_.readLocalPreview(id,archivedImage);if(data.status==ClipboardLoadStatus::unsupported)data=store_.readPlainPayload(id);if(data.status==ClipboardLoadStatus::loaded){
   d.text=S::description(data.payload,32768);d.revision=revision(data.payload,crc);if(!native||!editable(data.payload))d.revision.complete=false;
   if(store_.readOnly_)d.revision.complete=false;
   if(auto* file=data.payload.find(ClipboardFormatId::fileDrop))d.files=dropFiles(file->bytes.data(),file->bytes.size());
   if(auto* item=data.payload.find(ClipboardFormatId::richText);item&&item->bytes.size()<=65536)d.markup.assign(item->bytes.begin(),item->bytes.end());
   else if(auto* item=data.payload.find(ClipboardFormatId::html);item&&item->bytes.size()<=65536){d.markup.assign(item->bytes.begin(),item->bytes.end());d.htmlMarkup=true;}
  }
  if(native&&data.status==ClipboardLoadStatus::loaded)d.image=thumbnail(data.payload,2048,true);
  else d.image=imagePreview(id,2048,hasEnvelope,data.status==ClipboardLoadStatus::loaded?&data.payload:nullptr);
  if(archivedImage&&d.image.width&&d.text.empty()&&d.markup.empty()&&d.files.names.empty())d.text=u"[Image]";
  if(!d.image.width&&d.text.empty()&&d.markup.empty()&&d.files.names.empty()){
   auto metadata=prepare(db(),"SELECT count(*),sum(format_name IN ('DataObject','Ole Private Data')) FROM imported_formats WHERE clip_id=?");
   integer(metadata.get(),1,id);
   if(sqlite3_step(metadata.get())==SQLITE_ROW&&sqlite3_column_int(metadata.get(),0)>0&&sqlite3_column_int(metadata.get(),0)==sqlite3_column_int(metadata.get(),1))
    d.summary="[OLE metadata only]";
  }
  tx.commit();return d;
 }
 HistoryMutationResult mutate(const HistoryMutationRequest& r)override{
  using namespace sqlite_write;using K=HistoryMutationKind;using R=RepositoryStatus;
  if(store_.readOnly_||!validHistoryMutation(r))return {R::invalidRequest};
  try{
   S::Tx tx(db());const bool group=r.kind==K::renameBoard||r.kind==K::removeBoard;
   for(auto id:r.ids)require(exists(id,group));
   if(r.group>0)require(exists(r.group,true));
   std::int64_t created=0;
   if(r.kind==K::createBoard){
    auto q=prepare(db(),"INSERT INTO clips(origin,title,captured_ms,is_group,favorite) VALUES(1,?,?,1,1)");S::text16(q.get(),1,r.name);integer(q.get(),2,now());changed(db(),q.get(),1);created=sqlite3_last_insert_rowid(db());
   }else if(r.kind==K::renameBoard){
    auto q=prepare(db(),"UPDATE clips SET title=? WHERE id=? AND is_group=1");S::text16(q.get(),1,r.name);integer(q.get(),2,r.ids.front());changed(db(),q.get(),1);
   }else if(r.kind==K::removeBoard||r.kind==K::remove){
    for(auto id:r.ids){auto q=prepare(db(),r.kind==K::removeBoard?"DELETE FROM clips WHERE id=?1 AND is_group=1 AND NOT EXISTS(SELECT 1 FROM clips WHERE parent_id=?1)":"DELETE FROM clips WHERE id=?1 AND is_group=0");integer(q.get(),1,id);changed(db(),q.get(),1);}
   }else if(r.kind==K::favorite){
    for(auto id:r.ids){auto q=prepare(db(),"UPDATE clips SET favorite=? WHERE id=?");integer(q.get(),1,r.enabled?1:0);integer(q.get(),2,id);changed(db(),q.get(),1);}
   }else if(r.kind==K::pin){
    auto q=prepare(db(),r.group?"UPDATE clips SET group_pin=? WHERE id=? AND parent_id=?":"UPDATE clips SET pin=? WHERE id=?");
    double rank=unpinned;if(r.enabled)rank=S::nextRank(db(),r.group?"SELECT coalesce(max(group_pin),0) FROM clips WHERE group_pin<>-2147483647":"SELECT coalesce(max(pin),0) FROM clips WHERE pin<>-2147483647");
    require(sqlite3_bind_double(q.get(),1,rank)==SQLITE_OK);integer(q.get(),2,r.ids.front());if(r.group)integer(q.get(),3,r.group);changed(db(),q.get(),1);
   }else if(r.kind==K::moveBoard){
    for(auto id:r.ids){auto q=prepare(db(),"UPDATE clips SET parent_id=?,group_rank=? WHERE id=?");integer(q.get(),1,r.group>0?r.group:0);require(sqlite3_bind_double(q.get(),2,S::nextRank(db(),"SELECT coalesce(max(group_rank),0) FROM clips"))==SQLITE_OK);integer(q.get(),3,id);changed(db(),q.get(),1);}
   }else if(r.kind==K::insertPinnedOrder){
    insertPinnedOrder(db(),PinnedOrderSchema::native,r.group,r.ids[0],r.ids[1],r.sourceRank,r.targetRank,r.enabled);
   }else if(r.kind==K::swapOrder||r.kind==K::insertOrder){
    const std::string rank=r.group?"group_rank":"rank",pin=r.group?"group_pin":"pin",scope="is_group=0 AND "+pin+"=-2147483647 AND (?2=0 OR parent_id=?2)";
    auto get=[&](std::int64_t id){auto q=prepare(db(),("SELECT "+rank+" FROM clips WHERE id=?1 AND "+scope).c_str());integer(q.get(),1,id);integer(q.get(),2,r.group);require(sqlite3_step(q.get())==SQLITE_ROW);return sqlite3_column_double(q.get(),0);};
    require(get(r.ids[0])==r.sourceRank&&get(r.ids[1])==r.targetRank&&r.sourceRank!=r.targetRank);
    auto set=[&](std::int64_t id,double value){require(std::isfinite(value)&&std::abs(value)<1e15);auto q=prepare(db(),("UPDATE clips SET "+rank+"=? WHERE id=?").c_str());require(sqlite3_bind_double(q.get(),1,value)==SQLITE_OK);integer(q.get(),2,id);changed(db(),q.get(),1);};
    if(r.kind==K::swapOrder){set(r.ids[0],r.targetRank);set(r.ids[1],r.sourceRank);}
    else{
     auto tie=prepare(db(),("SELECT count(*) FROM clips WHERE id<>?1 AND "+scope+" AND "+rank+"=?3").c_str());integer(tie.get(),1,r.ids[0]);integer(tie.get(),2,r.group);require(sqlite3_bind_double(tie.get(),3,r.targetRank)==SQLITE_OK&&sqlite3_step(tie.get())==SQLITE_ROW&&sqlite3_column_int64(tie.get(),0)==1);tie.reset();
     auto q=prepare(db(),("SELECT "+std::string(r.enabled?"min(":"max(")+rank+") FROM clips WHERE id<>?1 AND "+scope+" AND "+rank+(r.enabled?">":"<")+"?3").c_str());integer(q.get(),1,r.ids[0]);integer(q.get(),2,r.group);require(sqlite3_bind_double(q.get(),3,r.targetRank)==SQLITE_OK&&sqlite3_step(q.get())==SQLITE_ROW);
     const bool absent=sqlite3_column_type(q.get(),0)==SQLITE_NULL;const double neighbor=sqlite3_column_double(q.get(),0),value=absent?r.targetRank+(r.enabled?1.:-1.):r.targetRank+(neighbor-r.targetRank)/2.;require(r.enabled?(value>r.targetRank&&(absent||value<neighbor)):(value<r.targetRank&&(absent||value>neighbor)));q.reset();set(r.ids[0],value);
    }
   }else return {R::invalidRequest};
   tx.commit();return {R::committed,r.ids.size()+(created?1:0),created};
  }catch(...){return {R::failed};}
 }
 HistoryEditResult saveEdit(const HistoryEditRequest& edit,bool overwrite)override{
  using namespace sqlite_write;
  // Safe text-only editing initially. Rich edits require complete format
  // parity; never silently discard RTF/ANSI or archive-only raw bytes.
  if(store_.readOnly_||edit.source<=0||edit.text.empty()||edit.text.size()>32768||edit.rtf.size()>65536||(!edit.rtf.empty()&&!safeTextRtf(edit.rtf)))return {};
  ClipboardPayload p;std::vector<std::uint8_t> bytes;for(auto c:edit.text){bytes.push_back(static_cast<std::uint8_t>(c));bytes.push_back(static_cast<std::uint8_t>(c>>8));}bytes.insert(bytes.end(),{0,0});
  if(!core::validText(bytes)||p.add(ClipboardFormatId::unicodeText,std::move(bytes))!=ClipboardPayloadStatus::ok)return {};
  if(!edit.rtf.empty()){std::vector<std::uint8_t> rich(edit.rtf.begin(),edit.rtf.end());rich.push_back(0);if(p.add(ClipboardFormatId::richText,std::move(rich))!=ClipboardPayloadStatus::ok)return {};}
  auto encoded=sync::encodeClip(p);if(!encoded)return {};
  try{
   S::Tx tx(db());if(!exists(edit.source,false))return {};
   if(!overwrite){auto id=S::insertPayload(db(),p,*encoded,1,"",now());tx.commit();return {id,0,false,1};}
   auto q=prepare(db(),"SELECT legacy_crc,(payload IS NOT NULL AND NOT EXISTS(SELECT 1 FROM imported_formats WHERE clip_id=clips.id)) FROM clips WHERE id=?");integer(q.get(),1,edit.source);require(sqlite3_step(q.get())==SQLITE_ROW);int crc=sqlite3_column_int(q.get(),0);bool native=sqlite3_column_int(q.get(),1)!=0;q.reset();
   auto old=store_.readPayload(edit.source);
   if(!native||old.status!=ClipboardLoadStatus::loaded||!editable(old.payload)||(old.payload.contains(ClipboardFormatId::richText)&&edit.rtf.empty())||!sameRevision(edit.revision,revision(old.payload,crc)))return {0,0,true,0};
   require(crc<INT32_MAX);auto oldBytes=sync::encodeClip(old.payload);require(oldBytes.has_value());
   auto backup=S::insertPayload(db(),old.payload,*oldBytes,1,"",now());
   auto protect=prepare(db(),"UPDATE clips SET favorite=1 WHERE id=?");integer(protect.get(),1,backup);changed(db(),protect.get(),1);
   auto update=prepare(db(),"UPDATE clips SET origin=1,title=CASE WHEN ?6 THEN ?1 ELSE title END,payload=?2,kind=?3,legacy_crc=?4 WHERE id=?5");S::text16(update.get(),1,S::description(p));S::blob(update.get(),2,*encoded);integer(update.get(),3,S::kind(p));integer(update.get(),4,crc+1);integer(update.get(),5,edit.source);integer(update.get(),6,edit.updateDescription);changed(db(),update.get(),1);tx.commit();return {edit.source,backup,false,crc+1};
  }catch(...){return {};}
 }
};
}
