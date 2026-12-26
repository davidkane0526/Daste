#pragma once
#include "SettingsStore.h"
#include "ApplicationRules.h"
#include "ShortcutRegistry.h"
#include "ApplicationHost.h"
#include "EngineCompatibility.h"
#include "ClipboardLoadPort.h"
#include "DragPayload.h"
#include "../Core/ClipboardPayload.h"
#include "../Storage/HistoryViewRepository.h"
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
namespace dk {
// Safe defaults for optional operations. Each provider opts in explicitly.
struct BackendCapabilities {
 bool pasteScripts=false;
 bool searchModes=false;
 bool imageComposition=false;
};
struct HistoryReadStats{std::uint64_t thumbnailHits=0,thumbnailMisses=0;std::size_t thumbnailBytes=0;};
// A read session belongs to one worker and one repository scope; cancellation
// is borrowed only for a single call, never stored between operations.
class IHistoryReadSession{
public:
 virtual ~IHistoryReadSession()=default;
 virtual std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board,bool favorites,const std::atomic_bool& cancel)=0;
 virtual ClipDetail detail(std::int64_t id,const std::atomic_bool& cancel)=0;
 // A read-only check of ONE explicitly approved visible card. No fallback
 // to preview, paste, clipboard or a different data provider.
 virtual bool matchesLocalRaster(std::int64_t,std::int64_t){return false;}
 virtual bool matchesLocalPlainText(std::int64_t,std::int64_t,std::u16string_view){return false;}
 virtual HistoryReadStats stats()const noexcept=0;
};
// One composition seam, not a monolithic service. Concrete providers own
// native caches, settings persistence, script support and data preparation.
// Lifetime: host owns provider, drains workers before replacing it.
// No promise of dynamic DLL ABI or runtime hot-swapping.
class IApplicationBackend{
public:
 virtual ~IApplicationBackend()=default;
 virtual BackendCapabilities capabilities()const noexcept{return {};}
 // Worker prepares owned bytes. Only the clipboard owner may stage the result.
 virtual ClipboardPayload composeImages(const std::vector<ClipId>&,bool){return {};}
 // Call on the UI thread; the returned read-only task runs on a worker.
 virtual std::function<DragPayload()> dragLoader(std::vector<ClipId>){return {};}
 virtual bool stageImage(const ClipboardPayload&)noexcept{return false;}
 virtual bool stagePayload(const ClipboardPayload&)noexcept{return false;}
 virtual rules::Book* applicationRules()noexcept{return nullptr;}
 virtual ISettingsStore& settings()noexcept=0;
 virtual IHistoryLocation& historyLocation()noexcept=0;
 virtual IShortcutRegistry& shortcuts()noexcept=0;
 virtual IStartupPort& startup()noexcept=0;
 virtual ICaptureControl& captureControl()noexcept=0;
 virtual IEngineCompatibility& engineCompatibility()noexcept=0;
 virtual std::unique_ptr<IHistoryViewRepository> openHistory(std::string scope)=0;
 virtual std::shared_ptr<IHistoryReadSession> openReadSession(std::string scope)=0;
 virtual std::unique_ptr<IClipboardLoadPort> clipboardLoader(std::u16string_view script)=0;
 virtual std::optional<HistoryEditRequest> prepareHistoryEdit(std::int64_t source,std::u16string_view text,const std::string& rtf,const PreviewSnapshot& revision)=0;
};
}
