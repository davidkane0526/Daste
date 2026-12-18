#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <tcpmib.h>
#include <udpmib.h>
#include <netfw.h>
#include <oleauto.h>
#include <shlobj.h>
#include <wincrypt.h>
#include <sqlite3.h>

#include "WindowsMcpKernel.h"
#include "ApplicationBackend.h"
#include "AutoCaptureMailbox.h"
#include "StartupSyncConfig.h"
#include "WindowsIPhoneClipboard.h"
#include "WindowsIPhoneProbe.h"
#include "../Sync/AppleCryptexDdi.h"
#include "../Sync/AppleRemotePairing.h"
#include "../Sync/ClipPayload.h"
#include "../Sync/WindowsCertificatePin.h"
#include "../Sync/WindowsCertificateStore.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace dk::win32 {
namespace {

std::string wideToUtf8(std::wstring_view ws) {
    if (ws.empty()) return {};
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<std::size_t>(needed), '\0');
    if (WideCharToMultiByte(
            CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()),
            out.data(), needed, nullptr, nullptr) <= 0) {
        return {};
    }
    return out;
}

std::string u16ToUtf8(std::u16string_view s) {
    if (s.empty()) return {};
    return wideToUtf8(std::wstring_view(reinterpret_cast<const wchar_t*>(s.data()), s.size()));
}

std::string utf16LeToUtf8(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < 2) return {};
    std::size_t wcharCount = bytes.size() / 2;
    const auto* ptr = reinterpret_cast<const wchar_t*>(bytes.data());
    for (std::size_t i = 0; i < wcharCount; ++i) {
        if (ptr[i] == L'\0') {
            wcharCount = i;
            break;
        }
    }
    if (wcharCount == 0) return {};
    return wideToUtf8(std::wstring_view(ptr, wcharCount));
}

std::string hexBytes(std::span<const std::uint8_t> bytes) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (std::uint8_t b : bytes) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

std::string formatFileTimeIso(const FILETIME& ft) {
    SYSTEMTIME st{};
    if (!FileTimeToSystemTime(&ft, &st)) return {};
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02uT%02u:%02u:%02uZ",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return std::string(buf);
}

std::string formatIpv4(DWORD netOrderAddr) {
    in_addr addr{};
    addr.s_addr = netOrderAddr;
    char buf[INET_ADDRSTRLEN]{};
    return InetNtopA(AF_INET, &addr, buf, sizeof(buf)) ? std::string(buf) : std::string{};
}

std::string formatIpv6(const BYTE* bytes16) {
    in6_addr addr{};
    std::memcpy(&addr, bytes16, 16);
    char buf[INET6_ADDRSTRLEN]{};
    return InetNtopA(AF_INET6, &addr, buf, sizeof(buf)) ? std::string(buf) : std::string{};
}

const char* tcpStateName(DWORD state) noexcept {
    switch (state) {
    case MIB_TCP_STATE_CLOSED: return "Closed";
    case MIB_TCP_STATE_LISTEN: return "Listen";
    case MIB_TCP_STATE_SYN_SENT: return "SynSent";
    case MIB_TCP_STATE_SYN_RCVD: return "SynRcvd";
    case MIB_TCP_STATE_ESTAB: return "Established";
    case MIB_TCP_STATE_FIN_WAIT1: return "FinWait1";
    case MIB_TCP_STATE_FIN_WAIT2: return "FinWait2";
    case MIB_TCP_STATE_CLOSE_WAIT: return "CloseWait";
    case MIB_TCP_STATE_CLOSING: return "Closing";
    case MIB_TCP_STATE_LAST_ACK: return "LastAck";
    case MIB_TCP_STATE_TIME_WAIT: return "TimeWait";
    case MIB_TCP_STATE_DELETE_TCB: return "DeleteTcb";
    default: return "Bound";
    }
}

const char* iphonePhaseName(IPhoneSyncPhase phase) noexcept {
    switch (phase) {
    case IPhoneSyncPhase::stopped: return "stopped";
    case IPhoneSyncPhase::notPaired: return "notPaired";
    case IPhoneSyncPhase::legacyPairingNeedsRepair: return "legacyPairingNeedsRepair";
    case IPhoneSyncPhase::identityMismatch: return "identityMismatch";
    case IPhoneSyncPhase::ddiMissing: return "ddiMissing";
    case IPhoneSyncPhase::pasteboardUnavailable: return "pasteboardUnavailable";
    case IPhoneSyncPhase::discovering: return "discovering";
    case IPhoneSyncPhase::connecting: return "connecting";
    case IPhoneSyncPhase::connected: return "connected";
    case IPhoneSyncPhase::endpointUnreachable: return "endpointUnreachable";
    case IPhoneSyncPhase::phoneAway: return "phoneAway";
    case IPhoneSyncPhase::backoff: return "backoff";
    }
    return "unknown";
}

const char* captureIssueName(sync::CaptureIssue issue) noexcept {
    using I = sync::CaptureIssue;
    switch (issue) {
    case I::none: return "none";
    case I::privacyMarker: return "privacyMarker";
    case I::unknownFormat: return "unknownFormat";
    case I::unknownOwner: return "unknownOwner";
    case I::appExcluded: return "appExcluded";
    case I::formatOrSize: return "formatOrSize";
    case I::staleObservation: return "staleObservation";
    case I::mailboxFull: return "mailboxFull";
    case I::queued: return "queued";
    case I::storageRejected: return "storageRejected";
    }
    return "unknown";
}

const char* pairingLoadStatusName(sync::apple::PairingLoadStatus st) noexcept {
    using S = sync::apple::PairingLoadStatus;
    switch (st) {
    case S::ok: return "ok";
    case S::notFound: return "notFound";
    case S::legacyMissingDeviceKey: return "legacyMissingDeviceKey";
    case S::invalid: return "invalid";
    }
    return "unknown";
}

const char* usbProbeResultName(IPhoneProbeResult r) noexcept {
    using R = IPhoneProbeResult;
    switch (r) {
    case R::sdkUnavailable: return "sdkUnavailable";
    case R::appleServiceUnavailable: return "appleServiceUnavailable";
    case R::noUsbDevice: return "noUsbDevice";
    case R::multipleUsbDevices: return "multipleUsbDevices";
    case R::missingTrust: return "missingTrust";
    case R::usbTunnelUnavailable: return "usbTunnelUnavailable";
    case R::ddiRequired: return "ddiRequired";
    case R::pasteboardUnavailable: return "pasteboardUnavailable";
    case R::pasteboardAvailable: return "pasteboardAvailable";
    case R::remotePairingAlreadySaved: return "remotePairingAlreadySaved";
    case R::remotePairingFailed: return "remotePairingFailed";
    case R::remotePairingSaveFailed: return "remotePairingSaveFailed";
    case R::remotePairingSaved: return "remotePairingSaved";
    }
    return "unknown";
}

int parseIntArg(const mcp::json::Value& args, std::string_view key, int fallback, int minVal, int maxVal) {
    const auto& v = args[key];
    if (v.kind != mcp::json::Value::integer) return fallback;
    try {
        const long long parsed = std::stoll(v.text);
        if (parsed < minVal) return minVal;
        if (parsed > maxVal) return maxVal;
        return static_cast<int>(parsed);
    } catch (...) {
        return fallback;
    }
}

struct SqliteCloser {
    void operator()(sqlite3* db) const noexcept {
        if (db) sqlite3_close(db);
    }
};
using SqlitePtr = std::unique_ptr<sqlite3, SqliteCloser>;

