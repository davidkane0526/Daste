// Daste - Pure C++20 Cryptex1 DDI downloader, verifier, Apple TSS client & cryptexd installer.
// Licensed under GNU GPL v3.0.
// Protocol and pinned asset hashes reference:
// - idevice (MIT License): services/cryptexd.rs, services/cryptexd/assets.rs, tss.rs
// - CopiaGo (GPL-3.0, https://github.com/xgod1862/CopiaGo): copiago-ddi
#include "AppleCryptexDdi.h"
#include "AppleCrypto.h"
#include "WindowsIdentity.h"
#include <windows.h>
#include <shlobj.h>
#include <wincrypt.h>
#include <winhttp.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace dk::sync::apple {
namespace {

constexpr std::uint64_t kNonceDomainCryptex = 2;
constexpr std::uint64_t kCryptexClientVersion = 3;
constexpr std::int64_t kDdiImageTypeIndex = 10;
constexpr std::uint64_t kDdiPersistence = 2;
constexpr std::uint64_t kDdiNoncePersistence = 1;
constexpr const char* kTssClientVersion = "libauthinstall-1033.0.2";
constexpr const wchar_t* kCryptexdService = L"";
constexpr std::string_view kCryptexdRsdName = "com.apple.security.cryptexd.remote";
constexpr std::string_view kDdiIdentifier = "com.apple.MobileAsset.DDI";

constexpr std::array<DdiPinnedAsset, 5> kPinnedAssets{{
    {"BuildManifest.plist", 804097ULL, "537391eb2f37e604fc693f422c1568af97220067853e663391ba3e8258569d6e"},
    {"Image.dmg", 17239040ULL, "500d4139f7963650e6c796d950267ed38909e7d183ad26bba073257529bfe173"},
    {"Image.dmg.cryptex_info", 428ULL, "0180ee20ce5daa7978fe38f24c742361726789ea6af82c3c1d2afc480734a531"},
    {"Image.dmg.root_hash", 229ULL, "5f3281961396be5fe008e11641ffc25c7db24c11d3789ff0c4ff0fa6d47b94ca"},
    {"Image.dmg.trustcache", 1851ULL, "2719aa3f1c99245432512116fb8a56d55ec224c706e545772d4c17c1233ac475"},
}};

constexpr std::array<const wchar_t*, 3> kMirrorBases{{
    L"https://raw.githubusercontent.com/doronz88/DeveloperDiskImage/dcec53989fa57695c2b3d3e11c2585f4735b2fef/PersonalizedImages/Xcode_iOS_DDI_Cryptex/",
    L"https://fastly.jsdelivr.net/gh/doronz88/DeveloperDiskImage@dcec53989fa57695c2b3d3e11c2585f4735b2fef/PersonalizedImages/Xcode_iOS_DDI_Cryptex/",
    L"https://cdn.jsdelivr.net/gh/doronz88/DeveloperDiskImage@dcec53989fa57695c2b3d3e11c2585f4735b2fef/PersonalizedImages/Xcode_iOS_DDI_Cryptex/",
}};

void notifyProgress(const DdiProgressCallback& cb, std::string_view key, int pct) noexcept {
    if (!cb) return;
    try {
        cb(key, pct);
    } catch (...) {
    }
}

std::string bytesToHexLower(std::span<const std::uint8_t> bytes) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (std::uint8_t b : bytes) {
        out.push_back(hex[b >> 4]);
        out.push_back(hex[b & 0x0F]);
    }
    return out;
}

std::optional<Bytes> readExactFileChecked(
    const std::filesystem::path& path, std::uint64_t maxSize = 64ULL * 1024ULL * 1024ULL) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return std::nullopt;
    const auto sz = in.tellg();
    if (sz < 0 || static_cast<std::uint64_t>(sz) > maxSize) return std::nullopt;
    Bytes out(static_cast<std::size_t>(sz));
    in.seekg(0, std::ios::beg);
    if (!out.empty() && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()))) {
        return std::nullopt;
    }
    return out;
}

bool verifyPinnedAssetFile(const std::filesystem::path& filePath, const DdiPinnedAsset& spec) noexcept {
    try {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(filePath, ec) || ec) return false;
        const auto sz = std::filesystem::file_size(filePath, ec);
        if (ec || sz != spec.byteSize) return false;

        std::ifstream in(filePath, std::ios::binary);
        if (!in) return false;
        Bytes data(static_cast<std::size_t>(sz));
        if (!data.empty() && !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()))) {
            return false;
        }
        const auto digest = crypto::sha256(data);
        if (!digest) return false;
        return bytesToHexLower(*digest) == spec.sha256Hex;
    } catch (...) {
        return false;
    }
}

std::string unescapeXmlEntities(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '&') {
            const auto rem = text.substr(i);
            if (rem.starts_with("&amp;")) { out.push_back('&'); i += 4; continue; }
            if (rem.starts_with("&lt;")) { out.push_back('<'); i += 3; continue; }
            if (rem.starts_with("&gt;")) { out.push_back('>'); i += 3; continue; }
            if (rem.starts_with("&quot;")) { out.push_back('"'); i += 5; continue; }
            if (rem.starts_with("&apos;")) { out.push_back('\''); i += 5; continue; }
        }
        out.push_back(text[i]);
    }
    return out;
}

std::string escapeXmlEntities(std::string_view text) {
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

std::optional<Bytes> decodeBase64(std::string_view b64) {
    std::string clean;
    clean.reserve(b64.size());
    for (char c : b64) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        clean.push_back(c);
    }
    if (clean.empty()) return Bytes{};
    DWORD outLen = 0;
    if (!CryptStringToBinaryA(
            clean.data(), static_cast<DWORD>(clean.size()), CRYPT_STRING_BASE64,
            nullptr, &outLen, nullptr, nullptr)) {
        return std::nullopt;
    }
    Bytes out(outLen);
    if (!CryptStringToBinaryA(
            clean.data(), static_cast<DWORD>(clean.size()), CRYPT_STRING_BASE64,
            out.data(), &outLen, nullptr, nullptr)) {
        return std::nullopt;
    }
    out.resize(outLen);
    return out;
}

