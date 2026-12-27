"""The mouse of a Page from Python, through both APIs: the events of its moves as Chrome 157 gives them, when they come,
what :hover matches, and how a call ends.

What Chrome on Windows gave is in the Baseline of input that only moves, tests/baselines/157/input/move_path.json, which is
replayed here. CASES has what else the mouse may move over, and HOVER_CASES what it hovers there. docs/runtime.md, "Input",
says what a Page does.
"""

import concurrent.futures
import dataclasses
import http.server
import json
import threading
import time
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from mitto._errors import PageError, PageInputError
from mitto._input import button_samples, key_samples, move_samples
from tests.local_server import QuietServer
from tests.page_tasks import start_task
from tools.capture.input_form import input_normal_form
from tools.parity import BASELINES_DIRECTORY
from tools.parity import input as input_check
from tools.parity.input import load_input_baselines, record_input

_TIMEOUT = 30

# Every document logs its own events, those of a frame's in the log of the page around it. The listeners are on the
# document and in the capture phase, so each enter and leave comes there too.
_LISTENER = """<script>
  const inFrame = parent !== window;
  const log = {};
  const answers = [];
  function put(name, entry) { (log[name] ??= []).push(entry); }
  function nameOf(node) { return node === null ? "null" : node === document ? "document" : node.id || node.localName; }
  for (const type of ["over", "enter", "out", "leave", "move"]) {
    for (const device of ["pointer", "mouse"]) {
      document.addEventListener(device + type, (event) => {
        let entry = `${event.type} ${nameOf(event.target)}${event.pseudoTarget?.type ?? ""}`;
        entry += type === "move" ? ` ${event.clientX},${event.clientY}` : ` < ${nameOf(event.relatedTarget)}`;
        if (inFrame) parent.postMessage(entry, "*"); else put("page", entry);
      }, true);
    }
  }
  addEventListener("message", ({data, source}) => {
    if (inFrame) source.postMessage("", "*"); else if (data) put("frame", data); else answers.shift()();
  });
  // What :hover matches, in the order of the tree, with that of a shadow tree behind its host and that of a frame, whose
  // names get a prefix, behind its element.
  function hovered(root = document) {
    return [...root.querySelectorAll(":hover")].flatMap((element) => [
      nameOf(element),
      ...(element.shadowRoot ? hovered(element.shadowRoot) : []),
      ...(element.localName === "iframe" ? hovered(element.contentDocument).map((name) => `frame-${name}`) : []),
    ]);
  }
  // Takes the logs, once every frame has sent what it logged before.
  function taken() {
    return Promise.all([...document.querySelectorAll("iframe")].map((frame) => new Promise((resolve) => {
      answers.push(resolve);
      frame.contentWindow.postMessage("", "*");
    }))).then(() => {
      const all = structuredClone(log);
      for (const name in log) delete log[name];
      return all;
    });
  }
</script>"""
_STYLE = """<style>
  body { margin: 0; height: 600px; }
  div, button, iframe { position: absolute; margin: 0; padding: 0; border: 0; width: 100px; height: 100px; }
</style>"""
_FRAMES = {
    "frame": '<div id="inside"></div>',
    "asking": """<script>
      addEventListener("mousemove", ({clientX}) => {
        const isPending = navigator.scheduling.isInputPending({includeContinuous: true});
        parent.postMessage(`${clientX} asks: ${isPending}`, "*");
      });
    </script>""",
    "removing": """<iframe style="left: 60px"></iframe><script>
      addEventListener("mousemove", ({clientX}) => {
        const isPending = () => navigator.scheduling.isInputPending({includeContinuous: true});
        const before = isPending();
        document.querySelector("iframe")?.remove();
        parent.postMessage(`${clientX} asks: ${before}, then ${isPending()}`, "*");
      });
    </script>""",
}
# Lets the page have a frame with what has changed, which tells what has come under a mouse that rests. Chrome does so by
# itself, while a Page's frame lays nothing out that no script has asked for.
_SETTLED = """new Promise((resolve) => {
  document.body.offsetWidth;
  requestAnimationFrame(() => requestAnimationFrame(() => resolve(0)));
})"""
# Logs what comes for each move without waiting for a frame, in the page and in its frames, which are of its site.
_LISTEN_TO_RAW_UPDATES = """
  for (const shown of [document, ...[...document.querySelectorAll("iframe")].map((frame) => frame.contentDocument)]) {
    shown.addEventListener("pointerrawupdate", (event) => {
      put(shown === document ? "page" : "frame", [
        event.type, nameOf(event.target), `${event.clientX},${event.clientY}`, event.view === window,
        event.cancelable, event.composed, event.getCoalescedEvents().length, event.getPredictedEvents().length,
      ].join(" "));
    }, true);
  }"""


def _boundaries(events: str) -> list[str]:
    """What the pointer and then the mouse give for events such as "out a < b, over b < a"."""
    return [f"{device}{event}" for device in ("pointer", "mouse") for event in events.split(", ")]


def _moves(place: str) -> list[str]:
    return [f"pointermove {place}", f"mousemove {place}"]


@dataclass(frozen=True, slots=True)
class Case:
    """What the mouse moves over.

    Attributes:
        body: What the page's body holds, with OTHER for a server of another site.
        steps: Each place that the mouse goes to, or a script. The page has had the events of one, and a frame, before
            the next.
        logs: What each document logs, "page" for the page's own and "frame" for that of the frame in it.
    """

    body: str
    steps: Sequence[tuple[int, int] | str]
    logs: Mapping[str, Sequence[str]]


_FINISH = "document.getAnimations().forEach((animation) => animation.finish())"
_PARENTS = '<div id="grandparent"><div id="parent"><div id="child"></div></div></div>'