struct StmtCloser {
    void operator()(sqlite3_stmt* s) const noexcept {
        if (s) sqlite3_finalize(s);
    }
};
using StmtPtr = std::unique_ptr<sqlite3_stmt, StmtCloser>;

SqlitePtr openReadOnlyDb(const std::string& utf8Path) {
    if (utf8Path.empty()) return {};
    sqlite3* raw = nullptr;
    if (sqlite3_open_v2(utf8Path.c_str(), &raw, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (raw) sqlite3_close(raw);
        return {};
    }
    sqlite3_busy_timeout(raw, 1500);
    return SqlitePtr(raw);
}

std::string activeHistoryDbUtf8(const McpKernelContext& ctx) {
    if (!ctx.backend) return {};
    return u16ToUtf8(ctx.backend->historyLocation().activeLocation());
}

std::string activeSyncDbUtf8(const McpKernelContext& ctx) {
    const auto hist = activeHistoryDbUtf8(ctx);
    return hist.empty() ? std::string{} : hist + ".sync.db";
}

std::string jsonDiscoveryBlock(const IPhoneDiscoveryDiagnostics& d) {
    std::ostringstream oss;
    oss << "{"
        << "\"lanInterfaceCount\":" << d.lanInterfaceCount
        << ",\"dnsServiceBrowseStarted\":" << d.dnsServiceBrowseStarted
        << ",\"rawMdnsQueriesSent\":" << d.rawMdnsQueriesSent
        << ",\"multicastPort5353Sockets\":" << d.multicastPort5353Sockets
        << ",\"sawRemotePairingServices\":" << d.sawRemotePairingServices
        << ",\"authTagMismatches\":" << d.authTagMismatches
        << ",\"matchedEndpoints\":" << d.matchedEndpoints
        << ",\"matchedViaRawMdns\":" << (d.matchedViaRawMdns ? "true" : "false")
        << ",\"rxMulticastDelta\":" << d.rxMulticastDelta
        << ",\"multicastBlockedSuspected\":" << (d.multicastBlockedSuspected ? "true" : "false")
        << ",\"observedServices\":[";
    for (std::size_t i = 0; i < d.observedServices.size(); ++i) {
        const auto& svc = d.observedServices[i];
        if (i) oss << ',';
        oss << "{\"instanceName\":" << mcp::json::quote(svc.instanceName)
            << ",\"targetHost\":" << mcp::json::quote(svc.targetHost)
            << ",\"port\":" << svc.port
            << ",\"identifier\":" << mcp::json::quote(svc.identifier)
            << ",\"authTagB64\":" << mcp::json::quote(svc.authTagB64)
            << ",\"authTagMatched\":" << (svc.authTagMatched ? "true" : "false")
            << ",\"ipv4s\":[";
        for (std::size_t j = 0; j < svc.ipv4s.size(); ++j) {
            if (j) oss << ',';
            oss << mcp::json::quote(formatIpv4(svc.ipv4s[j].s_addr));
        }
        oss << "],\"ipv6s\":[";
        for (std::size_t j = 0; j < svc.ipv6s.size(); ++j) {
            if (j) oss << ',';
            oss << mcp::json::quote(formatIpv6(svc.ipv6s[j].u.Byte));
        }
        oss << "]}";
    }
    oss << "]}";
    return oss.str();
}

std::string jsonPairingRecordBlock() {
    const auto path = sync::apple::defaultPairingRecordPath();
    sync::apple::IPhonePairingRecord rec;
    const auto st = sync::apple::loadPairingRecord(path, rec);
    std::ostringstream oss;
    oss << "{\"status\":" << mcp::json::quote(pairingLoadStatusName(st))
        << ",\"path\":" << mcp::json::quote(wideToUtf8(path.wstring()));
    if (st == sync::apple::PairingLoadStatus::ok) {
        oss << ",\"version\":" << rec.version
            << ",\"hostIdentifier\":" << mcp::json::quote(rec.hostIdentifier)
            << ",\"deviceIdentifier\":" << mcp::json::quote(rec.deviceIdentifier)
            << ",\"deviceUdid\":" << mcp::json::quote(rec.deviceUdid)
            << ",\"deviceName\":" << mcp::json::quote(rec.deviceName)
            << ",\"deviceModel\":" << mcp::json::quote(rec.deviceModel)
            << ",\"lastEndpoint\":" << mcp::json::quote(rec.lastEndpoint)
            << ",\"hostPublicKeyHex\":" << mcp::json::quote(hexBytes(rec.hostPublicKey))
            << ",\"devicePublicKeyHex\":" << mcp::json::quote(hexBytes(rec.devicePublicKey))
            << ",\"altIrkHex\":" << mcp::json::quote(hexBytes(rec.altIrk));
    }
    oss << "}";
    return oss.str();
}

struct TrustedPeerRow {
    std::string id;
    std::string name;
    std::string pin;
    int trustState = 0;
};

struct SyncDbIdentity {
    std::string deviceId;
    std::string displayName;
    std::string certPin;
    std::vector<TrustedPeerRow> peers;
};

SyncDbIdentity readSyncDbIdentity(const McpKernelContext& ctx) {
    SyncDbIdentity out;
    auto db = openReadOnlyDb(activeSyncDbUtf8(ctx));
    if (!db) return out;
    {
        sqlite3_stmt* raw = nullptr;
        if (sqlite3_prepare_v2(db.get(), "SELECT device_uuid, display_name FROM dk_local_identity WHERE singleton=1", -1, &raw, nullptr) == SQLITE_OK) {
            StmtPtr q(raw);
            if (sqlite3_step(q.get()) == SQLITE_ROW) {
                if (const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 0))) out.deviceId = p;
                if (const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 1))) out.displayName = p;
            }
        }
    }
    {
        sqlite3_stmt* raw = nullptr;
        if (sqlite3_prepare_v2(db.get(), "SELECT pin FROM dk_local_certificate WHERE singleton=1", -1, &raw, nullptr) == SQLITE_OK) {
            StmtPtr q(raw);
            if (sqlite3_step(q.get()) == SQLITE_ROW) {
                if (const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 0))) out.certPin = p;
            }
        }
    }
    {
        sqlite3_stmt* raw = nullptr;
        if (sqlite3_prepare_v2(db.get(), "SELECT device_uuid, display_name, public_key_fingerprint, trust_state FROM dk_devices", -1, &raw, nullptr) == SQLITE_OK) {
            StmtPtr q(raw);
            while (sqlite3_step(q.get()) == SQLITE_ROW) {
                TrustedPeerRow row;
                if (const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 0))) row.id = p;
                if (const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 1))) row.name = p;
                if (const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 2))) row.pin = p;
                row.trustState = sqlite3_column_int(q.get(), 3);
                out.peers.push_back(std::move(row));
            }
        }
    }
    return out;
}

std::filesystem::path diagnosticsDirPath() {
    wchar_t buf[MAX_PATH]{};
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buf) != S_OK) return {};
    return std::filesystem::path(buf) / L"Daste" / L"Diagnostics";
}

