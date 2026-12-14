"""Optional developer check with an installed official Python SDK. No installer."""
import argparse
import asyncio
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def check(executable, fixture):
    args = ["live"] if fixture else ["--mcp-stdio"]
    server = StdioServerParameters(command=str(executable.resolve(strict=True)), args=args)
    async with stdio_client(server) as (reader, writer):
        async with ClientSession(reader, writer) as client:
            init = await client.initialize()
            assert init.serverInfo.name == "daste-diagnostics"
            await client.send_ping()
            names = [item.name for item in (await client.list_tools()).tools]
            assert names == ["daste_capabilities", "daste_status", "daste_health", "daste_performance"]
            result = await client.call_tool(names[0], {})
            assert not result.isError and result.structuredContent["clipboardContent"] is False
            status = await client.call_tool(names[1], {})
            assert not status.isError
            live = status.structuredContent["bridge"] == "live"
            if fixture:
                assert live
            for name in names[2:]:
                sample = await client.call_tool(name, {})
                assert sample.isError != live
            rejected = await client.call_tool(names[2], {"unrecognized": 1})
            assert rejected.isError and rejected.structuredContent is None
            print("Official SDK handshake, ping, list, four tools and rejection PASS", init.protocolVersion)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Assertions required")
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("--fixture", action="store_true")
    options = parser.parse_args()
    asyncio.run(asyncio.wait_for(check(options.executable, options.fixture), 20))
