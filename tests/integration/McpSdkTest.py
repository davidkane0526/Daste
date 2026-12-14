"""Optional developer check with an installed official Python SDK. No installer."""
import argparse
import asyncio
import json
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def check(executable, fixture):
    args = ["selection"] if fixture else ["--mcp-stdio"]
    server = StdioServerParameters(command=str(executable.resolve(strict=True)), args=args)
    async with stdio_client(server) as (reader, writer):
        async with ClientSession(reader, writer) as client:
            init = await client.initialize()
            assert init.serverInfo.name == "daste-diagnostics"
            await client.send_ping()
            names = [item.name for item in (await client.list_tools()).tools]
            assert names == ["daste_capabilities", "daste_status", "daste_health", "daste_performance", "daste_read_selected_text",
                             "daste_read_selected_image"]
            result = await client.call_tool(names[0], {})
            assert not result.isError and result.structuredContent["clipboardContent"] is False
            status = await client.call_tool(names[1], {})
            assert not status.isError
            live = status.structuredContent["bridge"] == "live"
            if fixture:
                assert live
            resources = (await client.list_resources()).resources
            assert [r.name for r in resources] == names
            assert (await client.list_resource_templates()).resourceTemplates == []
            assert json.loads((await client.read_resource(resources[0].uri)).contents[0].text) == result.structuredContent
            if fixture:
                text = await client.read_resource(resources[4].uri)
                assert json.loads(text.contents[0].text) == {"schemaVersion": 1, "text": "Daste sample 测试\nGuest prose."}
                assert (await client.call_tool(names[4], {})).isError
            for name in names[2:4]:
                sample = await client.call_tool(name, {})
                assert sample.isError != live
            rejected = await client.call_tool(names[2], {"unrecognized": 1})
            assert rejected.isError and rejected.structuredContent is None
            print("Official SDK handshake, ping, list, shared tools/resources and rejection PASS", init.protocolVersion)
    if fixture:
        server = StdioServerParameters(command=str(executable.resolve(strict=True)), args=["image"])
        async with stdio_client(server) as (reader, writer):
            async with ClientSession(reader, writer) as client:
                await client.initialize()
                preview = await client.call_tool("daste_read_selected_image", {})
                assert not preview.isError and preview.structuredContent["preview"] is True
                item, = preview.content
                assert item.type == "image" and item.mimeType == "image/png" and len(item.data) == 262596
                assert (await client.call_tool("daste_read_selected_image", {})).isError
                print("Official SDK image block and single-use rejection PASS")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Assertions required")
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("--fixture", action="store_true")
    options = parser.parse_args()
    asyncio.run(asyncio.wait_for(check(options.executable, options.fixture), 20))
