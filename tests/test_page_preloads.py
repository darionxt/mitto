"""Tests of the order of a document's requests: what Chrome's preload scanner fetches ahead of the parser, and how many of
them may run before the body, through Session._open_page() and AsyncSession._open_page(), which stay private until M10.

A local server stands for the page's origin and records each request in the order it came. A test holds the answer to a
request where it needs the parser, or a request, to wait. Each test needs a native library with the Page program beside
it.
"""

import json
import threading
import time
from collections.abc import Callable, Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route, png, without_favicon

pytestmark = pytest.mark.usefixtures("both_apis")

_JS = "text/javascript"
_CSS = "text/css"
# Long enough for a request that the Page would make to reach the server, on a busy runner too.
_SETTLE_SECONDS = 0.5
# How long a test waits for a request that the Page makes again, which fails on its assertion once it is up.
_REFETCH_SECONDS = 5.0


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        yield page_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session through each API in turn, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _open_page_holding(
    session: mitto.Session,
    server: RecordingServer,
    url: str,
    held: list[str],
    check: Callable[[], Any],
    then: tuple[str, ...] = (),
) -> Any:
    """Open `url` while the server holds its answers for the paths in `held`, and return what `check` saw once the Page
    asked for the first of them and had time to ask for more, before any answer goes. Opening a Page waits for its load
    event, so the answers go from a thread. The Page stays open until the server has a request for each path in `then`,
    which the load event does not wait for."""
    hold = threading.Event()
    for path in held:
        server.routes[path].hold = hold
    seen: list[Any] = []

    def answer_later() -> None:
        server.wait_for_path(held[0])
        time.sleep(_SETTLE_SECONDS)
        seen.append(check())
        hold.set()

    answerer = threading.Thread(target=answer_later)
    answerer.start()
    try:
        with _open_page(session, url):
            for path in then:
                assert server.wait_for_path(path), path
    finally:
        hold.set()
        answerer.join()
    return seen[0]