std::pair<std::string, std::vector<std::string>> readLatestDiagLogTail(int maxLines) {
    const auto dir = diagnosticsDirPath();
    if (dir.empty() || !std::filesystem::exists(dir)) return {};
    std::filesystem::path newest;
    std::filesystem::file_time_type newestTime{};
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        const auto name = entry.path().filename().wstring();
        if (name.rfind(L"Daste-", 0) != 0 || entry.path().extension() != L".log") continue;
        const auto t = entry.last_write_time(ec);
        if (newest.empty() || t > newestTime) {
            newest = entry.path();
            newestTime = t;
        }
    }
    if (newest.empty()) return {};
    std::ifstream in(newest, std::ios::binary);
    if (!in) return {wideToUtf8(newest.wstring()), {}};
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        if (lines.size() > static_cast<std::size_t>(maxLines) * 2) {
            lines.erase(lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>(lines.size() - static_cast<std::size_t>(maxLines)));
        }
    }
    if (lines.size() > static_cast<std::size_t>(maxLines)) {
        lines.erase(lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>(lines.size() - static_cast<std::size_t>(maxLines)));
    }
    return {wideToUtf8(newest.wstring()), std::move(lines)};
}

std::string processNameByPid(DWORD pid) {
    if (pid == 0) return "Idle";
    if (pid == 4) return "System";
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return {};
    wchar_t buf[MAX_PATH]{};
    DWORD len = MAX_PATH;
    std::string name;
    if (QueryFullProcessImageNameW(h, 0, buf, &len) && len > 0) {
        const wchar_t* slash = wcsrchr(buf, L'\\');
        name = wideToUtf8(slash ? slash + 1 : buf);
    }
    CloseHandle(h);
    return name;
}

std::string buildKernelOverview(const McpKernelContext& ctx) {
    const auto diag = ctx.sampleDiagnostic ? ctx.sampleDiagnostic() : app::NativeDiagnosticResult{};
    const auto& s = diag.snapshot;
    const auto histDb = activeHistoryDbUtf8(ctx);
    const auto syncDb = activeSyncDbUtf8(ctx);
    std::int64_t clipCount = -1;
    if (auto db = openReadOnlyDb(histDb)) {
        sqlite3_stmt* raw = nullptr;
        if (sqlite3_prepare_v2(db.get(), "SELECT count(*) FROM clips WHERE is_group=0", -1, &raw, nullptr) == SQLITE_OK) {
            StmtPtr q(raw);
            if (sqlite3_step(q.get()) == SQLITE_ROW) clipCount = sqlite3_column_int64(q.get(), 0);
        }
    }
    bool privacyProtection = false;
    bool captureRequested = false;
    bool captureConnected = false;
    bool iphoneEnabled = false;
    std::string explicitEp;
    if (ctx.backend) {
        auto& st = ctx.backend->settings();
        privacyProtection = st.integer(u"DasteNativePrivacyProtection", 0) != 0;
        iphoneEnabled = st.integer(u"DasteIPhoneSyncEnabled", 0) != 0;
        explicitEp = u16ToUtf8(st.text(u"DasteIPhoneSyncEndpoint", u""));
        captureRequested = ctx.backend->captureControl().requested();
        captureConnected = ctx.backend->captureControl().connected();
    }
    const auto mailbox = sync::autoCaptureMailbox.diagnostic();
    const auto ipSnap = ctx.iphone ? ctx.iphone->snapshot() : IPhoneSyncSnapshot{};
    const auto [peers, lastFail] = ctx.syncCache ? ctx.syncCache->read() : std::pair<std::vector<McpSyncPeerSnapshot>, std::string>{};
    std::size_t peersOnline = 0;
    for (const auto& p : peers) if (p.phase == "online") ++peersOnline;

    const std::string liveEndpoint = ctx.readMcpEndpoint ? ctx.readMcpEndpoint() : ctx.mcpEndpoint;
    const auto uptimeSec = ctx.startedTick ? ((GetTickCount64() - ctx.startedTick) / 1000) : s.uptimeSeconds;
    std::ostringstream oss;
    oss << "{\"schemaVersion\":1"
#ifdef DASTE_STANDALONE_VERSION
        << ",\"version\":" << DASTE_STANDALONE_VERSION
#else
        << ",\"version\":" << s.version
#endif
        << ",\"pid\":" << GetCurrentProcessId()
        << ",\"uptimeSeconds\":" << uptimeSec
        << ",\"trayVisible\":" << (s.trayVisible ? "true" : "false")
        << ",\"captureRequested\":" << (captureRequested ? "true" : "false")
        << ",\"captureConnected\":" << (captureConnected ? "true" : "false")
        << ",\"listenerRestarts\":" << s.listenerRestarts
        << ",\"privacyProtection\":" << (privacyProtection ? "true" : "false")
        << ",\"historyDbPath\":" << mcp::json::quote(histDb)
        << ",\"syncSidecarPath\":" << mcp::json::quote(syncDb)
        << ",\"storedClipsCount\":" << clipCount
        << ",\"autoCaptureMailbox\":{\"accepted\":" << mailbox.accepted
        << ",\"rejected\":" << mailbox.rejected
        << ",\"lastIssue\":" << mcp::json::quote(captureIssueName(mailbox.issue)) << "}"
        << ",\"multiPcSync\":{\"workers\":" << peers.size()
        << ",\"online\":" << peersOnline
        << ",\"lastFailure\":" << mcp::json::quote(lastFail) << "}"
        << ",\"iphoneSync\":{\"enabledSetting\":" << (iphoneEnabled ? "true" : "false")
        << ",\"running\":" << (ctx.iphone && ctx.iphone->running() ? "true" : "false")
        << ",\"phase\":" << mcp::json::quote(iphonePhaseName(ipSnap.phase))
        << ",\"deviceName\":" << mcp::json::quote(ipSnap.deviceName)
        << ",\"lastEndpoint\":" << mcp::json::quote(ipSnap.lastEndpoint)
        << ",\"explicitEndpoint\":" << mcp::json::quote(explicitEp)
        << ",\"lastFailureStage\":" << mcp::json::quote(ipSnap.lastFailureStage)
        << ",\"lastErrorCode\":" << ipSnap.lastErrorCode
        << ",\"consecutiveMissCount\":" << ipSnap.consecutiveMissCount
        << ",\"pushedCount\":" << ipSnap.pushedCount
        << ",\"pulledCount\":" << ipSnap.pulledCount << "}"
        << ",\"mcpEndpoint\":" << mcp::json::quote(liveEndpoint)
        << "}";
    return oss.str();
}

