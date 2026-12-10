"""A form's POST in a Page that a Session opened, as Chrome 157 gives it.

tests/form_post_cases.js runs on tests/data/form_post_page.html, and each case's value is compared with what Chrome for
Testing 157.0.8103.79 gave for the same script on the same markup, in tests/data/form_post_cases.json. The local server
answers each POST with a document titled with its method and path, keeps each request with its body, which a case reads
at /log, so each body is compared byte for byte with the one that Chrome sent, and answers by the path with a 303 or a
307, or with Cache-Control no-store or max-age, as the recording's server did. The Session keeps responses in memory, as
Chrome always has a cache, so that a traversal to a POST's entry may find its response. docs/runtime.md, "Forms", says
what a Page does.
"""

import dataclasses
import http.server
import json
import socket
import threading
import time
from collections.abc import Iterator, Mapping
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._errors import PageEndedError
from mitto._page import Page, PageNavigation
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 300
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "form_post_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "form_post_page.html").read_bytes()
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "form_post_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
# What a Page does otherwise than Chrome, each a Known Gap that docs/runtime.md names.
_KNOWN_GAPS = {
    "post_into_an_object_s_frame": "a POST into an object's or an embed's frame goes nowhere",
    "back_to_a_fragment_of_a_post": "a traversal to an entry that a navigation within the document made goes as a GET",
}


@dataclasses.dataclass
class Served:
    """The page's URL, and each request that the server was asked."""

    url: str
    requests: list[dict[str, Any]]


def _path_headers(path: str) -> list[tuple[str, str]]:
    if "nostore" in path:
        return [("Cache-Control", "no-store")]
    if "maxage" in path:
        return [("Cache-Control", "max-age=3600")]
    if "etag" in path:
        return [("ETag", '"v"')]
    if "form-action?none" in path:
        return [("Content-Security-Policy", "form-action 'none'")]
    return []


@pytest.fixture(scope="module")
def served() -> Iterator[Served]:
    """Serve the page at /page, and a document of its method and path for every other request, keeping each."""
    requests: list[dict[str, Any]] = []

    class Handler(http.server.BaseHTTPRequestHandler):
        def _answer(self, body: bytes, headers: list[tuple[str, str]]) -> None:
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            for name, value in headers:
                self.send_header(name, value)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _redirect(self, status: int, location: str) -> None:
            self.send_response(status)
            self.send_header("Location", location)
            self.send_header("Content-Length", "0")
            self.end_headers()

        def do_GET(self) -> None:
            if self.path == "/log":
                self._answer(json.dumps(requests).encode(), [])
                return
            requests.append({"method": "GET", "path": self.path, "referer": self.headers.get("Referer")})
            if "waiting" in self.path:
                time.sleep(1)
            if self.path.startswith("/page"):
                self._answer(_PAGE, [])
            else:
                self._answer(f"<title>GET {self.path}</title>".encode(), _path_headers(self.path))

        def do_POST(self) -> None:
            body = self.rfile.read(int(self.headers.get("Content-Length", "0")))
            requests.append(
                {
                    "method": "POST",
                    "path": self.path,
                    "content_type": self.headers.get("Content-Type"),
                    "origin": self.headers.get("Origin"),
                    "referer": self.headers.get("Referer"),
                    "cache_control": self.headers.get("Cache-Control"),
                    "if_none_match": self.headers.get("If-None-Match"),
                    "body": body.decode("latin-1"),
                }
            )
            if "303-fails" in self.path:
                self._redirect(303, "http://127.0.0.1:1/after303")
            elif "303" in self.path:
                self._redirect(303, "/after303")
            elif "307" in self.path and "redirected" not in self.path:
                self._redirect(307, self.path + "&redirected")
            else:
                self._answer(f"<title>POST {self.path}</title>".encode(), _path_headers(self.path))

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield Served(f"http://127.0.0.1:{server.server_port}/page", requests)
    finally:
        server.shutdown()
        server.server_close()


