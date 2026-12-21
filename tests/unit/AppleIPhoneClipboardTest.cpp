#include "WindowsIPhoneClipboard.h"
#include "WindowsIPhoneProbe.h"
#include "IPhonePasteboardContent.h"
#include "WindowsImageTranscode.h"
#include "ApplePairingDiscoveryTag.h"
#include "AppleRemoteXpc.h"
#include <windows.h>
#include <wincrypt.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>
#include <optional>
#include <atomic>
#include <chrono>
#include <thread>

namespace {
using namespace dk::win32;
using namespace dk::sync::apple;

Bytes makeBplistRelayNotification() {
    Bytes out{'b', 'p', 'l', 'i', 's', 't', '0', '0'};
    std::vector<std::uint64_t> offsets;

    // Obj 0: dict with 2 entries, key refs [1, 2], val refs [3, 4]
    offsets.push_back(out.size());
    out.push_back(0xD2);
    out.push_back(1);
    out.push_back(2);
    out.push_back(3);
    out.push_back(4);

    auto pushAscii = [&](std::string_view s) {
        offsets.push_back(out.size());
        if (s.size() < 15) {
            out.push_back(static_cast<std::uint8_t>(0x50 | s.size()));
        } else {
            out.push_back(0x5F);
            out.push_back(0x10);
            out.push_back(static_cast<std::uint8_t>(s.size()));
        }
        out.insert(out.end(), s.begin(), s.end());
    };

    pushAscii("Command");
    pushAscii("Name");
    pushAscii("RelayNotification");
    pushAscii("com.apple.pasteboard.notify.changed");

    const std::uint64_t offTable = out.size();
    for (std::uint64_t off : offsets) {
        assert(off < 256);
        out.push_back(static_cast<std::uint8_t>(off));
    }

    Bytes trailer(32, 0);
    trailer[6] = 1; // offsetSize
    trailer[7] = 1; // refSize
    auto writeBe64 = [&](std::size_t idx, std::uint64_t v) {
        for (int b = 7; b >= 0; --b) {
            trailer[idx + static_cast<std::size_t>(7 - b)] = static_cast<std::uint8_t>((v >> (b * 8)) & 0xFF);
        }
    };
    writeBe64(8, offsets.size());
    writeBe64(16, 0);
    writeBe64(24, offTable);
    out.insert(out.end(), trailer.begin(), trailer.end());
    return out;
}

void testParseNotificationPlist() {
    const std::string xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "  <key>Command</key>\n"
        "  <string>RelayNotification</string>\n"
        "  <key>Name</key>\n"
        "  <string>com.apple.pasteboard.notify.changed</string>\n"
        "  <key>Escaped</key>\n"
        "  <string>A&amp;B&lt;C</string>\n"
        "  <key>Empty</key>\n"
        "  <string/>\n"
        "</dict>\n"
        "</plist>\n";
    auto parsedXml = parseNotificationPlist(
        std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(xml.data()), xml.size()));
    assert(parsedXml.has_value());
    assert(parsedXml->find("Command") == "RelayNotification");
    assert(parsedXml->find("Name") == "com.apple.pasteboard.notify.changed");
    assert(parsedXml->find("Escaped") == "A&B<C");
    assert(parsedXml->find("Empty").empty());

    const auto bin = makeBplistRelayNotification();
    auto parsedBin = parseNotificationPlist(bin);
    assert(parsedBin.has_value());
    assert(parsedBin->find("Command") == "RelayNotification");
    assert(parsedBin->find("Name") == "com.apple.pasteboard.notify.changed");
}

void testPullRequestEncoding() {
    {
        const auto wire = buildPasteboardPullRequest(true).encode();
        assert(wire.has_value());
        const auto decoded = XpcValue::decode(*wire);
        assert(decoded.has_value());
        assert(*decoded->find("command")->asString() == "PULL");
        assert(*decoded->find("pasteboardName")->asString() == "general");
        const auto* dp = decoded->find("dataPolicy");
        assert(dp && dp->find("allPromised") && dp->find("allPromised")->isEmptyDict());
    }
    {
        const auto wire = buildPasteboardPullRequest(false).encode();
        assert(wire.has_value());
        const auto decoded = XpcValue::decode(*wire);
        assert(decoded.has_value());
        assert(*decoded->find("command")->asString() == "PULL");
        assert(*decoded->find("pasteboardName")->asString() == "general");
        const auto* dp = decoded->find("dataPolicy");
        const auto* td = dp ? dp->find("thresholdData") : nullptr;
        assert(td && td->find("bytes") && td->find("bytes")->asSigned() == 65536);
    }
}

