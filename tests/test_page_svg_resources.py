"""Tests of what a Page's SVG elements load besides an SVG image: the image of an feImage and the other document of a use
element, through Session._open_page() and AsyncSession._open_page(), which stay private until M10.

A local server stands for the page's origin and records each request. Where a caller can ask for the same request, the
lines that the Page sent are checked against the caller's, as the Session's Request Kinds make both. What Chrome 157
does was recorded from Chrome for Testing 157.0.8103.79. Each test needs a native library with the Page program beside
it.
"""

import base64
import dataclasses
import hashlib
import threading
import time
from collections.abc import Iterator
from typing import Any
from urllib.parse import unquote

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS as _TIMEOUT_SECONDS
from tests.page_server import RecordingServer as _Server
from tests.page_server import Route as _Route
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


# The other document of a use element, which holds the element that a URL's fragment names. Each answer says no-store,
# so a request after the page's load fetches again in Chrome, whose memory cache a Page does not have.
_SVG_DOCUMENT = b'<svg xmlns="http://www.w3.org/2000/svg"><rect id="a" width="1" height="1"/></svg>'
_SVG = "image/svg+xml"
_NO_STORE = ("Cache-Control", "no-store")
_DATA = "data:image/svg+xml,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%2F%3E#a"
_ROOT = "<svg id='root' width='1' height='1'></svg>"

# What a test's script makes use elements with: use(name, href, owner) is one of the owner document, with that href or
# with none for null, whose events heard[name] lists, as listen(name, element) has them listed.
_USE = """
window.svg = 'http://www.w3.org/2000/svg';
window.xlink = 'http://www.w3.org/1999/xlink';
window.root = document.getElementById('root');
window.heard = window.heard || {};
window.listen = (name, element) => {
  heard[name] = [];
  for (const type of ['load', 'error']) {
    element.addEventListener(type, event => heard[name].push(
        [type, event.bubbles, event.cancelable, event.isTrusted, element.isConnected]));
  }
  return element;
};
window.use = (name, href, owner = document) => {
  const element = listen(name, owner.createElementNS(svg, 'use'));
  if (href !== null) element.setAttribute('href', href);
  return element;
};
window.sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
window.until = async test => {
  for (let tries = 0; !test() && tries < 200; tries++) await sleep(50);
  return test();
};
"""

# A use element's events: neither bubbles nor can be cancelled, and the browser fires each, here at an element in a
# document.
_LOAD = ["load", False, False, True, True]
_ERROR = ["error", False, False, True, True]


def _svg_documents(
    server: _Server, *names: str, content_type: str | None = _SVG, status: int = 200, body: bytes = _SVG_DOCUMENT
) -> None:
    lines = [("Content-Type", content_type)] if content_type is not None else []
    for name in names:
        server.routes[f"/{name}.svg"] = _Route(body, status, [*lines, _NO_STORE])


def _redirect(server: _Server, path: str, location: str) -> None:
    server.routes[path] = _Route(b"", 302, [("Location", location), _NO_STORE])


def _use(page: Page, script: str) -> Any:
    return page.evaluate(f"(async () => {{ {_USE} {script} }})()", timeout=_TIMEOUT_SECONDS)


def _another_origin(server: _Server) -> str:
    return server.origin.replace("127.0.0.1", "localhost")


def _refused(url: str, page_url: str) -> str:
    """Chrome's console error of an access check that refuses `url` to the page."""
    return (
        f"Unsafe attempt to load URL {url} from frame with URL {page_url}. Domains, protocols and ports must match.\n"
    )


def test_a_use_element_in_the_markup_fetches_its_document_as_a_callers_image_request_in_mode_same_origin(
    session: mitto.Session, server: _Server
) -> None:
    _svg_documents(server, "doc")
    url = server.page("/", "<svg width='1' height='1'><use href='doc.svg#a'/></svg>")

    with _open_page(session, url):
        pass

    # The page's request goes as the caller's image request in mode same-origin from the page goes.
    session.get(server.url("/doc.svg"), kind="image", initiator=url, mode="same-origin")
    page_lines, caller_lines = server.headers_of("/doc.svg")
    assert page_lines == caller_lines
    assert _value(page_lines, "Sec-Fetch-Dest") == "image"
    assert _value(page_lines, "Sec-Fetch-Mode") == "same-origin"
    assert _value(page_lines, "Origin") is None