std::string encodeBase64(std::span<const std::uint8_t> data) {
    if (data.empty()) return {};
    DWORD outLen = 0;
    if (!CryptBinaryToStringA(
            data.data(), static_cast<DWORD>(data.size()),
            CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &outLen) ||
        outLen == 0) {
        return {};
    }
    std::string out(outLen, '\0');
    if (!CryptBinaryToStringA(
            data.data(), static_cast<DWORD>(data.size()),
            CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, out.data(), &outLen)) {
        return {};
    }
    while (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}

struct XmlCursor {
    std::string_view s;
    std::size_t pos = 0;

    void skipWs() noexcept {
        while (pos < s.size()) {
            const char c = s[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos;
            } else if (s.substr(pos).starts_with("<!--")) {
                const auto end = s.find("-->", pos + 4);
                if (end == std::string_view::npos) { pos = s.size(); return; }
                pos = end + 3;
            } else {
                break;
            }
        }
    }

    void skipPrologue() noexcept {
        for (;;) {
            skipWs();
            if (s.substr(pos).starts_with("<?")) {
                const auto end = s.find("?>", pos + 2);
                if (end == std::string_view::npos) return;
                pos = end + 2;
            } else if (s.substr(pos).starts_with("<!")) {
                const auto end = s.find('>', pos + 2);
                if (end == std::string_view::npos) return;
                pos = end + 1;
            } else if (s.substr(pos).starts_with("<!--")) {
                const auto end = s.find("-->", pos + 4);
                if (end == std::string_view::npos) return;
                pos = end + 3;
            } else {
                break;
            }
        }
    }
};

std::optional<std::string_view> readNextTag(
    XmlCursor& cur, std::string& tagName, bool& selfClosing, bool& isClosing) {
    cur.skipWs();
    while (cur.s.substr(cur.pos).starts_with("<!--")) {
        const auto cend = cur.s.find("-->", cur.pos + 4);
        if (cend == std::string_view::npos) return std::nullopt;
        cur.pos = cend + 3;
        cur.skipWs();
    }
    if (cur.pos >= cur.s.size() || cur.s[cur.pos] != '<') return std::nullopt;
    const auto gt = cur.s.find('>', cur.pos + 1);
    if (gt == std::string_view::npos) return std::nullopt;

    std::string_view inside = cur.s.substr(cur.pos + 1, gt - (cur.pos + 1));
    cur.pos = gt + 1;

    isClosing = false;
    selfClosing = false;
    if (!inside.empty() && inside.front() == '/') {
        isClosing = true;
        inside.remove_prefix(1);
    } else if (!inside.empty() && inside.back() == '/') {
        selfClosing = true;
        inside.remove_suffix(1);
    }
    while (!inside.empty() && (inside.back() == ' ' || inside.back() == '\t')) inside.remove_suffix(1);
    const auto sp = inside.find_first_of(" \t\r\n");
    tagName.assign(sp == std::string_view::npos ? inside : inside.substr(0, sp));
    return std::string_view{};
}

std::optional<std::string> readSimpleTextContent(XmlCursor& cur, std::string_view expectedEndTag) {
    const std::size_t start = cur.pos;
    const std::string closeNeedle = "</" + std::string(expectedEndTag) + ">";
    const auto end = cur.s.find(closeNeedle, start);
    if (end == std::string_view::npos) return std::nullopt;
    const auto text = cur.s.substr(start, end - start);
    cur.pos = end + closeNeedle.size();
    return unescapeXmlEntities(text);
}

std::optional<PlistNode> parseXmlPlistNode(XmlCursor& cur, int depth) {
    if (depth > 64) return std::nullopt;
    std::string tag;
    bool selfClosing = false;
    bool isClosing = false;
    if (!readNextTag(cur, tag, selfClosing, isClosing) || isClosing) return std::nullopt;

    if (tag == "true") return PlistNode(true);
    if (tag == "false") return PlistNode(false);
    if (tag == "string" || tag == "date") {
        if (selfClosing) return PlistNode(std::string{});
        auto txt = readSimpleTextContent(cur, tag);
        if (!txt) return std::nullopt;
        return PlistNode(std::move(*txt));
    }
    if (tag == "data") {
        if (selfClosing) return PlistNode(Bytes{});
        auto txt = readSimpleTextContent(cur, "data");
        if (!txt) return std::nullopt;
        auto bytes = decodeBase64(*txt);
        if (!bytes) return std::nullopt;
        return PlistNode(std::move(*bytes));
    }
    if (tag == "integer") {
        if (selfClosing) return std::nullopt;
        auto txt = readSimpleTextContent(cur, "integer");
        if (!txt) return std::nullopt;
        std::string trimmed = *txt;
        while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t' || trimmed.front() == '\r' || trimmed.front() == '\n')) {
            trimmed.erase(trimmed.begin());
        }
        while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t' || trimmed.back() == '\r' || trimmed.back() == '\n')) {
            trimmed.pop_back();
        }
        if (trimmed.empty()) return std::nullopt;
        if (trimmed.front() == '-') {
            std::int64_t v = 0;
            const auto [ptr, ec] = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), v);
            if (ec != std::errc{} || ptr != trimmed.data() + trimmed.size()) return std::nullopt;
            return PlistNode(v);
        }
        std::uint64_t u = 0;
        const auto [ptr, ec] = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), u);
        if (ec != std::errc{} || ptr != trimmed.data() + trimmed.size()) return std::nullopt;
        return PlistNode(u);
    }
    if (tag == "real") {
        if (selfClosing) return std::nullopt;
        auto txt = readSimpleTextContent(cur, "real");
        if (!txt) return std::nullopt;
        char* endPtr = nullptr;
        const double d = std::strtod(txt->c_str(), &endPtr);
        if (endPtr == txt->c_str()) return std::nullopt;
        return PlistNode(d);
    }
    if (tag == "array") {
        PlistNode::Array arr;
        if (selfClosing) return PlistNode(std::move(arr));
        for (;;) {
            cur.skipWs();
            if (cur.s.substr(cur.pos).starts_with("</array>")) {
                cur.pos += 8;
                return PlistNode(std::move(arr));
            }
            auto elem = parseXmlPlistNode(cur, depth + 1);
            if (!elem) return std::nullopt;
            arr.push_back(std::move(*elem));
        }
    }
    if (tag == "dict") {
        PlistNode::Dict dict;
        if (selfClosing) return PlistNode(std::move(dict));
        for (;;) {
            cur.skipWs();
            if (cur.s.substr(cur.pos).starts_with("</dict>")) {
                cur.pos += 7;
                return PlistNode(std::move(dict));
            }
            std::string keyTag;
            bool keySelf = false;
            bool keyClose = false;
            if (!readNextTag(cur, keyTag, keySelf, keyClose) || keyClose || keyTag != "key") {
                return std::nullopt;
            }
            std::string keyName;
            if (!keySelf) {
                auto k = readSimpleTextContent(cur, "key");
                if (!k) return std::nullopt;
                keyName = std::move(*k);
            }
            auto val = parseXmlPlistNode(cur, depth + 1);
            if (!val) return std::nullopt;
            dict.emplace_back(std::move(keyName), std::move(*val));
        }
    }
    return std::nullopt;
}

