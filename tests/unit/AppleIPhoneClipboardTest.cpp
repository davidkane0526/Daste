#include "WindowsIPhoneClipboard.h"
#include "WindowsIPhoneProbe.h"
#include "AppleRemoteXpc.h"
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
        svc.setSendEnabled(false);
        svc.setReceiveEnabled(false);
        snap = svc.snapshot();
        assert(!snap.sendEnabled && !snap.receiveEnabled);
        assert(!snap.recentDiagnostics.empty());
    }

    // 6. Non-invasive local environment probe does not crash or touch hardware.
    (void)probeIPhoneEnvironment();
}

} // namespace

int main() {
    testParseNotificationPlist();
    testPullRequestEncoding();
    testPullReplyParsing();
    testSetRequestRoundTrip();
    testPhase1HelpersAndState();
    std::cout << "apple_iphone_clipboard_test PASSED\n";
    return 0;
}