std::string buildSyncPeers(const McpKernelContext& ctx) {
    const auto [peers, lastFail] = ctx.syncCache ? ctx.syncCache->read() : std::pair<std::vector<McpSyncPeerSnapshot>, std::string>{};
    const auto dbInfo = readSyncDbIdentity(ctx);
    std::vector<sync::SyncServiceRequest> startup;
    if (ctx.backend) {
        const auto raw = ctx.backend->settings().text(u"DasteNativeSyncStartupV2", u"");
        if (!raw.empty()) {
            const std::wstring w(raw.begin(), raw.end());
            startup = sync::decodeStartupSync(w, true, sync::HistoryBackendKind::native);
        }
    }

    auto resolvePeerName = [&](const McpSyncPeerSnapshot& w) -> std::string {
        if (!w.peerName.empty()) return w.peerName;
        for (const auto& tp : dbInfo.peers) {
            if (tp.id == w.peerId) return tp.name;
        }
        return {};
    };

    std::ostringstream oss;
    oss << "{\"schemaVersion\":1"
        << ",\"lastFailure\":" << mcp::json::quote(lastFail)
        << ",\"workers\":[";
    for (std::size_t i = 0; i < peers.size(); ++i) {
        const auto& w = peers[i];
        if (i) oss << ',';
        oss << "{\"peerId\":" << mcp::json::quote(w.peerId)
            << ",\"peerName\":" << mcp::json::quote(resolvePeerName(w))
            << ",\"peerPin\":" << mcp::json::quote(w.peerPin)
            << ",\"role\":" << mcp::json::quote(w.role)
            << ",\"address\":" << mcp::json::quote(w.address)
            << ",\"port\":" << w.port
            << ",\"boundPort\":" << w.boundPort
            << ",\"phase\":" << mcp::json::quote(w.phase)
            << ",\"fault\":" << mcp::json::quote(w.fault)
            << ",\"issue\":" << mcp::json::quote(w.issue)
            << ",\"channel\":" << mcp::json::quote(w.channel)
            << ",\"directState\":" << mcp::json::quote(w.directState)
            << ",\"relayState\":" << mcp::json::quote(w.relayState)
            << ",\"sent\":" << w.sent
            << ",\"received\":" << w.received
            << ",\"skipped\":" << w.skipped
            << ",\"pending\":" << w.pending
            << ",\"heartbeats\":" << w.heartbeats
            << ",\"automaticTextTransfer\":" << (w.automaticTextTransfer ? "true" : "false")
            << "}";
    }
    oss << "],\"trustedPeers\":[";
    for (std::size_t i = 0; i < dbInfo.peers.size(); ++i) {
        const auto& p = dbInfo.peers[i];
        if (i) oss << ',';
        oss << "{\"deviceUuid\":" << mcp::json::quote(p.id)
            << ",\"displayName\":" << mcp::json::quote(p.name)
            << ",\"fingerprint\":" << mcp::json::quote(p.pin)
            << ",\"trustState\":" << p.trustState << "}";
    }
    oss << "],\"startupConfigs\":[";
    for (std::size_t i = 0; i < startup.size(); ++i) {
        const auto& r = startup[i];
        if (i) oss << ',';
        oss << "{\"peerId\":" << mcp::json::quote(r.peer.id)
            << ",\"peerPin\":" << mcp::json::quote(r.peer.pin)
            << ",\"role\":" << mcp::json::quote(r.role == sync::PeerConnectionRole::listen ? "listen" : "connect")
            << ",\"address\":" << mcp::json::quote(wideToUtf8(r.address))
            << ",\"port\":" << r.port
            << ",\"allowedApps\":" << mcp::json::quote(wideToUtf8(r.capturePolicy.allowed))
            << ",\"excludedApps\":" << mcp::json::quote(wideToUtf8(r.capturePolicy.excluded))
            << "}";
    }
    oss << "]}";
    return oss.str();
}

std::string buildSyncLogs(const McpKernelContext& ctx, const mcp::json::Value& args) {
    const int limit = parseIntArg(args, "limit", 100, 1, 500);
    const auto ipSnap = ctx.iphone ? ctx.iphone->snapshot() : IPhoneSyncSnapshot{};
    const auto mailbox = sync::autoCaptureMailbox.diagnostic();
    const auto [peers, lastFail] = ctx.syncCache ? ctx.syncCache->read() : std::pair<std::vector<McpSyncPeerSnapshot>, std::string>{};
    (void)peers;
    const auto [logPath, logLines] = readLatestDiagLogTail(limit);

    std::ostringstream oss;
    oss << "{\"schemaVersion\":1"
        << ",\"iphonePhase\":" << mcp::json::quote(iphonePhaseName(ipSnap.phase))
        << ",\"iphoneLastFailureStage\":" << mcp::json::quote(ipSnap.lastFailureStage)
        << ",\"iphoneLastErrorCode\":" << ipSnap.lastErrorCode
        << ",\"iphoneDiagnostics\":[";
    for (std::size_t i = 0; i < ipSnap.recentDiagnostics.size(); ++i) {
        if (i) oss << ',';
        oss << mcp::json::quote(ipSnap.recentDiagnostics[i]);
    }
    oss << "],\"autoCaptureMailbox\":{\"accepted\":" << mailbox.accepted
        << ",\"rejected\":" << mailbox.rejected
        << ",\"lastIssue\":" << mcp::json::quote(captureIssueName(mailbox.issue)) << "}"
        << ",\"multiPcLastFailure\":" << mcp::json::quote(lastFail)
        << ",\"diagnosticsLogPath\":" << mcp::json::quote(logPath)
        << ",\"diagnosticsLogLines\":[";
    for (std::size_t i = 0; i < logLines.size(); ++i) {
        if (i) oss << ',';
        oss << mcp::json::quote(logLines[i]);
    }
    oss << "]}";
    return oss.str();
}

std::string buildIphoneStatus(const McpKernelContext& ctx) {
    const auto snap = ctx.iphone ? ctx.iphone->snapshot() : IPhoneSyncSnapshot{};
    const auto env = probeIPhoneEnvironment();
    const auto ddiDir = sync::apple::defaultCryptexDdiCacheDir();
    const bool ddiCached = sync::apple::isCryptexDdiCacheValid(ddiDir);

    bool enabledSetting = false, sendSetting = true, recvSetting = true, includePrivacy = true, autoDdi = false;
    std::string allowedApps = "*", excludedApps, explicitEp;
    if (ctx.backend) {
        auto& s = ctx.backend->settings();
        enabledSetting = s.integer(u"DasteIPhoneSyncEnabled", 0) != 0;
        sendSetting = s.integer(u"DasteIPhoneSyncSend", 1) != 0;
        recvSetting = s.integer(u"DasteIPhoneSyncReceive", 1) != 0;
        includePrivacy = s.integer(u"DasteIPhoneSyncIncludePrivacy", 1) != 0;
        autoDdi = s.integer(u"DasteIPhoneDdiAutoInstall", 0) != 0;
        allowedApps = u16ToUtf8(s.text(u"DasteIPhoneSyncAllowedApps", u"*"));
        excludedApps = u16ToUtf8(s.text(u"DasteIPhoneSyncExcludedApps", u""));
        explicitEp = u16ToUtf8(s.text(u"DasteIPhoneSyncEndpoint", u""));
    }

    std::ostringstream oss;
    oss << "{\"schemaVersion\":1"
        << ",\"enabledSetting\":" << (enabledSetting ? "true" : "false")
        << ",\"running\":" << (ctx.iphone && ctx.iphone->running() ? "true" : "false")
        << ",\"phase\":" << mcp::json::quote(iphonePhaseName(snap.phase))
        << ",\"sendEnabled\":" << ((ctx.iphone ? snap.sendEnabled : sendSetting) ? "true" : "false")
        << ",\"receiveEnabled\":" << ((ctx.iphone ? snap.receiveEnabled : recvSetting) ? "true" : "false")
        << ",\"autoDdiInstallEnabled\":" << ((ctx.iphone ? ctx.iphone->autoDdiInstallEnabled() : autoDdi) ? "true" : "false")
        << ",\"includePrivacy\":" << (includePrivacy ? "true" : "false")
        << ",\"allowedApps\":" << mcp::json::quote(allowedApps)
        << ",\"excludedApps\":" << mcp::json::quote(excludedApps)
        << ",\"explicitEndpoint\":" << mcp::json::quote(snap.explicitEndpoint.empty() ? explicitEp : snap.explicitEndpoint)
        << ",\"lastEndpoint\":" << mcp::json::quote(snap.lastEndpoint)
        << ",\"deviceName\":" << mcp::json::quote(snap.deviceName.empty() ? env.deviceName : snap.deviceName)
        << ",\"deviceModel\":" << mcp::json::quote(snap.deviceModel.empty() ? env.deviceModel : snap.deviceModel)
        << ",\"lastFailureStage\":" << mcp::json::quote(snap.lastFailureStage)
        << ",\"lastErrorCode\":" << snap.lastErrorCode
        << ",\"consecutiveMissCount\":" << snap.consecutiveMissCount
        << ",\"pushedCount\":" << snap.pushedCount
        << ",\"pulledCount\":" << snap.pulledCount
        << ",\"lastDiscovery\":" << jsonDiscoveryBlock(snap.lastDiscovery)
        << ",\"recentDiagnostics\":[";
    for (std::size_t i = 0; i < snap.recentDiagnostics.size(); ++i) {
        if (i) oss << ',';
        oss << mcp::json::quote(snap.recentDiagnostics[i]);
    }
    oss << "],\"environment\":{\"nativeUsbStack\":" << (env.ideviceFfiLoadable ? "true" : "false")
        << ",\"amdsInstalled\":" << (env.amdsServiceInstalled ? "true" : "false")
        << ",\"amdsRunning\":" << (env.amdsServiceRunning ? "true" : "false")
        << ",\"usbmuxdPort27015Listening\":" << (env.usbmuxdPortListening ? "true" : "false")
        << ",\"ddiCached\":" << (ddiCached ? "true" : "false")
        << ",\"ddiCacheDir\":" << mcp::json::quote(wideToUtf8(ddiDir.wstring())) << "}"
        << ",\"pairingRecord\":" << jsonPairingRecordBlock()
        << "}";
    return oss.str();
}

