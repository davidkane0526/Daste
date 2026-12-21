#include "WindowsIPhoneClipboard.h"
#include "WindowsIPhoneProbe.h"
#include "WindowsImageTranscode.h"
#include "../Core/TextModel.h"
#include "../Sync/AppleCryptexDdi.h"
#include "../Sync/AppleCrypto.h"
#include "../Sync/AppleRemotePairing.h"
#include "../Sync/AppleRemoteXpc.h"
#include "../Sync/AppleTlsPskTunnel.h"
#include "../Sync/AppleUserspaceTcp.h"
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace dk::win32 {
namespace {
namespace apple = dk::sync::apple;

constexpr std::string_view kPasteboardService = "com.apple.coredevice.pasteboardservice";
constexpr std::string_view kNotificationProxyService = "com.apple.mobile.notification_proxy.shim.remote";
constexpr std::string_view kDasteWirePrefix = "DASTE2|";

// Diagnostics only (DASTE_IPHONE_SYNC_TRACE=<file>): records stage names and sizes,
// never clipboard text, keys or pairing data.
void syncTrace(const char* stage, long long value = -1) noexcept {
    try {
        static std::mutex traceMutex;
        wchar_t path[MAX_PATH]{};
        const DWORD n = GetEnvironmentVariableW(L"DASTE_IPHONE_SYNC_TRACE", path, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return;
        std::lock_guard lock(traceMutex);
        std::ofstream out(path, std::ios::binary | std::ios::app);
        SYSTEMTIME t{};
        GetLocalTime(&t);
        char ts[32]{};
        std::snprintf(ts, sizeof ts, "%02u:%02u:%02u.%03u ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        out << ts << stage;
        if (value >= 0) out << ' ' << value;
        out << '\n';
    } catch (...) {
    }
}

class TlsCarrier final : public apple::IIpv6PacketCarrier {
public:
    explicit TlsCarrier(apple::AppleTlsPskTunnel& tunnel) noexcept : tunnel_(tunnel) {}

    bool sendPacket(std::span<const std::uint8_t> packet, int timeoutMs) override {
        return tunnel_.sendIpv6Packet(packet, timeoutMs);
    }

    bool recvPacket(apple::Bytes& outPacket, int timeoutMs, bool& timedOut) override {
        return tunnel_.recvIpv6Packet(outPacket, timeoutMs, timedOut);
    }

    void closeCarrier() noexcept override { tunnel_.close(); }

private:
    apple::AppleTlsPskTunnel& tunnel_;
};

std::string escapeXml(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 16);
    for (char ch : text) {
        switch (ch) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&apos;"; break;
        default: out.push_back(ch); break;
        }
    }
    return out;
}

std::string unescapeXml(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '&') {
            if (text.substr(i).starts_with("&amp;")) { out.push_back('&'); i += 4; continue; }
            if (text.substr(i).starts_with("&lt;")) { out.push_back('<'); i += 3; continue; }
            if (text.substr(i).starts_with("&gt;")) { out.push_back('>'); i += 3; continue; }
            if (text.substr(i).starts_with("&quot;")) { out.push_back('"'); i += 5; continue; }
            if (text.substr(i).starts_with("&apos;")) { out.push_back('\''); i += 5; continue; }
        }
        out.push_back(text[i]);
    }
    return out;
}

std::optional<std::uint64_t> readBeUint(std::span<const std::uint8_t> buf, std::size_t off, std::size_t len) noexcept {
    if (len == 0 || len > 8 || off + len > buf.size()) return std::nullopt;
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < len; ++i) {
        v = (v << 8) | buf[off + i];
    }
    return v;
}

struct BplistReader {
    std::span<const std::uint8_t> buf;
    std::uint8_t offsetSize = 0;
    std::uint8_t refSize = 0;
    std::uint64_t numObjects = 0;
    std::uint64_t topObject = 0;
    std::uint64_t offsetTableOff = 0;

    std::optional<std::uint64_t> objectOffset(std::uint64_t idx) const noexcept {
        if (idx >= numObjects) return std::nullopt;
        const std::size_t off = static_cast<std::size_t>(offsetTableOff + idx * offsetSize);
        return readBeUint(buf, off, offsetSize);
    }

    std::optional<std::pair<std::uint64_t, std::size_t>> readCount(std::size_t pos, std::uint8_t info) const noexcept {
        if (info < 0x0F) return std::pair{std::uint64_t(info), pos};
        if (pos >= buf.size()) return std::nullopt;
        const std::uint8_t marker = buf[pos];
        if ((marker >> 4) != 0x1) return std::nullopt;
        const std::size_t intLen = std::size_t(1) << (marker & 0x0F);
        const auto val = readBeUint(buf, pos + 1, intLen);
        if (!val) return std::nullopt;
        return std::pair{*val, pos + 1 + intLen};
    }

    std::optional<std::string> readString(std::uint64_t objIdx) const {
        const auto offOpt = objectOffset(objIdx);
        if (!offOpt || *offOpt >= buf.size()) return std::nullopt;
        const std::size_t off = static_cast<std::size_t>(*offOpt);
        const std::uint8_t marker = buf[off];
        const std::uint8_t type = marker >> 4;
        const std::uint8_t info = marker & 0x0F;
        if (type == 0x5) {
            const auto lenPos = readCount(off + 1, info);
            if (!lenPos || lenPos->second + lenPos->first > buf.size()) return std::nullopt;
            return std::string(reinterpret_cast<const char*>(buf.data() + lenPos->second),
                               static_cast<std::size_t>(lenPos->first));
        }
        if (type == 0x6) {
            const auto lenPos = readCount(off + 1, info);
            if (!lenPos || lenPos->first > 65536 ||
                lenPos->second + lenPos->first * 2 > buf.size()) {
                return std::nullopt;
            }
            const std::size_t count = static_cast<std::size_t>(lenPos->first);
            if (count == 0) return std::string{};
            std::wstring wide(count, L'\0');
            for (std::size_t i = 0; i < count; ++i) {
                const std::size_t p = lenPos->second + i * 2;
                wide[i] = static_cast<wchar_t>((static_cast<std::uint16_t>(buf[p]) << 8) | buf[p + 1]);
            }
            const int needed = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                                   wide.data(), static_cast<int>(wide.size()),
                                                   nullptr, 0, nullptr, nullptr);
            if (needed <= 0) return std::nullopt;
            std::string utf8(static_cast<std::size_t>(needed), '\0');
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                wide.data(), static_cast<int>(wide.size()),
                                utf8.data(), needed, nullptr, nullptr);
            return utf8;
        }
        return std::nullopt;
    }

    std::optional<PlistStringMap> parseTopDict() const {
        const auto offOpt = objectOffset(topObject);
        if (!offOpt || *offOpt >= buf.size()) return std::nullopt;
        const std::size_t off = static_cast<std::size_t>(*offOpt);
        const std::uint8_t marker = buf[off];
        if ((marker >> 4) != 0xD) return std::nullopt;
        const auto cntPos = readCount(off + 1, marker & 0x0F);
        if (!cntPos || cntPos->first > 256) return std::nullopt;
        const std::size_t count = static_cast<std::size_t>(cntPos->first);
        const std::size_t refsStart = cntPos->second;
        if (refsStart + count * 2 * refSize > buf.size()) return std::nullopt;

        PlistStringMap out;
        out.entries.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto kIdx = readBeUint(buf, refsStart + i * refSize, refSize);
            const auto vIdx = readBeUint(buf, refsStart + (count + i) * refSize, refSize);
            if (!kIdx || !vIdx) return std::nullopt;
            const auto key = readString(*kIdx);
            const auto val = readString(*vIdx);
            if (key && val) {
                out.entries.emplace_back(*key, *val);
            }
        }
        return out;
    }
};

std::optional<PlistStringMap> parseBplist00(std::span<const std::uint8_t> raw) {
    if (raw.size() < 40 || std::memcmp(raw.data(), "bplist00", 8) != 0) return std::nullopt;
    const std::size_t trailer = raw.size() - 32;
    BplistReader reader;
    reader.buf = raw;
    reader.offsetSize = raw[trailer + 6];
    reader.refSize = raw[trailer + 7];
    if ((reader.offsetSize != 1 && reader.offsetSize != 2 && reader.offsetSize != 4 && reader.offsetSize != 8) ||
        (reader.refSize != 1 && reader.refSize != 2 && reader.refSize != 4 && reader.refSize != 8)) {
        return std::nullopt;
    }
    const auto numObj = readBeUint(raw, trailer + 8, 8);
    const auto topObj = readBeUint(raw, trailer + 16, 8);
    const auto offTbl = readBeUint(raw, trailer + 24, 8);
    if (!numObj || !topObj || !offTbl || *numObj == 0 || *topObj >= *numObj ||
        *offTbl < 8 || *offTbl + (*numObj) * reader.offsetSize > trailer) {
        return std::nullopt;
    }
    reader.numObjects = *numObj;
    reader.topObject = *topObj;
    reader.offsetTableOff = *offTbl;
    return reader.parseTopDict();
}

std::optional<PlistStringMap> parseXmlPlist(std::string_view xml) {
    const auto dictStart = xml.find("<dict>");
    const auto dictEnd = xml.rfind("</dict>");
    if (dictStart == std::string_view::npos) {
        if (xml.find("<dict/>") != std::string_view::npos || xml.find("<dict />") != std::string_view::npos) {
            return PlistStringMap{};
        }
        return std::nullopt;
    }
    if (dictEnd == std::string_view::npos || dictEnd < dictStart) return std::nullopt;

    PlistStringMap out;
    std::size_t pos = dictStart + 6;
    while (pos < dictEnd) {
        const auto keyOpen = xml.find("<key>", pos);
        if (keyOpen == std::string_view::npos || keyOpen >= dictEnd) break;
        const auto keyClose = xml.find("</key>", keyOpen + 5);
        if (keyClose == std::string_view::npos || keyClose >= dictEnd) break;
        std::string key = unescapeXml(xml.substr(keyOpen + 5, keyClose - (keyOpen + 5)));
        pos = keyClose + 6;

        while (pos < dictEnd && (xml[pos] == ' ' || xml[pos] == '\t' || xml[pos] == '\r' || xml[pos] == '\n')) {
            ++pos;
        }
        if (xml.substr(pos).starts_with("<string>")) {
            const auto valClose = xml.find("</string>", pos + 8);
            if (valClose == std::string_view::npos || valClose > dictEnd) break;
            out.entries.emplace_back(
                std::move(key), unescapeXml(xml.substr(pos + 8, valClose - (pos + 8))));
            pos = valClose + 9;
        } else if (xml.substr(pos).starts_with("<string/>") || xml.substr(pos).starts_with("<string />")) {
            out.entries.emplace_back(std::move(key), std::string{});
            const auto closeTag = xml.find('>', pos);
            pos = (closeTag == std::string_view::npos) ? dictEnd : closeTag + 1;
        }
    }
    return out;
}

bool sendLengthPrefixedXmlPlist(apple::IByteStream& stream, std::string_view xml, int timeoutMs) {
    if (xml.size() > 1024u * 1024u) return false;
    apple::Bytes buf(4 + xml.size());
    const std::uint32_t len = static_cast<std::uint32_t>(xml.size());
    buf[0] = static_cast<std::uint8_t>((len >> 24) & 0xFFu);
    buf[1] = static_cast<std::uint8_t>((len >> 16) & 0xFFu);
    buf[2] = static_cast<std::uint8_t>((len >> 8) & 0xFFu);
    buf[3] = static_cast<std::uint8_t>(len & 0xFFu);
    std::memcpy(buf.data() + 4, xml.data(), xml.size());
    return stream.writeAll(buf, timeoutMs);
}

enum class PlistReadStatus { ok, timeout, eofOrError };

