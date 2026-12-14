#pragma once
#include "HistoryRepository.h"
#include "PreviewRevision.h"
#include "../Models/HistoryPresentation.h"
#include <memory>
#include <string_view>
#include <utility>
namespace dk {
struct HistoryRow { std::int64_t id; std::string summary; };
struct PanelRow { std::int64_t id; std::string summary; std::int64_t date; int kind; Thumbnail preview; bool favorite=false; std::string ownerExe; std::shared_ptr<const Thumbnail> appIcon; double sortOrder=0,stickyOrder=-2147483647.; std::int64_t bytes=0; int summaryChars=0; std::int64_t crc=0; bool partial=false; std::string savedFormats; std::string ownerLabel; };
struct Board { std::int64_t id; std::string title; };
struct ClipDetail { std::int64_t id=0; std::u16string text; std::string summary; bool truncated=false; Thumbnail image; FileList files; std::string markup; bool htmlMarkup=false; bool markupTruncated=false; PreviewSnapshot revision; };
enum class HistoryLayer { combined=0, pinned=1, ordinary=2 };
struct PanelPage { std::vector<PanelRow> rows; bool more=false; std::vector<Board> boards; };
struct HistoryPage { std::vector<HistoryRow> rows; bool more=false; };

// Immutable edit input scoped to the selected repository. Legacy CRC is
// backend-provided revision metadata, not a globally unique content ID.
struct HistoryEditRequest{
 std::int64_t source=0;
 PreviewSnapshot revision;
 std::u16string description,text;
 std::string rtf;
 int crc=0;
 bool updateDescription=true;
};
struct HistoryEditResult{
 std::int64_t saved=0,backup=0;
 bool conflict=false;
 int crc=0;
};
class IHistoryViewRepository:public IHistoryRepository{
public:
 virtual std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board=0,bool favorites=false)=0;
 virtual ClipDetail detail(std::int64_t id)=0;
 virtual HistoryEditResult saveEdit(const HistoryEditRequest&,bool overwrite)=0;
};
}
