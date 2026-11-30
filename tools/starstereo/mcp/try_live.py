# /// script
# requires-python = ">=3.10"
# dependencies = ["mcp>=1.2"]
# ///
"""The adapter driving a StarStereo window on the screen, as a client would: open_window, list_windows, commands and a
figure on the live window, an open refused for unsaved changes, a second client refused, attach(0) back to the hidden
copy. The window opens on the screen for a few seconds, and is closed at the end. Prints what came back; exits 1 if a
check failed.   uv run try_live.py STAR93.EXE WORKDIR  (WORKDIR holding JOINTS.CSV)"""
import asyncio
import base64
import os
import re
import sys
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

HERE = Path(__file__).parent


def err(res) -> bool:
    return bool(getattr(res, "is_error", getattr(res, "isError", False)))


async def main(exe: str, work: str) -> int:
    fails = 0

    def check(ok: bool, what: str, got: object = "") -> None:
        nonlocal fails
        print(("ok    " if ok else "FAIL  ") + what + ("" if ok else f"\n        {str(got)[:400]}"))
        fails += not ok

    env = {**os.environ, "APPDATA": str(Path(work) / "appdata-live")}   # (its settings apart from the user's)
    os.makedirs(env["APPDATA"], exist_ok=True)
    params = StdioServerParameters(command="uv", args=["run", "--quiet", str(HERE / "starstereo_mcp.py"), "--exe", exe, "--dir", work], env=env)
    pid = 0
    async with stdio_client(params) as (r, w), ClientSession(r, w) as s:
        await s.initialize()

        async def call(tool: str, **args):
            res = await s.call_tool(tool, args)
            return res, "\n".join(c.text for c in res.content if c.type == "text")

        res, t = await call("open_window", file="JOINTS.CSV")
        m = re.search(r"process (\d+)", t)
        pid = int(m.group(1)) if m else 0
        check(not err(res) and pid > 0, "open_window: a window on the screen, attached", t)
        res, t = await call("list_windows")
        check(not err(res) and f"{pid}" in t and "(attached)" in t and "JOINTS.CSV" in t, "list_windows: it, by its title, attached", t)
        res, t = await call("run", command="? stats().k")
        check(not err(res) and t.strip() == "1.4512", "run on the live window: ? stats().k", t)
        res, t = await call("run", command="sets auto")
        check(not err(res) and "BIC" in t, "run on the live window: sets auto, its account", t)
        res = await s.call_tool("figure", {"number": 1, "dpi": 80})
        img = [c for c in res.content if c.type == "image"]
        check(not err(res) and img and base64.b64decode(img[0].data)[:4] == b"\x89PNG", "figure from the live window", res)
        res, t = await call("run", command="add 045/30")
        res, t = await call("run", command="open JOINTS.CSV")
        check(err(res) and "not saved" in t, "an open over the pipe refused while the window has unsaved changes", t)
        try:                                                # a second program, while this one drives it: refused
            with open(rf"\\.\pipe\starstereo-{pid}", "r+b", buffering=0):
                second = "connected"
        except OSError as e:
            second = f"refused ({e.strerror})"
        check(second.startswith("refused"), "a second program can't connect while one drives the window", second)
        res, t = await call("attach", pid=0)
        res, t = await call("run", command="? 6 * 7")
        check(not err(res) and t.strip() == "42", "attach(0): back to the hidden copy", t)
    if pid:                                                 # (the test's window closed)
        import subprocess
        subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True)
    print(f"all {'passed' if not fails else f'-- {fails} FAILED'}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main(sys.argv[1], sys.argv[2])))
