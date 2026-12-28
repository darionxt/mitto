"""What a Page's mouse drags from Python, through both APIs, as Chrome 157 on Windows does it: an element, a link, an
image and a selection, over what takes them and what does not, into a frame, at rest, and to its end by the button and by
Escape.

The events of the first cases and of the link are as a recording of Chrome 157 on Windows 11 has them. docs/runtime.md,
"Input", says what a Page does.
"""

import http.server
import itertools
import threading
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._input import key_samples, move_samples
from tests.local_server import QuietServer

_TIMEOUT = 30

# The same place comes again as long as the mouse is there, so what repeats is logged once.
_PAGE = """<!DOCTYPE html><title>t</title>
<style>
  body { margin: 0; height: 600px; font: 20px/30px Arial; }
  .box { position: absolute; top: 0; width: 100px; height: 100px; background: silver; }
</style>
<script>
  const log = [];
  function nameOf(node) {
    return node === document ? "document" : node === window ? "window" : node.id || node.localName || node.nodeName;
  }
  function put(line, isRepeated = false) {
    const last = log.length - 1;
    if (isRepeated && log[last - 1] === line && log[last].startsWith("drag ")) {
      log.pop();
    } else {
      log.push(line);
    }
  }
  function listenIn(target, prefix) {
    for (const type of ["pointerdown", "pointerup", "pointercancel", "mousedown", "mouseup", "click"]) {
      target.addEventListener(type, (event) => put(`${prefix}${type} ${nameOf(event.target)}`), true);
    }
    for (const type of ["dragstart", "drag", "dragenter", "dragleave", "dragover", "drop", "dragend"]) {
      target.addEventListener(type, (event) => {
        const data = event.dataTransfer;
        const place = ["drag", "dragover", "dragend"].includes(type) ? "" : ` ${event.clientX},${event.clientY}`;
        put(`${prefix}${type} ${nameOf(event.target)}${place} ${event.buttons} ${data.effectAllowed} ${data.dropEffect}`
          + ` [${data.types}] < ${event.relatedTarget && nameOf(event.relatedTarget)}`, type === "dragover");
        if (type === "drop") for (const kind of data.types) put(`  ${kind}: ${data.getData(kind)}`);
      }, true);
    }
  }
  listenIn(window, "");
  // Until the element `name` has had a "dragover", in the window whose events have `prefix`.
  async function over(name, prefix) {
    while (!log.findLast((line) => !line.startsWith("drag "))?.startsWith(`${prefix}dragover ${name} `)) {
      await new Promise((done) => setTimeout(done, 5));
    }
  }
</script><body>BODY</body>"""

# An element that can be dragged, one that takes it and one that does not.
_BOXES = """<div id="a" class="box" draggable="true"></div>
<div id="yes" class="box" style="left: 200px"></div><div id="no" class="box" style="left: 400px"></div>
<script>
  a.ondragstart = (event) => event.dataTransfer.setData("text/plain", "of a");
  yes.ondragover = (event) => event.preventDefault();
</script>"""
_TAKER = """<div id="yes" class="box" style="left: 200px"></div>
<script>yes.ondragover = (event) => event.preventDefault();</script>"""


@dataclass(frozen=True)
class Case:
    """What the mouse drags in a page, and the events that come with it.

    Attributes:
        body: What the page's body holds.
        steps: What happens, in turn: a place in the viewport that the mouse moves to, a button that goes down ("+left")
            or comes up ("-left"), a key that is pressed ("press Escape"), or a wait until the element of a name takes
            part in the drag ("over yes", or "over frame inner" for one in the frame).
        log: The events, each with its target, and for those of a drag the place, the buttons, `effectAllowed`,
            `dropEffect`, the types and the related target.
        result: What `script` gives at the end.
        script: An expression.
    """

    body: str
    steps: Sequence[tuple[int, int] | str]
    log: Sequence[str]
    result: Any = 0
    script: str = "0"


def _start(name: str, place: str, types: str = "", under: str | None = None) -> list[str]:
    """Return the events from the press to the drag's start, which has the place of the press, while the mouse is on the
    element or already on `under`."""
    return [
        f"pointerdown {name}",
        f"mousedown {name}",
        f"dragstart {name} {place} 1 uninitialized none [{types}] < null",
        f"pointercancel {under or name}",
    ]


