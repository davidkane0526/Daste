#include <windows.h>
#include <shlobj.h>
#include "AppleRemotePairing.h"
#include "../Sync/WindowsIdentity.h"
#include <algorithm>
#include <cstring>

namespace dk::sync::apple {
namespace {

constexpr std::string_view kRpMagic = "RPPairing";
constexpr int kWireProtocolVersion = 19;

std::span<const std::uint8_t> asBytes(std::string_view s) noexcept {
    return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()};
}

std::string randomUuidString() {
    std::array<std::uint8_t, 16> b{};
    if (!crypto::randomBytes(b)) return {};
    b[6] = static_cast<std::uint8_t>((b[6] & 0x0f) | 0x40);
    b[8] = static_cast<std::uint8_t>((b[8] & 0x3f) | 0x80);
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(36);
    for (std::size_t i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out.push_back('-');
        out.push_back(hex[b[i] >> 4]);
        out.push_back(hex[b[i] & 0xf]);
    }
    return out;
}

template <std::size_t N>
bool decodeFixedB64(const JsonValue* val, std::array<std::uint8_t, N>& out) {
    if (!val) return false;
    const auto* s = val->asString();
    if (!s) return false;
    auto dec = crypto::base64Decode(*s);
    if (!dec || dec->size() != N) return false;
    std::copy_n(dec->begin(), N, out.begin());
    crypto::secureZero(*dec);
    return true;
}

XpcValue jsonToXpc(const JsonValue& v) {
    struct Visitor {
        XpcValue operator()(JsonNull) const { return XpcValue(XpcNull{}); }
        XpcValue operator()(bool b) const { return XpcValue(b); }
        XpcValue operator()(std::int64_t i) const { return XpcValue(i); }
        XpcValue operator()(double d) const { return XpcValue(d); }
        XpcValue operator()(const std::string& s) const { return XpcValue(s); }
        XpcValue operator()(const JsonValue::Array& arr) const {
            XpcValue::Array out;
            out.reserve(arr.size());
            for (const auto& item : arr) out.push_back(jsonToXpc(item));
            return XpcValue(std::move(out));
        }
        XpcValue operator()(const JsonValue::Object& obj) const {
            XpcValue::Dict out;
            out.reserve(obj.size());
            for (const auto& [k, val] : obj) out.emplace_back(k, jsonToXpc(val));
            return XpcValue(std::move(out));
        }
    };
    return std::visit(Visitor{}, v.value);
}

JsonValue xpcToJson(const XpcValue& v) {
    struct Visitor {
        JsonValue operator()(XpcNull) const { return JsonValue(JsonNull{}); }
        JsonValue operator()(bool b) const { return JsonValue(b); }
        JsonValue operator()(std::int64_t i) const { return JsonValue(i); }
        JsonValue operator()(std::uint64_t u) const { return JsonValue(static_cast<std::int64_t>(u)); }
        JsonValue operator()(double d) const { return JsonValue(d); }
        JsonValue operator()(XpcDate d) const { return JsonValue(static_cast<std::int64_t>(d.nanosSinceEpoch)); }
        JsonValue operator()(const std::string& s) const { return JsonValue(s); }
        JsonValue operator()(const Bytes& b) const { return JsonValue(crypto::base64Encode(b)); }
        JsonValue operator()(const XpcUuid&) const { return JsonValue(JsonNull{}); }
        JsonValue operator()(const XpcValue::Array& arr) const {
            JsonValue::Array out;
            out.reserve(arr.size());
            for (const auto& item : arr) out.push_back(xpcToJson(item));
            return JsonValue(std::move(out));
        }
        JsonValue operator()(const XpcValue::Dict& dict) const {
            JsonValue::Object out;
            out.reserve(dict.size());
            for (const auto& [k, val] : dict) out.emplace_back(k, xpcToJson(val));
            return JsonValue(std::move(out));
        }
        JsonValue operator()(const XpcValue::FileTransfer&) const { return JsonValue(JsonNull{}); }
    };
    return std::visit(Visitor{}, v.value);
}

JsonValue buildHandshakeJson(bool attemptPairVerify) {
    JsonValue::Object hostOpts;
    hostOpts.emplace_back("attemptPairVerify", attemptPairVerify);
    JsonValue::Object hs0;
    hs0.emplace_back("hostOptions", std::move(hostOpts));
    hs0.emplace_back("wireProtocolVersion", kWireProtocolVersion);
    JsonValue::Object hs;
    hs.emplace_back("_0", std::move(hs0));
    JsonValue::Object req0;
    req0.emplace_back("handshake", std::move(hs));
    JsonValue::Object req;
    req.emplace_back("_0", std::move(req0));
    JsonValue::Object root;
    root.emplace_back("request", std::move(req));
    return JsonValue(std::move(root));
}

JsonValue buildPairVerifyFailedJson() {
    JsonValue::Object pvf;
    JsonValue::Object ev0;
    ev0.emplace_back("pairVerifyFailed", std::move(pvf));
    JsonValue::Object ev;
    ev.emplace_back("_0", std::move(ev0));
    JsonValue::Object root;
    root.emplace_back("event", std::move(ev));
    return JsonValue(std::move(root));
}

std::optional<Bytes> receivePairingDataWithConsent(
    IRpPairingTransport& transport, int timeoutMs, bool& rejected) {
    rejected = false;
    while (true) {
        bool awaiting = false;
        auto data = transport.recvPairingData(timeoutMs, rejected, awaiting);
        if (rejected) return std::nullopt;
        if (awaiting) continue;
        return data;
    }
}

} // namespace

IPhonePairingRecord::~IPhonePairingRecord() {
    crypto::secureZero(hostPrivateKey);
    crypto::secureZero(hostPublicKey);
    crypto::secureZero(devicePublicKey);
    crypto::secureZero(altIrk);
}

std::filesystem::path defaultPairingRecordPath() {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) return {};
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> holder(path, CoTaskMemFree);
    return std::filesystem::path(path) / L"Daste" / L"iPhonePairing.dpapi";
}

