#include "AndroidClipSession.h"
#include <algorithm>
#include <chrono>

namespace dk::sync::adb {
using namespace apple::crypto;

namespace {
using View = std::span<const std::uint8_t>;
// Message types and layout: android-helper/src/daste/clip/Wire.java
constexpr std::uint8_t kHello = 1, kAuth = 2, kReady = 3, kClip = 4, kSet = 5, kAck = 6, kPing = 7, kPong = 8, kNote = 10, kStatus = 12;
constexpr std::uint8_t kVersion = 1, kSensitive = 1, kCatchUp = 2;
constexpr std::size_t kMaxFrame = AndroidClipSession::maxText + 64;

View bytes(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }

std::string hex(View data) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (const auto b : data) {
        out.push_back(digits[b >> 4]);
        out.push_back(digits[b & 15]);
    }
    return out;
}

// Only text built here from hex digits goes into a shell command.
std::string folderOf(const PhoneIdentity& identity) { return "/data/local/tmp/daste-" + identity.folder; }
bool valid(const PhoneIdentity& identity) {
    return identity.folder.size() == 8 && identity.folder.find_first_not_of("0123456789abcdef") == std::string::npos;
}

// On a rooted phone adbd may run as root, and then all we write is root's. The
// helper gives root up, because the clipboard wants the shell user, and could
// not read its own secret. Also repairs folders of Daste before Alpha 241.
std::string shellOwns(const std::string& folder) {
    return "if [ \"$(id -u)\" = 0 ]; then chown -hR 2000:2000 " + folder + "; fi";
}

std::string stopCommand(const std::string& folder) {
    // The pid file may be stale, so the process must also carry our name and folder.
    return "p=$(cat " + folder + "/pid 2>/dev/null); case \"$p\" in ''|*[!0-9]*) ;; *) "
           "if tr '\\0' ' ' </proc/$p/cmdline 2>/dev/null | grep -q 'daste.clip.Main .*" + folder + "'; then kill $p; fi ;; esac; "
           "rm -f " + folder + "/pid";
}

// What the phone printed, as short plain lines.
void addLines(std::vector<std::string>* out, std::string_view label, std::string_view text, std::size_t most) {
    if (!out) return;
    for (std::size_t at = 0; at < text.size() && most; ) {
        const auto end = std::min(text.find('\n', at), text.size());
        std::string line;
        for (const char c : text.substr(at, std::min<std::size_t>(end - at, 220))) line.push_back(c >= 32 && c < 127 ? c : '?');
        if (!line.empty()) {
            out->push_back(std::string(label) + line);
            --most;
        }
        at = end + 1;
    }
}

std::optional<std::array<std::uint8_t, 32>> proof(const PhoneIdentity& identity, std::string_view role, View first, View second) {
    Bytes data;
    for (const auto part : {bytes(role), first, second}) data.insert(data.end(), part.begin(), part.end());
    return hmacSha256(identity.secret, data);
}
} // namespace

std::optional<PhoneIdentity> PhoneIdentity::create() {
    PhoneIdentity out;
    std::array<std::uint8_t, 4> id{};
    if (!randomBytes(id) || !randomBytes(out.secret)) return {};
    out.folder = hex(id);
    return out;
}

bool AndroidClipSession::enroll(AdbConnection& adb, const PhoneIdentity& identity) {
    if (!valid(identity)) return false;
    const auto folder = folderOf(identity);
    // Through stdin: other shell programs on the phone can read command lines.
    auto secret = hex(identity.secret);
    const auto done = adb.shell("umask 077; mkdir -p " + folder + " && chmod 700 " + folder + " && cat >" + folder + "/secret && " + shellOwns(folder), bytes(secret));
    std::fill(secret.begin(), secret.end(), '\0');
    return done && done->exitCode == 0;
}

bool AndroidClipSession::remove(AdbConnection& adb, const PhoneIdentity& identity) {
    if (!valid(identity)) return false;
    const auto folder = folderOf(identity);
    const auto done = adb.shell(stopCommand(folder) + "; rm -rf " + folder);
    return done && done->exitCode == 0;
}

bool AndroidClipSession::send(std::uint8_t type, View body) {
    const auto size = static_cast<std::uint32_t>(body.size() + 1);
    Bytes out{static_cast<std::uint8_t>(size >> 24), static_cast<std::uint8_t>(size >> 16),
              static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size), type};
    out.insert(out.end(), body.begin(), body.end());
    const bool sent = stream_->writeAll(out, 10000);
    secureZero(out);
    return sent;
}

