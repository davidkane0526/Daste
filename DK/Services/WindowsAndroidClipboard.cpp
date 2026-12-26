#include "WindowsAndroidClipboard.h"
#include "IPhoneClipInbox.h"
#include "PhoneClipText.h"
#include "WindowsIPhoneClipboard.h"
#include "../Core/TextModel.h"
#include "../Sync/AdbPairing.h"
#include <windows.h>
#include <algorithm>
#include <charconv>

namespace dk::win32 {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
namespace adb = sync::adb;
namespace crypto = sync::apple::crypto;

constexpr int kDialMs = 4000, kConnectMs = 10000;
constexpr auto kPing = 20s;             // the phone hangs up after 45 seconds of silence
constexpr int kSilenceMs = 50000;
constexpr auto kKeepUnsent = 10min;     // an older copy is not worth surprising the phone with

std::string lower(std::string text) {
    for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text;
}

// The announced name is the phone's id, sometimes with " (2)" after a clash.
bool announces(const AndroidAnnouncement& seen, const std::string& deviceId) {
    const auto wanted = lower(deviceId);
    return seen.instance == wanted || (seen.instance.starts_with(wanted) && seen.instance[wanted.size()] == ' ');
}

std::string hostOf(const IPhoneEndpoint& endpoint) {
    return endpoint.isIpv4 ? endpoint.display.substr(0, endpoint.display.rfind(':')) : std::string{};
}

std::optional<PhoneEchoGuard::Hash> hashOf(std::string_view text) {
    return crypto::sha256(std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

std::string printable(std::string_view text, std::size_t limit) {
    std::string out;
    for (unsigned char c : text.substr(0, limit)) out.push_back(c >= 32 && c < 127 ? static_cast<char>(c) : '_');
    return out;
}

// Shown in the phone's list of paired computers.
std::string computerLabel() {
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1]{};
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    std::string out = "Daste";
    if (GetComputerNameW(name, &size) && size) {
        out += '@';
        for (DWORD i = 0; i < size; ++i) out.push_back((name[i] >= L'0' && name[i] <= L'9') || (name[i] >= L'A' && name[i] <= L'Z') ||
                                                       (name[i] >= L'a' && name[i] <= L'z') || name[i] == L'-' ? static_cast<char>(name[i]) : '_');
    }
    return out;
}
} // namespace

std::span<const std::uint8_t> androidHelperProgram() noexcept {
    const auto module = GetModuleHandleW(nullptr);
    const auto found = FindResourceW(module, MAKEINTRESOURCEW(kAndroidHelperResource), MAKEINTRESOURCEW(10)); // RT_RCDATA
    const auto loaded = found ? LoadResource(module, found) : nullptr;
    const auto* bytes = loaded ? static_cast<const std::uint8_t*>(LockResource(loaded)) : nullptr;
    return bytes ? std::span(bytes, SizeofResource(module, found)) : std::span<const std::uint8_t>{};
}

std::optional<AndroidQrInvitation> AndroidQrInvitation::create() {
    static constexpr char letters[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
    std::array<std::uint8_t, 64> random{};
    if (!crypto::randomBytes(random)) return {};
    AndroidQrInvitation out;
    constexpr unsigned count = sizeof(letters) - 1;
    const auto take = [&](std::string& to, std::size_t size, std::size_t from) {
        for (std::size_t i = from; i < random.size() && to.size() < size; ++i)
            if (random[i] < 256 / count * count) to.push_back(letters[random[i] % count]); // no bias
        return to.size() == size;
    };
    std::string id;
    if (!take(id, 8, 0) || !take(out.password, 20, 24)) return create();
    out.instance = "daste-" + lower(id);
    crypto::secureZero(random);
    return out;
}

// ------------------------------ life cycle ------------------------------

bool WindowsAndroidClipboard::start(sync::CapturePolicy policy) {
    stop();
    auto record = loadAndroidPairing();
    {
        std::lock_guard lock(mutex_);
        state_ = {};
        state_.phase = record ? AndroidSyncPhase::searching : AndroidSyncPhase::notPaired;
        if (!record) return false;
        policy_ = std::move(policy);
        record_ = *record;
        state_.deviceName = record_.deviceName;
        echo_ = {};
        waiting_.clear();
        outgoing_.reset();
        now_ = network_ = false;
    }
    stopping_ = forget_ = abort_ = false;
    cleaned_ = false;
    running_ = true;
    try {
        thread_ = std::thread([this] {
            try { run(); } catch (...) { note("stopped_by_error"); }
            running_ = false;
        });
    } catch (...) {
        running_ = false;
        phase(AndroidSyncPhase::stopped);
        return false;
    }
    return true;
}

void WindowsAndroidClipboard::stop() noexcept {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        // Forgetting still needs the open connection, to clean the phone.
        abort_ = !(forget_.load() && session_);
        ++signals_;
        if (session_) session_->close();
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
    running_ = false;
    std::lock_guard lock(mutex_);
    outgoing_.reset();
    if (state_.phase != AndroidSyncPhase::notPaired) state_.phase = AndroidSyncPhase::stopped;
}

bool WindowsAndroidClipboard::stopAndForget() noexcept {
    forget_ = true;
    stop();
    const bool deleted = deleteAndroidPairing();
    std::lock_guard lock(mutex_);
    record_ = {};
    state_ = {};
    state_.phase = AndroidSyncPhase::notPaired;
    return cleaned_ && deleted;
}

void WindowsAndroidClipboard::setPolicy(sync::CapturePolicy policy) {
    std::lock_guard lock(mutex_);
    policy_ = std::move(policy);
}

void WindowsAndroidClipboard::setManualEndpoint(std::string endpoint) {
    {
        std::lock_guard lock(mutex_);
        if (manual_ == endpoint) return;
        manual_ = std::move(endpoint);
    }
    reconnectNow();
}

void WindowsAndroidClipboard::reconnectNow() noexcept {
    {
        std::lock_guard lock(mutex_);
        now_ = true;
        ++signals_;
        // After sleep a connection can look alive for most of a minute.
        if (session_) session_->close();
    }
    wake_.notify_all();
}

// The old network cards may be gone, so discovery starts over. A working
// connection is left alone: it ends by itself when its path is gone.
void WindowsAndroidClipboard::networkChanged() noexcept {
    {
        std::lock_guard lock(mutex_);
        network_ = true;
        ++signals_;
    }
    wake_.notify_all();
}

AndroidSyncSnapshot WindowsAndroidClipboard::snapshot() const {
    std::lock_guard lock(mutex_);
    return state_;
}

void WindowsAndroidClipboard::phase(AndroidSyncPhase value) {
    std::lock_guard lock(mutex_);
    state_.phase = value;
}

void WindowsAndroidClipboard::note(std::string event) {
    std::lock_guard lock(mutex_);
    // The same thing again is counted, so that it does not push out the rest.
    if (!state_.events.empty()) {
        auto& last = state_.events.back();
        const auto times = last.find(" x");
        if (last.substr(0, times) == event) {
            last = event + " x" + std::to_string(times == std::string::npos ? 2 : std::atoi(last.c_str() + times + 2) + 1);
            return;
        }
    }
    if (state_.events.size() >= 40) state_.events.erase(state_.events.begin());
    state_.events.push_back(std::move(event));
}

// ------------------------------ connection ------------------------------

std::vector<IPhoneEndpoint> WindowsAndroidClipboard::candidates(const AndroidBrowser& browser) const {
    std::vector<IPhoneEndpoint> out;
    std::string manual, id;
    {
        std::lock_guard lock(mutex_);
        manual = manual_;
        id = record_.deviceId;
    }
    if (!manual.empty())
        if (auto typed = parseIPhoneEndpoint(manual, 0); typed && typed->port) out.push_back(std::move(*typed));
    for (const auto& seen : browser.found())
        if (announces(seen, id)) out.insert(out.end(), seen.endpoints.begin(), seen.endpoints.end());
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.isIpv4 && !b.isIpv4; });
    return out;
}

