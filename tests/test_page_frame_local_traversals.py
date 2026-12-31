"""Tests of a frame's traversals to the entries of documents that the Page made without the network, on a local server.

The page is at /page, which with ?csp sends a Content-Security-Policy of img-src 'none'. /next posts "next loaded" to
its parent, /self-blank posts "self-blank loaded" and then goes to about:blank on its own, and /img.png is an image.
Each test holds a frame's documents to what headless Chrome for Testing 157.0.8103.79 gave for the same script on the
same page: an about:blank keeps the origin and the policies that it took of the document that started it and takes
the frame's sandbox as it is now, a data: or blob: URL loads again, from the Blob that the URL names now, and a srcdoc
loads the iframe's srcdoc with its parent's policies as they are now and the base URL that its entry kept. One table
holds each traversal among a frame's local entries to committing, as in Chrome, with the Page running, or, from another
document to an entry that document.open() moved or to a srcdoc that it moved, to going nowhere, a Known Gap.
"""

import base64
import http.server
import json
import threading
import urllib.parse
from collections.abc import Iterator
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
# A 1x1 PNG, which loads where no policy blocks it.
_PNG = base64.b64decode(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg=="
)
# The helpers of each script: a wait, for what a test shows to go nowhere, one for what is to come, up to 5 s, one for
# the event that something ends in, the messages that the frames post, whether the parent reaches a frame's document, and
# what an image in a document does.
_HELPERS = """
  const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  const until = async (check) => {
    for (let waited = 0; !check() && waited < 5000; waited += 10) await wait(10);
  };
  // A navigation that starts before the load event ends replaces the entry, so each goes on a task after it.
  const once = (target, type, start) => new Promise((resolve) => {
    target.addEventListener(type, () => setTimeout(resolve, 0), {once: true});
    start();
  });
  let messages = [];
  onmessage = (event) => messages.push(String(event.data));
  const access = (frame) => {
    try {
      return 'same-origin ' + frame.contentWindow.document.URL;
    } catch (e) {
      return 'cross-origin ' + e.name;
    }
  };
  const image = (doc) => new Promise((resolve) => {
    const img = doc.createElement('img');
    img.onload = () => resolve('img loaded');
    img.onerror = () => resolve('img blocked');
    img.src = location.origin + '/img.png';
    doc.body.appendChild(img);
  });
  const frameAt = async (url, sandbox) => {
    const frame = document.createElement('iframe');
    if (sandbox !== null) frame.sandbox = sandbox;
    frame.src = url;
    await once(frame, 'load', () => document.body.appendChild(frame));
    return frame;
  };
  const type = (frame) => frame.contentWindow.performance.getEntriesByType('navigation')[0].type;
"""


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def origin() -> Iterator[str]:
    """The origin of a server on 127.0.0.1 with the page, /next, /pushed, /self-blank and the image."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            path = urllib.parse.urlsplit(self.path)
            headers: dict[str, str] = {}
            if path.path == "/page":
                body, content_type = b"<!doctype html><title>t</title><body>", "text/html"
                if "csp" in urllib.parse.parse_qs(path.query, keep_blank_values=True):
                    headers["Content-Security-Policy"] = "img-src 'none'"
            elif path.path in ("/next", "/pushed"):
                name = path.path.removeprefix("/").encode()
                body = b"<!doctype html><script>parent.postMessage('" + name + b" loaded', '*');</script>"
                content_type = "text/html"
            elif path.path == "/self-blank":
                body = (
                    b"<!doctype html><script>parent.postMessage('self-blank loaded', '*');"
                    b" setTimeout(() => { location.href = 'about:blank'; }, 50);</script>"
                )
                content_type = "text/html"
            elif path.path == "/img.png":
                body, content_type = _PNG, "image/png"
            else:
                body, content_type = b"<p>other", "text/html"
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            for name, value in headers.items():
                self.send_header(name, value)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield f"http://127.0.0.1:{server.server_port}"
    server.shutdown()
    server.server_close()


def _evaluate(origin: str, script: str, query: str = "") -> object:
    """What the async body `script` gives in a Page at /page, with the origin as ORIGIN and the port as PORT."""
    url = f"{origin}/page" + (f"?{query}" if query else "")
    with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        result: object = page.evaluate(f"(async () => {{ {_HELPERS} {script} }})()", timeout=_TIMEOUT_SECONDS)
        # The Page goes on: nothing that the traversals did made the library refuse it.
        assert page.evaluate("1 + 1", timeout=_TIMEOUT_SECONDS) == 2
    return _anonymized(result, origin)


def _anonymized(value: object, origin: str) -> object:
    if isinstance(value, str):
        return value.replace(origin, "ORIGIN").replace(origin.rsplit(":", 1)[1], "PORT")
    if isinstance(value, list):
        return [_anonymized(item, origin) for item in cast(list[object], value)]
    return value


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_comes_back_with_its_initiator_s_origin_and_policies(origin: str) -> None:
    # The parent, under img-src 'none', sends its frame to about:blank, which takes the policy, and the frame comes
    # back to it from another document: a new about:blank of the parent's origin, held to the same policy, whose
    # navigation is a traversal's.
    script = """
      const frame = await frameAt('/next', null);
      await once(frame, 'load', () => { frame.contentWindow.location = 'about:blank'; });
      const first = [access(frame), await image(frame.contentDocument)];
      await once(frame, 'load', () => { frame.contentWindow.location = '/next'; });
      await once(frame, 'load', () => history.back());
      return [...first, access(frame), await image(frame.contentDocument), type(frame), history.length];
    """
    assert _evaluate(origin, script, "csp") == [
        "same-origin about:blank",
        "img blocked",
        "same-origin about:blank",
        "img blocked",
        "back_forward",
        3,
    ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_comes_back_with_the_origin_of_a_document_of_another_site_that_started_it(
    origin: str,
) -> None:
    # A document of localhost sends its own frame to about:blank, whose origin is localhost's, and the frame comes back
    # to it once the parent has sent the frame to a document of its own origin.
    script = """
      const frame = await frameAt('http://localhost:PORT/self-blank', null);
      // Its second load, which the parent cannot tell from the first.
      await wait(400);
      const first = access(frame);
      await once(frame, 'load', () => { frame.src = '/next'; });
      await once(frame, 'load', () => history.back());
      return [first, access(frame), messages];
    """.replace("PORT", origin.rsplit(":", 1)[1])
    assert _evaluate(origin, script) == [
        "cross-origin SecurityError",
        "cross-origin SecurityError",
        ["self-blank loaded", "next loaded"],
    ]


@pytest.mark.parametrize(
    ("before", "after", "expected"),
    [
        pytest.param(
            "null", "'allow-scripts'", ["same-origin about:blank", "cross-origin SecurityError"], id="sandboxed-since"
        ),
        pytest.param(
            "'allow-scripts'", "null", ["cross-origin SecurityError", "same-origin about:blank"], id="unsandboxed-since"
        ),
    ],
)
@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_comes_back_in_the_sandbox_that_the_frame_has_now(
    origin: str, before: str, after: str, expected: list[str]
) -> None:
    # The sandbox attribute changes while the frame is at another document, and the about:blank that the frame comes
    # back to takes the sandbox as it is then, the stored one not at all.
    script = f"""
      const frame = await frameAt('/next', {before});
      await once(frame, 'load', () => {{ frame.src = 'about:blank'; }});
      const first = access(frame);
      await once(frame, 'load', () => {{ frame.src = '/next'; }});
      const after = {after};
      if (after === null) frame.removeAttribute('sandbox'); else frame.sandbox = after;
      await once(frame, 'load', () => history.back());
      return [first, access(frame)];
    """
    assert _evaluate(origin, script) == expected


# A frame with no src, or with about:blank, which it commits at once as it is inserted, under a parent of img-src 'none',
# and the URL of that about:blank. Its script waits for the frame's load and popstate events.
_FIRST_ABOUT_BLANKS = [
    pytest.param("", "about:blank", id="no-src"),
    pytest.param("frame.src = 'about:blank?q';", "about:blank?q", id="query"),
]
_FIRST_ABOUT_BLANK = """
  const event = (target, type) => new Promise((resolve) => target.addEventListener(type, resolve, {once: true}));
  const frame = document.createElement('iframe');
  SRC
  document.body.appendChild(frame);
  frame.contentDocument.open();
  frame.contentDocument.close();