std::string buildMdnsDiscover(const mcp::json::Value& args) {
    const int timeoutMs = parseIntArg(args, "timeoutMs", 2500, 200, 15000);
    IPhoneDiscoveryDiagnostics diag;
    const auto endpoints = findPairedIPhoneEndpoints(timeoutMs, nullptr, &diag);

    // Enumerate active interfaces + L2 counters for context
    std::vector<std::byte> buf(16 * 1024);
    ULONG sz = static_cast<ULONG>(buf.size());
    constexpr ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    if (GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                             reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &sz) == ERROR_BUFFER_OVERFLOW &&
        sz <= 256 * 1024) {
        buf.resize(sz);
    }
    const ULONG gaaSt = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                                             reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &sz);

    PMIB_IF_TABLE2 ifTable = nullptr;
    GetIfTable2(&ifTable);
    auto findIfRow = [&](ULONG idx) -> const MIB_IF_ROW2* {
        if (!ifTable || idx == 0) return nullptr;
        for (ULONG i = 0; i < ifTable->NumEntries; ++i) {
            if (ifTable->Table[i].InterfaceIndex == idx) return &ifTable->Table[i];
        }
        return nullptr;
    };

    std::ostringstream oss;
    oss << "{\"schemaVersion\":1"
        << ",\"timeoutMs\":" << timeoutMs
        << ",\"interfaces\":[";
    if (gaaSt == NO_ERROR) {
        bool firstIf = true;
        for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            const ULONG idx = a->IfIndex != 0 ? a->IfIndex : a->Ipv6IfIndex;
            if (!firstIf) oss << ',';
            firstIf = false;
            const auto* row = findIfRow(idx);
            oss << "{\"alias\":" << mcp::json::quote(a->FriendlyName ? wideToUtf8(a->FriendlyName) : std::string{})
                << ",\"description\":" << mcp::json::quote(a->Description ? wideToUtf8(a->Description) : std::string{})
                << ",\"ifIndex\":" << idx
                << ",\"ipv6IfIndex\":" << a->Ipv6IfIndex
                << ",\"inNUcastPkts\":" << (row ? row->InNUcastPkts : 0)
                << ",\"inMulticastOctets\":" << (row ? row->InMulticastOctets : 0)
                << ",\"inBroadcastOctets\":" << (row ? row->InBroadcastOctets : 0)
                << ",\"ipv4s\":[";
            bool f4 = true, f6 = true;
            std::ostringstream v6ss;
            for (auto* ua = a->FirstUnicastAddress; ua; ua = ua->Next) {
                if (!ua->Address.lpSockaddr) continue;
                if (ua->Address.lpSockaddr->sa_family == AF_INET) {
                    if (!f4) oss << ',';
                    f4 = false;
                    oss << mcp::json::quote(formatIpv4(reinterpret_cast<const sockaddr_in*>(ua->Address.lpSockaddr)->sin_addr.s_addr));
                } else if (ua->Address.lpSockaddr->sa_family == AF_INET6) {
                    if (!f6) v6ss << ',';
                    f6 = false;
                    v6ss << mcp::json::quote(formatIpv6(reinterpret_cast<const sockaddr_in6*>(ua->Address.lpSockaddr)->sin6_addr.u.Byte));
                }
            }
            oss << "],\"ipv6s\":[" << v6ss.str() << "]}";
        }
    }
    if (ifTable) FreeMibTable(ifTable);
    oss << "],\"discovery\":" << jsonDiscoveryBlock(diag)
        << ",\"matchedEndpoints\":[";
    for (std::size_t i = 0; i < endpoints.size(); ++i) {
        if (i) oss << ',';
        oss << "{\"display\":" << mcp::json::quote(endpoints[i].display)
            << ",\"port\":" << endpoints[i].port
            << ",\"isIpv4\":" << (endpoints[i].isIpv4 ? "true" : "false") << "}";
    }
    oss << "]}";
    return oss.str();
}