void WindowsAndroidClipboard::run() {
    std::unique_ptr<AndroidBrowser> browser;
    unsigned failures = 0, refusals = 0;
    bool giveUp = false;
    while (!stopping_.load()) {
        std::uint64_t seen = 0;
        std::string host;
        {
            std::lock_guard lock(mutex_);
            if (network_) {
                network_ = false;
                browser.reset();
            }
            if (now_) {
                now_ = giveUp = false;
                failures = refusals = 0;
            }
            seen = signals_;
            host = record_.lastHost;
        }
        if (!browser || !browser->running()) {
            // Destroyed without our lock: its callback takes the same lock.
            browser.reset();
            browser = std::make_unique<AndroidBrowser>(kAndroidConnectService, [this] {
                { std::lock_guard lock(mutex_); ++signals_; }
                wake_.notify_all();
            }, host);
        } else {
            browser->refresh();
        }
        const auto until = [&](std::chrono::milliseconds time) {
            std::unique_lock lock(mutex_);
            wake_.wait_for(lock, time, [&] { return signals_ != seen || stopping_.load(); });
            seen = signals_;
        };
        auto endpoints = giveUp ? std::vector<IPhoneEndpoint>{} : candidates(*browser);
        if (endpoints.empty() && !giveUp) {
            phase(AndroidSyncPhase::searching);
            for (const auto end = Clock::now() + 8s; endpoints.empty() && Clock::now() < end && !stopping_.load();) {
                until(std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()));
                endpoints = candidates(*browser);
            }
        }
        if (stopping_.load()) break;
        if (endpoints.empty()) {
            if (!giveUp) {
                phase(AndroidSyncPhase::phoneAway);
                note(browser->running() ? "phone_not_announced" : "no_network");
            }
            // The browser keeps listening and wakes this thread. The limit only
            // covers a missed announcement; it asks nothing more than once a minute.
            until(5min);
            continue;
        }
        const auto outcome = attempt(endpoints);
        if (stopping_.load()) break;
        if (outcome == Outcome::lost) {
            failures = refusals = 0;
            // The phone announces a new port when wireless debugging restarts.
            until(1s);
            continue;
        }
        // A connection that breaks at the wrong moment looks like a refusal, so
        // it has to happen three times in a row.
        giveUp = outcome == Outcome::giveUp && ++refusals >= 3;
        if (outcome == Outcome::giveUp && !giveUp) phase(AndroidSyncPhase::searching);
        constexpr std::array<int, 6> pauses{2, 5, 10, 30, 60, 300};
        until(std::chrono::seconds(giveUp ? 3600 : pauses[(std::min)(failures++, static_cast<unsigned>(pauses.size() - 1))]));
        // The same phone announcing itself again is no reason to try a refused key again.
    }
}

