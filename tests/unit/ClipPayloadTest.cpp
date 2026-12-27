#include "ClipPayload.h"
#include <cassert>
#include <cstdint>
#include <utility>
#include <vector>

int main() {
    using namespace dk;
    ClipboardPayload input;
    assert(input.add(ClipboardFormatId::unicodeText, std::vector<std::uint8_t>{65, 0, 0, 0}) == ClipboardPayloadStatus::ok);
    assert(input.add(ClipboardFormatId::ansiText, std::vector<std::uint8_t>{65, 66}, ClipboardDataEncoding::legacyCodePage, 1252) == ClipboardPayloadStatus::ok);
    assert(input.add(ClipboardFormatId::richText, std::vector<std::uint8_t>{123, 92, 114, 116, 102, 49, 125}) == ClipboardPayloadStatus::ok);
    assert(input.add(ClipboardFormatId::html, std::vector<std::uint8_t>{60, 104, 49, 62}, ClipboardDataEncoding::utf8) == ClipboardPayloadStatus::ok);
    assert(input.add(ClipboardFormatId::png, std::vector<std::uint8_t>{1, 2, 3}) == ClipboardPayloadStatus::ok);
    assert(input.add(ClipboardFormatId::dib, std::vector<std::uint8_t>{4, 5}) == ClipboardPayloadStatus::ok);
    assert(input.add(ClipboardFormatId::dibV5, std::vector<std::uint8_t>{6, 7}) == ClipboardPayloadStatus::ok);

    auto encoded = dk::sync::encodeClip(input);
    assert(encoded && encoded->size() < dk::sync::payloadLimit);
    const auto predicted = dk::sync::encodedClipSize(input);
    assert(predicted && *predicted == encoded->size());
    assert((*encoded)[0] == 'D' && (*encoded)[1] == 'C' && (*encoded)[2] == 'P' && (*encoded)[3] == '1');
    auto decoded = dk::sync::decodeClip(*encoded);
    assert(decoded && *decoded == input);

    for (std::size_t i = 0; i < encoded->size(); ++i) {
        std::vector<std::uint8_t> truncated(encoded->begin(), encoded->begin() + static_cast<std::ptrdiff_t>(i));
        assert(!dk::sync::decodeClip(truncated));
    }

    auto bad = *encoded;
    bad[0] = 'X'; assert(!dk::sync::decodeClip(bad));
    bad = *encoded; bad[7] = 0; assert(!dk::sync::decodeClip(bad));
    bad = *encoded; bad[7] = 17; assert(!dk::sync::decodeClip(bad));
    bad = *encoded; bad[8] = 255; assert(!dk::sync::decodeClip(bad));
    bad = *encoded; bad[9] = 255; assert(!dk::sync::decodeClip(bad));
    bad = *encoded; bad[13] = 1; assert(!dk::sync::decodeClip(bad));
    bad = *encoded; bad[17] = 0; assert(!dk::sync::decodeClip(bad));
    bad = *encoded; bad.push_back(0); assert(!dk::sync::decodeClip(bad));

    const std::size_t secondItem = 8 + 10 + 4;
    bad = *encoded;
    bad[secondItem] = bad[8];
    assert(!dk::sync::decodeClip(bad));

    std::vector<std::uint8_t> huge(dk::sync::payloadLimit + 1, 1);
    assert(!dk::sync::decodeClip(huge));

    ClipboardPayload maximum;
    std::vector<std::uint8_t> exact(ClipboardPayload::maxBytes, 7);
    assert(maximum.add(ClipboardFormatId::png, std::move(exact)) == ClipboardPayloadStatus::ok);
    assert(!dk::sync::encodeClip(maximum));
    assert(!dk::sync::encodedClipSize(maximum));
    assert(!dk::sync::encodeClip(ClipboardPayload{}));
    assert(!dk::sync::encodedClipSize(ClipboardPayload{}));
}