PairingLoadStatus loadPairingRecord(
    const std::filesystem::path& path, IPhonePairingRecord& outRecord) noexcept {
    try {
        if (path.empty()) return PairingLoadStatus::invalid;
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            return GetLastError() == ERROR_FILE_NOT_FOUND ? PairingLoadStatus::notFound
                                                          : PairingLoadStatus::invalid;
        }
        std::array<std::uint8_t, 32768> buf{};
        DWORD read = 0;
        const bool ok = ReadFile(file, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr) != FALSE;
        CloseHandle(file);
        if (!ok || !read || read == buf.size()) return PairingLoadStatus::invalid;

        auto clear = sync::win::protect(std::span(buf).first(read), false);
        if (!clear) return PairingLoadStatus::invalid;
        struct Wipe {
            Bytes& d;
            ~Wipe() { crypto::secureZero(d); }
        } wipe{*clear};

        const std::string_view text(reinterpret_cast<const char*>(clear->data()), clear->size());
        if (text.find("<plist") != text.npos || text.find("<key>alt_irk</key>") != text.npos) {
            return PairingLoadStatus::legacyMissingDeviceKey;
        }

        auto parsed = JsonValue::parse(text);
        if (!parsed) return PairingLoadStatus::invalid;
        const auto ver = parsed->find("version") ? parsed->find("version")->asInt() : std::nullopt;
        if (!ver || *ver != 2) return PairingLoadStatus::invalid;

        const auto* hostId = parsed->find("hostIdentifier") ? parsed->find("hostIdentifier")->asString() : nullptr;
        const auto* devId = parsed->find("deviceIdentifier") ? parsed->find("deviceIdentifier")->asString() : nullptr;
        if (!hostId || hostId->empty() || !devId || devId->empty()) return PairingLoadStatus::invalid;

        IPhonePairingRecord rec;
        rec.version = 2;
        rec.hostIdentifier = *hostId;
        rec.deviceIdentifier = *devId;
        if (!decodeFixedB64(parsed->find("hostPrivateKey"), rec.hostPrivateKey) ||
            !decodeFixedB64(parsed->find("hostPublicKey"), rec.hostPublicKey) ||
            !decodeFixedB64(parsed->find("devicePublicKey"), rec.devicePublicKey) ||
            !decodeFixedB64(parsed->find("altIrk"), rec.altIrk)) {
            return PairingLoadStatus::invalid;
        }
        if (const auto* s = parsed->find("deviceUdid") ? parsed->find("deviceUdid")->asString() : nullptr) {
            rec.deviceUdid = *s;
        }
        if (const auto* s = parsed->find("deviceName") ? parsed->find("deviceName")->asString() : nullptr) {
            rec.deviceName = *s;
        }
        if (const auto* s = parsed->find("deviceModel") ? parsed->find("deviceModel")->asString() : nullptr) {
            rec.deviceModel = *s;
        }
        if (const auto* s = parsed->find("lastEndpoint") ? parsed->find("lastEndpoint")->asString() : nullptr) {
            rec.lastEndpoint = *s;
        }

        outRecord = std::move(rec);
        return PairingLoadStatus::ok;
    } catch (...) {
        return PairingLoadStatus::invalid;
    }
}

bool loadLegacyDiscoveryKeyFromPlist(
    const std::filesystem::path& path, std::array<std::uint8_t, 16>& outAltIrk) noexcept {
    try {
        if (path.empty()) return false;
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        std::array<std::uint8_t, 16384> buf{};
        DWORD read = 0;
        const bool ok = ReadFile(file, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr) != FALSE;
        CloseHandle(file);
        if (!ok || !read || read == buf.size()) return false;
        auto clear = sync::win::protect(std::span(buf).first(read), false);
        if (!clear) return false;
        struct Wipe {
            Bytes& d;
            ~Wipe() { crypto::secureZero(d); }
        } wipe{*clear};

        const std::string_view xml(reinterpret_cast<const char*>(clear->data()), clear->size());
        constexpr std::string_view field = "<key>alt_irk</key>";
        const auto offset = xml.find(field);
        if (offset == xml.npos || xml.find(field, offset + field.size()) != xml.npos) return false;
        auto tail = xml.substr(offset + field.size());
        const auto start = tail.find_first_not_of(" \t\r\n");
        if (start == tail.npos || !tail.substr(start).starts_with("<data>")) return false;
        tail.remove_prefix(start + 6);
        const auto end = tail.find("</data>");
        if (end == tail.npos || end > 128) return false;
        auto dec = crypto::base64Decode(tail.substr(0, end));
        if (!dec || dec->size() != outAltIrk.size()) return false;
        std::copy_n(dec->begin(), outAltIrk.size(), outAltIrk.begin());
        return true;
    } catch (...) {
        return false;
    }
}

bool savePairingRecord(
    const std::filesystem::path& path, const IPhonePairingRecord& record) noexcept {
    try {
        if (path.empty() || record.hostIdentifier.empty() || record.deviceIdentifier.empty()) return false;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);

        JsonValue::Object obj;
        obj.emplace_back("version", 2);
        obj.emplace_back("hostIdentifier", record.hostIdentifier);
        obj.emplace_back("hostPrivateKey", crypto::base64Encode(record.hostPrivateKey));
        obj.emplace_back("hostPublicKey", crypto::base64Encode(record.hostPublicKey));
        obj.emplace_back("deviceIdentifier", record.deviceIdentifier);
        obj.emplace_back("devicePublicKey", crypto::base64Encode(record.devicePublicKey));
        obj.emplace_back("altIrk", crypto::base64Encode(record.altIrk));
        if (!record.deviceUdid.empty()) obj.emplace_back("deviceUdid", record.deviceUdid);
        if (!record.deviceName.empty()) obj.emplace_back("deviceName", record.deviceName);
        if (!record.deviceModel.empty()) obj.emplace_back("deviceModel", record.deviceModel);
        if (!record.lastEndpoint.empty()) obj.emplace_back("lastEndpoint", record.lastEndpoint);

        std::string json = JsonValue(std::move(obj)).dump();
        struct WipeStr {
            std::string& s;
            ~WipeStr() { crypto::secureZero({reinterpret_cast<std::uint8_t*>(s.data()), s.size()}); }
        } wipeJson{json};

        const auto encrypted = sync::win::protect(asBytes(json), true);
        if (!encrypted) return false;

        const auto nonce = sync::win::randomId();
        if (!nonce) return false;
        auto tmp = path;
        tmp += L"." + std::wstring(nonce->begin(), nonce->end()) + L".tmp";
        HANDLE file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const bool ok = WriteFile(file, encrypted->data(), static_cast<DWORD>(encrypted->size()), &written, nullptr) &&
                        written == encrypted->size() && FlushFileBuffers(file);
        CloseHandle(file);
        if (ok && MoveFileExW(tmp.c_str(), path.c_str(),
                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return true;
        }
        DeleteFileW(tmp.c_str());
        return false;
    } catch (...) {
        return false;
    }
}