std::string buildNetworkFirewall() {
    const DWORD selfPid = GetCurrentProcessId();
    std::ostringstream dasteTcp, dasteUdp, port27015, port5353;
    bool firstTcp = true, firstUdp = true, first27015 = true, first5353 = true;

    // TCP IPv4
    {
        DWORD sz = 0;
        if (GetExtendedTcpTable(nullptr, &sz, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) == ERROR_INSUFFICIENT_BUFFER && sz > 0) {
            std::vector<std::uint8_t> buf(sz);
            if (GetExtendedTcpTable(buf.data(), &sz, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) == NO_ERROR) {
                const auto* tbl = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(buf.data());
                for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
                    const auto& r = tbl->table[i];
                    const std::uint16_t lp = ntohs(static_cast<u_short>(r.dwLocalPort));
                    const std::uint16_t rp = ntohs(static_cast<u_short>(r.dwRemotePort));
                    if (r.dwOwningPid == selfPid) {
                        if (!firstTcp) dasteTcp << ',';
                        firstTcp = false;
                        dasteTcp << "{\"family\":\"IPv4\",\"localAddress\":" << mcp::json::quote(formatIpv4(r.dwLocalAddr))
                                 << ",\"localPort\":" << lp
                                 << ",\"remoteAddress\":" << mcp::json::quote(formatIpv4(r.dwRemoteAddr))
                                 << ",\"remotePort\":" << rp
                                 << ",\"state\":" << mcp::json::quote(tcpStateName(r.dwState)) << "}";
                    }
                    if (lp == 27015 && r.dwState == MIB_TCP_STATE_LISTEN) {
                        if (!first27015) port27015 << ',';
                        first27015 = false;
                        port27015 << "{\"localAddress\":" << mcp::json::quote(formatIpv4(r.dwLocalAddr))
                                  << ",\"pid\":" << r.dwOwningPid
                                  << ",\"process\":" << mcp::json::quote(processNameByPid(r.dwOwningPid)) << "}";
                    }
                }
            }
        }
    }
    // UDP IPv4
    {
        DWORD sz = 0;
        if (GetExtendedUdpTable(nullptr, &sz, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0) == ERROR_INSUFFICIENT_BUFFER && sz > 0) {
            std::vector<std::uint8_t> buf(sz);
            if (GetExtendedUdpTable(buf.data(), &sz, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0) == NO_ERROR) {
                const auto* tbl = reinterpret_cast<const MIB_UDPTABLE_OWNER_PID*>(buf.data());
                for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
                    const auto& r = tbl->table[i];
                    const std::uint16_t lp = ntohs(static_cast<u_short>(r.dwLocalPort));
                    if (r.dwOwningPid == selfPid) {
                        if (!firstUdp) dasteUdp << ',';
                        firstUdp = false;
                        dasteUdp << "{\"family\":\"IPv4\",\"localAddress\":" << mcp::json::quote(formatIpv4(r.dwLocalAddr))
                                 << ",\"localPort\":" << lp << "}";
                    }
                    if (lp == 5353) {
                        if (!first5353) port5353 << ',';
                        first5353 = false;
                        port5353 << "{\"family\":\"IPv4\",\"localAddress\":" << mcp::json::quote(formatIpv4(r.dwLocalAddr))
                                 << ",\"pid\":" << r.dwOwningPid
                                 << ",\"process\":" << mcp::json::quote(processNameByPid(r.dwOwningPid)) << "}";
                    }
                }
            }
        }
    }
    // UDP IPv6 5353
    {
        DWORD sz = 0;
        if (GetExtendedUdpTable(nullptr, &sz, FALSE, AF_INET6, UDP_TABLE_OWNER_PID, 0) == ERROR_INSUFFICIENT_BUFFER && sz > 0) {
            std::vector<std::uint8_t> buf(sz);
            if (GetExtendedUdpTable(buf.data(), &sz, FALSE, AF_INET6, UDP_TABLE_OWNER_PID, 0) == NO_ERROR) {
                const auto* tbl = reinterpret_cast<const MIB_UDP6TABLE_OWNER_PID*>(buf.data());
                for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
                    const auto& r = tbl->table[i];
                    const std::uint16_t lp = ntohs(static_cast<u_short>(r.dwLocalPort));
                    if (lp == 5353) {
                        if (!first5353) port5353 << ',';
                        first5353 = false;
                        port5353 << "{\"family\":\"IPv6\",\"localAddress\":" << mcp::json::quote(formatIpv6(r.ucLocalAddr))
                                 << ",\"pid\":" << r.dwOwningPid
                                 << ",\"process\":" << mcp::json::quote(processNameByPid(r.dwOwningPid)) << "}";
                    }
                }
            }
        }
    }

    // Adapters & Gateways
    std::ostringstream adaptersSs;
    {
        std::vector<std::byte> buf(16 * 1024);
        ULONG sz = static_cast<ULONG>(buf.size());
        constexpr ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST;
        if (GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                                 reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &sz) == ERROR_BUFFER_OVERFLOW &&
            sz <= 256 * 1024) {
            buf.resize(sz);
        }
        if (GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                                 reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &sz) == NO_ERROR) {
            bool firstA = true;
            for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); a; a = a->Next) {
                if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
                if (!firstA) adaptersSs << ',';
                firstA = false;
                adaptersSs << "{\"alias\":" << mcp::json::quote(a->FriendlyName ? wideToUtf8(a->FriendlyName) : std::string{})
                           << ",\"description\":" << mcp::json::quote(a->Description ? wideToUtf8(a->Description) : std::string{})
                           << ",\"ifIndex\":" << (a->IfIndex != 0 ? a->IfIndex : a->Ipv6IfIndex)
                           << ",\"ipv4Metric\":" << a->Ipv4Metric
                           << ",\"ipv4s\":[";
                bool f4 = true;
                for (auto* ua = a->FirstUnicastAddress; ua; ua = ua->Next) {
                    if (ua->Address.lpSockaddr && ua->Address.lpSockaddr->sa_family == AF_INET) {
                        if (!f4) adaptersSs << ',';
                        f4 = false;
                        adaptersSs << mcp::json::quote(formatIpv4(reinterpret_cast<const sockaddr_in*>(ua->Address.lpSockaddr)->sin_addr.s_addr));
                    }
                }
                adaptersSs << "],\"gateways\":[";
                bool fg = true;
                for (auto* gw = a->FirstGatewayAddress; gw; gw = gw->Next) {
                    if (gw->Address.lpSockaddr && gw->Address.lpSockaddr->sa_family == AF_INET) {
                        if (!fg) adaptersSs << ',';
                        fg = false;
                        adaptersSs << mcp::json::quote(formatIpv4(reinterpret_cast<const sockaddr_in*>(gw->Address.lpSockaddr)->sin_addr.s_addr));
                    }
                }
                adaptersSs << "]}";
            }
        }
    }

    // Windows Firewall profiles & Daste/mDNS rules via INetFwPolicy2 COM
    std::ostringstream fwProfiles, fwRules;
    {
        const HRESULT comHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool comInit = SUCCEEDED(comHr);
        INetFwPolicy2* policy = nullptr;
        if (SUCCEEDED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER,
                                       __uuidof(INetFwPolicy2), reinterpret_cast<void**>(&policy))) &&
            policy) {
            struct ProfDef { const char* name; NET_FW_PROFILE_TYPE2 type; };
            static constexpr ProfDef kProfs[] = {
                {"Domain", NET_FW_PROFILE2_DOMAIN},
                {"Private", NET_FW_PROFILE2_PRIVATE},
                {"Public", NET_FW_PROFILE2_PUBLIC},
            };
            bool firstP = true;
            for (const auto& pd : kProfs) {
                VARIANT_BOOL enabled = VARIANT_FALSE;
                NET_FW_ACTION inAct = NET_FW_ACTION_BLOCK;
                NET_FW_ACTION outAct = NET_FW_ACTION_ALLOW;
                policy->get_FirewallEnabled(pd.type, &enabled);
                policy->get_DefaultInboundAction(pd.type, &inAct);
                policy->get_DefaultOutboundAction(pd.type, &outAct);
                if (!firstP) fwProfiles << ',';
                firstP = false;
                fwProfiles << "{\"name\":" << mcp::json::quote(pd.name)
                           << ",\"enabled\":" << (enabled == VARIANT_TRUE ? "true" : "false")
                           << ",\"defaultInbound\":" << mcp::json::quote(inAct == NET_FW_ACTION_ALLOW ? "Allow" : "Block")
                           << ",\"defaultOutbound\":" << mcp::json::quote(outAct == NET_FW_ACTION_ALLOW ? "Allow" : "Block") << "}";
            }

            INetFwRules* rules = nullptr;
            if (SUCCEEDED(policy->get_Rules(&rules)) && rules) {
                IUnknown* unk = nullptr;
                if (SUCCEEDED(rules->get__NewEnum(&unk)) && unk) {
                    IEnumVARIANT* enumVar = nullptr;
                    if (SUCCEEDED(unk->QueryInterface(IID_PPV_ARGS(&enumVar))) && enumVar) {
                        VARIANT var;
                        VariantInit(&var);
                        bool firstR = true;
                        int count = 0;
                        while (enumVar->Next(1, &var, nullptr) == S_OK && count < 64) {
                            if (var.vt == VT_DISPATCH && var.pdispVal) {
                                INetFwRule* rule = nullptr;
                                if (SUCCEEDED(var.pdispVal->QueryInterface(IID_PPV_ARGS(&rule))) && rule) {
                                    BSTR bName = nullptr, bApp = nullptr, bPorts = nullptr;
                                    rule->get_Name(&bName);
                                    rule->get_ApplicationName(&bApp);
                                    rule->get_LocalPorts(&bPorts);
                                    const std::string rName = bName ? wideToUtf8(bName) : std::string{};
                                    const std::string rApp = bApp ? wideToUtf8(bApp) : std::string{};
                                    const std::string rPorts = bPorts ? wideToUtf8(bPorts) : std::string{};
                                    auto hasCi = [](std::string_view hay, std::string_view needle) {
                                        if (hay.size() < needle.size()) return false;
                                        for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i) {
                                            bool eq = true;
                                            for (std::size_t j = 0; j < needle.size(); ++j) {
                                                if (std::tolower(static_cast<unsigned char>(hay[i + j])) !=
                                                    std::tolower(static_cast<unsigned char>(needle[j]))) {
                                                    eq = false;
                                                    break;
                                                }
                                            }
                                            if (eq) return true;
                                        }
                                        return false;
                                    };
                                    const bool relevant =
                                        hasCi(rName, "daste") || hasCi(rApp, "daste") ||
                                        hasCi(rName, "mdns") || hasCi(rName, "bonjour") || rPorts == "5353";
                                    if (relevant) {
                                        VARIANT_BOOL en = VARIANT_FALSE;
                                        NET_FW_RULE_DIRECTION dir = NET_FW_RULE_DIR_IN;
                                        NET_FW_ACTION act = NET_FW_ACTION_ALLOW;
                                        rule->get_Enabled(&en);
                                        rule->get_Direction(&dir);
                                        rule->get_Action(&act);
                                        if (!firstR) fwRules << ',';
                                        firstR = false;
                                        ++count;
                                        fwRules << "{\"name\":" << mcp::json::quote(rName)
                                                << ",\"application\":" << mcp::json::quote(rApp)
                                                << ",\"localPorts\":" << mcp::json::quote(rPorts)
                                                << ",\"direction\":" << mcp::json::quote(dir == NET_FW_RULE_DIR_IN ? "Inbound" : "Outbound")
                                                << ",\"action\":" << mcp::json::quote(act == NET_FW_ACTION_ALLOW ? "Allow" : "Block")
                                                << ",\"enabled\":" << (en == VARIANT_TRUE ? "true" : "false") << "}";
                                    }
                                    if (bName) SysFreeString(bName);
                                    if (bApp) SysFreeString(bApp);
                                    if (bPorts) SysFreeString(bPorts);
                                    rule->Release();
                                }
                            }
                            VariantClear(&var);
                        }
                        enumVar->Release();
                    }
                    unk->Release();
                }
                rules->Release();
            }
            policy->Release();
        }
        if (comInit) CoUninitialize();
    }

    std::ostringstream oss;
    oss << "{\"schemaVersion\":1"
        << ",\"dastePid\":" << selfPid
        << ",\"dasteTcp\":[" << dasteTcp.str() << "]"
        << ",\"dasteUdp\":[" << dasteUdp.str() << "]"
        << ",\"port27015Listeners\":[" << port27015.str() << "]"
        << ",\"port5353Listeners\":[" << port5353.str() << "]"
        << ",\"adapters\":[" << adaptersSs.str() << "]"
        << ",\"firewallProfiles\":[" << fwProfiles.str() << "]"
        << ",\"firewallRules\":[" << fwRules.str() << "]}";
    return oss.str();
}