PlistReadStatus recvLengthPrefixedPlist(
    apple::IByteStream& stream,
    apple::Bytes& outRaw,
    int idleSliceMs,
    const std::atomic_bool& stopRequested,
    const std::atomic_bool& broken) {
    std::array<std::uint8_t, 4> hdr{};
    std::size_t hdrOff = 0;
    while (hdrOff < hdr.size()) {
        if (stopRequested.load(std::memory_order_acquire) || broken.load(std::memory_order_acquire)) {
            return PlistReadStatus::eofOrError;
        }
        const auto got = stream.readSome(std::span<std::uint8_t>(hdr).subspan(hdrOff), idleSliceMs);
        if (!got) {
            if (hdrOff == 0) return PlistReadStatus::timeout;
            // Already received partial length header; wait synchronously to finish header.
            if (!stream.readExact(std::span<std::uint8_t>(hdr).subspan(hdrOff), 5000)) {
                return PlistReadStatus::eofOrError;
            }
            hdrOff = hdr.size();
            break;
        }
        if (*got == 0) return PlistReadStatus::eofOrError;
        hdrOff += *got;
    }

    const std::uint32_t len =
        (static_cast<std::uint32_t>(hdr[0]) << 24) |
        (static_cast<std::uint32_t>(hdr[1]) << 16) |
        (static_cast<std::uint32_t>(hdr[2]) << 8) |
        static_cast<std::uint32_t>(hdr[3]);
    if (len == 0 || len > 4u * 1024u * 1024u) return PlistReadStatus::eofOrError;
    outRaw.resize(len);
    if (!stream.readExact(outRaw, 6000)) return PlistReadStatus::eofOrError;
    return PlistReadStatus::ok;
}

std::optional<PlistStringMap> recvPlistBlocking(
    apple::IByteStream& stream,
    int totalTimeoutMs,
    const std::atomic_bool& stopRequested,
    const std::atomic_bool& broken) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(totalTimeoutMs);
    apple::Bytes raw;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto status = recvLengthPrefixedPlist(stream, raw, 400, stopRequested, broken);
        if (status == PlistReadStatus::ok) return parseNotificationPlist(raw);
        if (status == PlistReadStatus::eofOrError) return std::nullopt;
    }
    return std::nullopt;
}

bool sendRsdCheckinAndObserve(
    apple::IByteStream& stream,
    const std::atomic_bool& stopRequested,
    const std::atomic_bool& broken) {
    static constexpr std::string_view kCheckinXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "\t<key>Label</key>\n"
        "\t<string>Daste</string>\n"
        "\t<key>ProtocolVersion</key>\n"
        "\t<string>2</string>\n"
        "\t<key>Request</key>\n"
        "\t<string>RSDCheckin</string>\n"
        "</dict>\n"
        "</plist>\n";

    if (!sendLengthPrefixedXmlPlist(stream, kCheckinXml, 5000)) return false;

    const auto r1 = recvPlistBlocking(stream, 6000, stopRequested, broken);
    if (!r1 || !r1->find("Error").empty()) return false;
    const auto req1 = r1->find("Request");
    if (!req1.empty() && req1 != "RSDCheckin") return false;

    const auto r2 = recvPlistBlocking(stream, 6000, stopRequested, broken);
    if (!r2 || !r2->find("Error").empty()) return false;
    const auto req2 = r2->find("Request");
    if (!req2.empty() && req2 != "StartService") return false;

    static constexpr const char* kNotifications[] = {
        "com.apple.pasteboard.notify.changed",
        "com.apple.springboard.lockstate",
        "com.apple.mobile.keybagd.lock_status",
    };
    for (const char* name : kNotifications) {
        std::ostringstream oss;
        oss << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
            << "<plist version=\"1.0\">\n"
            << "<dict>\n"
            << "\t<key>Command</key>\n"
            << "\t<string>ObserveNotification</string>\n"
            << "\t<key>Name</key>\n"
            << "\t<string>" << escapeXml(name) << "</string>\n"
            << "</dict>\n"
            << "</plist>\n";
        if (!sendLengthPrefixedXmlPlist(stream, oss.str(), 5000)) return false;
    }
    return true;
}

std::optional<std::string> utf16LeBytesToUtf8(std::span<const std::uint8_t> utf16Le) {
    if (utf16Le.empty() || (utf16Le.size() % 2) != 0) return std::nullopt;
    const int wcharCount = static_cast<int>(utf16Le.size() / 2);
    const wchar_t* src = reinterpret_cast<const wchar_t*>(utf16Le.data());
    for (int i = 0; i < wcharCount; ++i) {
        if (src[i] == L'\0') return std::nullopt;
    }
    const int utf8Len = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, src, wcharCount, nullptr, 0, nullptr, nullptr);
    if (utf8Len <= 0 || static_cast<std::size_t>(utf8Len) > WindowsIPhoneClipboard::maxTextBytes) {
        return std::nullopt;
    }
    std::string utf8(static_cast<std::size_t>(utf8Len), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, src, wcharCount,
                            utf8.data(), utf8Len, nullptr, nullptr) != utf8Len) {
        return std::nullopt;
    }
    if (utf8.find('\0') != std::string::npos || utf8.find(kDasteWirePrefix) != std::string::npos) {
        return std::nullopt;
    }
    return utf8;
}

bool isOnlyWhitespaceOrObjectReplacement(std::string_view utf8) noexcept {
    std::size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            ++i;
            continue;
        }
        if (i + 2 < utf8.size() && c == 0xEF &&
            static_cast<unsigned char>(utf8[i + 1]) == 0xBF &&
            static_cast<unsigned char>(utf8[i + 2]) == 0xBC) {
            i += 3;
            continue;
        }
        return false;
    }
    return true;
}

std::optional<std::wstring> utf8ToStrictWide(std::string_view utf8) {
    if (utf8.empty() || utf8.size() > WindowsIPhoneClipboard::maxTextBytes ||
        utf8.find('\0') != std::string::npos || utf8.find(kDasteWirePrefix) != std::string::npos) {
        return std::nullopt;
    }
    const int wlen = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (wlen <= 0) return std::nullopt;
    std::wstring wide(static_cast<std::size_t>(wlen), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                            utf8.data(), static_cast<int>(utf8.size()),
                            wide.data(), wlen) != wlen) {
        return std::nullopt;
    }
    return wide;
}

bool setClipboardDwordFormat(UINT format, DWORD value) noexcept {
    if (!format) return false;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
    if (!mem) return false;
    void* locked = GlobalLock(mem);
    if (!locked) {
        GlobalFree(mem);
        return false;
    }
    std::memcpy(locked, &value, sizeof(DWORD));
    GlobalUnlock(mem);
    if (!SetClipboardData(format, mem)) {
        GlobalFree(mem);
        return false;
    }
    return true;
}

bool writeWindowsClipboardText(std::wstring_view wide) noexcept {
    if (wide.empty()) return false;
    HWND owner = CreateWindowExW(
        0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!owner) return false;

    bool opened = false;
    for (int attempt = 0; attempt < 6; ++attempt) {
        if (OpenClipboard(owner)) {
            opened = true;
            break;
        }
        Sleep(15);
    }
    if (!opened) {
        DestroyWindow(owner);
        return false;
    }

    const bool emptied = EmptyClipboard() != FALSE;
    bool ok = false;
    if (emptied) {
        static const UINT cfIgnore = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
        static const UINT cfExclude = RegisterClipboardFormatW(
            L"ExcludeClipboardContentFromMonitorProcessing");
        static const UINT cfCloud = RegisterClipboardFormatW(L"CanUploadToCloudClipboard");
        const std::size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
        HGLOBAL textMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (textMem) {
            void* dst = GlobalLock(textMem);
            if (dst) {
                std::memcpy(dst, wide.data(), wide.size() * sizeof(wchar_t));
                reinterpret_cast<wchar_t*>(dst)[wide.size()] = L'\0';
                GlobalUnlock(textMem);
                if (setClipboardDwordFormat(cfIgnore, 1) &&
                    setClipboardDwordFormat(cfExclude, 1) &&
                    setClipboardDwordFormat(cfCloud, 0) &&
                    SetClipboardData(CF_UNICODETEXT, textMem)) {
                    ok = true;
                } else {
                    GlobalFree(textMem);
                }
            } else {
                GlobalFree(textMem);
            }
        }
    }
    CloseClipboard();
    DestroyWindow(owner);
    return ok;
}

std::string bytesToHex(std::span<const std::uint8_t> bytes) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (std::uint8_t b : bytes) {
        out.push_back(hex[b >> 4]);
        out.push_back(hex[b & 0x0F]);
    }
    return out;
}

std::string extractChangeId(const apple::XpcValue& root) {
    const apple::XpcValue* pb = root.find("pasteboard");
    const apple::XpcValue* meta = pb ? pb->find("metadata") : root.find("metadata");
    if (!meta) return {};

    std::string changeStr;
    if (const auto* cc = meta->find("changeCount")) {
        if (auto s = cc->asSigned()) changeStr = std::to_string(*s);
        else if (auto u = cc->asUnsigned()) changeStr = std::to_string(*u);
    }
    if (changeStr.empty()) return {};

    std::string nonceStr;
    if (const auto* n = meta->find("nonce")) {
        if (!n->isNull()) {
            if (const auto* ns = n->asString()) {
                if (!ns->empty()) nonceStr = "s:" + *ns;
            } else if (const auto* nd = n->asData()) {
                nonceStr = "b:" + bytesToHex(*nd);
            } else if (const auto nu = n->asUuid()) {
                nonceStr = "g:" + bytesToHex(nu->bytes);
            } else if (const auto nsInt = n->asSigned()) {
                nonceStr = "i:" + std::to_string(*nsInt);
            } else if (const auto nuInt = n->asUnsigned()) {
                nonceStr = "u:" + std::to_string(*nuInt);
            }
        }
    }
    if (nonceStr.empty()) return changeStr;
    return nonceStr + ":" + changeStr;
}

std::optional<std::string> extractInlineEntryText(const apple::XpcValue& entry) {
    const apple::XpcValue* dataVal = entry.find("data");
    if (!dataVal) return std::nullopt;

    std::string raw;
    if (const auto* bytes = dataVal->asData()) {
        raw.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    } else if (const auto* str = dataVal->asString()) {
        raw = *str;
    } else {
        return std::nullopt;
    }
    if (!utf8ToStrictWide(raw) || isOnlyWhitespaceOrObjectReplacement(raw)) return std::nullopt;
    return raw;
}

std::wstring utf8ToWide(std::string_view utf8) {
    if (utf8.empty() || utf8.size() > 32767) return {};
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), out.data(), n);
    return out;
}

HGLOBAL globalCopy(const void* data, std::size_t size) noexcept {
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, size ? size : 1);
    if (!mem) return nullptr;
    void* p = GlobalLock(mem);
    if (!p) {
        GlobalFree(mem);
        return nullptr;
    }
    if (size) std::memcpy(p, data, size);
    GlobalUnlock(mem);
    return mem;
}

// Opens the clipboard for a short-lived message-only owner window, empties it
// and marks the new content as already synced (Daste's own capture and
// Windows clipboard history skip it), then lets `fill` add the formats.
template <class Fill>
bool writeWindowsClipboard(Fill&& fill) noexcept {
    HWND owner = CreateWindowExW(
        0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!owner) return false;
    bool opened = false;
    for (int attempt = 0; attempt < 6; ++attempt) {
        if (OpenClipboard(owner)) {
            opened = true;
            break;
        }
        Sleep(15);
    }
    if (!opened) {
        DestroyWindow(owner);
        return false;
    }
    bool ok = false;
    if (EmptyClipboard()) {
        static const UINT cfIgnore = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
        static const UINT cfExclude = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
        static const UINT cfCloud = RegisterClipboardFormatW(L"CanUploadToCloudClipboard");
        ok = setClipboardDwordFormat(cfIgnore, 1) && setClipboardDwordFormat(cfExclude, 1) &&
             setClipboardDwordFormat(cfCloud, 0) && fill();
    }
    CloseClipboard();
    DestroyWindow(owner);
    return ok;
}

