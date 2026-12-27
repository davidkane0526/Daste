#include "AdbConnection.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>

namespace dk::sync::adb {
namespace {
using View = std::span<const std::uint8_t>;
using Clock = std::chrono::steady_clock;

constexpr std::uint32_t command(const char (&name)[5]) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(name[0])) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(name[1])) << 8 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(name[2])) << 16 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(name[3])) << 24;
}
constexpr std::uint32_t kConnect = command("CNXN"), kStartTls = command("STLS"), kOpen = command("OPEN"),
    kOkay = command("OKAY"), kClose = command("CLSE"), kWrite = command("WRTE");
constexpr std::uint32_t kProtocol = 0x01000001, kTlsVersion = 0x01000000, kMaxPayload = 256 * 1024;
constexpr std::size_t kHeader = 24, kMaxOutput = 1024 * 1024, kMaxHeld = 2 * 1024 * 1024;

struct Message {
    std::uint32_t command = 0, arg0 = 0, arg1 = 0;
    Bytes body;
};

void put32(Bytes& out, std::uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> 8 * i)); }
std::uint32_t get32(const std::uint8_t* p) {
    return p[0] | std::uint32_t{p[1]} << 8 | std::uint32_t{p[2]} << 16 | std::uint32_t{p[3]} << 24;
}

int left(Clock::time_point end) {
    return static_cast<int>(std::max<long long>(0, std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count()));
}

bool send(apple::IByteStream& link, std::uint32_t what, std::uint32_t arg0, std::uint32_t arg1, View body, int timeoutMs = 10000) {
    Bytes out;
    out.reserve(kHeader + body.size());
    put32(out, what);
    put32(out, arg0);
    put32(out, arg1);
    put32(out, static_cast<std::uint32_t>(body.size()));
    put32(out, 0);  // no checksum since protocol 0x01000001
    put32(out, ~what);
    out.insert(out.end(), body.begin(), body.end());
    return link.writeAll(out, timeoutMs);
}

// Waits as long as it takes when `end` is empty. IByteStream does not say
// whether nullopt was a timeout, so an early nullopt counts as an error.
bool readFully(apple::IByteStream& link, std::span<std::uint8_t> out, std::optional<Clock::time_point> end) {
    while (!out.empty()) {
        const int wait = end ? left(*end) : 60000;
        if (!wait) return false;
        const auto begin = Clock::now();
        const auto got = link.readSome(out, wait);
        if (got) {
            if (!*got) return false;
            out = out.subspan(*got);
        } else if (end || Clock::now() - begin < std::chrono::milliseconds(wait - 1000)) {
            return false;
        }
    }
    return true;
}

std::optional<Message> receive(apple::IByteStream& link, std::optional<Clock::time_point> end, const char** why = nullptr) {
    std::array<std::uint8_t, kHeader> head{};
    if (why) *why = "read";
    if (!readFully(link, head, end)) return {};
    Message out{get32(&head[0]), get32(&head[4]), get32(&head[8]), {}};
    const auto size = get32(&head[12]);
    if (why) *why = size > kMaxPayload ? "size" : "header";
    if (get32(&head[20]) != ~out.command || size > kMaxPayload) return {};
    if (why) *why = "body";
    out.body.resize(size);
    if (size && !readFully(link, out.body, end)) return {};
    return out;
}

struct Stream {
    std::uint32_t local = 0, remote = 0;
    bool answered = false, closed = false, mayWrite = false;
    std::deque<Bytes> blocks; // received and not yet acknowledged
    std::size_t blockAt = 0, held = 0;
};
} // namespace

struct AdbConnection::Core {
    std::unique_ptr<apple::IByteStream> link;
    std::size_t maxPayload = 4096;
    std::mutex mutex;
    std::condition_variable changed;
    std::map<std::uint32_t, std::shared_ptr<Stream>> streams;
    std::uint32_t nextId = 1;
    bool dead = false;
    const char* why = "";

    void end(const char* reason) noexcept {
        {
            std::lock_guard lock(mutex);
            if (!dead) why = reason;
            dead = true;
        }
        changed.notify_all();
        link->close();
    }