WindowsAndroidClipboard::Outcome WindowsAndroidClipboard::attempt(const std::vector<IPhoneEndpoint>& endpoints) {
    AndroidPairingRecord record;
    {
        std::lock_guard lock(mutex_);
        record = record_;
    }
    const auto key = adb::AdbKey::import(record.key);
    if (!key) {
        phase(AndroidSyncPhase::pairAgain);
        note("key_unreadable");
        return Outcome::giveUp;
    }
    phase(AndroidSyncPhase::connecting);
    auto worst = AndroidSyncPhase::refused;
    for (const auto& endpoint : endpoints) {
        if (stopping_.load()) return Outcome::stopped;
        int error = 0;
        auto stream = connectWinsockStreamEx(endpoint, kDialMs, &error, &abort_);
        if (!stream) {
            note("dial_failed_" + std::to_string(error));
            if (error != WSAECONNREFUSED && worst == AndroidSyncPhase::refused) worst = AndroidSyncPhase::unreachable;
            continue;
        }
        adb::AdbFailure refused{};
        const auto link = adb::AdbConnection::connect(std::move(stream), *key, kConnectMs, &refused);
        if (!link) {
            note("connect_failed_" + std::to_string(static_cast<int>(refused)));
            if (refused == adb::AdbFailure::notPaired) worst = AndroidSyncPhase::pairAgain;
            else if (worst == AndroidSyncPhase::refused) worst = AndroidSyncPhase::unreachable;
            continue;
        }
        adb::SessionFailure failure{};
        std::vector<std::string> details;
        const auto session = adb::AndroidClipSession::open(*link, record.identity, androidHelperProgram(), &failure, &details);
        if (!details.empty()) {
            std::lock_guard lock(mutex_);
            state_.helper = std::move(details);
        }
        if (!session) {
            note("helper_failed_" + std::to_string(static_cast<int>(failure)) + "_" + link->endedBy());
            if (failure == adb::SessionFailure::forgotten) worst = AndroidSyncPhase::pairAgain;
            else if (failure == adb::SessionFailure::wrongPhone) worst = AndroidSyncPhase::wrongPhone;
            else if (failure == adb::SessionFailure::helperFailed) worst = AndroidSyncPhase::helperFailed;
            else if (worst == AndroidSyncPhase::refused) worst = AndroidSyncPhase::unreachable;
            continue;
        }
        if (const auto host = hostOf(endpoint); !host.empty() && host != record.lastHost) {
            record.lastHost = host;
            saveAndroidPairing(record);
            std::lock_guard lock(mutex_);
            record_.lastHost = host;
        }
        return synchronize(*link, *session);
    }
    phase(worst);
    return worst == AndroidSyncPhase::pairAgain || worst == AndroidSyncPhase::wrongPhone ? Outcome::giveUp : Outcome::retry;
}