def _enter(name: str, place: str, related: str = "null", types: str = "text/plain", source: str = "a") -> list[str]:
    """Return the events of a drag of `source` that comes to `name` from `related`, and is there from then on."""
    left = [f"dragleave {related} {place} 1 all none [{types}] < {name}"] if related != "null" else []
    return [
        f"drag {source} 1 uninitialized none [text/plain] < null",
        f"dragenter {name} {place} 1 all copy [{types}] < {related}",
        *left,
        f"dragover {name} 1 all copy [{types}] < null",
    ]


# From the element over the body to the one that takes it.
_WAY: Sequence[tuple[int, int] | str] = (
    (50, 50),
    "+left",
    (70, 50),
    "over a",
    (150, 50),
    "over body",
    (250, 50),
    "over yes",
)
_WAY_LOG = [
    *_start("a", "50,50"),
    *_enter("a", "70,50"),
    *_enter("body", "150,50", "a"),
    *_enter("yes", "250,50", "body"),
]
_LINK = "https://example.com/x"
_LINK_TYPES = "text/uri-list,text/plain,text/html"
_LINK_TARGET_TYPES = "text/plain,text/uri-list,text/html"

CASES: Mapping[str, Case] = {
    "a drop on what takes it": Case(
        _BOXES,
        [*_WAY, "-left"],
        [
            *_WAY_LOG,
            "drop yes 250,50 0 all copy [text/plain] < null",
            "  text/plain: of a",
            "dragend a 0 uninitialized copy [text/plain] < null",
        ],
    ),
    # The drag leaves at 0,0 before it ends, and no button comes up for the page.
    "a drop on what does not take it": Case(
        _BOXES,
        [(50, 50), "+left", (70, 50), "over a", (450, 50), "over no", "-left"],
        [
            *_start("a", "50,50"),
            *_enter("a", "70,50"),
            *_enter("no", "450,50", "a"),
            "drag a 1 uninitialized none [text/plain] < null",
            "dragleave no 0,0 1 all none [text/plain] < null",
            "dragend a 0 uninitialized none [text/plain] < null",
        ],
    ),
    # The button comes up for the page then, and makes no click.
    "a drag that Escape ends": Case(
        _BOXES,
        [*_WAY, "press Escape", "-left"],
        [
            *_WAY_LOG,
            "drag a 1 uninitialized none [text/plain] < null",
            "dragleave yes 0,0 1 all none [text/plain] < null",
            "dragend a 0 uninitialized none [text/plain] < null",
            "pointerup yes",
            "mouseup yes",
        ],
    ),
    # A listener that writes data for the drag writes it nowhere once the drag is on, and nobody reads it before the
    # drop.
    "what a listener may do with the data": Case(
        _BOXES
        + """<script>
          let seen = [];
          let started;
          a.addEventListener("dragstart", (event) => started = event.dataTransfer);
          a.ondrag = (event) => event.dataTransfer.setData("text/plain", "later");
          yes.addEventListener("dragover", (event) => seen = [event.dataTransfer.getData("text/plain")]);
          yes.ondrop = (event) => seen.push(event.dataTransfer.getData("text"));
        </script>""",
        [*_WAY, "-left"],
        [
            *_WAY_LOG,
            "drop yes 250,50 0 all copy [text/plain] < null",
            "  text/plain: of a",
            "dragend a 0 uninitialized copy [text/plain] < null",
        ],
        ["", "of a", [], ""],
        '[...seen, [...started.types], started.getData("text")]',
    ),
    # What the source allows comes to the target, which has the first of a move, a copy and a link.
    "a drag that may move or be a link": Case(
        """<div id="a" class="box" draggable="true"></div>
        <script>a.ondragstart = (event) => {
          event.dataTransfer.effectAllowed = "linkMove";
          event.dataTransfer.setData("x/y", "1");
        };</script>"""
        + _TAKER,
        [(50, 50), "+left", (250, 50), "over yes", "-left"],
        [
            *_start("a", "50,50", under="yes"),
            "drag a 1 linkMove none [x/y] < null",
            "dragenter yes 250,50 1 linkMove move [x/y] < null",
            "dragover yes 1 linkMove move [x/y] < null",
            "drop yes 250,50 0 linkMove move [x/y] < null",
            "  x/y: 1",
            "dragend a 0 linkMove move [x/y] < null",
        ],
    ),
    "a target that wants what the source does not allow": Case(
        """<div id="a" class="box" draggable="true"></div>
        <script>a.ondragstart = (event) => event.dataTransfer.effectAllowed = "copy";</script>
        <div id="yes" class="box" style="left: 200px"></div><script>yes.ondragover = (event) => {
          event.preventDefault();
          event.dataTransfer.dropEffect = "move";
        };</script>""",
        [(50, 50), "+left", (250, 50), "over yes", "-left"],
        [
            *_start("a", "50,50", under="yes"),
            "drag a 1 copy none [] < null",
            "dragenter yes 250,50 1 copy copy [] < null",
            "dragover yes 1 copy copy [] < null",
            "drag a 1 copy none [] < null",
            "dragleave yes 0,0 1 copy none [] < null",
            "dragend a 0 copy none [] < null",
        ],
    ),
    "a dragstart that is canceled": Case(
        _BOXES + "<script>a.addEventListener('dragstart', (event) => event.preventDefault());</script>",
        [(50, 50), "+left", (70, 50), (80, 50), "-left"],
        [
            "pointerdown a",
            "mousedown a",
            "dragstart a 50,50 1 uninitialized none [] < null",
            "pointerup a",
            "mouseup a",
            "click a",
        ],
    ),
    "a move of less than 4 pixels": Case(
        _BOXES,
        [(50, 50), "+left", (53, 47), "-left"],
        ["pointerdown a", "mousedown a", "pointerup a", "mouseup a", "click a"],
    ),
    "a mousedown that is canceled": Case(
        _BOXES + "<script>a.onmousedown = (event) => event.preventDefault();</script>",
        [(50, 50), "+left", (90, 50), "-left"],
        ["pointerdown a", "mousedown a", "pointerup a", "mouseup a", "click a"],
    ),
    "a link": Case(
        f'<a id="a" class="box" href="{_LINK}">link</a>' + _TAKER,
        [(20, 15), "+left", (43, 18), "over a", (250, 50), "over yes", "-left"],
        [
            *_start("a", "20,15", _LINK_TYPES),
            f"drag a 1 uninitialized none [{_LINK_TYPES}] < null",
            f"dragenter a 43,18 1 all copy [{_LINK_TARGET_TYPES}] < null",
            f"dragover a 1 all copy [{_LINK_TARGET_TYPES}] < null",
            f"drag a 1 uninitialized none [{_LINK_TYPES}] < null",
            f"dragenter yes 250,50 1 all copy [{_LINK_TARGET_TYPES}] < a",
            f"dragleave a 250,50 1 all none [{_LINK_TARGET_TYPES}] < yes",
            f"dragover yes 1 all copy [{_LINK_TARGET_TYPES}] < null",
            f"drop yes 250,50 0 all copy [{_LINK_TARGET_TYPES}] < null",
            f"  text/plain: {_LINK}",
            f"  text/uri-list: {_LINK}",
            f'  text/html: <a id="a" class="box" href="{_LINK}">link</a>',
            f"dragend a 0 uninitialized copy [{_LINK_TYPES}] < null",
        ],
    ),
    # Its events are at the elements of the frame's document, and in the frame's viewport.
    "a drag into a frame": Case(
        """<div id="a" class="box" draggable="true"></div>
        <iframe id="f" class="box" style="left: 200px; border: 0"
          srcdoc="<body style='margin: 0'><div id=inner style='height: 100px'></div>"></iframe>
        <script>
          a.ondragstart = (event) => event.dataTransfer.setData("text/plain", "of a");
          f.onload = () => {
            listenIn(f.contentWindow, "frame ");
            f.contentDocument.getElementById("inner").ondragover = (event) => event.preventDefault();
          };
        </script>""",
        [(50, 50), "+left", (70, 50), "over a", (250, 50), "over frame inner", "-left"],
        [
            *_start("a", "50,50"),
            *_enter("a", "70,50"),
            "drag a 1 uninitialized none [text/plain] < null",
            "frame dragenter inner 50,50 1 all copy [text/plain] < null",
            "dragleave a 250,50 1 all none [text/plain] < f",
            "frame dragover inner 1 all copy [text/plain] < null",
            "frame drop inner 50,50 0 all copy [text/plain] < null",
            "  text/plain: of a",
            "dragend a 0 uninitialized copy [text/plain] < null",
        ],
    ),
}