    bool handle(Message message) {
        std::unique_lock lock(mutex);
        if (message.command == kOpen) {
            // Nothing in Daste offers a service to the phone.
            lock.unlock();
            return send(*link, kClose, 0, message.arg0, {});
        }
        const auto found = streams.find(message.arg1);
        if (found == streams.end()) return true;  // closed a moment ago
        auto& stream = *found->second;
        if (message.command == kOkay) {
            if (stream.answered && stream.remote != message.arg0) return true;
            stream.remote = message.arg0;
            stream.answered = stream.mayWrite = true;
        } else if (message.command == kWrite) {
            // Normally one block per OKAY, but phones do send the next one early.
            if (stream.remote != message.arg0) return true;
            if (message.body.empty()) {
                lock.unlock();
                return send(*link, kOkay, message.arg1, message.arg0, {});
            }
            stream.held += message.body.size();
            if (stream.held > kMaxHeld) return false;
            stream.blocks.push_back(std::move(message.body));
        } else if (message.command == kClose) {
            stream.answered = stream.closed = true;
            streams.erase(found);
        }
        lock.unlock();
        changed.notify_all();
        return true;
    }

    void run() {
        const char* reason = "";
        while (auto message = receive(*link, {}, &reason)) {
            reason = "order";
            if (!handle(std::move(*message))) break;
        }
        end(reason);
    }
};

namespace {
template <class Core>
class ServiceStream final : public apple::IByteStream {
public:
    ServiceStream(std::shared_ptr<Core> core, std::shared_ptr<Stream> stream) : core_(std::move(core)), stream_(std::move(stream)) {}
    ~ServiceStream() override { close(); }

    bool writeAll(View data, int timeoutMs) override {
        const auto end = Clock::now() + std::chrono::milliseconds(timeoutMs);
        std::lock_guard writing(writeMutex_);  // blocks of one writeAll stay together
        while (!data.empty()) {
            std::unique_lock lock(core_->mutex);
            if (!core_->changed.wait_until(lock, end, [&] { return stream_->mayWrite || gone(); }) || gone()) return false;
            stream_->mayWrite = false;
            const auto part = data.first(std::min(data.size(), core_->maxPayload));
            lock.unlock();
            if (!send(*core_->link, kWrite, stream_->local, stream_->remote, part, std::max(left(end), 1000))) return false;
            data = data.subspan(part.size());
        }
        return true;
    }

    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) override {
        std::unique_lock lock(core_->mutex);
        const bool ready = core_->changed.wait_for(lock, std::chrono::milliseconds(timeoutMs),
            [&] { return !stream_->blocks.empty() || gone(); });
        if (!ready) return {};
        if (stream_->blocks.empty()) return 0;
        const auto& block = stream_->blocks.front();
        const auto count = std::min(out.size(), block.size() - stream_->blockAt);
        std::copy_n(block.begin() + static_cast<std::ptrdiff_t>(stream_->blockAt), count, out.begin());
        stream_->blockAt += count;
        if (stream_->blockAt == block.size()) {
            stream_->held -= block.size();
            stream_->blocks.pop_front();
            stream_->blockAt = 0;
            const bool answer = !gone();
            lock.unlock();
            if (answer) send(*core_->link, kOkay, stream_->local, stream_->remote, {});
        }
        return count;
    }

    void close() noexcept override {
        {
            std::lock_guard lock(core_->mutex);
            if (stream_->closed || core_->dead) return;
            stream_->closed = true;
            core_->streams.erase(stream_->local);
        }
        core_->changed.notify_all();
        send(*core_->link, kClose, stream_->local, stream_->remote, {}, 2000);
    }

private:
    bool gone() const { return stream_->closed || core_->dead; }
    std::shared_ptr<Core> core_;
    std::shared_ptr<Stream> stream_;
    std::mutex writeMutex_;
};
} // namespace

std::unique_ptr<AdbConnection> AdbConnection::connect(std::unique_ptr<apple::IByteStream> transport, const AdbKey& key,
                                                      int timeoutMs, AdbFailure* failure) {
    const auto end = Clock::now() + std::chrono::milliseconds(timeoutMs);
    const auto fail = [&](AdbFailure why) -> std::unique_ptr<AdbConnection> {
        if (failure) *failure = why;
        return {};
    };
    if (failure) *failure = AdbFailure::none;
    if (!transport) return fail(AdbFailure::connectionLost);
    static constexpr std::string_view banner = "host::features=shell_v2,cmd";
    const View hello(reinterpret_cast<const std::uint8_t*>(banner.data()), banner.size());
    if (!send(*transport, kConnect, kProtocol, kMaxPayload, hello, left(end))) return fail(AdbFailure::connectionLost);
    const auto first = receive(*transport, end);
    if (!first) return fail(AdbFailure::connectionLost);
    // Anything but TLS (the old port 5555 mode) would carry the clipboard unencrypted.
    if (first->command != kStartTls) return fail(AdbFailure::notWirelessDebugging);
    if (!send(*transport, kStartTls, kTlsVersion, 0, {}, left(end))) return fail(AdbFailure::connectionLost);
    auto tls = AdbTls::connect(std::move(transport), key, left(end));
    if (!tls) return fail(AdbFailure::handshake);
    // In TLS 1.3 the phone judges our key only after our side is done.
    const auto greeting = receive(*tls, end);
    if (!greeting || greeting->command != kConnect) return fail(AdbFailure::notPaired);
    const std::string text(greeting->body.begin(), greeting->body.end());
    if (text.rfind("device::", 0) != 0 || greeting->arg0 < kProtocol || greeting->arg1 < 4096 ||
        text.find("shell_v2") == std::string::npos) return fail(AdbFailure::notWirelessDebugging);

    auto core = std::make_shared<Core>();
    core->link = std::move(tls);
    core->maxPayload = std::min<std::size_t>(greeting->arg1, kMaxPayload);
    std::unique_ptr<AdbConnection> out(new AdbConnection(core));
    static constexpr std::string_view field = "ro.product.model=";
    if (const auto at = text.find(field); at != std::string::npos) {
        const auto from = at + field.size();
        out->model_ = text.substr(from, std::min<std::size_t>(text.find(';', from) - from, 64));
    }
    out->reader_ = std::thread([core] { core->run(); });
    return out;
}