def test_the_window_load_event_waits_for_a_use_elements_document_after_its_load_even_once_it_has_left(
    session: mitto.Session, server: _Server
) -> None:
    slow, gone = threading.Event(), threading.Event()
    _svg_documents(server, "slow", "gone")
    server.routes["/slow.svg"].hold = slow
    server.routes["/gone.svg"].hold = gone
    url = server.page(
        "/",
        "<script>window.order = []; addEventListener('load', () => { order.push('window load');"
        " window.loadTime = performance.now(); });"
        " function note(event) { order.push(`${event.target.id} ${event.type}`); }</script>"
        "<svg width='1' height='1'>"
        "<use id='slow' href='slow.svg#a' onload='note(event)' onerror='note(event)'/>"
        "<use id='gone' href='gone.svg#a' onload='note(event)' onerror='note(event)'/></svg>"
        "<script>document.getElementById('gone').remove();</script>",
    )

    # Opening the Page waits for its load event, so the documents come later, from here: the one in the document first.
    def answer_later() -> None:
        server.wait_for_path("/slow.svg")
        server.wait_for_path("/gone.svg")
        time.sleep(0.3)
        slow.set()
        time.sleep(0.5)
        gone.set()

    answerer = threading.Thread(target=answer_later)
    answerer.start()
    try:
        with _open_page(session, url) as page:
            result = page.evaluate(
                "[order, performance.getEntriesByType('resource').filter(entry => entry.name.includes('/gone.svg'))"
                ".map(entry => entry.responseEnd <= loadTime)]",
                timeout=_TIMEOUT_SECONDS,
            )
    finally:
        slow.set()
        gone.set()
        answerer.join()

    # Blink holds the load event back while the document loads, even for an element that left, which fires nothing, and
    # until the instance tree of one that fired its own load is built.
    assert result == [["slow load", "window load"], [True]]


