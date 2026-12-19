#include "IPhonePasteboardContent.h"
#include <algorithm>
#include <array>
#include <cstring>

namespace dk::win32 {
namespace apple = dk::sync::apple;
namespace {

constexpr std::string_view kImageTypes[] = {
    "public.png", "public.jpeg", "public.heic", "public.tiff", "com.compuserve.gif", "org.webmproject.webp"};
constexpr std::string_view kPhotoIdentifierType = "com.apple.mobileslideshow.asset.localidentifier";

struct ExtensionType {
    std::string_view extension;
    std::string_view uti;
};
// From CopiaGo copiago-core clip.rs FILE_TYPES; the first match wins in each direction.
constexpr ExtensionType kFileTypes[] = {
    {"pdf", "com.adobe.pdf"},
    {"docx", "org.openxmlformats.wordprocessingml.document"},
    {"xlsx", "org.openxmlformats.spreadsheetml.sheet"},
    {"pptx", "org.openxmlformats.presentationml.presentation"},
    {"doc", "com.microsoft.word.doc"},
    {"xls", "com.microsoft.excel.xls"},
    {"ppt", "com.microsoft.powerpoint.ppt"},
    {"key", "com.apple.keynote.key"},
    {"pages", "com.apple.iwork.pages.pages"},
    {"numbers", "com.apple.iwork.numbers.numbers"},
    {"zip", "public.zip-archive"},
    {"html", "public.html"},
    {"txt", "public.plain-text"},
    {"rtf", "public.rtf"},
    {"json", "public.json"},
    {"yaml", "public.yaml"},
    {"yml", "public.yaml"},
    {"csv", "public.comma-separated-values-text"},
    {"mp4", "public.mpeg-4"},
    {"mov", "com.apple.quicktime-movie"},
    {"mp3", "public.mp3"},
    {"m4a", "public.mpeg-4-audio"},
    {"jpg", "public.jpeg"},
    {"png", "public.png"},
    {"heic", "public.heic"},
    {"gif", "com.compuserve.gif"},
    {"webp", "org.webmproject.webp"},
    {"xml", "public.xml"},
    {"svg", "public.svg-image"},
    {"md", "net.daringfireball.markdown"},
    {"txt", "public.utf8-plain-text"},
    {"jpeg", "public.jpeg"},
    {"htm", "public.html"},
};

std::string asciiLower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool validUtf8NoNul(std::string_view s) noexcept {
    std::size_t i = 0;
    while (i < s.size()) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c == 0) return false;
        std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        if (!len || i + len > s.size()) return false;
        std::uint32_t cp = len == 1 ? c : len == 2 ? (c & 0x1F) : len == 3 ? (c & 0x0F) : (c & 0x07);
        for (std::size_t k = 1; k < len; ++k) {
            const auto cc = static_cast<unsigned char>(s[i + k]);
            if ((cc >> 6) != 0x2) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
            (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        i += len;
    }
    return true;
}

// Text that only holds spaces, line breaks and object replacement characters
// (an attachment placeholder) is not worth syncing.
bool blankText(std::string_view s) noexcept {
    std::size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            ++i;
            continue;
        }
        if (i + 2 < s.size() && c == 0xEF && static_cast<unsigned char>(s[i + 1]) == 0xBF &&
            static_cast<unsigned char>(s[i + 2]) == 0xBC) {
            i += 3;
            continue;
        }
        return false;
    }
    return true;
}

void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::optional<std::uint64_t> beUint(std::span<const std::uint8_t> b, std::size_t off, std::size_t len) noexcept {
    if (len == 0 || len > 8 || off > b.size() || b.size() - off < len) return std::nullopt;
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < len; ++i) v = (v << 8) | b[off + i];
    return v;
}

std::string percentDecode(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
            out.push_back(static_cast<char>(hex(s[i + 1]) * 16 + hex(s[i + 2])));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

bool plausibleFileName(std::string_view name) noexcept {
    if (name.empty() || name.size() > 255 || name.find('/') != std::string_view::npos) return false;
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == 0) return false;
    const auto ext = name.substr(dot + 1);
    if (ext.empty() || ext.size() > 8) return false;
    return std::all_of(ext.begin(), ext.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    });
}