std::optional<std::pair<std::uint8_t, Bytes>> AndroidClipSession::receive(int timeoutMs) {
    std::array<std::uint8_t, 4> head{};
    if (!stream_->readExact(head, timeoutMs)) return {};
    const std::size_t size = std::size_t{head[0]} << 24 | std::size_t{head[1]} << 16 | std::size_t{head[2]} << 8 | head[3];
    if (!size || size > kMaxFrame) return {};
    Bytes body(size);
    if (!stream_->readExact(body, 10000)) return {};
    const auto type = body[0];
    body.erase(body.begin());
    return std::pair{type, std::move(body)};
}

bool AndroidClipSession::authenticate(const PhoneIdentity& identity, bool& answered) {
    answered = false;
    const auto hello = receive(8000);
    if (!hello || hello->first != kHello || hello->second.size() != 33 || hello->second[0] != kVersion) return false;
    const View theirs = View(hello->second).subspan(1);
    std::array<std::uint8_t, 32> ours{};
    if (!randomBytes(ours)) return false;
    const auto mine = proof(identity, "daste-pc", theirs, ours), expected = proof(identity, "daste-phone", ours, theirs);
    if (!mine || !expected) return false;
    Bytes auth(ours.begin(), ours.end());
    auth.insert(auth.end(), mine->begin(), mine->end());
    if (!send(kAuth, auth)) return false;
    const auto ready = receive(8000);
    // The helper hangs up when our proof is wrong, so silence is also an answer.
    answered = true;
    if (!ready || ready->first != kReady || ready->second.size() < 32 ||
        !constantTimeEqual(View(ready->second).first(32), *expected)) return false;
    const std::string text(ready->second.begin() + 32, ready->second.end());
    for (std::size_t at = 0; at < text.size();) {
        const auto end = std::min(text.find('\n', at), text.size());
        const auto line = text.substr(at, end - at);
        if (const auto eq = line.find('='); eq != std::string::npos && info_.size() < 64) info_[line.substr(0, eq)] = line.substr(eq + 1);
        at = end + 1;
    }
    return true;
}

