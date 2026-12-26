#include "WindowsAndroidDiscovery.h"
#include <windows.h>
#include <iphlpapi.h>
#include <mstcpip.h>
#include <windns.h>
#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <unordered_map>

namespace dk::win32 {
namespace {
using Clock = std::chrono::steady_clock;
constexpr std::size_t kMaxInstances = 32, kMaxAddresses = 8;

std::string lowerName(std::string_view name) {
    while (!name.empty() && name.back() == '.') name.remove_suffix(1);
    std::string out(name);
    for (char& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

struct Card {
    ULONG v4Index = 0, v6Index = 0;
    std::vector<in_addr> v4;
    std::vector<in6_addr> v6;
};

std::vector<Card> activeCards() {
    std::vector<std::byte> bytes(16 * 1024);
    ULONG size = static_cast<ULONG>(bytes.size());
    constexpr ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    auto query = [&] {
        return GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data()), &size);
    };
    ULONG status = query();
    if (status == ERROR_BUFFER_OVERFLOW && size <= 256 * 1024) {
        bytes.resize(size);
        status = query();
    }
    std::vector<Card> out;
    if (status != NO_ERROR) return out;
    for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data()); a && out.size() < 12; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        Card card{a->IfIndex, a->Ipv6IfIndex, {}, {}};
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const auto* address = u->Address.lpSockaddr;
            if (!address) continue;
            if (address->sa_family == AF_INET) {
                const in_addr v4 = reinterpret_cast<const sockaddr_in*>(address)->sin_addr;
                const auto host = ntohl(v4.s_addr);
                if (host >> 16 != 0xA9FE && host >> 24 != 0 && host >> 24 != 127 && host >> 24 < 224) card.v4.push_back(v4);
            } else if (address->sa_family == AF_INET6 && a->Ipv6IfIndex) {
                const in6_addr v6 = reinterpret_cast<const sockaddr_in6*>(address)->sin6_addr;
                if (IN6_IS_ADDR_LINKLOCAL(&v6)) card.v6.push_back(v6);
            }
        }
        if (!card.v4.empty() || !card.v6.empty()) out.push_back(std::move(card));
    }
    return out;
}

struct MulticastSocket {
    SOCKET socket = INVALID_SOCKET;
    ULONG v6Index = 0;
    bool v6 = false, shared = false; // shared: port 5353, hears every answer
};

template <class T> bool option(SOCKET s, int level, int name, const T& value) {
    return ::setsockopt(s, level, name, reinterpret_cast<const char*>(&value), sizeof(value)) == 0;
}

// A private port gets answers past a firewall that blocks strangers; port 5353
// also hears a phone that announces itself.
SOCKET openV4(in_addr local, bool shared) {
    const SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return s;
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = shared ? htonl(INADDR_ANY) : local.s_addr;
    at.sin_port = shared ? htons(5353) : 0;
    ip_mreq group{};
    group.imr_multiaddr.s_addr = htonl(0xE00000FB);
    group.imr_interface = local;
    const BOOL reuse = TRUE;
    const DWORD ttl = 255;
    if ((!shared || option(s, SOL_SOCKET, SO_REUSEADDR, reuse)) &&
        ::bind(s, reinterpret_cast<const sockaddr*>(&at), sizeof(at)) == 0 &&
        (!shared || option(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, group)) &&
        option(s, IPPROTO_IP, IP_MULTICAST_IF, local) && option(s, IPPROTO_IP, IP_MULTICAST_TTL, ttl)) return s;
    ::closesocket(s);
    return INVALID_SOCKET;
}

SOCKET openV6(const in6_addr& local, ULONG index, bool shared) {
    const SOCKET s = ::socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return s;
    sockaddr_in6 at{};
    at.sin6_family = AF_INET6;
    if (shared) {
        at.sin6_port = htons(5353);
    } else {
        at.sin6_addr = local;
        at.sin6_scope_id = index;
    }
    ipv6_mreq group{};
    group.ipv6mr_multiaddr.u.Byte[0] = 0xFF;
    group.ipv6mr_multiaddr.u.Byte[1] = 0x02;
    group.ipv6mr_multiaddr.u.Byte[15] = 0xFB;
    group.ipv6mr_interface = index;
    const BOOL reuse = TRUE;
    const DWORD card = index, hops = 255;
    if ((!shared || option(s, SOL_SOCKET, SO_REUSEADDR, reuse)) &&
        ::bind(s, reinterpret_cast<const sockaddr*>(&at), sizeof(at)) == 0 &&
        (!shared || option(s, IPPROTO_IPV6, IPV6_ADD_MEMBERSHIP, group)) &&
        option(s, IPPROTO_IPV6, IPV6_MULTICAST_IF, card) && option(s, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, hops)) return s;
    ::closesocket(s);
    return INVALID_SOCKET;
}

