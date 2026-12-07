#pragma once
#include "ExistingDittoDb.h"
#include <string>
namespace dk {
// The worker opens its own SQLite connections through the existing
// protected publication adapter. No options, MFC, or HWND access here.
struct DatabaseMergeResult {
    std::wstring source, current, destination;
    long long count = -1;
    bool full = false;
};
inline DatabaseMergeResult runDatabaseMerge(std::wstring current,
                                            std::wstring source,
                                            bool full) {
    DatabaseMergeResult result{std::move(source), std::move(current), {}, -1, full};
    result.destination = importedDatabasePath(result.current);
    if (result.destination.empty() ||
        !mergeDittoDb(result.current.c_str(), result.source.c_str(),
                      result.destination.c_str(), !full)) return result;
    result.count = dittoClipCount(result.destination.c_str());
    return result;
}
}
