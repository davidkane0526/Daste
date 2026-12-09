#pragma once

#include "../Core/ClipboardPayload.h"
#include <sqlite3.h>
#include <memory>
#include <optional>
#include <atomic>
#include <string>
#include <string_view>

namespace dk::standalone {

struct LegacyImportScan {
    std::int64_t clips=0, boards=0, pinned=0, favorites=0, unsupportedClips=0;
};

// Only local migration uses these names. Network admission has its own allowlist.
inline std::optional<ClipboardFormatId> legacyImportFormat(std::string_view name) noexcept {
    using Format=ClipboardFormatId;
    constexpr std::pair<std::string_view,Format> formats[]{
        {"CF_UNICODETEXT",Format::unicodeText}, {"CF_TEXT",Format::ansiText},
        {"Rich Text Format",Format::richText}, {"HTML Format",Format::html},
        {"PNG",Format::png}, {"CF_DIB",Format::dib}, {"CF_DIBV5",Format::dibV5},
        {"CF_HDROP",Format::fileDrop}, {"CF_LOCALE",Format::windowsLocale}
    };
    for(const auto& [legacy,format]:formats)
        if(name==legacy)return format;
    return {};
}

inline std::optional<LegacyImportScan> inspectLegacyHistory(std::string_view path,const std::atomic_bool* stop=nullptr) {
    if(path.empty()||path.size()>4096||path.find('\0')!=path.npos||(stop&&stop->load()))return {};
    sqlite3* connection=nullptr;
    const std::string filename(path);
    const auto open=sqlite3_open_v2(filename.c_str(),&connection,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> source(connection,sqlite3_close);
    if(open!=SQLITE_OK)return {};
    sqlite3_busy_timeout(source.get(),1000);
    if(stop)sqlite3_progress_handler(source.get(),2000,[](void* context){
        return (*static_cast<const std::atomic_bool**>(context))->load()?1:0;
    },&stop);
    if(sqlite3_exec(source.get(),"PRAGMA trusted_schema=OFF; PRAGMA query_only=ON; BEGIN",
                   nullptr,nullptr,nullptr)!=SQLITE_OK)return {};

    sqlite3_stmt* statement=nullptr;
    const auto prepared=sqlite3_prepare_v2(source.get(),
        "SELECT m.lID,m.bIsGroup,coalesce(m.lDontAutoDelete,0)>0,"
        " coalesce(m.stickyClipOrder,-2147483647)>-2147483647"
        " OR coalesce(m.stickyClipGroupOrder,-2147483647)>-2147483647,"
        " d.strClipBoardFormat,typeof(d.ooData),length(d.ooData)"
        " FROM Main m LEFT JOIN Data d ON d.lParentID=m.lID ORDER BY m.lID,d.lID",
        -1,&statement,nullptr);
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> rows(statement,sqlite3_finalize);
    if(prepared!=SQLITE_OK)return {};

    LegacyImportScan result;
    std::int64_t currentId=0;
    bool board=false, supported=true, hasContent=false;
    std::uint32_t seenFormats=0;
    std::size_t encodedBytes=8;
    const auto finishClip=[&]{
        if(currentId>0&&!board&&(!supported||!hasContent))++result.unsupportedClips;
    };
    int status=SQLITE_OK;
    while((status=sqlite3_step(rows.get()))==SQLITE_ROW){
        const auto id=sqlite3_column_int64(rows.get(),0);
        if(id<=0)return {};
        if(id!=currentId){
            finishClip();
            currentId=id;
            board=sqlite3_column_int(rows.get(),1)!=0;
            supported=true;hasContent=false;seenFormats=0;encodedBytes=8;
            if(board)++result.boards;
            else{
                ++result.clips;
                result.favorites+=sqlite3_column_int(rows.get(),2)!=0;
                result.pinned+=sqlite3_column_int(rows.get(),3)!=0;
            }
        }
        if(board||!supported)continue;
        const auto* name=reinterpret_cast<const char*>(sqlite3_column_text(rows.get(),4));
        const auto* type=reinterpret_cast<const char*>(sqlite3_column_text(rows.get(),5));
        const auto bytes=sqlite3_column_int64(rows.get(),6);
        const auto format=name?legacyImportFormat(std::string_view(name,sqlite3_column_bytes(rows.get(),4))):std::nullopt;
        if(!format||!type||std::string_view(type)!="blob"||bytes<=0||encodedBytes>ClipboardPayload::maxBytes-10||
           bytes>static_cast<std::int64_t>(ClipboardPayload::maxBytes-encodedBytes-10)||
           (*format==ClipboardFormatId::windowsLocale&&bytes!=4)){
            supported=false;continue;
        }
        const auto mask=std::uint32_t{1}<<static_cast<unsigned>(*format);
        if(seenFormats&mask){supported=false;continue;}
        seenFormats|=mask;
        encodedBytes+=static_cast<std::size_t>(bytes)+10;
        hasContent=hasContent||*format!=ClipboardFormatId::windowsLocale;
    }
    if(status!=SQLITE_DONE)return {};
    finishClip();
    return result;
}

}