std::optional<IPhoneEndpoint> endpointOf(in_addr address, std::uint16_t port) {
    const auto host = ntohl(address.s_addr);
    if (!port || host >> 24 == 0 || host >> 24 == 127 || host >> 24 >= 224) return {};
    char text[INET_ADDRSTRLEN]{};
    if (!InetNtopA(AF_INET, &address, text, sizeof(text))) return {};
    return parseIPhoneEndpoint(text, port);
}

std::optional<IPhoneEndpoint> endpointOf(const in6_addr& address, std::uint16_t port, ULONG index) {
    if (!port || !IN6_IS_ADDR_LINKLOCAL(&address) || !index) return {};
    IPhoneEndpoint out;
    auto& at = reinterpret_cast<sockaddr_in6&>(out.addr);
    at.sin6_family = AF_INET6;
    at.sin6_addr = address;
    at.sin6_port = htons(port);
    at.sin6_scope_id = index;
    out.addrLen = sizeof(at);
    out.port = port;
    char text[INET6_ADDRSTRLEN]{};
    if (!InetNtopA(AF_INET6, &address, text, sizeof(text))) return {};
    out.display = "[" + std::string(text) + "%" + std::to_string(index) + "]:" + std::to_string(port);
    return out;
}
} // namespace

struct AndroidBrowser::Impl {
    explicit Impl(std::string_view wanted) : service(wanted), suffix("." + service) {}
    ~Impl() { if (wake) CloseHandle(wake); }

    const std::string service, suffix;
    mutable std::mutex mutex;
    mutable std::condition_variable changed;
    std::map<std::string, std::vector<IPhoneEndpoint>> instances;
    std::deque<std::pair<std::wstring, ULONG>> toResolve; // names from Windows' own resolver
    std::uint64_t version = 0;
    HANDLE wake = nullptr;
    std::atomic_bool stopping{false}, asked{false}, alive{false};
    std::thread thread;
    std::weak_ptr<void> owner;
    std::mutex notifying; // held while onChange runs, so that it never runs after the browser
    std::function<void()> onChange;
    in_addr host{};

    void add(std::string_view name, IPhoneEndpoint endpoint) {
        std::string key = lowerName(name);
        if (key.ends_with(suffix)) key.resize(key.size() - suffix.size());
        if (key.empty() || key.size() > 128) return;
        std::unique_lock lock(mutex);
        if (!instances.contains(key) && instances.size() >= kMaxInstances) return;
        auto& list = instances[key];
        const auto host = [](const IPhoneEndpoint& e) { return std::string_view(e.display).substr(0, e.display.rfind(':')); };
        // The phone uses a new port after every restart of the switch.
        if (!list.empty() && list.front().display == endpoint.display) return;
        std::erase_if(list, [&](const auto& old) { return host(old) == host(endpoint); });
        list.insert(list.begin(), std::move(endpoint));
        if (list.size() > kMaxAddresses) list.pop_back();
        ++version;
        changed.notify_all();
        lock.unlock();
        const std::lock_guard running(notifying);
        if (onChange && !stopping.load()) onChange();
    }

    void hear(std::span<const std::uint8_t> packet, const MulticastSocket& on, const sockaddr_storage& from) {
        for (const auto& found : parseMdnsResponsePacket(packet, service)) {
            if (!found.port) {
                ask(on, buildMdnsPtrQuery(found.instanceName, false), 33);
                continue;
            }
            bool any = false;
            for (const auto& v6 : found.ipv6s) if (auto e = endpointOf(v6, found.port, on.v6Index)) add(found.instanceName, std::move(*e));
            for (const auto& v4 : found.ipv4s) if (auto e = endpointOf(v4, found.port)) { add(found.instanceName, std::move(*e)); any = true; }
            if (any) continue;
            if (from.ss_family == AF_INET) {
                if (auto e = endpointOf(reinterpret_cast<const sockaddr_in&>(from).sin_addr, found.port)) add(found.instanceName, std::move(*e));
            } else if (from.ss_family == AF_INET6 && found.ipv6s.empty()) {
                if (auto e = endpointOf(reinterpret_cast<const sockaddr_in6&>(from).sin6_addr, found.port, on.v6Index)) add(found.instanceName, std::move(*e));
            }
        }
    }

