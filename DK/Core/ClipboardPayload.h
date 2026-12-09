#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <string_view>
#include <utility>
#include <vector>

namespace dk {

enum class ClipboardFormatId : std::uint8_t {
    unicodeText = 1,
    ansiText = 2,
    richText = 3,
    html = 4,
    png = 5,
    dib = 6,
    dibV5 = 7,
    fileDrop = 8,
    windowsLocale = 9
};

enum class ClipboardDataEncoding : std::uint8_t {
    utf8,
    utf16LittleEndian,
    legacyCodePage,
    rtf,
    htmlClipboard,
    png,
    dib,
    dibV5,
    fileDrop,
    windowsLocale
};

struct ClipboardFormatDescriptor {
    ClipboardFormatId id;
    std::string_view stableName;
    std::string_view mediaType;
    bool textual;
};

inline constexpr std::array<ClipboardFormatDescriptor, 9> clipboardFormatDescriptors{{
    {ClipboardFormatId::unicodeText, "text.unicode", "text/plain", true},
    {ClipboardFormatId::ansiText, "text.ansi", "text/plain", true},
    {ClipboardFormatId::richText, "text.rtf", "text/rtf", true},
    {ClipboardFormatId::html, "text.html", "text/html", true},
    {ClipboardFormatId::png, "image.png", "image/png", false},
    {ClipboardFormatId::dib, "image.dib", "image/bmp", false},
    {ClipboardFormatId::dibV5, "image.dibv5", "image/bmp", false},
    {ClipboardFormatId::fileDrop, "files.drop", "application/x-daste-file-drop", false},
    {ClipboardFormatId::windowsLocale, "text.windows-locale", "application/x-daste-windows-locale", false}
}};

inline const ClipboardFormatDescriptor* clipboardFormatDescriptor(ClipboardFormatId id) noexcept {
    for (const auto& descriptor : clipboardFormatDescriptors)
        if (descriptor.id == id) return &descriptor;
    return nullptr;
}

inline const ClipboardFormatDescriptor* clipboardFormatDescriptor(std::string_view stableName) noexcept {
    for (const auto& descriptor : clipboardFormatDescriptors)
        if (descriptor.stableName == stableName) return &descriptor;
    return nullptr;
}

inline ClipboardDataEncoding defaultClipboardEncoding(ClipboardFormatId id) noexcept {
    switch (id) {
    case ClipboardFormatId::unicodeText: return ClipboardDataEncoding::utf16LittleEndian;
    case ClipboardFormatId::ansiText: return ClipboardDataEncoding::legacyCodePage;
    case ClipboardFormatId::richText: return ClipboardDataEncoding::rtf;
    case ClipboardFormatId::html: return ClipboardDataEncoding::htmlClipboard;
    case ClipboardFormatId::png: return ClipboardDataEncoding::png;
    case ClipboardFormatId::dib: return ClipboardDataEncoding::dib;
    case ClipboardFormatId::dibV5: return ClipboardDataEncoding::dibV5;
    case ClipboardFormatId::fileDrop: return ClipboardDataEncoding::fileDrop;
    case ClipboardFormatId::windowsLocale: return ClipboardDataEncoding::windowsLocale;
    }
    return ClipboardDataEncoding::utf8;
}

enum class ClipboardPayloadStatus : std::uint8_t {
    ok,
    unsupportedFormat,
    emptyData,
    invalidBuffer,
    invalidMetadata,
    duplicateFormat,
    tooManyFormats,
    tooLarge,
    allocationFailure
};

struct ClipboardFormatData {
    ClipboardFormatId format;
    ClipboardDataEncoding encoding;
    std::uint32_t codePage;
    std::vector<std::uint8_t> bytes;

    bool operator==(const ClipboardFormatData& other) const noexcept {
        return format == other.format && encoding == other.encoding &&
               codePage == other.codePage && bytes == other.bytes;
    }
};

// Owns copied bytes only. No OS handles, OLE objects, pointers or file paths
// cross this boundary. Native adapters translate formats to stable IDs and
// preserve the source encoding until an explicit conversion is requested.
class ClipboardPayload {
public:
    ClipboardPayload() = default;
    ClipboardPayload(const ClipboardPayload&) = default;
    ClipboardPayload& operator=(const ClipboardPayload&) = default;
    ClipboardPayload(ClipboardPayload&& other) noexcept
        : formats_(std::move(other.formats_)), totalBytes_(other.totalBytes_) {
        other.clear();
    }
    ClipboardPayload& operator=(ClipboardPayload&& other) noexcept {
        if (this != &other) {
            formats_ = std::move(other.formats_);
            totalBytes_ = other.totalBytes_;
            other.clear();
        }
        return *this;
    }

    static constexpr std::size_t maxFormats = 16;
    static constexpr std::size_t maxBytes = 16u * 1024u * 1024u;

    ClipboardPayloadStatus add(ClipboardFormatId format, std::vector<std::uint8_t>&& bytes) {
        return add(format, std::move(bytes), defaultClipboardEncoding(format), 0);
    }