bool setClipboardBytes(UINT format, std::span<const std::uint8_t> bytes) noexcept {
    if (!format) return false;
    HGLOBAL mem = globalCopy(bytes.data(), bytes.size());
    if (!mem) return false;
    if (!SetClipboardData(format, mem)) {
        GlobalFree(mem);
        return false;
    }
    return true;
}

bool writeWindowsClipboardImage(const TranscodedImage& image) noexcept {
    static const UINT cfPng = RegisterClipboardFormatW(L"PNG");
    return writeWindowsClipboard([&] {
        // CF_DIB for every Win32 program; "PNG" keeps transparency for those that read it.
        const bool dib = setClipboardBytes(CF_DIB, image.dib);
        const bool png = setClipboardBytes(cfPng, image.png);
        return dib || png;
    });
}

std::vector<std::uint8_t> dropFilesBytes(const std::wstring& path) {
    std::vector<std::uint8_t> out(sizeof(DROPFILES) + (path.size() + 2) * sizeof(wchar_t), 0);
    DROPFILES df{};
    df.pFiles = sizeof(DROPFILES);
    df.fWide = TRUE;
    std::memcpy(out.data(), &df, sizeof(df));
    std::memcpy(out.data() + sizeof(DROPFILES), path.data(), path.size() * sizeof(wchar_t));
    return out;
}

bool writeWindowsClipboardFile(const std::wstring& path) noexcept {
    static const UINT cfDropEffect = RegisterClipboardFormatW(L"Preferred DropEffect");
    const auto drop = dropFilesBytes(path);
    return writeWindowsClipboard([&] {
        const bool files = setClipboardBytes(CF_HDROP, drop);
        if (files) setClipboardDwordFormat(cfDropEffect, 1 /* DROPEFFECT_COPY */);
        return files;
    });
}

std::wstring receivedFilesDirectory() {
    PWSTR base = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &base)) && base) {
        dir = base;
        CoTaskMemFree(base);
    }
    if (dir.empty()) return {};
    for (const wchar_t* part : {L"\\Daste", L"\\iPhone", L"\\Received"}) {
        dir += part;
        if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return {};
    }
    const DWORD attr = GetFileAttributesW(dir.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) || (attr & FILE_ATTRIBUTE_REPARSE_POINT)) {
        return {};
    }
    return dir;
}

// Writes a file the phone sent under a fresh name ("name (2).ext" when taken).
// CREATE_NEW never replaces an existing file.
std::optional<std::wstring> saveReceivedFile(std::string_view safeUtf8Name, std::span<const std::uint8_t> bytes) {
    const auto dir = receivedFilesDirectory();
    const auto name = utf8ToWide(safeUtf8Name);
    if (dir.empty() || name.empty()) return std::nullopt;
    const auto dot = name.rfind(L'.');
    const std::wstring stem = dot == std::wstring::npos ? name : name.substr(0, dot);
    const std::wstring ext = dot == std::wstring::npos ? std::wstring{} : name.substr(dot);
    for (int n = 1; n <= 200; ++n) {
        const std::wstring path = dir + L"\\" + (n == 1 ? name : stem + L" (" + std::to_wstring(n) + L")" + ext);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_EXISTS) continue;
            return std::nullopt;
        }
        bool ok = true;
        std::size_t done = 0;
        while (ok && done < bytes.size()) {
            DWORD wrote = 0;
            const DWORD chunk = static_cast<DWORD>((std::min)(bytes.size() - done, std::size_t(1) << 20));
            ok = WriteFile(h, bytes.data() + done, chunk, &wrote, nullptr) && wrote == chunk;
            done += wrote;
        }
        ok = ok && FlushFileBuffers(h);
        CloseHandle(h);
        if (!ok) {
            DeleteFileW(path.c_str());
            return std::nullopt;
        }
        return path;
    }
    return std::nullopt;
}

bool differentChange(const PasteboardListing& a, const PasteboardListing& b) noexcept {
    return !a.changeId.empty() && !b.changeId.empty() && a.changeId != b.changeId;
}

int transferTimeoutMs(std::uint64_t bytes) noexcept {
    // At least 1 MiB/s on top of a fixed 30 s, as CopiaGo allows for slow links.
    const std::uint64_t ms = 30000 + (bytes / (1024 * 1024) + 1) * 1000;
    return static_cast<int>((std::min<std::uint64_t>)(ms, 600000));
}

} // namespace

std::string_view PlistStringMap::find(std::string_view key) const noexcept {
    for (const auto& [k, v] : entries) {
        if (k == key) return v;
    }
    return {};
}

std::optional<PlistStringMap> parseNotificationPlist(std::span<const std::uint8_t> raw) {
    if (raw.size() >= 8 && std::memcmp(raw.data(), "bplist00", 8) == 0) {
        return parseBplist00(raw);
    }
    return parseXmlPlist(std::string_view(reinterpret_cast<const char*>(raw.data()), raw.size()));
}

apple::XpcValue buildPasteboardPullRequest(bool allPromised) {
    apple::XpcValue::Dict policy;
    if (allPromised) {
        policy.emplace_back("allPromised", apple::XpcValue(apple::XpcValue::Dict{}));
    } else {
        apple::XpcValue::Dict threshold;
        threshold.emplace_back(
            "bytes", apple::XpcValue(static_cast<std::int64_t>(WindowsIPhoneClipboard::maxTextBytes)));
        policy.emplace_back("thresholdData", apple::XpcValue(std::move(threshold)));
    }
    apple::XpcValue::Dict req;
    req.emplace_back("command", apple::XpcValue(std::string("PULL")));
    req.emplace_back("pasteboardName", apple::XpcValue(std::string("general")));
    req.emplace_back("dataPolicy", apple::XpcValue(std::move(policy)));
    return apple::XpcValue(std::move(req));
}

PullReplyInfo parsePasteboardPullReply(const apple::XpcValue& reply) {
    PullReplyInfo info;
    if (const auto* err = reply.find("error")) {
        const auto* domain = err->find("domain") ? err->find("domain")->asString() : nullptr;
        const auto code = err->find("code") ? err->find("code")->asSigned() : std::nullopt;
        if (domain && *domain == "com.apple.dt.CoreDeviceError" && code && *code == 26006) {
            info.status = PullReplyStatus::universalClipboardSkipped;
            return info;
        }
        info.status = PullReplyStatus::error;
        return info;
    }

    info.changeId = extractChangeId(reply);
    const apple::XpcValue* pb = reply.find("pasteboard");
    const apple::XpcValue* itemsVal = pb ? pb->find("items") : reply.find("items");
    const auto* items = itemsVal ? itemsVal->asArray() : nullptr;
    if (!items || items->empty()) {
        info.status = PullReplyStatus::emptyOrUnsupported;
        return info;
    }

    static constexpr std::string_view kPreferredUti[] = {
        "public.utf8-plain-text",
        "public.plain-text",
        "public.text",
    };

    for (const auto& targetUti : kPreferredUti) {
        for (const auto& item : *items) {
            const auto* dataDict = item.find("data");
            if (!dataDict || !dataDict->asDict()) continue;
            const auto* entry = dataDict->find(targetUti);
            if (!entry || !entry->asDict()) continue;
            if (auto text = extractInlineEntryText(*entry)) {
                info.textUtf8 = std::move(*text);
                info.status = PullReplyStatus::ok;
                return info;
            }
            if (!entry->find("data") && !info.textSizeHint) {
                if (const auto* size = entry->find("size")) {
                    if (auto u = size->asUnsigned()) info.textSizeHint = *u;
                    else if (auto si = size->asSigned(); si && *si > 0) info.textSizeHint = static_cast<std::uint64_t>(*si);
                }
            }
        }
    }

    info.status = PullReplyStatus::emptyOrUnsupported;
    return info;
}

apple::XpcValue buildPasteboardSetRequest(std::string_view textUtf8) {
    apple::Bytes utf8Bytes(textUtf8.begin(), textUtf8.end());
    apple::XpcValue::Array types;
    apple::XpcValue::Dict dataDict;
    for (const char* uti : {"public.utf8-plain-text", "public.plain-text", "public.text"}) {
        types.emplace_back(apple::XpcValue(std::string(uti)));
        apple::XpcValue::Dict entry;
        entry.emplace_back("data", apple::XpcValue(utf8Bytes));
        dataDict.emplace_back(std::string(uti), apple::XpcValue(std::move(entry)));
    }
    apple::XpcValue::Dict item;
    item.emplace_back("types", apple::XpcValue(std::move(types)));
    item.emplace_back("data", apple::XpcValue(std::move(dataDict)));
    apple::XpcValue::Array items;
    items.emplace_back(apple::XpcValue(std::move(item)));

    apple::XpcValue::Dict req;
    req.emplace_back("command", apple::XpcValue(std::string("SET")));
    req.emplace_back("pasteboardName", apple::XpcValue(std::string("general")));
    req.emplace_back("items", apple::XpcValue(std::move(items)));
    req.emplace_back("sourceMetadata", apple::XpcValue(apple::XpcNull{}));
    return apple::XpcValue(std::move(req));
}

struct WindowsIPhoneClipboard::ActiveSession {
    std::unique_ptr<apple::IByteStream> controlStream;
    std::unique_ptr<apple::IByteStream> dataStream;
    std::unique_ptr<apple::AppleTlsPskTunnel> tunnel;
    std::unique_ptr<TlsCarrier> carrier;
    std::unique_ptr<apple::UserspaceTcpStack> stack;
    std::unique_ptr<apple::VirtualTcpStream> notifyStream;
    std::uint16_t pasteboardPort = 0;
    std::uint16_t notifyPort = 0;
    std::atomic_bool broken{false};
    // One way to close a session, shared by the pusher (failed send), the
    // coordinator (session ended), service stop and the destructor. The first
    // caller closes everything once, in order; concurrent callers wait for it.
    // Members are closed here but only destroyed with the session, so a thread
    // still holding the session never touches a freed stream.
    std::mutex lifecycleMutex;
    bool shutDown = false;

    void shutdown() noexcept {
        broken.store(true, std::memory_order_release);
        std::lock_guard lock(lifecycleMutex);
        if (shutDown) return;
        shutDown = true;
        if (notifyStream) notifyStream->close();
        if (stack) stack->stop();
        if (tunnel) tunnel->close();
        if (dataStream) dataStream->close();
        if (controlStream) controlStream->close();
    }

    // Swap in a new notification stream unless the session is closing.
    bool replaceNotifyStream(std::unique_ptr<apple::VirtualTcpStream> fresh) noexcept {
        std::lock_guard lock(lifecycleMutex);
        if (shutDown || broken.load(std::memory_order_acquire)) {
            if (fresh) fresh->close();
            return false;
        }
        if (notifyStream) notifyStream->close();
        notifyStream = std::move(fresh);
        return notifyStream != nullptr;
    }

    ~ActiveSession() {
        shutdown();
        notifyStream.reset();
        stack.reset();
        carrier.reset();
        tunnel.reset();
        dataStream.reset();
        controlStream.reset();
    }
};