apple::XpcValue setRequest(std::string_view uti, std::span<const std::uint8_t> bytes) {
    apple::XpcValue::Dict entry;
    entry.emplace_back("data", apple::XpcValue(apple::Bytes(bytes.begin(), bytes.end())));
    apple::XpcValue::Dict data;
    data.emplace_back(std::string(uti), apple::XpcValue(std::move(entry)));
    apple::XpcValue::Array types;
    types.emplace_back(apple::XpcValue(std::string(uti)));
    apple::XpcValue::Dict item;
    item.emplace_back("types", apple::XpcValue(std::move(types)));
    item.emplace_back("data", apple::XpcValue(std::move(data)));
    apple::XpcValue::Array items;
    items.emplace_back(apple::XpcValue(std::move(item)));
    apple::XpcValue::Dict req;
    req.emplace_back("command", apple::XpcValue(std::string("SET")));
    req.emplace_back("pasteboardName", apple::XpcValue(std::string("general")));
    req.emplace_back("items", apple::XpcValue(std::move(items)));
    req.emplace_back("sourceMetadata", apple::XpcValue(apple::XpcNull{}));
    return apple::XpcValue(std::move(req));
}

std::string changeIdOf(const apple::XpcValue* meta) {
    if (!meta) return {};
    std::string change;
    if (const auto* cc = meta->find("changeCount")) {
        if (auto s = cc->asSigned()) change = std::to_string(*s);
        else if (auto u = cc->asUnsigned()) change = std::to_string(*u);
    }
    if (change.empty()) return {};
    static constexpr char hex[] = "0123456789abcdef";
    auto toHex = [&](std::span<const std::uint8_t> b) {
        std::string h;
        for (auto x : b) {
            h.push_back(hex[x >> 4]);
            h.push_back(hex[x & 15]);
        }
        return h;
    };
    std::string nonce;
    if (const auto* n = meta->find("nonce"); n && !n->isNull()) {
        if (const auto* s = n->asString()) {
            if (!s->empty()) nonce = "s:" + *s;
        } else if (const auto* d = n->asData()) {
            nonce = "b:" + toHex(*d);
        } else if (const auto* u = n->asUuid()) {
            nonce = "g:" + toHex(u->bytes);
        } else if (auto si = n->asSigned()) {
            nonce = "i:" + std::to_string(*si);
        } else if (auto ui = n->asUnsigned()) {
            nonce = "u:" + std::to_string(*ui);
        }
    }
    return nonce.empty() ? change : nonce + ":" + change;
}

} // namespace

apple::XpcValue buildPasteboardPull(PasteboardPullPolicy policy, std::int64_t thresholdBytes) {
    apple::XpcValue::Dict options;
    const char* name = "allPromised";
    switch (policy) {
    case PasteboardPullPolicy::allPromised: name = "allPromised"; break;
    case PasteboardPullPolicy::promiseSecondary: name = "promiseSecondary"; break;
    case PasteboardPullPolicy::allResolved: name = "allResolved"; break;
    case PasteboardPullPolicy::threshold:
        name = "thresholdData";
        options.emplace_back("bytes", apple::XpcValue(thresholdBytes > 0 ? thresholdBytes : std::int64_t{1}));
        break;
    }
    apple::XpcValue::Dict dataPolicy;
    dataPolicy.emplace_back(name, apple::XpcValue(std::move(options)));
    apple::XpcValue::Dict req;
    req.emplace_back("command", apple::XpcValue(std::string("PULL")));
    req.emplace_back("pasteboardName", apple::XpcValue(std::string("general")));
    req.emplace_back("dataPolicy", apple::XpcValue(std::move(dataPolicy)));
    return apple::XpcValue(std::move(req));
}

apple::XpcValue buildPasteboardResolve(std::size_t itemIndex, std::string_view uti) {
    apple::XpcValue::Dict req;
    req.emplace_back("command", apple::XpcValue(std::string("RESOLVE")));
    req.emplace_back("pasteboardName", apple::XpcValue(std::string("general")));
    req.emplace_back("itemIndex", apple::XpcValue(static_cast<std::int64_t>(itemIndex)));
    req.emplace_back("type", apple::XpcValue(std::string(uti)));
    return apple::XpcValue(std::move(req));
}

apple::XpcValue buildPasteboardSetPng(std::span<const std::uint8_t> png) { return setRequest("public.png", png); }

apple::XpcValue buildPasteboardSetFile(std::span<const std::uint8_t> bytes, std::string_view uti) {
    return setRequest(uti.empty() ? std::string_view("public.data") : uti, bytes);
}

std::optional<std::span<const std::uint8_t>> resolveReplyData(const apple::XpcValue& reply) {
    if (reply.find("error")) return std::nullopt;
    const auto* cmd = reply.find("command");
    if (!cmd || !cmd->asString() || *cmd->asString() != "DATA") return std::nullopt;
    const auto* data = reply.find("data");
    if (!data || !data->asData() || data->asData()->empty()) return std::nullopt;
    return std::span<const std::uint8_t>(*data->asData());
}