XpcValue makePullReplyForText(std::string_view uti, Bytes rawData, std::int64_t changeCount, XpcValue nonce) {
    XpcValue::Dict entry;
    entry.emplace_back("data", XpcValue(std::move(rawData)));
    XpcValue::Dict dataDict;
    dataDict.emplace_back(std::string(uti), XpcValue(std::move(entry)));
    XpcValue::Array types;
    types.emplace_back(XpcValue(std::string(uti)));
    XpcValue::Dict item;
    item.emplace_back("types", XpcValue(std::move(types)));
    item.emplace_back("data", XpcValue(std::move(dataDict)));
    XpcValue::Array items;
    items.emplace_back(XpcValue(std::move(item)));

    XpcValue::Dict meta;
    meta.emplace_back("changeCount", XpcValue(changeCount));
    meta.emplace_back("nonce", std::move(nonce));

    XpcValue::Dict pb;
    pb.emplace_back("metadata", XpcValue(std::move(meta)));
    pb.emplace_back("items", XpcValue(std::move(items)));

    XpcValue::Dict root;
    root.emplace_back("command", XpcValue(std::string("PULL_REPLY")));
    root.emplace_back("pasteboard", XpcValue(std::move(pb)));
    return XpcValue(std::move(root));
}

void testPullReplyParsing() {
    // 1. UTF-8 text + binary nonce
    const std::string hello = "Hello Daste 同步!";
    auto r1 = parsePasteboardPullReply(
        makePullReplyForText("public.utf8-plain-text",
                             Bytes(hello.begin(), hello.end()),
                             42,
                             XpcValue(Bytes{0x0a, 0xbc})));
    assert(r1.status == PullReplyStatus::ok);
    assert(r1.textUtf8 == hello);
    assert(r1.changeId == "b:0abc:42");

    // 2. Empty string nonce mapped from XPC null ignored cleanly, fallback UTI public.text works
    const std::string plain = "plain fallback";
    auto r2 = parsePasteboardPullReply(
        makePullReplyForText("public.text",
                             Bytes(plain.begin(), plain.end()),
                             7,
                             XpcValue(std::string(""))));
    assert(r2.status == PullReplyStatus::ok);
    assert(r2.textUtf8 == plain);
    assert(r2.changeId == "7");

    // 3. Universal Clipboard error code 26006 skipped
    {
        XpcValue::Dict err;
        err.emplace_back("domain", XpcValue(std::string("com.apple.dt.CoreDeviceError")));
        err.emplace_back("code", XpcValue(std::int64_t(26006)));
        XpcValue::Dict root;
        root.emplace_back("error", XpcValue(std::move(err)));
        auto r3 = parsePasteboardPullReply(XpcValue(std::move(root)));
        assert(r3.status == PullReplyStatus::universalClipboardSkipped);
    }

    // 4. Reject DASTE2| loop marker, U+FFFC-only attachment placeholder, and invalid UTF-8
    {
        const std::string daste = "DASTE2|PAYLOAD";
        auto rd = parsePasteboardPullReply(
            makePullReplyForText("public.utf8-plain-text", Bytes(daste.begin(), daste.end()), 8, XpcValue(XpcNull{})));
        assert(rd.status == PullReplyStatus::emptyOrUnsupported);

        const std::string objOnly = "\xEF\xBF\xBC \n";
        auto ro = parsePasteboardPullReply(
            makePullReplyForText("public.utf8-plain-text", Bytes(objOnly.begin(), objOnly.end()), 9, XpcValue(XpcNull{})));
        assert(ro.status == PullReplyStatus::emptyOrUnsupported);

        auto ri = parsePasteboardPullReply(
            makePullReplyForText("public.utf8-plain-text", Bytes{0xFF, 0xFE, 0x80}, 10, XpcValue(XpcNull{})));
        assert(ri.status == PullReplyStatus::emptyOrUnsupported);
    }
}

void testSetRequestRoundTrip() {
    const std::string sample = "Win -> iPhone 文本 123";
    const auto wire = buildPasteboardSetRequest(sample).encode();
    assert(wire.has_value());
    const auto decoded = XpcValue::decode(*wire);
    assert(decoded.has_value());
    assert(*decoded->find("command")->asString() == "SET");
    assert(*decoded->find("pasteboardName")->asString() == "general");
    assert(decoded->find("sourceMetadata") && decoded->find("sourceMetadata")->isNull());

    const auto* items = decoded->find("items")->asArray();
    assert(items && items->size() == 1);
    const auto& item = (*items)[0];
    const auto* types = item.find("types")->asArray();
    assert(types && types->size() == 3);
    assert(*(*types)[0].asString() == "public.utf8-plain-text");
    assert(*(*types)[1].asString() == "public.plain-text");
    assert(*(*types)[2].asString() == "public.text");

    const auto* dataDict = item.find("data");
    assert(dataDict && dataDict->asDict());
    const Bytes expected(sample.begin(), sample.end());
    for (const char* uti : {"public.utf8-plain-text", "public.plain-text", "public.text"}) {
        const auto* entry = dataDict->find(uti);
        assert(entry && entry->find("data") && entry->find("data")->asData());
        assert(*entry->find("data")->asData() == expected);
    }
}