// ---------------- JsonRpPairingTransport ----------------

bool JsonRpPairingTransport::sendEnvelope(const JsonValue& messageObj, int timeoutMs) {
    JsonValue::Object env;
    env.emplace_back("message", messageObj);
    env.emplace_back("originatedBy", "host");
    env.emplace_back("sequenceNumber", static_cast<std::int64_t>(seq_++));
    const std::string body = JsonValue(std::move(env)).dump();
    if (body.size() > 65535) return false;
    Bytes frame(kRpMagic.begin(), kRpMagic.end());
    frame.push_back(static_cast<std::uint8_t>((body.size() >> 8) & 0xff));
    frame.push_back(static_cast<std::uint8_t>(body.size() & 0xff));
    frame.insert(frame.end(), body.begin(), body.end());
    return stream_.writeAll(frame, timeoutMs);
}

std::optional<JsonValue> JsonRpPairingTransport::recvEnvelope(int timeoutMs) {
    std::array<std::uint8_t, 11> hdr{};
    if (!stream_.readExact(hdr, timeoutMs)) return std::nullopt;
    if (!std::equal(kRpMagic.begin(), kRpMagic.end(), hdr.begin())) return std::nullopt;
    const std::size_t len = (std::size_t(hdr[9]) << 8) | hdr[10];
    if (len == 0) return std::nullopt;
    Bytes body(len);
    if (!stream_.readExact(body, timeoutMs)) return std::nullopt;
    return JsonValue::parse(std::string_view(reinterpret_cast<const char*>(body.data()), body.size()));
}

bool JsonRpPairingTransport::sendHandshake(int timeoutMs, bool attemptPairVerify) {
    JsonValue::Object plain;
    plain.emplace_back("_0", buildHandshakeJson(attemptPairVerify));
    JsonValue::Object msg;
    msg.emplace_back("plain", std::move(plain));
    return sendEnvelope(JsonValue(std::move(msg)), timeoutMs);
}

std::optional<JsonValue> JsonRpPairingTransport::recvHandshake(int timeoutMs) {
    auto env = recvEnvelope(timeoutMs);
    if (!env) return std::nullopt;
    const auto* msg = env->find("message");
    const auto* plain = msg ? msg->find("plain") : nullptr;
    const auto* inner = plain ? plain->find("_0") : nullptr;
    const auto* resp = inner ? inner->find("response") : nullptr;
    const auto* r1 = resp ? resp->find("_1") : nullptr;
    const auto* hs = r1 ? r1->find("handshake") : nullptr;
    const auto* h0 = hs ? hs->find("_0") : nullptr;
    if (!h0) return std::nullopt;
    return *h0;
}

bool JsonRpPairingTransport::sendPairingData(
    std::string_view kind, std::string_view sendingHost, bool startNewSession,
    std::span<const std::uint8_t> tlvBytes, int timeoutMs) {
    JsonValue::Object pd0;
    pd0.emplace_back("data", crypto::base64Encode(tlvBytes));
    pd0.emplace_back("kind", std::string(kind));
    if (!sendingHost.empty()) pd0.emplace_back("sendingHost", std::string(sendingHost));
    pd0.emplace_back("startNewSession", startNewSession);

    JsonValue::Object pd;
    pd.emplace_back("_0", std::move(pd0));
    JsonValue::Object ev0;
    ev0.emplace_back("pairingData", std::move(pd));
    JsonValue::Object ev;
    ev.emplace_back("_0", std::move(ev0));
    JsonValue::Object inner;
    inner.emplace_back("event", std::move(ev));
    JsonValue::Object plain;
    plain.emplace_back("_0", std::move(inner));
    JsonValue::Object msg;
    msg.emplace_back("plain", std::move(plain));
    return sendEnvelope(JsonValue(std::move(msg)), timeoutMs);
}

std::optional<Bytes> JsonRpPairingTransport::recvPairingData(
    int timeoutMs, bool& rejected, bool& awaitingConsent) {
    rejected = false;
    awaitingConsent = false;
    auto env = recvEnvelope(timeoutMs);
    if (!env) return std::nullopt;
    const auto* msg = env->find("message");
    const auto* plain = msg ? msg->find("plain") : nullptr;
    const auto* inner = plain ? plain->find("_0") : nullptr;
    const auto* ev = inner ? inner->find("event") : nullptr;
    const auto* ev0 = ev ? ev->find("_0") : nullptr;
    if (!ev0) return std::nullopt;
    if (ev0->find("pairingRejectedWithError")) {
        rejected = true;
        return std::nullopt;
    }
    if (ev0->find("awaitingUserConsent")) {
        awaitingConsent = true;
        return Bytes{};
    }
    const auto* pd = ev0->find("pairingData");
    const auto* pd0 = pd ? pd->find("_0") : nullptr;
    const auto* data = pd0 ? pd0->find("data") : nullptr;
    const auto* b64 = data ? data->asString() : nullptr;
    if (!b64) return std::nullopt;
    return crypto::base64Decode(*b64);
}

