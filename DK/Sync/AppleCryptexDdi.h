// Daste - Pure C++20 Cryptex1 DDI downloader, verifier, Apple TSS client & cryptexd installer.
// Licensed under GNU GPL v3.0.
// Protocol and pinned asset hashes reference:
// - idevice (MIT License): services/cryptexd.rs, services/cryptexd/assets.rs, tss.rs
// - CopiaGo (GPL-3.0, https://github.com/xgod1862/CopiaGo): copiago-ddi
#pragma once
#include "AppleRemoteXpc.h"
#include "AppleUserspaceTcp.h"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace dk::sync::apple {

enum class DdiInstallStatus {
    ok,
    cancelled,
    downloadRequired,
    downloadFailed,
    hashMismatch,
    badManifest,
    cryptexdUnavailable,
    tssNetworkFailed,
    tssRejected,
    installFailed
};

struct DdiPinnedAsset {
    const char* fileName;
    std::uint64_t byteSize;
    const char* sha256Hex;
};

struct PlistNode {
    using Array = std::vector<PlistNode>;
    using Dict = std::vector<std::pair<std::string, PlistNode>>;
    using Variant = std::variant<bool, std::int64_t, std::uint64_t, double, std::string, Bytes, Array, Dict>;

    Variant value;

    PlistNode() : value(false) {}
    explicit PlistNode(bool v) : value(v) {}
    explicit PlistNode(std::int64_t v) : value(v) {}
    explicit PlistNode(std::uint64_t v) : value(v) {}
    explicit PlistNode(double v) : value(v) {}
    explicit PlistNode(std::string v) : value(std::move(v)) {}
    explicit PlistNode(const char* v) : value(std::string(v ? v : "")) {}
    explicit PlistNode(Bytes v) : value(std::move(v)) {}
    explicit PlistNode(Array v) : value(std::move(v)) {}
    explicit PlistNode(Dict v) : value(std::move(v)) {}

    const bool* asBool() const noexcept { return std::get_if<bool>(&value); }
    std::optional<std::int64_t> asSigned() const noexcept;
    std::optional<std::uint64_t> asUnsigned() const noexcept;
    const std::string* asString() const noexcept { return std::get_if<std::string>(&value); }
    const Bytes* asData() const noexcept { return std::get_if<Bytes>(&value); }
    const Array* asArray() const noexcept { return std::get_if<Array>(&value); }
    const Dict* asDict() const noexcept { return std::get_if<Dict>(&value); }
    const PlistNode* find(std::string_view key) const noexcept;
};

// Pure offline helpers (unit-tested in apple_cryptex_ddi_test).
std::span<const DdiPinnedAsset> pinnedCryptexDdiAssets() noexcept;
std::span<const wchar_t* const> pinnedCryptexDdiMirrorBases() noexcept;
std::filesystem::path defaultCryptexDdiCacheDir();
bool isCryptexDdiCacheValid(const std::filesystem::path& dir) noexcept;

std::optional<PlistNode> parseXmlPlistDoc(std::string_view xml);
std::string serializeXmlPlistDoc(const PlistNode& root);
const PlistNode* selectCryptexBuildIdentity(const PlistNode& manifest) noexcept;
std::optional<Bytes> unwrapCryptexNonce(std::span<const std::uint8_t> blob);
std::optional<Bytes> buildCryptex1Udid(const XpcValue& chipInstance);
std::optional<std::string> buildCryptex1TssRequestXml(
    const PlistNode& buildIdentity,
    const XpcValue& chipInstance,
    std::span<const std::uint8_t> nonce,
    std::string_view overrideUuid = {});
std::optional<Bytes> parseTssTicketResponse(std::string_view body);

using DdiProgressCallback = std::function<void(std::string_view stageKey, int percent)>;

// Downloads (only when allowDownload=true) and SHA-256 verifies all 5 pinned DDI assets.
DdiInstallStatus ensureCryptexDdiCached(
    const std::filesystem::path& dir,
    bool allowDownload,
    const DdiProgressCallback& progress = {},
    const std::atomic_bool* cancel = nullptr);

// Signs with Apple TSS and installs Cryptex1 DDI over an authenticated RSD tunnel.
// Never logs personalization identifiers, nonces, tickets, or raw daemon replies.
DdiInstallStatus installCryptexDdiOverRsd(
    UserspaceTcpStack& stack,
    const RsdHandshakeResult& rsd,
    const std::filesystem::path& ddiDir,
    const DdiProgressCallback& progress = {},
    const std::atomic_bool* cancel = nullptr);

} // namespace dk::sync::apple