WindowsAndroidClipboard::Outcome WindowsAndroidClipboard::synchronize(adb::AdbConnection& link, adb::AndroidClipSession& session) {
    adb::PhoneIdentity identity;
    {
        std::lock_guard lock(mutex_);
        const auto release = session.info().find("release");
        state_.androidRelease = release == session.info().end() ? "" : printable(release->second, 16);
        state_.phase = AndroidSyncPhase::connected;
        if (const auto hears = session.info().find("listening"); hears != session.info().end() && hears->second != "yes")
            state_.events.push_back("phone_listener_" + printable(hears->second, 16));
        waiting_.clear();
        session_ = &session;
        identity = record_.identity;
    }
    note("connected");
    std::thread sender;
    try {
        if (!stopping_.load()) {
            sender = std::thread([&] { try { pump(session); } catch (...) { session.close(); } });
            while (auto event = session.next(kSilenceMs)) receive(*event);
        }
    } catch (...) {}
    {
        std::lock_guard lock(mutex_);
        session_ = nullptr;
        ++signals_;
    }
    session.close();
    wake_.notify_all();
    if (sender.joinable()) sender.join();
    note(std::string("disconnected_") + link.endedBy());
    if (forget_.load()) cleaned_ = adb::AndroidClipSession::remove(link, identity);
    if (stopping_.load()) return Outcome::stopped;
    phase(AndroidSyncPhase::searching);
    return Outcome::lost;
}

// Sends the newest PC copy, and a sign of life when there is none.
void WindowsAndroidClipboard::pump(adb::AndroidClipSession& session) {
    std::uint32_t sequence = 0;
    for (;;) {
        std::optional<Outgoing> item;
        {
            std::unique_lock lock(mutex_);
            wake_.wait_for(lock, kPing, [&] { return session_ != &session || stopping_.load() || outgoing_; });
            if (session_ != &session || stopping_.load()) return;
            item = std::exchange(outgoing_, std::nullopt);
            const auto now = Clock::now();
            if (item && now - item->at > kKeepUnsent) item.reset();
            if (item) {
                echo_.sending(item->hash, now);
                waiting_[++sequence] = item->hash;
                if (waiting_.size() > 16) waiting_.erase(waiting_.begin());
            }
        }
        if (item ? session.sendText(sequence, item->text, item->sensitive) : session.ping()) continue;
        {
            // Not delivered: keep it for the next connection unless a newer one came.
            std::lock_guard lock(mutex_);
            if (item && !outgoing_) outgoing_ = std::move(item);
        }
        session.close();
        return;
    }
}

