"""Tests of what a Page's SVG elements load besides an SVG image: the image of an feImage, through Session._open_page()
and AsyncSession._open_page(), which stay private until M10.

A local server stands for the page's origin and records each request. Where a caller can ask for the same request, the
lines that the Page sent are checked against the caller's, as the Session's Request Kinds make both. What Chrome 157
does was recorded from Chrome for Testing 157.0.8103.79. Each test needs a native library with the Page program beside
it.
"""

import threading
import time
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS as _TIMEOUT_SECONDS
from tests.page_server import RecordingServer as _Server
from tests.page_server import png as _png
from tests.page_server import without_favicon as _without_favicon

pytestmark = pytest.mark.usefixtures("both_apis")

# A filter for the feImage elements that a test makes, which a shape uses, as a page that draws one has it.
_FILTER = "<svg width='1' height='1'><filter id='f'>{}</filter><rect width='1' height='1' filter='url(#f)'/></svg>"

# What a test's script makes feImage elements with: fe(href) is one with that href, or with none for null.
_MAKE = """
window.svg = 'http://www.w3.org/2000/svg';
window.filter = document.getElementById('f');
window.fe = href => {
  const element = document.createElementNS(svg, 'feImage');
  if (href !== null) element.setAttribute('href', href);
  return element;
};
"""


