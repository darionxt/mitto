"""Tests of a frame's traversals to the entries of documents that the Page made without the network, on a local server.

The page is at /page, which with ?csp sends a Content-Security-Policy of img-src 'none'. /next posts "next loaded" to
its parent, /self-blank posts "self-blank loaded" and then goes to about:blank on its own, and /img.png is an image.
Each test holds a frame's documents to what headless Chrome for Testing 157.0.8103.79 gave for the same script on the
same page: an about:blank keeps the origin and the policies that it took of the document that started it and takes
the frame's sandbox as it is now, a data: or blob: URL loads again, from the Blob that the URL names now, and a srcdoc
loads the iframe's srcdoc with its parent's policies as they are now and the base URL that its entry kept.
"""

import base64
import http.server
import threading
import urllib.parse
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
# A 1x1 PNG, which loads where no policy blocks it.
_PNG = base64.b64decode(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg=="
)
# The helpers of each script: a wait, the messages that the frames post, whether the parent reaches a frame's
# document, and what an image in a document does.
_HELPERS = """
  const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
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
    document.body.appendChild(frame);
    await wait(400);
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
    """The origin of a server on 127.0.0.1 with the page, /next, /self-blank and the image."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            path = urllib.parse.urlsplit(self.path)
            headers: dict[str, str] = {}
            if path.path == "/page":
                body, content_type = b"<!doctype html><title>t</title><body>", "text/html"
                if "csp" in urllib.parse.parse_qs(path.query, keep_blank_values=True):
                    headers["Content-Security-Policy"] = "img-src 'none'"
            elif path.path == "/next":
                body = b"<!doctype html><script>parent.postMessage('next loaded', '*');</script>"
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
        return [_anonymized(item, origin) for item in value]  # pyright: ignore[reportUnknownVariableType]
    return value


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_comes_back_with_its_initiator_s_origin_and_policies(origin: str) -> None:
    # The parent, under img-src 'none', sends its frame to about:blank, which takes the policy, and the frame comes
    # back to it from another document: a new about:blank of the parent's origin, held to the same policy, whose
    # navigation is a traversal's.
    script = """
      const frame = await frameAt('/next', null);
      frame.contentWindow.location = 'about:blank';
      await wait(400);
      const first = [access(frame), await image(frame.contentDocument)];
      frame.contentWindow.location = '/next';
      await wait(400);
      history.back();
      await wait(800);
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
      await wait(400);
      const first = access(frame);
      frame.src = '/next';
      await wait(400);
      history.back();
      await wait(800);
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
      frame.src = 'about:blank';
      await wait(400);
      const first = access(frame);
      frame.src = '/next';
      await wait(400);
      const after = {after};
      if (after === null) frame.removeAttribute('sandbox'); else frame.sandbox = after;
      history.back();
      await wait(800);
      return [first, access(frame)];
    """
    assert _evaluate(origin, script) == expected


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_data_url_loads_again_with_an_opaque_origin_and_its_initiator_s_policies(origin: str) -> None:
    # The data: URL's document, of an opaque origin, takes the parent's img-src 'none' each time that it loads.
    script = """
      const frame = await frameAt('/next', null);
      frame.src = 'data:text/html,<body><script>' +
          'const i = new Image(); i.onload = () => parent.postMessage("data " + origin + " img loaded", "*");' +
          'i.onerror = () => parent.postMessage("data " + origin + " img blocked", "*");' +
          `i.src = "${location.origin}/img.png";</scr` + 'ipt>';
      await wait(400);
      frame.src = '/next';
      await wait(400);
      history.back();
      await wait(800);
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
        pytest.param(True, [[], "cross-origin SecurityError", 3], id="revoked"),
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
      frame.src = url;
      await wait(400);
      frame.src = '/next';
      await wait(400);
      if ({"true" if revoke else "false"}) URL.revokeObjectURL(url);
      messages = [];
      history.back();
      await wait(800);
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
      document.body.appendChild(frame);
      await wait(400);
      frame.contentWindow.location = location.origin + '/next';
      await wait(400);
      base.remove();
      const meta = document.createElement('meta');
      meta.httpEquiv = 'Content-Security-Policy';
      meta.content = "img-src 'none'";
      document.head.appendChild(meta);
      history.back();
      await wait(800);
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


# What a frame's about:blank and data: URL's document say of an image of the page's origin, from the parent.
_IMAGE_OF_ABOUT_BLANK = "image(frame.contentDocument)"
_IMAGE_OF_DATA_URL = "(messages = [], frame.contentWindow.postMessage('image', '*'), wait(300).then(() => messages[0]))"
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
      frame.src = {url};
      await wait(400);
      const first = await {tells};
      const meta = document.createElement('meta');
      meta.httpEquiv = 'Content-Security-Policy';
      meta.content = "img-src 'none'";
      document.head.appendChild(meta);
      frame.src = '/next';
      await wait(400);
      history.back();
      await wait(800);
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
      set({"null" if before is None else repr(before)});
      frame.src = 'about:blank';
      await wait(400);
      const first = await image(frame.contentDocument);
      frame.removeAttribute('csp');
      frame.src = '/next';
      await wait(400);
      set({"null" if after is None else repr(after)});
      history.back();
      await wait(800);
      return [first, await image(frame.contentDocument), frame.contentDocument.URL];
    """
    assert _evaluate(origin, script) == [
        "img blocked" if before else "img loaded",
        expected,
        "about:blank",
    ]