void writeXmlIndent(std::string& out, int indent) {
    out.append(static_cast<std::size_t>(indent), '\t');
}

void serializePlistNode(std::string& out, const PlistNode& node, int indent) {
    if (const auto* b = node.asBool()) {
        writeXmlIndent(out, indent);
        out += (*b ? "<true/>\n" : "<false/>\n");
    } else if (const auto* s = std::get_if<std::int64_t>(&node.value)) {
        writeXmlIndent(out, indent);
        out += "<integer>" + std::to_string(*s) + "</integer>\n";
    } else if (const auto* u = std::get_if<std::uint64_t>(&node.value)) {
        writeXmlIndent(out, indent);
        out += "<integer>" + std::to_string(*u) + "</integer>\n";
    } else if (const auto* d = std::get_if<double>(&node.value)) {
        writeXmlIndent(out, indent);
        char buf[64]{};
        std::snprintf(buf, sizeof buf, "%.17g", *d);
        out += "<real>";
        out += buf;
        out += "</real>\n";
    } else if (const auto* str = node.asString()) {
        writeXmlIndent(out, indent);
        out += "<string>" + escapeXmlEntities(*str) + "</string>\n";
    } else if (const auto* data = node.asData()) {
        writeXmlIndent(out, indent);
        if (data->empty()) {
            out += "<data/>\n";
        } else {
            out += "<data>" + encodeBase64(*data) + "</data>\n";
        }
    } else if (const auto* arr = node.asArray()) {
        writeXmlIndent(out, indent);
        if (arr->empty()) {
            out += "<array/>\n";
        } else {
            out += "<array>\n";
            for (const auto& item : *arr) serializePlistNode(out, item, indent + 1);
            writeXmlIndent(out, indent);
            out += "</array>\n";
        }
    } else if (const auto* dict = node.asDict()) {
        writeXmlIndent(out, indent);
        if (dict->empty()) {
            out += "<dict/>\n";
        } else {
            out += "<dict>\n";
            for (const auto& [k, v] : *dict) {
                writeXmlIndent(out, indent + 1);
                out += "<key>" + escapeXmlEntities(k) + "</key>\n";
                serializePlistNode(out, v, indent + 1);
            }
            writeXmlIndent(out, indent);
            out += "</dict>\n";
        }
    }
}

std::optional<std::uint64_t> parseNumberNode(const PlistNode* n) noexcept {
    if (!n) return std::nullopt;
    if (auto u = n->asUnsigned()) return u;
    if (const auto* str = n->asString()) {
        std::string_view sv(*str);
        int base = 10;
        if (sv.starts_with("0x") || sv.starts_with("0X")) {
            sv.remove_prefix(2);
            base = 16;
        }
        std::uint64_t v = 0;
        const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), v, base);
        if (ec == std::errc{} && ptr == sv.data() + sv.size()) return v;
    }
    return std::nullopt;
}

std::optional<XpcValue> plistToXpcValue(const PlistNode& node) {
    if (const auto* b = node.asBool()) return XpcValue(*b);
    if (const auto* u = std::get_if<std::uint64_t>(&node.value)) return XpcValue(*u);
    if (const auto* s = std::get_if<std::int64_t>(&node.value)) {
        if (*s >= 0) return XpcValue(static_cast<std::uint64_t>(*s));
        return XpcValue(*s);
    }
    if (const auto* d = std::get_if<double>(&node.value)) return XpcValue(*d);
    if (const auto* str = node.asString()) return XpcValue(*str);
    if (const auto* bytes = node.asData()) return XpcValue(*bytes);
    if (const auto* arr = node.asArray()) {
        XpcValue::Array out;
        out.reserve(arr->size());
        for (const auto& el : *arr) {
            auto c = plistToXpcValue(el);
            if (!c) return std::nullopt;
            out.push_back(std::move(*c));
        }
        return XpcValue(std::move(out));
    }
    if (const auto* dict = node.asDict()) {
        XpcValue::Dict out;
        out.reserve(dict->size());
        for (const auto& [k, v] : *dict) {
            auto c = plistToXpcValue(v);
            if (!c) return std::nullopt;
            out.emplace_back(k, std::move(*c));
        }
        return XpcValue(std::move(out));
    }
    return std::nullopt;
}