bool WindowsIPhoneClipboard::start(sync::CapturePolicy policy, std::string explicitEndpoint) {
    if (running_.load(std::memory_order_acquire) || !sync::capturePolicyValid(policy)) return false;

    apple::IPhonePairingRecord rec;
    if (apple::loadPairingRecord(apple::defaultPairingRecordPath(), rec) !=
        apple::PairingLoadStatus::ok) {
        return false;
    }
    if (!explicitEndpoint.empty() && !parseIPhoneEndpoint(explicitEndpoint, 49152)) {
        return false;
    }

    {
        std::lock_guard lock(policyMutex_);
        policy_ = std::move(policy);
    }
    explicitEndpoint_ = std::move(explicitEndpoint);
    {
        std::lock_guard dlock(diagMutex_);
        diagDeviceName_ = rec.deviceName;
        diagDeviceModel_ = rec.deviceModel;
        diagLastEndpoint_ = rec.lastEndpoint;
        phase_ = IPhoneSyncPhase::discovering;
        recentDiagnostics_.clear();
    }
    {
        std::lock_guard clock(coordMutex_);
        wakeRequested_ = false;
    }
    stopRequested_.store(false, std::memory_order_release);
    running_.store(true, std::memory_order_release);
    appendDiag("service_started");

    pusherThread_ = std::thread([this] { runPusher(); });
    coordinatorThread_ = std::thread([this] { runCoordinator(); });
    return true;
}

void WindowsIPhoneClipboard::stop() noexcept {
    if (!running_.exchange(false, std::memory_order_acq_rel)) return;
    stopRequested_.store(true, std::memory_order_release);

    std::shared_ptr<ActiveSession> sess;
    {
        std::lock_guard lock(sessionMutex_);
        sess = std::move(activeSession_);
    }
    closeActiveSession(std::move(sess));

    {
        std::lock_guard lock(pushMutex_);
        pendingPush_.reset();
    }
    pushCv_.notify_all();
    {
        std::lock_guard lock(coordMutex_);
        wakeRequested_ = true;
    }
    coordCv_.notify_all();

    if (coordinatorThread_.joinable()) coordinatorThread_.join();
    if (pusherThread_.joinable()) pusherThread_.join();
    setPhase(IPhoneSyncPhase::stopped);
    appendDiag("service_stopped");
}

void WindowsIPhoneClipboard::setSendEnabled(bool enabled) noexcept {
    sendEnabled_.store(enabled, std::memory_order_release);
    if (!enabled) {
        std::lock_guard lock(pushMutex_);
        pendingPush_.reset();
    }
    appendDiag("toggle_send", enabled ? 1 : 0);
}

void WindowsIPhoneClipboard::setReceiveEnabled(bool enabled) noexcept {
    receiveEnabled_.store(enabled, std::memory_order_release);
    appendDiag("toggle_receive", enabled ? 1 : 0);
}

void WindowsIPhoneClipboard::setAutoDdiInstallEnabled(bool enabled) noexcept {
    autoDdiInstallEnabled_.store(enabled, std::memory_order_release);
    appendDiag("toggle_auto_ddi", enabled ? 1 : 0);
}

void WindowsIPhoneClipboard::setPolicy(sync::CapturePolicy policy) {
    if (!sync::capturePolicyValid(policy)) return;
    std::lock_guard lock(policyMutex_);
    policy_ = std::move(policy);
}

void WindowsIPhoneClipboard::notifyPowerResumed() noexcept {
    wakeCoordinator("wake_power_resumed");
}

void WindowsIPhoneClipboard::notifyNetworkChanged() noexcept {
    wakeCoordinator("wake_network_changed");
}

void WindowsIPhoneClipboard::requestReconnectNow() noexcept {
    wakeCoordinator("wake_manual_reconnect");
}

void WindowsIPhoneClipboard::wakeCoordinator(std::string_view reasonTag) noexcept {
    appendDiag(reasonTag);
    {
        std::lock_guard lock(coordMutex_);
        wakeRequested_ = true;
    }
    coordCv_.notify_all();
}

void WindowsIPhoneClipboard::setPhase(IPhoneSyncPhase phase) noexcept {
    std::lock_guard lock(diagMutex_);
    phase_ = phase;
}

void WindowsIPhoneClipboard::setFailureDetail(std::string_view stage, int code) noexcept {
    try {
        std::lock_guard lock(diagMutex_);
        diagLastFailureStage_.assign(stage);
        diagLastErrorCode_ = code;
    } catch (...) {
    }
}

void WindowsIPhoneClipboard::appendDiag(std::string_view tag, long long code) noexcept {
    try {
        auto line = sanitizeDiagnosticEvent(tag, code);
        if (line.empty()) return;
        std::lock_guard lock(diagMutex_);
        if (recentDiagnostics_.size() >= maxDiagEntries) {
            recentDiagnostics_.pop_front();
        }
        recentDiagnostics_.push_back(std::move(line));
    } catch (...) {
    }
}

IPhoneSyncSnapshot WindowsIPhoneClipboard::snapshot() const {
    IPhoneSyncSnapshot out;
    {
        std::lock_guard plock(policyMutex_);
        out.explicitEndpoint = explicitEndpoint_;
    }
    std::lock_guard lock(diagMutex_);
    out.phase = phase_;
    out.deviceName = diagDeviceName_;
    out.deviceModel = diagDeviceModel_;
    out.lastEndpoint = diagLastEndpoint_;
    out.lastFailureStage = diagLastFailureStage_;
    out.lastErrorCode = diagLastErrorCode_;
    out.consecutiveMissCount = diagConsecutiveMissCount_;
    out.sendEnabled = sendEnabled_.load(std::memory_order_acquire);
    out.receiveEnabled = receiveEnabled_.load(std::memory_order_acquire);
    out.pushedCount = pushedCount_;
    out.pulledCount = pulledCount_;
    out.lastDiscovery = diagLastDiscovery_;
    out.recentDiagnostics.assign(recentDiagnostics_.begin(), recentDiagnostics_.end());
    return out;
}

void WindowsIPhoneClipboard::queuePush(IPhonePushItem item) noexcept {
    try {
        {
            std::lock_guard lock(pushMutex_);
            pendingPush_ = std::move(item);
            pushGeneration_.fetch_add(1, std::memory_order_acq_rel);
        }
        pushCv_.notify_all();
    } catch (...) {
    }
}

void WindowsIPhoneClipboard::publish(
    const sync::CaptureSource& source, const ClipboardPayload& payload) noexcept {
    try {
        if (!running_.load(std::memory_order_acquire) ||
            stopRequested_.load(std::memory_order_acquire) ||
            !sendEnabled_.load(std::memory_order_acquire)) {
            return;
        }
        syncTrace("publish.called");
        bool allowed = false;
        {
            std::lock_guard plock(policyMutex_);
            // Privacy-excluded password-manager text is admitted only by NativeCapturePipeline's
            // mobileIncludePrivacy gate, while still obeying the user's app allow/exclude list.
            auto checkSource = source;
            checkSource.privacyExcluded = false;
            allowed = sync::sourceAllowed(policy_, checkSource);
        }
        if (!allowed) { syncTrace("publish.sourceRejected"); return; }
        // Never send a clip that came from the phone back to it.
        if (std::string_view(source.id).starts_with("iphone:")) { syncTrace("publish.fromPhone"); return; }

        const auto now = std::chrono::steady_clock::now();
        const auto projected = sync::projectAutoPayload(payload, false);
        if (!projected) {
            // No text: an image copied on the PC goes to the phone as PNG.
            // Images never come from privacy-marked sources (the pipeline only
            // forwards those as text), so no extra privacy check is needed here.
            if (source.privacyExcluded) { syncTrace("publish.notText"); return; }
            IPhonePushItem item;
            item.kind = IPhonePushItem::Kind::png;
            item.uti = "public.png";
            if (const auto* p = payload.find(ClipboardFormatId::png);
                p && sniffImageContainer(p->bytes) == ImageContainer::png) {
                item.bytes = p->bytes;
            } else if (const auto* d = payload.find(ClipboardFormatId::dibV5)) {
                item.dib = d->bytes;
            } else if (const auto* d2 = payload.find(ClipboardFormatId::dib)) {
                item.dib = d2->bytes;
            }
            if ((item.bytes.empty() && item.dib.empty()) || item.bytes.size() > kMaxPushedFileBytes) {
                syncTrace("publish.notText");
                return;
            }
            if (!item.bytes.empty()) {
                const auto hash = apple::crypto::sha256(item.bytes);
                std::lock_guard lock(stateMutex_);
                if (hash && hasLastPull_ && *hash == lastPullHash_ && (now - lastPullAt_) < echoSuppressionWindow) {
                    syncTrace("publish.echoSuppressed");
                    return;
                }
            }
            syncTrace("publish.queued.image.bytes", static_cast<long long>(item.bytes.size() + item.dib.size()));
            queuePush(std::move(item));
            return;
        }
        const auto& bytes = projected->formats().front().bytes;
        std::span<const std::uint8_t> text;
        for (std::size_t offset = 0; offset + 1 < bytes.size(); offset += 2) {
            if (!bytes[offset] && !bytes[offset + 1]) {
                text = std::span(bytes).first(offset + 2);
                break;
            }
        }
        if (!core::validText(text)) { syncTrace("publish.invalidText"); return; }

        auto utf8 = utf16LeBytesToUtf8(text.first(text.size() - 2));
        if (!utf8) { syncTrace("publish.utf8Failed"); return; }

        const auto hash = apple::crypto::sha256(
            std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(utf8->data()), utf8->size()));
        if (!hash) return;

        {
            std::lock_guard lock(stateMutex_);
            if (hasLastPull_ && *hash == lastPullHash_ &&
                (now - lastPullAt_) < echoSuppressionWindow) {
                syncTrace("publish.echoSuppressed");
                return;
            }
        }

        syncTrace("publish.queued.bytes", static_cast<long long>(utf8->size()));
        IPhonePushItem item;
        item.kind = IPhonePushItem::Kind::text;
        item.textUtf8 = std::move(*utf8);
        queuePush(std::move(item));
    } catch (...) {
    }
}

bool WindowsIPhoneClipboard::sendFile(const std::wstring& path) noexcept {
    try {
        if (!running_.load(std::memory_order_acquire) || stopRequested_.load(std::memory_order_acquire) ||
            path.empty() || path.size() > 32767) {
            return false;
        }
        const DWORD attr = GetFileAttributesW(path.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT |
                                                        FILE_ATTRIBUTE_DEVICE | FILE_ATTRIBUTE_OFFLINE))) {
            return false;
        }
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{};
        std::vector<std::uint8_t> bytes;
        bool ok = GetFileSizeEx(h, &size) && size.QuadPart > 0 &&
                  static_cast<std::uint64_t>(size.QuadPart) <= kMaxPushedFileBytes;
        if (ok) {
            bytes.resize(static_cast<std::size_t>(size.QuadPart));
            std::size_t done = 0;
            while (ok && done < bytes.size()) {
                DWORD got = 0;
                const DWORD want = static_cast<DWORD>((std::min)(bytes.size() - done, std::size_t(1) << 20));
                ok = ReadFile(h, bytes.data() + done, want, &got, nullptr) && got > 0;
                done += got;
            }
        }
        CloseHandle(h);
        if (!ok) return false;
        const auto slash = path.find_last_of(L"\\/");
        const std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
        const auto dot = name.rfind(L'.');
        std::string ext;
        if (dot != std::wstring::npos) {
            for (wchar_t c : name.substr(dot + 1)) {
                if (c > 127) { ext.clear(); break; }
                ext.push_back(static_cast<char>(c));
            }
        }
        IPhonePushItem item;
        item.kind = IPhonePushItem::Kind::file;
        item.uti = std::string(utiForFileExtension(ext));
        item.bytes = std::move(bytes);
        appendDiag("file_send_queued", static_cast<long long>(item.bytes.size()));
        queuePush(std::move(item));
        return true;
    } catch (...) {
        return false;
    }
}

void WindowsIPhoneClipboard::closeActiveSession(std::shared_ptr<ActiveSession> session) noexcept {
    if (session) session->shutdown();
}

