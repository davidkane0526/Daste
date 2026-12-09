#pragma once

#include "HistoryRepository.h"
#include "../Adapters/PreviewSnapshot.h"
#include "../UI/Renderer/DibThumbnail.h"
#include "../UI/Renderer/PreviewContent.h"
#include <memory>
#include <string_view>
#include <utility>

namespace dk {
struct PanelRow { std::int64_t id; std::string summary; std::int64_t date; int kind; Thumbnail preview; bool favorite=false; std::string ownerExe; std::shared_ptr<const Thumbnail> appIcon; double sortOrder=0,stickyOrder=-2147483647.; std::int64_t bytes=0; int summaryChars=0; std::int64_t crc=0; };
struct Board { std::int64_t id; std::string title; };
struct ClipDetail { std::int64_t id=0; std::u16string text; std::string summary; bool truncated=false; Thumbnail image; FileList files; std::string markup; bool htmlMarkup=false; bool markupTruncated=false; PreviewSnapshot revision; };
struct PanelPage { std::vector<PanelRow> rows; bool more=false; std::vector<Board> boards; };

class IPanelHistoryRepository : public IHistoryRepository {
public:
    virtual std::pair<PanelPage, PanelPage> queryLayers(std::string_view text, std::int64_t before,
        std::size_t limit, int kind, std::int64_t board, bool favorites) = 0;
    virtual ClipDetail detail(std::int64_t id) = 0;
};
}
