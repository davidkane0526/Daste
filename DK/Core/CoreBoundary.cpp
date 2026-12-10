#include "ClipboardPayload.h"
#include "DeviceIdentity.h"
#include "PairingSession.h"
#include "SyncSetup.h"
#include "ClipboardCaptureCoordinator.h"
#include "ClipboardCaptureSource.h"
#include "NativeCapturePipeline.h"
#include "ClipboardLoadPort.h"
#include "PasteTargetPort.h"
#include "HistoryRepository.h"
#include "HistoryViewRepository.h"
#include "SettingsStore.h"
#include "ApplicationBackend.h"
#include "PanelBackendAccess.h"
#include "BackendOwner.h"
#include "NativeTrialArchiveContract.h"
#include "BackendTrialPolicy.h"
#include "ApplicationHost.h"
#include "ShortcutRegistry.h"
#include "ClipboardPayloadWriter.h"
#include "PayloadClipboardLoader.h"
#include "CaptureMailbox.h"
#include "CaptureCommitPort.h"
#include "SyncHistoryStore.h"
#include "EngineCompatibility.h"
#include "CaptureQueuePump.h"
#include "PersistentSyncEngine.h"
#include "PayloadProtector.h"
#if defined(_WINDOWS_) || defined(_INC_WINDOWS) || defined(SQLITE3_H)
#error Native OS or SQLite header leaked into the portable library
#endif
namespace dk::core {
int compiledBoundaryVersion() noexcept {return 130;}
}
