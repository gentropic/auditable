# /// script
# requires-python = ">=3.10"
# dependencies = ["mcp>=1.2", "pymupdf>=1.24"]
# ///
"""StarStereo over MCP: an AI (or anything that speaks the Model Context Protocol) at StarStereo's console.

StarStereo itself knows nothing of MCP. It has /PIPE: commands on its standard input, one a line, and each line's
answer on its standard output -- what the console would have shown, then `ok` or `error: why`. A reply line that
could be taken for that last one (`ok`, `error:...`, or anything starting with a dot) comes with a dot in front.
This script starts StarStereo with /PIPE and turns that into a few MCP tools. MCP's churn stays here; the program
doesn't change.

    uv run starstereo_mcp.py --exe C:\\STAR93\\STAR93.EXE [--dir C:\\WORK] [--data ROADCUT.CSV]
    uv run starstereo_mcp.py --exe "wine /opt/star93/STAR93.EXE"          (Linux, macOS: through Wine)

or, for a client's configuration (Claude Code's .mcp.json, Claude Desktop's settings):

    {"mcpServers": {"starstereo": {"command": "uv",
        "args": ["run", "/path/to/starstereo_mcp.py", "--exe", "C:\\\\STAR93\\\\STAR93.EXE", "--dir", "C:\\\\WORK"]}}}

It can also drive a StarStereo 93 window someone has open -- their data, their layers, every command shown in its
console -- once the window lets it (File > Let other programs drive this window, or STAR93 /LISTEN): list_windows
finds them, attach(pid) drives one, open_window(file) starts one on the screen and attaches. Windows NT on; the pipe is
this computer's and this user's only.

STARSTEREO_EXE and STARSTEREO_DIR in the environment do as --exe and --dir. STAR93.EXE is the one to give it: under
Windows 95 and later (or Wine) a Windows program can read the input it is given. (STAR30.EXE speaks /PIPE too, but
it is a DOS program: under DOSBox, not here.)
"""
from __future__ import annotations

import argparse
import os
import shlex
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

try:                                                        # (the SDK 2.x name; 1.x called it FastMCP)
    from mcp.server.mcpserver import Image, MCPServer
    from mcp.server.mcpserver.exceptions import ToolError
except ImportError:
    from mcp.server.fastmcp import FastMCP as MCPServer, Image
    from mcp.server.fastmcp.exceptions import ToolError


class StarStereoError(ToolError):
    """StarStereo said `error:` -- the command was refused, or a script stopped. The message is StarStereo's."""


class Pipe:
    r"""StarStereo at the other end of a line: its own copy, started with /PIPE when first asked (and again if it ended),
    or -- attached -- a window someone has open, through the pipe it listens on (\\.\pipe\starstereo-PID: File >
    Let other programs drive this window, or STAR93 /LISTEN). The same protocol either way: a line in, what it said
    back, then ok or error."""

    def __init__(self, exe: list[str], cwd: Path, data: str | None, strict: bool = False):
        self.exe, self.cwd, self.data, self.strict = exe, cwd, data, strict
        self.proc: subprocess.Popen | None = None
        self.live = None                                     # (pid, the pipe as a file) while attached to a window
        self.lock = threading.Lock()

    def _start(self) -> None:
        args = [*self.exe, *([self.data] if self.data else []), *(["/STRICT"] if self.strict else []), "/PIPE"]
        self.proc = subprocess.Popen(args, cwd=self.cwd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL, bufsize=0)

    def attach(self, pid: int) -> None:
        with self.lock:
            self._detach()
            try:
                f = open(rf"\\.\pipe\starstereo-{pid}", "r+b", buffering=0)
            except OSError as e:
                raise StarStereoError(f"no StarStereo window {pid} to drive (or another program is driving it): {e.strerror}")
            self.live = (pid, f)

    def _detach(self) -> None:
        if self.live:
            try:
                self.live[1].close()                         # (the window stays; only this session ends)
            except OSError:
                pass
            self.live = None

    def detach(self) -> None:
        with self.lock:
            self._detach()

    @staticmethod
    def _text(b: bytes) -> str:
        """A reply line: UTF-8 where it is (StarStereo's own text), else Windows' code page (a name as Windows has it)."""
        try:
            return b.decode("utf-8")
        except UnicodeDecodeError:
            return b.decode("cp1252", errors="replace")

    def ask(self, line: str) -> str:
        """The reply to one line, without its last: what StarStereo said. StarStereoError if it said error."""
        if "\n" in line or "\r" in line:
            raise StarStereoError("one command, one line")
        with self.lock:
            if self.live:
                w = r = self.live[1]
            else:
                if self.proc is None or self.proc.poll() is not None:
                    self._start()
                assert self.proc and self.proc.stdin and self.proc.stdout
                w, r = self.proc.stdin, self.proc.stdout
            try:
                w.write(line.encode("utf-8") + b"\r\n")
                w.flush()
            except OSError:
                self._lost()
            said: list[str] = []
            while True:
                try:
                    raw = r.readline()
                except OSError:
                    raw = b""
                if not raw:                                 # (it ended: quit, closed, or it failed)
                    self._lost(said)
                s = self._text(raw.rstrip(b"\r\n"))
                if s == "ok":
                    return "\n".join(said)
                if s.startswith("error: "):
                    raise StarStereoError(s[7:])
                said.append(s[1:] if s.startswith(".") else s)   # (a dot in front: taken off)

    def _lost(self, said: list[str] | None = None) -> None:
        if self.live:
            self._detach()
            raise StarStereoError("the StarStereo window closed, or stopped letting other programs drive it")
        self.proc = None
        raise StarStereoError("StarStereo ended" + (": " + " / ".join(said) if said else ""))

    def close(self) -> None:
        self._detach()
        if self.proc and self.proc.poll() is None:
            try:
                self.proc.stdin.close()                     # (its input ended: the session does)
                self.proc.wait(timeout=5)
            except Exception:
                self.proc.kill()


