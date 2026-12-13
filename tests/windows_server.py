"""The local server of the cases of windows that a page opens, tests/windows_cases.js, which both the Page and Chrome run.

/case?c=NAME is the page that runs case NAME, /popup and /p the pages of the windows that it opens, and /back a page that goes
back. A page whose query has cluster=0 asks for a site-keyed agent cluster, and /download is a download. The server keeps the
requests of those windows' pages and downloads, with what their headers say, and what each case posts to /result.
"""

import http.server
import json
import threading
import urllib.parse
from pathlib import Path
from typing import Any

from tests.local_server import QuietServer

CASES = (Path(__file__).parent / "windows_cases.js").read_text(encoding="utf-8")
# What a request of a window's page says, which the record keeps.
HEADERS = (
    "Referer",
    "Origin",
    "Sec-Fetch-Site",
    "Sec-Fetch-Mode",
    "Sec-Fetch-Dest",
    "Sec-Fetch-User",
    "Upgrade-Insecure-Requests",
)
_PAGE = "<!doctype html><body><script src='/cases.js'></script><script>run()</script>"


class WindowsServer(QuietServer):
    """Serves the cases, and keeps the requests of their windows' pages and what each case saw."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self._lock = threading.Condition()
        self.requests: dict[str, list[str]] = {}
        self.results: dict[str, list[str]] = {}

    @property
    def url(self) -> str:
        """The origin A of the cases, of 127.0.0.1."""
        return f"http://127.0.0.1:{self.server_port}"

    def plain(self, text: str) -> str:
        """Return `text` without the port: A for 127.0.0.1's origin and B for localhost's."""
        text = text.replace(f"http://127.0.0.1:{self.server_port}", "A")
        return text.replace(f"http://localhost:{self.server_port}", "B")

    def add_request(self, case: str, line: str) -> None:
        with self._lock:
            self.requests.setdefault(case, []).append(line)

    def add_result(self, case: str, log: list[str]) -> None:
        with self._lock:
            self.results[case] = log
            self._lock.notify_all()

    def wait_for_result(self, case: str, timeout: float) -> list[str] | None:
        """Wait until case `case` has posted what it saw, and return it, or None once `timeout` has passed."""
        with self._lock:
            self._lock.wait_for(lambda: case in self.results, timeout=timeout)
            return self.results.get(case)


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _send(self, status: int, kind: str, body: bytes, extra: tuple[tuple[str, str], ...] = ()) -> None:
        self.send_response(status)
        self.send_header("Content-Type", kind)
        for name, value in extra:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:
        assert isinstance(self.server, WindowsServer)
        path, _, query = self.path.partition("?")
        if path == "/cases.js":
            self._send(200, "text/javascript", CASES.encode())
            return
        if path not in ("/case", "/popup", "/p", "/back", "/download"):
            self._send(404, "text/plain", b"")
            return
        if path in ("/popup", "/p", "/download"):
            fields = self._keep(path, query)
            if path == "/download":
                self._send(200, "text/plain", b"x", (("Content-Disposition", "attachment; filename=x.txt"),))
                return
            if "cluster" in fields:
                self._send(200, "text/html", _PAGE.encode(), (("Origin-Agent-Cluster", "?0"),))
                return
        self._send(200, "text/html", _PAGE.encode())

    def do_POST(self) -> None:
        assert isinstance(self.server, WindowsServer)
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        path, _, query = self.path.partition("?")
        if path == "/result":
            case = urllib.parse.parse_qs(query)["c"][0]
            self._send(200, "text/plain", b"")
            self.server.add_result(case, json.loads(body))
            return
        if path in ("/popup", "/p"):
            # A form's POST, which a window's page answers.
            self._keep(path, query, body)
            self._send(200, "text/html", _PAGE.encode())
            return
        self._send(404, "text/plain", b"")

    def _keep(self, path: str, query: str, posted: bytes | None = None) -> dict[str, list[str]]:
        """Keep the request of a window's page in its case's record, with what a POST sent, and return its query's
        fields."""
        assert isinstance(self.server, WindowsServer)
        fields = urllib.parse.parse_qs(query)
        case = fields.get("c", ["-"])[0]
        host = "A" if self.headers["Host"].startswith("127.") else "B"
        said = [self.server.plain(self.headers.get(name, "-")) for name in HEADERS]
        # The query says which case and which window, beside what the window does, which only the case's own say.
        shown = "&".join(f"{key}={value[0]}" for key, value in sorted(fields.items()) if key != "c")
        line = [host, path + (f"?{shown}" if shown else ""), *said]
        if posted is not None:
            line += ["POST", self.headers.get("Content-Type", "-"), posted.decode()]
        self.server.add_request(case, " ".join(line))
        return fields

    def log_message(self, format: str, *args: Any) -> None:
        pass


def recorded() -> dict[str, Any]:
    """What Chrome gave for each case, as tests/data/windows_cases.json holds it."""
    return json.loads((Path(__file__).parent / "data" / "windows_cases.json").read_text(encoding="utf-8"))