# As Chrome for Testing 157.0.8103.79 gave them on macOS, headless, from chrome.gpuBenchmarking.pointerActionSequence() with
# --enable-gpu-benchmarking: its synthetic mouse goes the way of a real one through the browser process, where
# Input.dispatchMouseEvent goes around what tells the frames of other sites. No case may read what the switch adds to a page.
CASES = {
    "an element in another": Case(
        '<div id="outer" style="left: 100px; top: 100px; width: 200px; height: 200px">'
        '<div id="inner" style="left: 50px; top: 50px"></div></div>',
        [(200, 200), (110, 120), (50, 60)],
        {
            "page": [
                *_boundaries(
                    "over inner < null, enter document < null, enter html < null, enter body < null, "
                    "enter outer < null, enter inner < null"
                ),
                *_moves("inner 200,200"),
                *_boundaries("out inner < outer, leave inner < outer, over outer < inner"),
                *_moves("outer 110,120"),
                *_boundaries("out outer < body, leave outer < body, over body < outer"),
                *_moves("body 50,60"),
            ]
        },
    ),
    "an element that a script removes": Case(
        _PARENTS,
        [(50, 50), "document.querySelector('#child').remove()", (51, 50), (200, 50)],
        {
            "page": [
                *_boundaries(
                    "over child < null, enter document < null, enter html < null, enter body < null, "
                    "enter grandparent < null, enter parent < null, enter child < null"
                ),
                *_moves("child 50,50"),
                *_boundaries("over parent < parent"),
                *_moves("parent 51,50"),
                *_boundaries("out parent < body, leave parent < body, leave grandparent < body, over body < parent"),
                *_moves("body 200,50"),
            ]
        },
    ),
    "an element that goes at mouseover": Case(
        _PARENTS,
        [
            (200, 50),
            "addEventListener('mouseover', () => document.querySelector('#child').remove(), {once: true})",
            (50, 50),
        ],
        {
            "page": [
                *_boundaries("over body < null, enter document < null, enter html < null, enter body < null"),
                *_moves("body 200,50"),
                *_boundaries(
                    "out body < child, over child < body, enter grandparent < body, enter parent < body, "
                    "enter child < body"
                )[:-1],
                "mousemove parent 50,50",
                *_boundaries("over parent < parent"),
            ]
        },
    ),
    "a pseudo-element": Case(
        "<style>#host::before { content: ''; position: absolute; left: 0; top: 0; width: 50px; height: 50px }</style>"
        '<div id="host"></div>',
        [(80, 80), (20, 20), (80, 80)],
        {
            "page": [
                *_boundaries(
                    "over host < null, enter document < null, enter html < null, enter body < null, enter host < null"
                ),
                *_moves("host 80,80"),
                *_boundaries("out host < host, over host < host, enter host < host"),
                *_moves("host::before 20,20"),
                *_boundaries("out host < host, leave host < host, over host < host"),
                *_moves("host 80,80"),
            ]
        },
    ),
    "a shadow tree": Case(
        '<div id="host"><template shadowrootmode="open"><style>i { position: absolute; width: 50px; height: 100px }'
        '</style><i></i><i style="left: 50px"></i></template></div>',
        [(20, 20), (80, 20), (200, 20)],
        {
            "page": [
                *_boundaries(
                    "over host < null, enter document < null, enter html < null, enter body < null, enter host < null"
                ),
                *_moves("host 20,20"),
                *_moves("host 80,20"),
                *_boundaries("out host < body, leave host < body, over body < host"),
                *_moves("body 200,20"),
            ]
        },
    ),
    "an element that a script removes from a shadow tree": Case(
        '<div id="host"><template shadowrootmode="open"><style>i { position: absolute; width: 50px; height: 100px }'
        "</style><i></i></template></div>",
        [(20, 20), "document.querySelector('#host').shadowRoot.querySelector('i').remove()", (200, 20)],
        {
            "page": [
                *_boundaries(
                    "over host < null, enter document < null, enter html < null, enter body < null, enter host < null"
                ),
                *_moves("host 20,20"),
                *_boundaries("over host < host"),
                *_boundaries("out host < body, leave host < body, over body < host"),
                *_moves("body 200,20"),
            ]
        },
    ),
    "what takes no events": Case(
        '<div id="under"></div><div style="pointer-events: none"></div><button id="off" disabled style="left: 100px">',
        [(50, 50), (150, 50), (250, 50)],
        {
            "page": [
                *_boundaries(
                    "over under < null, enter document < null, enter html < null, enter body < null, enter under < null"
                ),
                *_moves("under 50,50"),
                *_boundaries("out under < off, leave under < off, over off < under, enter off < under"),
                *_moves("off 150,50"),
                *_boundaries("out off < body, leave off < body, over body < off"),
                *_moves("body 250,50"),
            ]
        },
    ),
    "shapes and a text in an svg": Case(
        '<svg id="svg" width="300" height="100"><g id="group"><rect id="first" width="50" height="50" />'
        '<rect id="second" x="100" width="50" height="50" /></g><text id="text" x="200" y="45" font-size="40">MM</text></svg>',
        [(25, 25), (75, 25), (125, 25), (215, 30)],
        {
            "page": [
                *_boundaries(
                    "over first < null, enter document < null, enter html < null, enter body < null, enter svg < null, "
                    "enter group < null, enter first < null"
                ),
                *_moves("first 25,25"),
                *_boundaries("out first < svg, leave first < svg, leave group < svg, over svg < first"),
                *_moves("svg 75,25"),
                *_boundaries("out svg < second, over second < svg, enter group < svg, enter second < svg"),
                *_moves("second 125,25"),
                *_boundaries(
                    "out second < text, leave second < text, leave group < text, over text < second, enter text < second"
                ),
                *_moves("text 215,30"),
            ]
        },
    ),
    "a frame of the page's site": Case(
        '<div id="before"></div><iframe src="/frame" style="left: 100px; top: 50px"></iframe>',
        [(50, 60), (150, 60), (50, 70)],
        {
            "page": [
                *_boundaries(
                    "over before < null, enter document < null, enter html < null, enter body < null, "
                    "enter before < null"
                ),
                *_moves("before 50,60"),
                *_boundaries("out before < iframe, leave before < iframe, over iframe < before, enter iframe < before"),
                *_boundaries("out iframe < before, leave iframe < before, over before < iframe, enter before < iframe"),
                *_moves("before 50,70"),
            ],
            "frame": [
                *_boundaries(
                    "over inside < null, enter document < null, enter html < null, enter body < null, "
                    "enter inside < null"
                ),
                *_moves("inside 50,10"),
                *_boundaries(
                    "out inside < null, leave inside < null, leave body < null, leave html < null, leave document < null"
                ),
            ],
        },
    ),
    "a frame of another site": Case(
        '<div id="before"></div><iframe src="OTHER/frame" style="left: 100px; top: 50px"></iframe>',
        [(50, 60), (150, 60), (50, 70)],
        {
            "page": [
                *_boundaries(
                    "over before < null, enter document < null, enter html < null, enter body < null, "
                    "enter before < null"
                ),
                *_moves("before 50,60"),
                *_boundaries("out before < iframe, leave before < iframe, over iframe < before, enter iframe < before"),
                # The browser process tells the page of the move that goes into the frame, and of none in it.
                *_moves("iframe 150,60"),
                *_boundaries("out iframe < before, leave iframe < before, over before < iframe, enter before < iframe"),
                *_moves("before 50,70"),
            ],
            "frame": [
                *_boundaries(
                    "over inside < null, enter document < null, enter html < null, enter body < null, "
                    "enter inside < null"
                ),
                *_moves("inside 50,10"),
                *_boundaries(
                    "out inside < null, leave inside < null, leave body < null, leave html < null, leave document < null"
                ),
            ],
        },
    ),
    "an element that comes under a mouse that rests": Case(
        '<div id="under"></div>',
        [(50, 50), "document.body.insertAdjacentHTML('beforeend', '<div id=new></div>')"],
        {
            "page": [
                *_boundaries(
                    "over under < null, enter document < null, enter html < null, enter body < null, enter under < null"
                ),
                *_moves("under 50,50"),
                *_boundaries("out under < new, leave under < new, over new < under, enter new < under"),
            ]
        },
    ),
    "a page that scrolls under a mouse that rests": Case(
        '<div id="first"></div><div id="second" style="top: 200px"></div><div style="left: 500px; height: 3000px"></div>',
        [(50, 50), "scrollTo(0, 200)"],
        {
            "page": [
                *_boundaries(
                    "over first < null, enter document < null, enter html < null, enter body < null, enter first < null"
                ),
                *_moves("first 50,50"),
                *_boundaries("out first < second, leave first < second, over second < first, enter second < first"),
            ]
        },
    ),
    "an element of a frame that goes under a mouse that rests": Case(
        '<iframe src="/frame"></iframe>',
        [
            (50, 60),
            "const shown = document.querySelector('iframe').contentDocument; "
            "shown.querySelector('#inside').remove(); shown.body.offsetWidth",
        ],
        {
            "page": _boundaries(
                "over iframe < null, enter document < null, enter html < null, enter body < null, enter iframe < null"
            ),
            "frame": [
                *_boundaries(
                    "over inside < null, enter document < null, enter html < null, enter body < null, "
                    "enter inside < null"
                ),
                *_moves("inside 50,60"),
                *_boundaries("over body < body"),
            ],
        },
    ),
    "raw updates": Case(
        '<div id="before"></div><iframe src="/frame" style="left: 100px; top: 50px"></iframe>',
        [(50, 60), _LISTEN_TO_RAW_UPDATES, (60, 60), (150, 60)],
        {
            "page": [
                *_boundaries(
                    "over before < null, enter document < null, enter html < null, enter body < null, "
                    "enter before < null"
                ),
                *_moves("before 50,60"),
                "pointerrawupdate before 60,60 true false true 1 0",
                *_moves("before 60,60"),
                *_boundaries("out before < iframe, leave before < iframe, over iframe < before, enter iframe < before"),
            ],
            "frame": [
                # Its place is that in the page, whose window it names.
                "pointerrawupdate inside 150,60 true false true 1 0",
                *_boundaries(
                    "over inside < null, enter document < null, enter html < null, enter body < null, "
                    "enter inside < null"
                ),
                *_moves("inside 50,10"),
            ],
        },
    ),
}


@dataclass(frozen=True, slots=True)
class HoverCase:
    """What the mouse hovers.

    Attributes:
        body: What the page's body holds.
        steps: Each place that the mouse goes to, or a script, with the names that hovered() gives once the page has had
            a frame.
    """

    body: str
    steps: Sequence[tuple[tuple[int, int] | str, str]]