void WindowsIPhoneClipboard::runCoordinator() {
    int backoffMs = 1000;
    int missCount = 0;
    while (!stopRequested_.load(std::memory_order_acquire)) {
        const auto startedAt = std::chrono::steady_clock::now();
        const auto outcome = runOneSession(explicitEndpoint_);
        if (stopRequested_.load(std::memory_order_acquire)) break;

        if (outcome == IPhoneSessionAttemptOutcome::connectedEnded &&
            (std::chrono::steady_clock::now() - startedAt) >= std::chrono::seconds(5)) {
            backoffMs = 1000;
            missCount = 0;
        }

        const auto decision = computeIPhoneReconnectDecision(outcome, missCount, backoffMs);
        setPhase(decision.phase);
        if (decision.stopCoordinator) {
            appendDiag("coord_stopped_fatal", static_cast<long long>(decision.phase));
            break;
        }

        backoffMs = decision.nextBackoffMs;
        missCount = decision.nextMissCount;
        {
            std::lock_guard dlock(diagMutex_);
            diagConsecutiveMissCount_ = missCount;
        }
        if (decision.phase == IPhoneSyncPhase::phoneAway) {
            appendDiag("coord_phone_away_wait_ms", decision.nextWaitMs);
        } else if (decision.phase == IPhoneSyncPhase::endpointUnreachable && missCount >= 6) {
            appendDiag("coord_endpoint_unreachable_wait_ms", decision.nextWaitMs);
        }

        // While waiting, listen for the phone's own mDNS announcement (it
        // sends one when it joins or rejoins the network) and connect at once.
        // Nothing is sent; at most one announcement wake per 8 s, so a phone
        // that is visible but unreachable cannot drive a tight retry loop.
        IPhoneAnnouncementWatcher watcher;
        const auto now = std::chrono::steady_clock::now();
        if (explicitEndpoint_.empty() && decision.nextWaitMs >= 1000 &&
            (lastAnnounceWakeAt_ == std::chrono::steady_clock::time_point{} ||
             now - lastAnnounceWakeAt_ >= std::chrono::seconds(8))) {
            watcher.start([this] {
                announceWoke_.store(true, std::memory_order_release);
                wakeCoordinator("wake_phone_announced");
            });
        }
        {
            std::unique_lock lock(coordMutex_);
            coordCv_.wait_for(lock, std::chrono::milliseconds(decision.nextWaitMs), [this] {
                return stopRequested_.load(std::memory_order_acquire) || wakeRequested_;
            });
        }
        watcher.stop();
        std::unique_lock lock(coordMutex_);
        if (wakeRequested_) {
            wakeRequested_ = false;
            backoffMs = 1000;
            missCount = 0;
            if (announceWoke_.exchange(false, std::memory_order_acq_rel)) {
                lastAnnounceWakeAt_ = std::chrono::steady_clock::now();
            }
        }
    }
}

void WindowsIPhoneClipboard::runPusher() {
    while (!stopRequested_.load(std::memory_order_acquire)) {
        IPhonePushItem item;
        std::shared_ptr<ActiveSession> sess;
        {
            std::unique_lock lock(pushMutex_);
            pushCv_.wait(lock, [this] {
                if (stopRequested_.load(std::memory_order_acquire)) return true;
                if (!pendingPush_.has_value()) return false;
                if (pushNeedsPngEncoding(*pendingPush_)) return true;
                std::lock_guard sl(sessionMutex_);
                return activeSession_ != nullptr && !activeSession_->broken.load(std::memory_order_acquire);
            });
            if (stopRequested_.load(std::memory_order_acquire)) break;
            if (pushNeedsPngEncoding(*pendingPush_)) {
                // Encode a copied bitmap now, not when the phone connects: a
                // waiting raw DIB (14 MiB for 2560x1440) becomes a far smaller
                // PNG. The same encoder and limit run as at send time, so the
                // phone receives the same bytes.
                auto dib = std::move(pendingPush_->dib);
                pendingPush_->dib.clear();
                const auto generation = pushGeneration_.load(std::memory_order_acquire);
                lock.unlock();
                auto png = pngFromDib(dib);
                std::vector<std::uint8_t>().swap(dib);
                const bool usable = png && !png->empty() && png->size() <= kMaxPushedFileBytes;
                lock.lock();
                if (pushGeneration_.load(std::memory_order_acquire) == generation && pendingPush_.has_value()) {
                    if (usable) {
                        pendingPush_->bytes = std::move(*png);
                    } else {
                        pendingPush_.reset();
                        lock.unlock();
                        appendDiag("push_image_encode_failed");
                    }
                }
                continue;
            }
            item = std::move(*pendingPush_);
            pendingPush_.reset();
        }
        {
            std::lock_guard sl(sessionMutex_);
            sess = activeSession_;
        }
        if (!sess || sess->broken.load(std::memory_order_acquire)) {
            std::lock_guard lock(pushMutex_);
            if (!pendingPush_.has_value()) pendingPush_ = std::move(item);
            continue;
        }
        if (item.kind == IPhonePushItem::Kind::png && item.bytes.empty() && !item.dib.empty()) {
            auto png = pngFromDib(item.dib);
            item.dib.clear();
            if (!png || png->empty() || png->size() > kMaxPushedFileBytes) {
                appendDiag("push_image_encode_failed");
                continue;
            }
            item.bytes = std::move(*png);
        }
        syncTrace("push.begin.bytes", static_cast<long long>(
            item.kind == IPhonePushItem::Kind::text ? item.textUtf8.size() : item.bytes.size()));
        if (!pushPendingToPhone(*sess, item)) {
            syncTrace("push.failed.sessionClosed");
            appendDiag("push_failed_session_closed");
            closeActiveSession(sess);
            std::lock_guard lock(pushMutex_);
            if (!pendingPush_.has_value()) pendingPush_ = std::move(item);
        }
    }
}

