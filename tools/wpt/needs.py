"""What a test needs that a Page does not give, or did not in M8, found by reading the test and the scripts it includes.

This is darionxt/mitto#260's scan. It reads text, so it finds a need a little too often: a test that only mentions
`getComputedStyle()` in a branch it never takes counts as needing layout. It only labels the differences that a test
has, and decides nothing about whether the test runs, except for what a test asks of the browser through testdriver.js,
which the manifest or the test itself names.
"""

import re
from collections.abc import Sequence
from pathlib import Path

__all__ = ["CLIPBOARD", "LEFT_OUT", "TESTDRIVER", "needs_of", "shows_media"]

TESTDRIVER = "testdriver"
"""What a test needs when it drives the browser through testdriver.js: its input, which the runner performs."""

CLIPBOARD = "clipboard"
"""What a test needs when it copies, cuts or pastes. Only a headless Chrome, which has a clipboard of its own, may run it:
a windowed one has the machine's."""

_DRIVEN = {
    CLIPBOARD: re.compile(
        r"clipboard|execCommand\(\s*['\"](?:copy|cut|paste)|\bsend(?:Copy|Cut|Paste)\w*ShortcutKey|['\"](?:cut|paste)['\"]|"
        r"deleteByCut|insertFromPaste|\w \+ ['\"][cvx]['\"]",
        re.IGNORECASE,
    ),
    "touch": re.compile(
        r"\btouch\w*InTarget\w*\(|touch_(?:scroll|drag)\w*\(|clickInTarget\(\s*['\"]touch|input_source\s*=\s*['\"]touch|"
        r"\[\s*['\"]touch['\"]\s*,|=== ['\"]touch['\"]\)|addPointer\([^)]*,\s*['\"]touch['\"]|pointerType\s*[:=]\s*['\"]touch['\"]|"
        r"['\"]touch['\"]\s*\)\s*\.pointer|resources/touching\.js|\bpinch_zoom_action\(|\bpinchZoomIn\(|"
        r"(?:interactAndObserve\(['\"](?:key|fling-tap|tap)|interactionCount_test\(['\"]tap)['\"]"
    ),
    "pen": re.compile(
        r"addPointer\([^)]*,\s*['\"]pen['\"]|pointerType\s*[:=]\s*['\"]pen['\"]|['\"]pen['\"]\s*\)\s*\.pointer"
    ),
    "accessibility tree": re.compile(r"test_driver\.get_computed_(?:label|role)\(|\bAriaUtils\.verify\w+\("),
    "protocol handler": re.compile(r"\bset_rph_registration_mode\("),
    "window state": re.compile(r"\b(?:minimize_window|set_window_rect|window_state_context)\("),
    "permission": re.compile(r"test_driver\.set_permission\("),
}
"""What a test asks of the browser through testdriver.js, as the test itself says, since the helpers of many tests hold
more than each of them calls."""

_TEXT_FRAGMENT = "text fragment"

_WINDOW = "window"

LEFT_OUT = frozenset({*_DRIVEN, _TEXT_FRAGMENT, _WINDOW} - {CLIPBOARD})
"""What the runner does not do for a test that drives the browser, or, for a text fragment, what no Page does, or, for a
window, what no recording of these tests has. A test that needs any of it does not run."""

_OPENS_TEXT_FRAGMENTS = frozenset(
    {
        "html/editing/the-hidden-attribute/beforematch-scroll-to-text-fragment.html",
        "html/editing/the-hidden-attribute/hidden-until-found-text-fragment.html",
        "html/rendering/the-details-element/auto-expand-details-text-fragment.html",
    }
)
"""The tests that wait for a window which opens at a text fragment to find its text. No Page looks for it, and they ask the
server whether it has without a pause: one of them uses up a machine's ports in ten seconds, and other tests then fail."""

_SCROLL_STATES = "css/css-conditional/container-queries/scroll-state"
_DIFFERS_WITHOUT_A_WINDOW = frozenset(
    {
        f"{_SCROLL_STATES}/scroll-state-scrolled-scrollbar-button-clicks.html",
        f"{_SCROLL_STATES}/scroll-state-scrolled-scrollbar-track-clicks.html",
    }
)
"""The tests that Chrome passes without a window and runs out of time in with one, which is what a person's Chrome has. The
recordings of the tests that drive the browser have none, so their result would be the wrong one."""

_POINTERS = ("mouse", "touch", "pen")
_POINTER_VARIANT = re.compile(rf"\b({'|'.join(_POINTERS)})\b")