# Recorded with CASES.
HOVER_CASES = {
    "an element in another": HoverCase(
        '<div id="outer" style="left: 100px; top: 100px; width: 200px; height: 200px">'
        '<div id="inner" style="left: 50px; top: 50px"></div></div>',
        [((200, 200), "html body outer inner"), ((110, 120), "html body outer"), ((50, 60), "html body")],
    ),
    "a label and what it labels": HoverCase(
        "<style>label { position: absolute; width: 200px; height: 100px }</style>"
        '<label id="label" for="far"></label><label id="around" style="top: 200px"><button id="near"></button></label>'
        '<button id="far" style="left: 300px"></button>',
        [
            ((50, 50), "html body label far"),
            ((350, 50), "html body far"),
            ((50, 50), "html body label far"),
            ((50, 250), "html body around near"),
            ((150, 250), "html body around near"),
            ((50, 400), "html body"),
        ],
    ),
    # The slot and what is around it keep the hover of what no slot takes any more, as Blink forgets where that was.
    "an element in a slot": HoverCase(
        '<div id="host"><template shadowrootmode="open"><section id="section"><slot id="slot"></slot></section>'
        '</template><div id="child" style="width: 50px"></div></div>',
        [
            ((80, 20), "html body host"),
            ((20, 20), "html body host section slot child"),
            ("document.querySelector('#child').slot = 'none'", "html body host section slot"),
        ],
    ),
    "a pseudo-element": HoverCase(
        "<style>#host::before { content: ''; position: absolute; left: 100px; top: 0; width: 50px; height: 50px }"
        '</style><div id="host"></div>',
        [((120, 20), "html body host"), ((120, 80), "html body")],
    ),
    "a frame": HoverCase(
        '<div id="before"></div><iframe src="/frame" style="left: 100px; top: 50px"></iframe>',
        [
            ((50, 60), "html body before"),
            ((150, 60), "html body iframe frame-html frame-body frame-inside"),
            ((50, 60), "html body before"),
        ],
    ),
    "an element that a script removes": HoverCase(
        _PARENTS,
        [
            ((50, 50), "html body grandparent parent child"),
            ("document.querySelector('#child').remove()", "html body grandparent parent"),
            ("document.querySelector('#grandparent').remove()", "html body"),
        ],
    ),
    "an element that loses its box": HoverCase(
        _PARENTS,
        [
            ((50, 50), "html body grandparent parent child"),
            ("document.querySelector('#child').style.display = 'none'", "html body grandparent parent"),
            ("document.querySelector('#parent').style.display = 'contents'", "html body grandparent"),
        ],
    ),
    # Those around its old place keep the hover, as the same element is under the mouse.
    "an element that moveBefore() moves": HoverCase(
        _PARENTS,
        [
            ((50, 50), "html body grandparent parent child"),
            ("document.body.moveBefore(document.querySelector('#child'), null)", "html body grandparent parent child"),
        ],
    ),
    "a popover": HoverCase(
        '<div id="under"></div><div id="popover" popover style="inset: auto; left: 0; top: 0">'
        '<div id="inside"></div></div>',
        [
            ((50, 50), "html body under"),
            ("document.querySelector('#popover').showPopover()", "popover inside"),
            ("document.querySelector('#popover').hidePopover()", "html body under"),
        ],
    ),
    "a modal dialog": HoverCase(
        '<div id="under"></div><dialog id="dialog" style="width: 50px; height: 50px; margin: 0; padding: 0; border: 0">'
        "</dialog>",
        [
            ((80, 80), "html body under"),
            # Its backdrop, which is in the top layer too.
            ("document.querySelector('#dialog').showModal()", ""),
            ((20, 20), "dialog"),
            ("document.querySelector('#dialog').close()", "html body under"),
        ],
    ),
    # The rest is read from Blink's Element::SetIsInTopLayer() and ApplyInertness(), not recorded: what closes is in the
    # top layer until its `overlay` says otherwise. The first two are always shown, as one that only a transition of
    # `display` still shows is inert, like the last.
    "a popover that a transition keeps in the top layer": HoverCase(
        '<div id="under"></div><div id="popover" popover style="display: block; inset: auto; left: 0; top: 0; '
        'transition: overlay 100s allow-discrete"><div id="inside"></div></div>',
        [
            ((50, 50), "html body popover inside"),
            ("document.querySelector('#popover').showPopover()", "popover inside"),
            # The way back from a transition that has only begun is short.
            (_FINISH, "popover inside"),
            ("document.querySelector('#popover').hidePopover()", "popover inside"),
            (_FINISH, "html body popover inside"),
        ],
    ),
    "a modal dialog that a transition keeps in the top layer": HoverCase(
        '<div id="under"></div><dialog id="dialog" style="display: block; width: 50px; height: 50px; margin: 0; '
        'padding: 0; border: 0; transition: overlay 100s allow-discrete"></dialog>',
        [
            ("document.querySelector('#dialog').showModal()", ""),
            (_FINISH, ""),
            ((20, 20), "dialog"),
            ("document.querySelector('#dialog').close()", "dialog"),
            (_FINISH, "html body dialog"),
        ],
    ),
    "a popover on its way out": HoverCase(
        '<div id="under"></div><div id="popover" popover style="inset: auto; left: 0; top: 0; '
        'transition: overlay 100s allow-discrete, display 100s allow-discrete"><div id="inside"></div></div>',
        [
            ((50, 50), "html body under"),
            ("document.querySelector('#popover').showPopover()", "popover inside"),
            ("document.querySelector('#popover').hidePopover()", "html body under"),
        ],
    ),
}