bool JsonRpPairingTransport::sendPairVerifyFailed(int timeoutMs) {
    JsonValue::Object plain;
    plain.emplace_back("_0", buildPairVerifyFailedJson());
    JsonValue::Object msg;
    msg.emplace_back("plain", std::move(plain));
    return sendEnvelope(JsonValue(std::move(msg)), timeoutMs);
}

bool JsonRpPairingTransport::sendEncrypted(
    std::span<const std::uint8_t> ciphertext, int timeoutMs) {
    JsonValue::Object se;
    se.emplace_back("_0", crypto::base64Encode(ciphertext));
    JsonValue::Object msg;
    msg.emplace_back("streamEncrypted", std::move(se));
    return sendEnvelope(JsonValue(std::move(msg)), timeoutMs);
}

std::optional<Bytes> JsonRpPairingTransport::recvEncrypted(int timeoutMs) {
    auto env = recvEnvelope(timeoutMs);
    if (!env) return std::nullopt;
    const auto* msg = env->find("message");
    const auto* se = msg ? msg->find("streamEncrypted") : nullptr;
    const auto* s0 = se ? se->find("_0") : nullptr;
    const auto* b64 = s0 ? s0->asString() : nullptr;
    if (!b64) return std::nullopt;
    return crypto::base64Decode(*b64);
}

// ---------------- XpcRpPairingTransport ----------------

bool XpcRpPairingTransport::sendEnvelope(XpcValue messageVal, int timeoutMs) {
    XpcValue::Dict val;
    val.emplace_back("message", std::move(messageVal));
    val.emplace_back("originatedBy", "host");
    val.emplace_back("sequenceNumber", static_cast<std::uint64_t>(seq_++));

    XpcValue::Dict env;
    env.emplace_back("mangledTypeName", "RemotePairing.ControlChannelMessageEnvelope");
    env.emplace_back("value", std::move(val));
    return xpc_.sendObject(XpcValue(std::move(env)), true, timeoutMs);
}

std::optional<XpcValue> XpcRpPairingTransport::recvEnvelopeValue(int timeoutMs) {
    auto root = xpc_.recvRoot(timeoutMs);
    if (!root) return std::nullopt;
    const auto* val = root->find("value");
    if (!val) return std::nullopt;
    return *val;
}

bool XpcRpPairingTransport::sendHandshake(int timeoutMs, bool attemptPairVerify) {
    XpcValue::Dict plain;
    plain.emplace_back("_0", jsonToXpc(buildHandshakeJson(attemptPairVerify)));
    XpcValue::Dict msg;
    msg.emplace_back("plain", std::move(plain));
    return sendEnvelope(XpcValue(std::move(msg)), timeoutMs);
}

std::optional<JsonValue> XpcRpPairingTransport::recvHandshake(int timeoutMs) {
    auto val = recvEnvelopeValue(timeoutMs);
    if (!val) return std::nullopt;
    const auto* msg = val->find("message");
    const auto* plain = msg ? msg->find("plain") : nullptr;
    const auto* inner = plain ? plain->find("_0") : nullptr;
    const auto* resp = inner ? inner->find("response") : nullptr;
    const auto* r1 = resp ? resp->find("_1") : nullptr;
    const auto* hs = r1 ? r1->find("handshake") : nullptr;
    const auto* h0 = hs ? hs->find("_0") : nullptr;
    if (!h0) return std::nullopt;
    return xpcToJson(*h0);
}

bool XpcRpPairingTransport::sendPairingData(
    std::string_view kind, std::string_view sendingHost, bool startNewSession,
    std::span<const std::uint8_t> tlvBytes, int timeoutMs) {
    XpcValue::Dict pd0;
    pd0.emplace_back("data", Bytes(tlvBytes.begin(), tlvBytes.end()));
    pd0.emplace_back("kind", std::string(kind));
    if (!sendingHost.empty()) pd0.emplace_back("sendingHost", std::string(sendingHost));
    pd0.emplace_back("startNewSession", startNewSession);

    XpcValue::Dict pd;
    pd.emplace_back("_0", std::move(pd0));
    XpcValue::Dict ev0;
    ev0.emplace_back("pairingData", std::move(pd));
    XpcValue::Dict ev;
    ev.emplace_back("_0", std::move(ev0));
    XpcValue::Dict inner;
    inner.emplace_back("event", std::move(ev));
    XpcValue::Dict plain;
    plain.emplace_back("_0", std::move(inner));
    XpcValue::Dict msg;
    msg.emplace_back("plain", std::move(plain));
    return sendEnvelope(XpcValue(std::move(msg)), timeoutMs);
}

std::optional<Bytes> XpcRpPairingTransport::recvPairingData(
    int timeoutMs, bool& rejected, bool& awaitingConsent) {
    rejected = false;
    awaitingConsent = false;
    auto val = recvEnvelopeValue(timeoutMs);
    if (!val) return std::nullopt;
    const auto* msg = val->find("message");
    const auto* plain = msg ? msg->find("plain") : nullptr;
    const auto* inner = plain ? plain->find("_0") : nullptr;
    const auto* ev = inner ? inner->find("event") : nullptr;
    const auto* ev0 = ev ? ev->find("_0") : nullptr;
    if (!ev0) return std::nullopt;
    if (ev0->find("pairingRejectedWithError")) {
        rejected = true;
        return std::nullopt;
    }
    if (ev0->find("awaitingUserConsent")) {
        awaitingConsent = true;
        return Bytes{};
    }
    const auto* pd = ev0->find("pairingData");
    const auto* pd0 = pd ? pd->find("_0") : nullptr;
    const auto* data = pd0 ? pd0->find("data") : nullptr;
    if (!data) return std::nullopt;
    if (const auto* raw = data->asData()) return *raw;
    if (const auto* s = data->asString()) return crypto::base64Decode(*s);
    return std::nullopt;
}

bool XpcRpPairingTransport::sendPairVerifyFailed(int timeoutMs) {
    XpcValue::Dict plain;
    plain.emplace_back("_0", jsonToXpc(buildPairVerifyFailedJson()));
    XpcValue::Dict msg;
    msg.emplace_back("plain", std::move(plain));
    return sendEnvelope(XpcValue(std::move(msg)), timeoutMs);
}