std::optional<std::string> makeUpperUuidString() {
    auto id = sync::win::randomId();
    if (!id || id->size() < 32) return std::nullopt;
    std::string raw = *id;
    for (char& ch : raw) {
        if (ch >= 'a' && ch <= 'f') ch = static_cast<char>(ch - 'a' + 'A');
    }
    // Format 8-4-4-4-12 UUIDv4 shape.
    raw[12] = '4';
    raw[16] = '8';
    return raw.substr(0, 8) + "-" + raw.substr(8, 4) + "-" + raw.substr(12, 4) + "-" +
           raw.substr(16, 4) + "-" + raw.substr(20, 12);
}

struct WinHttpHandle {
    HINTERNET h = nullptr;
    WinHttpHandle() = default;
    explicit WinHttpHandle(HINTERNET v) noexcept : h(v) {}
    ~WinHttpHandle() { if (h) WinHttpCloseHandle(h); }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;
    explicit operator bool() const noexcept { return h != nullptr; }
};

std::wstring utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

DdiInstallStatus downloadOneUrlToFile(
    HINTERNET session,
    std::wstring_view url,
    const std::filesystem::path& finalPath,
    const DdiPinnedAsset& spec,
    const DdiProgressCallback& progress,
    int pctStart,
    int pctSpan,
    const std::atomic_bool* cancel) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    if (!WinHttpCrackUrl(url.data(), static_cast<DWORD>(url.size()), 0, &uc)) {
        return DdiInstallStatus::downloadFailed;
    }

    WinHttpHandle conn(WinHttpConnect(session, host, uc.nPort, 0));
    if (!conn) return DdiInstallStatus::downloadFailed;

    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle req(WinHttpOpenRequest(
        conn.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!req) return DdiInstallStatus::downloadFailed;

    WinHttpSetTimeouts(req.h, 15000, 15000, 30000, 60000);
    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(req.h, nullptr)) {
        return DdiInstallStatus::downloadFailed;
    }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(
            req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX) ||
        status != 200) {
        return DdiInstallStatus::downloadFailed;
    }

    const auto tmpPath = std::filesystem::path(finalPath.wstring() + L".tmp");
    std::error_code ec;
    std::filesystem::remove(tmpPath, ec);

    {
        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out) return DdiInstallStatus::downloadFailed;

        std::array<std::uint8_t, 65536> buf{};
        std::uint64_t totalRead = 0;
        for (;;) {
            if (cancel && cancel->load(std::memory_order_acquire)) {
                out.close();
                std::filesystem::remove(tmpPath, ec);
                return DdiInstallStatus::cancelled;
            }
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req.h, &avail)) {
                out.close();
                std::filesystem::remove(tmpPath, ec);
                return DdiInstallStatus::downloadFailed;
            }
            if (avail == 0) break;
            while (avail > 0) {
                const DWORD toRead = (std::min)(avail, static_cast<DWORD>(buf.size()));
                DWORD got = 0;
                if (!WinHttpReadData(req.h, buf.data(), toRead, &got)) {
                    out.close();
                    std::filesystem::remove(tmpPath, ec);
                    return DdiInstallStatus::downloadFailed;
                }
                if (got == 0) break;
                totalRead += got;
                if (totalRead > spec.byteSize) {
                    out.close();
                    std::filesystem::remove(tmpPath, ec);
                    return DdiInstallStatus::hashMismatch;
                }
                out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(got));
                if (!out) {
                    out.close();
                    std::filesystem::remove(tmpPath, ec);
                    return DdiInstallStatus::downloadFailed;
                }
                avail -= got;
                if (spec.byteSize > 0) {
                    const int p = pctStart + static_cast<int>((totalRead * pctSpan) / spec.byteSize);
                    notifyProgress(progress, "ddi_downloading", p);
                }
            }
        }
        out.flush();
        if (totalRead != spec.byteSize) {
            out.close();
            std::filesystem::remove(tmpPath, ec);
            return DdiInstallStatus::hashMismatch;
        }
    }

    if (!verifyPinnedAssetFile(tmpPath, spec)) {
        std::filesystem::remove(tmpPath, ec);
        return DdiInstallStatus::hashMismatch;
    }

    if (!MoveFileExW(tmpPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(tmpPath, ec);
        return DdiInstallStatus::downloadFailed;
    }
    return DdiInstallStatus::ok;
}

DdiInstallStatus requestAppleTssTicket(
    std::string_view xmlBody,
    Bytes& outTicket,
    int timeoutMs,
    const std::atomic_bool* cancel) {
    if (cancel && cancel->load(std::memory_order_acquire)) return DdiInstallStatus::cancelled;

    WinHttpHandle session(WinHttpOpen(
        L"InetURL/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) return DdiInstallStatus::tssNetworkFailed;

    WinHttpHandle conn(WinHttpConnect(session.h, L"gs.apple.com", INTERNET_DEFAULT_HTTP_PORT, 0));
    if (!conn) return DdiInstallStatus::tssNetworkFailed;

    WinHttpHandle req(WinHttpOpenRequest(
        conn.h, L"POST", L"/TSS/controller?action=2", nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0));
    if (!req) return DdiInstallStatus::tssNetworkFailed;

    WinHttpSetTimeouts(req.h, 15000, 15000, timeoutMs, timeoutMs);
    static constexpr wchar_t kHeaders[] =
        L"Cache-Control: no-cache\r\n"
        L"Content-Type: text/xml; charset=\"utf-8\"\r\n";

    if (!WinHttpSendRequest(
            req.h, kHeaders, static_cast<DWORD>(wcslen(kHeaders)),
            const_cast<char*>(xmlBody.data()), static_cast<DWORD>(xmlBody.size()),
            static_cast<DWORD>(xmlBody.size()), 0) ||
        !WinHttpReceiveResponse(req.h, nullptr)) {
        return DdiInstallStatus::tssNetworkFailed;
    }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(
            req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX) ||
        status != 200) {
        return DdiInstallStatus::tssRejected;
    }

    std::string resp;
    std::array<char, 16384> buf{};
    for (;;) {
        if (cancel && cancel->load(std::memory_order_acquire)) return DdiInstallStatus::cancelled;
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req.h, &avail)) return DdiInstallStatus::tssNetworkFailed;
        if (avail == 0) break;
        while (avail > 0) {
            const DWORD toRead = (std::min)(avail, static_cast<DWORD>(buf.size()));
            DWORD got = 0;
            if (!WinHttpReadData(req.h, buf.data(), toRead, &got)) return DdiInstallStatus::tssNetworkFailed;
            if (got == 0) break;
            if (resp.size() + got > 4u * 1024u * 1024u) return DdiInstallStatus::tssRejected;
            resp.append(buf.data(), got);
            avail -= got;
        }
    }

    auto ticket = parseTssTicketResponse(resp);
    if (!ticket) return DdiInstallStatus::tssRejected;
    outTicket = std::move(*ticket);
    return DdiInstallStatus::ok;
}

