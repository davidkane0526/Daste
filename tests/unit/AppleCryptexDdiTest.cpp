#include "AppleCryptexDdi.h"
#include "AppleCrypto.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace dk::sync::apple;

namespace {

void testPinnedAssetTableAndCacheCheck() {
    const auto assets = pinnedCryptexDdiAssets();
    assert(assets.size() == 5);
    for (const auto& a : assets) {
        assert(a.fileName != nullptr && a.byteSize > 0);
        assert(a.sha256Hex != nullptr && std::string_view(a.sha256Hex).size() == 64);
        for (char c : std::string_view(a.sha256Hex)) {
            assert((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
        }
    }

    const auto mirrors = pinnedCryptexDdiMirrorBases();
    assert(!mirrors.empty());
    for (const wchar_t* base : mirrors) {
        assert(base != nullptr);
        const std::wstring_view sv(base);
        assert(sv.starts_with(L"https://"));
        assert(sv.find(L"dcec53989fa57695c2b3d3e11c2585f4735b2fef") != std::wstring_view::npos);
        assert(sv.ends_with(L"/PersonalizedImages/Xcode_iOS_DDI_Cryptex/"));
        assert(sv.find(L"/Restore/") == std::wstring_view::npos);
    }

    const auto tmpDir = std::filesystem::temp_directory_path() / L"daste_cryptex_ddi_test";
    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);
    assert(!isCryptexDdiCacheValid(tmpDir));

    std::filesystem::create_directories(tmpDir, ec);
    for (const auto& a : assets) {
        std::ofstream f(tmpDir / a.fileName, std::ios::binary | std::ios::trunc);
        f << "tampered";
    }
    assert(!isCryptexDdiCacheValid(tmpDir));
    std::filesystem::remove_all(tmpDir, ec);
}

void testXmlPlistRoundTrip() {
    const std::string xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "  <!-- comment ignored -->\n"
        "  <key>FlagTrue</key><true/>\n"
        "  <key>FlagFalse</key><false/>\n"
        "  <key>Uint</key><integer>65296</integer>\n"
        "  <key>Neg</key><integer>-7</integer>\n"
        "  <key>Escaped</key><string>A&amp;B&lt;C</string>\n"
        "  <key>EmptyStr</key><string/>\n"
        "  <key>EmptyData</key><data/>\n"
        "  <key>Blob</key><data>\n  AAEC\n  AwQ=\n  </data>\n"
        "  <key>List</key><array><string>one</string><integer>2</integer></array>\n"
        "</dict>\n"
        "</plist>\n";

    const auto parsed = parseXmlPlistDoc(xml);
    assert(parsed.has_value());
    assert(*parsed->find("FlagTrue")->asBool() == true);
    assert(*parsed->find("FlagFalse")->asBool() == false);
    assert(parsed->find("Uint")->asUnsigned() == 65296ULL);
    assert(parsed->find("Neg")->asSigned() == -7);
    assert(*parsed->find("Escaped")->asString() == "A&B<C");
    assert(parsed->find("EmptyStr")->asString()->empty());
    assert(parsed->find("EmptyData")->asData()->empty());
    assert((*parsed->find("Blob")->asData() == Bytes{0, 1, 2, 3, 4}));
    const auto* list = parsed->find("List")->asArray();
    assert(list && list->size() == 2 && *(*list)[0].asString() == "one" && (*list)[1].asUnsigned() == 2ULL);

    const auto rtXml = serializeXmlPlistDoc(*parsed);
    const auto rtParsed = parseXmlPlistDoc(rtXml);
    assert(rtParsed.has_value());
    assert(*rtParsed->find("Escaped")->asString() == "A&B<C");
    assert((*rtParsed->find("Blob")->asData() == Bytes{0, 1, 2, 3, 4}));
}

void testManifestTssRequestAndResponse() {
    const std::string sampleManifest =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "  <key>BuildIdentities</key>\n"
        "  <array>\n"
        "    <dict>\n"
        "      <key>Info</key><dict><key>Variant</key><string>Customer Erase Install</string></dict>\n"
        "    </dict>\n"
        "    <dict>\n"
        "      <key>Cryptex1,ChipID</key><string>0xFF10</string>\n"
        "      <key>Cryptex1,ProductClass</key><string>0xF2</string>\n"
        "      <key>Cryptex1,Type</key><integer>3</integer>\n"
        "      <key>Cryptex1,SubType</key><integer>2</integer>\n"
        "      <key>Cryptex1,UseProductClass</key><true/>\n"
        "      <key>Cryptex1,NonceDomain</key><integer>4</integer>\n"
        "      <key>Cryptex1,Version</key><string>39.999.999.0.0,0</string>\n"
        "      <key>Cryptex1,PreauthorizationVersion</key><string>39.999.999.0.0,0</string>\n"
        "      <key>Info</key><dict><key>Variant</key><string>iOS Customer Developer Disk Image Cryptex</string></dict>\n"
        "      <key>Manifest</key>\n"
        "      <dict>\n"
        "        <key>Cryptex1,GenericDmg</key>\n"
        "        <dict>\n"
        "          <key>Digest</key><data>AQIDBA==</data>\n"
        "          <key>Info</key><dict><key>Path</key><string>Image.dmg</string><key>Personalize</key><true/></dict>\n"
        "        </dict>\n"
        "        <key>Cryptex1,Static</key>\n"
        "        <dict>\n"
        "          <key>Digest</key><data>AAAA</data>\n"
        "          <key>Info</key><dict><key>Personalize</key><false/></dict>\n"
        "        </dict>\n"
        "      </dict>\n"
        "    </dict>\n"
        "  </array>\n"
        "</dict>\n"
        "</plist>\n";

    const auto manifest = parseXmlPlistDoc(sampleManifest);
    assert(manifest.has_value());
    const auto* id = selectCryptexBuildIdentity(*manifest);
    assert(id != nullptr);

    // Nonce unwrapping: 2 lead bytes + 4-byte nonce + LE uint32 length(4).
    const Bytes rawBlob{0x01, 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0x04, 0x00, 0x00, 0x00};
    const auto nonce = unwrapCryptexNonce(rawBlob);
    assert(nonce.has_value() && (*nonce == Bytes{0xAA, 0xBB, 0xCC, 0xDD}));
    assert(!unwrapCryptexNonce(Bytes{1, 2, 3}).has_value());
    assert(!unwrapCryptexNonce(Bytes{1, 2, 3, 4, 99, 0, 0, 0}).has_value());

    XpcValue::Dict chipDict;
    chipDict.emplace_back("img4_chip_chip", std::uint64_t{0x8130});
    chipDict.emplace_back("img4_chip_ecid", std::uint64_t{0x0102030405060708ULL});
    chipDict.emplace_back("img4_chip_cpro", true);
    const XpcValue chipVal(std::move(chipDict));

    const auto udid = buildCryptex1Udid(chipVal);
    assert(udid.has_value() && udid->size() == 16);
    assert((*udid)[6] == 0x81 && (*udid)[7] == 0x30);
    assert((*udid)[8] == 0x01 && (*udid)[15] == 0x08);

    const auto tssXml = buildCryptex1TssRequestXml(*id, chipVal, *nonce, "11111111-2222-4333-8444-555555555555");
    assert(tssXml.has_value());
    const auto reqDoc = parseXmlPlistDoc(*tssXml);
    assert(reqDoc.has_value());
    assert(*reqDoc->find("@Cryptex1,Ticket")->asBool() == true);
    assert(reqDoc->find("Cryptex1,ChipID")->asUnsigned() == 65296ULL);
    assert(reqDoc->find("Cryptex1,ProductClass")->asUnsigned() == 242ULL);
    assert(reqDoc->find("Cryptex1,GenericDmg") != nullptr);
    assert(*reqDoc->find("Cryptex1,GenericDmg")->find("Digest")->asData() == (Bytes{1, 2, 3, 4}));
    assert(reqDoc->find("Cryptex1,Static") == nullptr);

    // Parse Apple TSS success response
    const std::string tssResp =
        "STATUS=0&MESSAGE=SUCCESS&REQUEST_STRING=<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<plist version=\"1.0\"><dict>"
        "<key>Cryptex1,Ticket</key><data>3q2+7w==</data>"
        "</dict></plist>";
    const auto ticket = parseTssTicketResponse(tssResp);
    assert(ticket.has_value() && (*ticket == Bytes{0xDE, 0xAD, 0xBE, 0xEF}));

    const std::string tssErr = "STATUS=94&MESSAGE=This device isn't eligible for the requested build.";
    assert(!parseTssTicketResponse(tssErr).has_value());
}

} // namespace

int main() {
    testPinnedAssetTableAndCacheCheck();
    testXmlPlistRoundTrip();
    testManifestTssRequestAndResponse();
    std::cout << "apple_cryptex_ddi_test PASSED\n";
    return 0;
}