def _library() -> None:
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture(scope="module")
def cases(served: Served) -> dict[str, str]:
    """Run the cases in a Page that a Session with a cache opened, or skip without a Page program."""
    _library()
    with (
        mitto.Session(cache="memory") as session,
        session._open_page(served.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize(
    "name",
    [
        pytest.param(name, marks=pytest.mark.xfail(reason=_KNOWN_GAPS[name], strict=True))
        if name in _KNOWN_GAPS
        else name
        for name in _CHROME_CASES
    ],
)
def test_a_form_post_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def test_a_post_too_large_for_a_message_goes_nowhere(served: Served) -> None:
    """A body that leaves its request no room in a frame of 16 MiB is a Known Gap: the frame keeps its document, and
    its navigation that waited stops as the submission is planned, as Chrome's does."""
    _library()
    script = """(async () => {
      const iframe = document.createElement("iframe");
      iframe.name = "large";
      document.body.append(iframe);
      const div = document.createElement("div");
      div.innerHTML = "<form method=post target=large action=/large><textarea name=a></textarea></form>" +
        "<form method=post target=large action=/small><input name=a value=1></form>";
      document.body.append(div);
      const [large, small] = div.querySelectorAll("form");
      large.elements.a.value = "x".repeat(16 * 1024 * 1024);
      iframe.contentWindow.location.href = "/waiting-large";
      large.submit();
      await new Promise((resolve) => setTimeout(resolve, 1500));
      const before = iframe.contentDocument.URL;
      const loaded = new Promise((resolve) => iframe.addEventListener("load", resolve, {once: true}));
      small.submit();
      await loaded;
      return JSON.stringify([before, iframe.contentDocument.title]);
    })()"""
    with (
        mitto.Session() as session,
        session._open_page(served.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = json.loads(page.evaluate(script, timeout=_TIMEOUT_SECONDS))
    assert result == ["about:blank", "POST /small"]
    paths = [request["path"] for request in served.requests if request["method"] == "POST"]
    assert "/large" not in paths
    assert "/small" in paths


def test_a_traversal_to_a_frame_s_entry_whose_kind_has_no_template_fails(
    served: Served, monkeypatch: pytest.MonkeyPatch
) -> None:
    """A frame's POST that a 303 made a GET leaves a record of the Kind iframe, which a Page whose options give that
    Kind's template only with a body has none for: a traversal to its entry fails as a request of no template does, and
    the frame shows an error page, where the library would end the process."""
    _library()
    open_page = _native.Session.open_page

    def without_iframe(
        self: _native.Session,
        start: _native.PageStart,
        *,
        url: str | None = None,
        requests: Mapping[str, _native.PageRequestTemplate] | None = None,
    ) -> _native.NativePage:
        kept = {kind: template for kind, template in (requests or {}).items() if kind != "iframe"}
        return open_page(self, start, url=url, requests=kept)

    monkeypatch.setattr(_native.Session, "open_page", without_iframe)
    script = """(async () => {
      const iframe = document.createElement("iframe");
      iframe.name = "t";
      document.body.append(iframe);
      await new Promise((resolve) => setTimeout(resolve, 100));
      const loaded = () => new Promise((resolve) => iframe.addEventListener("load", resolve, {once: true}));
      const submit = async (action) => {
        const div = document.createElement("div");
        div.innerHTML = `<form method=post target=t action="${action}"><input name=a value=1></form>`;
        document.body.append(div);
        const load = loaded();
        div.querySelector("form").submit();
        await load;
        div.remove();
        return iframe.contentDocument.title;
      };
      const first = await submit("/redirect?303");
      const second = await submit("/second");
      const back = loaded();
      history.back();
      await back;
      return JSON.stringify([first, second, iframe.contentDocument ? iframe.contentDocument.title : null]);
    })()"""
    with (
        mitto.Session(cache="memory") as session,
        session._open_page(served.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        before = len(served.requests)
        result = json.loads(page.evaluate(script, timeout=_TIMEOUT_SECONDS))
    assert result == ["GET /after303", "POST /second", None]
    requests = [
        (request["method"], request["path"])
        for request in served.requests[before:]
        if request["path"] != "/favicon.ico"
    ]
    assert requests == [("POST", "/redirect?303"), ("GET", "/after303"), ("POST", "/second")]


def test_a_traversal_to_a_frame_s_error_page_after_a_303_repeats_the_post_from_the_cache(served: Served) -> None:
    """A frame's POST that a 303 sends on to a URL that fails puts its error page's entry at the URL that it started at
    (Known Gap), whose record keeps the form's POST: a traversal to it repeats the POST from the cache alone, which has
    no response of it, so nothing goes to the server, where a GET of the form's action would, which no hop made."""
    _library()
    script = """(async () => {
      const iframe = document.createElement("iframe");
      iframe.name = "e";
      document.body.append(iframe);
      await new Promise((resolve) => setTimeout(resolve, 100));
      const loaded = (ms = 3000) =>
        new Promise((resolve) => {
          const timer = setTimeout(() => resolve(false), ms);
          iframe.addEventListener("load", () => { clearTimeout(timer); resolve(true); }, {once: true});
        });
      const div = document.createElement("div");
      div.innerHTML = `<form method=post target=e action="/redirect?303-fails"><input name=a value=1></form>`;
      document.body.append(div);
      let load = loaded();
      div.querySelector("form").submit();
      const failed = await load;
      load = loaded();
      iframe.src = "/after-error";
      const next = await load;
      load = loaded();
      history.back();
      const back = await load;
      return JSON.stringify([failed, next, back]);
    })()"""
    with (
        mitto.Session(cache="memory") as session,
        session._open_page(served.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        before = len(served.requests)
        result = json.loads(page.evaluate(script, timeout=_TIMEOUT_SECONDS))
    assert result == [True, True, True]
    requests = [
        (request["method"], request["path"])
        for request in served.requests[before:]
        if request["path"] != "/favicon.ico"
    ]
    assert requests == [("POST", "/redirect?303-fails"), ("GET", "/after-error")]


def test_the_records_of_committed_posts_let_their_bodies_go(served: Served) -> None:
    """Each body of a form's POST that the library holds counts as one of the Page's 2700 requests at once, a document's
    record's too, until the record goes, as the session history and the bound on records let old ones go. A frame that
    commits 150 POSTs leaves room for 2,560 requests that the server never answers, and 200 more reach the bound."""
    _library()
    commits = """(async () => {
      const iframe = document.createElement("iframe");
      iframe.name = "m";
      document.body.append(iframe);
      await new Promise((resolve) => setTimeout(resolve, 100));
      const form = document.createElement("form");
      form.method = "post";
      form.target = "m";
      form.innerHTML = "<input name=a value=1>";
      document.body.append(form);
      for (let i = 0; i < 150; i++) {
        form.action = `/committed-${i}`;
        const loaded = new Promise((resolve) => iframe.addEventListener("load", resolve, {once: true}));
        form.submit();
        await loaded;
      }
      return iframe.contentDocument.title;
    })()"""
    with (
        socket.create_server(("127.0.0.1", 0), backlog=64) as held,
        mitto.Session(cache="memory") as session,
        session._open_page(served.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        held_url = f"http://127.0.0.1:{held.getsockname()[1]}/held"

        def fetches(count: int) -> str:
            return f"""(async () => {{
              for (let i = 0; i < {count}; i++) fetch("{held_url}?" + i, {{mode: "no-cors"}}).catch(() => {{}});
              await new Promise((resolve) => setTimeout(resolve, 1000));
              return "{count}";
            }})()"""

        assert page.evaluate(commits, timeout=_TIMEOUT_SECONDS) == "POST /committed-149"
        assert page.evaluate(fetches(2560), timeout=_TIMEOUT_SECONDS) == "2560"
        with pytest.raises(PageEndedError, match="more than 2700 requests at once"):
            page.evaluate(fetches(200), timeout=_TIMEOUT_SECONDS)


# What Chrome for Testing 157.0.8103.79 gave as a tab went back to a top-level form POST's document, whose script had
# noted its pagehide and pageshow: [window.marker, sessionStorage.hide, sessionStorage.show, its navigation's type, its
# title, its path], and the requests after the tab's start at /page. Its back/forward cache keeps no document whose
# method is not GET, so the document comes again from the HTTP cache, with no request, but keeps one once pushState()
# made its method GET.
_TOP_LEVEL_POST_THEN_BACK = {
    "plain": [None, "false,", None, "back_forward", "POST /top-plain", "/top-plain"],
    "push_state": [1, "true,", "true,", "navigate", "POST /top-push_state", "/top-push_state?pushed"],
}


@pytest.mark.parametrize("kind", list(_TOP_LEVEL_POST_THEN_BACK))
def test_a_top_level_post_s_document_is_kept_only_once_push_state_makes_its_method_get(
    served: Served, kind: str
) -> None:
    _library()
    at = f"/top-{kind}?pushed" if kind == "push_state" else f"/top-{kind}"
    note = (
        "window.marker = 1;"
        " addEventListener('pagehide', e => { sessionStorage.hide = (sessionStorage.hide || '') + e.persisted + ','; });"
        " addEventListener('pageshow', e => { sessionStorage.show = (sessionStorage.show || '') + e.persisted + ','; });"
    )
    if kind == "push_state":
        note += f" history.pushState(null, '', '{at}');"
    state = (
        "JSON.stringify([window.marker ?? null, sessionStorage.hide ?? null, sessionStorage.show ?? null,"
        " performance.getEntriesByType('navigation')[0].type, document.title, location.pathname + location.search])"
    )

    def next_document(page: Page) -> PageNavigation:
        while (navigation := page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)).same_document:
            pass
        return navigation

    with (
        mitto.Session(cache="memory") as session,
        session._open_page(served.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        before = len(served.requests)
        page.evaluate(
            f"document.body.insertAdjacentHTML('beforeend', '<form method=post action=/top-{kind}>"
            "<input name=a value=1></form>'); document.forms[document.forms.length - 1].submit(); 0"
        )
        assert next_document(page).url.endswith(f"/top-{kind}")
        page.evaluate(note + f" location.href = '/next-{kind}'; 0")
        assert next_document(page).url.endswith(f"/next-{kind}")
        page.evaluate("history.back(); 0")
        assert next_document(page).restored == (kind == "push_state")
        page.evaluate("new Promise(r => setTimeout(r, 300))")
        value = json.loads(page.evaluate(state))
    assert value == _TOP_LEVEL_POST_THEN_BACK[kind]
    requests = [request for request in served.requests[before:] if request["path"] != "/favicon.ico"]
    assert [(request["method"], request["path"], request.get("body")) for request in requests] == [
        ("POST", f"/top-{kind}", "a=1"),
        ("GET", f"/next-{kind}", None),
    ]
