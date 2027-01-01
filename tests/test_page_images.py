"""Tests of a Page's images: what an img element fetches through the Session, which source srcset, sizes and picture
choose, and what a page reads of it, through Session._open_page() and AsyncSession._open_page(), which stay private until
M10.

A local server stands for the page's origin and records each request, and a second one, on the same host, for another
origin. Where a caller can ask for the same request, the lines that the Page sent are checked against the caller's, as
the Session's Request Kinds make both. Each test needs a native library with the Page program beside it.
"""

import base64
import threading
import time
from collections.abc import Iterator
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS as _TIMEOUT_SECONDS
from tests.page_server import RecordingServer as _Server
from tests.page_server import Route
from tests.page_server import png as _png

pytestmark = pytest.mark.usefixtures("both_apis")


@pytest.fixture
def server() -> Iterator[_Server]:
    with _Server() as page_server:
        yield page_server


@pytest.fixture
def other() -> Iterator[_Server]:
    with _Server() as other_server:
        yield other_server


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
    return session._open_page(url, timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _value(lines: list[tuple[str, str]], name: str) -> str | None:
    return next((value for line_name, value in lines if line_name.lower() == name.lower()), None)


# What a script reads of an image once its load or error has fired, or at once if it has.
_SETTLED = """
(image => new Promise(resolve => {
  const read = event => resolve({event, complete: image.complete, currentSrc: image.currentSrc,
                                  naturalWidth: image.naturalWidth, naturalHeight: image.naturalHeight,
                                  width: image.width, height: image.height});
  if (image.complete) {
    read('none');
  } else {
    image.addEventListener('load', () => read('load'));
    image.addEventListener('error', () => read('error'));
  }
}))
"""


def _settled(page: Page, image: str) -> dict[str, Any]:
    """Return what a script reads of the image that the expression `image` gives, once it has loaded or failed."""
    result = page.evaluate(f"{_SETTLED}({image})", timeout=_TIMEOUT_SECONDS)
    assert isinstance(result, dict)
    return cast(dict[str, Any], result)


def test_an_img_in_the_markup_is_fetched_as_a_callers_image_request_and_reads_its_size(
    session: mitto.Session, server: _Server
) -> None:
    image_url = server.image("/cat.png", _png(3, 2))
    url = server.page("/", '<img id="cat" src="cat.png">')

    with _open_page(session, url) as page:
        settled = _settled(page, "document.getElementById('cat')")

    assert settled == {
        "event": "none",
        "complete": True,
        "currentSrc": image_url,
        "naturalWidth": 3,
        "naturalHeight": 2,
        "width": 3,
        "height": 2,
    }
    # The page's request goes as the caller's image request from the page goes.
    session.get(image_url, kind="image", initiator=url)
    page_lines, caller_lines = server.headers_of("/cat.png")
    assert page_lines == caller_lines
    assert _value(page_lines, "Sec-Fetch-Dest") == "image"
    assert _value(page_lines, "Sec-Fetch-Mode") == "no-cors"


def test_the_window_load_event_waits_for_an_image(session: mitto.Session, server: _Server) -> None:
    hold = threading.Event()
    server.image("/slow.png", _png(1, 1))
    server.routes["/slow.png"].hold = hold
    url = server.page(
        "/",
        "<script>window.order = []; addEventListener('load', () => order.push('window'));</script>"
        "<img src='slow.png' onload=\"order.push('img')\">",
    )

    # Opening the Page waits for its load event, so the image comes later, from here.
    def answer_later() -> None:
        server.wait_for_path("/slow.png")
        time.sleep(0.5)
        hold.set()

    answerer = threading.Thread(target=answer_later)
    answerer.start()
    try:
        with _open_page(session, url) as page:
            order = page.evaluate("order", timeout=_TIMEOUT_SECONDS)
    finally:
        hold.set()
        answerer.join()

    assert order == ["img", "window"]


def test_new_image_loads_without_being_inserted_and_one_url_is_fetched_once(
    session: mitto.Session, server: _Server
) -> None:
    server.image("/one.png", _png(4, 4))
    url = server.page("/", "<img src='one.png'><img src='one.png'>")

    with _open_page(session, url) as page:
        settled = _settled(page, "Object.assign(new Image(), {src: 'one.png'})")
        images = page.evaluate("[...document.images].map(image => image.complete)", timeout=_TIMEOUT_SECONDS)

    assert settled["naturalWidth"] == 4
    assert images == [True, True]
    # The document's resource of the URL serves each img, as Blink's list of available images does.
    assert server.paths().count("/one.png") == 1


def test_an_image_ignores_its_status_and_fails_only_when_no_decoder_reads_it(
    session: mitto.Session, server: _Server
) -> None:
    server.image("/missing.png", _png(2, 5), status=404)
    url = server.page("/", "<p>status</p>")

    with _open_page(session, url) as page:
        found = _settled(page, "Object.assign(new Image(), {src: 'missing.png'})")
        broken = _settled(page, "Object.assign(new Image(), {src: 'none.png'})")
        empty = page.evaluate(
            "new Promise(resolve => { const image = new Image(); image.onerror = () => resolve('error');"
            " image.src = ''; setTimeout(() => resolve('nothing'), 2000); })",
            timeout=_TIMEOUT_SECONDS,
        )

    assert (found["event"], found["naturalWidth"], found["naturalHeight"]) == ("load", 2, 5)
    assert broken["event"] == "error"
    assert broken["complete"] is True
    assert broken["currentSrc"] == server.url("/none.png")
    assert (broken["naturalWidth"], broken["width"]) == (0, 0)
    # A src of nothing is no URL, and fires error.
    assert empty == "error"


def test_srcset_density_divides_the_natural_size(session: mitto.Session, server: _Server) -> None:
    server.image("/wide.png", _png(40, 20))
    url = server.page("/", "<img id='dense' srcset='wide.png 2x'>")

    with _open_page(session, url) as page:
        settled = _settled(page, "document.getElementById('dense')")

    assert (settled["currentSrc"], settled["naturalWidth"], settled["naturalHeight"]) == (
        server.url("/wide.png"),
        20,
        10,
    )
    # width and height are those of its box, which the density divides too.
    assert (settled["width"], settled["height"]) == (20, 10)


def test_a_picture_takes_the_first_source_that_matches_and_that_a_decoder_takes(
    session: mitto.Session, server: _Server
) -> None:
    for name in ("never", "unknown", "chosen", "fallback"):
        server.image(f"/{name}.png", _png(1, 1))
    url = server.page(
        "/",
        "<picture id='picture'>"
        "<source srcset='never.png' media='not all'>"
        "<source srcset='unknown.png' type='image/x-unknown'>"
        "<source srcset='chosen.png' media='(min-width: 0px)' type='image/png'>"
        "<img src='fallback.png'>"
        "</picture>",
    )

    with _open_page(session, url) as page:
        settled = _settled(page, "document.querySelector('#picture img')")

    assert settled["currentSrc"] == server.url("/chosen.png")
    assert "/chosen.png" in server.paths()
    for name in ("never", "unknown", "fallback"):
        assert f"/{name}.png" not in server.paths()


def test_an_svg_image_has_the_natural_size_its_root_gives_and_decode_settles(
    session: mitto.Session, server: _Server
) -> None:
    url = server.page("/", "<p>svg</p>")
    svg = "data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' {}></svg>"

    with _open_page(session, url) as page:
        sized = _settled(page, f'Object.assign(new Image(), {{src: "{svg.format("width='60' height='30'")}"}})')
        ratio = _settled(page, f'Object.assign(new Image(), {{src: "{svg.format("viewBox='0 0 10 10'")}"}})')
        unsized = _settled(page, f'Object.assign(new Image(), {{src: "{svg.format("")}"}})')
        negative = _settled(page, f'Object.assign(new Image(), {{src: "{svg.format("width='-5'")}"}})')
        decoded = page.evaluate(
            f'Object.assign(new Image(), {{src: "{svg.format("")}"}}).decode().then(() => "decoded")',
            timeout=_TIMEOUT_SECONDS,
        )
        refused = page.evaluate(
            'Object.assign(new Image(), {src: "data:image/svg+xml,<svg></svg>"}).decode()'
            ".then(() => 'decoded', error => `${error.name}: ${error.message}`)",
            timeout=_TIMEOUT_SECONDS,
        )

    assert (sized["naturalWidth"], sized["naturalHeight"]) == (60, 30)
    # A ratio alone fits the default object size, 300 by 150.
    assert (ratio["naturalWidth"], ratio["naturalHeight"]) == (150, 150)
    assert (unsized["naturalWidth"], unsized["naturalHeight"]) == (300, 150)
    # A negative length is a natural size of 0, as Chrome clamps it, not none.
    assert (negative["naturalWidth"], negative["naturalHeight"]) == (0, 150)
    assert decoded == "decoded"
    # An svg root outside SVG's namespace is no image.
    assert refused == "EncodingError: The source image cannot be decoded."


# An SVG image element made by script, with its href set in one way or another, and what decode() gives of it.
_SVG_IMAGES = """
(() => {
  const image = attributes => {
    const element = document.createElementNS('http://www.w3.org/2000/svg', 'image');
    for (const [name, value] of Object.entries(attributes)) {
      if (name === 'xlink') {
        element.setAttributeNS('http://www.w3.org/1999/xlink', 'xlink:href', value);
      } else {
        element.setAttribute(name, value);
      }
    }
    return element;
  };
  const settle = promise => promise.then(value => `resolved ${value}`, error => `${error.name}: ${error.message}`);
  const events = [];
  const listened = image({href: 'listened.png'});
  listened.addEventListener('load', () => events.push('load'));
  const failed = image({href: 'none.txt'});
  failed.addEventListener('error', () => events.push('error'));
  image({}).href.baseVal = 'base-val.png';
  return Promise.all([settle(image({href: 'href.png'}).decode()), settle(image({xlink: 'xlink.png'}).decode()),
                      settle(image({href: 'none.txt'}).decode()), settle(image({}).decode())])
    .then(decodes => new Promise(resolve => setTimeout(() => resolve({decodes, events}), 500)));
})()
"""


def test_an_svg_image_loads_its_href_in_a_document_or_out_of_one(session: mitto.Session, server: _Server) -> None:
    for name in ["markup", "inner", "listened", "href", "xlink", "base-val"]:
        server.image(f"/{name}.png", _png(3, 2))
    server.route("/none.txt", b"no image", "text/plain")
    url = server.page(
        "/",
        "<script>window.order = []; addEventListener('load', () => order.push('window'));</script>"
        "<svg><image href='markup.png' onload=\"order.push('image')\"/></svg>"
        "<svg><svg onload=\"order.push('inner svg')\"><image href='inner.png'/></svg></svg>",
    )

    with _open_page(session, url) as page:
        order = page.evaluate("order", timeout=_TIMEOUT_SECONDS)
        settled = page.evaluate(_SVG_IMAGES, timeout=_TIMEOUT_SECONDS)

    # SVG's load event fires at an image once it has loaded, and at an svg inside another that holds it, each in the
    # order their images end, before the window's, which waits for them.
    assert sorted(order[:-1]) == ["image", "inner svg"]
    assert order[-1] == "window"
    # Its href loads as soon as it is set, as an img's src does, by setAttribute() or through href.baseVal.
    for name in ["listened", "href", "xlink", "base-val"]:
        assert server.wait_for_path(f"/{name}.png")
    # Each fires its own event, in the order their loads end.
    assert sorted(settled["events"]) == ["error", "load"]
    cannot_decode = "EncodingError: The source image cannot be decoded."
    assert settled["decodes"] == ["resolved undefined", "resolved undefined", cannot_decode, cannot_decode]
    # It goes as a caller's image request from the page goes.
    session.get(server.url("/markup.png"), kind="image", initiator=url)
    page_lines, caller_lines = server.headers_of("/markup.png")
    assert page_lines == caller_lines


def test_an_img_whose_url_does_not_resolve_gives_its_source_as_current_src(
    session: mitto.Session, server: _Server
) -> None:
    server.image("/red.png", _png(1, 1))
    url = server.page(
        "/",
        "<img src='//['><img srcset='//['><img srcset='//[' src='red.png'><img srcset='//[, red.png'>",
    )

    with _open_page(session, url) as page:
        images = page.evaluate(
            "[...document.images].map(image => [image.currentSrc, image.complete])", timeout=_TIMEOUT_SECONDS
        )
        # The same source again fails again.
        errors = page.evaluate(
            "new Promise(resolve => { const image = new Image(); image.src = '//[';"
            " setTimeout(() => { let errors = 0; image.onerror = () => errors++; image.src = '//[';"
            " setTimeout(() => resolve(errors), 500); }, 100); })",
            timeout=_TIMEOUT_SECONDS,
        )

    # Blink's KURL keeps the text of a URL that does not resolve, which the fetcher blocks, so currentSrc gives it.
    assert images == [["//[", True]] * 4
    assert errors == 1
    assert "/red.png" not in server.paths()


def test_an_svg_image_in_utf_16_has_the_natural_size_its_root_gives(session: mitto.Session, server: _Server) -> None:
    root = "<svg xmlns='http://www.w3.org/2000/svg' width='40' height='20'></svg>"
    declared = "<?xml version='1.0' encoding='UTF-16BE'?>" + root
    server.route("/le.svg", b"\xff\xfe" + root.encode("utf-16-le"), "image/svg+xml")
    server.route("/be.svg", declared.encode("utf-16-be"), "image/svg+xml")
    url = server.page("/", "<p>svg</p>")

    with _open_page(session, url) as page:
        marked = _settled(page, "Object.assign(new Image(), {src: 'le.svg'})")
        declared_only = _settled(page, "Object.assign(new Image(), {src: 'be.svg'})")

    # A byte order mark, or the declaration's first characters, give the encoding away, as libxml finds it.
    for settled in (marked, declared_only):
        assert (settled["event"], settled["naturalWidth"], settled["naturalHeight"]) == ("load", 40, 20)


def test_a_decode_dispatched_for_an_image_rejects_when_its_source_changes(
    session: mitto.Session, server: _Server
) -> None:
    server.image("/one.png", _png(2, 2))
    server.image("/two.png", _png(3, 3))
    url = server.page("/", "<p>decode</p>")

    with _open_page(session, url) as page:
        outcome = page.evaluate(
            """(async () => {
              const image = new Image();
              image.src = 'one.png';
              await image.decode();
              const decoding = image.decode();
              // The decode's microtask runs first, and dispatches it for the loaded image.
              await Promise.resolve();
              image.src = 'two.png';
              return decoding.then(() => 'resolved', error => error.name);
            })()""",
            timeout=_TIMEOUT_SECONDS,
        )

    # As Blink keeps a dispatched request until its decode ends, a source change before then rejects it.
    assert outcome == "EncodingError"


def test_a_copy_of_an_image_loads_its_source(session: mitto.Session, server: _Server) -> None:
    server.image("/cat.png", _png(5, 4))
    url = server.page("/", '<img id="cat" src="cat.png">')

    with _open_page(session, url) as page:
        cloned = _settled(page, "document.getElementById('cat').cloneNode()")
        imported = _settled(page, "document.importNode(document.getElementById('cat'))")

    # A copy's attributes change as they would be set, so it selects its source and loads it.
    for settled in (cloned, imported):
        assert (settled["naturalWidth"], settled["naturalHeight"]) == (5, 4)


def test_crossorigin_and_referrerpolicy_change_an_images_request(
    session: mitto.Session, server: _Server, other: _Server
) -> None:
    other.image("/open.png", _png(1, 1), headers=[("Access-Control-Allow-Origin", "*")])
    other.image("/closed.png", _png(1, 1))
    server.image("/private.png", _png(1, 1))
    url = server.page("/", "<p>requests</p>")

    with _open_page(session, url) as page:
        opened = _settled(
            page, f"Object.assign(new Image(), {{crossOrigin: 'anonymous', src: '{other.url('/open.png')}'}})"
        )
        closed = _settled(
            page, f"Object.assign(new Image(), {{crossOrigin: 'anonymous', src: '{other.url('/closed.png')}'}})"
        )
        private = _settled(page, "Object.assign(new Image(), {referrerPolicy: 'no-referrer', src: 'private.png'})")

    assert opened["event"] == "load"
    # One that fails the CORS check is broken.
    assert closed["event"] == "error"
    assert private["event"] == "load"
    (open_lines,) = other.headers_of("/open.png")
    assert _value(open_lines, "Sec-Fetch-Mode") == "cors"
    assert _value(open_lines, "Origin") == server.origin
    (private_lines,) = server.headers_of("/private.png")
    assert _value(private_lines, "Referer") is None


# The errors that an image fires once its picture has picked its source, the URL that it is called with, and once it has
# picked the same one again, which waits for as many as it is called with, 10 seconds at most.
PICKED_AGAIN = """
(async (url, expected) => {
  const pause = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  const failed = async (count) => { for (let i = 0; errors < count && i < 1000; ++i) await pause(10); };
  const picture = document.createElement('picture');
  const source = Object.assign(document.createElement('source'), {srcset: url});
  const image = Object.assign(new Image(), {crossOrigin: 'anonymous'});
  let errors = 0;
  image.onerror = () => { ++errors; };
  picture.append(source, image);
  document.body.append(picture);
  await failed(1);
  const first = errors;
  source.media = 'all';
  await failed(expected);
  await pause(500);
  return [first, errors, image.currentSrc === url];
})
"""


def test_a_picture_picks_an_image_again_whose_cors_check_failed_after_a_redirect(
    session: mitto.Session, server: _Server, other: _Server
) -> None:
    """What failed is the URL that the last redirect led to, so a source of another URL loads again.

    The expected values are those of headless Chrome 157.0.8103.79.
    """
    closed_url = other.image("/closed.png", _png(1, 1))
    server.routes["/redirect.png"] = Route(status=302, headers=[("Location", closed_url)])
    url = server.page("/", "<p>picked again</p>")

    with _open_page(session, url) as page:
        closed = page.evaluate(f"{PICKED_AGAIN}('{closed_url}', 1)", timeout=_TIMEOUT_SECONDS)
        redirected = page.evaluate(f"{PICKED_AGAIN}('{server.url('/redirect.png')}', 2)", timeout=_TIMEOUT_SECONDS)

    assert closed == [1, 1, True]
    assert redirected == [1, 2, True]
    assert server.paths().count("/redirect.png") == 2


def test_a_lazy_image_loads_at_the_next_rendering_opportunity_once_in_the_document(
    session: mitto.Session, server: _Server
) -> None:
    # The frame finds that the image is near the viewport. One out of the document never is.
    server.image("/lazy.png", _png(2, 2))
    server.image("/away.png", _png(2, 2))
    url = server.page("/", "<p>lazy</p>")

    with _open_page(session, url) as page:
        result = page.evaluate(
            """(async () => {
              const away = Object.assign(new Image(), {loading: 'lazy', src: 'away.png'});
              const image = Object.assign(new Image(), {loading: 'lazy', src: 'lazy.png'});
              document.body.append(image);
              const waiting = [image.complete, image.currentSrc];
              await new Promise(resolve => { image.onload = resolve; });
              await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
              return [waiting, image.complete, image.naturalWidth, away.complete];
            })()""",
            timeout=_TIMEOUT_SECONDS,
        )

    assert result == [[False, ""], True, 2, False]
    assert "/away.png" not in server.paths()


def test_a_lazy_images_request_keeps_the_referrer_policy_it_waited_with(
    session: mitto.Session, server: _Server
) -> None:
    # Blink makes the resource of a lazy image as it starts to wait, and uses it again after the change, so that Chrome
    # fails image-loading-lazy-referrerpolicy-change.sub.html of the web platform tests.
    server.image("/lazy.png", _png(1, 1))
    url = server.page("/", "<div style='height: 1000vh'></div>")

    with _open_page(session, url) as page:
        page.evaluate(
            """(async () => {
              const image = new Image();
              Object.assign(image, {loading: 'lazy', referrerPolicy: 'no-referrer', src: 'lazy.png'});
              document.body.append(image);
              const loads = new Promise(resolve => { image.onload = resolve; });
              for (let i = 0; i < 3; ++i) await new Promise(resolve => requestAnimationFrame(resolve));
              image.referrerPolicy = 'unsafe-url';
              image.scrollIntoView();
              await loads;
            })()""",
            timeout=_TIMEOUT_SECONDS,
        )

    (lines,) = server.headers_of("/lazy.png")
    assert _value(lines, "Referer") is None


def test_decode_of_an_image_that_its_document_has_settles_after_it_goes_into_a_picture(
    session: mitto.Session, server: _Server
) -> None:
    # The img takes the document's resource again when it goes into the picture, and hears of its end once, as Blink's
    # counted observers do.
    server.image("/cached.png", _png(1, 1))
    url = server.page("/", "<picture id='picture'></picture>")

    with _open_page(session, url) as page:
        outcome = page.evaluate(
            """(async () => {
              await new Promise(resolve => { Object.assign(new Image(), {onload: resolve, src: 'cached.png'}); });
              const image = Object.assign(new Image(), {src: 'cached.png'});
              const decoded = image.decode().then(() => 'resolved', error => error.name);
              document.getElementById('picture').append(image);
              return decoded;
            })()""",
            timeout=_TIMEOUT_SECONDS,
        )

    assert outcome == "resolved"


def test_a_video_loads_its_poster_as_an_image_and_takes_its_size(session: mitto.Session, server: _Server) -> None:
    for name, size in (("/markup.png", 40), ("/set.png", 30), ("/lazy.png", 20)):
        server.image(name, _png(size, size // 2))
    url = server.page("/", "<body><video id=markup poster=markup.png></video>")

    with _open_page(session, url) as page:
        # A poster fires no event of its own, so the script waits for the boxes.
        result = page.evaluate(
            """(async () => {
              const events = [];
              const sizes = {};
              const size = (video) => `${video.offsetWidth}x${video.offsetHeight}`;
              const settled = async (name, video) => {
                for (let i = 0; i < 200 && ['0x0', '300x150'].includes(size(video)); ++i) {
                  await new Promise((resolve) => setTimeout(resolve, 20));
                }
                sizes[name] = size(video);
              };
              const make = (attributes) => {
                const video = document.createElement('video');
                for (const type of ['load', 'error']) video.addEventListener(type, () => events.push(type));
                document.body.append(Object.assign(video, attributes));
                return video;
              };
              sizes.none = size(make({}));
              await settled('markup', document.getElementById('markup'));
              await settled('set', make({poster: 'set.png'}));
              await settled('lazy', make({poster: 'lazy.png', loading: 'lazy'}));
              const failed = make({poster: 'missing.png'});
              await new Promise((resolve) => setTimeout(resolve, 0));
              for (let i = 0; i < 200 && size(failed) === '0x0'; ++i) {
                await new Promise((resolve) => setTimeout(resolve, 20));
              }
              sizes.failed = size(failed);
              const entries = performance.getEntriesByType('resource');
              const types = Object.fromEntries(entries.map((e) => [new URL(e.name).pathname, e.initiatorType]));
              // The document's own, which comes once it has loaded.
              delete types['/favicon.ico'];
              return {events, sizes, types};
            })()""",
            timeout=_TIMEOUT_SECONDS,
        )

    assert result == {
        "events": [],
        "sizes": {
            "none": "300x150",
            "markup": "40x20",
            "set": "30x15",
            "lazy": "20x10",
            "failed": "300x150",
        },
        "types": {"/markup.png": "video", "/set.png": "video", "/lazy.png": "video", "/missing.png": "video"},
    }
    lines = server.headers_of("/set.png")[0]
    assert _value(lines, "Sec-Fetch-Dest") == "image"
    assert _value(lines, "Sec-Fetch-Mode") == "no-cors"


def test_a_lazy_image_does_not_hold_the_window_load_event_back(session: mitto.Session, server: _Server) -> None:
    hold = threading.Event()
    server.image("/later.png", _png(1, 1))
    server.routes["/later.png"].hold = hold
    url = server.page("/", "<img id='later' loading='lazy' src='later.png'>")

    try:
        # Opening the Page waits for its load event, which the lazy image's fetch does not hold back.
        with _open_page(session, url) as page:
            assert server.wait_for_path("/later.png")
            waiting = page.evaluate("document.getElementById('later').complete", timeout=_TIMEOUT_SECONDS)
            hold.set()
            settled = _settled(page, "document.getElementById('later')")
    finally:
        hold.set()

    assert waiting is False
    assert settled["naturalWidth"] == 1


def test_an_image_that_lets_its_load_go_no_longer_holds_the_window_load_event_back(
    session: mitto.Session, server: _Server
) -> None:
    # The fetch that no img uses any more is cancelled, as Blink's is once its last client goes.
    hold = threading.Event()
    server.image("/never.png", _png(1, 1))
    server.routes["/never.png"].hold = hold
    url = server.page("/", "<img id='gone' src='never.png'><script>document.getElementById('gone').src = '';</script>")

    try:
        with _open_page(session, url) as page:
            complete = page.evaluate("document.getElementById('gone').complete", timeout=_TIMEOUT_SECONDS)
    finally:
        hold.set()

    assert complete is True


@pytest.mark.usefixtures("exposed_gc")
def test_an_image_that_loads_in_a_page_outlives_the_frame_that_it_came_from(
    session: mitto.Session, server: _Server
) -> None:
    # Blink's HasPendingActivity() keeps an image that loads while the window of its document is there, whichever other
    # windows it loaded in before. Nothing else holds this one once its request has gone out.
    hold = threading.Event()
    server.image("/first.png", _png(1, 1))
    server.image("/second.png", _png(2, 2))
    server.routes["/second.png"].hold = hold
    url = server.page("/", "<iframe></iframe>")

    try:
        with _open_page(session, url) as page:
            page.evaluate(
                """(() => {
                  const image = new (document.querySelector('iframe').contentWindow.Image)();
                  image.src = 'first.png';
                  document.adoptNode(image);
                  window.loaded = new Promise(resolve => { image.onload = () => resolve('load'); });
                  image.src = '/second.png';
                  window.references = [new WeakRef(image), new WeakRef({})];
                })()"""
            )
            assert server.wait_for_path("/second.png")
            are_there = page.evaluate(
                """(async () => {
                  document.querySelector('iframe').remove();
                  for (let i = 0; i < 5; ++i) {
                    await new Promise(resolve => setTimeout(resolve));
                    gc();
                  }
                  return references.map(reference => reference.deref() !== undefined);
                })()""",
                timeout=_TIMEOUT_SECONDS,
            )
            # The second shows that the collector ran.
            assert are_there == [True, False]
            hold.set()
            assert page.evaluate("loaded", timeout=_TIMEOUT_SECONDS) == "load"
    finally:
        hold.set()


@pytest.mark.usefixtures("exposed_gc")
def test_an_image_that_loads_in_a_frames_document_goes_with_the_frame(session: mitto.Session, server: _Server) -> None:
    # One that has always been in the frame's document, and one that came back to it after a load in the page's. Each
    # stays while it loads, until the frame goes.
    hold = threading.Event()
    for path in ("/own.png", "/page.png", "/back.png"):
        server.image(path, _png(1, 1))
        server.routes[path].hold = hold
    url = server.page("/", "<iframe></iframe>")

    try:
        with _open_page(session, url) as page:
            while_loading, afterwards = page.evaluate(
                """(async () => {
                  const tick = () => new Promise(resolve => setTimeout(resolve));
                  const frame = document.querySelector('iframe');
                  const references = await (async () => {
                    const own = new frame.contentWindow.Image();
                    const back = new frame.contentWindow.Image();
                    own.src = back.src = location.origin + '/own.png';
                    document.adoptNode(back);
                    back.src = '/page.png';
                    await tick();
                    frame.contentDocument.adoptNode(back);
                    back.src = location.origin + '/back.png';
                    await tick();
                    return [own, back].map(image => new WeakRef(image));
                  })();
                  const areThere = async () => {
                    for (let i = 0; i < 5; ++i) {
                      await tick();
                      gc();
                    }
                    return references.map(reference => reference.deref() !== undefined);
                  };
                  const whileLoading = await areThere();
                  frame.remove();
                  return [whileLoading, await areThere()];
                })()""",
                timeout=_TIMEOUT_SECONDS,
            )
    finally:
        hold.set()

    assert while_loading == [True, True]
    assert afterwards == [False, False]


@pytest.mark.usefixtures("exposed_gc")
def test_an_element_that_leaves_a_frame_hears_what_chrome_tells_it_and_then_goes(
    session: mitto.Session, server: _Server
) -> None:
    # An error event of an input, and decode() of an image that has loaded and of one that loads, as the frame goes in
    # the same turn, and decode() of one that loads as the frame stays. Chrome 157 fires the error, settles no promise
    # of the frame once it has gone, not one of the page's own decode() either, and rejects the last, as its load has
    # ended. Nothing keeps any of them.
    hold = threading.Event()
    server.image("/image.png", _png(1, 1))
    server.image("/held.png", _png(1, 1))
    server.routes["/held.png"].hold = hold
    url = server.page("/", "")

    try:
        with _open_page(session, url) as page:
            heard, are_there = page.evaluate(
                """(async () => {
                  const tick = () => new Promise(resolve => setTimeout(resolve));
                  const newFrame = () => document.body.appendChild(document.createElement('iframe'));
                  const heard = {};
                  const waitForAnError = async name => {
                    const frame = newFrame();
                    const input = frame.contentDocument.createElement('input');
                    input.type = 'image';
                    input.onerror = () => { heard[name] = 'error'; };
                    input.setAttribute('src', '');
                    await null;
                    document.adoptNode(input);
                    frame.remove();
                    return new WeakRef(input);
                  };
                  const waitForADecode = async (name, path, frameGoes) => {
                    const frame = newFrame();
                    const image = new frame.contentWindow.Image();
                    image.src = location.origin + path;
                    if (path === '/image.png') {
                      await new Promise(resolve => { image.onload = resolve; });
                      image.onload = null;
                    }
                    await tick();
                    HTMLImageElement.prototype.decode.call(image).then(
                      () => { heard[name] = 'decoded'; }, error => { heard[name] = error.name; });
                    await null;
                    document.adoptNode(image);
                    // With its source it would load again.
                    image.removeAttribute('src');
                    if (frameGoes) frame.remove();
                    return new WeakRef(image);
                  };
                  const references = [
                    await waitForAnError('error'),
                    await waitForADecode('loaded', '/image.png', true),
                    await waitForADecode('loading', '/held.png', true),
                    await waitForADecode('loading in a frame that stays', '/held.png', false),
                  ];
                  for (let i = 0; i < 5; ++i) {
                    await tick();
                    gc();
                  }
                  return [heard, references.map(reference => reference.deref() !== undefined)];
                })()""",
                timeout=_TIMEOUT_SECONDS,
            )
    finally:
        hold.set()

    assert heard == {"error": "error", "loading in a frame that stays": "EncodingError"}
    assert are_there == [False, False, False, False]


def test_a_decode_goes_by_the_realm_of_its_image_and_by_the_source_as_the_frame_goes(
    session: mitto.Session, server: _Server
) -> None:
    # decode() of an image of a frame that has gone rejects, though the image has loaded in the page's document. One of
    # the page's own image, which waits as the image comes back from a frame that goes, rejects with a new source and
    # resolves without a change of it.
    # Chrome's memory cache does not keep this one, which would reject the last.
    server.image("/image.png", _png(1, 1), headers=[("Cache-Control", "no-store")])
    server.image("/other.png", _png(1, 1))
    # The page's document has this one, so an image of its URL that comes back would take it at once.
    server.image("/first.png", _png(1, 1))
    url = server.page("/", "")

    with _open_page(session, url) as page:
        settled = page.evaluate(
            """(async () => {
              const newFrame = () => document.body.appendChild(document.createElement('iframe'));
              const load = (image, path) => new Promise(resolve => {
                image.onload = resolve;
                image.src = location.origin + path;
              });
              const settle = promise => promise.then(() => 'decoded', error => `${error.name}: ${error.message}`);

              const frame = newFrame();
              const ofTheFrame = new frame.contentWindow.Image();
              document.adoptNode(ofTheFrame);
              await load(ofTheFrame, '/first.png');
              frame.remove();

              const comeBack = async change => {
                const frame = newFrame();
                const image = new Image();
                frame.contentDocument.adoptNode(image);
                await load(image, '/image.png');
                const settled = settle(image.decode());
                await null;
                document.adoptNode(image);
                change(image);
                frame.remove();
                return settled;
              };
              return [
                await settle(ofTheFrame.decode()),
                await comeBack(image => { image.src = '/other.png'; }),
                await comeBack(image => { image.removeAttribute('src'); }),
              ];
            })()""",
            timeout=_TIMEOUT_SECONDS,
        )

    cannot_decode = "The source image cannot be decoded."
    assert settled == [
        f"EncodingError: Failed to execute 'decode' on 'HTMLImageElement': {cannot_decode}",
        f"EncodingError: {cannot_decode}",
        "decoded",
    ]


@pytest.mark.usefixtures("exposed_gc")
def test_a_move_rejects_each_decode_that_waits_for_a_load(session: mitto.Session, server: _Server) -> None:
    # Also one of a load that another image began, for a URL with another fragment, one of a lazy image off screen
    # whose resource another image has loaded, one of the turn of the move, and one where the wider document picks
    # another candidate of srcset. The first three get no image after the move, so nothing else would settle them.
    hold = threading.Event()
    server.image("/lazy.png", _png(1, 1))
    for path in ("/held.png", "/wide.png"):
        server.image(path, _png(1, 1))
        server.routes[path].hold = hold
    url = server.page("/", "")

    try:
        with _open_page(session, url) as page:
            waited, heard, are_there = page.evaluate(
                """(async () => {
                  const tick = () => new Promise(resolve => setTimeout(resolve));
                  const held = location.origin + '/held.png';
                  const waited = {};
                  const heard = {};
                  const move = async (name, {source, sameTurn, next}) => {
                    const frame = document.body.appendChild(document.createElement('iframe'));
                    const image = new frame.contentWindow.Image();
                    await source(image, frame);
                    await tick();
                    waited[name] = !image.complete;
                    HTMLImageElement.prototype.decode.call(image).then(
                      () => { heard[name] = 'decoded'; }, error => { heard[name] = error.name; });
                    if (!sameTurn) await null;
                    document.adoptNode(image);
                    if (next) next(image);
                    return new WeakRef(image);
                  };
                  const dropSource = image => { image.removeAttribute('src'); };
                  const references = [
                    await move('fragment', {next: dropSource, source: (image, frame) => {
                      const first = new frame.contentWindow.Image();
                      first.src = held + '#first';
                      image.src = held + '#second';
                    }}),
                    await move('lazy', {next: dropSource, source: (image, frame) => {
                      image.style.display = 'none';
                      image.loading = 'lazy';
                      frame.contentDocument.body.append(image);
                      image.src = location.origin + '/lazy.png';
                      return new Promise(resolve => setTimeout(() => {
                        const other = new frame.contentWindow.Image();
                        other.onload = resolve;
                        other.src = image.src;
                      }));
                    }}),
                    await move('no URL', {
                      sameTurn: true, source: image => { image.src = held; }, next: image => { image.src = '//['; }}),
                    await move('same turn', {sameTurn: true, source: image => { image.src = held; }}),
                    await move('srcset', {source: image => {
                      image.sizes = '100vw';
                      image.srcset = `${held} 700w, ${location.origin}/wide.png 4000w`;
                    }}),
                  ];
                  for (let i = 0; i < 5; ++i) {
                    await tick();
                    gc();
                  }
                  return [waited, heard, references.slice(0, 3).map(reference => reference.deref() !== undefined)];
                })()""",
                timeout=_TIMEOUT_SECONDS,
            )
    finally:
        hold.set()

    names = ("fragment", "lazy", "no URL", "same turn", "srcset")
    assert waited == dict.fromkeys(names, True)
    assert heard == dict.fromkeys(names, "EncodingError")
    assert are_there == [False, False, False]


@pytest.mark.parametrize("frame_goes", [False, True])
def test_an_image_of_a_frame_loads_for_the_document_that_it_is_in(
    session: mitto.Session, server: _Server, frame_goes: bool
) -> None:
    # The setter is the frame's, but the request, with its entry in the Performance Timeline, is the page's, as in Chrome
    # 157. So the image loads though the frame has gone.
    server.image("/image.png", _png(1, 1))
    url = server.page("/", "")

    with _open_page(session, url) as page:
        heard, entries = page.evaluate(
            f"""(async () => {{
              const frame = document.body.appendChild(document.createElement('iframe'));
              const timelines = [performance, frame.contentWindow.performance];
              const image = new frame.contentWindow.Image();
              document.adoptNode(image);
              if ({str(frame_goes).lower()}) frame.remove();
              const heard = await new Promise(resolve => {{
                for (const type of ['load', 'error']) image.addEventListener(type, () => resolve(type));
                setTimeout(resolve, 5000, 'nothing');
                image.src = location.origin + '/image.png';
              }});
              return [heard, timelines.map(
                timeline => timeline.getEntriesByType('resource').filter(entry => entry.initiatorType === 'img').length)];
            }})()""",
            timeout=_TIMEOUT_SECONDS,
        )

    assert heard == "load"
    assert entries == [1, 0]


def test_a_revoked_blob_url_loads_no_more_for_another_image(session: mitto.Session, server: _Server) -> None:
    # As in Chrome 157, whose revokeObjectURL() drops the URL from the memory cache: the first image loads, and
    # another of the URL once it is revoked fails, where the document's resource would have served it.
    url = server.page("/", "<p>blob</p>")
    png = base64.b64encode(_png(1, 1)).decode()

    with _open_page(session, url) as page:
        page.evaluate(
            f"window.blobUrl = URL.createObjectURL(new Blob([Uint8Array.from(atob('{png}'), c => c.charCodeAt(0))],"
            " {type: 'image/png'})); null"
        )
        first = _settled(page, "Object.assign(new Image(), {src: blobUrl})")
        page.evaluate("URL.revokeObjectURL(blobUrl); null")
        second = _settled(page, "Object.assign(new Image(), {src: blobUrl})")

    assert (first["event"], second["event"]) == ("load", "error")
