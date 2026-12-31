"""Replaying a Recording Case: what a Session asks for to produce it, as far as the public API reaches.

A replay does what a caller of the public API can do today, and what it cannot do shows up as gaps. So when a Session
gains something a case needs, the replay here passes it on, and those gaps leave the known-gaps list. See docs/parity.md.
"""

import time
from dataclasses import dataclass, field
from urllib.parse import urlsplit

from mitto import RequestError, RequestKind, Session
from mitto._errors import PageTimeoutError
from mitto._native import PrivateSettings
from mitto._page import Page
from mitto._request import BodyOptions
from tools.capture import (
    CASES,
    CLICK_CASES,
    CLICK_RUNS,
    CLICKS_START_PATH,
    CLIENT_HINTS_PLAIN_HTTP_START_PATH,
    COOKIE_SET_PATH,
    CREDENTIALS_COOKIE_SET_PATH,
    CROSS_SITE_HOST,
    DOCUMENT_CASES,
    DOCUMENT_PATH,
    DOCUMENT_RUNS,
    DOCUMENTS_FORMS_PATH,
    DOCUMENTS_FRAMES_PATH,
    DOCUMENTS_START_PATH,
    FORMS_PATH,
    FRAMESET_PATH,
    HINTS_ASKED,
    HTTP1,
    HTTP2,
    HTTP3,
    IFRAME_FORMS_PATH,
    PLAIN_HTTP,
    PROXIED_HTTP1,
    PROXIED_HTTP2,
    RUNS,
    SAME_SITE_HOST,
    START_PATH,
    STYLE_CASES,
    STYLE_CSS_MODULES_DONE_PATH,
    STYLE_IMAGES_AND_FONTS_DONE_PATH,
    STYLE_PAINT_WORKLETS_DONE_PATH,
    STYLE_PRIORITY_PATH,
    STYLE_RUNS,
    STYLE_START_PATH,
    XSLT_FRAME_PATH,
    CaptureServer,
    Run,
)

_PATHS = {case.name: case.path for case in (*CASES, *DOCUMENT_CASES, *STYLE_CASES, *CLICK_CASES)}
_POST = "POST"
_TEXT: BodyOptions = {"data": "text body"}
_JSON: BodyOptions = {"json": {"json": "body"}}
_FORM_FIELDS = {"name": "mitto", "a b&c": "d e&f+g"}
# Longer than a Page takes to load a case page and navigate from it, even on a busy runner.
_PAGE_TIMEOUT_SECONDS = 30.0
# What the person recording did on a page that shows a "next" link once it is ready: click it, here with no user's
# activation.
_CLICK_NEXT = """new Promise((resolve) => {
  const next = document.getElementById("next");
  const click = () => { next.click(); resolve(); };
  if (!next.hidden) {
    click();
    return;
  }
  new MutationObserver((records, observer) => {
    if (!next.hidden) {
      observer.disconnect();
      click();
    }
  }).observe(next, {attributes: true});
})"""

# What a page shows once its own script has seen each of its requests end, and the person recording could go on.
_NEXT_SHOWN = """new Promise((resolve) => {
  const next = document.getElementById("next");
  if (!next.hidden) {
    resolve();
    return;
  }
  new MutationObserver((records, observer) => {
    if (!next.hidden) {
      observer.disconnect();
      resolve();
    }
  }).observe(next, {attributes: true});
})"""

# Where the middle of that element is in the viewport.
_NEXT_PLACE = """(() => {
  const box = document.getElementById("next").getBoundingClientRect();
  return [box.left + box.width / 2, box.top + box.height / 2];
})()"""

# The start page's script asks for its cases one after another, and last for the page of navigation_location, where it
# sets location, and the pages after it navigate on, as navigation_location's replay follows them.
_START_LAST_PATH = _PATHS["navigation_location"]
# How long a Page's document stays where it is before a replay takes it that it navigates no further.
_SETTLED_SECONDS = 3.0
# How often a replay looks for the request that ends a page that does not navigate.
_POLL_SECONDS = 0.1


