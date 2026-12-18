#include "WindowsIPhoneClipboard.h"
#include "WindowsIPhoneProbe.h"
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
        assert(!d1.stopCoordinator && d1.phase == Phase::backoff && d1.nextWaitMs == 1000 && d1.nextBackoffMs == 2000 && d1.nextMissCount == 1);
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

} // namespace

int main() {
    testParseNotificationPlist();
    testPullRequestEncoding();
    testPullReplyParsing();
    testSetRequestRoundTrip();
    testPhase1HelpersAndState();
    testMdnsQueryAndResponseParsing();
    std::cout << "apple_iphone_clipboard_test PASSED\n";
    return 0;
}
