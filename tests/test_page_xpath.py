"""Tests of XPath in a Page against Chrome: document.evaluate(), XPathEvaluator, XPathExpression and XPathResult.

tests/xpath_cases.js runs in the Page program on the markup of _PAGE, which is the page that Chrome 157 ran it on from
a new profile, and each part of its record is compared with Chrome's in tests/data/xpath_cases.json: expressions over
HTML, XML and XHTML documents with HTML's rules for names, every axis and node test, predicates, operators and the
conversions between values, every result type with its iterator and snapshot forms and what invalidates an iterator,
the namespace resolver and what it reports, the interfaces, the functions and the tree scopes that id() looks in, and
the errors and messages of each.

The tests of the cases run where MITTO_PAGE_PROGRAM names the Page program, as tests/test_page_document.py does. A
resolver of a frame's window needs frames, so its test opens a Page through a Session on a local server, with the Page
program beside the library. A result whose attribute has left its element is not compared with Chrome, whose renderer
crashes reading it.
"""

import http.server
import json
import os
import subprocess
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_CASES = Path(__file__).parent / "xpath_cases.js"
_AS_CHROME = Path(__file__).parent / "data" / "xpath_cases.json"

# The page that Chrome ran the cases on, whose script fetched them and sent back their record. The Page program builds
# the same tree, script element included, and runs the cases itself.
_PAGE = (
    "<!doctype html><html><head><title>q</title></head><body><script>"
    "fetch('/cases.js').then(r => r.text()).then(t => fetch('/result', {method: 'POST', body: (0, eval)(t)}));"
    "</script></body></html>"
)