def test_a_use_element_fires_load_or_error_from_a_task_as_chrome_does_for_each_answer(
    session: mitto.Session, server: _Server
) -> None:
    _svg_documents(server, "ok", "nofragment", "aftersame")
    _svg_documents(server, "missing", status=404)
    _svg_documents(server, "servererror", status=500)
    _svg_documents(server, "text", content_type="text/plain")
    _svg_documents(server, "html", content_type="text/html")
    _svg_documents(server, "empty", body=b"")
    _svg_documents(server, "appxml", content_type="application/xml")
    _svg_documents(server, "textxml", content_type="text/xml; charset=utf-8")
    _svg_documents(server, "xhtml", content_type="application/xhtml+xml")
    _svg_documents(server, "upper", content_type="Image/SVG+XML")
    _svg_documents(server, "nomime", content_type=None)
    _svg_documents(server, "bad", body=b"<svg xmlns='http://www.w3.org/2000/svg'><rect id='a'>")
    _svg_documents(server, "notsvg", body=b"<html><p id='a'>x</p></html>")
    _redirect(server, "/redirsame.svg", "/aftersame.svg")
    _redirect(server, "/redircross.svg", f"{_another_origin(server)}/aftercross.svg")
    url = server.page("/", _ROOT)
    hrefs = {
        name: f"{name}.svg#a"
        for name in (
            "ok",
            "missing",
            "servererror",
            "text",
            "html",
            "empty",
            "appxml",
            "textxml",
            "xhtml",
            "upper",
            "nomime",
            "bad",
            "notsvg",
            "redirsame",
            "redircross",
        )
    } | {"nofragment": "nofragment.svg", "cross": f"{_another_origin(server)}/cross.svg#a", "data": _DATA}

    with _open_page(session, url) as page:
        result = _use(
            page,
            f"""
            const hrefs = {hrefs!r};
            for (const [name, href] of Object.entries(hrefs)) root.append(use(name, href));
            const rightAway = Object.values(heard).flat().length;
            await until(() => Object.keys(hrefs).every(name => heard[name].length));
            await sleep(200);
            const entries = performance.getEntriesByType('resource')
                .filter(entry => ['/ok.svg', '/missing.svg', '/cross.svg', 'data:'].some(part => entry.name.includes(part)))
                .map(entry => [entry.name, entry.initiatorType, entry.responseStatus, entry.duration > 0])
                .sort();
            return {{rightAway, heard, entries}};
            """,
        )
        refused = [message.text for message in page.console_messages if message.text.startswith("Unsafe attempt")]

    # Blink's SVGDocumentResource fails a document of an error status, of a type other than SVG's and XML's, or with no
    # body, which it otherwise parses, whatever it holds. The access check refuses another origin, before any request
    # and with an entry, for a redirect too, and a data: URL, which RemoveDataUrlInSvgUse has.
    assert result == {
        "rightAway": 0,
        "heard": {
            "ok": [_LOAD],
            "missing": [_ERROR],
            "servererror": [_ERROR],
            "text": [_ERROR],
            "html": [_ERROR],
            "empty": [_ERROR],
            "appxml": [_LOAD],
            "textxml": [_LOAD],
            "xhtml": [_LOAD],
            "upper": [_LOAD],
            "nomime": [_ERROR],
            "bad": [_LOAD],
            "notsvg": [_LOAD],
            "redirsame": [_LOAD],
            "redircross": [_ERROR],
            "nofragment": [_LOAD],
            "cross": [_ERROR],
            "data": [_ERROR],
        },
        "entries": sorted(
            [
                [f"{server.origin}/ok.svg#a", "other", 200, True],
                [f"{server.origin}/missing.svg#a", "other", 404, True],
                [f"{_another_origin(server)}/cross.svg#a", "other", 0, False],
                [_DATA, "other", 0, False],
            ]
        ),
    }
    # The console names an HTTP URL without its fragment. Chrome also refuses the redirect to another origin with this
    # error, which a Page does not hear of, as the Session follows redirects.
    assert refused == [_refused(f"{_another_origin(server)}/cross.svg", url), _refused(_DATA, url)]
    assert "/aftercross.svg" not in server.paths()


def test_a_use_element_fetches_in_or_out_of_a_document_while_its_document_is_a_windows_active_one(
    session: mitto.Session, server: _Server
) -> None:
    _svg_documents(server, "detached", "adopted", "inner", "original", "parsed", "inert", "template")
    url = server.page("/", _ROOT)

    with _open_page(session, url) as page:
        first = _use(
            page,
            """
            // Out of the document, a URL of the document, an empty one, none, and one that is not valid.
            window.detached = use('detached', 'detached.svg#a');
            for (const [name, href] of [['local', '#root'], ['own', location.href + '#x'], ['empty', ''],
                                        ['none', null], ['invalid', 'http://[::1']]) {
              root.append(use(name, href));
            }
            // A document of no window: DOMParser's, one that DOMImplementation makes, and a template's contents.
            window.parsed = new DOMParser().parseFromString(
                `<svg xmlns="${svg}"><use href="/parsed.svg#a"/></svg>`, 'image/svg+xml');
            window.inert = document.implementation.createHTMLDocument('');
            inert.body.append(use('inert', '/inert.svg#a', inert));
            window.adoptee = use('adoptee', '/adopted.svg#a', inert);
            const template = document.createElement('template');
            template.innerHTML = '<svg><use href="template.svg#a"/></svg>';
            document.body.append(template);
            // What innerHTML makes of an element of no document.
            document.createElement('div').innerHTML = '<svg><use href="inner.svg#a"/></svg>';
            const original = use('original', 'original.svg#a');
            root.append(original);
            await until(() => heard.original.length);
            // A copy fetches as its href is set, and moving to a window's document as well.
            root.append(listen('copy', original.cloneNode()));
            document.adoptNode(adoptee);
            await until(() => heard.copy.length);
            return heard;
            """,
        )
        # One that loaded out of the document fires nothing once it comes in, which it does once its entry is there.
        second = _use(
            page,
            """
            const ended = path => performance.getEntriesByType('resource').some(entry => entry.name.includes(path));
            await until(() => ended('/detached.svg') && ended('/adopted.svg'));
            root.append(detached);
            root.append(adoptee);
            await sleep(300);
            return heard;
            """,
        )

    assert first == {
        "detached": [],
        "local": [],
        "own": [],
        "empty": [],
        "none": [],
        "invalid": [],
        "inert": [],
        "adoptee": [],
        "original": [_LOAD],
        "copy": [_LOAD],
    }
    assert second == first
    assert sorted(_without_favicon(server.paths())) == [
        "/",
        "/adopted.svg",
        "/detached.svg",
        "/inner.svg",
        "/original.svg",
        "/original.svg",
    ]