std::span<const std::uint8_t> PasteboardListing::Entry::data() const noexcept {
    if (!value) return {};
    const auto* d = value->find("data");
    if (!d) return {};
    if (const auto* bytes = d->asData()) return *bytes;
    if (const auto* str = d->asString()) {
        return std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(str->data()), str->size());
    }
    return {};
}

bool PasteboardListing::Item::declares(std::string_view uti) const noexcept {
    return std::any_of(types.begin(), types.end(), [&](const std::string& t) { return t == uti; });
}

const PasteboardListing::Entry* PasteboardListing::Item::entry(std::string_view uti) const noexcept {
    for (const auto& e : entries) {
        if (e.uti == uti) return &e;
    }
    return nullptr;
}

bool PasteboardListing::declares(std::string_view uti) const noexcept {
    return std::any_of(items.begin(), items.end(), [&](const Item& i) { return i.declares(uti); });
}

bool PasteboardListing::declaresImage() const noexcept {
    return std::any_of(std::begin(kImageTypes), std::end(kImageTypes), [&](std::string_view t) { return declares(t); });
}

bool PasteboardListing::declaresText() const noexcept {
    static constexpr std::string_view kDeclared[] = {
        "public.utf8-plain-text", "public.plain-text", "public.text", "public.utf16-plain-text",
        "public.utf16-external-plain-text", "public.url"};
    return std::any_of(std::begin(kDeclared), std::end(kDeclared), [&](std::string_view t) { return declares(t); });
}

bool PasteboardListing::textIsPrimary() const noexcept {
    return std::any_of(items.begin(), items.end(), [](const Item& i) {
        return !i.types.empty() &&
               std::any_of(std::begin(kInlineTextTypes), std::end(kInlineTextTypes),
                           [&](std::string_view t) { return i.types.front() == t; });
    });
}

std::size_t PasteboardListing::typeCount() const noexcept {
    std::size_t n = 0;
    for (const auto& i : items) n += i.types.size();
    return n;
}

PasteboardListing parsePasteboardListing(const apple::XpcValue& reply) {
    PasteboardListing out;
    if (const auto* err = reply.find("error")) {
        const auto* domain = err->find("domain") ? err->find("domain")->asString() : nullptr;
        const auto code = err->find("code") ? err->find("code")->asSigned() : std::nullopt;
        out.remote = domain && *domain == "com.apple.dt.CoreDeviceError" && code && *code == 26006;
        return out;
    }
    const apple::XpcValue* board = reply.find("pasteboard");
    if (!board || !board->asDict()) {
        // Older replies put items and metadata at the top level.
        if (!reply.find("items") && !reply.find("metadata")) return out;
        board = &reply;
    }
    out.ok = true;
    out.changeId = changeIdOf(board->find("metadata"));
    const auto* items = board->find("items") ? board->find("items")->asArray() : nullptr;
    if (!items) return out;
    std::size_t index = 0;
    for (const auto& item : *items) {
        PasteboardListing::Item parsed;
        parsed.index = index++;
        if (const auto* types = item.find("types") ? item.find("types")->asArray() : nullptr) {
            for (const auto& t : *types) {
                if (const auto* s = t.asString(); s && !s->empty() && s->size() <= 256) parsed.types.push_back(*s);
            }
        }
        if (const auto* data = item.find("data") ? item.find("data")->asDict() : nullptr) {
            for (const auto& [uti, entry] : *data) {
                if (!entry.asDict()) continue;
                PasteboardListing::Entry e;
                e.uti = uti;
                e.value = &entry;
                if (const auto* sz = entry.find("size")) {
                    if (auto u = sz->asUnsigned()) e.size = *u;
                    else if (auto s = sz->asSigned(); s && *s >= 0) e.size = static_cast<std::uint64_t>(*s);
                }
                const auto* d = entry.find("data");
                e.hasData = d && ((d->asData() && !d->asData()->empty()) || (d->asString() && !d->asString()->empty()));
                parsed.entries.push_back(std::move(e));
            }
        }
        out.items.push_back(std::move(parsed));
    }
    return out;
}