def windows() -> list[tuple[int, str]]:
    """The StarStereo windows open on this computer that let other programs drive them: (pid, title)."""
    import ctypes
    from ctypes import wintypes
    pids = sorted(int(n.split("-", 1)[1]) for n in os.listdir(r"\\.\pipe\\")
                  if n.startswith("starstereo-") and n.split("-", 1)[1].isdigit())
    titles: dict[int, str] = {}
    user32 = ctypes.windll.user32
    proto = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

    def each(h, _):
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(h, cls, 64)
        if cls.value == "StarStereoFrame":
            pid = wintypes.DWORD()
            user32.GetWindowThreadProcessId(h, ctypes.byref(pid))
            t = ctypes.create_unicode_buffer(256)
            user32.GetWindowTextW(h, t, 256)
            titles[pid.value] = t.value
        return True
    user32.EnumWindows(proto(each), 0)
    return [(p, titles.get(p, "StarStereo 93")) for p in pids]


def q(path: str | Path) -> str:
    """A file name as a command takes it: in quotes (a space in it is part of it)."""
    return '"' + str(path).replace('"', "") + '"'


def serve(pipe: Pipe) -> MCPServer:
    mcp = MCPServer("starstereo", instructions=(
        "StarStereo: a stereonet program for structural geology (orientation data: joints, bedding, faults, "
        "lineations). Its command language is what `run` takes, one line at a time -- `help` lists the commands, "
        "`help functions` GCS's functions; `? expr` evaluates a GCS expression (`? stats().k`). Open data with "
        "`open FILE`. Analyses (stats, sets auto, kinematic FACE PHI LAT, rose, fisher, ...) answer in text; "
        "`figure` gives the net (or any numbered figure) as a picture; `report` the whole report as Markdown."))
    tmp = Path(tempfile.mkdtemp(prefix="starstereo-mcp-"))

    @mcp.tool()
    def run(command: str) -> str:
        """Run one line of StarStereo's command language and return what it said. Examples: `open ROADCUT.CSV`,
        `sets auto`, `kinematic 135/60 30 20`, `contour kamb`, `net wulff`, `select dip > 60`, `? stats().k`,
        `run SLOPE.GCS face=220/70`, `help`, `help kinematic`. A refusal raises an error carrying StarStereo's
        reason."""
        return pipe.ask(command)

    @mcp.tool()
    def figure(number: int = 1, dpi: int = 150) -> Image:
        """A figure as a PNG picture: 1 is the net as it is now drawn (projection, contours, layers, analyses);
        the others are the charts (roses, histograms, the Mohr diagram) as numbered by `run("figures")`."""
        import pymupdf                                      # (here: only a figure needs it)
        pdf = tmp / f"fig{number}.pdf"
        pdf.unlink(missing_ok=True)
        pipe.ask(f"pdf {q(pdf)} figure {number}")
        with pymupdf.open(pdf) as doc:
            png = doc[0].get_pixmap(dpi=max(36, min(dpi, 600))).tobytes("png")
        return Image(data=png, format="png")

    @mcp.tool()
    def report(template: str | None = None) -> str:
        """The report -- every result's account, its figures named, the references, the data's fingerprint -- as
        Markdown, as File > Save the report writes it. template: a .GCT report template to make it with (else
        StarStereo's own, or the one set)."""
        md = tmp / "REPORT.TXT"
        md.unlink(missing_ok=True)
        pipe.ask(f"report save {q(md)}" + (f" template {q(template)}" if template else ""))
        return md.read_text(encoding="utf-8", errors="replace")

    @mcp.tool()
    def figures() -> str:
        """The figures there are now, numbered (for `figure`)."""
        return pipe.ask("figures")

    @mcp.tool()
    def list_windows() -> str:
        """The StarStereo windows open on this computer that let other programs drive them (File > Let other programs
        drive this window, or started with /LISTEN), by process id and title -- for `attach`. Which one is attached."""
        ws = windows()
        if not ws:
            return ("No StarStereo window lets other programs drive it. In StarStereo 93: File > Let other programs "
                    "drive this window -- or open_window starts one that does.")
        on = pipe.live[0] if pipe.live else None
        return "\n".join(f"{pid}  {title}" + ("  (attached)" if pid == on else "") for pid, title in ws)

    @mcp.tool()
    def attach(pid: int = 0) -> str:
        """Drive the StarStereo window with this process id (see `list_windows`): `run`, `figure` and `report` then act
        on what its user has open, and each command shows in its console. 0: let go of it -- back to this server's own
        hidden copy."""
        if not pid:
            pipe.detach()
            return "Detached: commands go to this server's own StarStereo again."
        pipe.attach(pid)
        title = dict(windows()).get(pid, "StarStereo 93")
        return f"Attached to {pid}, {title}: commands now go to that window."

    @mcp.tool()
    def open_window(file: str | None = None) -> str:
        """Open a StarStereo 93 window on the screen -- with a data file or .SSD document, if given -- that lets other
        programs drive it, and attach to it: the user sees, and can carry on with, what is done in it."""
        import time
        args = [*pipe.exe, *([file] if file else []), "/LISTEN"]
        p = subprocess.Popen(args, cwd=pipe.cwd)
        for _ in range(100):                                # (its pipe, once the window is up: ten seconds at most)
            if f"starstereo-{p.pid}" in os.listdir(r"\\.\pipe\\"):   # (listed, not opened: a look isn't a client)
                pipe.attach(p.pid)
                return f"Opened StarStereo 93 (process {p.pid})" + (f" with {file}" if file else "") + ", and attached to it."
            if p.poll() is not None:
                break
            time.sleep(0.1)
        raise StarStereoError("StarStereo 93 didn't start listening (it needs Windows NT, 2000 or later)")

    return mcp


def main() -> None:
    ap = argparse.ArgumentParser(description="StarStereo as an MCP server (stdio), through its /PIPE mode.")
    ap.add_argument("--exe", default=os.environ.get("STARSTEREO_EXE"),
                    help='STAR93.EXE (or a command line: "wine /opt/star93/STAR93.EXE")')
    ap.add_argument("--dir", default=os.environ.get("STARSTEREO_DIR", "."),
                    help="the folder it works in: file names in commands are relative to it")
    ap.add_argument("--data", help="a data file or .SSD document to open as it starts")
    ap.add_argument("--strict", action="store_true",
                    help="scripts strict: an inf or nan made by an operation stops the script there (/STRICT)")
    a = ap.parse_args()
    if not a.exe:
        ap.error("--exe (or STARSTEREO_EXE): where STAR93.EXE is")
    exe = [a.exe] if Path(a.exe).exists() else shlex.split(a.exe, posix=os.name != "nt")
    pipe = Pipe(exe, Path(a.dir).resolve(), a.data, a.strict)
    try:
        serve(pipe).run()                                   # (stdio: the client started us)
    finally:
        pipe.close()


if __name__ == "__main__":
    sys.exit(main())