def test_a_use_element_that_is_copied_or_parsed_fetches_its_xlink_href_if_it_comes_before_its_href(
    session: mitto.Session, server: _Server
) -> None:
    names = ("imported", "imported-last", "copied", "parsed", "parsed-last")
    _svg_documents(server, *names)
    url = server.page("/", _ROOT)

    with _open_page(session, url) as page:
        _use(
            page,
            """
            const inert = document.implementation.createHTMLDocument('');
            const both = (owner, first, last) => {
              const element = owner.createElementNS(svg, 'use');
              for (const [namespace, name, value] of [first, last]) element.setAttributeNS(namespace, name, value);
              return element;
            };
            const xlinkHref = name => [xlink, 'xlink:href', `/${name}.svg#a`];
            const local = [null, 'href', '#root'];
            document.importNode(both(inert, xlinkHref('imported'), local));
            document.importNode(both(inert, local, xlinkHref('imported-last')));
            // An element that comes into the document with both asks for nothing, as href is its href by then, but its
            // copy asks.
            document.adoptNode(both(inert, xlinkHref('copied'), local)).cloneNode();
            document.createElement('div').innerHTML =
                '<svg><use xlink:href="/parsed.svg#a" href="#root"/><use href="#root" xlink:href="/parsed-last.svg#a"/></svg>';
            """,
        )
        assert server.wait_for_path("/parsed.svg")
        _use(page, "await sleep(300);")

    # Blink's copy and parser tell the element of each attribute in turn, and its href is xlink:href's until href's turn
    # comes, so one whose xlink:href comes first fetches it, and then lets it go for the element that href names.
    assert sorted(path for path in _without_favicon(server.paths()) if path != "/") == [
        "/copied.svg",
        "/imported.svg",
        "/parsed.svg",
    ]


def test_a_use_element_of_an_opaque_origin_loads_a_blob_url_of_its_own_and_one_of_a_local_file_fails(
    session: mitto.Session, server: _Server
) -> None:
    # The sandboxed frame reports what its element heard by a request, as a Page does not let it reach its parent yet.
    url = server.page(
        "/",
        _ROOT + "<iframe sandbox='allow-scripts' srcdoc=\"<svg width=1 height=1></svg><script>"
        "const blob = new Blob(['&lt;svg xmlns=&quot;http://www.w3.org/2000/svg&quot;>&lt;rect id=&quot;a&quot;/>&lt;/svg>'],"
        " {type: 'image/svg+xml'});"
        "const use = document.createElementNS('http://www.w3.org/2000/svg', 'use');"
        "for (const type of ['load', 'error']) use.addEventListener(type, () =>"
        " fetch('/heard?' + encodeURIComponent(JSON.stringify([self.origin, type])), {mode: 'no-cors'}));"
        "use.setAttribute('href', URL.createObjectURL(blob) + '#a');"
        "document.querySelector('svg').append(use);"
        '</script>"></iframe>',
    )

    with _open_page(session, url) as page:
        heard = _use(
            page,
            "root.append(use('file', 'file:///tmp/x.svg#a')); await until(() => heard.file.length); return heard.file;",
        )
        with server.requested:
            assert server.requested.wait_for(
                lambda: any(path.startswith("/heard?") for path, _ in server.requests), _TIMEOUT_SECONDS
            )
        _use(page, "await sleep(300);")
        refused = [message.text for message in page.console_messages if message.text.startswith("Unsafe attempt")]

    # SecurityOrigin::CanRequest() lets an opaque origin request a blob:null URL that it made, and CanRequest() refuses a
    # URL that the document may not show before it asks the request's mode.
    assert [unquote(path.removeprefix("/heard?")) for path in server.paths() if path.startswith("/heard?")] == [
        '["null","load"]'
    ]
    assert heard == [_ERROR]
    assert refused == []