    // `type` replaces the PTR type of a one-question packet: 12 PTR, 33 SRV.
    static void ask(const MulticastSocket& on, sync::apple::Bytes packet, std::uint8_t type, in_addr v4 = {}) {
        if (packet.size() < 16) return;
        packet[packet.size() - 3] = type;
        if (on.v6) {
            sockaddr_in6 to{};
            to.sin6_family = AF_INET6;
            to.sin6_port = htons(5353);
            to.sin6_addr.u.Byte[0] = 0xFF;
            to.sin6_addr.u.Byte[1] = 0x02;
            to.sin6_addr.u.Byte[15] = 0xFB;
            to.sin6_scope_id = on.v6Index;
            ::sendto(on.socket, reinterpret_cast<const char*>(packet.data()), static_cast<int>(packet.size()), 0,
                     reinterpret_cast<const sockaddr*>(&to), sizeof(to));
        } else {
            sockaddr_in to{};
            to.sin_family = AF_INET;
            to.sin_port = htons(5353);
            to.sin_addr.s_addr = v4.s_addr ? v4.s_addr : htonl(0xE00000FB);
            ::sendto(on.socket, reinterpret_cast<const char*>(packet.data()), static_cast<int>(packet.size()), 0,
                     reinterpret_cast<const sockaddr*>(&to), sizeof(to));
        }
    }

    void run(std::vector<MulticastSocket> sockets, std::vector<Card> cards);
};

namespace {
// Windows may call back after a cancel, so the callback gets a number and never
// a pointer. The table is deliberately never destroyed.
struct Request {
    std::weak_ptr<void> owner;
    void (*browsed)(void*, PCWSTR, ULONG) = nullptr;
    void (*resolved)(void*, PDNS_SERVICE_INSTANCE, ULONG) = nullptr;
    ULONG card = 0;
};
struct Requests {
    std::mutex mutex;
    std::uintptr_t serial = 0;
    std::unordered_map<std::uintptr_t, Request> active;
};
Requests& requests() {
    static auto* const table = new Requests;
    return *table;
}
std::uintptr_t enter(Request request) {
    auto& table = requests();
    std::lock_guard lock(table.mutex);
    table.active.emplace(++table.serial, std::move(request));
    return table.serial;
}
void leave(std::uintptr_t id) {
    auto& table = requests();
    std::lock_guard lock(table.mutex);
    table.active.erase(id);
}
std::optional<Request> lookup(void* context) {
    auto& table = requests();
    std::lock_guard lock(table.mutex);
    const auto it = table.active.find(reinterpret_cast<std::uintptr_t>(context));
    if (it == table.active.end()) return {};
    return it->second;
}

void WINAPI onBrowse(DWORD status, void* context, PDNS_RECORD records) noexcept {
    try {
        const auto request = lookup(context);
        const auto owner = request ? request->owner.lock() : nullptr;
        if (owner && status == ERROR_SUCCESS)
            for (auto* r = records; r; r = r->pNext)
                if (r->wType == DNS_TYPE_PTR && r->dwTtl && r->Data.PTR.pNameHost)
                    request->browsed(owner.get(), r->Data.PTR.pNameHost, request->card);
    } catch (...) {}
    if (records) DnsFree(records, DnsFreeRecordList);
}

void WINAPI onResolve(DWORD status, void* context, PDNS_SERVICE_INSTANCE instance) noexcept {
    try {
        const auto request = lookup(context);
        const auto owner = request ? request->owner.lock() : nullptr;
        if (owner && status == ERROR_SUCCESS && instance) request->resolved(owner.get(), instance, request->card);
    } catch (...) {}
    if (instance) DnsServiceFreeInstance(instance);
}

struct DnsCall {
    std::wstring name;
    std::uintptr_t id = 0;
    DNS_SERVICE_CANCEL cancel{};
    bool browse = false, pending = false;
    ~DnsCall() {
        if (id) leave(id);
        if (!pending) return;
        if (browse) DnsServiceBrowseCancel(&cancel);
        else DnsServiceResolveCancel(&cancel);
    }
};
} // namespace