# What a page of a test holds that looks at more than the events.
_REST = (
    _BOXES
    + """<script>
  const times = [];
  yes.addEventListener("dragover", (event) => {
    if (event.clientX === 250) times.push(event.timeStamp);
  });
</script>"""
)
_SELECTION = (
    '<p id="p" style="margin: 0">alpha beta</p>'
    + _TAKER
    + "<script>const got = []; yes.ondrop = (event) => got.push(event.dataTransfer.getData('text/plain'));</script>"
)
# One transparent pixel.
_IMAGE = (
    '<img id="i" class="box" alt="" src="data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7">'
    + _TAKER
    + """<script>
  const got = [];
  yes.ondrop = ({dataTransfer}) => got.push(dataTransfer.getData("text/uri-list"), dataTransfer.getData("text/html"));
</script>"""
)
_GIVEN_TEXT = (
    '<div id="a" class="box" draggable="true"></div>'
    + _TAKER
    + """<script>
  const got = [];
  let text;
  a.ondragstart = ({dataTransfer}) => dataTransfer.setData("text/plain", text);
  yes.ondrop = ({dataTransfer}) => got.push(...dataTransfer.types, dataTransfer.getData("text/uri-list"));
</script>"""
)
_PAGES: Sequence[str] = [*(case.body for case in CASES.values()), _REST, _SELECTION, _IMAGE, _GIVEN_TEXT]


