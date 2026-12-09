#pragma once

#include "DasteStore.h"
#include "ClipPreview.h"
#include "../Storage/PanelHistoryRepository.h"
#include "../Adapters/SqliteWrite.h"

namespace dk::standalone {

// Invoked on the history worker. The store owns the connection and all
// operations using it are serialized by its existing mutex.
class StandaloneHistoryRepository final : public IPanelHistoryRepository {
    DasteStore& store_;
    ImageDecoder pngDecoder_;

    static int cardKind(const ClipboardPayload& payload, std::string_view summary) {
        if (payload.contains(ClipboardFormatId::png) || payload.contains(ClipboardFormatId::dib) ||
            payload.contains(ClipboardFormatId::dibV5)) return 2;
        if (payload.contains(ClipboardFormatId::fileDrop)) return 4;
        if (summary.starts_with("https://") || summary.starts_with("http://")) return 3;
        if (payload.contains(ClipboardFormatId::html) || payload.contains(ClipboardFormatId::richText)) return 5;
        return 1;
    }

    PanelPage layer(std::string_view text, std::int64_t before, std::size_t limit,
                    int kind, std::int64_t board, bool favorites, bool pinned) {
        auto stmt = sqlite_write::prepare(store_.db_,
            "SELECT id,preview,source,last_seen_ms,favorite,payload FROM clips"
            " WHERE pinned=?1 AND (?2=0 OR id<?2) AND instr(preview,?3)>0"
            " AND (?4=0 OR favorite=1)"
            " AND (?5=0 OR id IN(SELECT clip_id FROM board_clips WHERE board_id=?5)) ORDER BY id DESC");
        sqlite_write::integer(stmt.get(), 1, pinned);
        sqlite_write::integer(stmt.get(), 2, before);
        sqlite_write::require(sqlite3_bind_text(stmt.get(), 3, text.empty() ? "" : text.data(),
            static_cast<int>(text.size()), SQLITE_TRANSIENT) == SQLITE_OK);
        sqlite_write::integer(stmt.get(), 4, favorites);
        sqlite_write::integer(stmt.get(), 5, board);
        PanelPage page;
        int rc;
        while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
            const auto* bytes = static_cast<const std::uint8_t*>(sqlite3_column_blob(stmt.get(), 5));
            auto payload = sync::decodeClip(bytes, sqlite3_column_bytes(stmt.get(), 5));
            if (!payload) continue;
            const auto* summary = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
            const auto* owner = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 2));
            sqlite_write::require(summary && owner);
            PanelRow row{};
            row.id = sqlite3_column_int64(stmt.get(), 0);
            row.summary = summary;
            row.ownerExe = owner;
            row.date = sqlite3_column_int64(stmt.get(), 3) / 1000;
            row.favorite = sqlite3_column_int(stmt.get(), 4) != 0;
            row.bytes = static_cast<std::int64_t>(payload->totalBytes());
            row.kind = cardKind(*payload, row.summary);
            if (kind && kind != row.kind) continue;
            if (page.rows.size() == limit) {
                page.more = true;
                return page;
            }
            row.sortOrder = static_cast<double>(row.id);
            if (pinned) row.stickyOrder = row.sortOrder;
            page.rows.push_back(std::move(row));
        }
        sqlite_write::require(rc == SQLITE_DONE);
        return page;
    }
public:
    explicit StandaloneHistoryRepository(DasteStore& store, ImageDecoder pngDecoder = {})
        : store_(store), pngDecoder_(std::move(pngDecoder)) {}

    std::pair<PanelPage, PanelPage> queryLayers(std::string_view text, std::int64_t before,
        std::size_t limit, int kind, std::int64_t board, bool favorites) override {
        if (text.size() > 4096 || before < 0 || limit == 0 || limit > 200 || kind < 0 || kind > 6 || board < 0)
            throw std::invalid_argument("Invalid panel history query");
        auto boards = store_.boards();
        std::lock_guard lock(store_.mutex_);
        sqlite_write::require(store_.db_ != nullptr);
        auto pinned = layer(text, 0, 200, kind, board, favorites, true);
        auto recent = layer(text, before, limit, kind, board, favorites, false);
        for (auto& item : boards) recent.boards.push_back({item.id, std::move(item.name)});
        return {std::move(pinned), std::move(recent)};
    }

    ClipDetail detail(std::int64_t id) override {
        auto payload = store_.load(id);
        if (!payload) return {};
        auto preview = makeClipPreview(*payload, pngDecoder_);
        ClipDetail result;
        result.id = id;
        result.summary = DasteStore::previewOf(*payload);
        result.text = std::move(preview.text);
        result.image = std::move(preview.image);
        if (const auto* drop = payload->find(ClipboardFormatId::fileDrop))
            result.files = dropFiles(drop->bytes.data(), drop->bytes.size());
        return result;
    }

    RepositoryPage query(const HistoryQueryRequest& request) override {
        if (!validHistoryQuery(request)) throw std::invalid_argument("Invalid history query");
        std::lock_guard lock(store_.mutex_);
        sqlite_write::require(store_.db_ != nullptr);
        auto stmt = sqlite_write::prepare(store_.db_,
            "SELECT id,substr(preview,1,512) FROM clips WHERE (?1=0 OR id<?1)"
            " AND (?2='' OR instr(preview,?2)>0) ORDER BY id DESC LIMIT ?3");
        sqlite_write::integer(stmt.get(), 1, request.before);
        sqlite_write::require(sqlite3_bind_text(stmt.get(), 2, request.text.c_str(),
            static_cast<int>(request.text.size()), SQLITE_TRANSIENT) == SQLITE_OK);
        sqlite_write::integer(stmt.get(), 3, request.limit + 1);
        RepositoryPage page;
        int rc;
        while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
            if (page.records.size() == request.limit) {
                page.hasMore = true;
                return page;
            }
            const auto* summary = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
            sqlite_write::require(summary != nullptr);
            page.records.push_back({sqlite3_column_int64(stmt.get(), 0), summary});
        }
        sqlite_write::require(rc == SQLITE_DONE);
        return page;
    }

    HistoryMutationResult mutate(const HistoryMutationRequest& request) override {
        using K = HistoryMutationKind;
        if (!validHistoryMutation(request))
            return {RepositoryStatus::invalidRequest};

        const char* sql = nullptr;
        switch (request.kind) {
        case K::favorite: sql = "UPDATE clips SET favorite=?2 WHERE id=?1"; break;
        case K::pin: sql = "UPDATE clips SET pinned=?2 WHERE id=?1"; break;
        case K::remove: sql = "DELETE FROM clips WHERE id=?1"; break;
        default: return {RepositoryStatus::invalidRequest};
        }

        std::lock_guard lock(store_.mutex_);
        if (!store_.exec("BEGIN IMMEDIATE")) return {};
        struct Rollback {
            DasteStore& store;
            bool committed = false;
            ~Rollback() { if (!committed) store.exec("ROLLBACK"); }
        } tx{store_};
        try {
            auto stmt = sqlite_write::prepare(store_.db_, sql);
            for (auto id : request.ids) {
                sqlite_write::integer(stmt.get(), 1, id);
                if (request.kind != K::remove)
                    sqlite_write::integer(stmt.get(), 2, request.enabled);
                sqlite_write::changed(store_.db_, stmt.get(), 1);
                sqlite_write::require(sqlite3_reset(stmt.get()) == SQLITE_OK);
            }
            tx.committed = store_.exec("COMMIT");
            if (tx.committed) return {RepositoryStatus::committed, request.ids.size()};
        } catch (const std::exception&) {}
        return {};
    }
};

}