void AndroidBrowser::Impl::run(std::vector<MulticastSocket> sockets, std::vector<Card> cards) {
    std::vector<std::unique_ptr<DnsCall>> browsing;
    std::deque<std::pair<Clock::time_point, std::unique_ptr<DnsCall>>> resolving;
    std::map<std::pair<std::wstring, ULONG>, Clock::time_point> lastResolve;
    Request request{owner,
        [](void* p, PCWSTR name, ULONG card) {
            auto& me = *static_cast<Impl*>(p);
            const auto length = wcsnlen(name, 256);
            if (!length || length == 256) return;
            std::lock_guard lock(me.mutex);
            if (me.toResolve.size() < 32) me.toResolve.emplace_back(std::wstring(name, length), card);
            SetEvent(me.wake);
        },
        [](void* p, PDNS_SERVICE_INSTANCE found, ULONG card) {
            auto& me = *static_cast<Impl*>(p);
            if (!found->pszInstanceName) return;
            std::string name;
            for (const wchar_t* c = found->pszInstanceName; *c && name.size() < 256; ++c) if (*c > 32 && *c < 127) name.push_back(static_cast<char>(*c));
            if (found->ip6Address) {
                in6_addr v6{};
                std::memcpy(&v6, found->ip6Address, sizeof(v6));
                if (auto e = endpointOf(v6, found->wPort, card)) me.add(name, std::move(*e));
            }
            if (found->ip4Address) {
                in_addr v4{};
                std::memcpy(&v4, found->ip4Address, sizeof(v4));
                if (auto e = endpointOf(v4, found->wPort)) me.add(name, std::move(*e));
            }
        }, 0};
    for (const auto& card : cards) {
        auto call = std::make_unique<DnsCall>();
        call->name.assign(service.begin(), service.end());
        call->browse = true;
        request.card = card.v4Index ? card.v4Index : card.v6Index;
        call->id = enter(request);
        DNS_SERVICE_BROWSE_REQUEST ask{};
        ask.Version = DNS_QUERY_REQUEST_VERSION1;
        ask.InterfaceIndex = request.card;
        ask.QueryName = call->name.c_str();
        ask.pBrowseCallback = onBrowse;
        ask.pQueryContext = reinterpret_cast<void*>(call->id);
        call->pending = DnsServiceBrowse(&ask, &call->cancel) == DNS_REQUEST_PENDING;
        browsing.push_back(std::move(call));
    }

    int questions = 0;
    auto nextQuestion = Clock::now();
    std::array<std::uint8_t, 9000> buffer{};
    while (!stopping.load()) {
        const auto now = Clock::now();
        if (asked.exchange(false)) { questions = 0; nextQuestion = now; }
        if (now >= nextQuestion) {
            for (const auto& s : sockets) {
                ask(s, buildMdnsPtrQuery(service, !s.shared), 12);
                if (host.s_addr && !s.v6 && !s.shared) ask(s, buildMdnsPtrQuery(service, true), 12, host);
            }
            // Phones may miss the first ones while their Wi-Fi sleeps.
            constexpr std::array<int, 4> pauses{1, 2, 5, 15};
            nextQuestion = now + std::chrono::seconds(questions < static_cast<int>(pauses.size()) ? pauses[static_cast<std::size_t>(questions)] : 60);
            ++questions;
        }
        for (;;) {
            std::pair<std::wstring, ULONG> item;
            {
                std::lock_guard lock(mutex);
                if (toResolve.empty()) break;
                item = std::move(toResolve.front());
                toResolve.pop_front();
            }
            if (const auto last = lastResolve.find(item); last != lastResolve.end() && now - last->second < std::chrono::seconds(2)) continue;
            if (lastResolve.size() > 64) lastResolve.clear();
            lastResolve[item] = now;
            auto call = std::make_unique<DnsCall>();
            call->name = item.first;
            request.card = item.second;
            call->id = enter(request);
            DNS_SERVICE_RESOLVE_REQUEST ask{};
            ask.Version = DNS_QUERY_REQUEST_VERSION1;
            ask.InterfaceIndex = item.second;
            ask.QueryName = call->name.data();
            ask.pResolveCompletionCallback = onResolve;
            ask.pQueryContext = reinterpret_cast<void*>(call->id);
            call->pending = DnsServiceResolve(&ask, &call->cancel) == DNS_REQUEST_PENDING;
            resolving.emplace_back(now + std::chrono::seconds(20), std::move(call));
        }
        while (!resolving.empty() && resolving.front().first <= now) resolving.pop_front();

        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(nextQuestion - Clock::now()).count();
        WaitForSingleObject(wake, static_cast<DWORD>(std::clamp<long long>(left, 0, 60000)));
        // One automatic event serves every socket, so look at each of them.
        for (const auto& s : sockets) {
            for (int reads = 0; reads < 64 && !stopping.load(); ++reads) {
                sockaddr_storage from{};
                int fromSize = sizeof(from);
                const int n = ::recvfrom(s.socket, reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0,
                                         reinterpret_cast<sockaddr*>(&from), &fromSize);
                if (n <= 0) break;
                hear(std::span(buffer).first(static_cast<std::size_t>(n)), s, from);
            }
        }
    }
    for (const auto& s : sockets) ::closesocket(s.socket);
}