class CaseHandler(http.server.BaseHTTPRequestHandler):
    """Gives the page of each case at its number, such as /0, those of HOVER_CASES behind those of CASES, a page with
    nothing in it at /, what the frames show at /frame, at /asking a frame that says at each move whether another waits,
    at /removing one that also removes its own frame, at /silent a page that listens to nothing, at /blocked one that
    waits for a style sheet, /never, which doesn't come, and at /unfinished one whose body doesn't."""

    def do_GET(self) -> None:
        name = self.path.strip("/")
        if name == "never":
            # The client hangs up once the window has closed.
            self.rfile.read(1)
            return
        if name == "unfinished":
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            self.wfile.write(b"<!DOCTYPE html><title>t</title>")
            self.rfile.read(1)
            return
        bodies = [case.body for case in (*CASES.values(), *HOVER_CASES.values())]
        body = bodies[int(name)] if name.isdecimal() else _FRAMES.get(name, "")
        other = f"http://localhost:{cast(http.server.HTTPServer, self.server).server_port}"
        head = _STYLE + ("" if name == "silent" else _LISTENER)
        head += "<link rel=stylesheet href=/never>" if name == "blocked" else ""
        page = f"<!DOCTYPE html><title>t</title>{head}<body>{body.replace('OTHER', other)}</body>"
        data = page.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page_program(native_library: Any, both_apis: str) -> None:
    """Run a test through each API in turn, or skip it if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def url() -> Iterator[str]:
    with QuietServer(("127.0.0.1", 0), CaseHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_port}/"
        server.shutdown()


@pytest.fixture
def session(page_program: None) -> Iterator[mitto.Session]:
    # At a scale of 1, so that each place is a pixel of the display.
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine, _allow_popups=True) as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Any:
    return session._open_page(url, timeout=_TIMEOUT)  # pyright: ignore[reportPrivateUsage]


@pytest.fixture
def page(session: mitto.Session, url: str) -> Iterator[Any]:
    with _open_page(session, url) as page:
        yield page


def _move(window: Any, x: float, y: float) -> None:
    window.mouse.move([(x, y, 0)], timeout=_TIMEOUT)


def _do(window: Any, step: tuple[int, int] | str) -> None:
    if isinstance(step, str):
        window.evaluate(f"{{ {step} }} 0", timeout=_TIMEOUT)
    else:
        _move(window, *step)
    window.evaluate(_SETTLED, timeout=_TIMEOUT)


def _hold_until_input(page: Any, longest: int, *, then: int = 0) -> None:
    """Have a script hold the page's main thread until it knows of an input, which `known` then says, but `longest`
    milliseconds at most, and `then` milliseconds more."""
    start_task(
        page,
        f"""
          const pending = () => navigator.scheduling.isInputPending({{includeContinuous: true}});
          let end = performance.now() + {longest};
          while (performance.now() < end && !pending()) {{}}
          window.known = performance.now() < end;
          end = performance.now() + {then};
          while (performance.now() < end) {{}}
        """,
    )


def _taken(window: Any) -> dict[str, list[str]]:
    return window.evaluate("taken()", timeout=_TIMEOUT)


def _hovered(window: Any) -> list[str]:
    return window.evaluate("hovered()", timeout=_TIMEOUT)


@pytest.mark.parametrize("name", CASES)
def test_the_events_of_a_place_are_chromes(session: mitto.Session, url: str, name: str) -> None:
    case = CASES[name]
    with _open_page(session, f"{url}{list(CASES).index(name)}") as page:
        for step in case.steps:
            _do(page, step)
        assert _taken(page) == case.logs


@pytest.mark.parametrize("name", HOVER_CASES)
def test_hover_is_where_chrome_has_it(session: mitto.Session, url: str, name: str) -> None:
    with _open_page(session, f"{url}{len(CASES) + list(HOVER_CASES).index(name)}") as page:
        for step, hovered in HOVER_CASES[name].steps:
            _do(page, step)
            assert _hovered(page) == hovered.split(), step


# What a window hears by listeners in the capture phase for the enter and leave events of WINDOW_LISTENER_PLACES, by what
# else listens for them. Chrome gives such an event only where the target has a listener or a node around it one in the
# capture phase, and doesn't ask the window. As Chrome for Testing 157.0.8103.79 gave them on macOS, headless, from
# Input.dispatchMouseEvent, twice.
WINDOW_LISTENER_CASES: dict[str, tuple[str, list[str]]] = {
    "alone": ("0", []),
    "with the document": (
        "document.addEventListener(type, () => {}, true)",
        [
            *(f"pointerenter {name}" for name in ("document", "html", "body", "outer", "inner")),
            *(f"mouseenter {name}" for name in ("document", "html", "body", "outer", "inner")),
            *("pointerleave inner", "mouseleave inner", "pointerleave outer", "mouseleave outer"),
        ],
    ),
    "with the target": (
        "inner.addEventListener(type, () => {})",
        ["pointerenter inner", "mouseenter inner", "pointerleave inner", "mouseleave inner"],
    ),
}
WINDOW_LISTENER_PLACES = [(50, 50), (150, 150), (400, 300)]


def window_listener_script(other: str) -> str:
    """Has the window of /silent listen, and run `other` for each type."""
    return f"""{{
      document.body.innerHTML = '<div id="outer" style="width: 200px; height: 200px"><div id="inner"></div></div>';
      window.heard = [];
      for (const type of ["pointerenter", "pointerleave", "mouseenter", "mouseleave"]) {{
        addEventListener(type, ({{target}}) => {{
          heard.push(`${{type}} ${{target === document ? "document" : target.id || target.localName}}`);
        }}, true);
        {other};
      }}
    }} 0"""


@pytest.mark.parametrize("name", WINDOW_LISTENER_CASES)
def test_a_listener_of_the_window_alone_hears_no_enter_or_leave(session: mitto.Session, url: str, name: str) -> None:
    other, heard = WINDOW_LISTENER_CASES[name]
    with _open_page(session, f"{url}silent") as page:
        page.evaluate(window_listener_script(other), timeout=_TIMEOUT)
        for x, y in WINDOW_LISTENER_PLACES:
            _move(page, x, y)
        assert page.evaluate("heard", timeout=_TIMEOUT) == heard


def test_the_events_of_a_path_are_chromes(page_program: None, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(input_check, "Session", mitto.Session)
    [baseline] = [
        item
        for item in load_input_baselines(BASELINES_DIRECTORY)
        if item.release == "157" and item.baseline.case == "move_path"
    ]

    record = record_input(baseline).record

    assert record is not None
    assert input_normal_form(record)["events"] == baseline.baseline.form["events"]
    # Every report of the mouse is in the event of the frame that it came before.
    reports = [
        [point[0], point[1], point[6]]
        for event in cast(list[dict[str, Any]], record["events"])
        if event["type"] == "pointermove" and event["listener"] == "window"
        for point in event["coalesced"]
    ]
    assert reports == baseline.baseline.form["samples"]


def test_a_pseudo_element_that_a_move_is_on_is_its_elements_object(page: Any) -> None:
    page.evaluate(
        """{
          document.body.innerHTML = "<style>#host::before { content: ''; position: absolute; inset: 0 }</style>" +
            "<div id=host></div>";
          document.querySelector("#host").addEventListener("mousemove", (event) => {
            window.last = event;
            window.same = event.pseudoTarget === event.target.pseudo("::before");
          });
        } 0""",
        timeout=_TIMEOUT,
    )
    _move(page, 20, 20)
    # Nothing has it once the dispatch is over.
    assert page.evaluate("[same, last.pseudoTarget]", timeout=_TIMEOUT) == [True, None]


_HIDE_BEFORE = (
    "host.animate({display: ['none', 'none']}, {duration: 100_000, pseudoElement: '::before'}); host.offsetTop"
)
# What takes the box of a pseudo-element of #host away, and where the mouse is then.
_LOST_PSEUDO_ELEMENTS = {
    "its style": ("host.className = 'none'; host.offsetTop", "host"),
    "an animation": (_HIDE_BEFORE, "host"),
    "its element's style": ("host.style.display = 'none'; host.offsetTop", "body"),
    "its element's removal": ("host.remove()", "body"),
    "an animation and its element's removal": (f"{_HIDE_BEFORE}; host.remove()", "body"),
}


@pytest.mark.parametrize("name", _LOST_PSEUDO_ELEMENTS)
def test_a_pseudo_element_goes_from_under_the_mouse(page: Any, name: str) -> None:
    change, target = _LOST_PSEUDO_ELEMENTS[name]
    page.evaluate(
        """{
          document.body.innerHTML = `<style>
              #host::before { content: ''; position: absolute; inset: 0 }
              #host.none::before { content: none }
            </style><div id=host></div>`;
          window.host = document.querySelector("#host");
        } 0""",
        timeout=_TIMEOUT,
    )
    _move(page, 20, 20)
    assert _taken(page)["page"][-2:] == _moves("host::before 20,20")
    page.evaluate(f"{{ {change} }} 0", timeout=_TIMEOUT)
    _move(page, 21, 20)
    assert _taken(page)["page"][-2:] == _moves(f"{target} 21,20")


@pytest.mark.parametrize("event", ["pointerover", "pointermove", "mouseover"])
def test_a_listener_removes_the_pseudo_element_under_the_mouse(page: Any, event: str) -> None:
    page.evaluate(
        f"""{{
          document.body.innerHTML = `<style>
              #host::before {{ content: ''; position: absolute; inset: 0 }}
              #host.none::before {{ content: none }}
            </style><div id=host></div>`;
          const host = document.querySelector("#host");
          host.addEventListener("{event}", () => {{ host.className = "none"; host.offsetTop; }}, {{once: true}});
        }} 0""",
        timeout=_TIMEOUT,
    )
    _move(page, 20, 20)
    assert page.evaluate("document.querySelector('#host').className", timeout=_TIMEOUT) == "none"
    _move(page, 21, 20)
    assert _taken(page)["page"][-2:] == _moves("host 21,20")


def test_a_pseudo_element_with_an_animation_hides_and_comes_back_under_the_mouse(page: Any) -> None:
    page.evaluate(
        """{
          document.body.innerHTML = `<style>
              #host::before { content: ''; position: absolute; inset: 0 }
            </style><div id=host></div>`;
          window.host = document.querySelector("#host");
          host.animate({opacity: [0.5, 1]}, {duration: 100_000, pseudoElement: "::before"});
        } 0""",
        timeout=_TIMEOUT,
    )
    for x, visibility, pseudo_element in ((20, "visible", "::before"), (21, "hidden", ""), (22, "visible", "::before")):
        page.evaluate(f"host.style.contentVisibility = '{visibility}'; host.offsetTop", timeout=_TIMEOUT)
        _move(page, x, 20)
        assert _taken(page)["page"][-2:] == _moves(f"host{pseudo_element} {x},20")


def test_the_mouse_leaves_at_a_place_outside_the_viewport(page: Any) -> None:
    _move(page, 20, 30)
    _taken(page)
    _move(page, -1, 30)
    leaves = "out body < null, leave body < null, leave html < null, leave document < null"
    assert _taken(page) == {"page": _boundaries(leaves)}
    assert _hovered(page) == []
    # It is out, so it leaves no more, and no frame finds anything under it.
    page.evaluate(_SETTLED, timeout=_TIMEOUT)
    _move(page, -5, 40)
    assert _taken(page) == {}
    enters = "over body < null, enter document < null, enter html < null, enter body < null"
    _move(page, 0, 0)
    assert _taken(page) == {"page": [*_boundaries(enters), *_moves("body 0,0")]}


def test_styles_go_by_the_hover(page: Any) -> None:
    page.evaluate(
        """{
          document.body.innerHTML = `<style>
              #one:hover { width: 200px }
              #one:hover p { order: 1 }
              #one:hover + #two { order: 2 }
              body:has(#one:hover) { order: 3 }
            </style><div id=one><p></p></div><div id=two style="top: 200px"></div>`;
          window.styles = () => [getComputedStyle(one).width,
            ...["p", "#two", "body"].map((selector) => getComputedStyle(document.querySelector(selector)).order)];
        } 0""",
        timeout=_TIMEOUT,
    )
    without = ["100px", "0", "0", "0"]
    assert page.evaluate("styles()", timeout=_TIMEOUT) == without
    _move(page, 50, 50)
    assert page.evaluate("styles()", timeout=_TIMEOUT) == ["200px", "1", "2", "3"]
    # It is as wide as the hover makes it.
    _move(page, 150, 50)
    assert page.evaluate("styles()", timeout=_TIMEOUT) == ["200px", "1", "2", "3"]
    _move(page, 250, 50)
    assert page.evaluate("styles()", timeout=_TIMEOUT) == without
    _move(page, 150, 50)
    assert page.evaluate("styles()", timeout=_TIMEOUT) == without


# By the source of Blink's HitTestResult and of its Document, which has a hover for an area although it has no box.
def test_an_area_of_an_image_map_is_under_the_mouse_in_place_of_the_image(page: Any) -> None:
    page.evaluate(
        """document.body.innerHTML = `<img id=image usemap="#map"
            style="position: absolute; left: 0; top: 0; width: 100px; height: 100px">
          <map id=map name=map><area id=area coords="20,20,60,60"></map>`; 0""",
        timeout=_TIMEOUT,
    )
    _move(page, 80, 80)
    assert _hovered(page) == ["html", "body", "image"]
    _taken(page)
    _move(page, 40, 40)
    assert _hovered(page) == ["html", "body", "map", "area"]
    into = "out image < area, leave image < area, over area < image, enter map < image, enter area < image"
    assert _taken(page) == {"page": [*_boundaries(into), *_moves("area 40,40")]}
    _move(page, 80, 80)
    assert _hovered(page) == ["html", "body", "image"]


def test_an_element_that_goes_loses_the_hover_at_once(page: Any) -> None:
    page.evaluate(f"document.body.innerHTML = {json.dumps(_PARENTS)}; 0", timeout=_TIMEOUT)
    _move(page, 50, 50)
    around = ["html", "body", "grandparent", "parent"]
    result = page.evaluate(
        """{
          const child = document.querySelector("#child");
          child.remove();
          const removed = child.matches(":hover");
          document.querySelector("#parent").append(child);
          [removed, child.matches(":hover"), hovered()];
        }""",
        timeout=_TIMEOUT,
    )
    assert result == [False, False, around]
    # A task finds it again under the mouse, which rests, without a frame.
    page.evaluate(
        """new Promise((resolve) => {
          const look = () => document.querySelector("#child").matches(":hover") ? resolve(0) : setTimeout(look, 5);
          look();
        })""",
        timeout=_TIMEOUT,
    )
    assert _hovered(page) == [*around, "child"]


# By Blink's source: a change of the page asks for a frame, and Document::Shutdown() takes the boxes away.
def test_a_layout_under_a_mouse_that_rests_asks_for_a_frame(page: Any) -> None:
    page.evaluate("document.body.innerHTML = '<div id=under></div>'; 0", timeout=_TIMEOUT)
    _move(page, 50, 50)
    page.evaluate(
        """new Promise((resolve) => {
          document.body.insertAdjacentHTML("beforeend", "<div id=new></div>");
          document.body.offsetWidth;
          const look = () => document.querySelector("#new").matches(":hover") ? resolve(0) : setTimeout(look, 5);
          look();
        })""",
        timeout=_TIMEOUT,
    )


def test_an_element_of_a_frame_that_goes_is_neither_hovered_nor_active(page: Any) -> None:
    page.evaluate(
        """new Promise((resolve) => {
          document.body.innerHTML = '<iframe style="border: 0; position: absolute; left: 0; top: 0"></iframe>';
          const frame = document.querySelector("iframe");
          frame.onload = () => resolve(0);
          frame.srcdoc = '<div id="inner" style="height: 100px"></div>';
        })""",
        timeout=_TIMEOUT,
    )
    _move(page, 50, 50)
    page.mouse.down(timeout=_TIMEOUT)
    result = page.evaluate(
        """{
          const frame = document.querySelector("iframe");
          const inner = frame.contentDocument.querySelector("#inner");
          const states = [];
          const look = () => {
            for (const element of [inner, inner.parentNode]) {
              states.push(element.matches(":hover"), element.matches(":active"));
            }
          };
          look();
          frame.remove();
          look();
          states;
        }""",
        timeout=_TIMEOUT,
    )
    page.mouse.up(timeout=_TIMEOUT)
    assert result == [True] * 4 + [False] * 4


# By the source of CursorManager in Chrome's browser process, which hides the cursor on Windows while a user types, and of
# Blink's MouseEventManager. The Baselines' case that types into an editing host has it too, after a click.
@pytest.mark.parametrize(
    ("field", "key", "is_hidden"),
    [
        *(
            ("<div id=field contenteditable>ab</div>", key, True)
            for key in ("a", "Shift+a", "Enter", "Backspace", "Tab")
        ),
        *(
            ("<div id=field contenteditable>ab</div>", key, False)
            for key in ("ArrowRight", "F2", "Escape", "Control+b")
        ),
        ("<input id=field>", "a", True),
        ("<input id=field type=number>", "1", True),
        ("<textarea id=field></textarea>", "a", True),
        ("<input id=field readonly>", "a", False),
        ("<input id=field type=checkbox>", "a", False),
        ("<div id=field tabindex=0></div>", "a", False),
    ],
)
def test_nothing_comes_under_a_mouse_that_typing_hides(page: Any, field: str, key: str, is_hidden: bool) -> None:
    body = f"{field}<div id=cover hidden></div>"
    page.evaluate(f"document.body.innerHTML = {json.dumps(body)}; field.focus(); 0", timeout=_TIMEOUT)
    _move(page, 50, 50)
    before = _hovered(page)
    _taken(page)
    page.press(key, timeout=_TIMEOUT)
    _do(page, "cover.hidden = false")
    assert _hovered(page) == (before if is_hidden else ["html", "body", "cover"])
    assert bool(_taken(page)) != is_hidden
    # A move shows it.
    _move(page, 51, 50)
    assert _hovered(page) == ["html", "body", "cover"]
    _do(page, "cover.hidden = true")
    assert "cover" not in _hovered(page)


def test_the_wheel_shows_the_mouse_that_typing_hid(page: Any) -> None:
    body = "<div id=field contenteditable>ab</div><div id=cover hidden></div>"
    page.evaluate(f"document.body.innerHTML = {json.dumps(body)}; field.focus(); 0", timeout=_TIMEOUT)
    _move(page, 50, 50)
    page.press("a", timeout=_TIMEOUT)
    _do(page, "cover.hidden = false")
    page.mouse.wheel(0, 100, timeout=_TIMEOUT)
    # Nothing looks at what is under it until the next layout.
    assert _hovered(page) == ["html", "body", "field"]
    _do(page, "cover.style.width = '101px'")
    assert _hovered(page) == ["html", "body", "cover"]


def test_typing_hides_no_mouse_with_a_button_down(page: Any) -> None:
    body = "<div id=field contenteditable>ab</div><div id=cover hidden></div>"
    page.evaluate(f"document.body.innerHTML = {json.dumps(body)}; field.focus(); 0", timeout=_TIMEOUT)
    _move(page, 50, 50)
    _taken(page)
    page.mouse.down(timeout=_TIMEOUT)
    # The place comes once more behind a press.
    page.evaluate(
        """(async () => {
          while (!log.page?.some((entry) => entry.startsWith("mousemove"))) await new Promise(requestAnimationFrame);
          return 0;
        })()""",
        timeout=_TIMEOUT,
    )
    _taken(page)
    page.press("a", timeout=_TIMEOUT)
    _do(page, "cover.hidden = false")
    into = "out field < cover, leave field < cover, over cover < field, enter cover < field"
    assert _taken(page) == {"page": _boundaries(into)}


def test_an_element_hidden_while_typing_hides_the_mouse_keeps_the_hover(page: Any) -> None:
    body = '<div id=below></div><div id=gone></div><input id=field style="position: absolute; top: 200px">'
    page.evaluate(f"document.body.innerHTML = {json.dumps(body)}; field.focus(); 0", timeout=_TIMEOUT)
    _move(page, 50, 50)
    page.press("a", timeout=_TIMEOUT)
    _do(page, "gone.hidden = true")
    assert _hovered(page) == ["html", "body", "gone"]
    _move(page, 51, 50)
    assert _hovered(page) == ["html", "body", "below"]


def test_a_hover_that_goes_while_typing_hides_the_mouse_finds_nothing_else(page: Any) -> None:
    body = '<div id=below></div><div id=gone></div><input id=field style="position: absolute; top: 200px">'
    page.evaluate(f"document.body.innerHTML = {json.dumps(body)}; field.focus(); 0", timeout=_TIMEOUT)
    _move(page, 50, 50)
    page.press("a", timeout=_TIMEOUT)
    _do(page, "gone.remove()")
    assert _hovered(page) == ["html", "body"]
    _move(page, 51, 50)
    assert _hovered(page) == ["html", "body", "below"]


@pytest.mark.parametrize(
    ("steps", "hovered"),
    [
        ([(50, 50), "a"], []),
        ([(50, 50), "a", (60, 60)], ["cover"]),
        ([(50, 50), "a", "b", (60, 60)], ["cover"]),
        ([(50, 50), "a", (60, 60), "b"], []),
    ],
    ids=["a key behind a move", "a key between moves", "two keys between moves", "a key behind each move"],
)
def test_a_move_behind_a_key_shows_the_mouse_while_both_wait(
    page: Any, steps: list[tuple[int, int] | str], hovered: list[str]
) -> None:
    body = '<div id=cover hidden></div><input id=field style="position: absolute; top: 200px">'
    page.evaluate(f"document.body.innerHTML = {json.dumps(body)}; field.focus(); 0", timeout=_TIMEOUT)
    _move(page, 20, 20)
    _hold_until_input(page, 20_000, then=500)
    _play_at_once(page, steps)
    _do(page, "cover.hidden = false")
    assert _hovered(page) == ["html", "body", *hovered]


def test_a_move_within_a_pixel_shows_the_mouse_though_the_page_hears_nothing(page_program: None, url: str) -> None:
    # At a scale of 2, where a pixel of the page is four of the display.
    machine = mitto.Machine.draw(seed=1, display_width=3840, display_height=2160, scale=2.0)
    with mitto.Session(machine=machine) as session, _open_page(session, url) as page:
        body = '<div id=cover hidden></div><input id=field style="position: absolute; top: 200px">'
        page.evaluate(f"document.body.innerHTML = {json.dumps(body)}; field.focus(); 0", timeout=_TIMEOUT)
        _move(page, 50, 50)
        page.press("a", timeout=_TIMEOUT)
        _taken(page)
        _move(page, 50.5, 50.5)
        assert not _taken(page)
        _do(page, "cover.hidden = false")
        assert _hovered(page) == ["html", "body", "cover"]


def test_a_new_document_hears_nothing_of_a_mouse_that_rests_until_it_moves(page: Any) -> None:
    """As Chrome 157 has it on Windows, half a second after the navigation."""
    _move(page, 50, 50)
    page.evaluate("location.href = '/frame'; 0", timeout=_TIMEOUT)
    page.wait_for_navigation(timeout=_TIMEOUT)
    _do(page, "document.body.append('text')")
    assert _taken(page) == {}
    assert _hovered(page) == []
    _move(page, 60, 50)
    enters = "over inside < null, enter document < null, enter html < null, enter body < null, enter inside < null"
    assert _taken(page) == {"page": [*_boundaries(enters), *_moves("inside 60,50")]}
    assert _hovered(page) == ["html", "body", "inside"]


def test_the_mouse_goes_from_one_window_to_another(page: Any) -> None:
    page.evaluate("window.popup = open(location.href); 0", timeout=_TIMEOUT)
    popup = page.wait_for_popup(timeout=_TIMEOUT)
    popup.wait_for_load(timeout=_TIMEOUT)
    _move(page, 20, 30)
    _taken(page)
    _move(popup, 40, 50)
    enters = "over body < null, enter document < null, enter html < null, enter body < null"
    assert _taken(popup) == {"page": [*_boundaries(enters), *_moves("body 40,50")]}
    leaves = "out body < null, leave body < null, leave html < null, leave document < null"
    assert _taken(page) == {"page": _boundaries(leaves)}
    # Nothing leaves a window that has closed.
    page.evaluate("popup.close(); 0", timeout=_TIMEOUT)
    _move(page, 20, 31)
    assert _taken(page) == {"page": [*_boundaries(enters), *_moves("body 20,31")]}


def _watch(page: Any) -> None:
    """Keep what a pointermove says, and what those that it stands for say."""
    page.evaluate(
        """{
          window.moves = [];
          addEventListener("pointermove", (event) => {
            const all = event.getCoalescedEvents();
            moves.push({
              count: all.length, x: event.clientX, screen: [event.screenX, event.screenY], time: event.timeStamp,
              movement: [event.movementX, event.movementY], shift: event.shiftKey, control: event.ctrlKey,
              all: all.map((one) => [one.clientX, one.timeStamp]),
            });
          });
        } 0""",
        timeout=_TIMEOUT,
    )


def _watched(page: Any) -> list[dict[str, Any]]:
    return page.evaluate("moves.splice(0)", timeout=_TIMEOUT)


def test_a_move_back_into_the_viewport_counts_from_there(page: Any) -> None:
    _move(page, 20, 30)
    _move(page, -1, 30)
    _watch(page)
    _move(page, 50, 30)
    _move(page, 53, 31)
    assert [move["movement"] for move in _watched(page)] == [[0, 0], [3, 1]]


def _hold_frames(page: Any) -> None:
    """Keep the page busy until the moves of the next call are there, so that they all wait for one frame."""
    _hold_until_input(page, 20_000, then=300)


def test_a_frame_has_the_moves_since_the_one_before(page: Any) -> None:
    _move(page, 0, 10)
    _watch(page)
    _hold_frames(page)
    page.mouse.move([(x, 10, x / 100) for x in range(1, 11)], timeout=_TIMEOUT)
    [move] = _watched(page)
    assert (move["count"], move["x"], move["movement"]) == (10, 10, [10, 0])
    assert [x for x, _ in move["all"]] == list(range(1, 11))
    times = [at for _, at in move["all"]]
    assert move["time"] == times[-1]
    # An event is never early, and how late one is depends on the runner.
    assert times == sorted(times)
    assert times[-1] - times[0] > 90 - 25


def test_a_raw_update_has_the_moves_that_wait(page: Any) -> None:
    _move(page, 0, 10)
    page.evaluate(
        """{
          window.seen = [];
          for (const type of ["pointerrawupdate", "pointermove"]) {
            addEventListener(type, (event) => {
              seen.push([type, event.clientX, event.movementX, event.getCoalescedEvents().map((one) => one.clientX)]);
            });
          }
        } 0""",
        timeout=_TIMEOUT,
    )
    _move(page, 1, 10)
    # The first raw update has no other before it to have moved from.
    assert page.evaluate("seen.splice(0)", timeout=_TIMEOUT) == [
        ["pointerrawupdate", 1, 0, [1]],
        ["pointermove", 1, 1, [1]],
    ]
    _hold_frames(page)
    page.mouse.move([(x, 10, x / 100) for x in range(2, 11)], timeout=_TIMEOUT)
    assert page.evaluate("seen", timeout=_TIMEOUT) == [
        ["pointerrawupdate", 10, 9, list(range(2, 11))],
        ["pointermove", 10, 9, list(range(2, 11))],
    ]


@pytest.mark.parametrize(
    "script",
    [
        "document.body.onpointerrawupdate = () => { seen += 1; };",
        # A listener comes to the document with its element.
        """{
          const cover = new DOMParser().parseFromString("<div style='position: fixed; inset: 0'>", "text/html").body.firstChild;
          cover.addEventListener("pointerrawupdate", () => { seen += 1; });
          document.body.append(cover);
        }""",
    ],
    ids=["an attribute", "an element of another document"],
)
def test_a_listener_of_a_node_gets_raw_updates(page: Any, script: str) -> None:
    # The first move in the viewport counts twice.
    _move(page, 5, 5)
    page.evaluate(f"window.seen = 0; {script} 0", timeout=_TIMEOUT)
    _move(page, 10, 10)
    assert page.evaluate("seen", timeout=_TIMEOUT) == 1


def test_a_raw_update_moves_from_the_last_that_was_given(page: Any) -> None:
    _move(page, 5, 10)
    page.evaluate(
        """window.seen = [];
        window.listen = () => {
          addEventListener("pointerrawupdate", (event) => seen.push([event.clientX, event.movementX]), {once: true});
        };
        listen(); 0""",
        timeout=_TIMEOUT,
    )
    _move(page, 10, 10)
    # Nobody listens now, so that this move gives none.
    _move(page, 20, 10)
    page.evaluate("listen(); 0", timeout=_TIMEOUT)
    _move(page, 40, 10)
    assert page.evaluate("seen", timeout=_TIMEOUT) == [[10, 0], [40, 30]]


def test_an_insecure_context_gets_no_raw_updates(session: mitto.Session) -> None:
    with _open_page(session, "about:blank") as page:
        _move(page, 5, 5)
        page.evaluate(
            """window.seen = [];
            for (const type of ["pointerrawupdate", "pointermove"]) addEventListener(type, () => seen.push(type)); 0""",
            timeout=_TIMEOUT,
        )
        _move(page, 10, 10)
        assert page.evaluate("[isSecureContext, seen]", timeout=_TIMEOUT) == [False, ["pointermove"]]


def test_without_the_feature_that_forbids_it_an_insecure_context_gets_raw_updates(
    monkeypatch: pytest.MonkeyPatch, session: mitto.Session
) -> None:
    to_option = _native.PageFeatures.to_option

    def without_feature(features: _native.PageFeatures) -> dict[str, object]:
        disabled = (*features.disable_blink_features, "PointerRawUpdateOnlyInSecureContext")
        return to_option(dataclasses.replace(features, disable_blink_features=disabled))

    monkeypatch.setattr(_native.PageFeatures, "to_option", without_feature)
    with _open_page(session, "about:blank") as page:
        _move(page, 5, 5)
        page.evaluate(
            """window.seen = [];
            for (const type of ["pointerrawupdate", "pointermove"]) addEventListener(type, () => seen.push(type)); 0""",
            timeout=_TIMEOUT,
        )
        _move(page, 10, 10)
        seen = page.evaluate("[isSecureContext, seen]", timeout=_TIMEOUT)
        assert seen == [False, ["pointerrawupdate", "pointermove"]]
        # So does a second button that goes down, whose events name it, unlike the move that may follow the first.
        page.mouse.down(timeout=_TIMEOUT)
        page.evaluate(
            """seen.length = 0;
            for (const type of ["pointerrawupdate", "pointermove"]) {
              addEventListener(type, ({button}) => { if (button === 2) seen.push(`${type} right`); });
            }
            0""",
            timeout=_TIMEOUT,
        )
        page.mouse.down("right", timeout=_TIMEOUT)
        seen = page.evaluate("seen.filter((entry) => entry.endsWith('right'))", timeout=_TIMEOUT)
        assert seen == ["pointerrawupdate right", "pointermove right"]


def test_moves_on_a_line_predict_the_next(page: Any) -> None:
    page.evaluate(
        """{
          window.moves = [];
          addEventListener("pointermove", (event) => {
            const place = (one) => [one.clientX, one.timeStamp, one.screenX];
            const predicted = event.getPredictedEvents();
            moves.push({
              all: event.getCoalescedEvents().map(place), predicted: predicted.map(place),
              same: predicted.every((one) => one.type === "pointermove" && one.isTrusted && !one.bubbles
                && !one.cancelable && one.target === event.target && one.clientY === event.clientY),
            });
          });
        } 0""",
        timeout=_TIMEOUT,
    )
    page.mouse.move([(10 + 4 * x, 10, x * 0.008) for x in range(100)], timeout=_TIMEOUT)
    moves = page.evaluate("moves", timeout=_TIMEOUT)

    line: list[float] = []
    steady = 0
    for move in moves:
        for _, at, _ in move["all"]:
            # A page's times are to 0.1 ms, so an interval near the predictor's 20 ms may be on either side of it.
            if line and at - line[-1] > 19.8:
                line = []
            line.append(at)
        if len(line) < 10:
            continue
        steady += 1
        [x, at, screen] = move["all"][-1]
        places = [place for place, _, _ in move["predicted"]]
        times = [time for _, time, _ in move["predicted"]]
        assert move["same"]
        assert places
        assert [x, *places] == sorted({x, *places})
        assert [at, *times] == sorted({at, *times})
        assert times[-1] - at < 25.2
        # Only the place in the page is predicted.
        assert {screen for _, _, screen in move["predicted"]} == {screen}
    assert steady > 0


def test_a_raw_update_in_its_turn_ends_the_line_that_is_predicted(page: Any) -> None:
    # Blink's queue keeps the raw updates of the last two moves until the script ends, and the second key then sends them
    # out before the moves, which starts the predictor again. The first key has no character, so that no other waits.
    page.evaluate(
        """{
          window.seen = [];
          let holds = false;
          addEventListener("pointerrawupdate", () => {});
          addEventListener("pointermove", (event) => {
            if (holds) seen.push([event.getCoalescedEvents().length, event.getPredictedEvents().length]);
          });
          addEventListener("keydown", (event) => {
            if (event.key !== "F7") return;
            holds = true;
            const end = performance.now() + 20000;
            while (performance.now() < end && !navigator.scheduling.isInputPending()) {}
          });
        } 0""",
        timeout=_TIMEOUT,
    )
    samples = move_samples([(10 + 4 * x, 10, x * 0.008) for x in range(20)], 1.0)
    samples += key_samples("F7", down=True, after=None)
    samples += move_samples([(90, 10, 0.008), (94, 10, 0.016)], 1.0)
    samples += key_samples("b", down=True, after=None) + key_samples("b", down=False, after=None)
    page._play(samples + key_samples("F7", down=False, after=None), _TIMEOUT)
    # A move that is there as the first key goes out joins those before it.
    assert page.evaluate("seen", timeout=_TIMEOUT) in ([[2, 0]], [[1, 0]], [])


def test_the_move_into_a_frame_of_another_site_joins_those_before_it(session: mitto.Session, url: str) -> None:
    # The page and the frame have a process each in Chrome, whose browser tells the page's of that move too: there it
    # waits behind the others for the page's next frame.
    with _open_page(session, f"{url}{list(CASES).index('a frame of another site')}") as page:
        _move(page, 40, 60)
        _taken(page)
        _watch(page)
        _hold_frames(page)
        page.mouse.move([(50, 60, 0), (60, 60, 0), (150, 60, 0)], timeout=_TIMEOUT)
        assert [(move["count"], move["x"]) for move in _watched(page)] == [(3, 150)]
        logs = _taken(page)
        assert logs["page"] == [
            *_boundaries("out before < iframe, leave before < iframe, over iframe < before, enter iframe < before"),
            *_moves("iframe 150,60"),
        ]
        assert logs["frame"][-2:] == _moves("inside 50,10")


# Chrome's browser works out the place in a frame of another process before the page has the move, and Blink the one in
# any other frame behind the page's listeners.
@pytest.mark.parametrize(("case", "x"), [("a frame of the page's site", 30), ("a frame of another site", 50)])
def test_a_listener_moves_the_frame_that_the_mouse_enters(session: mitto.Session, url: str, case: str, x: int) -> None:
    with _open_page(session, f"{url}{list(CASES).index(case)}") as page:
        _move(page, 40, 60)
        page.evaluate(
            """{
              const frame = document.querySelector("iframe");
              frame.addEventListener("pointerover", () => { frame.style.left = "120px"; frame.offsetLeft; });
            } 0""",
            timeout=_TIMEOUT,
        )
        _move(page, 150, 60)
        assert _taken(page)["frame"][-2:] == _moves(f"inside {x},10")


@pytest.mark.parametrize(
    ("name", "x", "answers"),
    [
        ("asking", 151, ["50 asks: true", "51 asks: false"]),
        # The move after is for the frame in it, which is gone then.
        ("removing", 170, ["50 asks: true, then false", "70 asks: false, then false"]),
    ],
)
def test_a_frame_knows_of_a_move_behind_the_one_that_it_gets(
    session: mitto.Session, url: str, name: str, x: int, answers: list[str]
) -> None:
    with _open_page(session, f"{url}{list(CASES).index('a frame of another site')}") as page:
        page.evaluate(
            f"""new Promise((resolve) => {{
              const frame = document.querySelector("iframe");
              frame.onload = () => resolve(0);
              frame.src = frame.src.replace("/frame", "/{name}");
            }})""",
            timeout=_TIMEOUT,
        )
        _move(page, 40, 60)
        _taken(page)
        _hold_frames(page)
        # Into the frame, out of it and into it again, which no event can stand for alone.
        page.mouse.move([(150, 60, 0), (40, 60, 0), (x, 60, 0)], timeout=_TIMEOUT)
        assert [entry for entry in _taken(page)["frame"] if "asks" in entry] == answers


@pytest.mark.parametrize(("x", "is_known"), [(50, True), (150, False)], ids=["the-page", "a-frame-of-another-site"])
def test_a_page_knows_of_the_moves_that_wait_for_it(session: mitto.Session, url: str, x: int, is_known: bool) -> None:
    with _open_page(session, f"{url}{list(CASES).index('a frame of another site')}") as page:
        _hold_until_input(page, 20_000 if is_known else 1_000)
        # The first move of the mouse in the window.
        _move(page, x, 60)
        assert page.evaluate("known", timeout=_TIMEOUT) is is_known


def test_moves_wait_five_seconds_for_a_frame_at_most(page: Any) -> None:
    page.evaluate(
        """(async () => {
          window.popup = open("/blocked");
          const isParsed = () => popup.document.querySelector("link") && popup.document.body;
          while (!isParsed()) await new Promise((resolve) => setTimeout(resolve, 5));
          // Before a document's first layout, nothing in it is under the mouse.
          popup.document.body.offsetTop;
        })()""",
        timeout=_TIMEOUT,
    )
    popup = page.wait_for_popup(timeout=_TIMEOUT)
    started = time.perf_counter()
    # The document renders nothing yet, so it has no frames.
    _move(popup, 20, 30)
    assert time.perf_counter() - started > 4.5
    assert page.evaluate("popup.eval('log').page.at(-1)", timeout=_TIMEOUT).startswith("mousemove ")


def test_a_move_in_the_same_pixel_is_none(page: Any) -> None:
    _move(page, 10, 10)
    _watch(page)
    _move(page, 10, 10)
    assert _watched(page) == []


def test_the_screen_is_around_the_viewport(page: Any) -> None:
    _watch(page)
    _move(page, 12, 34)
    [move] = _watched(page)
    border = page.evaluate("(outerWidth - innerWidth) / 2", timeout=_TIMEOUT)
    top = page.evaluate("outerHeight - innerHeight", timeout=_TIMEOUT)
    at = page.evaluate("[screenX, screenY]", timeout=_TIMEOUT)
    assert move["screen"] == [at[0] + border + 12, at[1] + top - border + 34]
    assert move["movement"] == [0, 0]


def test_a_move_has_the_keys_that_are_down(page: Any) -> None:
    _watch(page)
    page.keyboard.down("Shift", timeout=_TIMEOUT)
    _move(page, 10, 10)
    page.keyboard.up("Shift", timeout=_TIMEOUT)
    page.keyboard.down("Control", timeout=_TIMEOUT)
    _move(page, 20, 10)
    assert [(move["shift"], move["control"]) for move in _watched(page)] == [(True, False), (False, True)]


def test_a_key_comes_behind_the_moves_before_it(page: Any) -> None:
    page.evaluate(
        """{
          window.seen = [];
          for (const type of ["mousemove", "keydown"]) addEventListener(type, (event) => seen.push(event.type));
          const end = performance.now() + 500;
          setTimeout(() => { while (performance.now() < end) {} }, 0);
        } 0""",
        timeout=_TIMEOUT,
    )
    with concurrent.futures.ThreadPoolExecutor(1) as pool:
        moving = pool.submit(_move, page, 10, 10)
        time.sleep(0.1)
        page.keyboard.down("a", timeout=_TIMEOUT)
        moving.result(_TIMEOUT)
    assert page.evaluate("seen", timeout=_TIMEOUT) == ["mousemove", "keydown"]


def _moved(place: str, count: int) -> list[str]:
    return [f"pointermove {place} of {count}", f"mousemove {place}"]


# Places that the mouse goes to, clicks there, and keys that go down and up, but for Shift, which goes the way that is
# said, and what the window hears of them, with whether it listens for pointerrawupdate. All of them come while a script
# runs. As Chrome for Testing 157.0.8103.79 gave them on macOS, headless, from DevTools' Input domain, twice.
_WAITING_CASES: dict[str, tuple[bool, list[tuple[int, int] | str], list[str]]] = {
    "a key between moves": (False, [(50, 50), "a", (60, 60)], [*_moved("60,60", 2), "keydown a", "keyup a"]),
    "keys between moves": (
        False,
        ["a", (50, 50), "b", (60, 60), "a", (70, 70)],
        ["keydown a", "keyup a", *_moved("70,70", 3), "keydown b", "keyup b", "keydown a", "keyup a"],
    ),
    "a key that the moves have": (
        False,
        [(50, 50), "+Shift", (60, 60), "-Shift"],
        [*_moved("50,50", 1), "keydown Shift", *_moved("60,60", 1), "keyup Shift"],
    ),
    "a key between raw updates": (
        True,
        [(50, 50), "a", (60, 60)],
        ["pointerrawupdate 60,60 of 2", *_moved("60,60", 2), "keydown a", "keyup a"],
    ),
    "a click between moves": (
        False,
        [(50, 50), "click", (60, 60)],
        [*_moved("50,50", 1), "mousedown 50,50", "mouseup 50,50", *_moved("60,60", 1)],
    ),
}


def _play_at_once(page: Any, steps: Sequence[tuple[int, int] | str]) -> None:
    samples = b""
    for step in steps:
        if not isinstance(step, str):
            samples += move_samples([(*step, 0)], 1.0)
        elif step == "click":
            samples += button_samples("left", down=True, after=None) + button_samples("left", down=False, after=None)
        elif step[0] in "+-":
            samples += key_samples(step[1:], down=step[0] == "+", after=None)
        else:
            samples += key_samples(step, down=True, after=None) + key_samples(step, down=False, after=None)
    page._play(samples, _TIMEOUT)


def _list_events(page: Any, *, has_raw_updates: bool = False) -> None:
    """Have the page's window list the events that _WAITING_CASES tells of in `seen`."""
    types = ["pointermove", "mousemove", "mousedown", "mouseup", "keydown", "keyup"]
    types += ["pointerrawupdate"] if has_raw_updates else []
    page.evaluate(
        f"""{{
          window.seen = [];
          for (const type of {types}) addEventListener(type, (event) => {{
            const place = event.key ?? `${{event.clientX}},${{event.clientY}}`;
            const count = event.getCoalescedEvents ? ` of ${{event.getCoalescedEvents().length}}` : "";
            seen.push(`${{type}} ${{place}}${{count}}`);
          }});
        }} 0""",
        timeout=_TIMEOUT,
    )