@dataclass(frozen=True, slots=True)
class Replay:
    """What a Session asks for to produce one Recording Case.

    Attributes:
        kind: The Request Kind to ask for.
        method: The HTTP method.
        host: The name to ask for, or nothing for the name the case's run starts at.
        start: The name of the case to ask for, if asking for that is what makes this one: the first hop of a redirect
            chain for a later hop, and what goes through a tunnel for what opens the tunnel.
        before: The paths to ask for first, on the same Session and with the same kind.
        asks: The paths to navigate to first, on the same Session and from no page, so that their origin asks for hints,
            or so that they set the cookies that the case carries.
        asks_host: The name to navigate to for `asks`, or nothing for the name the case's run starts at.
        body: What makes the body, from what the page's form or script gives Chrome in tools/capture/cases.py.
        page: The path of the page the request came from in tools/capture/cases.py, or nothing for what a request with no
            Initiator is.
        page_host: The name of that page, or nothing for the name the case's run starts at.
        cache: Whether the Session has a cache in a directory, as the Chrome that recorded the case had, for a case that
            needs one to show what it is about.
        credentials: The credentials mode that the page's fetch() asked for, or nothing for the kind's own.
        mode: The mode that the page's fetch() asked for, or nothing for the kind's own.
        made_by_a_page: The issue that makes a Page make this request, for a case that only a page makes in a way that a
            caller cannot say, such as a navigation that no user started. No check replays it until that issue clears
            this: replaying it through a Page, or making the Page do what its replay through a Page here asks.
        through_page: Whether a Page makes the request, as the case's page made it: the Page opens at `page`, runs
            `page_script`, if there is one, clicks as a user if `clicks_as_user` says so, stays until the server has had
            a request for `until`, if there is one, and for a navigation its document navigates until a navigation lands
            at `lands_at`.
        page_script: What the Page runs then, for a page whose own script stops at what a Page does not do yet: the step
            of that script that makes the request.
        lands_at: The case whose page the navigation ends at, for a hop of a redirect, or nothing for the case itself.
        clicks: The paths of the pages, in order, where the person recording clicked the page's "next" link: once the
            Page's document is at each, the Page clicks it, with no user's activation, once the page shows it.
        clicks_as_user: Whether the Page clicks the "next" element of the page it opens at, once the page shows it, as
            the clicker of a recording does: with the mouse, so that the click's user activation makes the navigation
            that it starts, or the window that it opens, the user's.
        until: The path that the page's own script asks for last: the Page stays open until the server has had a request
            for it, by when every other request of the page has ended. That one is still under way, so that a Page which
            closed then could cancel it. `settles` or `shows_next` says how it waits for the end, unless the page loads
            only once the answer has come, which opening the Page waits for. For a navigation, the path that the window
            it went in asks for last, in a window that the page opened, where the Page's own document stays.
        settles: Whether the Page then stays until its document has navigated no further for a while, for a page whose
            own script navigates on once it has asked for the request, or still has requests under way, so that closing
            the Page cancels none of them.
        shows_next: Whether the Page then stays until the page shows its "next" link, for a page that asks for nothing
            more once its own script has seen each of its requests end, so that closing the Page cancels none.
    """

    kind: RequestKind
    method: str = "GET"
    host: str | None = None
    start: str | None = None
    before: tuple[str, ...] = ()
    asks: tuple[str, ...] = ()
    asks_host: str | None = None
    body: BodyOptions = field(default_factory=BodyOptions)
    page: str | None = None
    page_host: str | None = None
    cache: bool = False
    credentials: str | None = None
    mode: str | None = None
    made_by_a_page: int | None = None
    through_page: bool = False
    page_script: str | None = None
    lands_at: str | None = None
    clicks: tuple[str, ...] = ()
    clicks_as_user: bool = False
    until: str | None = None
    settles: bool = False
    shows_next: bool = False


def _hops(prefix: str, kind: RequestKind, page: str) -> dict[str, Replay]:
    return {f"{prefix}_{hop}": Replay(kind, start=f"{prefix}_1", page=page) for hop in range(1, 5)}


def _client_hints_replays() -> dict[str, Replay]:
    """Return what produces each case of the client hints runs, after the page's origin has asked."""
    first = _PATHS["client_hints_first"]
    asks = (first,)
    replays = {
        "client_hints_first": Replay(RequestKind.NAVIGATION),
        "client_hints_fetch_post": Replay(RequestKind.FETCH, _POST, body=_TEXT, asks=asks, page=first),
        "client_hints_navigation": Replay(RequestKind.NAVIGATION, asks=asks, page=first),
        "client_hints_navigation_same_site": Replay(
            RequestKind.NAVIGATION, host=SAME_SITE_HOST, asks=asks, page=_PATHS["client_hints_navigation"]
        ),
        "client_hints_navigation_cross_site": Replay(
            RequestKind.NAVIGATION,
            host=CROSS_SITE_HOST,
            asks=asks,
            page=_PATHS["client_hints_navigation_same_site"],
            page_host=SAME_SITE_HOST,
        ),
        "client_hints_navigation_back": Replay(
            RequestKind.NAVIGATION,
            asks=asks,
            page=_PATHS["client_hints_navigation_cross_site"],
            page_host=CROSS_SITE_HOST,
        ),
        "client_hints_form": Replay(
            RequestKind.NAVIGATION,
            _POST,
            body={"data": {"name": "mitto", "a b&c": "d e&f+g"}},
            asks=asks,
            page=_PATHS["client_hints_navigation_back"],
        ),
        "client_hints_critical": Replay(
            RequestKind.NAVIGATION, host=CROSS_SITE_HOST, page=HINTS_ASKED[-1].navigation.path
        ),
        "client_hints_plain_http_fetch": Replay(
            RequestKind.FETCH, asks=(CLIENT_HINTS_PLAIN_HTTP_START_PATH,), page=CLIENT_HINTS_PLAIN_HTTP_START_PATH
        ),
        "client_hints_plain_http_navigation": Replay(
            RequestKind.NAVIGATION, asks=(CLIENT_HINTS_PLAIN_HTTP_START_PATH,), page=CLIENT_HINTS_PLAIN_HTTP_START_PATH
        ),
    }
    for kind, suffix in (
        (RequestKind.SCRIPT, "script"),
        (RequestKind.IMAGE, "image"),
        (RequestKind.FETCH, "fetch"),
    ):
        replays[f"client_hints_{suffix}"] = Replay(kind, asks=asks, page=first)
        replays[f"client_hints_{suffix}_same_site"] = Replay(kind, host=SAME_SITE_HOST, asks=asks, page=first)
        replays[f"client_hints_{suffix}_cross_site"] = Replay(kind, host=CROSS_SITE_HOST, asks=asks, page=first)
    for hop in range(1, 5):
        replays[f"client_hints_redirect_fetch_{hop}"] = Replay(
            RequestKind.FETCH, start="client_hints_redirect_fetch_1", asks=asks, page=first
        )
    for hop in range(1, 6):
        replays[f"client_hints_redirect_navigation_{hop}"] = Replay(
            RequestKind.NAVIGATION,
            start="client_hints_redirect_navigation_1",
            asks=asks,
            page=_PATHS["client_hints_form"],
        )
    for asked in HINTS_ASKED:
        page_asks = (asked.path,)
        replays[asked.fetch.name] = Replay(RequestKind.FETCH, asks=page_asks, page=asked.path)
        replays[asked.post.name] = Replay(RequestKind.FETCH, _POST, body=_TEXT, asks=page_asks, page=asked.path)
        replays[asked.navigation.name] = Replay(RequestKind.NAVIGATION, asks=page_asks, page=asked.path)
    return replays