"""


@pytest.mark.parametrize(("src", "url"), _FIRST_ABOUT_BLANKS)
@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_that_it_committed_at_once_comes_back_with_its_parent_s_origin_and_policies(
    origin: str, src: str, url: str
) -> None:
    # The parent opens the about:blank that its frame committed at once, so that the frame's next document takes an
    # entry of its own, and the frame comes back to the about:blank's entry from that document: a new about:blank of
    # the parent's origin, held to its policy, as the frame's initial about:blank took them, whose navigation is a
    # traversal's.
    script = (
        _FIRST_ABOUT_BLANK.replace("SRC", src)
        + """
      frame.contentWindow.location = location.origin + '/next';
      await event(frame, 'load');
      const next = [frame.contentDocument.URL, history.length];
      history.back();
      await event(frame, 'load');
      return [next, access(frame), await image(frame.contentDocument), type(frame), history.length];
    """
    )
    assert _evaluate(origin, script, "csp") == [
        ["ORIGIN/next", 2],
        f"same-origin {url}",
        "img blocked",
        "back_forward",
        2,
    ]


@pytest.mark.parametrize(("src", "url"), _FIRST_ABOUT_BLANKS)
@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_that_it_committed_at_once_is_made_again_for_its_own_entry(
    origin: str, src: str, url: str
) -> None:
    # The parent opens the about:blank that its frame committed at once, which pushState() gives another entry, at the
    # parent's URL. The frame has committed no navigation, so the traversal back to the about:blank's own entry makes
    # it again, of the parent's origin and policy, as Chrome's browser does. That one has committed a navigation, and
    # traversals between the two entries stay within it.
    script = (
        _FIRST_ABOUT_BLANK.replace("SRC", src)
        + """
      frame.contentWindow.kept = true;
      frame.contentWindow.history.pushState(null, '', frame.contentWindow.location.href + '#o');
      const pushed = [frame.contentDocument.URL, history.length];
      history.back();
      await event(frame, 'load');
      const back = [frame.contentDocument.URL, frame.contentWindow.kept === true, access(frame),
                    await image(frame.contentDocument), type(frame)];
      frame.contentWindow.kept = true;
      let popped = event(frame.contentWindow, 'popstate');
      history.forward();
      await popped;
      const forward = [frame.contentDocument.URL, frame.contentWindow.kept === true];
      popped = event(frame.contentWindow, 'popstate');
      history.back();
      await popped;
      return [pushed, back, forward, [frame.contentDocument.URL, frame.contentWindow.kept === true, history.length]];
    """
    )
    assert _evaluate(origin, script, "csp") == [
        ["ORIGIN/page?csp#o", 2],
        [url, False, f"same-origin {url}", "img blocked", "back_forward"],
        ["ORIGIN/page?csp#o", True],
        [url, True, 2],
    ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_initial_about_blank_at_a_fragment_is_made_again_for_its_own_entry(origin: str) -> None:
    # The frame's element sends it to about:blank#start, a fragment of its initial about:blank, which takes the frame's
    # entry. The frame's own script opens the document, which keeps its URL, and pushState() gives it an entry at
    # about:blank#next. The frame has committed no navigation, so the traversal back makes about:blank#start again, of
    # the parent's origin and policy, as Chrome's browser does.
    script = """
      const event = (target, type) => new Promise((resolve) => target.addEventListener(type, resolve, {once: true}));
      const frame = document.createElement('iframe');
      frame.src = 'about:blank#start';
      document.body.appendChild(frame);
      const pushed = event(window, 'message');
      frame.contentWindow.setTimeout("document.open(); document.close(); window.kept = true;"
                                     + "history.pushState(null, '', 'about:blank#next'); parent.postMessage('pushed', '*');");
      await pushed;
      const next = [frame.contentDocument.URL, history.length];
      history.back();
      await event(frame, 'load');
      return [next, [frame.contentDocument.URL, frame.contentWindow.kept === true, access(frame),
                     await image(frame.contentDocument), type(frame)]];
    """
    assert _evaluate(origin, script, "csp") == [
        ["about:blank#next", 2],
        ["about:blank#start", False, "same-origin about:blank#start", "img blocked", "back_forward"],
    ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_that_it_committed_at_once_keeps_an_entry_at_another_url_within_itself(
    origin: str,
) -> None:
    # The parent opens the about:blank that its frame committed at once, which pushState() gives entries at /a and /b.
    # The frame has committed no navigation, and the about:blank made again could not be at /a, so the traversal back
    # to /a stays within the document, where Chrome's browser loads /a as another document, a Known Gap. The traversal
    # on to the about:blank's own entry makes it again, as Chrome's browser does.
    script = (
        _FIRST_ABOUT_BLANK.replace("SRC", "")
        + """
      frame.contentWindow.kept = true;
      frame.contentWindow.history.pushState(null, '', location.origin + '/a');
      frame.contentWindow.history.pushState(null, '', location.origin + '/b');
      const popped = event(frame.contentWindow, 'popstate');
      history.back();
      await popped;
      const back = [frame.contentDocument.URL, frame.contentWindow.kept === true, history.length];
      history.back();
      await event(frame, 'load');
      return [back, [frame.contentDocument.URL, frame.contentWindow.kept === true, access(frame), type(frame)]];
    """
    )
    assert _evaluate(origin, script, "csp") == [
        ["ORIGIN/a", True, 3],
        ["about:blank", False, "same-origin about:blank", "back_forward"],
    ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_under_an_about_blank_that_keeps_an_entry_within_itself_goes_to_its_own_entry(origin: str) -> None:
    # The parent opens the about:blank that its frame committed at once, which pushState() gives an entry at /a. A frame
    # under it goes to /next in that entry, and pushState() gives it one at /next#x, then the about:blank one at /b.
    # Going back two entries keeps the about:blank within itself, at /a, a Known Gap where Chrome's browser loads /a as
    # another document, so the traversal compares its frames too, as for any frame that stays within its document:
    # the one under it goes back to /next within its own document, as that entry has it.
    script = (
        _FIRST_ABOUT_BLANK.replace("SRC", "")
        + """
      frame.contentWindow.kept = true;
      frame.contentWindow.history.pushState(null, '', location.origin + '/a');
      const inner = frame.contentDocument.createElement('iframe');
      frame.contentDocument.body.append(inner);
      inner.src = location.origin + '/next';
      await event(inner, 'load');
      inner.contentWindow.history.pushState(null, '', '#x');
      frame.contentWindow.history.pushState(null, '', location.origin + '/b');
      const before = [frame.contentDocument.URL, inner.contentWindow.location.href, history.length];
      inner.contentWindow.kept = true;
      const popped = event(frame.contentWindow, 'popstate');
      const innerPopped = event(inner.contentWindow, 'popstate');
      history.go(-2);
      await popped;
      await innerPopped;
      return [before, [frame.contentDocument.URL, frame.contentWindow.kept === true,
                       inner.contentWindow.location.href, inner.contentWindow.kept === true]];
    """
    )
    assert _evaluate(origin, script, "csp") == [
        ["ORIGIN/b", "ORIGIN/next#x", 4],
        ["ORIGIN/a", True, "ORIGIN/next", True],
    ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_data_url_loads_again_with_an_opaque_origin_and_its_initiator_s_policies(origin: str) -> None:
    # The data: URL's document, of an opaque origin, takes the parent's img-src 'none' each time that it loads.
    script = """
      const frame = await frameAt('/next', null);
      const url = 'data:text/html,<body><script>' +
          'const i = new Image(); i.onload = () => parent.postMessage("data " + origin + " img loaded", "*");' +
          'i.onerror = () => parent.postMessage("data " + origin + " img blocked", "*");' +
          `i.src = "${location.origin}/img.png";</scr` + 'ipt>';
      await once(frame, 'load', () => { frame.src = url; });
      await until(() => messages.length === 2);
      await once(frame, 'load', () => { frame.src = '/next'; });
      await until(() => messages.length === 3);
      await once(frame, 'load', () => history.back());
      await until(() => messages.length === 4);
      return [...messages, access(frame)];
    """
    assert _evaluate(origin, script, "csp") == [
        "next loaded",
        "data null img blocked",
        "next loaded",
        "data null img blocked",
        "cross-origin SecurityError",
    ]


@pytest.mark.parametrize(
    ("revoke", "expected"),
    [
        pytest.param(False, [["blob loaded"], "same-origin blob:ORIGIN/", 3], id="kept"),
        pytest.param(True, [list[str](), "cross-origin SecurityError", 3], id="revoked"),
    ],
)
@pytest.mark.usefixtures("page_program")
def test_a_frame_s_blob_url_loads_again_from_the_blob_that_it_names_now(
    origin: str, revoke: bool, expected: list[object]
) -> None:
    # The traversal resolves the URL again, as Chrome's browser does, and one revoked since ends in an error page, which
    # takes the entry.
    script = f"""
      const url = URL.createObjectURL(new Blob(
          ['<script>parent.postMessage("blob loaded", "*")</scr' + 'ipt>'], {{type: 'text/html'}}));
      const frame = await frameAt('/next', null);
      await once(frame, 'load', () => {{ frame.src = url; }});
      await once(frame, 'load', () => {{ frame.src = '/next'; }});
      await until(() => messages.length === 3);
      if ({"true" if revoke else "false"}) URL.revokeObjectURL(url);
      messages = [];
      await once(frame, 'load', () => history.back());
      await until(() => messages.length === {0 if revoke else 1});
      return [messages, access(frame).replace(/[0-9a-f-]{{36}}$/, ''), history.length];
    """
    assert _evaluate(origin, script) == expected


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_srcdoc_comes_back_with_its_parent_s_policies_now_and_the_base_url_that_it_had(
    origin: str,
) -> None:
    # The parent's base URL changes, and its policies block images, after the srcdoc first loaded: the srcdoc that the
    # frame comes back to keeps the base URL that it had, as Chrome's entry keeps it, and is held to the policies that
    # the parent has now.
    script = """
      const base = document.createElement('base');
      base.href = 'http://localhost:PORT/based/';
      document.head.appendChild(base);
      const frame = document.createElement('iframe');
      frame.srcdoc = '<body><script>parent.postMessage("srcdoc " + document.baseURI, "*");' +
          'const i = new Image(); i.onload = () => parent.postMessage("img loaded", "*");' +
          'i.onerror = () => parent.postMessage("img blocked", "*"); i.src = "/img.png";</scr' + 'ipt>';
      await once(frame, 'load', () => document.body.appendChild(frame));
      await until(() => messages.length === 2);
      await once(frame, 'load', () => { frame.contentWindow.location = location.origin + '/next'; });
      await until(() => messages.length === 3);
      base.remove();
      const meta = document.createElement('meta');
      meta.httpEquiv = 'Content-Security-Policy';
      meta.content = "img-src 'none'";
      document.head.appendChild(meta);
      await once(frame, 'load', () => history.back());
      await until(() => messages.length === 5);
      return [...messages, type(frame)];
    """.replace("PORT", origin.rsplit(":", 1)[1])
    assert _evaluate(origin, script) == [
        "srcdoc http://localhost:PORT/based/",
        "img loaded",
        "next loaded",
        "srcdoc http://localhost:PORT/based/",
        "img blocked",
        "back_forward",
    ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_srcdoc_comes_back_with_the_base_url_that_its_own_base_element_gave_its_entry(origin: str) -> None:
    # The srcdoc's own <base href="sub/"> gives it the base URL ORIGIN/sub/, against its parent's. Its entry keeps the
    # document's base URL as Blink's commit sends it, <base> and all, so the srcdoc that the frame comes back to resolves
    # its <base> against ORIGIN/sub/, as in Chrome.
    script = """
      const frame = document.createElement('iframe');
      frame.srcdoc = '<base href="sub/"><script>' +
          'parent.postMessage("srcdoc " + location.href + " " + document.baseURI, "*");' +
          'onhashchange = () => parent.postMessage("at " + location.href + " " + document.baseURI, "*");</scr' + 'ipt>';
      await once(frame, 'load', () => document.body.appendChild(frame));
      await until(() => messages.length === 1);
      frame.contentWindow.location.hash = 'x';
      await until(() => messages.length === 2);
      await once(frame, 'load', () => { frame.contentWindow.location = location.origin + '/next'; });
      await until(() => messages.length === 3);
      await once(frame, 'load', () => history.back());
      await until(() => messages.length === 4);
      const back = frame.contentDocument;
      return [...messages, 'back at ' + back.URL + ' ' + back.baseURI, type(frame)];
    """
    assert _evaluate(origin, script) == [
        "srcdoc about:srcdoc ORIGIN/sub/",
        "at about:srcdoc#x ORIGIN/sub/",
        "next loaded",
        "srcdoc about:srcdoc#x ORIGIN/sub/sub/",
        "back at about:srcdoc#x ORIGIN/sub/sub/",
        "back_forward",
    ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_blob_url_comes_back_out_of_its_sandbox_and_on_to_the_query_that_it_gave_itself_there(
    origin: str,
) -> None:
    # In the frame's sandbox, the blob: URL's document has an opaque origin, which lets it give itself a query with the
    # history API. The frame leaves the sandbox, goes to /next and back to the document's first entry, which loads the
    # blob: URL again, of the page's origin now, as in Chrome, and the Page goes on. The traversal on to the entry at
    # the query, of the opaque origin, is to another document, as the two entries' origins differ, which the Page
    # cannot make again at that URL, so it goes nowhere, where Chrome's browser loads its URL as another document,
    # which no Blob answers, a Known Gap.
    script = """
      const url = URL.createObjectURL(new Blob(['<script>' +
          'onmessage = () => { history.pushState(null, "", location.href + "?q"); parent.postMessage("at " + location.href, "*"); };' +
          'onpopstate = () => parent.postMessage("pop " + location.href + " " + origin, "*");' +
          'parent.postMessage("loaded " + location.href + " " + origin, "*");</scr' + 'ipt>'], {type: 'text/html'}));
      const frame = await frameAt(url, 'allow-scripts');
      await until(() => messages.length === 1);
      frame.contentWindow.postMessage('push', '*');
      await until(() => messages.length === 2);
      frame.removeAttribute('sandbox');
      await once(frame, 'load', () => { frame.contentWindow.location = location.origin + '/next'; });
      await until(() => messages.length === 3);
      await once(frame, 'load', () => history.go(-2));
      await until(() => messages.length === 4);
      history.forward();
      await wait(600);
      const at = frame.contentDocument ? frame.contentDocument.URL : 'another origin';
      return [...messages, history.length, at].map((value) => String(value).replace(url, 'BLOB'));
    """
    assert _evaluate(origin, script) == [
        "loaded BLOB null",
        "at BLOB?q",
        "next loaded",
        "loaded BLOB ORIGIN",
        "3",
        "BLOB",
    ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_older_about_blank_entry_goes_on_within_its_document_to_the_url_that_document_open_gave_it_since(
    origin: str,
) -> None:
    # The frame's about:blank has a second entry at about:blank#f. The frame goes to /next and back to the first,
    # which a traversal makes again; the parent opens that document, which moves it to the parent's URL, and it
    # replaces its entry's URL with a fragment of that. The frame goes on to /next and back to the older entry at
    # about:blank#f, which a traversal makes again from the first document's record, and on to the newer entry, within
    # that document, as the entries of one document are, and the Page goes on.
    script = """
      const frame = await frameAt('/next', null);
      await once(frame, 'load', () => { frame.src = 'about:blank'; });
      await once(frame.contentWindow, 'hashchange', () => { frame.contentWindow.location.hash = 'f'; });
      await once(frame, 'load', () => { frame.contentWindow.location = location.origin + '/next'; });
      await once(frame, 'load', () => history.go(-2));
      frame.contentDocument.open();
      frame.contentDocument.close();
      frame.contentWindow.history.replaceState(null, '', frame.contentWindow.location.href + '#r');
      await once(frame, 'load', () => history.go(2));
      await once(frame, 'load', () => history.back());
      const older = frame.contentDocument.URL;
      frame.contentWindow.kept = true;
      await once(frame.contentWindow, 'popstate', () => history.back());
      return [older, frame.contentDocument.URL, frame.contentWindow.kept === true, history.length];
    """
    assert _evaluate(origin, script) == ["about:blank#f", "ORIGIN/page#r", True, 4]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_made_again_in_a_sandbox_leaves_its_entry_of_the_parent_s_origin_for_another_document(
    origin: str,
) -> None:
    # The parent opens the frame's about:blank, which moves it to the parent's URL, and it adds an entry at /pushed
    # with the history API. The frame goes on to /next, a sandbox comes to it, and it goes back to the about:blank's
    # entry, which a traversal makes again with the opaque origin of that sandbox. The entry at /pushed is of the
    # document's sequence, but of another origin than the document's now, so the traversal forward to it does not stay
    # within the document, and the Page goes on. Chrome's browser loads its URL as another document, where the Page
    # goes nowhere, as the about:blank made again could not be at that URL, a Known Gap.
    script = """
      const frame = await frameAt('/next', null);
      await once(frame, 'load', () => { frame.src = 'about:blank'; });
      frame.contentDocument.open();
      frame.contentDocument.close();
      frame.contentWindow.history.pushState(null, '', '/pushed');
      await once(frame, 'load', () => { frame.contentWindow.location = location.origin + '/next'; });
      frame.sandbox = 'allow-scripts';
      await once(frame, 'load', () => history.go(-2));
      const back = access(frame);
      messages = [];
      history.forward();
      await wait(800);
      return [back, access(frame), messages, history.length];
    """
    assert _evaluate(origin, script) == ["cross-origin SecurityError", "cross-origin SecurityError", [], 4]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_srcdoc_made_again_by_a_traversal_has_history_bases_of_its_own(origin: str) -> None:
    # The frame goes from its srcdoc to /next, whose document seven blob: URLs' documents open one after another in a
    # second frame, which gives it eight classes of URL. The frame goes back to the srcdoc's entry, which a traversal
    # makes again, a new document whose history bases are its own, not those of the document that it replaces, so an
    # eighth blob: URL's document opens it too, and the Page goes on, as in Chrome.
    script = """
      const told = (text) => until(() => messages.includes(text));
      const i = document.createElement('iframe');
      i.id = 'target';
      i.srcdoc = '<p>a';
      await once(i, 'load', () => document.body.append(i));
      await once(i, 'load', () => { i.contentWindow.location = location.origin + '/next'; });
      const opener = (n) => URL.createObjectURL(new Blob(['<script>'
          + 'const d = parent.document.getElementById("target").contentDocument; d.open(); d.close();'
          + 'parent.postMessage("opened ' + n + '", "*");</scr' + 'ipt>'], {type: 'text/html'}));
      const o = document.createElement('iframe');
      o.src = opener(1);
      document.body.append(o);
      await told('opened 1');
      for (let n = 2; n <= 7; n++) {
        o.contentWindow.location.replace(opener(n));
        await told('opened ' + n);
      }
      history.back();
      await until(() => i.contentDocument && i.contentDocument.URL === 'about:srcdoc');
      const back = i.contentDocument.URL;
      o.contentWindow.location.replace(opener(8));
      await told('opened 8');
      return [back, messages, history.length];
    """
    assert _evaluate(origin, script) == [
        "about:srcdoc",
        ["next loaded", *[f"opened {n}" for n in range(1, 9)]],
        2,
    ]


# A document of the page's origin in a second frame, a blob: URL's, which opens the first frame's document when the
# page asks, so that document.open() gives that document the blob: URL.
_OPEN_FROM_A_BLOB_URL = """
  const o = document.createElement('iframe');
  o.src = URL.createObjectURL(new Blob(['<script>onmessage = () => {'
      + ' const d = parent.document.getElementById("target").contentDocument; d.open(); d.close(); };</scr' + 'ipt>'],
      {type: 'text/html'}));
  await once(o, 'load', () => document.body.append(o));
  opener = o.contentWindow.location.href;
  o.contentWindow.postMessage('open', '*');