    ClipboardPayloadStatus add(ClipboardFormatId format, std::vector<std::uint8_t>&& bytes,
                               ClipboardDataEncoding encoding, std::uint32_t codePage = 0) {
        if (!clipboardFormatDescriptor(format)) return ClipboardPayloadStatus::unsupportedFormat;
        if (bytes.empty()) return ClipboardPayloadStatus::emptyData;
        if (!encodingCompatible(format, encoding) ||
            (encoding != ClipboardDataEncoding::legacyCodePage && codePage != 0))
            return ClipboardPayloadStatus::invalidMetadata;
        if (contains(format)) return ClipboardPayloadStatus::duplicateFormat;
        if (formats_.size() >= maxFormats) return ClipboardPayloadStatus::tooManyFormats;
        if (bytes.size() > maxBytes || totalBytes_ > maxBytes - bytes.size())
            return ClipboardPayloadStatus::tooLarge;
        const auto size = bytes.size();
        try {
            formats_.push_back({format, encoding, codePage, std::move(bytes)});
        } catch (const std::bad_alloc&) {
            return ClipboardPayloadStatus::allocationFailure;
        }
        totalBytes_ += size;
        return ClipboardPayloadStatus::ok;
    }

    ClipboardPayloadStatus addCopy(ClipboardFormatId format, const std::uint8_t* data, std::size_t size) {
        return addCopy(format, data, size, defaultClipboardEncoding(format), 0);
    }

    ClipboardPayloadStatus addCopy(ClipboardFormatId format, const std::uint8_t* data, std::size_t size,
                                   ClipboardDataEncoding encoding, std::uint32_t codePage = 0) {
        if (size == 0) return ClipboardPayloadStatus::emptyData;
        if (data == nullptr) return ClipboardPayloadStatus::invalidBuffer;
        if (!clipboardFormatDescriptor(format)) return ClipboardPayloadStatus::unsupportedFormat;
        if (!encodingCompatible(format, encoding) ||
            (encoding != ClipboardDataEncoding::legacyCodePage && codePage != 0))
            return ClipboardPayloadStatus::invalidMetadata;
        if (contains(format)) return ClipboardPayloadStatus::duplicateFormat;
        if (formats_.size() >= maxFormats) return ClipboardPayloadStatus::tooManyFormats;
        if (size > maxBytes || totalBytes_ > maxBytes - size) return ClipboardPayloadStatus::tooLarge;
        try {
            std::vector<std::uint8_t> copy(data, data + size);
            return add(format, std::move(copy), encoding, codePage);
        } catch (const std::bad_alloc&) {
            return ClipboardPayloadStatus::allocationFailure;
        }
    }

    bool remove(ClipboardFormatId format) noexcept {
        for (auto it = formats_.begin(); it != formats_.end(); ++it) {
            if (it->format == format) {
                totalBytes_ -= it->bytes.size();
                formats_.erase(it);
                return true;
            }
        }
        return false;
    }

    void clear() noexcept {
        formats_.clear();
        totalBytes_ = 0;
    }

    bool contains(ClipboardFormatId format) const noexcept { return find(format) != nullptr; }

    const ClipboardFormatData* find(ClipboardFormatId format) const noexcept {
        for (const auto& item : formats_)
            if (item.format == format) return &item;
        return nullptr;
    }

    const std::vector<ClipboardFormatData>& formats() const noexcept { return formats_; }
    std::size_t formatCount() const noexcept { return formats_.size(); }
    std::size_t totalBytes() const noexcept { return totalBytes_; }
    bool empty() const noexcept { return formats_.empty(); }

    bool operator==(const ClipboardPayload& other) const noexcept {
        return totalBytes_ == other.totalBytes_ && formats_ == other.formats_;
    }

    bool valid() const noexcept {
        if (formats_.size() > maxFormats || totalBytes_ > maxBytes) return false;
        std::size_t measured = 0;
        for (std::size_t i = 0; i < formats_.size(); ++i) {
            const auto& item = formats_[i];
            if (!clipboardFormatDescriptor(item.format) || item.bytes.empty() ||
                item.bytes.size() > maxBytes || !encodingCompatible(item.format, item.encoding) ||
                (item.encoding != ClipboardDataEncoding::legacyCodePage && item.codePage != 0))
                return false;
            if (measured > maxBytes - item.bytes.size()) return false;
            measured += item.bytes.size();
            for (std::size_t j = 0; j < i; ++j)
                if (formats_[j].format == item.format) return false;
        }
        return measured == totalBytes_;
    }

private:
    static bool encodingCompatible(ClipboardFormatId format, ClipboardDataEncoding encoding) noexcept {
        switch (format) {
        case ClipboardFormatId::unicodeText:
            return encoding == ClipboardDataEncoding::utf8 || encoding == ClipboardDataEncoding::utf16LittleEndian;
        case ClipboardFormatId::ansiText:
            return encoding == ClipboardDataEncoding::utf8 || encoding == ClipboardDataEncoding::legacyCodePage;
        case ClipboardFormatId::richText:
            return encoding == ClipboardDataEncoding::rtf;
        case ClipboardFormatId::html:
            return encoding == ClipboardDataEncoding::utf8 || encoding == ClipboardDataEncoding::htmlClipboard;
        case ClipboardFormatId::png:
            return encoding == ClipboardDataEncoding::png;
        case ClipboardFormatId::dib:
            return encoding == ClipboardDataEncoding::dib;
        case ClipboardFormatId::dibV5:
            return encoding == ClipboardDataEncoding::dibV5;
        case ClipboardFormatId::fileDrop:
            return encoding == ClipboardDataEncoding::fileDrop;
        case ClipboardFormatId::windowsLocale:
            return encoding == ClipboardDataEncoding::windowsLocale;
        }
        return false;
    }

    std::vector<ClipboardFormatData> formats_;
    std::size_t totalBytes_ = 0;
};

} // namespace dk