std::string buildTlsPairing(const McpKernelContext& ctx) {
    const auto dbInfo = readSyncDbIdentity(ctx);
    std::string subj, issuer, notBefore, notAfter, actualPin;
    bool certFound = false;
    if (!dbInfo.certPin.empty()) {
        if (auto cert = sync::win::findLocalCertificate(dbInfo.certPin)) {
            certFound = true;
            wchar_t buf[256]{};
            if (CertGetNameStringW(cert.get(), CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, buf, 256) > 0) {
                subj = wideToUtf8(buf);
            }
            if (CertGetNameStringW(cert.get(), CERT_NAME_SIMPLE_DISPLAY_TYPE, CERT_NAME_ISSUER_FLAG, nullptr, buf, 256) > 0) {
                issuer = wideToUtf8(buf);
            }
            if (cert->pCertInfo) {
                notBefore = formatFileTimeIso(cert->pCertInfo->NotBefore);
                notAfter = formatFileTimeIso(cert->pCertInfo->NotAfter);
            }
            if (auto p = sync::win::certificatePin(cert.get())) actualPin = *p;
        }
    }

    std::ostringstream oss;
    oss << "{\"schemaVersion\":1"
        << ",\"localDeviceId\":" << mcp::json::quote(dbInfo.deviceId)
        << ",\"localDisplayName\":" << mcp::json::quote(dbInfo.displayName)
        << ",\"localCertPin\":" << mcp::json::quote(dbInfo.certPin)
        << ",\"localCertificate\":{\"found\":" << (certFound ? "true" : "false")
        << ",\"subject\":" << mcp::json::quote(subj)
        << ",\"issuer\":" << mcp::json::quote(issuer)
        << ",\"notBefore\":" << mcp::json::quote(notBefore)
        << ",\"notAfter\":" << mcp::json::quote(notAfter)
        << ",\"thumbprintSha256\":" << mcp::json::quote(actualPin) << "}"
        << ",\"trustedPeers\":[";
    for (std::size_t i = 0; i < dbInfo.peers.size(); ++i) {
        const auto& p = dbInfo.peers[i];
        if (i) oss << ',';
        oss << "{\"deviceUuid\":" << mcp::json::quote(p.id)
            << ",\"displayName\":" << mcp::json::quote(p.name)
            << ",\"fingerprint\":" << mcp::json::quote(p.pin)
            << ",\"trustState\":" << p.trustState << "}";
    }
    oss << "],\"iphonePairing\":" << jsonPairingRecordBlock() << "}";
    return oss.str();
}

std::string buildIphoneProbe(const McpKernelContext& ctx, const mcp::json::Value& args) {
    const auto& modeVal = args["mode"];
    if (modeVal.is("usb")) {
        const auto r = probeIPhoneOverUsb();
        const bool ok = (r == IPhoneProbeResult::pasteboardAvailable);
        std::ostringstream oss;
        oss << "{\"schemaVersion\":1,\"mode\":\"usb\",\"ok\":" << (ok ? "true" : "false")
            << ",\"finalResult\":" << mcp::json::quote(usbProbeResultName(r))
            << ",\"resultCode\":" << static_cast<int>(r) << "}";
        return oss.str();
    }

    std::string endpoint;
    const auto& epVal = args["endpoint"];
    if (epVal.kind == mcp::json::Value::string) {
        endpoint = epVal.text;
    } else if (ctx.backend) {
        endpoint = u16ToUtf8(ctx.backend->settings().text(u"DasteIPhoneSyncEndpoint", u""));
    }

    const auto trace = probeIPhoneOverWifiDetailed(endpoint, 3000);
    std::ostringstream oss;
    oss << "{\"schemaVersion\":1,\"mode\":\"wifi\""
        << ",\"ok\":" << (trace.ok ? "true" : "false")
        << ",\"finalResult\":" << mcp::json::quote(trace.finalResult)
        << ",\"requestedEndpoint\":" << mcp::json::quote(endpoint)
        << ",\"resolvedEndpoint\":" << mcp::json::quote(trace.resolvedEndpoint)
        << ",\"discovery\":" << jsonDiscoveryBlock(trace.discovery)
        << ",\"steps\":[";
    for (std::size_t i = 0; i < trace.steps.size(); ++i) {
        const auto& st = trace.steps[i];
        if (i) oss << ',';
        oss << "{\"stage\":" << mcp::json::quote(st.stage)
            << ",\"ok\":" << (st.ok ? "true" : "false")
            << ",\"errorCode\":" << st.errorCode
            << ",\"elapsedMs\":" << st.elapsedMs
            << ",\"detail\":" << mcp::json::quote(st.detail) << "}";
    }
    oss << "],\"rsdServices\":[";
    for (std::size_t i = 0; i < trace.rsdServices.size(); ++i) {
        if (i) oss << ',';
        oss << mcp::json::quote(trace.rsdServices[i]);
    }
    oss << "]}";
    return oss.str();
}