class _CaseHandler(http.server.BaseHTTPRequestHandler):
    """Gives each of the pages at its number, such as /0."""

    def do_GET(self) -> None:
        data = _PAGE.replace("BODY", _PAGES[int(self.path.strip("/"))]).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def session(native_library: Any, both_apis: str) -> Iterator[mitto.Session]:
    """A Session through each API in turn, or a skipped test if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    # At a scale of 1, so that each place is a pixel of the display.
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine) as session:
        yield session


@pytest.fixture
def url() -> Iterator[str]:
    with QuietServer(("127.0.0.1", 0), _CaseHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_port}/"
        server.shutdown()


def _open_page(session: mitto.Session, url: str, body: str) -> Any:
    return session._open_page(f"{url}{_PAGES.index(body)}", timeout=_TIMEOUT)  # pyright: ignore[reportPrivateUsage]


def _do(page: Any, step: tuple[int, int] | str) -> None:
    if not isinstance(step, str):
        page.mouse.move([(*step, 0)], timeout=_TIMEOUT)
    elif step.startswith("+"):
        page.mouse.down(step[1:], timeout=_TIMEOUT)
    elif step.startswith("-"):
        page.mouse.up(step[1:], timeout=_TIMEOUT)
    elif step.startswith("press "):
        page.press(step.removeprefix("press "), hold=0, timeout=_TIMEOUT)
    elif step.startswith("over "):
        *prefix, name = step.removeprefix("over ").split()
        page.evaluate(f"over({name!r}, {''.join(f'{word} ' for word in prefix)!r}).then(() => 0)", timeout=_TIMEOUT)
    else:
        raise ValueError(step)


@pytest.mark.parametrize("name", CASES)
def test_the_events_of_a_drag_are_chromes(session: mitto.Session, url: str, name: str) -> None:
    case = CASES[name]
    with _open_page(session, url, case.body) as page:
        for step in case.steps:
            _do(page, step)
        assert page.evaluate("log", timeout=_TIMEOUT) == case.log
        assert page.evaluate(case.script, timeout=_TIMEOUT) == case.result


def test_the_events_of_a_drag_are_counted(session: mitto.Session, url: str) -> None:
    """As Event Timing has them: each but `drag`, whether or not anything listens."""
    case = CASES["a drop on what takes it"]
    with _open_page(session, url, case.body) as page:
        for step in case.steps:
            _do(page, step)
        counted = "['dragstart', 'dragenter', 'dragleave', 'drop', 'dragend']"
        assert page.evaluate(f"{counted}.map((type) => performance.eventCounts.get(type))", timeout=_TIMEOUT) == (
            page.evaluate(
                f"{counted}.map((type) => log.filter((line) => line.startsWith(`${{type}} `)).length)", timeout=_TIMEOUT
            )
        )
        assert page.evaluate("performance.eventCounts.get('dragover') >= 3", timeout=_TIMEOUT)
        assert not page.evaluate("performance.eventCounts.has('drag')", timeout=_TIMEOUT)


def test_a_drag_goes_on_at_rest(session: mitto.Session, url: str) -> None:
    """Windows says again where the mouse is, about 16 times a second."""
    with _open_page(session, url, _REST) as page:
        for step in _WAY:
            _do(page, step)
        times = page.evaluate(
            """(async () => {
              while (times.length < 8) await new Promise((done) => setTimeout(done, 20));
              return times;
            })()""",
            timeout=_TIMEOUT,
        )
        _do(page, "-left")
    # The first ones go with the frames of the display after the move.
    gaps = [later - earlier for earlier, later in itertools.pairwise(times[3:])]
    assert min(gaps) > 55


def test_a_drag_takes_the_text_of_the_selection(session: mitto.Session, url: str) -> None:
    with _open_page(session, url, _SELECTION) as page:
        page.evaluate("getSelection().setBaseAndExtent(p.firstChild, 0, p.firstChild, 5), 0", timeout=_TIMEOUT)
        for step in ((20, 15), "+left", (150, 50), "over body", (250, 50), "over yes", "-left"):
            _do(page, step)
        assert page.evaluate("got", timeout=_TIMEOUT) == ["alpha"]
        # A press on the selection that drags it leaves it as it is.
        assert page.evaluate("getSelection().toString()", timeout=_TIMEOUT) == "alpha"


def test_a_drag_takes_the_url_and_the_markup_of_an_image(session: mitto.Session, url: str) -> None:
    with _open_page(session, url, _IMAGE) as page:
        for step in ((50, 50), "+left", (250, 50), "over yes", "-left"):
            _do(page, step)
        assert page.evaluate("got", timeout=_TIMEOUT) == page.evaluate("[i.src, i.outerHTML]", timeout=_TIMEOUT)


# By the source of Chrome's OSExchangeDataProviderWin, which looks for a URL in the text that Windows gives it.
@pytest.mark.parametrize(
    ("text", "dropped"),
    [
        ("https://example.com/a b", ["text/plain", "text/uri-list", "https://example.com/a%20b"]),
        (" HTTP://EXAMPLE.com", ["text/plain", "text/uri-list", "http://example.com/"]),
        ("mailto:a@example.com", ["text/plain", ""]),
        ("example.com", ["text/plain", ""]),
    ],
)
def test_a_dragged_text_that_is_a_url_is_dropped_as_one_too(
    session: mitto.Session, url: str, text: str, dropped: list[str]
) -> None:
    with _open_page(session, url, _GIVEN_TEXT) as page:
        page.evaluate(f"text = {text!r}, 0", timeout=_TIMEOUT)
        for step in ((50, 50), "+left", (250, 50), "over yes", "-left"):
            _do(page, step)
        assert page.evaluate("got", timeout=_TIMEOUT) == dropped


# By the source of Blink's WebFrameWidgetImpl, which passes over the page's input from the moment that a drag starts,
# and of Windows' loop, which starts later and sees no key that has gone to the page.
def test_a_key_behind_the_move_that_starts_a_drag_does_nothing(session: mitto.Session, url: str) -> None:
    case = CASES["a drop on what takes it"]
    escape = [key_samples("Escape", down=down, after=None) for down in (True, False)]
    with _open_page(session, url, case.body) as page:
        page.evaluate("onkeydown = onkeyup = ({key}) => put(key); 0", timeout=_TIMEOUT)
        for step in ((50, 50), "+left"):
            _do(page, step)
        # In one message, for the move to wait for its frame still as the key comes.
        page._play(b"".join([move_samples([(70, 50, 0)], 1), *escape]), _TIMEOUT)
        for step in case.steps[case.steps.index("over a") :]:
            _do(page, step)
        assert page.evaluate("log", timeout=_TIMEOUT) == case.log
