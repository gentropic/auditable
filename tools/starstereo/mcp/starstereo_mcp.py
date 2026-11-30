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
    """One StarStereo, its /PIPE session: a line in, its reply out. Started when first asked, again if it ended."""

    def __init__(self, exe: list[str], cwd: Path, data: str | None):
        self.exe, self.cwd, self.data = exe, cwd, data
        self.proc: subprocess.Popen | None = None
        self.lock = threading.Lock()

    def _start(self) -> None:
        args = [*self.exe, *([self.data] if self.data else []), "/PIPE"]
        self.proc = subprocess.Popen(args, cwd=self.cwd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL, bufsize=0)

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
            if self.proc is None or self.proc.poll() is not None:
                self._start()
            assert self.proc and self.proc.stdin and self.proc.stdout
            self.proc.stdin.write(line.encode("utf-8") + b"\r\n")
            self.proc.stdin.flush()
            said: list[str] = []
            while True:
                raw = self.proc.stdout.readline()
                if not raw:                                 # (it ended: quit, or it failed)
                    self.proc = None
                    raise StarStereoError("StarStereo ended" + (": " + " / ".join(said) if said else ""))
                s = self._text(raw.rstrip(b"\r\n"))
                if s == "ok":
                    return "\n".join(said)
                if s.startswith("error: "):
                    raise StarStereoError(s[7:])
                said.append(s[1:] if s.startswith(".") else s)   # (a dot in front: taken off)

    def close(self) -> None:
        if self.proc and self.proc.poll() is None:
            try:
                self.proc.stdin.close()                     # (its input ended: the session does)
                self.proc.wait(timeout=5)
            except Exception:
                self.proc.kill()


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

    return mcp


def main() -> None:
    ap = argparse.ArgumentParser(description="StarStereo as an MCP server (stdio), through its /PIPE mode.")
    ap.add_argument("--exe", default=os.environ.get("STARSTEREO_EXE"),
                    help='STAR93.EXE (or a command line: "wine /opt/star93/STAR93.EXE")')
    ap.add_argument("--dir", default=os.environ.get("STARSTEREO_DIR", "."),
                    help="the folder it works in: file names in commands are relative to it")
    ap.add_argument("--data", help="a data file or .SSD document to open as it starts")
    a = ap.parse_args()
    if not a.exe:
        ap.error("--exe (or STARSTEREO_EXE): where STAR93.EXE is")
    exe = [a.exe] if Path(a.exe).exists() else shlex.split(a.exe, posix=os.name != "nt")
    pipe = Pipe(exe, Path(a.dir).resolve(), a.data)
    try:
        serve(pipe).run()                                   # (stdio: the client started us)
    finally:
        pipe.close()


if __name__ == "__main__":
    sys.exit(main())