void WindowsAndroidClipboard::receive(const adb::ClipEvent& event) {
    using Kind = adb::ClipEvent::Kind;
    if (event.kind == Kind::stored) {
        std::unique_lock lock(mutex_);
        const auto sent = waiting_.find(event.sequence);
        if (sent == waiting_.end()) return;
        if (event.result == 0) {
            echo_.stored(sent->second);
            ++state_.sent;
        }
        waiting_.erase(sent);
        lock.unlock();
        if (event.result) note("phone_refused_text_" + std::to_string(event.result));
        return;
    }
    if (event.kind == Kind::note) {
        note("phone_" + printable(event.text, 60));
        return;
    }
    if (event.kind != Kind::text || !receive_.load()) return;
    const auto wide = utf8ToStrictWide(event.text);
    const auto hash = hashOf(event.text);
    if (!wide || !hash) {
        note("text_rejected");
        return;
    }
    std::string name;
    {
        std::lock_guard lock(mutex_);
        if (!echo_.shouldReceive(*hash, event.catchUp, Clock::now())) return;
        name = state_.deviceName;
    }
    const bool written = writeWindowsClipboardText(*wide);
    note(written ? "received" : "windows_clipboard_busy");
    {
        std::lock_guard lock(mutex_);
        state_.received += written;
    }
    // The clipboard write tells capture to ignore it, so history is written
    // here. What the phone marked sensitive stays out, as private copies on
    // this PC do.
    if (event.sensitive) return;
    if (auto item = iphoneHistoryItem(&event.text, nullptr, nullptr)) {
        item->source = phoneHistorySource("android", name, "Android");
        item->capturedAtMs = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
        iphoneClipInbox.push(std::move(*item));
    }
}

void WindowsAndroidClipboard::publish(const sync::CaptureSource& source, const ClipboardPayload& payload) noexcept {
    try {
        if (!running_.load() || stopping_.load() || !send_.load()) return;
        const std::string_view id(source.id);
        if (id.starts_with("android:") || id.starts_with("iphone:")) return;
        {
            std::lock_guard lock(mutex_);
            auto checked = source;
            checked.privacyExcluded = false; // decided by the include-password-managers setting
            if (!sync::sourceAllowed(policy_, checked)) return;
        }
        const auto projected = sync::projectAutoPayload(payload, false);
        if (!projected) return; // text only for now
        const auto& bytes = projected->formats().front().bytes;
        std::span<const std::uint8_t> text;
        for (std::size_t at = 0; at + 1 < bytes.size(); at += 2) {
            if (bytes[at] || bytes[at + 1]) continue;
            text = std::span(bytes).first(at + 2);
            break;
        }
        if (!core::validText(text)) return;
        auto utf8 = utf16LeBytesToUtf8(text.first(text.size() - 2));
        const auto hash = utf8 ? hashOf(*utf8) : std::nullopt;
        if (!hash) {
            note("text_not_sent_size_or_encoding");
            return;
        }
        {
            std::lock_guard lock(mutex_);
            const auto now = Clock::now();
            if (!echo_.shouldSend(*hash, now)) return;
            outgoing_ = Outgoing{std::move(*utf8), *hash, source.privacyExcluded, now};
        }
        wake_.notify_all();
    } catch (...) {}
}

// ------------------------------ pairing ------------------------------