PasteboardContentKind classifyPasteboard(const PasteboardListing& listing) noexcept {
    if (!listing.ok || listing.remote) return PasteboardContentKind::unsupported;
    if (listing.typeCount() == 0) return PasteboardContentKind::empty;
    if (listing.declares(kFileDescriptorType) || listing.declares(kFinderNodeType)) return PasteboardContentKind::file;
    // Text that an app put first (Notes, Messages) stays text even when an
    // image rides along; otherwise a declared image wins (Photos, Safari images).
    if (listing.textIsPrimary()) return PasteboardContentKind::text;
    if (listing.declaresImage()) return PasteboardContentKind::image;
    if (listing.declaresText()) return PasteboardContentKind::text;
    return PasteboardContentKind::unsupported;
}

std::optional<std::string> pasteboardFileUti(const PasteboardListing& listing) {
    std::optional<std::string> best;
    for (const auto& item : listing.items) {
        for (const auto& t : item.types) {
            if (t == kFileDescriptorType || t == kFinderNodeType || t == kPhotoIdentifierType) continue;
            if (!best || t < *best) best = t;
        }
    }
    return best;
}

std::optional<std::string> pasteboardFileName(const PasteboardListing& listing, std::string_view fileUti) {
    const auto expected = fileExtensionForUti(fileUti);
    for (const auto kind : {kFileDescriptorType, kFinderNodeType}) {
        for (const auto& item : listing.items) {
            const auto* e = item.entry(kind);
            if (!e || !e->hasData) continue;
            const auto strings = bplistStrings(e->data());
            std::optional<std::string> first;
            for (const auto& s : strings) {
                std::string candidate;
                if (kind == kFinderNodeType) {
                    if (!s.starts_with("file://")) continue;
                    auto path = std::string_view(s).substr(7);
                    path = path.substr(0, path.find_first_of("?#"));
                    const auto slash = path.rfind('/');
                    if (slash == std::string_view::npos || slash + 1 >= path.size()) continue;
                    candidate = percentDecode(path.substr(slash + 1));
                    if (!validUtf8NoNul(candidate)) continue;
                } else {
                    if (!plausibleFileName(s)) continue;
                    candidate = s;
                }
                if (!plausibleFileName(candidate)) continue;
                if (expected.empty()) return candidate;
                const auto dot = candidate.rfind('.');
                if (asciiLower(std::string_view(candidate).substr(dot + 1)) == expected) return candidate;
                if (!first) first = candidate;
            }
            if (first) return first;
        }
    }
    return std::nullopt;
}

std::span<const std::string_view> pasteboardImageTypes() noexcept { return kImageTypes; }

bool isPasteboardImageType(std::string_view uti) noexcept {
    return std::any_of(std::begin(kImageTypes), std::end(kImageTypes), [&](std::string_view t) { return t == uti; });
}

std::optional<PasteboardImage> takePasteboardImage(const PasteboardListing& listing) {
    for (const auto uti : kImageTypes) {
        for (const auto& item : listing.items) {
            const auto* e = item.entry(uti);
            if (e && e->hasData && e->value->find("data")->asData()) {
                return PasteboardImage{item.index, std::string(uti), e->data()};
            }
        }
    }
    return std::nullopt;
}

PasteboardText takePasteboardText(const PasteboardListing& listing) {
    PasteboardText out;
    for (const auto uti : kInlineTextTypes) {
        for (const auto& item : listing.items) {
            const auto* e = item.entry(uti);
            if (!e) continue;
            if (e->hasData) {
                const auto bytes = e->data();
                std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                if (bytes.size() <= kMaxPulledTextBytes && validUtf8NoNul(text) && !blankText(text)) {
                    out.utf8 = std::move(text);
                    out.pendingSize.reset();
                    return out;
                }
                continue;
            }
            // thresholdData leaves out a representation of exactly the threshold
            // size or larger, and reports only its size.
            if (e->size && *e->size > 0 && *e->size <= kMaxPulledTextBytes && !out.pendingSize) {
                out.pendingSize = *e->size;
            }
        }
    }
    return out;
}

std::string_view utiForFileExtension(std::string_view extension) noexcept {
    const auto lower = asciiLower(extension);
    for (const auto& t : kFileTypes) {
        if (t.extension == lower) return t.uti;
    }
    return "public.data";
}

std::string_view fileExtensionForUti(std::string_view uti) noexcept {
    for (const auto& t : kFileTypes) {
        if (t.uti == uti) return t.extension;
    }
    return {};
}