std::optional<std::optional<XpcValue>> invokeCryptexdRoutine(
    UserspaceTcpStack& stack,
    std::uint16_t port,
    std::string_view routine,
    XpcValue::Dict argv,
    int timeoutMs = 15000) {
    auto stream = stack.connect(port, 6000);
    if (!stream) return std::nullopt;
    RemoteXpcSession xpc(*stream);
    if (!xpc.init(8000)) {
        stream->close();
        return std::nullopt;
    }

    XpcValue::Dict req;
    req.emplace_back("routine", std::string(routine));
    req.emplace_back("argv", XpcValue(std::move(argv)));
    if (!xpc.sendObject(XpcValue(std::move(req)), true, timeoutMs)) {
        stream->close();
        return std::nullopt;
    }

    const auto reply = xpc.recvReply(timeoutMs);
    stream->close();
    if (!reply) return std::nullopt;
    if (reply->find("cferr")) return std::nullopt;
    if (const auto* err = reply->find("error")) {
        if (const auto code = err->asSigned(); code && *code != 0) return std::nullopt;
    }
    if (const auto* outArgv = reply->find("argv")) {
        return std::optional<XpcValue>(*outArgv);
    }
    return std::optional<XpcValue>{std::nullopt};
}

} // namespace

std::optional<std::int64_t> PlistNode::asSigned() const noexcept {
    if (const auto* v = std::get_if<std::int64_t>(&value)) return *v;
    if (const auto* u = std::get_if<std::uint64_t>(&value)) {
        if (*u <= static_cast<std::uint64_t>(INT64_MAX)) return static_cast<std::int64_t>(*u);
    }
    return std::nullopt;
}

std::optional<std::uint64_t> PlistNode::asUnsigned() const noexcept {
    if (const auto* u = std::get_if<std::uint64_t>(&value)) return *u;
    if (const auto* s = std::get_if<std::int64_t>(&value)) {
        if (*s >= 0) return static_cast<std::uint64_t>(*s);
    }
    return std::nullopt;
}

const PlistNode* PlistNode::find(std::string_view key) const noexcept {
    const auto* d = asDict();
    if (!d) return nullptr;
    for (const auto& [k, v] : *d) {
        if (k == key) return &v;
    }
    return nullptr;
}

std::span<const DdiPinnedAsset> pinnedCryptexDdiAssets() noexcept {
    return kPinnedAssets;
}

std::span<const wchar_t* const> pinnedCryptexDdiMirrorBases() noexcept {
    return kMirrorBases;
}

std::filesystem::path defaultCryptexDdiCacheDir() {
    wchar_t* appData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &appData)) && appData) {
        const std::filesystem::path base(appData);
        CoTaskMemFree(appData);
        return base / L"Daste" / L"iPhoneDdi" / L"cryptex-dcec5398";
    }
    return {};
}

bool isCryptexDdiCacheValid(const std::filesystem::path& dir) noexcept {
    try {
        if (dir.empty()) return false;
        for (const auto& spec : kPinnedAssets) {
            if (!verifyPinnedAssetFile(dir / utf8ToWide(spec.fileName), spec)) return false;
        }
        return true;
    } catch (...) {
        return false;
    }
}

std::optional<PlistNode> parseXmlPlistDoc(std::string_view xml) {
    try {
        XmlCursor cur{xml, 0};
        cur.skipPrologue();
        std::string rootTag;
        bool rootSelf = false;
        bool rootClose = false;
        if (readNextTag(cur, rootTag, rootSelf, rootClose) && !rootClose && rootTag == "plist") {
            if (rootSelf) return std::nullopt;
            return parseXmlPlistNode(cur, 0);
        }
        XmlCursor fallback{xml, 0};
        fallback.skipPrologue();
        return parseXmlPlistNode(fallback, 0);
    } catch (...) {
        return std::nullopt;
    }
}

std::string serializeXmlPlistDoc(const PlistNode& root) {
    std::string out =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
        "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n";
    serializePlistNode(out, root, 0);
    out += "</plist>\n";
    return out;
}

const PlistNode* selectCryptexBuildIdentity(const PlistNode& manifest) noexcept {
    const auto* biVal = manifest.find("BuildIdentities");
    const auto* identities = biVal ? biVal->asArray() : nullptr;
    if (!identities) return nullptr;
    for (const auto& identity : *identities) {
        const auto* info = identity.find("Info");
        const auto* varVal = info ? info->find("Variant") : nullptr;
        const auto* var = varVal ? varVal->asString() : nullptr;
        if (var && std::string_view(*var).ends_with("Developer Disk Image Cryptex")) {
            return &identity;
        }
    }
    return nullptr;
}

