"""The bridge to the C program `nexoffice` (source in c/), which writes the Word, Excel and PowerPoint files.

The C program runs as a separate process, not inside Python: if it ever crashed, only that one request would fail
and the website would go on. It reads plain text on stdin and writes the finished file on stdout (see c/README.md).
"""
import os
import subprocess
import sys
from pathlib import Path

from app.config import BASE_DIR
from app.errors import ApiError
from app.services.pdf_tools import PdfToolError

TIMEOUT_SECONDS = 40
MEMORY_LIMIT = 1024 * 1024 * 1024         # the C program may use at most 1 GB (Linux only)
MIME = {
    "docx": "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
    "xlsx": "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
    "pptx": "application/vnd.openxmlformats-officedocument.presentationml.presentation",
}


def binary() -> Path | None:
    """Where the compiled program is: NEXOFFICE_BIN, else bin/nexoffice (bin/nexoffice.exe on Windows)."""
    wanted = os.getenv("NEXOFFICE_BIN")
    candidates = [Path(wanted)] if wanted else [BASE_DIR / "bin" / "nexoffice", BASE_DIR / "bin" / "nexoffice.exe"]
    return next((c for c in candidates if c.is_file()), None)


def available() -> bool:
    return binary() is not None


def _limit_memory(pid: int) -> None:
    if sys.platform.startswith("linux"):
        try:
            import resource
            resource.prlimit(pid, resource.RLIMIT_AS, (MEMORY_LIMIT, MEMORY_LIMIT))
        except Exception:      # a limit is a bonus, never a reason to fail
            pass


def build(kind: str, text: str) -> bytes:
    """Make a .docx, .xlsx or .pptx file from text in the format of c/README.md."""
    exe = binary()
    if exe is None:
        raise ApiError(503, "office_unavailable")
    data = text.encode("utf-8", "replace")
    process = subprocess.Popen([str(exe), kind], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    _limit_memory(process.pid)
    try:
        out, _err = process.communicate(data, timeout=TIMEOUT_SECONDS)
    except subprocess.TimeoutExpired:
        process.kill()
        process.communicate()
        raise PdfToolError("The conversion took too long", "office_failed")
    if process.returncode == 0:
        return out
    if process.returncode == 4:
        raise PdfToolError("There is nothing to convert", "office_no_text")
    if process.returncode == 3:
        raise PdfToolError("The result would be too large", "office_too_big")
    raise PdfToolError("The conversion failed", "office_failed")