IPhoneSessionAttemptOutcome WindowsIPhoneClipboard::runOneSession(const std::string& explicitEndpoint) {
    using Outcome = IPhoneSessionAttemptOutcome;
    try {
        apple::IPhonePairingRecord rec;
        const auto path = apple::defaultPairingRecordPath();
        const auto loadSt = apple::loadPairingRecord(path, rec);
        if (loadSt == apple::PairingLoadStatus::notFound) {
            setFailureDetail("load_pairing_record", static_cast<int>(loadSt));
            return Outcome::notPaired;
        }
        if (loadSt != apple::PairingLoadStatus::ok) {
            setFailureDetail("load_pairing_record", static_cast<int>(loadSt));
            return Outcome::legacyPairingNeedsRepair;
        }

        {
            std::lock_guard dlock(diagMutex_);
            diagDeviceName_ = rec.deviceName;
            diagDeviceModel_ = rec.deviceModel;
            diagLastEndpoint_ = rec.lastEndpoint;
        }

        setPhase(IPhoneSyncPhase::discovering);
        // One Wi-Fi attempt (after CopiaGo 1.4.1 wifi_connect.rs): discovery and
        // TCP dialing overlap. The last good address is dialed at once while
        // mDNS runs; every address that turns up is dialed 250 ms after the
        // previous one, 4 s each, 10 s in all. Connected sockets go to
        // PairVerify one at a time, so the pairing record is never shared.
        StaggeredTcpDialer dialer(&stopRequested_);
        IPhoneDiscoveryDiagnostics discDiag;
        std::atomic_bool discCancel{false};
        std::mutex authenticatedMutex;
        std::vector<std::string> authenticatedDisplays; // addresses mDNS matched to the pinned tag
        std::vector<std::string> speculativeMismatches;  // PairVerify said "not this phone"
        std::thread discovery;
        auto stopDiscovery = [&]() noexcept {
            discCancel.store(true, std::memory_order_release);
            if (discovery.joinable()) discovery.join();
        };
        struct DiscoveryGuard {
            decltype(stopDiscovery)& stop;
            ~DiscoveryGuard() { stop(); }
        } discoveryGuard{stopDiscovery};

        if (!explicitEndpoint.empty()) {
            if (auto ep = parseIPhoneEndpoint(explicitEndpoint, 49152)) dialer.add(*ep);
            dialer.finishAdding();
        } else {
            if (!rec.lastEndpoint.empty()) {
                if (auto cached = parseIPhoneEndpoint(rec.lastEndpoint, 49152)) {
                    // DHCP may have handed this address to another Apple device:
                    // a PairVerify failure here moves on instead of being fatal.
                    cached->speculative = true;
                    dialer.add(*cached);
                }
            }
            discovery = std::thread([this, &dialer, &discDiag, &discCancel, &authenticatedMutex, &authenticatedDisplays] {
                try {
                    auto found = findPairedIPhoneEndpoints(4000, &discCancel, &discDiag);
                    {
                        std::lock_guard lock(authenticatedMutex);
                        for (const auto& ep : found) authenticatedDisplays.push_back(ep.display);
                    }
                    for (const auto& ep : found) dialer.add(ep);
                    // mDNS found nothing (multicast filtered, e.g. NTUSECURE, or DHCP
                    // gave the phone a new IP): probe port 49152 on ARP neighbours, and
                    // at most every 5 minutes sweep the local /24 when multicast looks
                    // blocked. Only PairVerify against the pinned key accepts a host.
                    if (discDiag.matchedEndpoints == 0 && !discCancel.load(std::memory_order_acquire)) {
                        const auto now = std::chrono::steady_clock::now();
                        const bool allowSweep = discDiag.multicastBlockedSuspected &&
                            (lastSubnetSweepAt_ == std::chrono::steady_clock::time_point{} ||
                             now - lastSubnetSweepAt_ >= std::chrono::minutes(5));
                        IPhoneSubnetScanStats scan;
                        auto scanned = findIPhoneEndpointsBySubnetProbe(49152, allowSweep, 400, &discCancel, &scan);
                        if (scan.sweptSubnet) lastSubnetSweepAt_ = now;
                        appendDiag(scan.sweptSubnet ? "disc_subnet_sweep_open" : "disc_arp_probe_open", scan.openHosts);
                        for (const auto& ep : scanned) dialer.add(ep);
                    }
                } catch (...) {
                }
                dialer.finishAdding();
            });
        }

        auto reportNoEndpoint = [&]() {
            stopDiscovery();
            {
                std::lock_guard dlock(diagMutex_);
                diagLastDiscovery_ = discDiag;
            }
            setFailureDetail(discDiag.multicastBlockedSuspected ? "mdns_multicast_blocked" : "mdns_no_endpoint",
                             discDiag.sawRemotePairingServices);
            appendDiag(discDiag.multicastBlockedSuspected ? "disc_multicast_blocked" : "disc_no_endpoint",
                       discDiag.rawMdnsQueriesSent);
        };

        bool sawDdiMissing = false;
        bool sawPasteboardUnavailable = false;
        bool retriedAfterDdi = false;
        std::optional<IPhoneEndpoint> retryEndpoint;
        const auto attemptStarted = std::chrono::steady_clock::now();
        for (;;) {
            if (stopRequested_.load(std::memory_order_acquire)) return Outcome::connectedEnded;

            std::unique_ptr<apple::IByteStream> controlStream;
            IPhoneEndpoint ep;
            if (retryEndpoint) {
                ep = std::move(*retryEndpoint);
                retryEndpoint.reset();
                int tcpErr = 0;
                controlStream = connectWinsockStreamEx(ep, 4000, &tcpErr, &stopRequested_);
                if (!controlStream) {
                    setFailureDetail("tcp_connect_control", tcpErr);
                    appendDiag("tcp_connect_control_failed", tcpErr);
                    continue;
                }
            } else {
                auto next = dialer.next();
                if (!next) {
                    const auto st = dialer.stats();
                    if (st.dialed > 0 && st.connected == 0) {
                        setFailureDetail("tcp_connect_control", st.lastError);
                        appendDiag("tcp_connect_control_failed", st.lastError);
                    }
                    break;
                }
                ep = std::move(next->endpoint);
                controlStream = std::move(next->stream);
                syncTrace("wifi.tcpConnected.ms", next->dialMs);
            }
            setPhase(IPhoneSyncPhase::connecting);
            const bool speculativeEndpoint = ep.speculative;
            apple::JsonRpPairingTransport rpTx(*controlStream);
            apple::AppleRemotePairingClient rpClient;
            const auto verifySt = rpClient.pairVerify(rpTx, rec, 6000);
            if (!speculativeEndpoint &&
                (verifySt == apple::PairVerifyStatus::deviceIdentityMismatch ||
                 verifySt == apple::PairVerifyStatus::deviceRejected)) {
                controlStream->close();
                setFailureDetail("pair_verify", static_cast<int>(verifySt));
                appendDiag("pair_verify_identity_mismatch", static_cast<long long>(verifySt));
                return Outcome::deviceIdentityMismatch;
            }
            if (speculativeEndpoint &&
                (verifySt == apple::PairVerifyStatus::deviceIdentityMismatch ||
                 verifySt == apple::PairVerifyStatus::deviceRejected)) {
                speculativeMismatches.push_back(ep.display);
            }
            if (verifySt != apple::PairVerifyStatus::ok) {
                controlStream->close();
                setFailureDetail("pair_verify", static_cast<int>(verifySt));
                appendDiag("pair_verify_failed", static_cast<long long>(verifySt));
                continue;
            }

            const auto tunnelPort = rpClient.createTcpListener(rpTx, GetCurrentProcessId(), 5000);
            if (!tunnelPort) {
                controlStream->close();
                setFailureDetail("create_tcp_listener", -1);
                appendDiag("create_tcp_listener_failed");
                continue;
            }

            IPhoneEndpoint dataEp = ep;
            dataEp.port = *tunnelPort;
            if (dataEp.addr.ss_family == AF_INET) {
                reinterpret_cast<sockaddr_in*>(&dataEp.addr)->sin_port = htons(*tunnelPort);
            } else {
                reinterpret_cast<sockaddr_in6*>(&dataEp.addr)->sin6_port = htons(*tunnelPort);
            }

            int dataErr = 0;
            auto dataStream = connectWinsockStreamEx(dataEp, 4000, &dataErr, &stopRequested_);
            if (!dataStream) {
                controlStream->close();
                setFailureDetail("tcp_connect_data", dataErr);
                appendDiag("tcp_connect_data_failed", dataErr);
                continue;
            }

            auto tunnel = std::make_unique<apple::AppleTlsPskTunnel>(*dataStream);
            if (!tunnel->connect(rpClient.encryptionKey(), 8000)) {
                tunnel->close();
                controlStream->close();
                setFailureDetail("tls_psk_handshake", -1);
                appendDiag("tls_psk_handshake_failed");
                continue;
            }

            auto carrier = std::make_unique<TlsCarrier>(*tunnel);
            auto stack = std::make_unique<apple::UserspaceTcpStack>(
                *carrier, tunnel->info().clientAddress, tunnel->info().serverAddress,
                tunnel->info().mtu, true);
            if (!stack->valid()) {
                tunnel->close();
                controlStream->close();
                setFailureDetail("userspace_tcp_init", -1);
                appendDiag("userspace_tcp_init_failed");
                continue;
            }

            auto rsdStream = stack->connect(tunnel->info().serverRsdPort, 5000);
            if (!rsdStream) {
                stack->stop();
                tunnel->close();
                controlStream->close();
                setFailureDetail("rsd_connect", -1);
                appendDiag("rsd_connect_failed");
                continue;
            }
            const auto rsd = apple::performRsdHandshake(
                *rsdStream, apple::defaultRsdHostUuid(), 6000);
            rsdStream->close();
            if (!rsd) {
                stack->stop();
                tunnel->close();
                controlStream->close();
                setFailureDetail("rsd_handshake", -1);
                appendDiag("rsd_handshake_failed");
                continue;
            }

            if (!hasCoreDeviceServices(*rsd)) {
                if (!retriedAfterDdi && autoDdiInstallEnabled_.load(std::memory_order_acquire)) {
                    const auto ddiDir = apple::defaultCryptexDdiCacheDir();
                    auto ddiSt = apple::ensureCryptexDdiCached(ddiDir, true, {}, &stopRequested_);
                    if (ddiSt == apple::DdiInstallStatus::ok) {
                        ddiSt = apple::installCryptexDdiOverRsd(*stack, *rsd, ddiDir, {}, &stopRequested_);
                    }
                    stack->stop();
                    tunnel->close();
                    controlStream->close();
                    if (ddiSt == apple::DdiInstallStatus::ok &&
                        !stopRequested_.load(std::memory_order_acquire)) {
                        appendDiag("ddi_auto_installed");
                        retriedAfterDdi = true;
                        std::unique_lock waitLock(coordMutex_);
                        coordCv_.wait_for(waitLock, std::chrono::milliseconds(500), [this] {
                            return stopRequested_.load(std::memory_order_acquire);
                        });
                        retryEndpoint = ep;
                        continue;
                    }
                    appendDiag("ddi_auto_failed", static_cast<long long>(ddiSt));
                } else {
                    stack->stop();
                    tunnel->close();
                    controlStream->close();
                }
                sawDdiMissing = true;
                appendDiag("rsd_ddi_missing");
                continue;
            }

            const auto pbIt = rsd->services.find(std::string(kPasteboardService));
            const auto npIt = rsd->services.find(std::string(kNotificationProxyService));
            if (pbIt == rsd->services.end() || npIt == rsd->services.end()) {
                sawPasteboardUnavailable = true;
                appendDiag("rsd_pasteboard_unavailable");
                stack->stop();
                tunnel->close();
                controlStream->close();
                continue;
            }

            auto notifyStream = stack->connect(npIt->second.port, 5000);
            std::atomic_bool setupBroken{false};
            if (!notifyStream || !sendRsdCheckinAndObserve(*notifyStream, stopRequested_, setupBroken)) {
                if (notifyStream) notifyStream->close();
                stack->stop();
                tunnel->close();
                controlStream->close();
                continue;
            }

            stopDiscovery();
            {
                std::lock_guard dlock(diagMutex_);
                diagLastDiscovery_ = discDiag;
            }
            appendDiag("wifi_connected_ms", static_cast<long long>(
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - attemptStarted).count()));

            if (rec.lastEndpoint != ep.display) {
                rec.lastEndpoint = ep.display;
                apple::savePairingRecord(path, rec);
                std::lock_guard dlock(diagMutex_);
                diagLastEndpoint_ = ep.display;
            }

            auto session = std::make_shared<ActiveSession>();
            session->controlStream = std::move(controlStream);
            session->dataStream = std::move(dataStream);
            session->tunnel = std::move(tunnel);
            session->carrier = std::move(carrier);
            session->stack = std::move(stack);
            session->notifyStream = std::move(notifyStream);
            session->pasteboardPort = pbIt->second.port;
            session->notifyPort = npIt->second.port;

            // Baseline initial PULL: record changeId without clobbering current Windows clipboard.
            if (!pullAndApply(*session, false)) {
                syncTrace("session.baselinePullFailed");
                appendDiag("session_baseline_pull_failed");
                closeActiveSession(session);
                return Outcome::endpointUnreachable;
            }
            syncTrace("session.active");
            setFailureDetail({}, 0);
            appendDiag("session_active");
            setPhase(IPhoneSyncPhase::connected);

            {
                std::lock_guard lock(sessionMutex_);
                activeSession_ = session;
            }
            {
                std::lock_guard plock(pushMutex_);
            }
            pushCv_.notify_all();

            apple::Bytes raw;
            auto lastPollAt = std::chrono::steady_clock::now();
            int consecutivePollFailures = 0;
            while (!stopRequested_.load(std::memory_order_acquire) &&
                   !session->broken.load(std::memory_order_acquire)) {
                const auto st = recvLengthPrefixedPlist(
                    *session->notifyStream, raw, 500, stopRequested_, session->broken);
                if (st == PlistReadStatus::timeout) {
                    const auto now = std::chrono::steady_clock::now();
                    if ((now - lastPollAt) >= std::chrono::seconds(2)) {
                        lastPollAt = now;
                        const auto poll = pullMetadataChangeId(*session);
                        if (!poll.transportOk) {
                            ++consecutivePollFailures;
                            appendDiag("poll_fail", consecutivePollFailures);
                            if (consecutivePollFailures >= 3) {
                                syncTrace("poll.failedLimit");
                                break;
                            }
                        } else {
                            consecutivePollFailures = 0;
                            if (!poll.universalClipboard && !poll.changeId.empty()) {
                                bool changed = false;
                                {
                                    std::lock_guard lock(stateMutex_);
                                    changed = !hasLastChange_ || poll.changeId != lastChangeId_;
                                }
                                if (changed) {
                                    syncTrace("poll.changeDetected");
                                    const bool apply = receiveEnabled_.load(std::memory_order_acquire);
                                    if (!pullAndApply(*session, apply)) break;
                                }
                            }
                        }
                    }
                    continue;
                }
                if (st == PlistReadStatus::eofOrError) {
                    if (stopRequested_.load(std::memory_order_acquire) ||
                        session->broken.load(std::memory_order_acquire)) {
                        break;
                    }
                    const std::string why = session->stack->stopped()
                        ? std::string("notify.eof.tunnelDown.") + session->tunnel->lastRecvFailure()
                        : std::string("notify.eof.streamOnly");
                    syncTrace(why.c_str());

                    if (!session->stack->stopped() && session->stack->valid()) {
                        appendDiag("notify_stream_recreate");
                        // The old stream stays alive (closed) until it is replaced, so a
                        // concurrent shutdown never closes a freed stream.
                        session->notifyStream->close();
                        auto freshNotify = session->stack->connect(session->notifyPort, 5000);
                        if (freshNotify && sendRsdCheckinAndObserve(*freshNotify, stopRequested_, session->broken) &&
                            session->replaceNotifyStream(std::move(freshNotify))) {
                            syncTrace("notify.recreated");
                            appendDiag("notify_recreated");
                            continue;
                        }
                        if (freshNotify) freshNotify->close();
                        appendDiag("notify_recreate_failed");
                    } else {
                        appendDiag("tunnel_closed");
                    }
                    break;
                }

                const auto msg = parseNotificationPlist(raw);
                if (!msg) { syncTrace("notify.parseFailed.bytes", static_cast<long long>(raw.size())); break; }
                const auto cmd = msg->find("Command");
                if (cmd == "ProxyDeath") { syncTrace("notify.proxyDeath"); appendDiag("notify_proxy_death"); break; }
                if (cmd == "RelayNotification") {
                    const auto name = msg->find("Name");
                    syncTrace(name == "com.apple.pasteboard.notify.changed" ? "notify.pasteboardChanged" : "notify.other");
                    if (name == "com.apple.pasteboard.notify.changed" ||
                        name == "com.apple.mobile.keybagd.lock_status" ||
                        name == "com.apple.springboard.lockstate") {
                        const bool apply = receiveEnabled_.load(std::memory_order_acquire);
                        if (!pullAndApply(*session, apply)) break;
                    }
                }
            }

            syncTrace("session.ended");
            appendDiag("session_ended");
            {
                std::lock_guard lock(sessionMutex_);
                if (activeSession_ == session) activeSession_.reset();
            }
            closeActiveSession(session);
            return Outcome::connectedEnded;
        }
        stopDiscovery();
        {
            // The cached address was dialed before mDNS confirmed it. If mDNS
            // then matched that same address to the pinned tag, its failed
            // PairVerify is the paired phone's: an identity mismatch, which
            // stops sync instead of retrying (never a silent downgrade).
            std::lock_guard lock(authenticatedMutex);
            for (const auto& bad : speculativeMismatches) {
                if (std::find(authenticatedDisplays.begin(), authenticatedDisplays.end(), bad) != authenticatedDisplays.end()) {
                    setFailureDetail("pair_verify", static_cast<int>(apple::PairVerifyStatus::deviceIdentityMismatch));
                    appendDiag("pair_verify_identity_mismatch_confirmed");
                    return Outcome::deviceIdentityMismatch;
                }
            }
        }
        if (sawDdiMissing) return Outcome::ddiMissing;
        if (sawPasteboardUnavailable) return Outcome::pasteboardUnavailable;
        if (dialer.stats().added == 0) {
            reportNoEndpoint();
            return Outcome::noEndpoint;
        }
        stopDiscovery();
        {
            std::lock_guard dlock(diagMutex_);
            diagLastDiscovery_ = discDiag;
        }
        // Only the stale cached address answered (or nothing did): the phone
        // was not found on this network rather than found but unreachable.
        if (discDiag.matchedEndpoints == 0 && dialer.stats().connected == 0 && explicitEndpoint.empty()) {
            reportNoEndpoint();
            return Outcome::noEndpoint;
        }
        return Outcome::endpointUnreachable;
    } catch (...) {
        return Outcome::endpointUnreachable;
    }
}