def test_a_use_element_takes_href_over_xlink_href_and_each_change_fetches_again(
    session: mitto.Session, server: _Server
) -> None:
    held = {name: threading.Event() for name in ("changed", "tolocal", "goes", "removed", "back")}
    _svg_documents(server, "xlink", "lost", "won", "shared", "second", "again", "fragment", *held)
    _svg_documents(server, "missing", status=404)
    for name, hold in held.items():
        server.routes[f"/{name}.svg"].hold = hold
    url = server.page("/", _ROOT)

    with _open_page(session, url) as page:
        _use(
            page,
            """
            const a = use('xlink', null);
            a.setAttributeNS(xlink, 'xlink:href', 'xlink.svg#a');
            root.append(a);
            const b = use('both', null);
            b.setAttributeNS(xlink, 'xlink:href', 'lost.svg#a');
            b.setAttribute('href', 'won.svg#a');
            root.append(b);
            // Two of one URL take one fetch while it loads.
            root.append(use('first', 'shared.svg#a'), use('other', 'shared.svg#b'));
            // While a document loads: another URL, one of the document, no href, and leaving the document, for good
            // or to come back.
            window.held = {};
            for (const name of ['changed', 'tolocal', 'goes', 'removed', 'back']) {
              root.append(held[name] = use(name, `${name}.svg#a`));
            }
            held.changed.setAttribute('href', 'second.svg#a');
            held.tolocal.setAttribute('href', '#root');
            held.goes.removeAttribute('href');
            held.removed.remove();
            held.back.remove();
            root.append(held.back);
            """,
        )
        for name, hold in held.items():
            assert server.wait_for_path(f"/{name}.svg")
            hold.set()
        result = _use(
            page,
            """
            await until(() => heard.changed.length && heard.back.length && heard.first.length && heard.other.length);
            await sleep(300);
            // One that left while it loaded fires nothing once it comes back.
            root.append(held.removed);
            // The same URL again, and another fragment of it, fetch again once it has loaded, as does one that failed.
            const again = use('again', 'again.svg#a');
            const fragment = use('fragment', 'fragment.svg#a');
            const missing = use('missing', 'missing.svg#a');
            root.append(again, fragment, missing);
            await until(() => heard.again.length && heard.fragment.length && heard.missing.length);
            again.setAttribute('href', 'again.svg#a');
            fragment.setAttribute('href', 'fragment.svg#b');
            missing.setAttribute('href', 'missing.svg#b');
            await until(() => heard.again.length > 1 && heard.fragment.length > 1 && heard.missing.length > 1);
            await sleep(200);
            const changed = performance.getEntriesByType('resource').filter(entry => entry.name.includes('/changed.svg'))
                .map(entry => entry.responseStatus);
            return {heard, changed};
            """,
        )

    assert result == {
        "heard": {
            "xlink": [_LOAD],
            "both": [_LOAD],
            "first": [_LOAD],
            "other": [_LOAD],
            "changed": [_LOAD],
            "tolocal": [],
            "goes": [],
            "removed": [],
            "back": [_LOAD],
            "again": [_LOAD, _LOAD],
            "fragment": [_LOAD, _LOAD],
            "missing": [_ERROR, _ERROR],
        },
        # A fetch that the element let go goes on to its end.
        "changed": [200],
    }
    paths = _without_favicon(server.paths())
    # xlink:href fetches as it is set, before href comes.
    assert {"/xlink.svg", "/lost.svg", "/won.svg"} <= set(paths)
    assert paths.count("/shared.svg") == 1
    assert paths.count("/again.svg") == paths.count("/fragment.svg") == paths.count("/missing.svg") == 2