bool XpcRpPairingTransport::sendEncrypted(
    std::span<const std::uint8_t> ciphertext, int timeoutMs) {
    XpcValue::Dict se;
    se.emplace_back("_0", Bytes(ciphertext.begin(), ciphertext.end()));
    XpcValue::Dict msg;
    msg.emplace_back("streamEncrypted", std::move(se));
    return sendEnvelope(XpcValue(std::move(msg)), timeoutMs);
}

std::optional<Bytes> XpcRpPairingTransport::recvEncrypted(int timeoutMs) {
    auto val = recvEnvelopeValue(timeoutMs);
    if (!val) return std::nullopt;
    const auto* msg = val->find("message");
    const auto* se = msg ? msg->find("streamEncrypted") : nullptr;
    const auto* s0 = se ? se->find("_0") : nullptr;
    if (!s0) return std::nullopt;
    if (const auto* raw = s0->asData()) return *raw;
    if (const auto* s = s0->asString()) return crypto::base64Decode(*s);
    return std::nullopt;
}

// ---------------- AppleRemotePairingClient ----------------

AppleRemotePairingClient::~AppleRemotePairingClient() {
    crypto::secureZero(encryptionKey_);
    crypto::secureZero(clientKey_);
    crypto::secureZero(serverKey_);
}

bool AppleRemotePairingClient::deriveMainCiphers() noexcept {
    if (encryptionKey_.empty()) return false;
    auto ck = crypto::hkdfSha512({}, encryptionKey_, asBytes("ClientEncrypt-main"), 32);
    auto sk = crypto::hkdfSha512({}, encryptionKey_, asBytes("ServerEncrypt-main"), 32);
    if (!ck || !sk || ck->size() != 32 || sk->size() != 32) return false;
    std::copy_n(ck->begin(), 32, clientKey_.begin());
    std::copy_n(sk->begin(), 32, serverKey_.begin());
    crypto::secureZero(*ck);
    crypto::secureZero(*sk);
    encryptedSeq_ = 0;
    hasMainCiphers_ = true;
    return true;
}