std::unique_ptr<AndroidClipSession> AndroidClipSession::open(AdbConnection& adb, const PhoneIdentity& identity, View helper,
                                                             SessionFailure* failure, std::vector<std::string>* details) {
    const auto fail = [&](SessionFailure why) -> std::unique_ptr<AndroidClipSession> {
        if (failure) *failure = adb.alive() ? why : SessionFailure::connectionLost;
        return {};
    };
    if (failure) *failure = SessionFailure::none;
    const auto helperHash = sha256(helper);
    if (!valid(identity) || helper.empty() || !helperHash) return fail(SessionFailure::helperFailed);
    // The name changes with the helper, so an updated Daste never talks to an old one.
    const auto id = proof(identity, "socket", *helperHash, {});
    if (!id) return fail(SessionFailure::helperFailed);
    const auto name = "daste-clip-" + hex(View(*id).first(8));
    bool reached = false; // something listens there, whatever it then says
    const auto attach = [&](bool& answered) -> std::unique_ptr<AndroidClipSession> {
        auto stream = adb.open("localabstract:" + name, 8000);
        if (!stream) return {};
        reached = true;
        std::unique_ptr<AndroidClipSession> session(new AndroidClipSession(std::move(stream)));
        return session->authenticate(identity, answered) ? std::move(session) : nullptr;
    };
    bool answered = false;
    if (auto session = attach(answered)) return session;
    if (answered) return fail(SessionFailure::wrongPhone);

    // Not running: the first start, a phone restart, or Android ended it with adbd.
    const auto folder = folderOf(identity), jar = folder + "/daste-clip.jar";
    const auto state = adb.shell("[ -f " + folder + "/secret ] || exit 9; sha256sum " + jar + " 2>/dev/null; true");
    if (!state) return fail(SessionFailure::connectionLost);
    if (state->exitCode == 9) return fail(SessionFailure::forgotten);
    const auto wanted = hex(*helperHash);
    if (state->text.rfind(wanted, 0) != 0) {
        // Newer Android versions refuse to load code from a writable file.
        const auto pushed = adb.shell("rm -f " + jar + "; cat >" + jar + " && chmod 400 " + jar + " && sha256sum " + jar, helper, 30000);
        if (!pushed || pushed->exitCode != 0 || pushed->text.rfind(wanted, 0) != 0) {
            addLines(details, "", !pushed ? "copy: no answer" : "copy: exit " + std::to_string(pushed->exitCode), 1);
            if (pushed) addLines(details, "copy: ", pushed->errors + pushed->text, 4);
            return fail(SessionFailure::helperFailed);
        }
    }
    const auto run = " app_process /system/bin daste.clip.Main " + name + " " + folder + " catchup";
    const auto log = folder + "/log";
    const auto waitFor = [&](std::unique_ptr<apple::IByteStream> keeper) -> std::unique_ptr<AndroidClipSession> {
        int looks = 0;
        for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(12); std::chrono::steady_clock::now() < end && adb.alive();) {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            if (auto session = attach(answered)) {
                session->keeper_ = std::move(keeper);
                return session;
            }
            if (answered) return {};
            // It says so itself when it cannot start.
            if (++looks % 5 == 0)
                if (const auto ended = adb.shell("grep -q 'daste-clip: fatal' " + log); ended && ended->exitCode == 0) return {};
        }
        return {};
    };
    // In the background it survives a lost connection. The phone's own command
    // may end before the helper listens.
    const auto prepare = stopCommand(folder) + "; rm -f " + log + "; " + shellOwns(folder);
    const auto started = adb.shell(prepare + "; cd " + folder + "; CLASSPATH=" + jar + " setsid" + run +
                                   " </dev/null >" + log + " 2>&1 &");
    if (!started) return fail(SessionFailure::connectionLost);
    if (auto session = waitFor({})) return session;
    if (answered) return fail(SessionFailure::wrongPhone);
    const auto report = [&](std::string_view label) {
        if (!details || !adb.alive()) return;
        if (const auto said = adb.shell("p=$(cat " + folder + "/pid 2>/dev/null); if [ -n \"$p\" ] && [ -d /proc/$p ]; then echo running; else echo not running; fi; "
                                        "tail -n 24 " + log + " 2>&1"))
            addLines(details, label, said->text, 25);
        addLines(details, label, reached ? "answers but hangs up" : "does not answer", 1);
    };
    report("background: ");
    // Some systems end what a finished shell leaves behind, so keep the shell.
    reached = false;
    if (adb.alive()) {
        const auto stopped = adb.shell(prepare);
        auto keeper = stopped ? adb.open("shell,v2,raw:cd " + folder + "; export CLASSPATH=" + jar + "; exec" + run + " >" + log + " 2>&1", 8000) : nullptr;
        if (keeper) {
            if (auto session = waitFor(std::move(keeper))) return session;
            if (answered) return fail(SessionFailure::wrongPhone);
            report("foreground: ");
        }
    }
    if (details && adb.alive())
        if (const auto phone = adb.shell("for k in manufacturer model; do getprop ro.product.$k; done; getprop ro.build.version.release; "
                                         "getprop ro.build.version.sdk; getprop ro.build.display.id; id"))
            addLines(details, "phone: ", phone->text, 6);
    return fail(SessionFailure::helperFailed);
}

bool AndroidClipSession::sendText(std::uint32_t sequence, std::string_view utf8, bool sensitive) {
    if (utf8.empty() || utf8.size() > maxText) return false;
    Bytes body{static_cast<std::uint8_t>(sequence >> 24), static_cast<std::uint8_t>(sequence >> 16),
               static_cast<std::uint8_t>(sequence >> 8), static_cast<std::uint8_t>(sequence),
               sensitive ? kSensitive : std::uint8_t{0}};
    const auto text = bytes(utf8);
    body.insert(body.end(), text.begin(), text.end());
    const bool sent = send(kSet, body);
    secureZero(body);
    return sent;
}

bool AndroidClipSession::ping() { return send(kPing, {}); }

std::optional<ClipEvent> AndroidClipSession::next(int timeoutMs) {
    for (;;) {
        const auto frame = receive(timeoutMs);
        if (!frame) return {};
        const auto& [type, body] = *frame;
        ClipEvent out;
        if (type == kClip && body.size() > 1) {
            out.kind = ClipEvent::Kind::text;
            out.sensitive = (body[0] & kSensitive) != 0;
            out.catchUp = (body[0] & kCatchUp) != 0;
            out.text.assign(body.begin() + 1, body.end());
        } else if (type == kAck && body.size() == 5) {
            out.kind = ClipEvent::Kind::stored;
            out.sequence = std::uint32_t{body[0]} << 24 | std::uint32_t{body[1]} << 16 | std::uint32_t{body[2]} << 8 | body[3];
            out.result = body[4];
        } else if (type == kNote || type == kStatus) {
            out.kind = type == kNote ? ClipEvent::Kind::note : ClipEvent::Kind::status;
            out.text.assign(body.begin(), body.end());
        } else if (type == kPong) {
            out.kind = ClipEvent::Kind::pong;
        } else {
            continue;
        }
        return out;
    }
}
} // namespace dk::sync::adb