def test_a_use_element_shares_a_load_of_its_url_that_an_image_of_the_url_came_between(
    session: mitto.Session, server: _Server
) -> None:
    hold = threading.Event()
    _svg_documents(server, "sprite")
    server.routes["/sprite.svg"].hold = hold
    url = server.page("/", _ROOT)

    with _open_page(session, url) as page:
        _use(
            page,
            """
            root.append(use('first', 'sprite.svg#a'));
            const image = new Image();
            image.src = 'sprite.svg';
            // The image's load starts from a microtask.
            await null;
            root.append(use('second', 'sprite.svg#b'));
            """,
        )
        assert _wait_for_count(server, "/sprite.svg", 2)
        _use(page, "await sleep(300);")
        hold.set()
        heard = _use(page, "await until(() => heard.first.length && heard.second.length); return heard;")

    # Blink's memory cache keeps an SVG document under a cache identifier of its own, so the image's request, which goes
    # alone, hides nothing from the second use element, which takes the first one's load.
    assert heard == {"first": [_LOAD], "second": [_LOAD]}
    assert _without_favicon(server.paths()).count("/sprite.svg") == 2


def test_a_use_element_takes_a_load_of_its_url_that_an_unused_preload_of_an_image_came_after(
    session: mitto.Session, server: _Server
) -> None:
    hold = threading.Event()
    _svg_documents(server, "sprite")
    server.routes["/sprite.svg"].hold = hold
    server.route("/writes.js", b"document.write('<textarea>');", "text/javascript")
    # The scanner asks for the written image while the written script loads, which makes the image text, so its preload
    # goes unused, and a task after DOMContentLoaded, once the parser has let it go, adds a second use element.
    url = server.page(
        "/",
        "<script>window.heard = {}; function note(event) { (heard[event.target.id] ??= []).push(event.type); }"
        "addEventListener('DOMContentLoaded', () => setTimeout(() => {"
        " const second = document.createElementNS('http://www.w3.org/2000/svg', 'use');"
        " second.id = 'second'; second.onload = second.onerror = note; second.setAttribute('href', 'sprite.svg#b');"
        " document.getElementById('root').append(second); fetch('added'); }, 0));</script>"
        "<svg id='root' width='1' height='1'><use id='first' href='sprite.svg#a' onload='note(event)'"
        " onerror='note(event)'/></svg>"
        "<script>document.write('<script src=writes.js><\\/script><img src=sprite.svg>');</script>",
    )

    def answer_later() -> None:
        _wait_for_count(server, "/sprite.svg", 2)
        # The page asks for this once it has added the second use element.
        server.wait_for_path("/added")
        hold.set()

    answerer = threading.Thread(target=answer_later)
    answerer.start()
    try:
        with _open_page(session, url) as page:
            heard = page.evaluate("heard", timeout=_TIMEOUT_SECONDS)
    finally:
        hold.set()
        answerer.join()

    # ClearPreloads(kClearSpeculativeMarkupPreloads) lets the image's preload go from the memory cache, which keeps SVG
    # documents apart, so the second use element takes the first one's load.
    assert heard == {"first": ["load"], "second": ["load"]}
    assert _without_favicon(server.paths()).count("/sprite.svg") == 2