"""
_OPEN_FROM_THE_PAGE = "i.contentDocument.open(); i.contentDocument.close();"


@pytest.mark.parametrize(
    ("load", "opens", "own"),
    [
        pytest.param("i.src = 'about:blank?q';", _OPEN_FROM_THE_PAGE, "about:blank?q", id="about-blank-query"),
        pytest.param("i.src = 'about:blank#f';", _OPEN_FROM_THE_PAGE, "about:blank#f", id="about-blank-fragment"),
        pytest.param("i.srcdoc = '<p>a';", _OPEN_FROM_THE_PAGE, "about:srcdoc", id="srcdoc"),
        pytest.param(
            "blob = URL.createObjectURL(new Blob(['<p>a'], {type: 'text/html'})); i.src = blob + '#f';",
            _OPEN_FROM_THE_PAGE,
            "BLOB#f",
            id="blob-url-fragment",
        ),
        pytest.param("i.src = '/next';", _OPEN_FROM_A_BLOB_URL, "ORIGIN/next", id="http"),
    ],
)
@pytest.mark.usefixtures("page_program")
def test_a_frame_s_document_reloaded_at_its_own_entry_goes_on_within_itself_to_the_url_that_document_open_gave_it(
    origin: str, load: str, opens: str, own: str
) -> None:
    # The frame goes from a data: URL's document to its local document, which document.open() moves to its opener's
    # URL and which makes an entry at a fragment of that, goes back within itself to its own entry and reloads it, which
    # keeps its document sequence, and the new document goes forward within itself to the entry at the opener's URL,
    # and the Page goes on, as in Chrome.
    script = f"""
      let blob = null;
      let opener = location.href;
      const i = document.createElement('iframe');
      i.id = 'target';
      i.src = 'data:text/html,start';
      await once(i, 'load', () => document.body.append(i));
      await once(i, 'load', () => {{ {load} }});
      {opens}
      await until(() => i.contentDocument.URL === opener);
      const state = () => {{
        let url = i.contentDocument.URL;
        if (blob) url = url.replace(blob, 'BLOB');
        return url.replace(opener.split('#')[0], 'OPENER');
      }};
      await once(i.contentWindow, 'hashchange', () => {{ i.contentWindow.location.hash = 'x'; }});
      await once(i.contentWindow, 'popstate', () => history.back());
      const back = state();
      await once(i, 'load', () => i.contentWindow.location.reload());
      const reloaded = state();
      i.contentWindow.kept = true;
      await once(i.contentWindow, 'popstate', () => history.forward());
      return [back, reloaded, state(), i.contentWindow.kept === true, history.length];
    """
    assert _evaluate(origin, script) == [own, own, "OPENER#x", True, 3]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_data_url_reloaded_at_its_own_entry_goes_on_to_the_query_that_it_gave_itself(origin: str) -> None:
    # The data: URL's document gives itself a query with the history API, goes back within itself and reloads, and
    # then goes forward to the entry at the query, which the reload left of another opaque origin than the document's,
    # so it loads that URL as another document, and the Page goes on, as in Chrome.
    script = """
      const url = 'data:text/html,' + encodeURIComponent(`<script>
        parent.postMessage('load ' + location.href, '*');
        onpopstate = () => parent.postMessage('pop ' + location.href, '*');
        onmessage = (e) => e.data === 'push' ? history.pushState(null, '', location.href + '?q') : location.reload();
      </scr` + 'ipt>');
      const i = document.createElement('iframe');
      i.src = url;
      await once(i, 'load', () => document.body.append(i));
      await until(() => messages.length === 1);
      i.contentWindow.postMessage('push', '*');
      await until(() => history.length === 2);
      history.back();
      await until(() => messages.length === 2);
      await once(i, 'load', () => i.contentWindow.postMessage('reload', '*'));
      await until(() => messages.length === 3);
      await once(i, 'load', () => history.forward());
      await until(() => messages.length === 4);
      return [...messages, history.length].map((value) => String(value).replace(url, 'DATA'));
    """
    assert _evaluate(origin, script) == ["load DATA", "pop DATA", "load DATA", "load DATA?q", "2"]


# What a frame's about:blank and data: URL's document say of an image of the page's origin, from the parent.
_IMAGE_OF_ABOUT_BLANK = "image(frame.contentDocument)"
_IMAGE_OF_DATA_URL = (
    "(messages = [], frame.contentWindow.postMessage('image', '*'),"
    " until(() => messages.length).then(() => messages[0]))"
)
_DATA_URL_THAT_TELLS_OF_AN_IMAGE = (
    "'data:text/html,<script>onmessage = () => { const i = new Image();'"
    ' + \'i.onload = () => parent.postMessage("img loaded", "*");\''
    ' + \'i.onerror = () => parent.postMessage("img blocked", "*");\''
    " + `i.src = \"${location.origin}/img.png\"; };</scr` + 'ipt>'"
)


@pytest.mark.parametrize(
    ("url", "tells"),
    [
        pytest.param("'about:blank'", _IMAGE_OF_ABOUT_BLANK, id="about-blank"),
        pytest.param(_DATA_URL_THAT_TELLS_OF_AN_IMAGE, _IMAGE_OF_DATA_URL, id="data-url"),
    ],
)
@pytest.mark.usefixtures("page_program")
def test_a_frame_s_local_document_comes_back_with_the_policies_that_it_took_then(
    origin: str, url: str, tells: str
) -> None:
    # The parent blocks images only after the frame's document first loaded, and the document that the frame comes
    # back to keeps the policies that it took then, none, as Chrome's entry keeps them, where the parent's own are now
    # img-src 'none'.
    script = f"""
      const frame = await frameAt('/next', null);
      await once(frame, 'load', () => {{ frame.src = {url}; }});
      const first = await {tells};
      const meta = document.createElement('meta');
      meta.httpEquiv = 'Content-Security-Policy';
      meta.content = "img-src 'none'";
      document.head.appendChild(meta);
      await once(frame, 'load', () => {{ frame.src = '/next'; }});
      await once(frame, 'load', () => history.back());
      return [first, await {tells}, await image(document)];
    """
    assert _evaluate(origin, script) == ["img loaded", "img loaded", "img blocked"]


@pytest.mark.parametrize(
    ("before", "after", "expected"),
    [
        pytest.param("img-src 'none'", None, "img blocked", id="required-then"),
        pytest.param(None, "img-src 'none'", "img loaded", id="required-since"),
    ],
)
@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_comes_back_with_the_policy_that_its_csp_attribute_required_then(
    origin: str, before: str | None, after: str | None, expected: str
) -> None:
    # CSP Embedded Enforcement's policy is among those that the entry kept, so a change of the csp attribute since
    # changes nothing of the about:blank that the frame comes back to.
    script = f"""
      const frame = await frameAt('/next', null);
      const set = (value) => value === null ? frame.removeAttribute('csp') : frame.setAttribute('csp', value);
      set({json.dumps(before)});
      await once(frame, 'load', () => {{ frame.src = 'about:blank'; }});
      const first = await image(frame.contentDocument);
      frame.removeAttribute('csp');
      await once(frame, 'load', () => {{ frame.src = '/next'; }});
      set({json.dumps(after)});
      await once(frame, 'load', () => history.back());
      return [first, await image(frame.contentDocument), frame.contentDocument.URL];
    """
    assert _evaluate(origin, script) == [
        "img blocked" if before else "img loaded",
        expected,
        "about:blank",
    ]


# The first entry of a frame's document that the Page made, by the frame's navigation. A data: URL's document, whose
# origin is opaque, tells its parent its URL, as the parent cannot read it, and changes its own URL when the parent asks.
_LOCAL_DOCUMENTS = {
    "about-blank": "i.src = 'about:blank';",
    "srcdoc": "i.srcdoc = '<p>a';",
    "data-url": """i.src = 'data:text/html,' + encodeURIComponent(`<script>
      const report = () => parent.postMessage(location.href, '*');
      onhashchange = report;
      onpopstate = report;
      onmessage = (e) => {
        if (e.data === 'fragment') {
          location.hash = 'x';
        } else {
          history.pushState(null, '', location.href + '?q');
          report();
        }
      };
      report();
    </scr` + 'ipt>');""",
    "blob-url": "i.src = URL.createObjectURL(new Blob(['<p>a'], {type: 'text/html'}));",
}
# What makes a second entry of that document, or changes its first: a fragment, the history API, at a query where
# the document's origin lets it, the opaque one of a data: URL's, and else at a fragment, and document.open() from the
# parent, which moves the document to its parent's URL, with a fragment then or a replaceState() of its entry.
_CHANGES = {
    "none": "",
    "fragment": "i.contentWindow.location.hash = 'x';",
    # An absolute URL, as about:blank and a srcdoc resolve a relative one against their parent's base URL.
    "push-state": "i.contentWindow.history.pushState(null, '', i.contentWindow.location.href + '#p');",
    "opened": "i.contentDocument.open(); i.contentDocument.close(); i.contentWindow.location.hash = 'x';",
    "opened-replaced": (
        "i.contentDocument.open(); i.contentDocument.close();"
        " i.contentWindow.history.replaceState(null, '', i.contentWindow.location.href + '#r');"
    ),
}
_DATA_URL_CHANGES = {
    "none": "",
    "fragment": "i.contentWindow.postMessage('fragment', '*');",
    "push-state": "i.contentWindow.postMessage('query', '*');",
}
# The changes that leave each entry at a URL that the document may take again, whose traversals each commit.
_CHANGES_WITHIN = ("none", "fragment", "push-state")


@pytest.mark.parametrize(
    ("document", "change", "parent", "leaves"),
    [
        *[
            pytest.param(document, change, "page", True, id=f"{document}-{change}")
            for document in _LOCAL_DOCUMENTS
            for change in _CHANGES_WITHIN
        ],
        # A data: URL's document is cross-origin to every other, so none opens it.
        *[
            pytest.param(document, change, parent, True, id=f"{document}-{change}-by-{parent}")
            for document in _LOCAL_DOCUMENTS
            if document != "data-url"
            for change in _CHANGES
            if change not in _CHANGES_WITHIN
            for parent in ("page", "blob-url")
        ],
        # And the opened document's traversals between its own entry and the one at its parent's URL.
        *[
            pytest.param(document, "opened", parent, False, id=f"{document}-opened-by-{parent}-within")
            for document in _LOCAL_DOCUMENTS
            if document != "data-url"
            for parent in ("page", "blob-url")
        ],
    ],
)
@pytest.mark.usefixtures("page_program")
def test_a_frame_s_traversals_among_its_local_entries_commit_or_go_nowhere(
    origin: str, document: str, change: str, parent: str, leaves: bool
) -> None:
    # The frame, in the page or in a blob: URL's document, goes to data:,start, then to its local document, which may
    # make a second entry of itself, and then, if it `leaves`, to data:,z, and then back and forward from each of those
    # entries to each other. The Page goes on, and each traversal commits its entry, as Chrome's does, or, from another
    # document to an entry that document.open() moved, at its parent's URL, which Chrome loads, or to an entry of a
    # srcdoc that it moved, which Chrome makes again, goes nowhere, a Known Gap.
    changes = _DATA_URL_CHANGES if document == "data-url" else _CHANGES
    run = f"""
      async function run() {{
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        // The limit counts the waits, not the time, so that a stall of the main thread takes one of them alone.
        const until = async (check, limit = 5000) => {{
          for (let waited = 0; !check() && waited < limit; waited += 10) await wait(10);
        }};
        const i = document.createElement('iframe');
        document.body.append(i);
        // What the frame's document is: its URL, or the one that a data: URL's document told last.
        let reported = null;
        addEventListener('message', (e) => {{
          if (e.source === i.contentWindow) {{
            reported = e.data;
          }}
        }});
        const state = () => {{
          const d = i.contentDocument;
          return d ? d.URL.replace(location.href.split('#')[0], 'PARENT') : reported;
        }};
        // The frame's next load, and what its document is then, which a data: URL's document has told.
        let loads = 0;
        i.addEventListener('load', () => ++loads);
        const load = async (start) => {{
          const before = loads;
          reported = null;
          start();
          await until(() => loads > before && state() !== null);
        }};
        const data = (text) =>
            'data:text/html,' + encodeURIComponent(
                '<script>parent.postMessage(location.href, "*")</scr' + 'ipt>' + text);
        await load(() => {{ i.src = data('start'); }});
        await load(() => {{ {_LOCAL_DOCUMENTS[document]} }});
        const states = [state()];
        const length = history.length;
        {changes[change]}
        if ({json.dumps(change in ("fragment", "push-state", "opened"))}) {{
          await until(() => history.length > length && state() !== states[0]);
        }} else {{
          await wait(300);
        }}
        if (history.length > length) {{
          states.push(state());
        }} else {{
          states[0] = state();
        }}
        if ({json.dumps(leaves)}) {{
          await load(() => {{ i.contentWindow.location.href = data('z'); }});
          states.push(state());
        }}
        let at = states.length - 1;
        const seen = [];
        for (const delta of states.length === 3 ? [-2, 1, -1, 2, -1, 1] : [-1, 1, -1, 1]) {{
          const before = loads;
          // What a data: URL's document told the last time that it was here does not count for the next.
          if (i.contentDocument !== null) reported = null;
          const leaving = {json.dumps(leaves)} && Math.max(at, at + delta) === states.length - 1;
          history.go(delta);
          at += delta;
          // With document.open(), some go nowhere.
          const limit = {5000 if change in _CHANGES_WITHIN else 300};
          await until(() => (!leaving || loads > before) && state() === states[at], limit);
          seen.push([at, state()]);
        }}
        return [states, seen];
      }}
    """
    if parent == "page":
        script = run + "return await run();"
    else:
        script = (
            f"const source = {json.dumps(run)};"
            """
            const f = document.createElement('iframe');
            document.body.append(f);
            f.src = URL.createObjectURL(new Blob(
                ['<body><script>' + source + 'run().then((result) => window.done = result)</scr' + 'ipt>'],
                {type: 'text/html'}));
            for (let waited = 0; !f.contentWindow.done && waited < 8000; waited += 100) {
              await wait(100);
            }
            return f.contentWindow.done;
            """
        )
    result = _evaluate(origin, script)

    assert isinstance(result, list)
    states, seen = cast(list[list[Any]], result)
    # Each change that adds an entry made a second one of the document.
    assert len(states) == (1 if change in {"none", "opened-replaced"} else 2) + leaves, states
    assert None not in states, states
    own = states[:-1] if leaves else states
    before = states[-1]
    for at, observed in seen:
        target = states[at]
        goes_nowhere = (
            change not in _CHANGES_WITHIN
            and before not in own
            and target in own
            and (document == "srcdoc" or target.startswith("PARENT"))
        )
        assert observed == (before if goes_nowhere else target), (at, observed, before, states)
        before = observed