WindowsIPhoneClipboard::MetadataPollResult WindowsIPhoneClipboard::pullMetadataChangeId(ActiveSession& session) {
    MetadataPollResult result;
    std::lock_guard rpcLock(pullRpcMutex_);
    if (session.broken.load(std::memory_order_acquire) || !session.stack) return result;

    auto stream = session.stack->connect(session.pasteboardPort, 4000);
    if (!stream) return result;

    apple::RemoteXpcSession xpc(*stream);
    if (!xpc.init(5000)) {
        stream->close();
        return result;
    }
    if (!xpc.sendObject(buildPasteboardPullRequest(true), true, 5000)) {
        stream->close();
        return result;
    }
    const auto reply = xpc.recvReply(5000);
    stream->close();
    if (!reply) return result;

    result.transportOk = true;
    const auto parsed = parsePasteboardPullReply(*reply);
    if (parsed.status == PullReplyStatus::universalClipboardSkipped) {
        result.universalClipboard = true;
    } else {
        result.changeId = parsed.changeId;
    }
    return result;
}

std::optional<apple::XpcValue> WindowsIPhoneClipboard::pasteboardRpc(
    ActiveSession& session, const apple::XpcValue& request, int timeoutMs) {
    if (session.broken.load(std::memory_order_acquire) || !session.stack) return std::nullopt;
    auto stream = session.stack->connect(session.pasteboardPort, 5000);
    if (!stream) { syncTrace("rpc.connectFailed"); appendDiag("rpc_connect_failed"); return std::nullopt; }
    apple::RemoteXpcSession xpc(*stream);
    if (!xpc.init(6000)) {
        syncTrace("rpc.xpcInitFailed");
        appendDiag("rpc_xpc_init_failed");
        stream->close();
        return std::nullopt;
    }
    if (!xpc.sendObject(request, true, (std::max)(6000, timeoutMs))) {
        syncTrace("rpc.sendFailed");
        appendDiag("rpc_send_failed");
        stream->close();
        return std::nullopt;
    }
    auto reply = xpc.recvReply(timeoutMs);
    stream->close();
    if (!reply) {
        syncTrace("rpc.noReply");
        appendDiag(session.stack->stopped() ? "rpc_no_reply_tunnel_down" : "rpc_no_reply");
    }
    return reply;
}

bool WindowsIPhoneClipboard::pullAndApply(ActiveSession& session, bool applyToClipboard) {
    std::lock_guard rpcLock(pullRpcMutex_);
    if (session.broken.load(std::memory_order_acquire) || !session.stack) return false;

    const std::uint64_t pushGenAtStart = pushGeneration_.load(std::memory_order_acquire);
    auto remember = [&](const std::string& id) {
        if (id.empty()) return;
        std::lock_guard lock(stateMutex_);
        lastChangeId_ = id;
        hasLastChange_ = true;
    };

    // 1. Listing only: types, sizes and the change ID, no content.
    const auto listingReply = pasteboardRpc(session, buildPasteboardPull(PasteboardPullPolicy::allPromised), 6000);
    if (!listingReply) return false;
    const auto listing = parsePasteboardListing(*listingReply);
    if (listing.remote) { syncTrace("pull.universalClipboardSkipped"); return true; }
    if (!listing.ok) { syncTrace("pull.unexpectedReply"); return true; }
    if (!applyToClipboard) {
        remember(listing.changeId);
        syncTrace("pull.baseline.types", static_cast<long long>(listing.typeCount()));
        return true;
    }
    {
        std::lock_guard lock(stateMutex_);
        if (!listing.changeId.empty() && hasLastChange_ && listing.changeId == lastChangeId_) return true;
    }
    // Remember the change before reading it: a copy that cannot be read is
    // not retried on every poll.
    remember(listing.changeId);

    const auto kind = classifyPasteboard(listing);
    syncTrace("pull.kind", static_cast<long long>(kind));
    if (kind == PasteboardContentKind::empty || kind == PasteboardContentKind::unsupported) {
        if (kind == PasteboardContentKind::unsupported) appendDiag("pull_unsupported_types", static_cast<long long>(listing.typeCount()));
        return true;
    }

    std::optional<std::string> text;
    std::optional<TranscodedImage> image;
    std::optional<std::wstring> file;
    std::array<std::uint8_t, 32> receivedHash{};
    bool transportOk = true;

    // Text (Safari, Shortcuts and Notes included): the plain representation
    // may come after web formats, so ask for every representation up to a
    // threshold and pick the plain text; fetch a larger one by its own size.
    auto readText = [&](const PasteboardListing* already) -> std::optional<std::string> {
        PasteboardText t;
        std::optional<apple::XpcValue> reply;
        if (already) {
            t = takePasteboardText(*already);
        } else {
            reply = pasteboardRpc(session, buildPasteboardPull(PasteboardPullPolicy::threshold, kInitialTextThresholdBytes), 15000);
            if (!reply) { transportOk = false; return std::nullopt; }
            const auto l = parsePasteboardListing(*reply);
            if (l.remote || differentChange(listing, l)) { syncTrace("pull.textSuperseded"); return std::nullopt; }
            t = takePasteboardText(l);
        }
        if (t.utf8.empty() && t.pendingSize) {
            syncTrace("pull.textRetry.bytes", static_cast<long long>(*t.pendingSize));
            auto again = pasteboardRpc(session, buildPasteboardPull(PasteboardPullPolicy::threshold,
                                                                    static_cast<std::int64_t>(*t.pendingSize) + 1),
                                       transferTimeoutMs(*t.pendingSize));
            if (!again) { transportOk = false; return std::nullopt; }
            const auto l2 = parsePasteboardListing(*again);
            if (l2.remote || differentChange(listing, l2)) { syncTrace("pull.textSuperseded"); return std::nullopt; }
            t = takePasteboardText(l2);
        }
        if (t.utf8.empty()) {
            appendDiag("pull_text_unavailable");
            return std::nullopt;
        }
        return std::move(t.utf8);
    };

    if (kind == PasteboardContentKind::text) {
        text = readText(nullptr);
    } else if (kind == PasteboardContentKind::image) {
        // Each item's first representation comes inline; a photo's is
        // usually HEIC, which Windows decodes only with the HEIF extension,
        // so ask the phone for its JPEG or PNG rendition instead.
        auto reply = pasteboardRpc(session, buildPasteboardPull(PasteboardPullPolicy::promiseSecondary), 30000);
        if (!reply) return false;
        auto current = parsePasteboardListing(*reply);
        if (current.remote || differentChange(listing, current)) { syncTrace("pull.imageSuperseded"); return true; }
        auto picked = takePasteboardImage(current);
        std::optional<apple::XpcValue> resolvedReply;
        PasteboardListing resolved;
        if (!picked && current.declaresImage()) {
            // Some apps list the raster as a secondary type.
            resolvedReply = pasteboardRpc(session, buildPasteboardPull(PasteboardPullPolicy::allResolved), 60000);
            if (!resolvedReply) return false;
            resolved = parsePasteboardListing(*resolvedReply);
            if (resolved.remote || differentChange(listing, resolved)) { syncTrace("pull.imageSuperseded"); return true; }
            picked = takePasteboardImage(resolved);
        }
        if (picked) {
            std::vector<std::uint8_t> bytes(picked->bytes.begin(), picked->bytes.end());
            if (sniffImageContainer(bytes) == ImageContainer::heif) {
                const auto* item = current.items.size() > picked->itemIndex ? &current.items[picked->itemIndex] : nullptr;
                for (const std::string_view alt : {std::string_view("public.jpeg"), std::string_view("public.png")}) {
                    if (!item || !item->declares(alt)) continue;
                    auto r = pasteboardRpc(session, buildPasteboardResolve(picked->itemIndex, alt), 20000);
                    if (!r) { transportOk = false; break; }
                    const auto data = resolveReplyData(*r);
                    const auto container = data ? sniffImageContainer(*data) : ImageContainer::unknown;
                    if (data && ((alt == "public.jpeg" && container == ImageContainer::jpeg) ||
                                 (alt == "public.png" && container == ImageContainer::png))) {
                        bytes.assign(data->begin(), data->end());
                        syncTrace("pull.heicAlternate");
                        break;
                    }
                }
                if (!transportOk) return false;
                // A RESOLVE reply carries no change ID: confirm the copy is unchanged.
                auto check = pasteboardRpc(session, buildPasteboardPull(PasteboardPullPolicy::allPromised), 6000);
                if (!check) return false;
                const auto checked = parsePasteboardListing(*check);
                if (checked.remote || differentChange(listing, checked)) { syncTrace("pull.imageSuperseded"); return true; }
            }
            if (const auto h = apple::crypto::sha256(bytes)) receivedHash = *h;
            image = transcodeImageForClipboard(bytes);
            if (!image) appendDiag("pull_image_decode_failed", static_cast<long long>(sniffImageContainer(bytes)));
        } else {
            appendDiag("pull_image_unavailable");
        }
        if (!image && current.declaresText()) text = readText(&current);
    } else if (kind == PasteboardContentKind::file) {
        const auto uti = pasteboardFileUti(listing);
        if (!uti) return true;
        std::optional<std::uint64_t> size;
        for (const auto& item : listing.items) {
            if (const auto* e = item.entry(*uti); e && e->size) size = e->size;
        }
        if (size && *size > kMaxPulledFileBytes) {
            appendDiag("pull_file_too_large", static_cast<long long>(*size / (1024 * 1024)));
            return true;
        }
        const std::uint64_t threshold = size ? *size + 1 : kMaxPulledFileBytes + 1;
        auto reply = pasteboardRpc(session, buildPasteboardPull(PasteboardPullPolicy::threshold,
                                                                static_cast<std::int64_t>(threshold)),
                                   transferTimeoutMs(size ? *size : kMaxPulledFileBytes));
        if (!reply) return false;
        const auto described = parsePasteboardListing(*reply);
        if (described.remote || differentChange(listing, described)) { syncTrace("pull.fileSuperseded"); return true; }
        std::span<const std::uint8_t> data;
        for (const auto& item : described.items) {
            if (const auto* e = item.entry(*uti); e && e->hasData) {
                data = e->data();
                break;
            }
        }
        if (data.empty() || data.size() > kMaxPulledFileBytes || (size && data.size() != *size)) {
            appendDiag("pull_file_unavailable");
            return true;
        }
        const auto ext = fileExtensionForUti(*uti);
        const auto name = safeWindowsFileName(pasteboardFileName(described, *uti).value_or(std::string{}), ext);
        if (const auto h = apple::crypto::sha256(data)) receivedHash = *h;
        {
            std::lock_guard lock(stateMutex_);
            if (hasLastPush_ && receivedHash == lastPushHash_ && (std::chrono::steady_clock::now() - lastPushAt_) < echoSuppressionWindow) {
                return true;
            }
        }
        file = saveReceivedFile(name, data);
        if (!file) appendDiag("pull_file_save_failed");
    }
    if (!transportOk) return false;
    if (!text && !image && !file) return true;

    if (text) {
        if (const auto h = apple::crypto::sha256(std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(text->data()), text->size()))) {
            receivedHash = *h;
        }
    }
    {
        std::lock_guard lock(stateMutex_);
        if ((text || image) && hasLastPush_ && receivedHash == lastPushHash_ &&
            (std::chrono::steady_clock::now() - lastPushAt_) < echoSuppressionWindow) {
            return true;
        }
    }

    bool hasPending = false;
    {
        std::lock_guard plock(pushMutex_);
        hasPending = pendingPush_.has_value();
    }
    const std::uint64_t currentGen = pushGeneration_.load(std::memory_order_acquire);
    if (!shouldApplyPullResult(pushGenAtStart, currentGen, hasPending)) {
        syncTrace("pull.discardedForNewerPush");
        appendDiag("pull_discarded_newer_push");
        return true;
    }

    bool written = false;
    std::array<std::uint8_t, 32> clipboardHash = receivedHash;
    if (text) {
        const auto wide = utf8ToStrictWide(*text);
        written = wide && writeWindowsClipboardText(*wide);
    } else if (image) {
        written = writeWindowsClipboardImage(*image);
        // publish() compares the PNG it would send back with this hash.
        if (const auto h = apple::crypto::sha256(image->png)) clipboardHash = *h;
    } else if (file) {
        written = writeWindowsClipboardFile(*file);
    }
    syncTrace(written ? "pull.wroteWindowsClipboard" : "pull.windowsClipboardWriteFailed",
              static_cast<long long>(text ? 1 : image ? 2 : 3));
    // The clipboard and the history are separate results: a busy clipboard
    // does not lose the clip from history.
    if (written) {
        {
            std::lock_guard lock(stateMutex_);
            lastPullHash_ = clipboardHash;
            lastPullAt_ = std::chrono::steady_clock::now();
            hasLastPull_ = true;
        }
        std::lock_guard dlock(diagMutex_);
        ++pulledCount_;
    }
    std::string deviceName;
    {
        std::lock_guard dlock(diagMutex_);
        deviceName = diagDeviceName_;
    }
    appendDiag(!written ? "pull_clipboard_write_failed"
               : text ? "pull_applied" : image ? "pull_applied_image" : "pull_applied_file");

    // The clipboard write above carries "ignore" markers, so Daste's own capture
    // skips it. Save the decoded content explicitly instead, as an iPhone clip.
    if (!recordHistory_.load(std::memory_order_acquire)) {
        appendDiag("history_skipped_disabled");
    } else {
        const auto ms = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());
        if (auto item = iphoneHistoryItem(text ? &*text : nullptr, image ? &image->png : nullptr,
                                          file ? &*file : nullptr)) {
            item->source = iphoneHistorySource(deviceName);
            item->capturedAtMs = ms;
            item->remoteEvent = listing.changeId;
            const bool large = !item->named.empty();
            iphoneClipInbox.push(std::move(*item));
            syncTrace(large ? "pull.historyQueuedLargeImage" : "pull.historyQueued");
            appendDiag(large ? "history_queued_large_image" : "history_queued");
        } else {
            syncTrace("pull.historySkipped");
            appendDiag(image ? "history_skipped_image_too_large" : "history_skipped_payload");
        }
    }
    return true;
}