@pytest.mark.parametrize("cache_control", ["no-store", "no-cache"])
@pytest.mark.parametrize(
    ("between", "requests"),
    [("", 1), ("root.append(use('between', 'sprite.svg#a')); await until(() => heard.between.length);", 3)],
    ids=["images-alone", "use-between"],
)
def test_an_image_loads_again_once_a_use_element_asked_for_its_url_after_it(
    session: mitto.Session, server: _Server, cache_control: str, between: str, requests: int
) -> None:
    server.routes["/sprite.svg"] = _Route(
        _SVG_DOCUMENT, 200, [("Content-Type", _SVG), ("Cache-Control", cache_control)]
    )
    url = server.page("/", _ROOT)

    with _open_page(session, url) as page:
        _use(
            page,
            f"""
            if (document.readyState !== 'complete') await new Promise(resolve => addEventListener('load', resolve));
            await sleep(0);
            const load = image => new Promise(resolve => {{ image.onload = image.onerror = resolve; }});
            const first = new Image();
            first.src = 'sprite.svg';
            await load(first);
            {between}
            const second = new Image();
            second.src = 'sprite.svg';
            await load(second);
            """,
        )

    # Blink reuses an image without cache validation, even of a no-store response, while it is the last resource that
    # the document asked for at its URL, which an SVG document is once a use element asked for it, though the memory
    # cache keeps the two apart; the cache's rules then send the image's request again.
    assert _without_favicon(server.paths()).count("/sprite.svg") == requests


_WRONG_DIGEST = ("Unencoded-Digest", f"sha-256=:{base64.b64encode(hashlib.sha256(b'x').digest()).decode()}:")


@pytest.mark.parametrize(
    ("disabled", "heard"),
    [
        (None, {"root": [_LOAD], "kept": [_LOAD], "data": [_ERROR], "digest": [_ERROR]}),
        (
            "AllowSvgUseToReferenceExternalDocumentRoot",
            {"root": [], "kept": [_LOAD], "data": [_ERROR], "digest": [_ERROR]},
        ),
        ("RemoveDataUrlInSvgUse", {"root": [_LOAD], "kept": [_LOAD], "data": [_LOAD], "digest": [_ERROR]}),
        ("CSSResourceIntegrityEnforcement", {"root": [_LOAD], "kept": [_LOAD], "data": [_ERROR], "digest": [_LOAD]}),
    ],
    ids=["stable", "no-document-root", "data-urls", "no-integrity-enforcement"],
)
def test_a_use_element_follows_the_runtime_enabled_features_of_its_page(
    session: mitto.Session,
    server: _Server,
    monkeypatch: pytest.MonkeyPatch,
    disabled: str | None,
    heard: dict[str, list[list[object]]],
) -> None:
    to_option = _native.PageFeatures.to_option

    def without(features: _native.PageFeatures) -> dict[str, object]:
        turned_off = (*features.disable_blink_features, disabled) if disabled else features.disable_blink_features
        return to_option(dataclasses.replace(features, disable_blink_features=turned_off))

    monkeypatch.setattr(_native.PageFeatures, "to_option", without)
    _svg_documents(server, "root", "kept", "other")
    server.routes["/digest.svg"] = _Route(_SVG_DOCUMENT, 200, [("Content-Type", _SVG), _NO_STORE, _WRONG_DIGEST])
    url = server.page("/", _ROOT)

    with _open_page(session, url) as page:
        result = _use(
            page,
            f"""
            root.append(use('root', 'root.svg'), use('data', {_DATA!r}), use('digest', 'digest.svg#a'));
            const kept = use('kept', 'kept.svg#a');
            root.append(kept);
            kept.setAttribute('href', 'other.svg');
            await until(() => ['kept', 'data', 'digest'].every(name => heard[name].length));
            await sleep(300);
            return heard;
            """,
        )
        refused = [message.text for message in page.console_messages if message.text.startswith("Unsafe attempt")]

    # Without AllowSvgUseToReferenceExternalDocumentRoot a URL without a fragment fetches nothing and leaves the element
    # with what it had; without RemoveDataUrlInSvgUse a data: URL loads; without CSSResourceIntegrityEnforcement a body
    # that its Unencoded-Digest line does not match loads too.
    assert result == heard
    paths = _without_favicon(server.paths())
    root_documents = disabled != "AllowSvgUseToReferenceExternalDocumentRoot"
    assert ("/root.svg" in paths, "/other.svg" in paths) == (root_documents, root_documents)
    assert refused == ([] if disabled == "RemoveDataUrlInSvgUse" else [_refused(_DATA, url)])