AndroidPairResult pairAndroidPhone(const AndroidPairRequest& request, const std::atomic_bool& cancel,
                                   const std::function<void(AndroidPairStep)>& progress) noexcept {
    using Result = AndroidPairResult;
    try {
        // One key for this PC, so pairing again does not fill the phone's list.
        auto record = loadAndroidPairing().value_or(AndroidPairingRecord{});
        auto key = record.key.empty() ? nullptr : adb::AdbKey::import(record.key);
        if (!key) {
            key = adb::AdbKey::generate();
            const auto blob = key ? key->exportPrivate() : std::nullopt;
            if (!blob) return Result::saveFailed;
            record = {};
            record.key = *blob;
        }
        const auto fresh = adb::PhoneIdentity::create();
        if (!fresh) return Result::saveFailed;
        const auto folder = record.identity.folder;
        record.identity = *fresh;
        if (!folder.empty()) record.identity.folder = folder;

        progress(AndroidPairStep::waitingForPhone);
        std::vector<IPhoneEndpoint> targets;
        std::string host;
        if (!request.pairEndpoint.empty()) {
            const auto typed = parseIPhoneEndpoint(request.pairEndpoint, 0);
            if (!typed || !typed->port) return Result::phoneNotFound;
            targets.push_back(*typed);
        } else {
            AndroidBrowser browser(kAndroidPairingService);
            if (!browser.running()) return Result::noNetwork;
            std::uint64_t seen = 0;
            // With a QR code the user still has to walk through the phone's settings.
            for (const auto end = Clock::now() + (request.instance.empty() ? 20s : 600s); targets.empty();) {
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
                if (cancel.load()) return Result::cancelled;
                if (left <= 0) return Result::phoneNotFound;
                browser.wait(seen, static_cast<int>(left), &cancel);
                auto found = browser.found();
                if (request.instance.empty()) {
                    // Left over from an earlier QR code of ours.
                    std::erase_if(found, [](const auto& one) { return one.instance.starts_with("daste-"); });
                    if (found.size() > 1) return Result::severalPhones;
                    if (!found.empty()) targets = found.front().endpoints;
                } else {
                    for (const auto& one : found) if (one.instance == request.instance) targets = one.endpoints;
                }
            }
        }
        progress(AndroidPairStep::pairing);
        adb::PairingOutcome outcome;
        // A connection that breaks before the phone has judged the code costs
        // nothing, so each address gets a second chance.
        for (std::size_t i = 0; i < 2 * targets.size(); ++i) {
            const auto& target = targets[i % targets.size()];
            if (cancel.load()) return Result::cancelled;
            auto stream = connectWinsockStream(target, kDialMs, &cancel);
            if (!stream) continue;
            outcome = adb::pairWithPhone(std::move(stream), *key, request.password, computerLabel());
            if (outcome.result == adb::PairingResult::paired) host = hostOf(target);
            if (outcome.result != adb::PairingResult::connectionLost) break;
        }
        if (cancel.load()) return Result::cancelled;
        if (outcome.result == adb::PairingResult::wrongPassword) return Result::wrongCode;
        if (outcome.result != adb::PairingResult::paired) return Result::connectionLost;
        record.deviceId = outcome.deviceId;
        record.lastHost = host;

        progress(AndroidPairStep::connecting);
        std::unique_ptr<adb::AdbConnection> link;
        const auto tryAll = [&](const std::vector<IPhoneEndpoint>& endpoints) {
            for (const auto& endpoint : endpoints) {
                if (cancel.load() || link) return;
                if (auto stream = connectWinsockStream(endpoint, kDialMs, &cancel))
                    link = adb::AdbConnection::connect(std::move(stream), *key, kConnectMs);
            }
        };
        const auto typed = request.connectEndpoint.empty() ? std::nullopt : parseIPhoneEndpoint(request.connectEndpoint, 0);
        const auto tryTyped = [&] { if (typed && typed->port) tryAll({*typed}); };
        tryTyped();
        if (!link) {
            AndroidBrowser browser(kAndroidConnectService, {}, host);
            std::uint64_t seen = 0;
            for (const auto end = Clock::now() + 20s; !link && !cancel.load();) {
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
                if (left <= 0) break;
                // News is tried at once, and what is known again every two seconds.
                browser.wait(seen, static_cast<int>((std::min<long long>)(left, 2000)), &cancel);
                for (const auto& one : browser.found()) if (announces(one, record.deviceId)) tryAll(one.endpoints);
                tryTyped();
            }
        }
        if (cancel.load()) return Result::cancelled;
        if (!link) return Result::connectionNotFound;
        record.deviceName = printable(link->model(), 64);
        progress(AndroidPairStep::startingHelper);
        if (!adb::AndroidClipSession::enroll(*link, record.identity)) return Result::connectionLost;
        if (!saveAndroidPairing(record)) return Result::saveFailed;
        const auto session = adb::AndroidClipSession::open(*link, record.identity, androidHelperProgram());
        return session ? Result::paired : Result::helperFailed;
    } catch (...) {
        return AndroidPairResult::connectionLost;
    }
}
} // namespace dk::win32