def _document_replays() -> dict[str, Replay]:
    """Return what produces each case of the documents runs, as far as a Session reaches.

    A page's own request names its page as the Initiator here, as a caller's does. A case that only a page makes in a way a
    caller cannot say, such as a worker's request, one of a frame of another site, a navigation that no user started, or
    what a document's markup asks for in Blink's order and priorities, names the issue that makes a Page make it.
    """
    start = DOCUMENTS_START_PATH
    frame = _PATHS["frame_cross_site"]
    return {
        "style": Replay(RequestKind.STYLE, page=start),
        "style_import": Replay(RequestKind.STYLE, page=_PATHS["style"]),
        "style_cross_site": Replay(RequestKind.STYLE, host=CROSS_SITE_HOST, page=start),
        "font": Replay(RequestKind.FONT, page=_PATHS["style"]),
        "font_cross_site": Replay(RequestKind.FONT, host=CROSS_SITE_HOST, page=_PATHS["style"]),
        "module": Replay(RequestKind.MODULE, page=start),
        "module_static_import": Replay(RequestKind.MODULE, page=_PATHS["module"]),
        "module_dynamic_import": Replay(RequestKind.MODULE, page=_PATHS["module"]),
        "module_cross_site": Replay(RequestKind.MODULE, host=CROSS_SITE_HOST, page=start),
        "module_json": Replay(RequestKind.MODULE_JSON, page=_PATHS["module"]),
        # RequestKind.MODULE_TEXT comes with the Chrome 158 run, when the Supported Window becomes 156-158, by the
        # owner's choice of 2026-11-19: Chrome 155 has no text modules, so no Baseline of 155 holds one.
        "module_text": Replay(RequestKind.MODULE, page=_PATHS["module"], made_by_a_page=291),
        # An feImage asks for its image as an img does, and a use element for its other document as an image in mode
        # same-origin, from the Page's document.
        "svg_fe_image": Replay(RequestKind.IMAGE, page=start, through_page=True, until=_START_LAST_PATH, settles=True),
        "svg_use": Replay(RequestKind.IMAGE, page=start, through_page=True, until=_START_LAST_PATH, settles=True),
        "xhr_get": Replay(RequestKind.XHR, page=start),
        "xhr_get_cross_site": Replay(RequestKind.XHR, host=CROSS_SITE_HOST, page=start),
        "xhr_post_text": Replay(RequestKind.XHR, _POST, body=_TEXT, page=start),
        # Blink gives a synchronous request a priority that a caller cannot say.
        "xhr_get_sync": Replay(RequestKind.XHR, page=start, through_page=True, until=_START_LAST_PATH, settles=True),
        "xhr_post_text_sync": Replay(
            RequestKind.XHR, _POST, body=_TEXT, page=start, through_page=True, until=_START_LAST_PATH, settles=True
        ),
        # A style sheet's loads wait as a synchronous request does, and document() asks as a fetch() in mode
        # same-origin does.
        "xslt_import": Replay(RequestKind.XSLT, page=start, through_page=True, until=_START_LAST_PATH, settles=True),
        "xslt_include": Replay(RequestKind.XSLT, page=start, through_page=True, until=_START_LAST_PATH, settles=True),
        "xslt_document": Replay(RequestKind.FETCH, page=start, through_page=True, until=_START_LAST_PATH, settles=True),
        "worker": Replay(RequestKind.WORKER, page=start),
        # The worker's script asks for both.
        "worker_import_scripts": Replay(
            RequestKind.SCRIPT, page=start, through_page=True, until=_START_LAST_PATH, settles=True
        ),
        "worker_fetch": Replay(RequestKind.FETCH, page=start, through_page=True, until=_START_LAST_PATH, settles=True),
        "worker_module": Replay(RequestKind.WORKER, page=start),
        "worker_blob_fetch": Replay(
            RequestKind.FETCH, page=start, through_page=True, until=_START_LAST_PATH, settles=True
        ),
        "beacon_text": Replay(RequestKind.BEACON, _POST, body=_TEXT, page=start),
        "beacon_blob": Replay(RequestKind.BEACON, _POST, body={"data": b"blob body"}, page=start),
        "beacon_form_data": Replay(
            RequestKind.BEACON, _POST, body={"data": {"name": "mitto"}, "files": {}}, page=start
        ),
        "beacon_text_cross_site": Replay(RequestKind.BEACON, _POST, host=CROSS_SITE_HOST, body=_TEXT, page=start),
        "fetch_later": Replay(RequestKind.FETCH, page=start),
        "preflight": Replay(
            RequestKind.FETCH, _POST, host=CROSS_SITE_HOST, start="fetch_post_json_cross_site", body=_JSON, page=start
        ),
        "fetch_post_json_cross_site": Replay(RequestKind.FETCH, _POST, host=CROSS_SITE_HOST, body=_JSON, page=start),
        "fetch_credentials_omit": Replay(
            RequestKind.FETCH,
            host=SAME_SITE_HOST,
            asks=(CREDENTIALS_COOKIE_SET_PATH,),
            asks_host=SAME_SITE_HOST,
            page=start,
            credentials="omit",
        ),
        "fetch_credentials_same_origin": Replay(
            RequestKind.FETCH,
            host=SAME_SITE_HOST,
            asks=(CREDENTIALS_COOKIE_SET_PATH,),
            asks_host=SAME_SITE_HOST,
            page=start,
            credentials="same-origin",
        ),
        "fetch_credentials_include": Replay(
            RequestKind.FETCH,
            host=SAME_SITE_HOST,
            asks=(CREDENTIALS_COOKIE_SET_PATH,),
            asks_host=SAME_SITE_HOST,
            page=start,
            credentials="include",
        ),
        "fetch_no_cors": Replay(RequestKind.FETCH, host=CROSS_SITE_HOST, page=start, mode="no-cors"),
        # The start page's EventSources, and the classic worker's, connect as the page's did: the reconnection says the
        # last event's ID, which only the stream gives.
        "event_source": Replay(
            RequestKind.EVENT_SOURCE, page=start, through_page=True, until=_START_LAST_PATH, settles=True
        ),
        "event_source_cross_site": Replay(
            RequestKind.EVENT_SOURCE,
            host=CROSS_SITE_HOST,
            page=start,
            through_page=True,
            until=_START_LAST_PATH,
            settles=True,
        ),
        "event_source_reconnect": Replay(
            RequestKind.EVENT_SOURCE,
            host=CROSS_SITE_HOST,
            page=start,
            through_page=True,
            until=_START_LAST_PATH,
            settles=True,
        ),
        "event_source_credentials": Replay(
            RequestKind.EVENT_SOURCE,
            host=SAME_SITE_HOST,
            page=start,
            through_page=True,
            until=_START_LAST_PATH,
            settles=True,
        ),
        "worker_event_source": Replay(
            RequestKind.EVENT_SOURCE, page=start, through_page=True, until=_START_LAST_PATH, settles=True
        ),
        # The start page's script sets location once each request before has ended, after the module and all else
        # that it waits for, so the navigation cancels none, which over HTTP/3 would open the QPACK decoder stream that
        # Chrome's run never opened. Each later page navigates on its own too: a click, a refresh, location.
        "navigation_location": Replay(RequestKind.NAVIGATION, page=start, through_page=True),
        "navigation_click": Replay(RequestKind.NAVIGATION, page=_PATHS["navigation_location"], through_page=True),
        # The link that the page clicks pings both before it navigates, and the page goes on as Chrome's did.
        "ping": Replay(
            RequestKind.PING,
            _POST,
            page=_PATHS["navigation_location"],
            through_page=True,
            until=_PATHS["ping"],
            settles=True,
        ),
        "ping_cross_site": Replay(
            RequestKind.PING,
            _POST,
            host=CROSS_SITE_HOST,
            page=_PATHS["navigation_location"],
            through_page=True,
            until=_PATHS["ping_cross_site"],
            settles=True,
        ),
        "navigation_meta_refresh": Replay(RequestKind.NAVIGATION, page=_PATHS["navigation_click"], through_page=True),
        "redirect_location_1": Replay(
            RequestKind.NAVIGATION,
            start="redirect_location_1",
            page=_PATHS["navigation_meta_refresh"],
            through_page=True,
            lands_at="redirect_location_2",
        ),
        "redirect_location_2": Replay(
            RequestKind.NAVIGATION,
            start="redirect_location_1",
            page=_PATHS["navigation_meta_refresh"],
            through_page=True,
            lands_at="redirect_location_2",
        ),
        "frame_same_origin": Replay(RequestKind.IFRAME, page=DOCUMENTS_FRAMES_PATH),
        "frame_same_site": Replay(RequestKind.IFRAME, host=SAME_SITE_HOST, page=DOCUMENTS_FRAMES_PATH),
        "frame_cross_site": Replay(RequestKind.IFRAME, host=CROSS_SITE_HOST, page=DOCUMENTS_FRAMES_PATH),
        "frame_object": Replay(RequestKind.OBJECT, page=DOCUMENTS_FRAMES_PATH),
        "frame_object_cross_site": Replay(RequestKind.OBJECT, host=CROSS_SITE_HOST, page=DOCUMENTS_FRAMES_PATH),
        "frame_embed": Replay(RequestKind.EMBED, page=DOCUMENTS_FRAMES_PATH),
        "frame_embed_cross_site": Replay(RequestKind.EMBED, host=CROSS_SITE_HOST, page=DOCUMENTS_FRAMES_PATH),
        "frame_frameset": Replay(RequestKind.FRAME, page=FRAMESET_PATH),
        "frame_frameset_cross_site": Replay(RequestKind.FRAME, host=CROSS_SITE_HOST, page=FRAMESET_PATH),
        # The page's script submits this form into a frame, as it does the iframes' forms, and then goes on.
        "frame_frameset_form": Replay(
            RequestKind.FRAME,
            _POST,
            page=FRAMESET_PATH,
            through_page=True,
            until=DOCUMENTS_FORMS_PATH,
            settles=True,
        ),
        "object_image": Replay(RequestKind.OBJECT_IMAGE, page=DOCUMENTS_FRAMES_PATH),
        "embed_image": Replay(RequestKind.EMBED_IMAGE, page=DOCUMENTS_FRAMES_PATH),
        # What the frame of the other site asks for, and its own frame's fetch, come from a Page of the page of the
        # frames, as from Chrome's, since a caller cannot say that a frame of another site asks. The Page stays until
        # the page shows its next link, as Chrome's stayed for the person recording: after its load event, once both
        # fetches have read their bodies and the XML document's frame has been transformed.
        "frame_script": Replay(
            RequestKind.SCRIPT,
            host=CROSS_SITE_HOST,
            page=DOCUMENTS_FRAMES_PATH,
            through_page=True,
            shows_next=True,
        ),
        "frame_image": Replay(
            RequestKind.IMAGE,
            host=CROSS_SITE_HOST,
            page=DOCUMENTS_FRAMES_PATH,
            through_page=True,
            shows_next=True,
        ),
        "frame_fetch": Replay(
            RequestKind.FETCH,
            host=CROSS_SITE_HOST,
            page=DOCUMENTS_FRAMES_PATH,
            through_page=True,
            shows_next=True,
        ),
        # The page of the frames sets a cookie of each SameSite for these two.
        "frame_nested": Replay(
            RequestKind.IFRAME, asks=(DOCUMENTS_FRAMES_PATH,), page=frame, page_host=CROSS_SITE_HOST
        ),
        "frame_nested_fetch": Replay(
            RequestKind.FETCH,
            page=DOCUMENTS_FRAMES_PATH,
            through_page=True,
            shows_next=True,
        ),
        # The XML document's processing instruction, whose style sheet a Page loads as Chrome does for the transform.
        "xslt_processing_instruction": Replay(
            RequestKind.XSLT,
            page=XSLT_FRAME_PATH,
            through_page=True,
            until=_PATHS["xslt_processing_instruction"],
        ),
        # The document's script asks for its last path, and shows its next link once the answer has come, by when every
        # other request of the document has ended.
        "document_style": Replay(RequestKind.STYLE, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_preload_style": Replay(RequestKind.STYLE, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_preload_script": Replay(RequestKind.SCRIPT, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_preload_image": Replay(RequestKind.IMAGE, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_preload_font": Replay(RequestKind.FONT, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_script": Replay(RequestKind.SCRIPT, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_image_small": Replay(RequestKind.IMAGE, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_image": Replay(RequestKind.IMAGE, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_style_body": Replay(RequestKind.STYLE, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "document_script_deferred": Replay(RequestKind.SCRIPT, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "favicon": Replay(RequestKind.FAVICON, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        # What a link with rel="prefetch" asks for, which the document's script adds once it has loaded.
        "prefetch": Replay(RequestKind.PREFETCH, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "prefetch_cross_site": Replay(
            RequestKind.PREFETCH, host=CROSS_SITE_HOST, page=DOCUMENT_PATH, through_page=True, shows_next=True
        ),
        # What a link with rel="preload" and as="track" asks for, which the document's script adds after the prefetches.
        "preload_track": Replay(RequestKind.TRACK, page=DOCUMENT_PATH, through_page=True, shows_next=True),
        "preload_track_cross_site": Replay(
            RequestKind.TRACK, host=CROSS_SITE_HOST, page=DOCUMENT_PATH, through_page=True, shows_next=True
        ),
        # The stale revalidations of a script and an image that the document's script asks for twice after the track
        # preloads, which need an HTTP cache to take the stale response from.
        "stale_revalidation_script": Replay(
            RequestKind.SCRIPT, page=DOCUMENT_PATH, cache=True, through_page=True, shows_next=True
        ),
        "stale_revalidation_image": Replay(
            RequestKind.IMAGE, page=DOCUMENT_PATH, cache=True, through_page=True, shows_next=True
        ),
        "navigation_form_get": Replay(RequestKind.NAVIGATION, page=DOCUMENTS_FORMS_PATH),
        # The page's script submits these forms into frames, one after another, with no user activation, as a Page's
        # does, and the one into the other site's frame last.
        **dict.fromkeys(
            ("iframe_form_urlencoded", "iframe_form_multipart", "iframe_form_text", "iframe_form_cross_site"),
            Replay(
                RequestKind.IFRAME,
                _POST,
                page=IFRAME_FORMS_PATH,
                through_page=True,
                until=_PATHS["iframe_form_cross_site"],
                settles=True,
            ),
        ),
        "navigation_form_text": Replay(
            RequestKind.NAVIGATION,
            _POST,
            body={"data": "name=mitto\r\na b&c=d e&f+g\r\n"},
            page=_PATHS["navigation_form_get"],
        ),
        "navigation_form_cross_site": Replay(
            RequestKind.NAVIGATION,
            _POST,
            host=CROSS_SITE_HOST,
            body={"data": _FORM_FIELDS},
            page=_PATHS["navigation_form_text"],
        ),
        # The traversal goes back to an entry that a link of the other site's page made, and carries what the next page
        # set. The Page clicks the links that the person recording clicked, and the next page goes back by itself.
        "navigation_history_back": Replay(
            RequestKind.NAVIGATION,
            page=_PATHS["navigation_form_cross_site"],
            page_host=CROSS_SITE_HOST,
            through_page=True,
            page_script=_CLICK_NEXT,
            clicks=(_PATHS["navigation_history_back"],),
        ),
    }


def _style_replays() -> dict[str, Replay]:
    """Return what produces each case of the style runs: a Page that lays its document out, as Chrome's did.

    Only a Page makes each of them, once it asks for what an element's style names, loads a paint worklet or a CSS
    module, or raises an image's priority when its layout finds the image in the viewport, which no Page does yet, so
    that those cases name the issue that makes a Page do so. A Page of the first page stays until the page says that the
    case's part is done, which each part does by itself, and then for a while longer, since the requests that say so are
    still under way and closing the Page would cancel them. So does a Page of the images' page, after the run's last
    request.
    """
    done = STYLE_RUNS[0].done_path

    def style(kind: RequestKind, until: str, host: str | None = None) -> Replay:
        return Replay(kind, host=host, page=STYLE_START_PATH, through_page=True, until=until, settles=True)

    images = (
        "style_background_image",
        "style_list_style_image",
        "style_border_image",
        "style_mask_image",
        "style_cursor_image",
        "style_content_image",
        "style_image_inline",
        "style_image_not_rendered",
    )
    images_and_fonts = STYLE_IMAGES_AND_FONTS_DONE_PATH
    paint_worklets = STYLE_PAINT_WORKLETS_DONE_PATH
    css_modules = STYLE_CSS_MODULES_DONE_PATH
    priority = Replay(RequestKind.IMAGE, page=STYLE_PRIORITY_PATH, through_page=True, until=done, settles=True)
    return {
        **{name: style(RequestKind.IMAGE, images_and_fonts) for name in images},
        "style_image_cross_site": style(RequestKind.IMAGE, images_and_fonts, CROSS_SITE_HOST),
        "style_font": style(RequestKind.FONT, images_and_fonts),
        "style_font_unused": style(RequestKind.FONT, images_and_fonts),
        "paint_worklet": style(RequestKind.PAINT_WORKLET, paint_worklets),
        "paint_worklet_import": style(RequestKind.PAINT_WORKLET, paint_worklets),
        "paint_worklet_cross_site": style(RequestKind.PAINT_WORKLET, paint_worklets, CROSS_SITE_HOST),
        "css_module": style(RequestKind.MODULE_CSS, css_modules),
        "css_module_cross_site": style(RequestKind.MODULE_CSS, css_modules, CROSS_SITE_HOST),
        "priority_image_in_viewport": priority,
        "priority_image_below": priority,
    }


def _click_replays() -> dict[str, Replay]:
    """Return what produces each case of the clicks runs: a Page that clicks as the person recording did, with the
    user's activation that only a click gives."""
    return {
        "user_link": Replay(RequestKind.NAVIGATION, page=CLICKS_START_PATH, through_page=True, clicks_as_user=True),
        "user_form": Replay(
            RequestKind.NAVIGATION, _POST, page=_PATHS["user_link"], through_page=True, clicks_as_user=True
        ),
        # The window that the click opens asks for the run's last path, and closes.
        "user_window_open": Replay(
            RequestKind.NAVIGATION,
            page=_PATHS["user_form"],
            through_page=True,
            clicks_as_user=True,
            until=CLICK_RUNS[0].done_path,
            settles=True,
        ),
    }


REPLAYS = {
    RequestKind.NAVIGATION.value: Replay(RequestKind.NAVIGATION),
    RequestKind.FETCH.value: Replay(RequestKind.FETCH),
    RequestKind.SCRIPT.value: Replay(RequestKind.SCRIPT),
    RequestKind.IMAGE.value: Replay(RequestKind.IMAGE),
    "navigation_link_same_origin": Replay(RequestKind.NAVIGATION, page=START_PATH),
    "navigation_link_same_site": Replay(
        RequestKind.NAVIGATION, host=SAME_SITE_HOST, page=_PATHS["navigation_link_same_origin"]
    ),
    "navigation_link_cross_site": Replay(
        RequestKind.NAVIGATION,
        host=CROSS_SITE_HOST,
        page=_PATHS["navigation_link_same_site"],
        page_host=SAME_SITE_HOST,
    ),
    "navigation_form_urlencoded": Replay(RequestKind.NAVIGATION, _POST, body={"data": _FORM_FIELDS}, page=FORMS_PATH),
    "navigation_form_multipart": Replay(
        RequestKind.NAVIGATION,
        _POST,
        body={
            "data": {"name": "mitto", 'a "b"': "d e&f+g"},
            "files": {"file": ('file "name".txt', b"file text\n", "text/plain")},
        },
        page=_PATHS["navigation_form_urlencoded"],
    ),
    "fetch_get_same_site": Replay(RequestKind.FETCH, host=SAME_SITE_HOST, page=START_PATH),
    "fetch_get_cross_site": Replay(RequestKind.FETCH, host=CROSS_SITE_HOST, page=START_PATH),
    "fetch_post_text_same_origin": Replay(RequestKind.FETCH, _POST, body=_TEXT, page=START_PATH),
    "fetch_post_text_cross_site": Replay(RequestKind.FETCH, _POST, host=CROSS_SITE_HOST, body=_TEXT, page=START_PATH),
    "fetch_post_json_same_origin": Replay(RequestKind.FETCH, _POST, body={"json": {"json": "body"}}, page=START_PATH),
    "fetch_post_stream": Replay(RequestKind.FETCH, _POST, body={"data": [b"stream body"]}, page=START_PATH),
    "script_same_site": Replay(RequestKind.SCRIPT, host=SAME_SITE_HOST, page=START_PATH),
    "script_cross_site": Replay(RequestKind.SCRIPT, host=CROSS_SITE_HOST, page=START_PATH),
    "image_same_site": Replay(RequestKind.IMAGE, host=SAME_SITE_HOST, page=START_PATH),
    "image_cross_site": Replay(RequestKind.IMAGE, host=CROSS_SITE_HOST, page=START_PATH),
    "cookie": Replay(RequestKind.FETCH, before=(COOKIE_SET_PATH,), page=START_PATH),
    "revalidation": Replay(RequestKind.FETCH, before=(_PATHS["revalidation"],), page=START_PATH, cache=True),
    **_hops("redirect_navigation", RequestKind.NAVIGATION, _PATHS["navigation_form_multipart"]),
    **_hops("redirect_fetch", RequestKind.FETCH, START_PATH),
    "plain_http_navigation": Replay(RequestKind.NAVIGATION),
    "plain_http_fetch": Replay(RequestKind.FETCH, page=_PATHS["plain_http_navigation"]),
    "plain_http_script": Replay(RequestKind.SCRIPT, page=_PATHS["plain_http_navigation"]),
    "plain_http_image": Replay(RequestKind.IMAGE, page=_PATHS["plain_http_navigation"]),
    "proxy_connect": Replay(RequestKind.NAVIGATION, start="proxy_navigation"),
    "proxy_navigation": Replay(RequestKind.NAVIGATION),
    **_client_hints_replays(),
    **_document_replays(),
    **_style_replays(),
    **_click_replays(),
}
"""How to replay each Recording Case, by its name."""

_PROTOCOLS = {
    HTTP1: HTTP1,
    HTTP2: HTTP2,
    HTTP3: HTTP3,
    PLAIN_HTTP: HTTP1,
    PROXIED_HTTP1: HTTP1,
    PROXIED_HTTP2: HTTP2,
}
"""The protocol of what comes in by each route."""

_RUNS = {
    (case.name, _PROTOCOLS[run.route]): run
    for run in (*RUNS, *DOCUMENT_RUNS, *STYLE_RUNS, *CLICK_RUNS)
    for case in run.cases
}

_PROXIED_ROUTES = frozenset({PROXIED_HTTP1, PROXIED_HTTP2})


def protocol_of(route: str) -> str:
    """Return the protocol of what comes in by a route."""
    return _PROTOCOLS[route]


def run_of(case: str, protocol: str) -> Run | None:
    """Return the run that records a Recording Case over a protocol, or None if no run does."""
    return _RUNS.get((case, protocol))


def proxy_of(server: CaptureServer, run: Run) -> str | None:
    """Return the proxy that the Chrome of a run went through, or None if it went directly."""
    return server.proxy_url if run.route in _PROXIED_ROUTES else None


def made_by_a_page(case: str) -> int | None:
    """Return the issue that makes a Page make a Recording Case, until which no check replays it, or None."""
    return REPLAYS[case].made_by_a_page


def needs_cache(case: str) -> bool:
    """Return whether a Session that replays a Recording Case needs a cache in a directory."""
    return REPLAYS[case].cache


def session_settings(server: CaptureServer, run: Run) -> PrivateSettings:
    """Return what a Session needs that the public API keeps private, to reach a server as the Chrome of a run did."""
    # The proxy is what finds the name, as in CaptureServer.chrome_flags().
    finds_its_own_names = run.host is None or run.route in _PROXIED_ROUTES
    return PrivateSettings(
        ignore_certificate_errors_spki_list=[server.spki_hash],
        origins_to_force_quic_on=server.origins_to_force_quic_on(run),
        host_resolver_rules="" if finds_its_own_names else server.host_resolver_rules,
    )


def replay(session: Session, server: CaptureServer, run: Run, case: str) -> None:
    """Make the requests that produce a Recording Case of a run.

    Raises:
        RequestError: A request got no response.
    """
    steps = REPLAYS[case]
    if steps.through_page:
        _replay_through_page(session, server, run, case, steps)
        return
    kind = steps.kind.value
    initiator = None
    if steps.page is not None:
        initiator = server.url(run.route, host=steps.page_host or run.host, path=steps.page)
    for path in steps.asks:
        session.get(server.url(run.route, host=steps.asks_host or run.host, path=path), kind=RequestKind.NAVIGATION)
    for path in steps.before:
        session.get(server.url(run.route, host=run.host, path=path), kind=kind, initiator=initiator)
    path = _PATHS[steps.start or case]
    url = server.url(run.route, host=steps.host or run.host, path=path)
    session.request(
        steps.method, url, kind=kind, initiator=initiator, credentials=steps.credentials, mode=steps.mode, **steps.body
    )


def through_page(case: str) -> bool:
    """Return whether a Page makes the request of a Recording Case, which needs the Page program."""
    return REPLAYS[case].through_page


def _replay_through_page(session: Session, server: CaptureServer, run: Run, case: str, steps: Replay) -> None:
    """Open a Page at the case's page and let its document navigate as the case's page did, with no user's activation
    but a click as a user's where the case's page had one, until a navigation lands where the case's ends, or for a
    request that is no navigation, until the page's script that makes it has settled.

    Raises:
        RequestError: A navigation failed, or another took its place.
    """
    if steps.page is None:
        raise ValueError(f"{case} names no page to open")
    page_url = server.url(run.route, host=steps.page_host or run.host, path=steps.page)
    lands_at = _PATHS[steps.lands_at or case]
    with session._open_page(page_url, timeout=_PAGE_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        if steps.page_script is not None:
            page.evaluate(steps.page_script, timeout=_PAGE_TIMEOUT_SECONDS)
        if steps.clicks_as_user:
            _click_as_user(page)
        if steps.until is not None:
            _wait_for_request(server, run, steps.until)
        if steps.shows_next:
            page.evaluate(_NEXT_SHOWN, timeout=_PAGE_TIMEOUT_SECONDS)
        # A navigation in a window that the page opened leaves the Page's own document where it is.
        if steps.kind is not RequestKind.NAVIGATION or steps.until is not None:
            if steps.settles:
                _settle(page)
            return
        clicks = list(steps.clicks)
        while True:
            path = urlsplit(page.wait_for_navigation(timeout=_PAGE_TIMEOUT_SECONDS).url).path
            if clicks and path == clicks[0]:
                clicks.pop(0)
                page.evaluate(_CLICK_NEXT, timeout=_PAGE_TIMEOUT_SECONDS)
            elif path == lands_at and not clicks:
                break
        # The case's page navigates on, as the pages of Chrome's run did.
        _settle(page)


def _click_as_user(page: Page) -> None:
    """Click the page's "next" element once the page shows it, with the mouse, as the clicker of a recording does."""
    page.evaluate(_NEXT_SHOWN, timeout=_PAGE_TIMEOUT_SECONDS)
    x, y = page.evaluate(_NEXT_PLACE, timeout=_PAGE_TIMEOUT_SECONDS)
    page.mouse.move([(x, y, 0.0)], timeout=_PAGE_TIMEOUT_SECONDS)
    page.mouse.down(timeout=_PAGE_TIMEOUT_SECONDS)
    page.mouse.up(timeout=_PAGE_TIMEOUT_SECONDS)


def _settle(page: Page) -> None:
    """Wait until `page`'s document has navigated no further for a while. Each navigation ends before the Page closes,
    so that closing it cancels no request, which over HTTP/3 would open the QPACK decoder stream that Chrome's run,
    which cancelled nothing, never opened."""
    while True:
        try:
            page.wait_for_navigation(timeout=_SETTLED_SECONDS)
        except PageTimeoutError:
            return
        except RequestError:
            continue


def _wait_for_request(server: CaptureServer, run: Run, path: str) -> None:
    """Wait until the server has had a request for `path` on a run's route.

    Raises:
        TimeoutError: No such request came in time.
    """
    deadline = time.monotonic() + _PAGE_TIMEOUT_SECONDS
    while time.monotonic() < deadline:
        recording = server.recording(run.route, host=run.host)
        if any(request.target == path for connection in recording.connections for request in connection.requests):
            return
        time.sleep(_POLL_SECONDS)
    raise TimeoutError(f"the page asked for no {path} in {_PAGE_TIMEOUT_SECONDS:g} seconds")