# What a use element of the page's origin, one of another origin and one of a data: URL fire, in that order, what the
# policies hear of them, and the console's lines of the policies and of the access check, for a policy of images of
# the page. {origin} and {cross} stand for the page's origin and the other one.
_BLOCKED = "The action has been blocked."
_REPORTED = "The policy is report-only, so the violation has been logged but no further action has been taken."
_POLICIES: dict[str, tuple[str, str, list[list[Any]], list[list[str]], list[str]]] = {
    "none": (
        "Content-Security-Policy",
        "img-src 'none'",
        [[_ERROR], [_ERROR], [_ERROR]],
        [["{origin}/csp.svg", "img-src", "enforce"], ["data", "img-src", "enforce"]],
        ["policy {origin}/csp.svg none blocked", "refused {cross}/cross.svg", f"policy {_DATA} none blocked"],
    ),
    "self": (
        "Content-Security-Policy",
        "img-src 'self'",
        [[_LOAD], [_ERROR], [_ERROR]],
        [["data", "img-src", "enforce"]],
        ["refused {cross}/cross.svg", f"policy {_DATA} self blocked"],
    ),
    "report-only": (
        "Content-Security-Policy-Report-Only",
        "img-src 'none'",
        [[_LOAD], [_ERROR], [_ERROR]],
        [
            ["{origin}/csp.svg", "img-src", "report"],
            ["{cross}/cross.svg", "img-src", "report"],
            ["data", "img-src", "report"],
        ],
        [
            "policy {origin}/csp.svg none reported",
            "policy {cross}/cross.svg none reported",
            "refused {cross}/cross.svg",
            f"policy {_DATA} none reported",
            f"refused {_DATA}",
        ],
    ),
}


@pytest.mark.parametrize("policy", list(_POLICIES))
def test_policies_of_images_hold_a_use_elements_fetch_after_its_report_only_ones_and_the_access_check(
    session: mitto.Session, server: _Server, policy: str
) -> None:
    header, value, events, violations, lines = _POLICIES[policy]
    _svg_documents(server, "csp")
    url = server.page(
        "/",
        "<script>window.violations = []; document.addEventListener('securitypolicyviolation', event =>"
        " violations.push([event.blockedURI, event.violatedDirective, event.disposition]));</script>" + _ROOT,
        headers=[(header, value)],
    )
    cross = _another_origin(server)

    with _open_page(session, url) as page:
        result = _use(
            page,
            f"""
            const names = ['same', 'cross', 'data'];
            const hrefs = ['csp.svg#a', '{cross}/cross.svg#a', '{_DATA}'];
            names.forEach((name, index) => root.append(use(name, hrefs[index])));
            await until(() => names.every(name => heard[name].length));
            await sleep(200);
            return [names.map(name => heard[name]),
                    violations.filter(([blocked]) => !blocked.endsWith('/favicon.ico'))];
            """,
        )
        messages = [message.text for message in page.console_messages]

    def line(described: str) -> str:
        kind, rest = described.split(" ", 1)
        if kind == "refused":
            return _refused(rest, url)
        blocked, source, outcome = rest.rsplit(" ", 2)
        return (
            f"Loading the image '{blocked}' violates the following Content Security Policy directive: "
            f"\"img-src '{source}'\". {_BLOCKED if outcome == 'blocked' else _REPORTED}"
        )

    expected_lines = [line(text.format(origin=server.origin, cross=cross)) for text in lines]
    assert result == [
        events,
        [[blocked.format(origin=server.origin, cross=cross), *rest] for blocked, *rest in violations],
    ]
    assert [
        text
        for text in messages
        if text.startswith(("Loading the image", "Unsafe attempt")) and "/favicon.ico" not in text
    ] == expected_lines
    assert "/cross.svg" not in server.paths()