std::optional<Bytes> unwrapCryptexNonce(std::span<const std::uint8_t> blob) {
    if (blob.size() < 6) return std::nullopt;
    const std::size_t n = blob.size();
    const std::uint32_t len =
        static_cast<std::uint32_t>(blob[n - 4]) |
        (static_cast<std::uint32_t>(blob[n - 3]) << 8) |
        (static_cast<std::uint32_t>(blob[n - 2]) << 16) |
        (static_cast<std::uint32_t>(blob[n - 1]) << 24);
    if (2ULL + len > n) return std::nullopt;
    return Bytes(blob.begin() + 2, blob.begin() + 2 + len);
}

std::optional<Bytes> buildCryptex1Udid(const XpcValue& chipInstance) {
    const auto* chipVal = chipInstance.find("img4_chip_chip");
    const auto* ecidVal = chipInstance.find("img4_chip_ecid");
    const auto chip = chipVal ? chipVal->asUnsigned() : std::nullopt;
    const auto ecid = ecidVal ? ecidVal->asUnsigned() : std::nullopt;
    if (!chip || !ecid) return std::nullopt;
    Bytes udid(16);
    for (int i = 7; i >= 0; --i) {
        udid[static_cast<std::size_t>(7 - i)] = static_cast<std::uint8_t>((*chip >> (i * 8)) & 0xFFu);
        udid[static_cast<std::size_t>(15 - i)] = static_cast<std::uint8_t>((*ecid >> (i * 8)) & 0xFFu);
    }
    return udid;
}

std::optional<std::string> buildCryptex1TssRequestXml(
    const PlistNode& buildIdentity,
    const XpcValue& chipInstance,
    std::span<const std::uint8_t> nonce,
    std::string_view overrideUuid) {
    const auto chipId = parseNumberNode(buildIdentity.find("Cryptex1,ChipID"));
    const auto prodClass = parseNumberNode(buildIdentity.find("Cryptex1,ProductClass"));
    if (!chipId || !prodClass) return std::nullopt;

    const auto udid = buildCryptex1Udid(chipInstance);
    if (!udid) return std::nullopt;

    const auto* cproVal = chipInstance.find("img4_chip_cpro");
    std::optional<bool> cpro;
    if (cproVal) {
        if (const auto* b = cproVal->asBool()) cpro = *b;
        else if (const auto u = cproVal->asUnsigned()) cpro = (*u != 0);
    }
    if (!cpro) return std::nullopt;

    std::string reqUuid;
    if (!overrideUuid.empty()) {
        reqUuid = std::string(overrideUuid);
    } else {
        auto u = makeUpperUuidString();
        if (!u) return std::nullopt;
        reqUuid = std::move(*u);
    }

    PlistNode::Dict req;
    req.emplace_back("@HostPlatformInfo", PlistNode("mac"));
    req.emplace_back("@VersionInfo", PlistNode(kTssClientVersion));
    req.emplace_back("@UUID", PlistNode(std::move(reqUuid)));
    req.emplace_back("@Cryptex1,Ticket", PlistNode(true));
    req.emplace_back("Cryptex1,ChipID", PlistNode(*chipId));
    req.emplace_back("Cryptex1,ProductClass", PlistNode(*prodClass));

    for (const char* k : {
             "Cryptex1,Type",
             "Cryptex1,SubType",
             "Cryptex1,UseProductClass",
             "Cryptex1,NonceDomain",
             "Cryptex1,Version",
             "Cryptex1,PreauthorizationVersion"}) {
        const auto* v = buildIdentity.find(k);
        if (!v) return std::nullopt;
        req.emplace_back(k, *v);
    }

    req.emplace_back("Cryptex1,Nonce", PlistNode(Bytes(nonce.begin(), nonce.end())));
    req.emplace_back("Cryptex1,ProductionMode", PlistNode(*cpro));
    req.emplace_back("Cryptex1,UDID", PlistNode(*udid));
    req.emplace_back("Cryptex1,UniqueTagList", PlistNode(Bytes{}));

    const auto* manifestVal = buildIdentity.find("Manifest");
    const auto* manifest = manifestVal ? manifestVal->asDict() : nullptr;
    if (!manifest) return std::nullopt;

    for (const auto& [k, entry] : *manifest) {
        if (!std::string_view(k).starts_with("Cryptex1,")) continue;
        const auto* info = entry.find("Info");
        const auto* persVal = info ? info->find("Personalize") : nullptr;
        const auto* pers = persVal ? persVal->asBool() : nullptr;
        if (!pers || !*pers) continue;
        const auto* digest = entry.find("Digest");
        if (!digest) return std::nullopt;
        PlistNode::Dict mEntry;
        mEntry.emplace_back("Digest", *digest);
        req.emplace_back(k, PlistNode(std::move(mEntry)));
    }

    return serializeXmlPlistDoc(PlistNode(std::move(req)));
}

std::optional<Bytes> parseTssTicketResponse(std::string_view body) {
    std::string_view check = body;
    if (check.starts_with("STATUS=0&")) check.remove_prefix(9);
    if (check.starts_with("MESSAGE=")) check.remove_prefix(8);
    if (!check.starts_with("SUCCESS")) return std::nullopt;

    const auto marker = body.find("REQUEST_STRING=");
    if (marker == std::string_view::npos) return std::nullopt;
    const auto plist = parseXmlPlistDoc(body.substr(marker + 15));
    if (!plist) return std::nullopt;

    if (const auto* t = plist->find("Cryptex1,Ticket")) {
        if (const auto* d = t->asData()) return *d;
    }
    if (const auto* t = plist->find("ApImg4Ticket")) {
        if (const auto* d = t->asData()) return *d;
    }
    return std::nullopt;
}