PairSetupStatus AppleRemotePairingClient::pairSetup(
    IRpPairingTransport& transport,
    std::string_view sendingHost,
    IPhonePairingRecord& outRecord,
    int timeoutMs) {
    if (!transport.sendHandshake(timeoutMs, false)) return PairSetupStatus::transportError;
    if (!transport.recvHandshake(timeoutMs)) return PairSetupStatus::transportError;

    // M1
    const Bytes m1 = encodeTlv8(std::array<TlvEntry, 2>{{
        {static_cast<std::uint8_t>(TlvType::Method), {0x00}},
        {static_cast<std::uint8_t>(TlvType::State), {0x01}},
    }});
    if (!transport.sendPairingData("setupManualPairing", sendingHost, true, m1, timeoutMs)) {
        return PairSetupStatus::transportError;
    }

    // M2
    bool rejected = false;
    const auto m2Bytes = receivePairingDataWithConsent(transport, timeoutMs, rejected);
    if (rejected) return PairSetupStatus::rejected;
    if (!m2Bytes) return PairSetupStatus::transportError;
    const auto m2Tlv = decodeTlv8(*m2Bytes);
    if (!m2Tlv || hasTlv(*m2Tlv, TlvType::Error)) return PairSetupStatus::rejected;

    const Bytes salt = collectTlv(*m2Tlv, TlvType::Salt);
    const Bytes serverPub = collectTlv(*m2Tlv, TlvType::PublicKey);
    if (salt.empty() || serverPub.empty()) return PairSetupStatus::transportError;

    // M3: SRP-3072 with default iOS PIN "000000".
    crypto::Srp3072Client srp;
    if (!srp.init("Pair-Setup", "000000") || !srp.processServerReply(salt, serverPub)) {
        return PairSetupStatus::cryptoError;
    }

    const Bytes m3 = encodeTlv8(std::array<TlvEntry, 3>{{
        {static_cast<std::uint8_t>(TlvType::State), {0x03}},
        {static_cast<std::uint8_t>(TlvType::PublicKey), srp.publicKey()},
        {static_cast<std::uint8_t>(TlvType::Proof), srp.clientProof()},
    }});
    if (!transport.sendPairingData("setupManualPairing", sendingHost, false, m3, timeoutMs)) {
        return PairSetupStatus::transportError;
    }

    // M4
    const auto m4Bytes = receivePairingDataWithConsent(transport, timeoutMs, rejected);
    if (rejected) return PairSetupStatus::rejected;
    if (!m4Bytes) return PairSetupStatus::transportError;
    const auto m4Tlv = decodeTlv8(*m4Bytes);
    if (!m4Tlv || hasTlv(*m4Tlv, TlvType::Error)) return PairSetupStatus::rejected;
    const Bytes serverProof = collectTlv(*m4Tlv, TlvType::Proof);
    if (!srp.verifyServerProof(serverProof)) return PairSetupStatus::cryptoError;

    // M5: Generate host identity and long-term Ed25519 keys.
    IPhonePairingRecord rec;
    rec.version = 2;
    rec.hostIdentifier = randomUuidString();
    if (rec.hostIdentifier.empty() ||
        !crypto::ed25519GenerateKeypair(rec.hostPrivateKey, rec.hostPublicKey)) {
        return PairSetupStatus::cryptoError;
    }

    const auto setupKey = crypto::hkdfSha512(
        asBytes("Pair-Setup-Encrypt-Salt"), srp.sessionKey(), asBytes("Pair-Setup-Encrypt-Info"), 32);
    const auto ctrlX = crypto::hkdfSha512(
        asBytes("Pair-Setup-Controller-Sign-Salt"), srp.sessionKey(),
        asBytes("Pair-Setup-Controller-Sign-Info"), 32);
    if (!setupKey || !ctrlX) return PairSetupStatus::cryptoError;

    Bytes signBuf;
    signBuf.reserve(32 + rec.hostIdentifier.size() + 32);
    signBuf.insert(signBuf.end(), ctrlX->begin(), ctrlX->end());
    signBuf.insert(signBuf.end(), rec.hostIdentifier.begin(), rec.hostIdentifier.end());
    signBuf.insert(signBuf.end(), rec.hostPublicKey.begin(), rec.hostPublicKey.end());
    std::array<std::uint8_t, 64> hostSig{};
    if (!crypto::ed25519Sign(rec.hostPrivateKey, signBuf, hostSig)) return PairSetupStatus::cryptoError;

    Bytes hostAltIrk(16);
    if (!crypto::randomBytes(hostAltIrk)) return PairSetupStatus::cryptoError;
    OpackValue::Dict infoDict;
    infoDict.emplace_back("altIRK", std::move(hostAltIrk));
    infoDict.emplace_back("btAddr", "11:22:33:44:55:66");
    infoDict.emplace_back("mac", Bytes{0x11, 0x22, 0x33, 0x44, 0x55, 0x66});
    infoDict.emplace_back("remotepairing_serial_number", "AAAAAAAAAAAA");
    infoDict.emplace_back("accountID", rec.hostIdentifier);
    infoDict.emplace_back("model", "computer-model");
    infoDict.emplace_back("name", std::string(sendingHost));
    const Bytes infoOpack = encodeOpack(OpackValue(std::move(infoDict)));

    const Bytes m5Plain = encodeTlv8(std::array<TlvEntry, 4>{{
        {static_cast<std::uint8_t>(TlvType::Identifier),
         Bytes(rec.hostIdentifier.begin(), rec.hostIdentifier.end())},
        {static_cast<std::uint8_t>(TlvType::PublicKey),
         Bytes(rec.hostPublicKey.begin(), rec.hostPublicKey.end())},
        {static_cast<std::uint8_t>(TlvType::Signature),
         Bytes(hostSig.begin(), hostSig.end())},
        {static_cast<std::uint8_t>(TlvType::Info), infoOpack},
    }});

    static constexpr std::array<std::uint8_t, 12> kPsMsg05{0, 0, 0, 0, 'P', 'S', '-', 'M', 's', 'g', '0', '5'};
    std::array<std::uint8_t, 32> setupKeyArr{};
    std::copy_n(setupKey->begin(), 32, setupKeyArr.begin());
    const auto m5Sealed = crypto::chacha20Poly1305Encrypt(setupKeyArr, kPsMsg05, {}, m5Plain);
    if (!m5Sealed) return PairSetupStatus::cryptoError;

    const Bytes m5 = encodeTlv8(std::array<TlvEntry, 2>{{
        {static_cast<std::uint8_t>(TlvType::EncryptedData), *m5Sealed},
        {static_cast<std::uint8_t>(TlvType::State), {0x05}},
    }});
    if (!transport.sendPairingData("setupManualPairing", sendingHost, false, m5, timeoutMs)) {
        return PairSetupStatus::transportError;
    }

    // M6: Decrypt device identity, verify its Ed25519 signature, and pin its long-term public key.
    const auto m6Bytes = receivePairingDataWithConsent(transport, timeoutMs, rejected);
    if (rejected) return PairSetupStatus::rejected;
    if (!m6Bytes) return PairSetupStatus::transportError;
    const auto m6Tlv = decodeTlv8(*m6Bytes);
    if (!m6Tlv || hasTlv(*m6Tlv, TlvType::Error)) return PairSetupStatus::rejected;
    const Bytes m6Cipher = collectTlv(*m6Tlv, TlvType::EncryptedData);
    if (m6Cipher.size() < 16) return PairSetupStatus::transportError;

    static constexpr std::array<std::uint8_t, 12> kPsMsg06{0, 0, 0, 0, 'P', 'S', '-', 'M', 's', 'g', '0', '6'};
    const auto m6Plain = crypto::chacha20Poly1305Decrypt(setupKeyArr, kPsMsg06, {}, m6Cipher);
    crypto::secureZero(setupKeyArr);
    if (!m6Plain) return PairSetupStatus::cryptoError;

    const auto devTlv = decodeTlv8(*m6Plain);
    if (!devTlv || hasTlv(*devTlv, TlvType::Error)) return PairSetupStatus::invalidPeerIdentity;

    const Bytes devIdBytes = collectTlv(*devTlv, TlvType::Identifier);
    const Bytes devPubBytes = collectTlv(*devTlv, TlvType::PublicKey);
    const Bytes devSigBytes = collectTlv(*devTlv, TlvType::Signature);
    const Bytes devInfoBytes = collectTlv(*devTlv, TlvType::Info);
    if (devIdBytes.empty() || devPubBytes.size() != 32 || devSigBytes.size() != 64 || devInfoBytes.empty()) {
        return PairSetupStatus::invalidPeerIdentity;
    }

    std::copy_n(devPubBytes.begin(), 32, rec.devicePublicKey.begin());
    std::array<std::uint8_t, 64> devSig{};
    std::copy_n(devSigBytes.begin(), 64, devSig.begin());

    const auto accX = crypto::hkdfSha512(
        asBytes("Pair-Setup-Accessory-Sign-Salt"), srp.sessionKey(),
        asBytes("Pair-Setup-Accessory-Sign-Info"), 32);
    if (!accX) return PairSetupStatus::cryptoError;

    Bytes verifyBuf;
    verifyBuf.reserve(32 + devIdBytes.size() + 32);
    verifyBuf.insert(verifyBuf.end(), accX->begin(), accX->end());
    verifyBuf.insert(verifyBuf.end(), devIdBytes.begin(), devIdBytes.end());
    verifyBuf.insert(verifyBuf.end(), devPubBytes.begin(), devPubBytes.end());
    if (!crypto::ed25519Verify(rec.devicePublicKey, verifyBuf, devSig)) {
        return PairSetupStatus::invalidPeerIdentity;
    }

    const auto infoVal = decodeOpack(devInfoBytes);
    if (!infoVal) return PairSetupStatus::invalidPeerIdentity;
    const auto* altIrkVal = infoVal->find("altIRK");
    const auto* altIrkBytes = altIrkVal ? altIrkVal->asData() : nullptr;
    if (!altIrkBytes || altIrkBytes->size() != 16) return PairSetupStatus::invalidPeerIdentity;
    std::copy_n(altIrkBytes->begin(), 16, rec.altIrk.begin());

    rec.deviceIdentifier.assign(reinterpret_cast<const char*>(devIdBytes.data()), devIdBytes.size());
    if (const auto* v = infoVal->find("name"); v && v->asString()) rec.deviceName = *v->asString();
    if (const auto* v = infoVal->find("model"); v && v->asString()) rec.deviceModel = *v->asString();
    if (const auto* v = infoVal->find("remotepairing_udid"); v && v->asString()) rec.deviceUdid = *v->asString();

    encryptionKey_ = srp.sessionKey();
    if (!deriveMainCiphers()) return PairSetupStatus::cryptoError;

    outRecord = std::move(rec);
    return PairSetupStatus::ok;
}