AdbConnection::~AdbConnection() {
    close();
    if (reader_.joinable()) reader_.join();
}

bool AdbConnection::alive() const noexcept {
    std::lock_guard lock(core_->mutex);
    return !core_->dead;
}

const char* AdbConnection::endedBy() const noexcept {
    std::lock_guard lock(core_->mutex);
    return core_->why;
}

void AdbConnection::close() noexcept { core_->end("closed"); }

std::unique_ptr<apple::IByteStream> AdbConnection::open(std::string_view service, int timeoutMs) {
    const auto end = Clock::now() + std::chrono::milliseconds(timeoutMs);
    auto stream = std::make_shared<Stream>();
    {
        std::lock_guard lock(core_->mutex);
        if (core_->dead) return {};
        stream->local = core_->nextId++;
        core_->streams.emplace(stream->local, stream);
    }
    Bytes name(service.begin(), service.end());
    name.push_back(0);
    auto out = std::make_unique<ServiceStream<Core>>(core_, stream);
    if (!send(*core_->link, kOpen, stream->local, 0, name, std::max(left(end), 1))) return {};
    std::unique_lock lock(core_->mutex);
    const bool answered = core_->changed.wait_until(lock, end, [&] { return stream->answered || core_->dead; });
    // A quick command may be accepted, answered and closed before we wake up;
    // its answer is still to be read. The phone's number is set on acceptance.
    const bool usable = answered && stream->remote != 0 && (!core_->dead || !stream->blocks.empty());
    lock.unlock();
    if (!usable) return {};
    return out;
}

std::optional<AdbConnection::Output> AdbConnection::shell(std::string_view command, View input, int timeoutMs) {
    constexpr std::uint8_t kStdin = 0, kStdout = 1, kStderr = 2, kExit = 3, kCloseStdin = 4;
    const auto end = Clock::now() + std::chrono::milliseconds(timeoutMs);
    const auto stream = open("shell,v2,raw:" + std::string(command), timeoutMs);
    if (!stream) return {};
    const auto packet = [](std::uint8_t id, View body) {
        Bytes out{id};
        put32(out, static_cast<std::uint32_t>(body.size()));
        out.insert(out.end(), body.begin(), body.end());
        return out;
    };
    // A command that ends without reading its input closes the stream early;
    // its exit code then says what happened.
    for (auto rest = input; !rest.empty();) {
        const auto part = rest.first(std::min<std::size_t>(rest.size(), 32 * 1024));
        if (!stream->writeAll(packet(kStdin, part), left(end))) break;
        rest = rest.subspan(part.size());
    }
    stream->writeAll(packet(kCloseStdin, {}), left(end));
    Output out;
    for (;;) {
        std::array<std::uint8_t, 5> head{};
        if (!stream->readExact(head, left(end))) return {};
        const auto size = get32(&head[1]);
        if (size > kMaxOutput) return {};
        Bytes body(size);
        if (size && !stream->readExact(body, left(end))) return {};
        if (head[0] == kExit) {
            if (body.size() != 1) return {};
            out.exitCode = body[0];
            return out;
        }
        if (head[0] != kStdout && head[0] != kStderr) continue;
        auto& text = head[0] == kStdout ? out.text : out.errors;
        if (text.size() + body.size() > kMaxOutput) return {};
        text.append(body.begin(), body.end());
    }
}
} // namespace dk::sync::adb
