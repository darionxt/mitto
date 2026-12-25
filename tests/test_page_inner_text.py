"""innerText and outerText, as Chrome 157 has them.

The web-platform-tests hold most of the getter. tests/inner_text_cases.js, which runs in the Page program, has what they
leave out: the records that an observer gets of both setters, where ranges end up, when custom elements hear of it, the
errors, what a script's text runs, and the text of what is hidden, masked, in a select, positioned or in the top layer.
PAGES holds what needs a page of its own, on a local server: policies that ask for Trusted Types, which a script's
innerText holds a string to, and a frame's document.

tests/data/inner_text_cases.json holds what Chrome for Testing 157.0.8103.79 gave on macOS, headless, twice with the same
result: of the cases, and of what each page's script wrote.
"""

import contextlib
import http.server
import json
import os
import subprocess
import threading
import time
from collections.abc import Generator
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_RECORD: dict[str, dict[str, Any]] = json.loads(
    (_TESTS / "data" / "inner_text_cases.json").read_text(encoding="utf-8"),
)

# The cases where the Runtime differs from Chrome, by name, with the reason.
_KNOWN_GAPS = {
    "content-visibility: auto": "content-visibility: auto is as visible: no rendering step finds what is on screen",
}
# The same of single lines of a page's log, by the page and what the line begins with.
_KNOWN_GAPS_OF_LINES = {
    ("a frame", "in a frame without a box: "): "a document in such a frame has boxes here and none in Chrome",
}

# The document that the cases run in.
CASES_PAGE = "<!DOCTYPE html><body>"
CASES = (_TESTS / "inner_text_cases.js").read_text(encoding="utf-8")

_POLICY = "require-trusted-types-for 'script'"
_ENFORCED = ("Content-Security-Policy", _POLICY)
_REPORT_ONLY = ("Content-Security-Policy-Report-Only", _POLICY)
_BEGIN = """<!DOCTYPE html><meta charset=utf-8><body><script>
const out = {log: [], events: []};
const ran = (value) => out.log.push("ran " + value);
document.addEventListener("securitypolicyviolation", (e) => {
  out.events.push([e.blockedURI, e.effectiveDirective, e.disposition, e.sample]);
});
const attempt = (name, f) => {
  try { out.log.push(`${name}: ${f()}`); } catch (e) { out.log.push(`${name} threw ${e.name}: ${e.message}`); }
};
const make = (parent = document.body) => {
  const script = document.createElement("script");
  parent?.append(script);
  return script;
};
const inner = (script, value) => { script.innerText = value; return script.text; };
const setHTMLElementInnerText = Object.getOwnPropertyDescriptor(HTMLElement.prototype, "innerText").set;
const policy = trustedTypes.createPolicy("own", {createHTML: (s) => s, createScript: (s) => s});
"""
# Violations reach the document from tasks, which this one follows.
_END = "\nsetTimeout(() => { window.record = out; }, 100);\n</script>"
_DEFAULT = """
let answer = (s) => s;
trustedTypes.createPolicy("default", {createScript: (s, type, sink) => {
  out.log.push(`default policy: ${JSON.stringify(s)}, ${type}, ${sink}`);
  return answer(s);
}});
"""
_STRINGS = """
attempt("a string", () => inner(make(), "ran('a string')"));
attempt("a string of two lines", () => inner(make(), "ran('one')\\nran('two')"));
attempt("the empty string", () => inner(make(), ""));
attempt("null", () => inner(make(), null));
attempt("undefined", () => inner(make(), undefined));
attempt("a TrustedHTML", () => inner(make(), policy.createHTML("ran('markup')")));
attempt("a TrustedScript", () => inner(make(), policy.createScript("ran('trusted')")));
attempt("what a script had", () => {
  const script = make(null);
  script.innerText = policy.createScript("ran('first')");
  try { script.innerText = "ran('second')"; } catch { out.log.push("the second threw"); }
  document.body.append(script);
  return script.text;
});
attempt("a div", () => { const div = document.createElement("div"); return inner(div, "a string") ?? div.innerText; });
"""
_NO_SINK = """
attempt("HTMLElement's setter before it is in", () => {
  const script = make(null);
  setHTMLElementInnerText.call(script, "ran('HTMLElement 1')");
  document.body.append(script);
  return script.text;
});
attempt("HTMLElement's setter once it is in", () => {
  const script = make();
  setHTMLElementInnerText.call(script, "ran('HTMLElement 2')");
  return script.text;
});
attempt("HTMLElement's setter with a TrustedScript", () => {
  const script = make();
  setHTMLElementInnerText.call(script, policy.createScript("ran('HTMLElement 3')"));
  return script.text;
});
attempt("HTMLElement's setter after the script's own", () => {
  const script = make(null);
  script.innerText = policy.createScript("ran('own')");
  setHTMLElementInnerText.call(script, "ran('HTMLElement 4')");
  document.body.append(script);
  return script.text;
});
attempt("the same text by HTMLElement's setter", () => {
  const script = make(null);
  script.innerText = policy.createScript("ran('same')");
  setHTMLElementInnerText.call(script, "ran('same')");
  document.body.append(script);
  return script.text;
});
attempt("the script's own setter after HTMLElement's", () => {
  const script = make(null);
  setHTMLElementInnerText.call(script, "ran('HTMLElement 5')");
  script.innerText = policy.createScript("ran('own 5')");
  document.body.append(script);
  return script.text;
});
attempt("a Text child", () => {
  const script = make(null);
  script.append("ran('a child')");
  document.body.append(script);
  return script.text;
});
attempt("two lines whose <br> goes", () => {
  const script = make(null);
  script.innerText = policy.createScript("ran('three')\\n,ran('four')");
  script.querySelector("br").remove();
  document.body.append(script);
  return script.text;
});
attempt("a copy", () => {
  const script = make(null);
  script.innerText = policy.createScript("ran('a copy')");
  document.body.append(script.cloneNode(true));
  return script.text;
});
"""
_ANSWERS = """
for (const [name, value] of [["another text", "ran('changed')"], ["null", null], ["undefined", undefined], ["", ""]]) {
  answer = () => value;
  attempt(`the default policy gives ${name}`, () => inner(make(), "ran('given')"));
}
answer = () => { throw new RangeError("no"); };
attempt("the default policy throws", () => inner(make(), "ran('given')"));
"""
_FRAME = """
const frame = document.createElement("iframe");
document.body.append(frame);
const {body, head, documentElement} = frame.contentDocument;
head.innerHTML = "<title>t</title><style>u {}</style>";
body.innerHTML = "<p>a</p><p>b</p>";
attempt("texts", () => JSON.stringify([documentElement, body, head, head.firstChild].map((e) => e.innerText)));
frame.style.display = "none";
attempt("in a frame without a box", () => JSON.stringify(body.innerText));
frame.style.display = "";
attempt("in a frame with a box again", () => JSON.stringify(body.innerText));
frame.remove();
attempt("in a frame that went", () => JSON.stringify(body.innerText));
"""
# The lines of each page's response and the parts of its script.
_PAGE_PARTS: dict[str, tuple[list[tuple[str, str]], list[str]]] = {
    "no policy": ([], [_STRINGS, _NO_SINK]),
    "enforced": ([_ENFORCED], [_STRINGS, _NO_SINK]),
    "report-only": ([_REPORT_ONLY], [_STRINGS, _NO_SINK]),
    "enforced with a default policy": ([_ENFORCED], [_DEFAULT, _STRINGS, _NO_SINK, _ANSWERS]),
    "report-only with a default policy": ([_REPORT_ONLY], [_DEFAULT, _STRINGS, _ANSWERS]),
    "a frame": ([], [_FRAME]),
}
# The same with its markup.
PAGES = {name: (headers, "".join((_BEGIN, *parts, _END))) for name, (headers, parts) in _PAGE_PARTS.items()}