bool WindowsIPhoneClipboard::pushPendingToPhone(ActiveSession& session, const IPhonePushItem& item) {
    std::lock_guard rpcLock(pushRpcMutex_);
    if (session.broken.load(std::memory_order_acquire) || !session.stack) return false;

    const std::span<const std::uint8_t> content = item.kind == IPhonePushItem::Kind::text
        ? std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(item.textUtf8.data()), item.textUtf8.size())
        : std::span<const std::uint8_t>(item.bytes);
    const auto hash = apple::crypto::sha256(content);
    if (!hash) return true;

    {
        std::lock_guard lock(stateMutex_);
        lastPushHash_ = *hash;
        lastPushAt_ = std::chrono::steady_clock::now();
        hasLastPush_ = true;
    }

    const apple::XpcValue request = item.kind == IPhonePushItem::Kind::text ? buildPasteboardSetRequest(item.textUtf8)
        : item.kind == IPhonePushItem::Kind::png ? buildPasteboardSetPng(item.bytes)
        : buildPasteboardSetFile(item.bytes, item.uti);
    const auto reply = pasteboardRpc(session, request, item.kind == IPhonePushItem::Kind::text
                                                          ? 6000 : transferTimeoutMs(content.size()));
    if (!reply) { syncTrace("push.noReply"); return false; }

    const auto* cmdVal = reply->find("command");
    const auto* cmd = cmdVal ? cmdVal->asString() : nullptr;
    if (!cmd || *cmd != "SET_REPLY") {
        syncTrace(reply->find("error") ? "push.replyError" : "push.unexpectedReply");
        appendDiag("push_reply_error");
        // A refused SET (for instance an unsupported type) is not a broken tunnel.
        return reply->find("error") != nullptr;
    }
    syncTrace("push.ok");
    {
        std::lock_guard dlock(diagMutex_);
        ++pushedCount_;
    }
    appendDiag(item.kind == IPhonePushItem::Kind::text ? "push_ok"
               : item.kind == IPhonePushItem::Kind::png ? "push_ok_image" : "push_ok_file");

    const auto cid = extractChangeId(*reply);
    if (!cid.empty()) {
        std::lock_guard lock(stateMutex_);
        lastChangeId_ = cid;
        hasLastChange_ = true;
    }
    return true;
}

IPhoneReconnectDecision computeIPhoneReconnectDecision(
    IPhoneSessionAttemptOutcome outcome,
    int consecutiveNoEndpointCount,
    int currentBackoffMs) noexcept {
    using Outcome = IPhoneSessionAttemptOutcome;
    using Phase = IPhoneSyncPhase;

    IPhoneReconnectDecision decision;
    const int safeBackoff = currentBackoffMs < 1000 ? 1000 : currentBackoffMs;
    switch (outcome) {
    case Outcome::notPaired:
        decision.phase = Phase::notPaired;
        decision.stopCoordinator = true;
        return decision;
    case Outcome::legacyPairingNeedsRepair:
        decision.phase = Phase::legacyPairingNeedsRepair;
        decision.stopCoordinator = true;
        return decision;
    case Outcome::deviceIdentityMismatch:
        decision.phase = Phase::identityMismatch;
        decision.stopCoordinator = true;
        return decision;
    case Outcome::ddiMissing:
        decision.phase = Phase::ddiMissing;
        decision.stopCoordinator = false;
        decision.nextWaitMs = 15000;
        decision.nextBackoffMs = 4000;
        decision.nextMissCount = consecutiveNoEndpointCount;
        return decision;
    case Outcome::pasteboardUnavailable:
        decision.phase = Phase::pasteboardUnavailable;
        decision.stopCoordinator = false;
        decision.nextWaitMs = 5000;
        decision.nextBackoffMs = 2000;
        decision.nextMissCount = consecutiveNoEndpointCount;
        return decision;
    case Outcome::connectedEnded:
        // CopiaGo 1.4.1 connection.rs: retry a dropped session after about
        // 1 s, then every 4 s; a phone announcement wakes the wait early.
        decision.phase = Phase::backoff;
        decision.stopCoordinator = false;
        decision.nextWaitMs = safeBackoff;
        decision.nextBackoffMs = 4000;
        decision.nextMissCount = 0;
        return decision;
    case Outcome::noEndpoint:
    case Outcome::endpointUnreachable:
        decision.stopCoordinator = false;
        decision.nextMissCount = consecutiveNoEndpointCount + 1;
        if (decision.nextMissCount >= 6) {
            decision.phase = (outcome == Outcome::endpointUnreachable)
                ? Phase::endpointUnreachable
                : Phase::phoneAway;
            decision.nextWaitMs = 30000;
            decision.nextBackoffMs = 4000;
        } else {
            decision.phase = (outcome == Outcome::endpointUnreachable)
                ? Phase::endpointUnreachable
                : Phase::backoff;
            decision.nextWaitMs = safeBackoff;
            decision.nextBackoffMs = 4000;
        }
        return decision;
    }
    return decision;
}

bool shouldApplyPullResult(
    std::uint64_t generationAtPullStart,
    std::uint64_t currentGeneration,
    bool hasPendingPush) noexcept {
    return generationAtPullStart == currentGeneration && !hasPendingPush;
}

std::string sanitizeDiagnosticEvent(std::string_view tag, long long code) {
    std::string cleanTag;
    cleanTag.reserve(tag.size());
    for (char ch : tag) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        if ((uch >= 'a' && uch <= 'z') || (uch >= 'A' && uch <= 'Z') ||
            (uch >= '0' && uch <= '9') || uch == '_' || uch == '.' || uch == '-' || uch == ':') {
            cleanTag.push_back(ch);
        } else {
            cleanTag.push_back('_');
        }
        if (cleanTag.size() >= 64) break;
    }
    if (cleanTag.empty()) return {};

    SYSTEMTIME t{};
    GetLocalTime(&t);
    char ts[24]{};
    std::snprintf(ts, sizeof ts, "%02u:%02u:%02u.%03u ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    std::string out(ts);
    out += cleanTag;
    if (code >= 0) {
        out += " code=";
        out += std::to_string(code);
    }
    return out;
}

std::string iphoneHistorySource(std::string_view deviceName) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string name(deviceName.substr(0, 64));
    if (name.empty()) name = "iPhone";
    // Same encoding as "win32:%xx..." sources: every byte as %xx, so the id
    // never holds a space, colon or control character.
    std::string out = "iphone:";
    for (unsigned char c : name) {
        out.push_back('%');
        out.push_back(hex[c >> 4]);
        out.push_back(hex[c & 15]);
    }
    return out;
}

std::optional<IPhoneInboxItem> iphoneHistoryItem(
    const std::string* textUtf8, const std::vector<std::uint8_t>* png, const std::wstring* filePath) {
    try {
        IPhoneInboxItem item;
        // A PNG over the portable 16 MiB limit (a camera photo, say) is kept as
        // one local-only "PNG" format, as a large local copy is. It never syncs.
        if (!textUtf8 && png && png->size() > ClipboardPayload::maxBytes) {
            if (png->size() > localNamedByteLimit) return std::nullopt;
            item.named.push_back({"PNG", *png});
            return item;
        }
        auto payload = iphoneHistoryPayload(textUtf8, png, filePath);
        if (!payload) return std::nullopt;
        item.payload = std::move(*payload);
        return item;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<ClipboardPayload> iphoneHistoryPayload(
    const std::string* textUtf8, const std::vector<std::uint8_t>* png, const std::wstring* filePath) {
    try {
        ClipboardPayload payload;
        if (textUtf8) {
            const auto wide = utf8ToStrictWide(*textUtf8);
            if (!wide) return std::nullopt;
            std::vector<std::uint8_t> bytes;
            bytes.reserve((wide->size() + 1) * 2);
            for (wchar_t c : *wide) {
                bytes.push_back(static_cast<std::uint8_t>(c & 0xFF));
                bytes.push_back(static_cast<std::uint8_t>((c >> 8) & 0xFF));
            }
            bytes.push_back(0);
            bytes.push_back(0);
            if (payload.add(ClipboardFormatId::unicodeText, std::move(bytes)) != ClipboardPayloadStatus::ok) return std::nullopt;
        } else if (png) {
            if (png->empty() || payload.add(ClipboardFormatId::png, std::vector<std::uint8_t>(*png)) != ClipboardPayloadStatus::ok) {
                return std::nullopt;
            }
        } else if (filePath) {
            if (filePath->empty() || payload.add(ClipboardFormatId::fileDrop, dropFilesBytes(*filePath)) != ClipboardPayloadStatus::ok) {
                return std::nullopt;
            }
        } else {
            return std::nullopt;
        }
        if (!payload.valid()) return std::nullopt;
        return payload;
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace dk::win32