std::string safeWindowsFileName(std::string_view name, std::string_view fallbackExtension) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : std::string(name)) {
        if (c < 32 || c == 127 || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' ||
            c == '|' || c == '?' || c == '*') {
            out.push_back('_');
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    while (!out.empty() && (out.front() == ' ' || out.front() == '.')) out.erase(out.begin());
    if (!validUtf8NoNul(out)) out.clear();
    // Keep the name short enough for most paths, without cutting a UTF-8 sequence.
    if (out.size() > 150) {
        const auto dot = out.rfind('.');
        std::string ext = (dot != std::string::npos && out.size() - dot <= 9) ? out.substr(dot) : std::string{};
        std::size_t keep = 150 - ext.size();
        while (keep > 0 && (static_cast<unsigned char>(out[keep]) & 0xC0) == 0x80) --keep;
        out = out.substr(0, keep) + ext;
    }
    std::string stem = out.substr(0, out.find('.'));
    const auto upper = [&] {
        std::string u = stem;
        for (auto& c : u) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        return u;
    }();
    static constexpr std::string_view kReserved[] = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4",
                                                     "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2",
                                                     "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    if (std::any_of(std::begin(kReserved), std::end(kReserved), [&](std::string_view r) { return upper == r; })) {
        out = "_" + out;
    }
    const std::string ext = fallbackExtension.empty() ? std::string("bin") : std::string(fallbackExtension);
    if (out.empty()) out = "iPhone." + ext;
    else if (out.find('.') == std::string::npos) out += "." + ext;
    return out;
}

std::vector<std::string> bplistStrings(std::span<const std::uint8_t> raw) {
    std::vector<std::string> out;
    if (raw.size() < 40 || std::memcmp(raw.data(), "bplist00", 8) != 0) return out;
    const std::size_t trailer = raw.size() - 32;
    const std::uint8_t offsetSize = raw[trailer + 6];
    const auto numObjects = beUint(raw, trailer + 8, 8);
    const auto offsetTable = beUint(raw, trailer + 24, 8);
    if (!numObjects || !offsetTable || offsetSize < 1 || offsetSize > 8 || *numObjects > 100000 ||
        *offsetTable < 8 || *offsetTable > trailer || (trailer - *offsetTable) / offsetSize < *numObjects) {
        return out;
    }
    auto count = [&](std::size_t pos, std::uint8_t info) -> std::optional<std::pair<std::uint64_t, std::size_t>> {
        if (info < 0x0F) return std::pair{std::uint64_t(info), pos};
        if (pos >= raw.size() || (raw[pos] >> 4) != 0x1) return std::nullopt;
        const std::size_t n = std::size_t(1) << (raw[pos] & 0x0F);
        const auto v = beUint(raw, pos + 1, n);
        if (!v) return std::nullopt;
        return std::pair{*v, pos + 1 + n};
    };
    for (std::uint64_t i = 0; i < *numObjects && out.size() < 4096; ++i) {
        const auto off = beUint(raw, static_cast<std::size_t>(*offsetTable + i * offsetSize), offsetSize);
        if (!off || *off >= trailer) continue;
        const std::size_t pos = static_cast<std::size_t>(*off);
        const std::uint8_t type = raw[pos] >> 4;
        const std::uint8_t info = raw[pos] & 0x0F;
        if (type != 0x5 && type != 0x6 && type != 0x7) continue;
        const auto len = count(pos + 1, info);
        if (!len || len->first > 65536) continue;
        const std::size_t start = len->second;
        const std::size_t units = static_cast<std::size_t>(len->first);
        if (type == 0x5 || type == 0x7) { // ASCII / UTF-8
            if (start > trailer || trailer - start < units) continue;
            std::string s(reinterpret_cast<const char*>(raw.data() + start), units);
            if (validUtf8NoNul(s)) out.push_back(std::move(s));
            continue;
        }
        if (start > trailer || (trailer - start) / 2 < units) continue;
        std::string s;
        bool ok = true;
        for (std::size_t k = 0; k < units; ++k) {
            std::uint32_t cu = (std::uint32_t(raw[start + 2 * k]) << 8) | raw[start + 2 * k + 1];
            if (cu >= 0xD800 && cu <= 0xDBFF && k + 1 < units) {
                const std::uint32_t lo = (std::uint32_t(raw[start + 2 * k + 2]) << 8) | raw[start + 2 * k + 3];
                if (lo < 0xDC00 || lo > 0xDFFF) { ok = false; break; }
                cu = 0x10000 + ((cu - 0xD800) << 10) + (lo - 0xDC00);
                ++k;
            } else if ((cu >= 0xD800 && cu <= 0xDFFF) || cu == 0) {
                ok = false;
                break;
            }
            appendUtf8(s, cu);
        }
        if (ok) out.push_back(std::move(s));
    }
    return out;
}

} // namespace dk::win32
