#include "ClipboardPayload.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <utility>
#include <vector>

int main() {
    using namespace dk;

    static_assert(ClipboardPayload::maxBytes == 16u * 1024u * 1024u);
    assert(clipboardFormatDescriptors.size() == 9);
    assert(clipboardFormatDescriptor(ClipboardFormatId::unicodeText)->mediaType == "text/plain");
    assert(clipboardFormatDescriptor("image.png")->id == ClipboardFormatId::png);
    assert(clipboardFormatDescriptor("files.drop")->id == ClipboardFormatId::fileDrop);
    assert(clipboardFormatDescriptor("file.path") == nullptr);

    ClipboardPayload payload;
    std::vector<std::uint8_t> text{65, 0, 0, 0};
    assert(payload.add(ClipboardFormatId::unicodeText, std::move(text)) == ClipboardPayloadStatus::ok);
    assert(payload.contains(ClipboardFormatId::unicodeText));
    assert(payload.totalBytes() == 4 && payload.formatCount() == 1 && payload.valid());
    assert(payload.find(ClipboardFormatId::unicodeText)->encoding == ClipboardDataEncoding::utf16LittleEndian);

    std::vector<std::uint8_t> duplicate{9, 8};
    assert(payload.add(ClipboardFormatId::unicodeText, std::move(duplicate)) == ClipboardPayloadStatus::duplicateFormat);
    assert(duplicate.size() == 2);
    assert(payload.add(ClipboardFormatId::png, std::vector<std::uint8_t>{}) == ClipboardPayloadStatus::emptyData);
    assert(payload.add(static_cast<ClipboardFormatId>(255), std::vector<std::uint8_t>{1}) == ClipboardPayloadStatus::unsupportedFormat);

    const std::uint8_t html[]{60, 104, 49, 62};
    assert(payload.addCopy(ClipboardFormatId::html, html, sizeof(html), ClipboardDataEncoding::utf8) == ClipboardPayloadStatus::ok);
    assert(payload.find(ClipboardFormatId::html)->bytes.size() == sizeof(html));
    assert(payload.addCopy(ClipboardFormatId::png, nullptr, 1, ClipboardDataEncoding::png) == ClipboardPayloadStatus::invalidBuffer);
    assert(payload.add(ClipboardFormatId::ansiText, std::vector<std::uint8_t>{65}, ClipboardDataEncoding::legacyCodePage, 1252) == ClipboardPayloadStatus::ok);
    assert(payload.find(ClipboardFormatId::ansiText)->codePage == 1252);
    assert(payload.add(ClipboardFormatId::richText, std::vector<std::uint8_t>{65}, ClipboardDataEncoding::utf8) == ClipboardPayloadStatus::invalidMetadata);
    assert(payload.add(ClipboardFormatId::unicodeText, std::vector<std::uint8_t>{65}, ClipboardDataEncoding::utf8, 1252) == ClipboardPayloadStatus::invalidMetadata);

    const auto before = payload.find(ClipboardFormatId::html)->bytes;
    auto mutableSource = std::vector<std::uint8_t>{1, 2, 3};
    assert(payload.addCopy(ClipboardFormatId::png, mutableSource.data(), mutableSource.size()) == ClipboardPayloadStatus::ok);
    mutableSource[0] = 99;
    assert(payload.find(ClipboardFormatId::png)->bytes[0] == 1);
    assert(payload.find(ClipboardFormatId::html)->bytes == before);

    assert(payload.remove(ClipboardFormatId::unicodeText));
    assert(payload.totalBytes() == sizeof(html) + 1 + 3 && payload.valid());
    assert(!payload.remove(ClipboardFormatId::unicodeText));
    payload.clear();
    assert(payload.empty() && payload.totalBytes() == 0 && payload.valid());

    ClipboardPayload exact;
    std::vector<std::uint8_t> max(ClipboardPayload::maxBytes, 7);
    assert(exact.add(ClipboardFormatId::png, std::move(max)) == ClipboardPayloadStatus::ok);
    assert(exact.totalBytes() == ClipboardPayload::maxBytes && exact.valid());
    std::vector<std::uint8_t> rejected{1};
    assert(exact.add(ClipboardFormatId::dib, std::move(rejected)) == ClipboardPayloadStatus::tooLarge);
    assert(rejected.size() == 1);

    ClipboardPayload aggregate;
    std::vector<std::uint8_t> a(ClipboardPayload::maxBytes / 2, 1);
    std::vector<std::uint8_t> b(ClipboardPayload::maxBytes / 2, 2);
    assert(aggregate.add(ClipboardFormatId::unicodeText, std::move(a)) == ClipboardPayloadStatus::ok);
    assert(aggregate.add(ClipboardFormatId::ansiText, std::move(b)) == ClipboardPayloadStatus::ok);
    assert(aggregate.add(ClipboardFormatId::richText, std::vector<std::uint8_t>{1}) == ClipboardPayloadStatus::tooLarge);
    assert(aggregate.valid());

    ClipboardPayload allFormats;
    const std::array<ClipboardFormatId, 8> ids{{
        ClipboardFormatId::unicodeText, ClipboardFormatId::ansiText, ClipboardFormatId::richText,
        ClipboardFormatId::html, ClipboardFormatId::png, ClipboardFormatId::dib, ClipboardFormatId::dibV5, ClipboardFormatId::fileDrop}};
    for (const auto id : ids)
        assert(allFormats.add(id, std::vector<std::uint8_t>{1, 2}) == ClipboardPayloadStatus::ok);
    assert(allFormats.formatCount() == ids.size() && allFormats.valid());
    ClipboardPayload moved(std::move(allFormats));
    assert(moved.valid() && moved.formatCount() == ids.size());
    assert(allFormats.valid() && allFormats.empty() && allFormats.totalBytes() == 0);
    allFormats = std::move(moved);
    assert(allFormats.valid() && allFormats.formatCount() == ids.size());
    assert(moved.valid() && moved.empty() && moved.totalBytes() == 0);
}
