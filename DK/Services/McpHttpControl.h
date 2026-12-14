#pragma once
#include <cstdint>
#include <string>

namespace dk::app {
// Local, explicit owner controls only. No transport, RPC or untrusted input
// gets a reference to this interface. Credentials never appear in status.
enum class HttpScope { loopback, lan, tailscale };
struct McpHttpOptions {
 HttpScope scope=HttpScope::loopback;
 unsigned port=38473;
 // External TLS authority (no scheme or path), only for a preconfigured
 // same-machine reverse proxy. The private socket always stays on loopback.
 std::string authority;
};
enum class HttpState { off, starting, running, invalid, denied, unavailable, failed };
struct McpHttpStatus {
 HttpState state=HttpState::off;
 McpHttpOptions options{};
 std::string endpoint;
 unsigned activeClients=0, recentClients=0;
};
class IMcpHttpControl {
public:
 virtual ~IMcpHttpControl()=default;
 virtual McpHttpStatus status()const noexcept=0;
 virtual bool start(const McpHttpOptions&,bool confirmed)noexcept=0;
 // Owner-chosen token lifetime. credential: a previously issued 64-hex token
 // to keep using (empty or malformed: generate a new one). expiresUnix: wall
 // clock second after which requests get 401 (0: no limit).
 virtual bool start(const McpHttpOptions& options,bool confirmed,const std::string& /*credential*/,std::int64_t /*expiresUnix*/)noexcept{return start(options,confirmed);}
 virtual void stop()noexcept=0;
 virtual bool rotate(bool confirmed)noexcept=0;
 virtual bool rotate(bool confirmed,std::int64_t /*expiresUnix*/)noexcept{return rotate(confirmed);}
 // Sensitive JSON for a confirmed one-shot owner action. Not for logs or
 // diagnostic snapshots; only the DPAPI-sealed token may be persisted.
 virtual std::string configuration(bool confirmed)const=0;
 virtual std::string credential(bool /*confirmed*/)const{return {};}
};
}