@pytest.mark.parametrize("name", _WAITING_CASES)
def test_a_move_joins_the_one_before_a_key_while_both_wait(page: Any, name: str) -> None:
    has_raw_updates, steps, seen = _WAITING_CASES[name]
    _move(page, 20, 20)
    _list_events(page, has_raw_updates=has_raw_updates)
    _hold_until_input(page, 20_000, then=500)
    _play_at_once(page, steps)
    assert page.evaluate("seen", timeout=_TIMEOUT) == seen


# A frame of another site has a process and a queue of its own in Chrome, and the page, which has the focus, gets the key.
@pytest.mark.parametrize(
    ("start", "steps", "seen"),
    [
        ((150, 60), [(160, 60), "a", (40, 60)], ["keydown a", "keyup a", *_moved("40,60", 1)]),
        # The page has the move into the frame too.
        ((40, 60), [(50, 60), "a", (150, 60), (60, 60)], [*_moved("60,60", 3), "keydown a", "keyup a"]),
    ],
    ids=["out of the frame", "into the frame and out"],
)
def test_a_move_joins_the_one_before_a_key_in_the_process_of_the_key(
    session: mitto.Session, url: str, start: tuple[int, int], steps: list[tuple[int, int] | str], seen: list[str]
) -> None:
    with _open_page(session, f"{url}{list(CASES).index('a frame of another site')}") as page:
        _move(page, *start)
        _list_events(page)
        _hold_until_input(page, 20_000, then=500)
        _play_at_once(page, steps)
        assert page.evaluate("seen", timeout=_TIMEOUT) == seen


