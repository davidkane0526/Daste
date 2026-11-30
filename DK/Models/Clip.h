#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace dk {
using ClipId=std::int64_t;
enum class ClipKind { Text, Image, Link, Code, File, RichText, Unknown };
struct ClipSummary {
    ClipId id{};
    ClipKind kind{ClipKind::Unknown};
    std::wstring summary, sourceApp, sourceDevice;
    std::int64_t createdAtMs{};
    bool pinned{};
};
struct QueryOptions { std::wstring text; std::size_t limit{50}; ClipId before{}; };
struct ClipPage { std::vector<ClipSummary> items; bool hasMore{}; };
struct Result { bool ok{}; std::wstring error; };
enum class PasteMode { Original, PlainText };
}
