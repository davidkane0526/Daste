#pragma once
#ifndef DASTE_EMBEDDED_SQLITE
#include <sqlite3.h>
#endif
#include "../UI/Renderer/DibThumbnail.h"
#include "../UI/Renderer/ThumbnailSourceCache.h"
#include "../UI/Renderer/OwnerIcon.h"
#include "../UI/Renderer/PreviewContent.h"
#include "PreviewSnapshot.h"
#include "AdvancedSearch.h"
#ifdef _WIN32
#include "../UI/Renderer/PngThumbnail.h"
#include "../UI/Renderer/WindowsOwnerIcon.h"
#endif
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
#include <unordered_map>
namespace dk {
struct HistoryRow { std::int64_t id; std::string summary; };
struct PanelRow { std::int64_t id; std::string summary; std::int64_t date; int kind; Thumbnail preview; bool favorite=false; std::string ownerExe; std::shared_ptr<const Thumbnail> appIcon; double sortOrder=0,stickyOrder=-2147483647.; std::int64_t bytes=0; int summaryChars=0; std::int64_t crc=0; };
struct Board { std::int64_t id; std::string title; };
struct ClipDetail { std::int64_t id=0; std::u16string text; std::string summary; bool truncated=false; Thumbnail image; FileList files; std::string markup; bool htmlMarkup=false; bool markupTruncated=false; PreviewSnapshot revision; };
enum class HistoryLayer { combined=0, pinned=1, ordinary=2 };
struct PanelPage { std::vector<PanelRow> rows; bool more=false; std::vector<Board> boards; };
struct HistoryPage { std::vector<HistoryRow> rows; bool more=false; };
// Worker-owned read-only connection, never shares Ditto's SQLite handle.
class HistoryReader {
    struct Close { void operator()(sqlite3* p) const { sqlite3_close(p); } };
    struct Finalize { void operator()(sqlite3_stmt* p) const { sqlite3_finalize(p); } };
    std::unique_ptr<sqlite3,Close> db_;
    const std::atomic<bool>* cancelled_=nullptr;
    ThumbnailSourceCache* thumbnailCache_=nullptr;
    void checkCancelled() const { if(cancelled_&&cancelled_->load(std::memory_order_relaxed))throw std::runtime_error("History query cancelled"); }
    static int progress(void* context) noexcept { const auto* flag=static_cast<const std::atomic<bool>*>(context);return flag&&flag->load(std::memory_order_relaxed)?1:0; }
    static void check(int rc) { if(rc!=SQLITE_OK) throw std::runtime_error("History SQLite operation failed"); }
    Thumbnail preview(std::int64_t id,unsigned edge=160) {
        sqlite3_stmt* raw=nullptr;
        auto rc=sqlite3_prepare_v2(db_.get(),"SELECT ooData,strClipBoardFormat FROM Data WHERE lParentID=?1 AND strClipBoardFormat IN ('CF_DIB','CF_DIBV5','PNG') AND typeof(ooData)='blob' AND length(ooData) BETWEEN 33 AND CASE WHEN strClipBoardFormat='PNG' THEN 8388608 ELSE 67108864 END ORDER BY CASE strClipBoardFormat WHEN 'PNG' THEN 0 WHEN 'CF_DIB' THEN 1 ELSE 2 END LIMIT 3",-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);check(rc);check(sqlite3_bind_int64(raw,1,id));
        while((rc=sqlite3_step(raw))==SQLITE_ROW){
            checkCancelled();
            const auto n=sqlite3_column_bytes(raw,0);
            const auto* b=static_cast<const std::uint8_t*>(sqlite3_column_blob(raw,0));
            if(n>0){
                const auto* fmt=reinterpret_cast<const char*>(sqlite3_column_text(raw,1));
                if(!fmt)continue;
                const auto size=static_cast<std::size_t>(n);
                if(thumbnailCache_)if(const auto* cached=thumbnailCache_->find(id,edge,fmt,b,size)){checkCancelled();return *cached;}
                Thumbnail t;
                if(std::string_view(fmt)=="PNG"){
#ifdef _WIN32
                    t=pngThumbnail(b,size,edge,cancelled_);
#endif
                }else t=dibThumbnail(b,size,edge,cancelled_);
                checkCancelled();
                if(!t.bgra.empty()){if(thumbnailCache_)thumbnailCache_->store(id,edge,fmt,b,size,t);checkCancelled();return t;}
            }
        }
        if(rc!=SQLITE_DONE)throw std::runtime_error("Image query failed");
        return {};
    }
    bool hasOwnerTable(){
        sqlite3_stmt* raw=nullptr;auto rc=sqlite3_prepare_v2(db_.get(),"SELECT 1 FROM sqlite_master WHERE type='table' AND name='daste_ui_source'",-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);return rc==SQLITE_OK&&sqlite3_step(raw)==SQLITE_ROW;
    }
    std::string ownerExe(std::int64_t id){
        sqlite3_stmt* raw=nullptr;auto rc=sqlite3_prepare_v2(db_.get(),"SELECT owner_exe FROM daste_ui_source WHERE clip_id=?1 AND length(owner_exe) BETWEEN 1 AND 128",-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);
        if(rc!=SQLITE_OK||sqlite3_bind_int64(raw,1,id)!=SQLITE_OK||sqlite3_step(raw)!=SQLITE_ROW)return {};
        auto b=reinterpret_cast<const char*>(sqlite3_column_text(raw,0));auto n=sqlite3_column_bytes(raw,0);
        if(!b||n<=0||n>512)return {};
        std::string s(b,n);
        for(unsigned char c:s)if(c<32||c==127||c=='/'||c==92||c==':')return {};
        return s;
    }
    static std::string iconKey(std::string value){
        // SQLite NOCASE folds ASCII only; keep the same semantics in the page cache.
        for(char& c:value)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
        return value;
    }
    Thumbnail sharedAppIcon(const std::string& exe){
        sqlite3_stmt* raw=nullptr;
        auto rc=sqlite3_prepare_v2(db_.get(),"SELECT pixels FROM daste_ui_app_icon WHERE owner_exe=?1 AND typeof(pixels)='blob' AND length(pixels)=16384",-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);
        if(rc!=SQLITE_OK||sqlite3_bind_text(raw,1,exe.data(),static_cast<int>(exe.size()),SQLITE_TRANSIENT)!=SQLITE_OK||sqlite3_step(raw)!=SQLITE_ROW)return {};
        return sharedOwnerIcon(static_cast<const std::uint8_t*>(sqlite3_column_blob(raw,0)),static_cast<std::size_t>(sqlite3_column_bytes(raw,0)));
    }
    Thumbnail legacyAppIcon(std::int64_t id){
        sqlite3_stmt* raw=nullptr;auto rc=sqlite3_prepare_v2(db_.get(),"SELECT pixels FROM daste_ui_icon_v2 WHERE clip_id=?1 AND typeof(pixels)='blob' AND length(pixels)=16384",-1,&raw,nullptr);
        if(rc==SQLITE_OK&&sqlite3_bind_int64(raw,1,id)==SQLITE_OK&&sqlite3_step(raw)==SQLITE_ROW){std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);return ownerIcon(static_cast<const std::uint8_t*>(sqlite3_column_blob(raw,0)),static_cast<std::size_t>(sqlite3_column_bytes(raw,0)));}
        if(raw)sqlite3_finalize(raw);raw=nullptr;rc=sqlite3_prepare_v2(db_.get(),"SELECT pixels FROM daste_ui_icon WHERE clip_id=?1 AND typeof(pixels)='blob' AND length(pixels)=4096",-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);
        if(rc!=SQLITE_OK||sqlite3_bind_int64(raw,1,id)!=SQLITE_OK||sqlite3_step(raw)!=SQLITE_ROW)return {};
        return ownerIcon(static_cast<const std::uint8_t*>(sqlite3_column_blob(raw,0)),static_cast<std::size_t>(sqlite3_column_bytes(raw,0)));
    }
public:
    explicit HistoryReader(const std::string& path,const std::atomic<bool>* cancelled=nullptr,ThumbnailSourceCache* thumbnailCache=nullptr):cancelled_(cancelled),thumbnailCache_(thumbnailCache) {
        sqlite3* raw=nullptr;
        int rc=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READONLY,nullptr);
        db_.reset(raw); check(rc); check(sqlite3_busy_timeout(raw,250));
        if(cancelled_)sqlite3_progress_handler(raw,1000,&HistoryReader::progress,const_cast<std::atomic<bool>*>(cancelled_));
    }
    std::vector<Board> boards(){
        sqlite3_stmt* raw=nullptr;auto rc=sqlite3_prepare_v2(db_.get(),"SELECT lID,substr(coalesce(mText,''),1,128) FROM Main WHERE bIsGroup=1 AND lID>0 ORDER BY mText COLLATE NOCASE,lID LIMIT 100",-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);check(rc);std::vector<Board> out;
        while((rc=sqlite3_step(raw))==SQLITE_ROW){
            auto v=reinterpret_cast<const char*>(sqlite3_column_text(raw,1));if(!v)throw std::runtime_error("Board query failed");
            out.push_back({sqlite3_column_int64(raw,0),std::string(v,sqlite3_column_bytes(raw,1))});
        }
        if(rc!=SQLITE_DONE)throw std::runtime_error("Board query failed");
        return out;
    }
    ClipDetail detail(std::int64_t id){
        if(id<=0)throw std::invalid_argument("Invalid clip");
        // Pin all queries to one SQLite read snapshot. The scoped rollback
        // releases the read lock even if preview decoding throws.
        check(sqlite3_exec(db_.get(),"BEGIN",nullptr,nullptr,nullptr));
        struct ReadScope{sqlite3* db;~ReadScope(){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);}} scope{db_.get()};
        sqlite3_stmt* raw=nullptr;auto rc=sqlite3_prepare_v2(db_.get(),"SELECT substr(coalesce(mText,''),1,8192),coalesce(CRC,0) FROM Main WHERE lID=?1 AND bIsGroup=0",-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);check(rc);check(sqlite3_bind_int64(raw,1,id));
        rc=sqlite3_step(raw);if(rc==SQLITE_DONE)return {};if(rc!=SQLITE_ROW)throw std::runtime_error("Detail read failed");
        auto s=reinterpret_cast<const char*>(sqlite3_column_text(raw,0));if(!s)throw std::runtime_error("Detail summary unavailable");
        ClipDetail out;out.id=id;out.summary.assign(s,sqlite3_column_bytes(raw,0));out.revision.crc=sqlite3_column_int(raw,1);stmt.reset();raw=nullptr;
        rc=sqlite3_prepare_v2(db_.get(),"SELECT strClipBoardFormat,substr(ooData,1,65536),length(ooData),typeof(ooData) FROM Data WHERE lParentID=?1 ORDER BY lID LIMIT 4",-1,&raw,nullptr);
        stmt.reset(raw);check(rc);check(sqlite3_bind_int64(raw,1,id));bool complete=true;
        while((rc=sqlite3_step(raw))==SQLITE_ROW){
            checkCancelled();
            const auto* name=reinterpret_cast<const char*>(sqlite3_column_text(raw,0));
            const auto* type=reinterpret_cast<const char*>(sqlite3_column_text(raw,3));
            const auto n=sqlite3_column_bytes(raw,1);
            const auto* bytes=static_cast<const std::uint8_t*>(sqlite3_column_blob(raw,1));
            if(!name||!type||std::string_view(type)!="blob"||!previewFormatSupported(name)||out.revision.has(name)||!bytes||n<=0||n>previewFormatLimit||sqlite3_column_int64(raw,2)!=n){complete=false;break;}
            out.revision.formats.push_back({name,std::vector<std::uint8_t>(bytes,bytes+n)});
        }
        if(complete&&rc!=SQLITE_DONE)throw std::runtime_error("Preview revision read failed");
        out.revision.complete=complete&&out.revision.has("CF_UNICODETEXT");
        if(!out.revision.complete)out.revision.formats.clear();
        stmt.reset();raw=nullptr;
        rc=sqlite3_prepare_v2(db_.get(),"SELECT substr(ooData,1,65536),length(ooData) FROM Data WHERE lParentID=?1 AND strClipBoardFormat='CF_UNICODETEXT' AND typeof(ooData)='blob' LIMIT 1",-1,&raw,nullptr);
        stmt.reset(raw);check(rc);check(sqlite3_bind_int64(raw,1,id));rc=sqlite3_step(raw);
        if(rc==SQLITE_ROW){
            auto b=static_cast<const std::uint8_t*>(sqlite3_column_blob(raw,0));auto n=sqlite3_column_bytes(raw,0);bool ended=false;
            auto unit=[&](int i){return char16_t(unsigned(b[i])|(unsigned(b[i+1])<<8));};
            if(b)for(int i=0;i+1<n;i+=2){auto c=unit(i);if(!c){ended=true;break;}
                if(c>=0xd800&&c<=0xdbff){if(i+3<n&&unit(i+2)>=0xdc00&&unit(i+2)<=0xdfff){out.text.push_back(c);out.text.push_back(unit(i+2));i+=2;}else out.text.push_back(u'\uFFFD');}
                else out.text.push_back(c>=0xdc00&&c<=0xdfff?u'\uFFFD':c);
            }
            out.truncated=!ended&&sqlite3_column_int64(raw,1)>n;
        }else if(rc!=SQLITE_DONE)throw std::runtime_error("Text preview failed");
        stmt.reset();raw=nullptr;
        rc=sqlite3_prepare_v2(db_.get(),"SELECT ooData FROM Data WHERE lParentID=?1 AND strClipBoardFormat='CF_HDROP' AND typeof(ooData)='blob' AND length(ooData) BETWEEN 24 AND 65536 LIMIT 1",-1,&raw,nullptr);
        stmt.reset(raw);check(rc);check(sqlite3_bind_int64(raw,1,id));rc=sqlite3_step(raw);
        if(rc==SQLITE_ROW)out.files=dropFiles(static_cast<const std::uint8_t*>(sqlite3_column_blob(raw,0)),static_cast<std::size_t>(sqlite3_column_bytes(raw,0)));
        else if(rc!=SQLITE_DONE)throw std::runtime_error("File list read failed");
        stmt.reset();raw=nullptr;
        if(out.files.names.empty()){
            rc=sqlite3_prepare_v2(db_.get(),"SELECT substr(ooData,1,65536),length(ooData),strClipBoardFormat FROM Data WHERE lParentID=?1 AND strClipBoardFormat IN ('HTML Format','Rich Text Format') AND typeof(ooData)='blob' ORDER BY CASE strClipBoardFormat WHEN 'Rich Text Format' THEN 0 ELSE 1 END LIMIT 1",-1,&raw,nullptr);
            stmt.reset(raw);check(rc);check(sqlite3_bind_int64(raw,1,id));rc=sqlite3_step(raw);
            if(rc==SQLITE_ROW){auto b=static_cast<const char*>(sqlite3_column_blob(raw,0));auto n=sqlite3_column_bytes(raw,0);if(b&&n>0){out.markup.assign(b,n);auto zero=out.markup.find('\0');if(zero!=std::string::npos)out.markup.resize(zero);out.markupTruncated=sqlite3_column_int64(raw,1)>n;if(out.text.empty())out.truncated=out.markupTruncated;auto fmt=reinterpret_cast<const char*>(sqlite3_column_text(raw,2));out.htmlMarkup=fmt&&std::string_view(fmt)=="HTML Format";}}
            else if(rc!=SQLITE_DONE)throw std::runtime_error("Rich text preview read failed");
        }
        stmt.reset();checkCancelled();out.image=preview(id,640);checkCancelled();return out;
    }
    // Classification uses real stored formats; text/link is a summary-only heuristic.
    PanelPage queryPanel(std::string_view text, std::int64_t before, std::size_t limit,int kind,std::int64_t board=0,bool favorites=false,HistoryLayer layer=HistoryLayer::combined,bool includeBoards=true){
        if(text.size()>4096||before<0||!limit||limit>200||kind<0||kind>6||board<0)throw std::invalid_argument("Invalid panel query");
        const auto advanced=parseAdvancedSearch(text);
        const bool hasOwner=hasOwnerTable();
        PanelPage p;if(includeBoards)p.boards=boards();
        if(advanced.active&&(!advanced.valid||(!advanced.app.empty()&&!hasOwner)))return p;
        std::string sql=R"SQL(WITH clips AS (
SELECT m.lID,m.mText,m.lDate,coalesce(m.CRC,0) AS crc,coalesce(m.lDontAutoDelete,0)>0 AS favorite,
 CASE WHEN ?5=0 THEN coalesce(m.clipOrder,0) ELSE coalesce(m.clipGroupOrder,0) END AS ord,
 CASE WHEN ?5=0 THEN coalesce(m.stickyClipOrder,-2147483647) ELSE coalesce(m.stickyClipGroupOrder,-2147483647) END AS sticky,
 CASE
 WHEN EXISTS(SELECT 1 FROM Data d WHERE d.lParentID=m.lID AND d.strClipBoardFormat IN ('CF_DIB','CF_DIBV5','CF_BITMAP','PNG')) THEN 2
 WHEN EXISTS(SELECT 1 FROM Data d WHERE d.lParentID=m.lID AND d.strClipBoardFormat='CF_HDROP') THEN 4
 WHEN lower(trim(coalesce(m.mText,''))) LIKE 'https://%' OR lower(trim(coalesce(m.mText,''))) LIKE 'http://%' THEN 3
 WHEN EXISTS(SELECT 1 FROM Data d WHERE d.lParentID=m.lID AND d.strClipBoardFormat IN ('HTML Format','Rich Text Format')) THEN 5
 WHEN instr(coalesce(m.mText,''),char(10))>0 AND (
 lower(ltrim(m.mText)) LIKE 'def %' OR lower(ltrim(m.mText)) LIKE 'class %' OR lower(ltrim(m.mText)) LIKE '#include %' OR lower(ltrim(m.mText)) LIKE 'function %' OR lower(ltrim(m.mText)) LIKE 'import %' OR lower(ltrim(m.mText)) LIKE 'select %' OR lower(ltrim(m.mText)) LIKE 'const %'
 ) THEN 6
 ELSE 1 END AS kind
FROM Main m WHERE m.bIsGroup=0 AND m.lID>0 AND (?2='' OR instr(coalesce(m.mText,''),?2)>0) AND (?5=0 OR m.lParentID=?5) AND (?6=0 OR coalesce(m.lDontAutoDelete,0)>0))
SELECT lID,substr(coalesce(mText,''),1,512),coalesce(lDate,0),kind,favorite,ord,sticky,
 coalesce((SELECT sum(length(d.ooData)) FROM Data d WHERE d.lParentID=clips.lID),0),length(coalesce(mText,'')),crc
 FROM clips WHERE (?4=0 OR kind=?4) AND (?7=0 OR (?7=1 AND sticky<>-2147483647) OR (?7=2 AND sticky=-2147483647)) AND (?7=1 OR ?1=0 OR (sticky,ord,lID)<(
 SELECT CASE WHEN ?5=0 THEN coalesce(stickyClipOrder,-2147483647) ELSE coalesce(stickyClipGroupOrder,-2147483647) END,
 CASE WHEN ?5=0 THEN coalesce(clipOrder,0) ELSE coalesce(clipGroupOrder,0) END,lID FROM Main WHERE lID=?1))
 ORDER BY sticky DESC,ord DESC,lID DESC LIMIT ?3)SQL";
        // Only fixed SQL fragments and generated numeric parameter indices.
        // User text, including percent signs and SQL punctuation, is bound.
        std::vector<std::string> bindings;
        auto parameter=[&](const std::string& value){bindings.push_back(value);return std::string("?")+std::to_string(7+bindings.size());};
        if(advanced.active){
            std::string filters;
            for(const auto& term:advanced.terms)filters+=" AND instr(lower(coalesce(m.mText,'')),lower("+parameter(term)+"))>0";
            if(!advanced.app.empty())filters+=" AND EXISTS(SELECT 1 FROM daste_ui_source src WHERE src.clip_id=m.lID AND length(src.owner_exe) BETWEEN 1 AND 128 AND instr(src.owner_exe,'/')=0 AND instr(src.owner_exe,char(92))=0 AND instr(src.owner_exe,':')=0 AND instr(lower(src.owner_exe),lower("+parameter(advanced.app)+"))>0)";
            if(advanced.favorite)filters+=" AND coalesce(m.lDontAutoDelete,0)>0";
            const auto from=sql.find("FROM Main m WHERE m.bIsGroup=0 AND m.lID>0");
            if(from==std::string::npos)throw std::logic_error("Advanced search query anchor");
            sql.insert(from+std::string("FROM Main m WHERE m.bIsGroup=0 AND m.lID>0").size(),filters);
            const auto outer=sql.find("FROM clips WHERE");
            if(outer==std::string::npos)throw std::logic_error("Advanced search layer anchor");
            std::string flags;
            if(advanced.kind)flags+=" kind="+std::to_string(advanced.kind)+" AND";
            if(advanced.pinned)flags+=" sticky<>-2147483647 AND";
            sql.insert(outer+std::string("FROM clips WHERE").size(),flags);
        }
        sqlite3_stmt* raw=nullptr;auto rc=sqlite3_prepare_v2(db_.get(),sql.c_str(),-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw);check(rc);
        const auto literal=advanced.active?std::string_view{}:text;
        check(sqlite3_bind_int64(raw,1,before));check(sqlite3_bind_text(raw,2,literal.empty()?"":literal.data(),static_cast<int>(literal.size()),SQLITE_TRANSIENT));check(sqlite3_bind_int(raw,3,static_cast<int>(limit+1)));check(sqlite3_bind_int(raw,4,kind));check(sqlite3_bind_int64(raw,5,board));check(sqlite3_bind_int(raw,6,favorites?1:0));check(sqlite3_bind_int(raw,7,static_cast<int>(layer)));
        for(std::size_t i=0;i<bindings.size();++i)check(sqlite3_bind_text(raw,int(i+8),bindings[i].data(),int(bindings[i].size()),SQLITE_TRANSIENT));
        std::size_t previewBytes=0;
        std::unordered_map<std::string,std::shared_ptr<const Thumbnail>> icons;
        while((rc=sqlite3_step(raw))==SQLITE_ROW){
            checkCancelled();
            if(p.rows.size()==limit){p.more=true;return p;}
            auto v=reinterpret_cast<const char*>(sqlite3_column_text(raw,1));if(!v)throw std::runtime_error("Panel summary unavailable");
            PanelRow item{sqlite3_column_int64(raw,0),std::string(v,sqlite3_column_bytes(raw,1)),sqlite3_column_int64(raw,2),sqlite3_column_int(raw,3),{},sqlite3_column_int(raw,4)!=0,{},{},sqlite3_column_double(raw,5),sqlite3_column_double(raw,6),sqlite3_column_int64(raw,7),sqlite3_column_int(raw,8),sqlite3_column_int64(raw,9)};
            if(item.kind==2){checkCancelled();item.preview=preview(item.id,previewBytes<8*1024*1024?448:224);previewBytes+=item.preview.bgra.size();}
            if(hasOwner){
                item.ownerExe=ownerExe(item.id);
                if(!item.ownerExe.empty()){
                    const auto key=iconKey(item.ownerExe);auto it=icons.find(key);
                    if(it==icons.end()){
                        auto image=sharedAppIcon(item.ownerExe);
#ifdef _WIN32
                        if(image.bgra.empty())image=registeredOwnerIcon(item.ownerExe);
#endif
                        std::shared_ptr<const Thumbnail> shared;
                        if(!image.bgra.empty())shared=std::make_shared<const Thumbnail>(std::move(image));
                        it=icons.emplace(key,std::move(shared)).first;
                    }
                    item.appIcon=it->second;
                    if(!item.appIcon){auto old=legacyAppIcon(item.id);if(!old.bgra.empty())item.appIcon=std::make_shared<const Thumbnail>(std::move(old));}
                }
            }
            p.rows.push_back(std::move(item));
        }
        if(rc!=SQLITE_DONE)throw std::runtime_error("Panel query failed");
        return p;
    }
    // Both layers use the same SQLite read snapshot so a concurrent sticky change
    // cannot duplicate or omit a record between the two SELECT statements.
    std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board=0,bool favorites=false){
        check(sqlite3_exec(db_.get(),"BEGIN",nullptr,nullptr,nullptr));
        try{auto pins=queryPanel(text,0,200,kind,board,favorites,HistoryLayer::pinned,false);auto ordinary=queryPanel(text,before,limit,kind,board,favorites,HistoryLayer::ordinary);pins.boards=ordinary.boards;check(sqlite3_exec(db_.get(),"COMMIT",nullptr,nullptr,nullptr));return {std::move(pins),std::move(ordinary)};}
        catch(...){sqlite3_exec(db_.get(),"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
    HistoryPage query(std::string_view text={},std::int64_t before=0,std::size_t limit=50) {
        if(text.size()>4096 || before<0 || !limit || limit>200) throw std::invalid_argument("Invalid history query");
        sqlite3_stmt* raw=nullptr;
        const char* sql="SELECT lID,substr(coalesce(mText,''),1,512) FROM Main WHERE bIsGroup=0 AND lID>0 AND (?1=0 OR lID<?1) AND (?2='' OR instr(coalesce(mText,''),?2)>0) ORDER BY lID DESC LIMIT ?3";
        int rc=sqlite3_prepare_v2(db_.get(),sql,-1,&raw,nullptr);
        std::unique_ptr<sqlite3_stmt,Finalize> stmt(raw); check(rc);
        check(sqlite3_bind_int64(raw,1,before));
        check(sqlite3_bind_text(raw,2,text.empty()?"":text.data(),static_cast<int>(text.size()),SQLITE_TRANSIENT));
        check(sqlite3_bind_int(raw,3,static_cast<int>(limit+1)));
        HistoryPage page;
        while((rc=sqlite3_step(raw))==SQLITE_ROW) {
            checkCancelled();
            if(page.rows.size()==limit) { page.more=true; return page; }
            const auto* value=reinterpret_cast<const char*>(sqlite3_column_text(raw,1));
            if(!value) throw std::runtime_error("History summary unavailable");
            page.rows.push_back({sqlite3_column_int64(raw,0),std::string(value,sqlite3_column_bytes(raw,1))});
        }
        if(rc!=SQLITE_DONE) throw std::runtime_error("History query failed");
        return page;
    }
};
}