def test_the_scanner_fetches_what_follows_a_script_that_the_parser_waits_for(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.route("/held.js", b"", _JS)
    server.image("/after.png", png(2, 2))
    server.route("/after.css", b"p {}", _CSS)
    server.route("/next.js", b"", _JS)
    url = server.page(
        "/",
        "<script src=held.js></script><img src=after.png><link rel=stylesheet href=after.css>"
        "<script src=next.js></script>",
    )

    asked = _open_page_holding(session, server, url, ["/held.js"], lambda: set(server.paths()))

    # The parser waits at the first script, which leaves the rest to the scanner.
    assert {"/after.png", "/after.css", "/next.js"} <= asked
    # The elements take what the scanner fetched.
    for path in ("/held.js", "/after.png", "/after.css", "/next.js"):
        assert server.paths().count(path) == 1, path


_LATE_MARKUP = (
    "<!DOCTYPE html><body><script src=held.js></script><img src=late.png><script src=late.js></script>"
    "<link rel=preload as=style href=late.css>"
)
_LATE_PATHS = ("/late.png", "/late.js", "/late.css")


def _serve_what_comes_late(server: RecordingServer) -> None:
    server.route("/held.js", b"", _JS)
    server.image("/late.png", png(2, 2))
    server.route("/late.js", b"", _JS)
    server.route("/late.css", b"p {}", _CSS)


@pytest.mark.parametrize(
    ("policy", "scans"),
    [
        (None, True),
        ("expect-no-linked-resources", False),
        ("expect-no-linked-resources;x=1", False),
        ("expect-no-linked-resources;report-to=a", False),
        ("expect-no-linked-resources, no-such-feature", False),
        ('expect-no-linked-resources;x="\xe9"', False),
        ('expect-no-linked-resources, no-such-feature;x="\xe9"', False),
        ("expect-no-linked-resources=?0", True),
        ("expect-no-linked-resources=1", True),
        ('expect-no-linked-resources;report-to="a"', True),
        ("expect-no-linked-resources, =", True),
        ("expect-no-linked-resources,\tno-such-feature", True),
        ("expect-no-linked-resources, no-such-feature;x=\xe9", True),
        ("expect-no-linked-resources, expect-no-linked-resources=?0", True),
        ("expect-no-linked-resources=(?1)", True),
        ("(expect-no-linked-resources)", True),
        ("Expect-No-Linked-Resources", True),
    ],
)
def test_no_scanner_reads_ahead_in_a_document_that_expects_no_linked_resources(
    session: mitto.Session, server: RecordingServer, policy: str | None, scans: bool
) -> None:
    _serve_what_comes_late(server)
    url = server.page("/", _LATE_MARKUP, [("Document-Policy", policy)] if policy else None)

    asked = _open_page_holding(session, server, url, ["/held.js"], lambda: set(server.paths()), then=_LATE_PATHS)

    # As headless Chrome for Testing 157.0.8103.79 gave for an image after a script that waits, with each header.
    assert asked.intersection(_LATE_PATHS) == (set(_LATE_PATHS) if scans else set())
    # The parser's elements ask for what no scanner fetched, and take what one did.
    for path in _LATE_PATHS:
        assert server.paths().count(path) == 1, path


def test_a_document_policy_that_only_reports_leaves_the_scanner(
    session: mitto.Session, server: RecordingServer
) -> None:
    _serve_what_comes_late(server)
    url = server.page("/", _LATE_MARKUP, [("Document-Policy-Report-Only", "expect-no-linked-resources")])

    asked = _open_page_holding(session, server, url, ["/held.js"], lambda: set(server.paths()), then=_LATE_PATHS)

    assert asked.issuperset(_LATE_PATHS)


def test_a_srcdoc_document_does_not_take_its_parents_document_policy(
    session: mitto.Session, server: RecordingServer
) -> None:
    _serve_what_comes_late(server)
    # A srcdoc document has no response of its own, and so no document policy.
    url = server.page(
        "/",
        f'<!DOCTYPE html><iframe srcdoc="{_LATE_MARKUP}"></iframe>',
        [("Document-Policy", "expect-no-linked-resources")],
    )

    asked = _open_page_holding(session, server, url, ["/held.js"], lambda: set(server.paths()), then=_LATE_PATHS)

    assert asked.issuperset(_LATE_PATHS)


def test_before_the_body_requests_below_high_start_two_at_a_time(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.route("/held.js", b"", _JS)
    for name in ("one", "two", "three"):
        server.image(f"/{name}.png", png(1, 1))
    url = server.page(
        "/",
        "<link rel=preload as=image href=one.png><link rel=preload as=image href=two.png>"
        "<link rel=preload as=image href=three.png><script src=held.js></script><body>",
    )

    # The load event waits for no link preload.
    asked = _open_page_holding(
        session,
        server,
        url,
        ["/held.js", "/one.png", "/two.png"],
        lambda: set(server.paths()),
        then=("/three.png",),
    )

    # The scanner finds all four at once. The first two images start, the third waits while two run, and the script,
    # at High, starts whatever runs; the third goes once an image ends, or the body comes.
    assert {"/one.png", "/two.png", "/held.js"} <= asked
    assert "/three.png" not in asked
    assert server.paths().count("/three.png") == 1


def test_a_style_elements_import_is_fetched_once(session: mitto.Session, server: RecordingServer) -> None:
    server.route("/held.js", b"", _JS)
    server.route("/imported.css", b"p {}", _CSS)
    url = server.page("/", "<script src=held.js></script><style>@import 'imported.css';</style>")

    asked = _open_page_holding(session, server, url, ["/held.js"], lambda: set(server.paths()))

    # The scanner reads the import ahead of the parser, and the sheet takes its response.
    assert "/imported.css" in asked
    assert server.paths().count("/imported.css") == 1


def test_a_url_against_the_base_element_keeps_the_documents_encoding(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.route("/held.js", b"", _JS)
    server.route("/s.js?q=%E9", b"", _JS)
    markup = '<base href="/"><script src=held.js></script><script src="s.js?q=\u00e9"></script>'
    server.routes["/"] = Route(markup.encode("cp1252"), headers=[("Content-Type", "text/html; charset=windows-1252")])

    asked = _open_page_holding(session, server, server.url("/"), ["/held.js"], lambda: set(server.paths()))

    # The scanner resolves against the predicted base in the document's encoding, as Document::CompleteURLWithOverride()
    # does, so the script takes its preload.
    assert "/s.js?q=%E9" in asked
    assert server.paths().count("/s.js?q=%E9") == 1
    assert "/s.js?q=%C3%A9" not in server.paths()


def test_a_csp_meta_element_stops_the_scanner(session: mitto.Session, server: RecordingServer) -> None:
    server.route("/held.js", b"", _JS)
    server.image("/late.png", png(1, 1))
    url = server.page(
        "/",
        '<meta http-equiv="Content-Security-Policy" content="img-src *">'
        "<script src=held.js></script><img src=late.png>",
    )

    asked = _open_page_holding(session, server, url, ["/held.js"], lambda: set(server.paths()))

    # As AllowPreloadingWithCSPMetaTag, which stable does not ship, would let it otherwise.
    assert "/late.png" not in asked
    assert server.paths().count("/late.png") == 1


def test_a_lazy_image_is_never_the_scanners(session: mitto.Session, server: RecordingServer) -> None:
    server.route("/held.js", b"", _JS)
    server.image("/lazy.png", png(1, 1))
    url = server.page("/", "<script src=held.js></script><img src=lazy.png loading=lazy>")

    # It loads at the document's first rendering opportunity, which may come after the load event.
    asked = _open_page_holding(session, server, url, ["/held.js"], lambda: set(server.paths()), then=("/lazy.png",))

    assert "/lazy.png" not in asked
    assert server.paths().count("/lazy.png") == 1


def _scanner_leftovers_page(server: RecordingServer) -> tuple[str, threading.Event, threading.Event]:
    """Route a page whose script that the parser waits for writes a textarea, which makes the elements after it text,
    so that only the scanner asks for them. A DOMContentLoaded listener inserts the first script, a task after it the
    second, whose answer is a 404, and the script that the parser ran before, whose URL the scanner then asked for as
    an image, while a held image holds the load event back, and a task after the load event the third. Return its URL
    and what holds the script that writes and the image."""
    no_store = [("Cache-Control", "no-store")]
    hold_script = threading.Event()
    hold_image = threading.Event()
    server.route("/held.js", b"document.write('<textarea>');", _JS)
    server.routes["/held.js"].hold = hold_script
    server.image("/late.png", png(2, 2))
    server.routes["/late.png"].hold = hold_image
    server.route("/in-listener.js", b"", _JS, no_store)
    server.routes["/failed.js"] = Route(b"", 404, [("Content-Type", _JS), *no_store])
    server.route("/after-load.js", b"", _JS, no_store)
    server.route("/ran.js", b"", _JS, no_store)
    url = server.page(
        "/",
        "<script>window.seen = [];"
        "const insert = (src) => {"
        " const script = Object.assign(document.createElement('script'), {src});"
        " script.onload = () => seen.push(`${src} load`); script.onerror = () => seen.push(`${src} error`);"
        " document.head.append(script); };"
        "addEventListener('DOMContentLoaded', () => {"
        " insert('in-listener.js'); setTimeout(() => { insert('failed.js'); insert('ran.js'); }, 0); });"
        "addEventListener('load', () => { seen.push('load'); setTimeout(() => insert('after-load.js'), 0); });"
        "</script><img src=late.png><script src=ran.js></script><script src=held.js></script>"
        "<script src=in-listener.js></script><script src=failed.js></script><img src=ran.js>"
        "<script src=after-load.js></script>",
    )
    return url, hold_script, hold_image


def _answer_scanner_leftovers(
    server: RecordingServer, hold_script: threading.Event, hold_image: threading.Event
) -> None:
    """Let the script that writes go once the scanner has asked for the rest, and the image once the 404 and the
    script that ran have been asked for again, or the time is up."""
    _asked(server, "/after-load.js", 1, TIMEOUT_SECONDS)
    time.sleep(_SETTLE_SECONDS)
    hold_script.set()
    _asked(server, "/failed.js", 2, _REFETCH_SECONDS)
    _asked(server, "/ran.js", 3, _REFETCH_SECONDS)
    hold_image.set()


def _asked(server: RecordingServer, path: str, times: int, seconds: float) -> bool:
    """Return whether `path` has been asked for `times` times, waiting up to `seconds` for it."""
    with server.requested:
        return server.requested.wait_for(lambda: server.paths().count(path) >= times, seconds)


def test_the_scanners_unused_preloads_go_once_parsing_ends(session: mitto.Session, server: RecordingServer) -> None:
    url, hold_script, hold_image = _scanner_leftovers_page(server)
    answerer = threading.Thread(target=_answer_scanner_leftovers, args=(server, hold_script, hold_image))
    answerer.start()
    try:
        with _open_page(session, url) as page:
            assert _asked(server, "/after-load.js", 2, _REFETCH_SECONDS)
            seen = page.evaluate(
                "new Promise((resolve) => (function poll() {"
                " seen.length < 5 ? setTimeout(poll, 20) : resolve(seen); })())",
                timeout=TIMEOUT_SECONDS,
            )
    finally:
        hold_script.set()
        hold_image.set()
        answerer.join()

    # As Chrome 157 did, three times the same. A listener of DOMContentLoaded takes the scanner's preload, and
    # ClearPreloads(kClearSpeculativeMarkupPreloads) lets each that nothing took go once parsing ends, so that a request
    # after it fetches again, of a preload that failed too, before the load event. The scanner's image of the URL of the
    # script that ran took the script's place in the memory cache, so neither is left to take.
    assert seen[0] == "in-listener.js load"
    assert sorted(seen[1:3]) == ["failed.js error", "ran.js load"]
    assert seen[3:] == ["load", "after-load.js load"]
    paths = without_favicon(server.paths())
    counts = {
        path: paths.count(path) for path in ("/held.js", "/in-listener.js", "/failed.js", "/ran.js", "/after-load.js")
    }
    assert counts == {"/held.js": 1, "/in-listener.js": 1, "/failed.js": 2, "/ran.js": 3, "/after-load.js": 2}
    assert paths[-1] == "/after-load.js"


def _shadowed_link_preload_page(server: RecordingServer) -> tuple[str, threading.Event, threading.Event]:
    """Route a page whose script makes a link preload of a script and then a sheet of the same URL, and writes a script
    and an image of that URL, which the scanner of what is written asks for before the written script writes a
    textarea that makes the image text. A task after DOMContentLoaded inserts two scripts of the URL, which run in
    order, while a held image holds the load event back. Return its URL, what holds the written script and what holds the
    image."""
    no_store = [("Cache-Control", "no-store")]
    hold_script, hold_image = threading.Event(), threading.Event()
    server.image("/late.png", png(2, 2))
    server.routes["/late.png"].hold = hold_image
    server.route("/writes.js", b"document.write('<textarea>');", _JS)
    server.routes["/writes.js"].hold = hold_script
    server.route("/shared.js", b"", _JS, no_store)
    # Each answer says which it is when it runs as a script.
    server.routes["/shared.js"].bodies = [f"seen.push('answer {number}');".encode() for number in range(1, 5)]
    url = server.page(
        "/",
        "<img src=late.png><script>window.seen = [];"
        "const add = (tag, properties) => document.head.append(Object.assign(document.createElement(tag), properties));"
        "add('link', {rel: 'preload', as: 'script', href: 'shared.js'});"
        "add('link', {rel: 'stylesheet', href: 'shared.js'});"
        "const insert = () => add('script', {src: 'shared.js', async: false, onload() { seen.push('load'); }});"
        "addEventListener('DOMContentLoaded', () => setTimeout(() => { insert(); insert(); }, 0));"
        "document.write('<script src=writes.js><\\/script><img src=shared.js>');"
        "</script>",
    )
    return url, hold_script, hold_image


def _destinations(server: RecordingServer, path: str) -> list[str]:
    """Return the Sec-Fetch-Dest of each request for `path`, in the order the requests came."""
    return [
        next(value for name, value in headers if name.lower() == "sec-fetch-dest")
        for headers in server.headers_of(path)
    ]


def test_a_link_preload_that_the_scanners_preload_shadowed_is_taken_once(
    session: mitto.Session, server: RecordingServer
) -> None:
    url, hold_script, hold_image = _shadowed_link_preload_page(server)

    refetched: list[bool] = []

    def answer() -> None:
        # Parsing waits for the written script until the link preload's request has come, so that the second script's
        # comes after it, however busy the machine is. Once the scanner of what is written has asked, the image goes
        # when the second script has asked, or the time is up.
        with server.requested:
            preloaded = server.requested.wait_for(
                lambda: "script" in _destinations(server, "/shared.js"), TIMEOUT_SECONDS
            )
        hold_script.set()
        if preloaded:
            _asked(server, "/shared.js", 3, TIMEOUT_SECONDS)
            refetched.append(_asked(server, "/shared.js", 4, _REFETCH_SECONDS))
        hold_image.set()

    answerer = threading.Thread(target=answer)
    answerer.start()
    try:
        with _open_page(session, url) as page:
            seen = page.evaluate(
                "new Promise((resolve) => (function poll() {"
                " seen.length < 4 ? setTimeout(poll, 20) : resolve(seen); })())",
                timeout=TIMEOUT_SECONDS,
            )
    finally:
        hold_script.set()
        hold_image.set()
        answerer.join()

    # As Chrome 157 did, three times the same: the link preload, the sheet and the scanner's image each took the place
    # of the one before in the memory cache, and the image goes once parsing ends. The first script takes the link
    # preload, as MatchPreload() hands it over, and the second, which finds nothing in the memory cache, asks again,
    # before the load event.
    assert refetched == [True]
    destinations = _destinations(server, "/shared.js")
    assert sorted(destinations) == ["image", "script", "script", "style"]
    # Each answer is numbered as its request came, and the scanner's image may come after the second script's, as the
    # load scheduler holds an image back while it may: the first script runs the answer of the first request of a
    # script, the link preload's, and the second that of the last one.
    preload = destinations.index("script") + 1
    refetch = len(destinations) - destinations[::-1].index("script")
    assert seen == [f"answer {preload}", "load", f"answer {refetch}", "load"]


# Each link asks for as many of its unit as the viewport is wide, by the sizes that Chrome takes ahead of a font.
_FONT_UNITS = {"ex": 8, "ch": 8, "ic": 16, "cap": 16, "lh": 16}
_FONT_UNIT_PRELOADS = """<!DOCTYPE html><script>
const matching = [];
const preload = (attributes) => {
  const link = document.createElement("link");
  for (const [name, value] of Object.entries({ rel: "preload", as: "image", ...attributes }))
    link.setAttribute(name, value);
  document.head.append(link);
};
for (const [unit, size] of Object.entries(UNITS)) {
  const count = visualViewport.width / size;
  const media = `(min-width: ${count - 0.01}${unit}) and (max-width: ${count + 0.01}${unit})`;
  if (matchMedia(media).matches) matching.push(unit);
  preload({ href: `/${unit}.png`, media });
  preload({ href: `/not-${unit}.png`, media: `(min-width: ${count + 0.01}${unit})` });
}
const widths = [130, 200].map((width) => `/sized-${width}.png ${width * devicePixelRatio}w`);
preload({ imagesrcset: widths.join(), imagesizes: "10cap" });
fetch(`/matching?${matching}`);
</script>"""


def test_a_link_preload_measures_by_fixed_sizes_of_the_font(session: mitto.Session, server: RecordingServer) -> None:
    preloaded = [*(f"/{unit}.png" for unit in _FONT_UNITS), "/sized-200.png"]
    skipped = [*(f"/not-{unit}.png" for unit in _FONT_UNITS), "/sized-130.png"]
    for path in preloaded + skipped:
        server.image(path, png(2, 2))
    url = server.page("/", _FONT_UNIT_PRELOADS.replace("UNITS", json.dumps(_FONT_UNITS)))

    with _open_page(session, url):
        for path in preloaded:
            assert server.wait_for_path(path), path
        with server.requested:
            assert server.requested.wait_for(
                lambda: any("/matching?" in path for path in server.paths()), TIMEOUT_SECONDS
            )
        time.sleep(_SETTLE_SECONDS)

    # As Chrome 157 did, twice the same.
    paths = server.paths()
    assert [path for path in skipped if path in paths] == []
    # Another query goes by the font itself, whose capitals, letters and lines are of other sizes.
    matching = next(path for path in paths if path.startswith("/matching?")).partition("?")[2].split(",")
    assert not {"ex", "cap", "lh"} & set(matching)


def test_a_load_event_that_drops_the_other_preloads_of_an_image_leaves_the_page_alive(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/shared.png", png(1, 1))
    url = server.page("/", "<body>")

    # Forty links wait for one image. The first to hear of it takes them all out of the document, and creates so many
    # elements that the collector runs before the image has told the others.
    with _open_page(session, url) as page:
        left = page.evaluate(
            "new Promise((resolve) => {"
            "  for (let i = 0; i < 40; ++i) {"
            "    const link = document.createElement('link');"
            "    link.rel = 'preload'; link.as = 'image'; link.href = 'shared.png';"
            "    link.onload = () => {"
            "      if (globalThis.kept) return;"
            "      document.head.replaceChildren();"
            "      globalThis.kept = [];"
            "      for (let i = 0; i < 300000; ++i) kept.push(document.createElement('b'));"
            "      setTimeout(() => resolve([document.head.childElementCount, kept.length]));"
            "    };"
            "    document.head.append(link);"
            "  }"
            "})",
            timeout=TIMEOUT_SECONDS,
        )

    assert left == [0, 300000]
    assert server.paths().count("/shared.png") == 1