PairVerifyStatus AppleRemotePairingClient::pairVerify(
    IRpPairingTransport& transport,
    const IPhonePairingRecord& record,
    int timeoutMs) {
    if (record.version != 2 || record.hostIdentifier.empty() || record.deviceIdentifier.empty()) {
        return PairVerifyStatus::deviceIdentityMismatch;
    }
    if (!transport.sendHandshake(timeoutMs, true)) return PairVerifyStatus::transportError;
    if (!transport.recvHandshake(timeoutMs)) return PairVerifyStatus::transportError;

    // M1: Ephemeral X25519 public key.
    std::array<std::uint8_t, 32> xPriv{}, xPub{};
    if (!crypto::x25519GenerateKeypair(xPriv, xPub)) return PairVerifyStatus::cryptoError;
    struct WipePriv {
        std::array<std::uint8_t, 32>& k;
        ~WipePriv() { crypto::secureZero(k); }
    } wipePriv{xPriv};

    const Bytes m1 = encodeTlv8(std::array<TlvEntry, 2>{{
        {static_cast<std::uint8_t>(TlvType::State), {0x01}},
        {static_cast<std::uint8_t>(TlvType::PublicKey), Bytes(xPub.begin(), xPub.end())},
    }});
    if (!transport.sendPairingData("verifyManualPairing", {}, true, m1, timeoutMs)) {
        return PairVerifyStatus::transportError;
    }

    // M2: Receive peer X25519 key and encrypted Ed25519 identity proof.
    bool rejected = false;
    bool awaiting = false;
    const auto m2Bytes = transport.recvPairingData(timeoutMs, rejected, awaiting);
    if (rejected) return PairVerifyStatus::deviceRejected;
    if (!m2Bytes || awaiting) return PairVerifyStatus::transportError;
    const auto m2Tlv = decodeTlv8(*m2Bytes);
    if (!m2Tlv) return PairVerifyStatus::transportError;
    if (hasTlv(*m2Tlv, TlvType::Error)) {
        transport.sendPairVerifyFailed(timeoutMs);
        return PairVerifyStatus::deviceRejected;
    }

    const Bytes yPubBytes = collectTlv(*m2Tlv, TlvType::PublicKey);
    const Bytes sealedM2 = collectTlv(*m2Tlv, TlvType::EncryptedData);
    if (yPubBytes.size() != 32 || sealedM2.size() < 16) return PairVerifyStatus::transportError;

    std::array<std::uint8_t, 32> yPub{}, shared{};
    std::copy_n(yPubBytes.begin(), 32, yPub.begin());
    if (!crypto::x25519SharedSecret(xPriv, yPub, shared)) return PairVerifyStatus::cryptoError;

    const auto pvKey = crypto::hkdfSha512(
        asBytes("Pair-Verify-Encrypt-Salt"), shared, asBytes("Pair-Verify-Encrypt-Info"), 32);
    if (!pvKey || pvKey->size() != 32) {
        crypto::secureZero(shared);
        return PairVerifyStatus::cryptoError;
    }
    std::array<std::uint8_t, 32> pvKeyArr{};
    std::copy_n(pvKey->begin(), 32, pvKeyArr.begin());
    struct WipePv {
        std::array<std::uint8_t, 32>& k;
        ~WipePv() { crypto::secureZero(k); }
    } wipePv{pvKeyArr};

    static constexpr std::array<std::uint8_t, 12> kPvMsg02{0, 0, 0, 0, 'P', 'V', '-', 'M', 's', 'g', '0', '2'};
    const auto m2Plain = crypto::chacha20Poly1305Decrypt(pvKeyArr, kPvMsg02, {}, sealedM2);
    if (!m2Plain) {
        crypto::secureZero(shared);
        transport.sendPairVerifyFailed(timeoutMs);
        return PairVerifyStatus::deviceIdentityMismatch;
    }

    const auto innerTlv = decodeTlv8(*m2Plain);
    if (!innerTlv) {
        crypto::secureZero(shared);
        transport.sendPairVerifyFailed(timeoutMs);
        return PairVerifyStatus::deviceIdentityMismatch;
    }
    const Bytes peerId = collectTlv(*innerTlv, TlvType::Identifier);
    const Bytes peerSigBytes = collectTlv(*innerTlv, TlvType::Signature);
    if (peerId.empty() || peerSigBytes.size() != 64 ||
        !crypto::constantTimeEqual(peerId, asBytes(record.deviceIdentifier))) {
        crypto::secureZero(shared);
        transport.sendPairVerifyFailed(timeoutMs);
        return PairVerifyStatus::deviceIdentityMismatch;
    }

    std::array<std::uint8_t, 64> peerSig{};
    std::copy_n(peerSigBytes.begin(), 64, peerSig.begin());

    Bytes verifyBuf;
    verifyBuf.reserve(32 + peerId.size() + 32);
    verifyBuf.insert(verifyBuf.end(), yPub.begin(), yPub.end());
    verifyBuf.insert(verifyBuf.end(), peerId.begin(), peerId.end());
    verifyBuf.insert(verifyBuf.end(), xPub.begin(), xPub.end());
    if (!crypto::ed25519Verify(record.devicePublicKey, verifyBuf, peerSig)) {
        crypto::secureZero(shared);
        transport.sendPairVerifyFailed(timeoutMs);
        return PairVerifyStatus::deviceIdentityMismatch;
    }

    // Peer identity verified! Only now send M3 containing host signature.
    Bytes signBuf;
    signBuf.reserve(32 + record.hostIdentifier.size() + 32);
    signBuf.insert(signBuf.end(), xPub.begin(), xPub.end());
    signBuf.insert(signBuf.end(), record.hostIdentifier.begin(), record.hostIdentifier.end());
    signBuf.insert(signBuf.end(), yPub.begin(), yPub.end());
    std::array<std::uint8_t, 64> hostSig{};
    if (!crypto::ed25519Sign(record.hostPrivateKey, signBuf, hostSig)) {
        crypto::secureZero(shared);
        return PairVerifyStatus::cryptoError;
    }

    const Bytes m3Inner = encodeTlv8(std::array<TlvEntry, 2>{{
        {static_cast<std::uint8_t>(TlvType::Identifier),
         Bytes(record.hostIdentifier.begin(), record.hostIdentifier.end())},
        {static_cast<std::uint8_t>(TlvType::Signature),
         Bytes(hostSig.begin(), hostSig.end())},
    }});
    static constexpr std::array<std::uint8_t, 12> kPvMsg03{0, 0, 0, 0, 'P', 'V', '-', 'M', 's', 'g', '0', '3'};
    const auto m3Sealed = crypto::chacha20Poly1305Encrypt(pvKeyArr, kPvMsg03, {}, m3Inner);
    if (!m3Sealed) {
        crypto::secureZero(shared);
        return PairVerifyStatus::cryptoError;
    }

    const Bytes m3 = encodeTlv8(std::array<TlvEntry, 2>{{
        {static_cast<std::uint8_t>(TlvType::State), {0x03}},
        {static_cast<std::uint8_t>(TlvType::EncryptedData), *m3Sealed},
    }});
    if (!transport.sendPairingData("verifyManualPairing", {}, false, m3, timeoutMs)) {
        crypto::secureZero(shared);
        return PairVerifyStatus::transportError;
    }

    // M4
    const auto m4Bytes = transport.recvPairingData(timeoutMs, rejected, awaiting);
    if (rejected) {
        crypto::secureZero(shared);
        return PairVerifyStatus::deviceRejected;
    }
    if (!m4Bytes || awaiting) {
        crypto::secureZero(shared);
        return PairVerifyStatus::transportError;
    }
    const auto m4Tlv = decodeTlv8(*m4Bytes);
    if (!m4Tlv) {
        crypto::secureZero(shared);
        return PairVerifyStatus::transportError;
    }
    if (hasTlv(*m4Tlv, TlvType::Error)) {
        crypto::secureZero(shared);
        transport.sendPairVerifyFailed(timeoutMs);
        return PairVerifyStatus::deviceRejected;
    }

    encryptionKey_.assign(shared.begin(), shared.end());
    crypto::secureZero(shared);
    return deriveMainCiphers() ? PairVerifyStatus::ok : PairVerifyStatus::cryptoError;
}