# By the source of Blink's MainThreadEventQueue: the raw update of the first move has gone out, so that the next one's has
# none to join and keeps its place behind the key, and the one after that joins it there.
@pytest.mark.parametrize(
    ("steps", "seen"),
    [
        (["a", (60, 60)], [*_moved("60,60", 2), "keydown a", "keyup a", "pointerrawupdate 60,60 of 1"]),
        (
            ["a", (60, 60), "b", (70, 70)],
            [
                *_moved("70,70", 3),
                "keydown a",
                "keyup a",
                "pointerrawupdate 70,70 of 2",
                "keydown b",
                "keyup b",
            ],
        ),
    ],
    ids=["one key", "two keys"],
)
def test_a_raw_update_with_none_to_join_stays_behind_the_key(
    page: Any, steps: list[tuple[int, int] | str], seen: list[str]
) -> None:
    _move(page, 20, 20)
    _list_events(page, has_raw_updates=True)
    _play_during_raw_update(page, (50, 50), steps)
    assert page.evaluate("seen", timeout=_TIMEOUT) == ["pointerrawupdate 50,50 of 1", *seen]


# By the source of Blink's PointerEventManager, which makes no event then, so that the movement of the next one is from the
# last that it made.
def test_a_raw_update_behind_the_key_that_ends_its_listeners_does_not_count(page: Any) -> None:
    # The first move into the window makes two reports.
    _move(page, 20, 20)
    page.evaluate(
        """{
          window.seen = [];
          const note = (event) => seen.push([event.type, event.clientX, event.movementX]);
          window.listen = () => addEventListener("pointerrawupdate", note);
          listen();
          addEventListener("keydown", () => { seen.push("keydown"); removeEventListener("pointerrawupdate", note); });
        } 0""",
        timeout=_TIMEOUT,
    )
    _play_during_raw_update(page, (50, 50), ["a", (60, 60)])
    page.evaluate("listen(); 0", timeout=_TIMEOUT)
    _move(page, 80, 80)
    seen = page.evaluate("seen", timeout=_TIMEOUT)
    assert seen == [["pointerrawupdate", 50, 0], "keydown", ["pointerrawupdate", 80, 30]]


