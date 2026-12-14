# Daste: Streamable HTTP (preferred) and local STDIO

This is a source-build feature, not a statement that a public installer has
been updated. Both paths use [the same catalog and per-call sharing rules](MCP_DIAGNOSTICS.md).
There is no second clipboard store, REST API, legacy SSE endpoint, or generic
command/file interface.

## Connect

1. Start Daste normally. In the tray, choose **AI connection (MCP)**.
   For STDIO alone turn on **Local STDIO**; this does not open a TCP port.
   The client command remains `Daste.exe` with the argument `--mcp-stdio`.
2. For Streamable HTTP keep **Listen address** at the default `127.0.0.1`
   and choose **Local port** (default `38473`, range 1024–65535). Select
   **MCP over HTTP → Start**. This also enables local STDIO for this session.
   No fallback port, network discovery, firewall rule, TLS installation or
   autostart is attempted. If binding fails, choose a different unused port.
3. In **Client setup** copy the HTTP configuration after review. Use a
   trusted client. Prefer a client secret store over a plaintext config file.
   This example is a **template**, not a working or saved credential:
   ```json
   {
     "mcpServers": {
       "daste": {
         "type": "http",
         "url": "http://127.0.0.1:38473/mcp",
         "headers": {"Authorization": "Bearer <fresh token from Daste>"}
       }
     }
   }
   ```
   Do not put the token in the URL, a command line, logs, a screenshot or
   a public configuration. The server requires a locally generated
   256-bit bearer token on **every request**. Its lifetime is the owner's
   choice (this run only, 1/7/30 days, or no limit, the default); within it the
   token is kept DPAPI-protected for the current Windows user and reused when
   HTTP starts again. An expired token gets 401 and the next start issues a new one. This is pre-shared
   bearer authentication, not an OAuth authorization server. Client apps
   must support custom headers; browser CORS access is intentionally off.
4. Connect and call `daste_status`. Accessing a selected item also needs a
   separate request and explicit local approval; a prior live diagnostic
   qualifies the same sessionful client only. A current stateless request
   must be approved in its own right. There is no lasting content permission.
5. **Rotate** invalidates the old token, outstanding requests and all HTTP
   sessions. Copy the new credentials to intended clients. **HTTP + STDIO
   → Stop both** turns off both transports. Turn **Local STDIO** back on if
   needed. Ordinary restarts do not start HTTP or grant
   consent; they reuse the saved token only while its lifetime allows. A client retaining an old configuration must reconnect.
   On stop, also disable any separately managed reverse proxy.

Status shows open legacy sessions plus currently routed stateless requests.
The activity label indicates a successful live diagnostic reply in the last
30 seconds on either transport. Neither indicator identifies a person,
proves a client is still connected, or grants content access.

## Optional LAN or Tailscale front end

The only socket Daste binds is **127.0.0.1**. Remote modes are opt-in proxy
policies, **not** a built-in HTTPS listener, a certificate checker, or proof
of remote connectivity. Never expose this socket with public port forwarding,
Tailscale Funnel, raw TCP tunnels or a plaintext LAN listener.

An administrator must first provide a trusted, same-machine, authenticated
HTTPS reverse proxy with a certificate clients verify and a restrictive
network/user ACL. Configure it to expose only `/mcp`, with no response
caching, request/credential logging, cross-user credential injection or
buffering of long requests. Keep per-client Authorization and other MCP
headers intact. Forward to the private HTTP socket; preserve the exact
original Host and **replace**, never append, client forwarding metadata with
`X-Forwarded-Host: <external authority>`, `X-Forwarded-Proto: https`, and
`X-Forwarded-For: <one verified client IP>`. Do not forward `Forwarded`,
`Via`, or other routing override headers. Do not trust incoming spoofable
headers or use them as authentication. The proxy is part of the trust
boundary: a local header cannot prove TLS was used.

- **LAN:** enter an RFC1918 IPv4 host or a private name ending in `.lan`,
  `.local`, `.internal` or `.home.arpa`, e.g. `pc.home.arpa:9443`. Use a
  privately trusted certificate matching that name. Client source must
  be private IPv4 or non-Tailscale IPv6 ULA.
- **Tailscale:** first configure [Tailscale Serve](https://tailscale.com/kb/1312/serve)
  as a private HTTPS reverse proxy to this local socket, preserving the
  path. Restrict tailnet access. Enter the actual MagicDNS name, e.g.
  `pc.team-name.ts.net`. Client source must be in `100.64.0.0/10` or
  `fd7a:115c:a1e0::/48`. No DNS, Serve, ACL or certificate changes are
  made by Daste.
- Enter **only** the authority, optionally with external port; default 443.
  The local port is the proxy upstream port, not the HTTPS port. Changing
  scope requires stopping and starting the HTTP server. The client URL is
  `https://<configured-authority>/mcp`; in a remote scope the bare local
  URL is not accepted. STDIO remains available for local clients.

Verify HTTPS from a permitted device with a trusted client, including
failure without a token and successful `daste_status`. Do not disable
certificate verification to work around a failure. Unsupported front ends
fail closed. To diagnose a 403, check the exact Host, Origin if present,
single client address and overwritten proxy headers; 401 means the bearer
is missing or stale. A running local socket alone does not verify the proxy.

## Transport behavior

- One HTTP/1.1 `POST /mcp` per JSON-RPC message. Accept both
  `application/json` and `text/event-stream`, with JSON request content.
  Single JSON responses, 202 for accepted notifications, authenticated
  GET 405 (no independent SSE stream), no CORS. Each HTTP socket closes
  after its one response. A logical legacy session spans sockets.
- [2025-11-25](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)
  and 2025-06-18: initialize, then notifications/initialized and subsequent
  messages carry the issued Mcp-Session-Id and negotiated protocol header.
  Authenticated DELETE ends that session. A session ID is not a credential.
  Twelve sessions maximum; incomplete handshakes expire after 30 seconds,
  ready sessions after 10 idle minutes. A stale session gets 404.
- [2026-07-28](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http):
  stateless per-request version and metadata, including matched
  MCP-Protocol-Version, Mcp-Method and applicable Mcp-Name. Correctly
  encoded Base64 names are compared after decoding. No session credential
  is inferred from earlier calls. HeaderMismatch is 400 / -32020; unsupported
  revision 400 / -32022; unknown method 404 / -32601.
- The server has 8 bounded workers, a 16 KiB header budget and 64 KiB JSON
  input (fixed length or bounded chunked). Requests have a 5 s input and
  4 s output deadline; a separate user consent wait is at most 20 s. Allow
  a client timeout over 25 s for consent. Concurrent clients do not replace
  a local approval prompt. Disconnect during pending approval cancels
  that request. Origin is absent for most native clients; if sent it must
  be the exact configured scheme and authority.

## Developer fixtures

`ctest -R 'mcp_streamable_http|mcp_stdio_protocol|native_diagnostic_snapshot'`
runs local synthetic tests. The socket test uses the production adapter and
grant manager with an isolated fake owner, not real clipboard data or a
Windows desktop. The optional `tests/integration/McpHttpSdkTest.mjs` uses
the two official SDK generations named in its header. In an isolated Node
directory with those packages installed, copy only that script there and run
`node McpHttpSdkTest.mjs /absolute/path/to/mcp_http_fixture`. It uses a
deterministic synthetic selection solely to compare the complete tool and
resource results of STDIO and Streamable HTTP. Real proxy routing, device
ACLs and certificate trust require separate deployment verification.