std::optional<std::uint16_t> AppleRemotePairingClient::createTcpListener(
    IRpPairingTransport& transport, std::uint32_t owningPid, int timeoutMs) {
    if (!hasMainCiphers_ || encryptionKey_.empty()) return std::nullopt;

    JsonValue::Object peerConn;
    peerConn.emplace_back("owningPID", static_cast<std::int64_t>(owningPid));
    peerConn.emplace_back("owningProcessName", "CoreDeviceService");
    JsonValue::Array peerInfos;
    peerInfos.push_back(JsonValue(std::move(peerConn)));

    JsonValue::Object cl;
    cl.emplace_back("key", crypto::base64Encode(encryptionKey_));
    cl.emplace_back("peerConnectionsInfo", std::move(peerInfos));
    cl.emplace_back("transportProtocolType", "tcp");

    JsonValue::Object req0;
    req0.emplace_back("createListener", std::move(cl));
    JsonValue::Object req;
    req.emplace_back("_0", std::move(req0));
    JsonValue::Object root;
    root.emplace_back("request", std::move(req));
    const std::string plaintext = JsonValue(std::move(root)).dump();

    std::array<std::uint8_t, 12> nonce{};
    for (unsigned i = 0; i < 8; ++i) {
        nonce[i] = static_cast<std::uint8_t>((encryptedSeq_ >> (8 * i)) & 0xff);
    }

    const auto ct = crypto::chacha20Poly1305Encrypt(clientKey_, nonce, {}, asBytes(plaintext));
    if (!ct || !transport.sendEncrypted(*ct, timeoutMs)) return std::nullopt;

    const auto replyCt = transport.recvEncrypted(timeoutMs);
    if (!replyCt) return std::nullopt;
    const auto replyPlain = crypto::chacha20Poly1305Decrypt(serverKey_, nonce, {}, *replyCt);
    if (!replyPlain) return std::nullopt;
    ++encryptedSeq_;

    const auto parsed = JsonValue::parse(
        std::string_view(reinterpret_cast<const char*>(replyPlain->data()), replyPlain->size()));
    if (!parsed) return std::nullopt;
    const auto* resp = parsed->find("response");
    const auto* r1 = resp ? resp->find("_1") : nullptr;
    const auto* clResp = r1 ? r1->find("createListener") : nullptr;
    const auto* portVal = clResp ? clResp->find("port") : nullptr;
    const auto port = portVal ? portVal->asInt() : std::nullopt;
    if (!port || *port <= 0 || *port > 65535) return std::nullopt;
    return static_cast<std::uint16_t>(*port);
}

} // namespace dk::sync::apple