@pytest.fixture(scope="module")
def record() -> dict[str, Any]:
    """The record of the cases in the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    # Through standard input, since the cases are longer than a command line may be on Windows.
    result = subprocess.run(
        [path, f"--html={_PAGE}", "-"],
        input=_CASES.read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    parsed: dict[str, Any] = json.loads(result.stdout)
    return parsed


def _as_chrome() -> dict[str, Any]:
    cases: dict[str, Any] = json.loads(_AS_CHROME.read_text(encoding="utf-8"))["cases"]
    return cases


@pytest.mark.parametrize("part", list(_as_chrome()))
def test_xpath_gives_what_chrome_gives(record: dict[str, Any], part: str) -> None:
    expected: Any = _as_chrome()[part]
    actual: Any = record[part]
    if isinstance(expected, list) and isinstance(actual, list):
        # Item by item, so that a failure names the first case that differs.
        pairs = zip(cast(list[Any], actual), cast(list[Any], expected), strict=False)
        for index, (got, want) in enumerate(pairs):
            assert (index, got) == (index, want)
    assert actual == expected


# Chrome's renderer crashes reading these results, whose sort finds an attribute that has left its element, so no record
# of Chrome holds them. A Page sorts each tree's nodes among themselves, the trees in the order of their first nodes.
_DETACHED_ATTRIBUTE = """
(() => {
  const host = document.createElement("div");
  host.innerHTML = "<b id=bb a=1>x</b>";
  document.body.append(host);
  const b = document.getElementById("bb");
  const first = (expression) => document.evaluate(expression, document, null, XPathResult.FIRST_ORDERED_NODE_TYPE, null);
  const attribute_first = first("//b[@id='bb']/@a | //b[@id='bb']");
  const element_first = first("//b[@id='bb'] | //b[@id='bb']/@a");
  b.removeAttribute("a");
  return JSON.stringify([attribute_first.singleNodeValue.nodeName, element_first.singleNodeValue.nodeName]);
})();
"""


def test_a_result_whose_attribute_left_its_element_reads_its_first_node() -> None:
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [path, "--html=<!doctype html><body>", _DETACHED_ATTRIBUTE],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == ["a", "B"]


# A resolver of a frame's window, whose function, getter or member throws: Chrome 157 reports the error at that window, and
# the page's window hears nothing, as Chrome for Testing 157.0.8103.79 gave it for this script.
_RESOLVER_REALMS = """
(() => {
  const xml = new DOMParser().parseFromString('<r xmlns:a="urn:a"><a:item/></r>', "application/xml");
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const other = frame.contentWindow;
  const heard = [];
  const reported = [];
  other.addEventListener("error", (event) => { heard.push(event.message); event.preventDefault(); });
  addEventListener("error", (event) => { reported.push(event.message); event.preventDefault(); });
  const cases = [
    ["a function", new other.Function("prefix", "throw new Error('frame ' + prefix);")],
    ["a getter", other.eval("({ get lookupNamespaceURI() { throw new Error('frame getter'); } })")],
    ["an object's member", other.eval("({ lookupNamespaceURI(p) { throw new Error('frame member'); } })")],
  ];
  return cases.map(([name, resolver]) => {
    heard.length = 0;
    reported.length = 0;
    let result;
    try {
      result = xml.evaluate("//a:item", xml, resolver, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null).snapshotLength;
    } catch (error) {
      result = `${error.name}: ${error.message}`;
    }
    return [name, result, [...heard], [...reported]];
  });
})()
"""
_UNRESOLVABLE = "NamespaceError: Failed to execute 'evaluate' on 'Document': The string '//a:item' contains unresolvable namespaces."


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


# A frame's document, whose window has a lookupNamespaceURI() of its own.
_CHILD = (
    b"<!doctype html><title>c</title><script>window.lookupNamespaceURI = (p) => p === 'a' ? 'urn:a' : null;</script>"
)


@pytest.fixture
def page_url() -> Iterator[str]:
    """The URL of an empty page on 127.0.0.1, whose server answers /child with _CHILD, with the port of a second such server,
    of another origin, as its query."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            body = _CHILD if self.path.startswith("/child") else b"<!doctype html><title>t</title><body>"
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    servers = [QuietServer(("127.0.0.1", 0), Handler) for _ in range(2)]
    for server in servers:
        threading.Thread(target=server.serve_forever, daemon=True).start()
    yield f"http://127.0.0.1:{servers[0].server_port}/?{servers[1].server_port}"
    for server in servers:
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
def test_a_resolver_of_another_window_reports_what_it_throws_there(page_url: str) -> None:
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_RESOLVER_REALMS, timeout=_TIMEOUT_SECONDS)

    assert record == [
        ["a function", _UNRESOLVABLE, ["Uncaught Error: frame a"], []],
        ["a getter", _UNRESOLVABLE, ["Uncaught Error: frame getter"], []],
        ["an object's member", _UNRESOLVABLE, ["Uncaught Error: frame member"], []],
    ]


# A frame's window as a resolver, which is no function: Chrome 157 calls its lookupNamespaceURI() for a window of the
# page's origin, and reads nothing of a window of another origin, which resolves no prefix and reports nothing, as Chrome
# for Testing 157.0.8103.79 gave it for this script.
_FRAME_WINDOWS = """
(async () => {
  const xml = new DOMParser().parseFromString('<r xmlns:a="urn:a"><a:item/></r>', "application/xml");
  const reported = [];
  addEventListener("error", (event) => { reported.push(event.message); event.preventDefault(); });
  const add = async (src) => {
    const frame = document.createElement("iframe");
    frame.src = src;
    document.body.append(frame);
    await new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
    return frame;
  };
  const run = (resolver) => {
    reported.length = 0;
    let result;
    try {
      result = xml.evaluate("//a:item", xml, resolver, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null).snapshotLength;
    } catch (error) {
      result = `${error.name}: ${error.message}`;
    }
    return [result, [...reported]];
  };
  const same = await add("/child");
  const other = await add(`http://127.0.0.1:${location.search.slice(1)}/child`);
  return [run(same.contentWindow), run(other.contentWindow)];
})()
"""


@pytest.mark.usefixtures("page_program")
def test_a_window_of_another_origin_resolves_no_prefix(page_url: str) -> None:
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_FRAME_WINDOWS, timeout=_TIMEOUT_SECONDS)

    assert record == [[1, []], [_UNRESOLVABLE, []]]
