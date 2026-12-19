#pragma once
#include "../Sync/AppleRemoteXpc.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// What the iPhone pasteboard holds, read from CoreDevice pasteboardservice
// PULL replies. Pure parsing and classification, no I/O. The rules follow
// CopiaGo 1.4.2 (github.com/xgod1862/CopiaGo, copiago-device/src/pasteboard/
// content.rs, content/text.rs, file_offer.rs; GPL-3.0, (c) CopiaGo authors),
// rewritten in C++ for Daste.
namespace dk::win32 {

enum class PasteboardPullPolicy { allPromised, promiseSecondary, allResolved, threshold };

sync::apple::XpcValue buildPasteboardPull(PasteboardPullPolicy policy, std::int64_t thresholdBytes = 0);
// RESOLVE asks the phone for one representation of one item, e.g. a JPEG
// rendition of a HEIC photo. The reply is {command: DATA, data: <bytes>}.
sync::apple::XpcValue buildPasteboardResolve(std::size_t itemIndex, std::string_view uti);
sync::apple::XpcValue buildPasteboardSetPng(std::span<const std::uint8_t> png);
sync::apple::XpcValue buildPasteboardSetFile(std::span<const std::uint8_t> bytes, std::string_view uti);
// The bytes of a RESOLVE reply, or nullopt for an error or a null promise.
std::optional<std::span<const std::uint8_t>> resolveReplyData(const sync::apple::XpcValue& reply);

inline constexpr std::string_view kInlineTextTypes[] = {
    "public.utf8-plain-text", "public.plain-text", "public.text"};
inline constexpr std::string_view kFileDescriptorType = "com.apple.DocumentManager.FPItem.File";
inline constexpr std::string_view kFinderNodeType = "com.apple.DocumentManager.FINode.File";

// First text pull: big enough for nearly all text, small enough that a large
// web archive beside it is not transferred. A larger text is fetched again by
// its own size, up to kMaxPulledTextBytes.
inline constexpr std::int64_t kInitialTextThresholdBytes = 256 * 1024;
inline constexpr std::uint64_t kMaxPulledTextBytes = 1024 * 1024;
inline constexpr std::uint64_t kMaxPulledFileBytes = 60ull * 1024 * 1024;
inline constexpr std::uint64_t kMaxPushedFileBytes = 32ull * 1024 * 1024;

struct PasteboardListing {
    struct Entry {
        std::string uti;
        const sync::apple::XpcValue* value = nullptr; // into the reply; keep it alive
        std::optional<std::uint64_t> size;
        bool hasData = false;
        std::span<const std::uint8_t> data() const noexcept;
    };
    struct Item {
        std::size_t index = 0;
        std::vector<std::string> types;
        std::vector<Entry> entries;
        bool declares(std::string_view uti) const noexcept;
        const Entry* entry(std::string_view uti) const noexcept;
    };
    bool ok = false;      // a PULL_REPLY with a pasteboard dictionary
    bool remote = false;  // Universal Clipboard refusal (CoreDeviceError 26006)
    std::string changeId;
    std::vector<Item> items;

    bool declares(std::string_view uti) const noexcept;
    bool declaresImage() const noexcept;
    bool declaresText() const noexcept;
    bool textIsPrimary() const noexcept;
    std::size_t typeCount() const noexcept;
};

// `reply` must outlive the returned listing.
PasteboardListing parsePasteboardListing(const sync::apple::XpcValue& reply);

enum class PasteboardContentKind { empty, text, image, file, unsupported };
PasteboardContentKind classifyPasteboard(const PasteboardListing& listing) noexcept;

// The UTI of the file representation (the lowest declared type other than the
// descriptors, as CopiaGo and its Python predecessor choose it).
std::optional<std::string> pasteboardFileUti(const PasteboardListing& listing);
// The file name the Files app put in its descriptor, if any.
std::optional<std::string> pasteboardFileName(const PasteboardListing& listing, std::string_view fileUti);

struct PasteboardImage {
    std::size_t itemIndex = 0;
    std::string uti;
    std::span<const std::uint8_t> bytes;
};
// Image UTIs in the order Daste prefers them.
std::span<const std::string_view> pasteboardImageTypes() noexcept;
bool isPasteboardImageType(std::string_view uti) noexcept;
// The first image representation that came with data.
std::optional<PasteboardImage> takePasteboardImage(const PasteboardListing& listing);

struct PasteboardText {
    std::string utf8;
    // A text representation that was too large for the request's threshold:
    // the phone sent only its size. Fetch again with threshold size + 1.
    std::optional<std::uint64_t> pendingSize;
};
PasteboardText takePasteboardText(const PasteboardListing& listing);

std::string_view utiForFileExtension(std::string_view extension) noexcept;
std::string_view fileExtensionForUti(std::string_view uti) noexcept;
// A name that is safe as one Windows path component, keeping the extension.
std::string safeWindowsFileName(std::string_view name, std::string_view fallbackExtension);
// Every string in a binary property list (bplist00), in object order.
std::vector<std::string> bplistStrings(std::span<const std::uint8_t> raw);

} // namespace dk::win32