AndroidBrowser::AndroidBrowser(std::string_view service, std::function<void()> onChange, std::string host)
    : impl_(std::make_shared<Impl>(service)) {
    static const bool ready = [] { WSADATA data{}; return WSAStartup(MAKEWORD(2, 2), &data) == 0; }();
    impl_->owner = impl_;
    impl_->onChange = std::move(onChange);
    if (ready && !host.empty()) InetPtonA(AF_INET, host.c_str(), &impl_->host);
    impl_->wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!ready || !impl_->wake) return;
    auto cards = activeCards();
    std::vector<MulticastSocket> sockets;
    const auto keep = [&](SOCKET s, const Card& card, bool v6, bool shared) {
        if (s == INVALID_SOCKET) return;
        if (WSAEventSelect(s, impl_->wake, FD_READ) != 0) { ::closesocket(s); return; }
        sockets.push_back({s, card.v6Index, v6, shared});
    };
    for (const auto& card : cards) for (bool shared : {false, true}) {
        for (const auto& v4 : card.v4) keep(openV4(v4, shared), card, false, shared);
        for (const auto& v6 : card.v6) keep(openV6(v6, card.v6Index, shared), card, true, shared);
    }
    if (cards.empty()) return;
    impl_->alive = true;
    impl_->thread = std::thread([impl = impl_.get(), sockets = std::move(sockets), cards = std::move(cards)]() mutable {
        try { impl->run(std::move(sockets), std::move(cards)); } catch (...) {}
        impl->alive = false;
    });
}

AndroidBrowser::~AndroidBrowser() {
    impl_->stopping = true;
    if (impl_->wake) SetEvent(impl_->wake);
    if (impl_->thread.joinable()) impl_->thread.join();
    // Windows' resolver may still be in a callback.
    const std::lock_guard running(impl_->notifying);
    impl_->onChange = {};
}

bool AndroidBrowser::running() const noexcept { return impl_->alive.load(); }

void AndroidBrowser::refresh() noexcept {
    impl_->asked = true;
    if (impl_->wake) SetEvent(impl_->wake);
}

std::vector<AndroidAnnouncement> AndroidBrowser::found() const {
    std::lock_guard lock(impl_->mutex);
    std::vector<AndroidAnnouncement> out;
    for (const auto& [name, endpoints] : impl_->instances) {
        out.push_back({name, endpoints});
        std::stable_sort(out.back().endpoints.begin(), out.back().endpoints.end(), [](const auto& a, const auto& b) { return a.isIpv4 && !b.isIpv4; });
    }
    return out;
}

bool AndroidBrowser::wait(std::uint64_t& seen, int timeoutMs, const std::atomic_bool* cancel) const {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
    std::unique_lock lock(impl_->mutex);
    while (impl_->version == seen) {
        const auto now = Clock::now();
        if (now >= deadline || (cancel && cancel->load())) return false;
        impl_->changed.wait_until(lock, (std::min)(deadline, now + std::chrono::milliseconds(cancel ? 200 : 60000)));
    }
    seen = impl_->version;
    return true;
}
} // namespace dk::win32