void testPhase1HelpersAndState() {
    // 1. DDI detection via RSD CoreDevice service prefix.
    RsdHandshakeResult rsdEmpty;
    rsdEmpty.services["com.apple.mobile.notification_proxy.shim.remote"] = {"", 1234, false};
    assert(!hasCoreDeviceServices(rsdEmpty));

    RsdHandshakeResult rsdReady = rsdEmpty;
    rsdReady.services["com.apple.coredevice.deviceinfo"] = {"", 5678, true};
    assert(hasCoreDeviceServices(rsdReady));

    // 2. P1-3 stale-pull discard guard: any newer push generation or queued push blocks overwrite.
    assert(shouldApplyPullResult(10, 10, false));
    assert(!shouldApplyPullResult(10, 11, false));
    assert(!shouldApplyPullResult(10, 10, true));

    // 3. P1-2 reconnect backoff & state transitions.
    using Outcome = IPhoneSessionAttemptOutcome;
    using Phase = IPhoneSyncPhase;
    {
        auto d1 = computeIPhoneReconnectDecision(Outcome::noEndpoint, 0, 1000);
        assert(!d1.stopCoordinator && d1.phase == Phase::backoff && d1.nextWaitMs == 1000 && d1.nextBackoffMs == 4000 && d1.nextMissCount == 1);
        // A dropped session: first retry after about 1 s, every 4 s after that (CopiaGo 1.4.1).
        auto dDrop = computeIPhoneReconnectDecision(Outcome::connectedEnded, 0, 1000);
        assert(!dDrop.stopCoordinator && dDrop.phase == Phase::backoff && dDrop.nextWaitMs == 1000 && dDrop.nextBackoffMs == 4000);
        auto dDrop2 = computeIPhoneReconnectDecision(Outcome::connectedEnded, 0, dDrop.nextBackoffMs);
        assert(dDrop2.nextWaitMs == 4000 && dDrop2.nextBackoffMs == 4000);
        auto d5 = computeIPhoneReconnectDecision(Outcome::endpointUnreachable, 4, 4000);
        assert(!d5.stopCoordinator && d5.phase == Phase::endpointUnreachable && d5.nextWaitMs == 4000 && d5.nextMissCount == 5);
        auto d6Unreach = computeIPhoneReconnectDecision(Outcome::endpointUnreachable, 5, 4000);
        assert(!d6Unreach.stopCoordinator && d6Unreach.phase == Phase::endpointUnreachable && d6Unreach.nextWaitMs == 30000 && d6Unreach.nextMissCount == 6);
        auto d6 = computeIPhoneReconnectDecision(Outcome::noEndpoint, 5, 4000);
        assert(!d6.stopCoordinator && d6.phase == Phase::phoneAway && d6.nextWaitMs == 30000 && d6.nextMissCount == 6);
        auto dDdi = computeIPhoneReconnectDecision(Outcome::ddiMissing, 2, 1000);
        assert(!dDdi.stopCoordinator && dDdi.phase == Phase::ddiMissing && dDdi.nextWaitMs == 15000);
        auto dFatal = computeIPhoneReconnectDecision(Outcome::deviceIdentityMismatch, 1, 1000);
        assert(dFatal.stopCoordinator && dFatal.phase == Phase::identityMismatch);
        auto dLegacy = computeIPhoneReconnectDecision(Outcome::legacyPairingNeedsRepair, 0, 1000);
        assert(dLegacy.stopCoordinator && dLegacy.phase == Phase::legacyPairingNeedsRepair);
    }

    // 4. Sanitized diagnostics strip untrusted control / non-ASCII characters.
    {
        const auto ev = sanitizeDiagnosticEvent("poll_fail\nsecret=1\t中文", 3);
        assert(ev.find('\n') == std::string::npos);
        assert(ev.find('\t') == std::string::npos);
        assert(ev.find("poll_fail") != std::string::npos);
        assert(ev.find("code=3") != std::string::npos);
        for (unsigned char ch : ev) {
            assert(ch >= 0x20 && ch <= 0x7E);
        }
    }

    // 5. Runtime send/receive toggles and snapshot defaults.
    {
        WindowsIPhoneClipboard svc;
        auto snap = svc.snapshot();
        assert(snap.phase == Phase::stopped);
        assert(snap.sendEnabled && snap.receiveEnabled);
        assert(snap.lastErrorCode == 0 && snap.consecutiveMissCount == 0 && snap.lastFailureStage.empty());
        svc.setSendEnabled(false);
        svc.setReceiveEnabled(false);
        snap = svc.snapshot();
        assert(!snap.sendEnabled && !snap.receiveEnabled);
        assert(!snap.recentDiagnostics.empty());
    }

    // 6. Non-invasive local environment probe does not crash or touch hardware.
    (void)probeIPhoneEnvironment();
}