def _play_during_raw_update(page: Any, place: tuple[int, int], steps: Sequence[tuple[int, int] | str]) -> None:
    """Move to `place`, and play `steps` while the first listener of its raw update still runs."""
    page.evaluate(
        """addEventListener("pointerrawupdate", () => {
          console.log("the first raw update runs");
          let end = performance.now() + 20000;
          while (performance.now() < end && !navigator.scheduling.isInputPending()) {}
          end = performance.now() + 500;
          while (performance.now() < end) {}
        }, {once: true}); 0""",
        timeout=_TIMEOUT,
    )
    with concurrent.futures.ThreadPoolExecutor(1) as pool:
        moving = pool.submit(_play_at_once, page, [place])
        end = time.monotonic() + _TIMEOUT
        while all(message.text != "the first raw update runs" for message in page.console_messages):
            assert time.monotonic() < end, "no raw update came"
            time.sleep(0.001)
        _play_at_once(page, steps)
        moving.result(_TIMEOUT)


def test_a_selector_is_for_the_page_behind_the_moves_before_it(page: Any) -> None:
    page.evaluate(
        """{
          document.body.innerHTML = "<input id=field>";
          document.querySelector("#field").focus();
          addEventListener("mousemove", () => document.querySelector("#field").remove());
          const end = performance.now() + 500;
          setTimeout(() => { while (performance.now() < end) {} }, 0);
        } 0""",
        timeout=_TIMEOUT,
    )
    with concurrent.futures.ThreadPoolExecutor(1) as pool:
        moving = pool.submit(_move, page, 10, 10)
        time.sleep(0.1)
        with pytest.raises(PageInputError, match="no element matches '#field'"):
            page.type("#field", "a", timeout=_TIMEOUT)
        moving.result(_TIMEOUT)