std::string buildSettingsDump(const McpKernelContext& ctx) {
    const auto histDb = activeHistoryDbUtf8(ctx);
    bool privacy = false;
    if (ctx.backend) {
        privacy = ctx.backend->settings().integer(u"DasteNativePrivacyProtection", 0) != 0;
    }
    std::ostringstream oss;
    oss << "{\"schemaVersion\":1"
        << ",\"privacyProtection\":" << (privacy ? "true" : "false")
        << ",\"entries\":{";
    if (auto db = openReadOnlyDb(histDb)) {
        sqlite3_stmt* raw = nullptr;
        if (sqlite3_prepare_v2(db.get(), "SELECT key, kind, number, value FROM native_settings ORDER BY key", -1, &raw, nullptr) == SQLITE_OK) {
            StmtPtr q(raw);
            bool first = true;
            while (sqlite3_step(q.get()) == SQLITE_ROW) {
                const auto* kPtr = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 0));
                if (!kPtr) continue;
                const int kind = sqlite3_column_int(q.get(), 1);
                if (!first) oss << ',';
                first = false;
                oss << mcp::json::quote(kPtr) << ':';
                if (kind == 0) {
                    oss << sqlite3_column_int64(q.get(), 2);
                } else {
                    const auto* vPtr = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 3));
                    const int vLen = sqlite3_column_bytes(q.get(), 3);
                    oss << mcp::json::quote(vPtr && vLen > 0 ? std::string_view(vPtr, static_cast<std::size_t>(vLen)) : std::string_view{});
                }
            }
        }
    }
    oss << "}}";
    return oss.str();
}

std::string buildClipboardRecent(const McpKernelContext& ctx, const mcp::json::Value& args) {
    const int limit = parseIntArg(args, "limit", 20, 1, 100);
    const auto histDb = activeHistoryDbUtf8(ctx);
    std::ostringstream oss;
    oss << "{\"schemaVersion\":1,\"historyDbPath\":" << mcp::json::quote(histDb) << ",\"clips\":[";
    if (auto db = openReadOnlyDb(histDb)) {
        sqlite3_stmt* raw = nullptr;
        if (sqlite3_prepare_v2(
                db.get(),
                "SELECT id, origin, source, captured_ms, kind, title, payload, favorite, pin "
                "FROM clips WHERE is_group=0 ORDER BY rank DESC, id DESC LIMIT ?1",
                -1, &raw, nullptr) == SQLITE_OK) {
            StmtPtr q(raw);
            sqlite3_bind_int(q.get(), 1, limit);
            bool first = true;
            while (sqlite3_step(q.get()) == SQLITE_ROW) {
                const std::int64_t id = sqlite3_column_int64(q.get(), 0);
                const int origin = sqlite3_column_int(q.get(), 1);
                const auto* srcP = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 2));
                const std::int64_t capturedMs = sqlite3_column_int64(q.get(), 3);
                const int kind = sqlite3_column_int(q.get(), 4);
                const auto* titleP = reinterpret_cast<const char*>(sqlite3_column_text(q.get(), 5));
                const int titleLen = sqlite3_column_bytes(q.get(), 5);
                const auto* blobP = static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(), 6));
                const int blobLen = sqlite3_column_bytes(q.get(), 6);
                const bool fav = sqlite3_column_int(q.get(), 7) != 0;
                const int pin = sqlite3_column_int(q.get(), 8);

                std::string title(titleP && titleLen > 0 ? std::string(titleP, static_cast<std::size_t>(titleLen)) : std::string{});
                std::string fullText;
                std::vector<std::string> formats;
                if (blobP && blobLen >= 8) {
                    if (auto decoded = sync::decodeClip(blobP, static_cast<std::size_t>(blobLen))) {
                        for (const auto& f : decoded->formats()) {
                            switch (f.format) {
                            case ClipboardFormatId::unicodeText:
                                formats.push_back("CF_UNICODETEXT");
                                if (fullText.empty()) fullText = utf16LeToUtf8(f.bytes);
                                break;
                            case ClipboardFormatId::ansiText:
                                formats.push_back("CF_TEXT");
                                if (fullText.empty() && !f.bytes.empty()) {
                                    const char* cp = reinterpret_cast<const char*>(f.bytes.data());
                                    std::size_t n = strnlen(cp, f.bytes.size());
                                    fullText.assign(cp, n);
                                }
                                break;
                            case ClipboardFormatId::richText: formats.push_back("RTF"); break;
                            case ClipboardFormatId::html: formats.push_back("HTML"); break;
                            case ClipboardFormatId::png: formats.push_back("PNG"); break;
                            case ClipboardFormatId::dib: formats.push_back("CF_DIB"); break;
                            case ClipboardFormatId::dibV5: formats.push_back("CF_DIBV5"); break;
                            case ClipboardFormatId::fileDrop: formats.push_back("CF_HDROP"); break;
                            default: formats.push_back("OTHER"); break;
                            }
                        }
                    }
                }
                if (fullText.empty()) fullText = title;

                if (!first) oss << ',';
                first = false;
                oss << "{\"id\":" << id
                    << ",\"origin\":" << origin
                    << ",\"source\":" << mcp::json::quote(srcP ? srcP : "")
                    << ",\"capturedMs\":" << capturedMs
                    << ",\"kind\":" << kind
                    << ",\"favorite\":" << (fav ? "true" : "false")
                    << ",\"pinned\":" << (pin != -2147483647 ? "true" : "false")
                    << ",\"title\":" << mcp::json::quote(title)
                    << ",\"text\":" << mcp::json::quote(fullText)
                    << ",\"formats\":[";
                for (std::size_t fi = 0; fi < formats.size(); ++fi) {
                    if (fi) oss << ',';
                    oss << mcp::json::quote(formats[fi]);
                }
                oss << "]}";
            }
        }
    }
    oss << "]}";
    return oss.str();
}

} // namespace

mcp::KernelInvoke makeWindowsMcpKernel(McpKernelContext ctx) {
    return [ctx = std::move(ctx)](std::string_view name, const mcp::json::Value& args) -> mcp::ValueResult {
        try {
            if (name == "daste_kernel_overview") return {true, buildKernelOverview(ctx)};
            if (name == "daste_sync_peers") return {true, buildSyncPeers(ctx)};
            if (name == "daste_sync_logs") return {true, buildSyncLogs(ctx, args)};
            if (name == "daste_iphone_status") return {true, buildIphoneStatus(ctx)};
            if (name == "daste_mdns_discover") return {true, buildMdnsDiscover(args)};
            if (name == "daste_network_firewall") return {true, buildNetworkFirewall()};
            if (name == "daste_tls_pairing") return {true, buildTlsPairing(ctx)};
            if (name == "daste_iphone_probe") return {true, buildIphoneProbe(ctx, args)};
            if (name == "daste_settings_dump") return {true, buildSettingsDump(ctx)};
            if (name == "daste_clipboard_recent") return {true, buildClipboardRecent(ctx, args)};
            return {false, "Unknown kernel tool."};
        } catch (...) {
            return {false, "Kernel tool execution failed."};
        }
    };
}

} // namespace dk::win32