void pushDnsName(Bytes& out, std::string_view name) {
    std::size_t pos = 0;
    while (pos < name.size()) {
        const std::size_t dot = name.find('.', pos);
        const std::size_t end = (dot == std::string_view::npos) ? name.size() : dot;
        out.push_back(static_cast<std::uint8_t>(end - pos));
        for (std::size_t i = pos; i < end; ++i) {
            out.push_back(static_cast<std::uint8_t>(name[i]));
        }
        pos = (dot == std::string_view::npos) ? name.size() : (dot + 1);
    }
    out.push_back(0);
}

void pushBe16(Bytes& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

void pushBe32(Bytes& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

std::string base64Encode6(const DiscoveryTag& tag) {
    char buf[16]{};
    DWORD len = static_cast<DWORD>(sizeof(buf));
    const BOOL ok = CryptBinaryToStringA(
        tag.data(), static_cast<DWORD>(tag.size()),
        CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, buf, &len);
    assert(ok);
    return std::string(buf, len);
}

void testMdnsQueryAndResponseParsing() {
    // 1. Verify PTR query wire format (QU vs QM).
    const auto qQu = buildMdnsPtrQuery("_remotepairing._tcp.local", true);
    assert(qQu.size() > 12 + 4);
    assert(qQu[4] == 0 && qQu[5] == 1);
    assert(qQu[qQu.size() - 4] == 0 && qQu[qQu.size() - 3] == 12);
    assert(qQu[qQu.size() - 2] == 0x80 && qQu[qQu.size() - 1] == 0x01);

    const auto qQm = buildMdnsPtrQuery("_remotepairing._tcp.local", false);
    assert(qQm[qQm.size() - 2] == 0x00 && qQm[qQm.size() - 1] == 0x01);

    // 2. Construct an RFC 6762 mDNS response with PTR, compressed SRV, TXT, A, and AAAA.
    const DiscoveryKey key{0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
                           0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F};
    const std::string ident = "test-device-id-01";
    const auto tag = discoveryTag(key, ident);
    const std::string authB64 = base64Encode6(tag);
    assert(authB64.size() == 8);

    Bytes pkt(12, 0);
    pkt[2] = 0x84; // Response + AA
    pkt[7] = 1;    // ANCOUNT = 1 (PTR)
    pkt[11] = 4;   // ARCOUNT = 4 (SRV, TXT, A, AAAA)

    // PTR: _remotepairing._tcp.local -> inst1._remotepairing._tcp.local
    const std::uint16_t svcOff = static_cast<std::uint16_t>(pkt.size()); // offset of _remotepairing._tcp.local
    pushDnsName(pkt, "_remotepairing._tcp.local");
    pushBe16(pkt, 12);
    pushBe16(pkt, 0x0001);
    pushBe32(pkt, 4500);
    const std::uint16_t instOff = static_cast<std::uint16_t>(pkt.size() + 2);
    const std::string instLabel = "inst1";
    const std::uint16_t ptrRdlen = static_cast<std::uint16_t>(1 + instLabel.size() + 2);
    pushBe16(pkt, ptrRdlen);
    pkt.push_back(static_cast<std::uint8_t>(instLabel.size()));
    pkt.insert(pkt.end(), instLabel.begin(), instLabel.end());
    pushBe16(pkt, static_cast<std::uint16_t>(0xC000u | svcOff)); // pointer to _remotepairing._tcp.local

    // SRV: <ptr to instOff> -> My-iPhone.local:52142
    pushBe16(pkt, static_cast<std::uint16_t>(0xC000u | instOff));
    pushBe16(pkt, 33);
    pushBe16(pkt, 0x8001);
    pushBe32(pkt, 120);
    const std::string hostName = "My-iPhone.local";
    const std::uint16_t hostRdlen = static_cast<std::uint16_t>(6 + 1 + 9 + 1 + 5 + 1);
    pushBe16(pkt, hostRdlen);
    pushBe16(pkt, 0);
    pushBe16(pkt, 0);
    pushBe16(pkt, 52142);
    const std::uint16_t hostOff = static_cast<std::uint16_t>(pkt.size());
    pushDnsName(pkt, hostName);

    // TXT: <ptr to instOff> -> identifier=... authTag=...
    pushBe16(pkt, static_cast<std::uint16_t>(0xC000u | instOff));
    pushBe16(pkt, 16);
    pushBe16(pkt, 0x8001);
    pushBe32(pkt, 4500);
    const std::string t1 = "identifier=" + ident;
    const std::string t2 = "authTag=" + authB64;
    pushBe16(pkt, static_cast<std::uint16_t>(2 + t1.size() + t2.size()));
    pkt.push_back(static_cast<std::uint8_t>(t1.size()));
    pkt.insert(pkt.end(), t1.begin(), t1.end());
    pkt.push_back(static_cast<std::uint8_t>(t2.size()));
    pkt.insert(pkt.end(), t2.begin(), t2.end());

    // A: <ptr to hostOff> -> 192.168.10.55
    pushBe16(pkt, static_cast<std::uint16_t>(0xC000u | hostOff));
    pushBe16(pkt, 1);
    pushBe16(pkt, 0x8001);
    pushBe32(pkt, 120);
    pushBe16(pkt, 4);
    pkt.insert(pkt.end(), {192, 168, 10, 55});

    // AAAA: <ptr to hostOff> -> fe80::1234
    pushBe16(pkt, static_cast<std::uint16_t>(0xC000u | hostOff));
    pushBe16(pkt, 28);
    pushBe16(pkt, 0x8001);
    pushBe32(pkt, 120);
    pushBe16(pkt, 16);
    pkt.insert(pkt.end(), {0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x12, 0x34});

    const auto svcs = parseMdnsResponsePacket(pkt);
    assert(svcs.size() == 1);
    assert(svcs[0].instanceName == "inst1._remotepairing._tcp.local");
    assert(svcs[0].targetHost == "My-iPhone.local");
    assert(svcs[0].port == 52142);
    assert(svcs[0].identifier == ident);
    assert(svcs[0].authTagB64 == authB64);
    assert(svcs[0].ipv4s.size() == 1);
    assert(ntohl(svcs[0].ipv4s[0].s_addr) == 0xC0A80A37u);
    assert(svcs[0].ipv6s.size() == 1);
    assert(svcs[0].ipv6s[0].u.Byte[0] == 0xFE && svcs[0].ipv6s[0].u.Byte[15] == 0x34);

    // 3. Reject malformed packets and compression pointer loops safely.
    assert(parseMdnsResponsePacket({}).empty());
    Bytes loopPkt{0, 0, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0xC0, 0x0C, 0, 12, 0, 1, 0, 0, 0, 10, 0, 0};
    assert(parseMdnsResponsePacket(loopPkt).empty());
}

// ---- iPhone pasteboard content (CopiaGo 1.4.2 rules) ----

XpcValue entryWith(std::optional<std::string_view> data, std::optional<std::uint64_t> size = std::nullopt) {
    XpcValue::Dict e;
    if (data) e.emplace_back("data", XpcValue(Bytes(data->begin(), data->end())));
    if (size) e.emplace_back("size", XpcValue(*size));
    return XpcValue(std::move(e));
}

XpcValue pullReply(std::int64_t change,
                   std::vector<std::pair<std::vector<std::string>, std::vector<std::pair<std::string, XpcValue>>>> items) {
    XpcValue::Array arr;
    for (auto& [types, entries] : items) {
        XpcValue::Array t;
        for (auto& ty : types) t.emplace_back(XpcValue(ty));
        XpcValue::Dict data;
        for (auto& [uti, v] : entries) data.emplace_back(uti, std::move(v));
        XpcValue::Dict item;
        item.emplace_back("types", XpcValue(std::move(t)));
        item.emplace_back("data", XpcValue(std::move(data)));
        arr.emplace_back(XpcValue(std::move(item)));
    }
    XpcValue::Dict meta;
    meta.emplace_back("changeCount", XpcValue(change));
    XpcValue::Dict board;
    board.emplace_back("metadata", XpcValue(std::move(meta)));
    board.emplace_back("items", XpcValue(std::move(arr)));
    XpcValue::Dict root;
    root.emplace_back("command", XpcValue(std::string("PULL_REPLY")));
    root.emplace_back("pasteboard", XpcValue(std::move(board)));
    return XpcValue(std::move(root));
}

// A minimal NSKeyedArchiver-style bplist: an array of ASCII strings.
Bytes bplistOfStrings(const std::vector<std::string>& strings) {
    Bytes out{'b', 'p', 'l', 'i', 's', 't', '0', '0'};
    std::vector<std::uint64_t> offsets;
    offsets.push_back(out.size());
    out.push_back(static_cast<std::uint8_t>(0xA0 | strings.size()));
    for (std::size_t i = 0; i < strings.size(); ++i) out.push_back(static_cast<std::uint8_t>(i + 1));
    for (const auto& s : strings) {
        offsets.push_back(out.size());
        if (s.size() < 15) {
            out.push_back(static_cast<std::uint8_t>(0x50 | s.size()));
        } else {
            out.push_back(0x5F);
            out.push_back(0x10);
            out.push_back(static_cast<std::uint8_t>(s.size()));
        }
        out.insert(out.end(), s.begin(), s.end());
    }
    const std::uint64_t table = out.size();
    for (auto off : offsets) out.push_back(static_cast<std::uint8_t>(off));
    Bytes trailer(32, 0);
    trailer[6] = 1;
    trailer[7] = 1;
    auto be64 = [&](std::size_t at, std::uint64_t v) {
        for (int b = 0; b < 8; ++b) trailer[at + b] = static_cast<std::uint8_t>(v >> (8 * (7 - b)));
    };
    be64(8, offsets.size());
    be64(16, 0);
    be64(24, table);
    out.insert(out.end(), trailer.begin(), trailer.end());
    return out;
}

void testPasteboardContent() {
    const std::string kText = "public.utf8-plain-text";
    // Safari and Shortcuts put the plain text after web or app formats.
    {
        const std::vector<std::string> safari = {"iOS rich content paste pasteboard type", "Apple Web Archive pasteboard type",
                                                 "com.apple.webarchive", "public.html", kText,
                                                 "com.apple.WebKit.custom-pasteboard-data"};
        auto reply = pullReply(7, {{safari, {}}});
        auto pasteboard = parsePasteboardListing(reply);
        assert(pasteboard.ok && !pasteboard.remote && pasteboard.changeId == "7");
        assert(classifyPasteboard(pasteboard) == PasteboardContentKind::text);
        auto content = pullReply(7, {{safari, {}}});
        // Threshold reply: the archive is inline too, the text comes after it.
        auto withData = pullReply(7, {{safari, {}}});
        std::vector<std::pair<std::string, XpcValue>> entries;
        entries.emplace_back("com.apple.webarchive", entryWith("opaque archive"));
        entries.emplace_back(kText, entryWith("标题\n链接 https://example.org/ 😀"));
        auto threshold = pullReply(7, {{safari, std::move(entries)}});
        auto t = takePasteboardText(parsePasteboardListing(threshold));
        assert(t.utf8 == "标题\n链接 https://example.org/ 😀" && !t.pendingSize);
        // A text over the threshold comes back with only its size.
        std::vector<std::pair<std::string, XpcValue>> big;
        big.emplace_back(kText, entryWith(std::nullopt, 300000));
        auto large = takePasteboardText(parsePasteboardListing(pullReply(8, {{safari, std::move(big)}})));
        assert(large.utf8.empty() && large.pendingSize && *large.pendingSize == 300000);
        // Blank text or text with NUL is not synced.
        std::vector<std::pair<std::string, XpcValue>> blank;
        blank.emplace_back(kText, entryWith(" \n\xEF\xBF\xBC"));
        assert(takePasteboardText(parsePasteboardListing(pullReply(9, {{{kText}, std::move(blank)}}))).utf8.empty());
        const std::vector<std::string> shortcut = {"link.contentkit.name", "link.contentkit.itemclass.identifier", kText};
        assert(classifyPasteboard(parsePasteboardListing(pullReply(1, {{shortcut, {}}}))) == PasteboardContentKind::text);
    }
    // Notes keeps text first even with an image; Photos is an image.
    {
        auto notes = pullReply(2, {{{kText, "com.apple.notes.richtext", "public.png"}, {}}});
        assert(classifyPasteboard(parsePasteboardListing(notes)) == PasteboardContentKind::text);
        auto photo = pullReply(3, {{{"public.heic", "public.jpeg"}, {}}});
        assert(classifyPasteboard(parsePasteboardListing(photo)) == PasteboardContentKind::image);
        std::vector<std::pair<std::string, XpcValue>> e;
        e.emplace_back("public.heic", entryWith(std::nullopt, 10));
        e.emplace_back("public.jpeg", entryWith("\xFF\xD8\xFF jpeg"));
        auto img = takePasteboardImage(parsePasteboardListing(pullReply(3, {{{"public.heic", "public.jpeg"}, std::move(e)}})));
        assert(img && img->uti == "public.jpeg" && img->itemIndex == 0 && img->bytes.size() == 8);
        auto empty = pullReply(4, {});
        assert(classifyPasteboard(parsePasteboardListing(empty)) == PasteboardContentKind::empty);
    }
    // A file copied in the Files app: its descriptor names it.
    {
        const auto archive = bplistOfStrings({"$null", "NSURL", "Quarterly report.pdf"});
        std::vector<std::pair<std::string, XpcValue>> e;
        e.emplace_back(std::string(kFileDescriptorType), entryWith(std::string_view(reinterpret_cast<const char*>(archive.data()), archive.size())));
        e.emplace_back("com.adobe.pdf", entryWith(std::nullopt, 1234));
        auto reply = pullReply(5, {{{std::string(kFileDescriptorType), "com.adobe.pdf"}, std::move(e)}});
        auto files = parsePasteboardListing(reply);
        assert(classifyPasteboard(files) == PasteboardContentKind::file);
        assert(pasteboardFileUti(files) == std::optional<std::string>("com.adobe.pdf"));
        assert(pasteboardFileName(files, "com.adobe.pdf") == std::optional<std::string>("Quarterly report.pdf"));
        const auto strings = bplistStrings(archive);
        assert(strings.size() == 3 && strings[2] == "Quarterly report.pdf");
        // The Finder-node form keeps only a file URL.
        const auto node = bplistOfStrings({"$null", "file:///private/var/a/Mon%20Plan.docx"});
        std::vector<std::pair<std::string, XpcValue>> n;
        n.emplace_back(std::string(kFinderNodeType), entryWith(std::string_view(reinterpret_cast<const char*>(node.data()), node.size())));
        auto nodeReply = pullReply(6, {{{std::string(kFinderNodeType), "org.openxmlformats.wordprocessingml.document"}, std::move(n)}});
        assert(pasteboardFileName(parsePasteboardListing(nodeReply), "org.openxmlformats.wordprocessingml.document") ==
               std::optional<std::string>("Mon Plan.docx"));
    }
    // Universal Clipboard content from a Mac is refused by the phone.
    {
        XpcValue::Dict err;
        err.emplace_back("domain", XpcValue(std::string("com.apple.dt.CoreDeviceError")));
        err.emplace_back("code", XpcValue(std::int64_t{26006}));
        XpcValue::Dict root;
        root.emplace_back("error", XpcValue(std::move(err)));
        auto refused = parsePasteboardListing(XpcValue(std::move(root)));
        assert(refused.remote && !refused.ok && classifyPasteboard(refused) == PasteboardContentKind::unsupported);
    }
    // Requests.
    {
        auto pull = buildPasteboardPull(PasteboardPullPolicy::threshold, 1025);
        assert(pull.find("dataPolicy")->find("thresholdData")->find("bytes")->asSigned() == 1025);
        assert(buildPasteboardPull(PasteboardPullPolicy::promiseSecondary).find("dataPolicy")->find("promiseSecondary"));
        auto resolve = buildPasteboardResolve(2, "public.jpeg");
        assert(*resolve.find("command")->asString() == "RESOLVE" && resolve.find("itemIndex")->asSigned() == 2);
        assert(*resolve.find("type")->asString() == "public.jpeg");
        const Bytes png{0x89, 'P', 'N', 'G'};
        auto set = buildPasteboardSetPng(png);
        const auto* item = &(*set.find("items")->asArray())[0];
        assert(*(*item->find("types")->asArray())[0].asString() == "public.png");
        assert(*item->find("data")->find("public.png")->find("data")->asData() == png);
        auto file = buildPasteboardSetFile(png, "com.adobe.pdf");
        assert(*(*(*file.find("items")->asArray())[0].find("types")->asArray())[0].asString() == "com.adobe.pdf");
        XpcValue::Dict data;
        data.emplace_back("command", XpcValue(std::string("DATA")));
        data.emplace_back("data", XpcValue(png));
        assert(resolveReplyData(XpcValue(std::move(data)))->size() == 4);
    }
    // File names and types.
    {
        assert(utiForFileExtension("PDF") == "com.adobe.pdf" && utiForFileExtension("weird") == "public.data");
        assert(fileExtensionForUti("public.zip-archive") == "zip" && fileExtensionForUti("x.y").empty());
        assert(safeWindowsFileName("a/b:c?.txt", "txt") == "a_b_c_.txt");
        assert(safeWindowsFileName("CON.txt", "txt") == "_CON.txt");
        assert(safeWindowsFileName("", "pdf") == "iPhone.pdf");
        assert(safeWindowsFileName("notes", "md") == "notes.md");
        assert(safeWindowsFileName("trailing. ", "txt") == "trailing.txt");
    }
    // History records for clips from the phone.
    {
        assert(iphoneHistorySource("Da ve") == "iphone:%44%61%20%76%65");
        assert(iphoneHistorySource("") == "iphone:%69%50%68%6f%6e%65");
        const std::string text = "中";
        auto p = iphoneHistoryPayload(&text, nullptr, nullptr);
        assert(p && p->contains(dk::ClipboardFormatId::unicodeText));
        const std::wstring file = L"C:\\x.pdf";
        auto f = iphoneHistoryPayload(nullptr, nullptr, &file);
        assert(f && f->contains(dk::ClipboardFormatId::fileDrop));
        assert(!iphoneHistoryPayload(nullptr, nullptr, nullptr));
        // A photo over the 16 MiB portable limit as PNG still goes to history,
        // as one local-only "PNG" format; smaller pictures stay portable.
        std::vector<std::uint8_t> small{137, 80, 78, 71, 13, 10, 26, 10, 1, 2, 3};
        auto portable = iphoneHistoryItem(nullptr, &small, nullptr);
        assert(portable && portable->named.empty() && portable->payload.contains(dk::ClipboardFormatId::png));
        std::vector<std::uint8_t> photo(dk::ClipboardPayload::maxBytes + 1, 9);
        auto large = iphoneHistoryItem(nullptr, &photo, nullptr);
        assert(large && large->payload.empty() && large->named.size() == 1 &&
               large->named.front().name == "PNG" && large->named.front().bytes == photo);
        auto words = iphoneHistoryItem(&text, nullptr, nullptr);
        assert(words && words->named.empty() && words->payload.contains(dk::ClipboardFormatId::unicodeText));
        assert(!iphoneHistoryItem(nullptr, nullptr, nullptr));
    }
}

// WIC round trip: a 2x1 DIB becomes a PNG and back.
void testImageTranscode() {
    Bytes dib(sizeof(BITMAPINFOHEADER) + 8, 0);
    BITMAPINFOHEADER bih{};
    bih.biSize = sizeof(bih);
    bih.biWidth = 2;
    bih.biHeight = 1;
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;
    std::memcpy(dib.data(), &bih, sizeof(bih));
    const std::uint8_t px[8] = {0, 0, 255, 255, 255, 0, 0, 255}; // red, blue (BGRA)
    std::memcpy(dib.data() + sizeof(bih), px, 8);
    auto png = pngFromDib(dib);
    assert(png && sniffImageContainer(*png) == ImageContainer::png);
    auto back = transcodeImageForClipboard(*png);
    assert(back && back->width == 2 && back->height == 1 && back->png == *png);
    assert(back->dib.size() == sizeof(BITMAPINFOHEADER) + 8);
    const auto* bgra = back->dib.data() + sizeof(BITMAPINFOHEADER);
    assert(bgra[2] == 255 && bgra[0] == 0 && bgra[4] == 255 && bgra[6] == 0);
    const Bytes jpegMagic{0xFF, 0xD8, 0xFF, 0xE0};
    assert(sniffImageContainer(jpegMagic) == ImageContainer::jpeg);
    const Bytes heic{0, 0, 0, 24, 'f', 't', 'y', 'p', 'h', 'e', 'i', 'c'};
    assert(sniffImageContainer(heic) == ImageContainer::heif);
    assert(!transcodeImageForClipboard(Bytes{1, 2, 3}));
}

SOCKET listenLoopback(std::uint16_t& port) {
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    assert(s != INVALID_SOCKET);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = 0;
    assert(::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0);
    assert(::listen(s, 8) == 0);
    int len = sizeof(a);
    assert(::getsockname(s, reinterpret_cast<sockaddr*>(&a), &len) == 0);
    port = ntohs(a.sin_port);
    return s;
}

std::uint16_t closedLoopbackPort() {
    std::uint16_t port = 0;
    SOCKET s = listenLoopback(port);
    ::closesocket(s);
    return port;
}

IPhoneEndpoint loopbackEndpoint(std::uint16_t port) {
    auto ep = parseIPhoneEndpoint("127.0.0.1:" + std::to_string(port), port);
    assert(ep);
    return *ep;
}

void testStaggeredDialer() {
    WSADATA wsa{};
    assert(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    StaggeredTcpDialer::Options fast;
    fast.staggerMs = 50;
    fast.perEndpointMs = 400;
    fast.totalMs = 1500;

    // A refused address does not hold up the next one; the listener wins.
    {
        std::uint16_t openPort = 0;
        SOCKET listener = listenLoopback(openPort);
        StaggeredTcpDialer dialer(nullptr, fast);
        dialer.add(loopbackEndpoint(closedLoopbackPort()));
        dialer.add(loopbackEndpoint(openPort));
        dialer.add(loopbackEndpoint(openPort)); // duplicate is ignored
        dialer.finishAdding();
        const auto started = std::chrono::steady_clock::now();
        auto c = dialer.next();
        assert(c && c->stream && c->endpoint.port == openPort);
        assert(std::chrono::steady_clock::now() - started < std::chrono::milliseconds(1200));
        assert(dialer.stats().added == 2);
        assert(!dialer.next()); // nothing left
        ::closesocket(listener);
    }

    // Addresses that arrive later (discovery still running) are still dialed.
    {
        std::uint16_t openPort = 0;
        SOCKET listener = listenLoopback(openPort);
        StaggeredTcpDialer dialer(nullptr, fast);
        std::thread late([&] {
            Sleep(120);
            dialer.add(loopbackEndpoint(openPort));
            dialer.finishAdding();
        });
        auto c = dialer.next();
        late.join();
        assert(c && c->endpoint.port == openPort);
        ::closesocket(listener);
    }

    // Every address refused: next() ends without waiting for the deadline.
    {
        StaggeredTcpDialer dialer(nullptr, fast);
        dialer.add(loopbackEndpoint(closedLoopbackPort()));
        dialer.finishAdding();
        const auto started = std::chrono::steady_clock::now();
        assert(!dialer.next());
        assert(std::chrono::steady_clock::now() - started < std::chrono::milliseconds(1400));
        assert(dialer.stats().connected == 0 && dialer.stats().dialed == 1);
    }

    // No address at all and discovery done: empty at once.
    {
        StaggeredTcpDialer dialer(nullptr, fast);
        dialer.finishAdding();
        assert(!dialer.next());
        assert(dialer.stats().added == 0);
    }

    // Cancellation stops a dial that would otherwise wait for more addresses.
    {
        std::atomic_bool cancel{false};
        StaggeredTcpDialer dialer(&cancel, fast);
        std::thread stopper([&] { Sleep(100); cancel.store(true); });
        assert(!dialer.next());
        stopper.join();
    }
    WSACleanup();
}

} // namespace

int main() {
    testParseNotificationPlist();
    testPullRequestEncoding();
    testPullReplyParsing();
    testSetRequestRoundTrip();
    testPhase1HelpersAndState();
    testMdnsQueryAndResponseParsing();
    testStaggeredDialer();
    testPasteboardContent();
    testImageTranscode();
    std::cout << "apple_iphone_clipboard_test PASSED\n";
    return 0;
}