@pytest.fixture
def server() -> Iterator[_Server]:
    with _Server() as page_server:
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
    return session._open_page(url, timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _value(lines: list[tuple[str, str]], name: str) -> str | None:
    return next((value for line_name, value in lines if line_name.lower() == name.lower()), None)


def _images(server: _Server, *names: str) -> None:
    for name in names:
        server.image(f"/{name}.png", _png(1, 1))


def _wait_for_count(server: _Server, path: str, count: int) -> bool:
    with server.requested:
        return server.requested.wait_for(
            lambda: sum(requested == path for requested, _ in server.requests) >= count, _TIMEOUT_SECONDS
        )


def _run(page: Page, script: str) -> Any:
    return page.evaluate(f"(() => {{ {_MAKE} {script} }})()", timeout=_TIMEOUT_SECONDS)


def test_an_fe_image_in_the_markup_is_fetched_as_a_callers_image_request(
    session: mitto.Session, server: _Server
) -> None:
    image_url = server.image("/cat.png", _png(3, 2))
    url = server.page("/", _FILTER.format("<feImage href='cat.png'/>"))

    with _open_page(session, url):
        pass

    # The page's request goes as the caller's image request from the page goes.
    session.get(image_url, kind="image", initiator=url)
    page_lines, caller_lines = server.headers_of("/cat.png")
    assert page_lines == caller_lines
    assert _value(page_lines, "Sec-Fetch-Dest") == "image"
    assert _value(page_lines, "Sec-Fetch-Mode") == "no-cors"


def test_the_window_load_event_waits_for_an_fe_image(session: mitto.Session, server: _Server) -> None:
    hold = threading.Event()
    _images(server, "slow")
    server.routes["/slow.png"].hold = hold
    url = server.page(
        "/",
        "<script>window.loaded = []; addEventListener('load', () => loaded.push(performance.now()));</script>"
        + _FILTER.format("<feImage href='slow.png'/>"),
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
            waited = page.evaluate(
                "loaded.length === 1 &&"
                " performance.getEntriesByName(new URL('slow.png', location).href)[0].responseEnd <= loaded[0]",
                timeout=_TIMEOUT_SECONDS,
            )
    finally:
        hold.set()
        answerer.join()

    assert waited is True


def test_an_fe_image_loads_once_it_is_in_a_document_of_a_window_unless_its_href_names_the_document(
    session: mitto.Session, server: _Server
) -> None:
    _images(server, "detached", "parsed", "inert", "template", "clone", "first", "last")
    url = server.page("/", _FILTER.format(""))

    with _open_page(session, url) as page:
        _run(
            page,
            """
            window.detached = fe('detached.png');
            // A href that names an element of the document, the document's own URL, or nothing.
            for (const href of ['#f', '#nothing', location.href + '#x', '', null]) filter.append(fe(href));
            // A document of no window: DOMParser's, one that DOMImplementation makes, and a template's contents.
            window.parsed = new DOMParser().parseFromString(
                `<svg xmlns="${svg}"><filter><feImage href="parsed.png"/></filter></svg>`, 'image/svg+xml');
            const inert = document.implementation.createHTMLDocument('');
            inert.body.append(inert.createElementNS(svg, 'feImage'));
            inert.querySelector('feImage').setAttribute('href', 'inert.png');
            const template = document.createElement('template');
            template.innerHTML = `<svg><filter><feImage href="template.png"/></filter></svg>`;
            document.body.append(template);
            // A copy of one in the document is in none.
            const first = fe('first.png');
            filter.append(first);
            first.cloneNode().setAttribute('href', 'clone.png');
            filter.append(fe('last.png'));
            """,
        )
        # Requests come on more than one connection, in any order.
        assert server.wait_for_path("/first.png")
        assert server.wait_for_path("/last.png")
        before = _without_favicon(server.paths())
        # Going into the document loads what it names, whichever document it came from.
        _run(
            page,
            """
            filter.append(detached);
            filter.append(document.adoptNode(parsed.querySelector('feImage')));
            filter.append(fe(location.href + '?q'));
            document.body.append(fe('/body.png'));
            """,
        )
        for path in ("/detached.png", "/parsed.png", "/?q", "/body.png"):
            assert server.wait_for_path(path)

    assert sorted(before) == ["/", "/first.png", "/last.png"]


def test_an_fe_image_with_no_href_asks_for_nothing_whatever_the_base_url_but_an_empty_href_names_it(
    session: mitto.Session, server: _Server
) -> None:
    _images(server, "removed", "removed_xlink", "last")
    server.image("/base/", _png(1, 1))
    url = server.page("/", "<base href='/base/'>" + _FILTER.format(""))

    with _open_page(session, url) as page:
        _run(
            page,
            """
            const xlink = 'http://www.w3.org/1999/xlink';
            filter.append(fe(null));
            window.removed = fe('/removed.png');
            filter.append(removed);
            window.removedXlink = fe(null);
            removedXlink.setAttributeNS(xlink, 'xlink:href', '/removed_xlink.png');
            filter.append(removedXlink);
            """,
        )
        assert server.wait_for_path("/removed.png")
        assert server.wait_for_path("/removed_xlink.png")
        _run(
            page,
            """
            removed.removeAttribute('href');
            removedXlink.removeAttributeNS('http://www.w3.org/1999/xlink', 'href');
            filter.append(fe('http://[::1'));
            filter.append(fe('/last.png'));
            """,
        )
        assert server.wait_for_path("/last.png")
        before = _without_favicon(server.paths())
        # Blink blocks the request of no URL, or of one that is not valid, which leaves an entry all the same.
        blocked = _run(
            page,
            """
            return performance.getEntriesByType('resource')
                .filter(entry => entry.name === '' || entry.name.startsWith('http://['))
                .map(entry => [entry.name, entry.initiatorType, entry.duration, entry.responseStatus]);
            """,
        )
        # Blink's null string completes to no URL, where an empty one completes to the base URL.
        _run(page, "filter.append(fe(''));")
        assert server.wait_for_path("/base/")

    assert sorted(before) == ["/", "/last.png", "/removed.png", "/removed_xlink.png"]
    assert blocked == [["", "other", 0, 0]] * 3 + [["http://[::1/", "other", 0, 0]]


# What a report-only policy of images hears, in order, of an feImage with no href, one with a URL that is not valid,
# one of the page's origin, and a data: URL last.
_HEARD = {
    "img-src 'none'": [["", "img-src", "report"], ["", "img-src", "report"], ["/last.png", "img-src", "report"]],
    "img-src 'self'": [["", "img-src", "report"]],
}


@pytest.mark.parametrize("policy", list(_HEARD))
def test_report_only_policies_hear_of_an_fe_image_with_no_url_or_one_that_is_not_valid(
    session: mitto.Session, server: _Server, policy: str
) -> None:
    _images(server, "last")
    url = server.page(
        "/",
        "<script>window.violations = []; document.addEventListener('securitypolicyviolation', event =>"
        " violations.push([event.blockedURI, event.violatedDirective, event.disposition]));</script>"
        + _FILTER.format(""),
        headers=[("Content-Security-Policy-Report-Only", policy)],
    )

    with _open_page(session, url) as page:
        violations = _run(
            page,
            """
            filter.append(fe(null));
            filter.append(fe('http://[::1'));
            filter.append(fe('/last.png'));
            filter.append(fe('data:image/png;base64,iVBORw0KGgo='));
            const heard = () => violations.filter(([blocked]) => !blocked.endsWith('/favicon.ico'))
                .map(([blocked, ...rest]) => [blocked.replace(location.origin, ''), ...rest]);
            return new Promise(resolve => {
              const poll = () => (heard().some(([blocked]) => blocked === 'data') ? resolve(heard()) : setTimeout(poll, 50));
              poll();
            });
            """,
        )

    # Blink asks them before it blocks the request of no URL, which they check as the document's, or of one that is not
    # valid, whose blocked URI is empty.
    assert violations == [*_HEARD[policy], ["data", "img-src", "report"]]


def test_an_fe_image_that_names_an_element_of_the_document_loads_when_that_element_changes_after_the_url_moved(
    session: mitto.Session, server: _Server
) -> None:
    _images(server, "first")
    url = server.page("/page", _FILTER.format(""))

    with _open_page(session, url) as page:
        _run(
            page,
            """
            window.add = id => {
              const shape = document.createElementNS(svg, 'rect');
              shape.id = id;
              document.querySelector('svg').append(shape);
              return shape;
            };
            // While the URL is the document's, an element of the ID that comes changes nothing.
            filter.append(fe('#early'));
            filter.append(fe('page#moved'));
            add('early');
            filter.append(fe('page#alone'));
            // The document's URL moves on, so its old one names another document, which a change of an element of
            // the ID loads, as Blink builds the resource again then.
            history.pushState(null, '', '/elsewhere');
            filter.append(fe('/first.png'));
            """,
        )
        assert server.wait_for_path("/first.png")
        before = _without_favicon(server.paths())
        _run(page, "add('moved');")
        assert _wait_for_count(server, "/page", 2)

    assert sorted(before) == ["/first.png", "/page"]


def test_an_fe_image_takes_href_over_xlink_href_and_loads_again_as_it_changes(
    session: mitto.Session, server: _Server
) -> None:
    _images(server, "xlink", "lost", "won", "kept", "ignored", "markup", "changed", "last")
    url = server.page("/", _FILTER.format("<feImage id='markup' href='markup.png'/>"))

    with _open_page(session, url) as page:
        _run(
            page,
            """
            const xlink = 'http://www.w3.org/1999/xlink';
            const a = fe(null);
            a.setAttributeNS(xlink, 'xlink:href', 'xlink.png');
            filter.append(a);
            const b = fe('won.png');
            b.setAttributeNS(xlink, 'xlink:href', 'lost.png');
            filter.append(b);
            const c = fe('kept.png');
            filter.append(c);
            c.setAttributeNS(xlink, 'xlink:href', 'ignored.png');
            document.getElementById('markup').setAttribute('href', 'changed.png');
            """,
        )
        # Each request has gone before the page closes, and the changed one before its href goes, which loads nothing.
        for path in ("/xlink.png", "/won.png", "/kept.png", "/markup.png", "/changed.png"):
            assert server.wait_for_path(path)
        _run(page, "document.getElementById('markup').removeAttribute('href'); filter.append(fe('last.png'));")
        assert server.wait_for_path("/last.png")

    assert sorted(_without_favicon(server.paths())) == [
        "/",
        "/changed.png",
        "/kept.png",
        "/last.png",
        "/markup.png",
        "/won.png",
        "/xlink.png",
    ]


def test_an_fe_image_fires_no_event_its_entry_says_other_and_one_url_loads_once(
    session: mitto.Session, server: _Server
) -> None:
    _images(server, "good", "twice", "again")
    server.route("/text.png", b"not an image", "text/plain")
    url = server.page("/", _FILTER.format(""))

    with _open_page(session, url) as page:
        result = page.evaluate(
            f"""(async () => {{ {_MAKE}
            const events = [];
            for (const href of ['good.png', 'missing.png', 'text.png']) {{
              const element = fe(href);
              for (const type of ['load', 'error']) element.addEventListener(type, () => events.push(`${{href}} ${{type}}`));
              filter.append(element);
            }}
            filter.append(fe('twice.png'));
            filter.append(fe('twice.png'));
            const again = fe('again.png');
            filter.append(again);
            again.remove();
            filter.append(again);
            const entries = () => performance.getEntriesByType('resource').filter(entry => entry.name.endsWith('.png'));
            for (let tries = 0; entries().length < 5 && tries < 200; tries++) {{
              await new Promise(resolve => setTimeout(resolve, 50));
            }}
            const types = entries().map(entry => [new URL(entry.name).pathname, entry.initiatorType]).sort();
            return {{events, types}};
            }})()""",
            timeout=_TIMEOUT_SECONDS,
        )

    # Chrome draws an feImage's image without an event, and gives Resource Timing "other" for its local name.
    assert result == {
        "events": [],
        "types": [
            ["/again.png", "other"],
            ["/good.png", "other"],
            ["/missing.png", "other"],
            ["/text.png", "other"],
            ["/twice.png", "other"],
        ],
    }
    paths = _without_favicon(server.paths())
    assert paths.count("/twice.png") == 1
    assert paths.count("/again.png") == 1