class PageServer(QuietServer):
    """Serves the pages, each at the path of its number."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)

    def url_of(self, name: str) -> str:
        return f"http://127.0.0.1:{self.server_port}/{list(PAGES).index(name)}"


class _Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        number = self.path.removeprefix("/")
        if not number.isdecimal():
            self.send_error(404)
            return
        headers, markup = list(PAGES.values())[int(number)]
        body = markup.encode()
        self.send_response(200)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@contextlib.contextmanager
def serve_pages() -> Generator[PageServer]:
    """Serve PAGES on a port of 127.0.0.1 until the block ends."""
    server = PageServer()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        yield server
    finally:
        server.shutdown()
        server.server_close()


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={CASES_PAGE}", "-"],
        input=CASES,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.mark.parametrize(
    "name",
    [
        pytest.param(name, marks=pytest.mark.xfail(reason=_KNOWN_GAPS[name], strict=True))
        if name in _KNOWN_GAPS
        else name
        for name in _RECORD["cases"]
    ],
)
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _RECORD["cases"][name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_RECORD["cases"])


def _open(name: str) -> dict[str, Any]:
    """Return what the page of this name gave in a Session."""
    with (
        serve_pages() as server,
        mitto.Session() as session,
        session._open_page(server.url_of(name), timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        record = None
        while record is None and time.monotonic() < deadline:
            record = json.loads(page.evaluate("JSON.stringify(window.record ?? null)", timeout=_TIMEOUT_SECONDS))
            if record is None:
                time.sleep(0.05)
    assert isinstance(record, dict)
    return cast(dict[str, Any], record)


def _without_gaps(name: str, record: dict[str, Any]) -> dict[str, Any]:
    """Return the record of the page of this name with each line that is a Known Gap cut to its beginning."""
    gaps = [line for page, line in _KNOWN_GAPS_OF_LINES if page == name]
    return record | {"log": [next((gap for gap in gaps if line.startswith(gap)), line) for line in record["log"]]}


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(PAGES))
def test_a_page_gives_what_chrome_gives(name: str) -> None:
    assert _without_gaps(name, _open(name)) == _without_gaps(name, _RECORD["pages"][name])


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize(
    "name",
    [
        pytest.param(name, marks=pytest.mark.xfail(reason=reason, strict=True))
        for (name, _), reason in _KNOWN_GAPS_OF_LINES.items()
    ],
)
def test_a_page_with_gaps_gives_what_chrome_gives(name: str) -> None:
    assert _open(name) == _RECORD["pages"][name]