def test_a_move_activates_nothing(page: Any) -> None:
    _move(page, 10, 10)
    assert page.evaluate("navigator.userActivation.hasBeenActive", timeout=_TIMEOUT) is False


def test_moves_are_played_at_their_times(page: Any) -> None:
    started = time.perf_counter()
    page.mouse.move([(10, 10, 0.1), (20, 10, 0.4)], timeout=_TIMEOUT)
    assert time.perf_counter() - started >= 0.4


def test_a_popup_that_closes_ends_its_moves(page: Any) -> None:
    page.evaluate("window.popup = open(location.href); 0", timeout=_TIMEOUT)
    popup = page.wait_for_popup(timeout=_TIMEOUT)
    popup.wait_for_load(timeout=_TIMEOUT)
    popup.evaluate("addEventListener('mousemove', () => close())", timeout=_TIMEOUT)
    with pytest.raises(PageError, match="Execution context was destroyed"):
        popup.mouse.move([(10, 10, 0), (20, 10, 1)], timeout=_TIMEOUT)
    # The mouse is the Page's, and goes on in its window.
    _move(page, 30, 10)
    assert _taken(page)["page"][-1] == "mousemove body 30,10"


def test_a_popup_that_closes_ends_a_move_that_waits_for_a_frame(page: Any) -> None:
    # Without a body, the document has no frames, and gets none as close() gives up what is still to come. With a style
    # sheet that waits instead, as at /blocked, it would, for as long as the window is still there.
    page.evaluate(
        """(async () => {
          window.popup = open("/unfinished");
          while (popup.location.pathname !== "/unfinished") await new Promise((resolve) => setTimeout(resolve, 5));
        })()""",
        timeout=_TIMEOUT,
    )
    popup = page.wait_for_popup(timeout=_TIMEOUT)
    # Nothing runs in the Page once the popup has closed, which could tell the caller later.
    popup.evaluate(
        "setInterval(() => { if (navigator.scheduling.isInputPending({includeContinuous: true})) close(); }, 5); 0",
        timeout=_TIMEOUT,
    )
    with pytest.raises(PageError, match="Execution context was destroyed"):
        _move(popup, 20, 30)