DdiInstallStatus ensureCryptexDdiCached(
    const std::filesystem::path& dir,
    bool allowDownload,
    const DdiProgressCallback& progress,
    const std::atomic_bool* cancel) {
    if (cancel && cancel->load(std::memory_order_acquire)) return DdiInstallStatus::cancelled;
    if (dir.empty()) return DdiInstallStatus::downloadFailed;
    if (isCryptexDdiCacheValid(dir)) {
        notifyProgress(progress, "ddi_cache_hit", 40);
        return DdiInstallStatus::ok;
    }
    if (!allowDownload) return DdiInstallStatus::downloadRequired;

    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return DdiInstallStatus::downloadFailed;

    HINTERNET rawSession = WinHttpOpen(
        L"Daste/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!rawSession) {
        rawSession = WinHttpOpen(
            L"Daste/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    WinHttpHandle session(rawSession);
    if (!session) return DdiInstallStatus::downloadFailed;

    const std::size_t totalCount = kPinnedAssets.size();
    for (std::size_t i = 0; i < totalCount; ++i) {
        if (cancel && cancel->load(std::memory_order_acquire)) return DdiInstallStatus::cancelled;
        const auto& spec = kPinnedAssets[i];
        const auto dest = dir / utf8ToWide(spec.fileName);
        if (verifyPinnedAssetFile(dest, spec)) continue;

        DdiInstallStatus fileSt = DdiInstallStatus::downloadFailed;
        const int pctStart = static_cast<int>((i * 40) / totalCount);
        const int pctSpan = static_cast<int>(40 / totalCount);
        for (const wchar_t* base : kMirrorBases) {
            const std::wstring url = std::wstring(base) + utf8ToWide(spec.fileName);
            fileSt = downloadOneUrlToFile(session.h, url, dest, spec, progress, pctStart, pctSpan, cancel);
            if (fileSt == DdiInstallStatus::ok || fileSt == DdiInstallStatus::cancelled) break;
        }
        if (fileSt != DdiInstallStatus::ok) return fileSt;
    }

    if (!isCryptexDdiCacheValid(dir)) return DdiInstallStatus::hashMismatch;
    notifyProgress(progress, "ddi_downloaded", 45);
    return DdiInstallStatus::ok;
}

DdiInstallStatus installCryptexDdiOverRsd(
    UserspaceTcpStack& stack,
    const RsdHandshakeResult& rsd,
    const std::filesystem::path& ddiDir,
    const DdiProgressCallback& progress,
    const std::atomic_bool* cancel) {
    if (cancel && cancel->load(std::memory_order_acquire)) return DdiInstallStatus::cancelled;
    const auto it = rsd.services.find(std::string(kCryptexdRsdName));
    if (it == rsd.services.end()) return DdiInstallStatus::cryptexdUnavailable;
    const std::uint16_t cryptexdPort = it->second.port;

    if (!isCryptexDdiCacheValid(ddiDir)) return DdiInstallStatus::badManifest;

    // 1. Parse BuildManifest and read verified DDI payloads from local cache.
    notifyProgress(progress, "ddi_loading_assets", 50);
    const auto manifestBytes = readExactFileChecked(ddiDir / L"BuildManifest.plist", 4ULL * 1024ULL * 1024ULL);
    if (!manifestBytes) return DdiInstallStatus::badManifest;
    const auto manifest = parseXmlPlistDoc(
        std::string_view(reinterpret_cast<const char*>(manifestBytes->data()), manifestBytes->size()));
    if (!manifest) return DdiInstallStatus::badManifest;
    const auto* identity = selectCryptexBuildIdentity(*manifest);
    if (!identity) return DdiInstallStatus::badManifest;

    const auto readPayload = [&](const char* key) -> std::optional<Bytes> {
        const auto* m = identity->find("Manifest");
        const auto* entry = m ? m->find(key) : nullptr;
        const auto* info = entry ? entry->find("Info") : nullptr;
        const auto* pathVal = info ? info->find("Path") : nullptr;
        const auto* rel = pathVal ? pathVal->asString() : nullptr;
        if (!rel || rel->empty() || rel->find("..") != std::string::npos ||
            rel->find('/') != std::string::npos || rel->find('\\') != std::string::npos) {
            return std::nullopt;
        }
        return readExactFileChecked(ddiDir / utf8ToWide(*rel));
    };

    const auto image = readPayload("Cryptex1,GenericDmg");
    const auto trustcache = readPayload("Cryptex1,GenericTrustCache");
    const auto info = readPayload("Cryptex1,CryptexInfoPlist");
    const auto volumehash = readPayload("Cryptex1,GenericVolume");
    if (!image || !trustcache || !info || !volumehash) return DdiInstallStatus::badManifest;

    const auto nonceDomain = identity->find("Cryptex1,NonceDomain")
                                 ? identity->find("Cryptex1,NonceDomain")->asUnsigned()
                                 : std::nullopt;
    if (!nonceDomain) return DdiInstallStatus::badManifest;

    // 2. Read personalization identifiers & nonce (one connection per routine).
    notifyProgress(progress, "ddi_reading_device_ids", 60);
    const auto idsOpt = invokeCryptexdRoutine(stack, cryptexdPort, "read-personalization-id", {});
    if (!idsOpt || !idsOpt->has_value()) return DdiInstallStatus::cryptexdUnavailable;
    if (cancel && cancel->load(std::memory_order_acquire)) return DdiInstallStatus::cancelled;

    XpcValue::Dict nonceArgv;
    nonceArgv.emplace_back("nonce-domain-handle", *nonceDomain);
    const auto nonceRespOpt = invokeCryptexdRoutine(stack, cryptexdPort, "get-nonce", std::move(nonceArgv));
    if (!nonceRespOpt || !nonceRespOpt->has_value()) return DdiInstallStatus::cryptexdUnavailable;
    const auto* nonceData = (*nonceRespOpt)->find("nonce");
    const auto* rawNonce = nonceData ? nonceData->asData() : nullptr;
    const auto nonce = rawNonce ? unwrapCryptexNonce(*rawNonce) : std::nullopt;
    if (!nonce) return DdiInstallStatus::installFailed;

    // 3. Request Apple TSS signature.
    notifyProgress(progress, "ddi_signing_tss", 70);
    const auto tssXml = buildCryptex1TssRequestXml(*identity, **idsOpt, *nonce);
    if (!tssXml) return DdiInstallStatus::badManifest;
    Bytes im4m;
    const auto tssStatus = requestAppleTssTicket(*tssXml, im4m, 45000, cancel);
    if (tssStatus != DdiInstallStatus::ok) return tssStatus;

    // 4. Build cryptex1-properties & invoke cryptexd install with 5 XPC file transfers.
    const auto* useProdClass = identity->find("Cryptex1,UseProductClass");
    const auto subType = identity->find("Cryptex1,SubType") ? identity->find("Cryptex1,SubType")->asUnsigned() : std::nullopt;
    const auto* ver = identity->find("Cryptex1,Version");
    const auto* preauth = identity->find("Cryptex1,PreauthorizationVersion");
    if (!useProdClass || !subType || !ver || !preauth) return DdiInstallStatus::badManifest;

    auto xpcUseProd = plistToXpcValue(*useProdClass);
    auto xpcVer = plistToXpcValue(*ver);
    auto xpcPreauth = plistToXpcValue(*preauth);
    if (!xpcUseProd || !xpcVer || !xpcPreauth) return DdiInstallStatus::badManifest;

    XpcValue::Dict cryptexProps;
    cryptexProps.emplace_back("Cryptex1,UseProductClass", std::move(*xpcUseProd));
    cryptexProps.emplace_back("MountedCryptex", false);
    cryptexProps.emplace_back("Cryptex1,SubType", *subType);
    cryptexProps.emplace_back("Cryptex1,NonceDomain", *nonceDomain);
    cryptexProps.emplace_back("Cryptex1,Version", std::move(*xpcVer));
    cryptexProps.emplace_back("Cryptex1,PreauthVersion", std::move(*xpcPreauth));

    XpcValue::Dict installArgv;
    installArgv.emplace_back("auth", std::uint64_t{0});
    installArgv.emplace_back("client-version", kCryptexClientVersion);
    installArgv.emplace_back("cryptex1-properties", XpcValue(std::move(cryptexProps)));

    struct TransferPart {
        const char* key;
        const Bytes* data;
    };
    const std::array<TransferPart, 5> parts{{
        {"image", &*image},
        {"trustcache", &*trustcache},
        {"im4m", &im4m},
        {"info", &*info},
        {"volumehash", &*volumehash},
    }};

    for (std::size_t idx = 0; idx < parts.size(); ++idx) {
        XpcValue::Dict szDict;
        szDict.emplace_back("s", static_cast<std::uint64_t>(parts[idx].data->size()));
        installArgv.emplace_back(
            parts[idx].key,
            XpcValue::FileTransfer{
                static_cast<std::uint64_t>(idx + 1),
                std::make_shared<XpcValue>(std::move(szDict))});
    }
    installArgv.emplace_back("image-type-index", kDdiImageTypeIndex);
    installArgv.emplace_back("nonce-persistence", kDdiNoncePersistence);
    installArgv.emplace_back("persistence", kDdiPersistence);

    notifyProgress(progress, "ddi_uploading_image", 80);
    auto installStream = stack.connect(cryptexdPort, 8000);
    if (!installStream) return DdiInstallStatus::cryptexdUnavailable;
    RemoteXpcSession xpc(*installStream);
    if (!xpc.init(8000)) {
        installStream->close();
        return DdiInstallStatus::installFailed;
    }

    XpcValue::Dict req;
    req.emplace_back("routine", std::string("install"));
    req.emplace_back("argv", XpcValue(std::move(installArgv)));
    if (!xpc.sendObject(XpcValue(std::move(req)), true, 15000)) {
        installStream->close();
        return DdiInstallStatus::installFailed;
    }

    for (std::size_t idx = 0; idx < parts.size(); ++idx) {
        if (cancel && cancel->load(std::memory_order_acquire)) {
            installStream->close();
            return DdiInstallStatus::cancelled;
        }
        if (!xpc.sendFileTransfer(static_cast<std::uint64_t>(idx + 1), *parts[idx].data, 240000)) {
            installStream->close();
            return DdiInstallStatus::installFailed;
        }
    }

    notifyProgress(progress, "ddi_mounting", 92);
    const auto installReply = xpc.recvReply(240000);
    installStream->close();
    if (!installReply || installReply->find("cferr")) return DdiInstallStatus::installFailed;
    if (const auto* err = installReply->find("error")) {
        if (const auto code = err->asSigned(); code && *code != 0) return DdiInstallStatus::installFailed;
    }

    // 5. Confirm com.apple.MobileAsset.DDI is now present.
    const auto copyRespOpt = invokeCryptexdRoutine(stack, cryptexdPort, "copy-installed", {});
    if (!copyRespOpt || !copyRespOpt->has_value()) return DdiInstallStatus::installFailed;
    const auto* arrVal = (*copyRespOpt)->find("remote-cryptex-array");
    const auto* arr = arrVal ? arrVal->asArray() : nullptr;
    if (!arr) return DdiInstallStatus::installFailed;
    for (const auto& entry : *arr) {
        const auto* idVal = entry.find("remote-cryptex-identifier");
        const auto* idStr = idVal ? idVal->asString() : nullptr;
        if (idStr && *idStr == kDdiIdentifier) {
            notifyProgress(progress, "ddi_ready", 100);
            return DdiInstallStatus::ok;
        }
    }
    return DdiInstallStatus::installFailed;
}

} // namespace dk::sync::apple
