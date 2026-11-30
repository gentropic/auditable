# /// script
# requires-python = ">=3.10"
# dependencies = ["mcp>=1.2"]
# ///
"""The adapter, tried as a client would: started over stdio, its tools listed and called. Prints what came back;
exits 1 if a check failed.   uv run try_client.py STAR93.EXE WORKDIR  (WORKDIR holding JOINTS.CSV)"""
import asyncio
import base64
import sys
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

HERE = Path(__file__).parent


def err(res) -> bool:
    """the call failed (1.x: isError; 2.x: is_error)"""
    return bool(getattr(res, "is_error", getattr(res, "isError", False)))


async def main(exe: str, work: str) -> int:
    fails = 0

    def check(ok: bool, what: str, got: object = "") -> None:
        nonlocal fails
        print(("ok    " if ok else "FAIL  ") + what + ("" if ok else f"\n        {str(got)[:400]}"))
        fails += not ok

    params = StdioServerParameters(command="uv", args=["run", "--quiet", str(HERE / "starstereo_mcp.py"), "--exe", exe, "--dir", work])
    async with stdio_client(params) as (r, w), ClientSession(r, w) as s:
        await s.initialize()
        names = sorted(t.name for t in (await s.list_tools()).tools)
        check(names == ["attach", "figure", "figures", "list_windows", "open_window", "report", "run"], f"the tools: {', '.join(names)}", names)

        async def call(tool: str, **args):
            res = await s.call_tool(tool, args)
            return res, "\n".join(c.text for c in res.content if c.type == "text")

        res, t = await call("run", command="open JOINTS.CSV")
        check(not err(res) and "195 planes" in t, "run: open JOINTS.CSV", t)
        res, t = await call("run", command="? stats().k")
        check(not err(res) and t.strip() == "1.4512", "run: ? stats().k is 1.4512", t)
        res, t = await call("run", command="sets auto")
        check(not err(res) and "BIC" in t, "run: sets auto, its account", t)
        res, t = await call("run", command="kinematic 135/60 30 20")
        check(not err(res) and "+/-30 for flexural toppling" in t, "run: kinematic, its account", t)
        res, t = await call("run", command="frobnicate")
        check(err(res) and "help lists the commands" in t, "run: a refusal comes back an error, with the reason", t)
        res, t = await call("run", command="? 1 +")
        check(err(res) and "line 1" in t, "run: a GCS error, likewise", t)
        res, t = await call("figures")
        check(not err(res) and "1" in t, "figures", t)
        res = await s.call_tool("figure", {"number": 1, "dpi": 100})
        img = [c for c in res.content if c.type == "image"]
        png = base64.b64decode(img[0].data) if img else b""
        check(not err(res) and png[:8] == b"\x89PNG\r\n\x1a\n" and len(png) > 5000, f"figure 1: a PNG ({len(png)} bytes)", res)
        if png:
            (Path(work) / "mcp-figure1.png").write_bytes(png)
        res, t = await call("report")
        check(not err(res) and "Kinematic analysis" in t and "fingerprint" in t.lower(), "report: the Markdown, its accounts", t[:300])
        res, t = await call("run", command="net wulff")
        check(not err(res), "the session carries on after an error", t)
    print(f"all {'passed' if not fails else f'-- {fails} FAILED'}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main(sys.argv[1], sys.argv[2])))
