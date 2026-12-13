"""The local server of the cases of windows that a page opens, tests/windows_cases.js, which both the Page and Chrome run.

/case?c=NAME is the page that runs case NAME, /popup and /p the pages of the windows that it opens, and /back a page that goes
back. A page whose query has cluster=0 asks for a site-keyed agent cluster, and /download is a download. A case whose name
starts with "coop VALUE" runs in a page with that Cross-Origin-Opener-Policy, and "coop VALUE coep" with require-corp too; a
window's page takes its policies from its query: coop, coopro (report-only) and coep. /go redirects to the URL that its
query's `to` names, with the policies of its query too. A window whose opener a policy cut posts what it sees to /told,
which the case's page reads back, and /drop closes the connection with no response. The server keeps the requests of those
windows' pages, redirects and downloads, with what their headers say, and what each case posts to /result.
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
        self._told: dict[str, list[bytes]] = {}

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

    def add_told(self, case: str, body: bytes) -> None:
        with self._lock:
            self._told.setdefault(case, []).append(body)
            self._lock.notify_all()

    def take_told(self, case: str, timeout: float) -> bytes | None:
        """Wait until a window of case `case` has posted what it sees to /told, and return the first such post that is
        left, or None once `timeout` has passed."""
        with self._lock:
            self._lock.wait_for(lambda: bool(self._told.get(case)), timeout=timeout)
            told = self._told.get(case)
            return told.pop(0) if told else None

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
        if path == "/drop":
            # A response that never comes: the connection closes first.
            self.close_connection = True
            return
        if path == "/told":
            # What a window of the case posted to /told, which the case's page waits for.
            told = self.server.take_told(urllib.parse.parse_qs(query)["c"][0], _TOLD_SECONDS)
            self._send(200, "application/json", told if told is not None else b"null")
            return
        if path not in ("/case", "/popup", "/p", "/back", "/download", "/go"):
            self._send(404, "text/plain", b"")
            return
        if path == "/case":
            self._send(200, "text/html", _PAGE.encode(), _case_policies(urllib.parse.parse_qs(query).get("c", [""])[0]))
            return
        if path in ("/popup", "/p", "/download", "/go"):
            fields = self._keep(path, query)
            policies = _policies(fields)
            if path == "/download":
                self._send(200, "text/plain", b"x", (("Content-Disposition", "attachment; filename=x.txt"),))
                return
            if path == "/go":
                self._send(302, "text/plain", b"", (("Location", fields["to"][0]), *policies))
                return
            if "cluster" in fields:
                self._send(200, "text/html", _PAGE.encode(), (("Origin-Agent-Cluster", "?0"), *policies))
                return
            self._send(200, "text/html", _PAGE.encode(), policies)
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
        if path == "/told":
            self._send(200, "text/plain", b"")
            self.server.add_told(urllib.parse.parse_qs(query)["c"][0], body)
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
        shown = "&".join(
            f"{key}={self.server.plain(value[0])}" for key, value in sorted(fields.items()) if key not in ("c", "to")
        )
        line = [host, path + (f"?{shown}" if shown else ""), *said]
        if posted is not None:
            line += ["POST", self.headers.get("Content-Type", "-"), posted.decode()]
        self.server.add_request(case, " ".join(line))
        return fields

    def log_message(self, format: str, *args: Any) -> None:
        pass


# How long a case's page waits for what a window posts to /told.
_TOLD_SECONDS = 10.0
# The header of each policy that a window's page takes from its query.
_POLICY_HEADERS = (
    ("coop", "Cross-Origin-Opener-Policy"),
    ("coopro", "Cross-Origin-Opener-Policy-Report-Only"),
    ("coep", "Cross-Origin-Embedder-Policy"),
)


def _policies(fields: dict[str, list[str]]) -> tuple[tuple[str, str], ...]:
    """The policy headers of a window's page or a redirect that its query's fields ask for."""
    return tuple((header, fields[key][0]) for key, header in _POLICY_HEADERS if key in fields)


def _case_policies(case: str) -> tuple[tuple[str, str], ...]:
    """The policy headers of case `case`'s page: its Cross-Origin-Opener-Policy for a name "coop VALUE ...", with
    Cross-Origin-Embedder-Policy require-corp for "coop VALUE coep ..."."""
    words = case.split(" ")
    if words[0] != "coop" or len(words) < 2:
        return ()
    policies = [("Cross-Origin-Opener-Policy", words[1])]
    if len(words) > 2 and words[2] == "coep":
        policies.append(("Cross-Origin-Embedder-Policy", "require-corp"))
    return tuple(policies)


def recorded() -> dict[str, Any]:
    """What Chrome gave for each case, as tests/data/windows_cases.json holds it."""
    return json.loads((Path(__file__).parent / "data" / "windows_cases.json").read_text(encoding="utf-8"))