_SCANNED = {
    "layout": re.compile(
        r"getBoundingClientRect|getClientRects|\.offset(?:Width|Height|Top|Left|Parent)\b|"
        r"\.client(?:Width|Height|Top|Left)\b|\.scroll(?:Width|Height|Top|Left)\b|scrollIntoView|"
        r"\.scrollTo\(|\.scrollBy\(|elementsFromPoint|elementFromPoint|getComputedStyle|computedStyleMap|"
        r"IntersectionObserver|ResizeObserver|caretPositionFromPoint|checkVisibility"
    ),
    "second window": re.compile(
        r"\bwindow\.open\(|\bself\.open\(|\bshowModalDialog\b|target\s*=\s*['\"]?_blank|\.target\s*=\s*['\"]_blank"
    ),
    "service worker": re.compile(r"serviceWorker\.register|navigator\.serviceWorker|service_worker_unregister"),
    "shared worker": re.compile(r"\bSharedWorker\b"),
    "websocket": re.compile(r"\bnew WebSocket\b|\bWebSocketStream\b|\bWebTransport\b"),
    "media": re.compile(
        r"createElement\(\s*['\"](?:video|audio)|\bnew Audio\(|MediaSource\b|getUserMedia|RTCPeerConnection|MediaRecorder|"
        r"\bcaptureStream\(|\bcreateMediaStream(?:Source|Destination)\(|\bMediaStreamAudio\w+Node\b|\bsetSinkId\(|"
        r"\bforEachCanvasSource\("
    ),
}

_MEDIA_ELEMENT = re.compile(r"<(?:video|audio)\b", re.IGNORECASE)
"""A media element in a page's own markup. Only there: in a script, `<video` is mostly markup that a test writes as
data, such as editing's, and an animation's `play()` is no media's."""

_SCRIPT_ELEMENT = re.compile(r"<script\b.*?</script\s*>", re.IGNORECASE | re.DOTALL)
_MARKUP = (".html", ".htm", ".xhtml", ".xht", ".svg")

_TESTDRIVER_SCRIPT = "/resources/testdriver.js"

_TOP_NAVIGATIONS = "html/browsers/browsing-the-web/navigating-across-documents"
_OPENS_DRIVING_PAGES = frozenset(
    {
        f"{_TOP_NAVIGATIONS}/cross-origin-top-navigation-without-user-activation-nested.window.js",
        f"{_TOP_NAVIGATIONS}/cross-origin-top-navigation-without-user-activation.window.js",
        f"{_TOP_NAVIGATIONS}/same-origin-top-navigation-without-user-activation.window.js",
    }
)
"""The tests that do not name testdriver.js, but open a page that calls it, itself or in a frame."""

_NOT_READ = ("resources/testharness", "resources/testdriver", "html/canvas/resources/canvas-tests.js")
"""How the scripts begin that many tests include and that hold more than each of them calls. Of canvas-tests.js, only
`forEachCanvasSource()` makes a video."""

_SCRIPT_SRC = re.compile(r"<script[^>]*\bsrc\s*=\s*['\"]?([^'\" >]+)", re.IGNORECASE)


def needs_of(root: Path, source: str, scripts: Sequence[str], testdriver: bool, query: str = "") -> list[str]:
    """What a test needs that a Page does not give, or did not in M8, in a fixed order.

    Args:
        root: The root of web-platform-tests.
        source: The test's file, from the root, such as "dom/nodes/Node-textContent.html".
        scripts: The scripts that its `// META: script=` lines include.
        testdriver: Whether the manifest says that it uses testdriver.js, which it knows of markup alone. A test that is
            a script says so in `scripts`, and a few open a page that uses it.
        query: The query of its address, which may name the one pointer that this variant of the test uses.
    """
    text = _read(root / source)
    parts = [text]
    for src in (*scripts, *_SCRIPT_SRC.findall(text)):
        local = _local_script(src, source)
        if local is not None:
            parts.append(_read(root / local))
    whole = "\n".join(parts)
    testdriver = testdriver or _TESTDRIVER_SCRIPT in scripts or source in _OPENS_DRIVING_PAGES
    found = [TESTDRIVER] if testdriver else []
    shown = source.endswith(_MARKUP) and shows_media(text)
    for need, pattern in _SCANNED.items():
        if pattern.search(whole) or (need == "media" and shown):
            found.append(need)
    if testdriver:
        found += _asked_of_the_browser(text, query)
        if source in _OPENS_TEXT_FRAGMENTS:
            found.append(_TEXT_FRAGMENT)
        if source in _DIFFERS_WITHOUT_A_WINDOW:
            found.append(_WINDOW)
    return found


def shows_media(markup: str) -> bool:
    """Whether a page has a media element in its own markup, and not only in what its scripts write."""
    return _MEDIA_ELEMENT.search(_SCRIPT_ELEMENT.sub("", markup)) is not None


def _asked_of_the_browser(text: str, query: str) -> list[str]:
    """What a test that drives the browser asks of it, in a fixed order."""
    variants = _POINTER_VARIANT.findall(query.lower())
    return [
        need
        for need, pattern in _DRIVEN.items()
        if (need in variants if variants and need in _POINTERS else pattern.search(text))
    ]


def _local_script(src: str, source: str) -> str | None:
    src = src.replace("{{host}}", "").replace("{{domains[www]}}", "").split("?")[0].split("#")[0]
    if not src.endswith(".js") or src.startswith(("http:", "https:", "//", "data:", "blob:")):
        return None
    local = src.lstrip("/") if src.startswith("/") else str(Path(source).parent / src)
    if local.startswith(_NOT_READ):
        return None
    parts: list[str] = []
    for part in Path(local).parts:
        if part == "..":
            if not parts:
                return None
            parts.pop()
        elif part != ".":
            parts.append(part)
    return "/".join(parts)


def _read(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""
