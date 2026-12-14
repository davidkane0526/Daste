// Optional offline conformance harness; never installed by Daste or required
// for the default build. Place this file in an isolated developer directory
// containing @modelcontextprotocol/client 2.5.0 and /sdk 1.32.2.
import assert from 'node:assert/strict';
import { once } from 'node:events';
import { createServer } from 'node:net';
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { resolve, basename } from 'node:path';
import { Client, StreamableHTTPClientTransport } from '@modelcontextprotocol/client';
import { StdioClientTransport } from '@modelcontextprotocol/client/stdio';
import { Client as OldClient } from '@modelcontextprotocol/sdk/client/index.js';
import { StreamableHTTPClientTransport as OldHttp } from '@modelcontextprotocol/sdk/client/streamableHttp.js';
import { StdioClientTransport as OldStdio } from '@modelcontextprotocol/sdk/client/stdio.js';

const fixture = resolve(process.argv[2] || '');
assert.match(basename(fixture), /^mcp_http_fixture(?:\.exe)?$/i);
const reserve = createServer();
reserve.listen(0, '127.0.0.1');
await once(reserve, 'listening');
const port = reserve.address().port;
reserve.close();
await once(reserve, 'close');
const child = spawn(fixture, ['--test-parity', String(port), 'loopback'], { stdio: ['pipe', 'pipe', 'inherit'] });
const lines = createInterface({ input: child.stdout })[Symbol.asyncIterator]();
const identity = { name: 'daste-transport-parity', version: '1.0' };
const clients = [];
const seen = [];
const limit = setTimeout(() => { child.kill(); process.exit(2); }, 45000);
try {
  const { url, headers } = JSON.parse((await lines.next()).value).mcpServers.daste;
  assert.equal(url, 'http://127.0.0.1:' + port + '/mcp');
  async function local(input, init) {
    if (String(input.url || input) !== url) throw new Error('Unexpected outbound request');
    const h = new Headers(init.headers);
    seen.push([init.method, h.get('MCP-Protocol-Version'), h.get('Mcp-Method')]);
    return fetch(input, { ...init, redirect: 'error' });
  }
  async function exercise(modern, http) {
    const Type = modern ? Client : OldClient;
    const client = new Type(identity, modern ? { versionNegotiation: { mode: 'auto' } } : {});
    clients.push(client);
    const HTTP = modern ? StreamableHTTPClientTransport : OldHttp;
    const STDIO = modern ? StdioClientTransport : OldStdio;
    const transport = http
      ? new HTTP(new URL(url), { requestInit: { headers }, fetch: local })
      : new STDIO({ command: fixture, args: ['--mcp-stdio'], stderr: 'inherit' });
    await client.connect(transport);
    if (modern) {
      assert.equal(client.getNegotiatedProtocolVersion(), '2026-07-28');
      assert.equal(client.getProtocolEra(), 'modern');
      assert.ok((await client.discover()).supportedVersions.includes('2026-07-28'));
    } else if (http) {
      assert.equal(transport.protocolVersion, '2025-11-25');
      assert.match(transport.sessionId, /^[a-f0-9]{64}$/);
    }
    if (!modern) await client.ping();
    const tools = await client.listTools();
    const resources = await client.listResources();
    const templates = await client.listResourceTemplates();
    assert.ok(tools.tools.length >= 6);
    assert.equal(resources.resources.length, tools.tools.length);
    const calls = [], reads = [];
    for (const { name } of tools.tools) {
      const result = await client.callTool({ name, arguments: {} });
      assert.ok(!result.isError && result.content.length);
      calls.push(result);
    }
    for (const { uri } of resources.resources) {
      const result = await client.readResource({ uri });
      assert.equal(result.contents[0].uri, uri);
      reads.push(result);
    }
    const preview = calls.find(r => r.content[0].type === 'image')?.content[0];
    const resource = reads.find(r => r.contents[0].uri === 'daste://clipboard/selected-image')?.contents[0];
    assert.ok(preview && resource && preview.mimeType === 'image/png');
    assert.equal(preview.data.length, 262596);
    assert.ok(preview.data === resource.blob);
    if (http && !modern) await transport.terminateSession();
    return { tools, resources, templates, calls, reads };
  }
  const [a, b, c, d, e] = await Promise.all([
    exercise(false, false), exercise(false, true), exercise(false, true),
    exercise(true, false), exercise(true, true)
  ]);
  assert.deepEqual(a, b); assert.deepEqual(b, c); assert.deepEqual(d, e);
  // Reopen both transports in reverse order. A closed HTTP session must
  // not invalidate STDIO or leak its transport identity into the registry.
  assert.deepEqual(await exercise(true, true), d);
  assert.deepEqual(await exercise(true, false), d);
  assert.deepEqual(await exercise(false, true), a);
  assert.deepEqual(await exercise(false, false), a);
  assert.deepEqual(a.tools.tools, d.tools.tools);
  assert.deepEqual(a.resources.resources, d.resources.resources);
  assert.ok(seen.some(([m, v, rpc]) => m === 'POST' && v === '2026-07-28' && rpc === 'server/discover'));
  assert.ok(seen.some(([m, v]) => m === 'POST' && v === '2025-11-25'));
  console.log('PASS: official SDK 1.32.2 + 2.5.0, STDIO/HTTP deep equality, 3 simultaneous HTTP clients,',
    a.calls.length, 'tools and', a.reads.length, 'resources on each transport');
} catch (error) {
  // Never dump fetched headers, a transport, request, or credential.
  console.error('SDK conformance failed:', error.name, String(error.code || ''), String(error.message || '')
    .replace(/[a-f0-9]{64}/gi, '[redacted]').slice(0, 320), seen.slice(-10));
  process.exitCode = 1;
} finally {
  await Promise.allSettled(clients.map(client => client.close()));
  child.stdin.end('exit\n');
  if (child.exitCode === null) await once(child, 'exit');
  clearTimeout(limit);
}
