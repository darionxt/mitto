"""Which web-platform-tests the Runtime is held to, and which of M8's, M9's and M10's tickets each one belongs to.

darionxt/mitto#260 chose M8's: the directories that cover each part of M8, and the rest of that ticket's list, whole.
darionxt/mitto#720 chose M9's and darionxt/mitto#968 M10's: the testharness.js tests of the places that cover each of
their parts, and not the rest of their directories, most of which are reftests that the harness never runs. #968 chose
tests of Khronos' WebGL conformance suite too (tools.wpt.khronos), which belong to a part by their addresses here.
"""

from dataclasses import dataclass
from typing import Literal

__all__ = [
    "DIRECTORIES",
    "KHRONOS",
    "M9_PARTS",
    "M10_PARTS",
    "MILESTONES",
    "PARTS",
    "Milestone",
    "Part",
    "directory_of",
    "milestone_of",
    "part_of",
]

type Milestone = Literal["M8", "M9", "M10"]
"""Whose tests a test is: M8's, of its directories, or M9's or M10's, of the places of their parts."""

MILESTONES: tuple[Milestone, ...] = ("M8", "M9", "M10")

KHRONOS = "mitto/khronos.html?"
"""How the address of a test of Khronos' suite starts: the page of mitto's that runs it, whose query is the test."""


@dataclass(frozen=True, slots=True)
class Part:
    """A part of M8, M9 or M10, with the tests that cover it.

    Attributes:
        ticket: The ticket that makes the part, such as "#267", or "out" for one that stays a Known Gap.
        title: What the part is, such as "Tree construction".
        include: Where its tests are: directories, which end in "/", or the start of their names.
        exclude: What of those belongs to another part, in the same form.
    """

    ticket: str
    title: str
    include: tuple[str, ...]
    exclude: tuple[str, ...] = ()

    def holds(self, test: str) -> bool:
        """Whether a test, by its path from the root of web-platform-tests, belongs to this part."""
        return test.startswith(self.include) and not test.startswith(self.exclude)


_M8_PARTS = (
    Part(
        "#267",
        "Tree construction",
        (
            "html/syntax/parsing/",
            "html/syntax/parsing-html-fragments/",
            "html/syntax/serializing-html-fragments/",
            "domparsing/",
        ),
    ),
    Part("#268", "Encodings", ("encoding/", "html/syntax/charset/", "encoding-detection/"), ("encoding/streams/",)),
    Part(
        "#269",
        "XML",
        (
            "html/the-xhtml-syntax/",
            "html/syntax/parsing-xml-fragments/",
            "html/syntax/serializing-xml-fragments/",
            "html/syntax/xmldecl/",
        ),
    ),
    Part(
        "#270",
        "Scripts",
        (
            "html/semantics/scripting-1/",
            "html/webappapis/scripting/",
            "html/webappapis/microtask-queuing/",
            "html/webappapis/timers/",
            "html/webappapis/atob/",
            "html/scripting/",
        ),
        (
            "html/semantics/scripting-1/the-script-element/module/",
            "html/semantics/scripting-1/the-script-element/json-module/",
            "html/semantics/scripting-1/the-script-element/css-module/",
        ),
    ),
    Part("#271", "document.write()", ("html/webappapis/dynamic-markup-insertion/",)),
    Part(
        "#272",
        "Modules",
        (
            "html/semantics/scripting-1/the-script-element/module/",
            "html/semantics/scripting-1/the-script-element/json-module/",
            "import-maps/",
        ),
    ),
    Part(
        "#273",
        "Events and observers",
        ("dom/events/", "dom/abort/", "dom/nodes/MutationObserver-", "html/webappapis/events/"),
    ),
    Part(
        "#274",
        "Element interfaces",
        (
            "dom/nodes/",
            "dom/lists/",
            "html/dom/",
            "html/semantics/grouping-content/",
            "html/semantics/text-level-semantics/",
            "html/semantics/tabular-data/",
            "html/semantics/sections/",
            "html/semantics/links/",
            "html/semantics/edits/",
            "html/semantics/interactive-elements/",
            "html/semantics/the-button-element/",
            "html/semantics/disabled-elements/",
            "html/infrastructure/common-dom-interfaces/",
            "html/infrastructure/urls/",
        ),
        ("dom/nodes/MutationObserver-", "html/dom/render-blocking/", "html/dom/partial-updates/"),
    ),
    Part(
        "#275",
        "Querying and walking the tree",
        ("dom/traversal/", "dom/ranges/", "dom/collections/", "html/semantics/selectors/"),
    ),
    Part("#276", "Shadow trees and custom elements", ("shadow-dom/", "custom-elements/")),
    Part(
        "#277",
        "Structured clone and messaging",
        (
            "webmessaging/",
            "html/webappapis/structured-clone/",
            "html/infrastructure/safe-passing-of-structured-data/",
        ),
    ),
    Part("#278", "requestAnimationFrame()", ("html/webappapis/animation-frames/",)),
    Part(
        "#279",
        "Navigations",
        ("html/browsers/browsing-the-web/", "html/semantics/document-metadata/the-meta-element/"),
    ),
    Part("#280", "Session history", ("html/browsers/history/",)),
    Part("#281", "Forms", ("html/semantics/forms/",)),
    Part(
        "#283",
        "XMLHttpRequest and fetch()",
        (
            "xhr/",
            "fetch/api/",
            "fetch/data-urls/",
            "fetch/content-type/",
            "fetch/nosniff/",
            "fetch/redirects/",
            "fetch/range/",
            "fetch/h1-parsing/",
            "FileAPI/",
        ),
    ),
    Part(
        "#284",
        "Subresources",
        (
            "html/semantics/document-metadata/",
            "html/syntax/speculative-parsing/",
            "html/semantics/embedded-content/the-img-element/",
        ),
        ("html/semantics/document-metadata/the-meta-element/",),
    ),
    Part(
        "#285",
        "Frames",
        (
            "html/semantics/embedded-content/the-iframe-element/",
            "html/browsers/windows/",
            "html/browsers/the-window-object/",
        ),
    ),
    Part("#286", "Access between frames", ("html/browsers/origin/", "html/browsers/the-windowproxy-exotic-object/")),
    Part("#287", "Web Storage", ("webstorage/",)),
    Part("#288", "IndexedDB and the Cache API", ("IndexedDB/", "service-workers/cache-storage/")),
    Part("#289", "Dedicated workers", ("workers/",)),
    # streams/ and compression/ are no directories of #260's: the owner added them for streams.
    Part("#379", "Streams", ("streams/", "compression/", "encoding/streams/")),
    # domxpath/ is no directory of #260's either: it joined with XPath.
    Part("#382", "XPath", ("domxpath/",)),
    # Nor is sanitizer-api/, which joined with the HTML-setting methods and the Sanitizer.
    Part("#380", "HTML-setting methods and the Sanitizer", ("sanitizer-api/",)),
    # Nor is xml/xslt/, which joined with XSLT.
    Part("#400", "XSLT", ("xml/xslt/",)),
    # Nor is eventsource/, which joined with EventSource.
    Part("#504", "Hyperlink auditing and EventSource", ("eventsource/",)),
    # Nor are content-security-policy/, mixed-content/ and trusted-types/, which joined with the policies that hold a
    # Page's requests and scripts back, and upgrade-insecure-requests/, which the owner added for that policy's upgrades.
    Part(
        "#503",
        "Content-Security-Policy, mixed content and Opaque Response Blocking",
        ("content-security-policy/", "mixed-content/", "trusted-types/", "upgrade-insecure-requests/"),
    ),
)

_SELECTORS_OF_INPUT = (
    "css/selectors/focus-visible-",
    "css/selectors/hover-",
    "css/selectors/active-",
    "css/selectors/user-action-",
    "css/selectors/user-valid",
    "css/selectors/user-invalid",
)
"""The tests of selectors that match by what a user does, which belong to focus and input rather than the cascade."""

_SCROLLING_OF_CSSOM_VIEW = (
    "css/cssom-view/scroll",
    "css/cssom-view/smooth-scroll",
    "css/cssom-view/scrollIntoView",
    "css/cssom-view/visual-scrollIntoView",
)

_SCROLL_DRIVEN_WEB_ANIMATIONS = (
    "web-animations/interfaces/TimelineTrigger/",
    "web-animations/interfaces/Animation/scroll-timeline-",
)

M9_PARTS = (
    Part(
        "#721",
        "CSS as Blink parses it",
        (
            "css/css-syntax/",
            "css/css-conditional/",
            "css/css-nesting/",
            "css/css-parser-api/",
            "css/css-device-adapt/",
            "css/css-namespaces/",
        ),
        ("css/css-conditional/container-queries/",),
    ),
    Part(
        "#722",
        "The cascade and computed style",
        (
            "css/css-cascade/",
            "css/selectors/",
            "css/css-values/",
            "css/css-variables/",
            "css/css-color/",
            "css/css-color-adjust/",
            "css/css-color-hdr/",
            "css/css-forced-color-adjust/",
            "css/css-pseudo/",
            "css/css-logical/",
            "css/css-env/",
            "css/css-mixins/",
            "css/css-properties-values-api/",
            "css/css-backgrounds/",
            "css/css-borders/",
            "css/css-box/",
            "css/css-shadow/",
            "css/css-masking/",
            "css/filter-effects/",
            "css/compositing/",
            "css/css-images/",
            "css/css-image-animation/",
            "css/css-content/",
            "css/css-counter-styles/",
            "css/css-will-change/",
            "css/css-size-adjust/",
            "css/css-link-params/",
            "css/css-rhythm/",
            "css/css-navigation/",
            "css/fill-stroke/",
            "css/mediaqueries/",
            "compat/",
            "forced-colors-mode/",
            "html/rendering/non-replaced-elements/",
            "html/rendering/the-css-user-agent-style-sheet-and-presentational-hints/",
            "html/rendering/the-details-element/",
            "html/rendering/dimension-attributes.html",
            "html/rendering/pixel-length-attributes.html",
            "html/rendering/unmapped-attributes.html",
        ),
        (*_SELECTORS_OF_INPUT, "css/css-color/canvas-", "css/compositing/canvas-"),
    ),
    Part(
        "#723",
        "The CSSOM",
        (
            "css/cssom/",
            "css/css-typed-om/",
            "css/css-page/",
            "html/semantics/scripting-1/the-script-element/css-module/",
        ),
    ),
    Part(
        "#724",
        "What style loads",
        ("css/css-font-loading/", "css/css-paint-api/", "css/fetching/", "worklets/"),
        # Animation worklets and the CSS layout API are out of M9.
        ("worklets/animation-worklet-", "worklets/layout-worklet-"),
    ),
    Part("#725", "Fonts", ("css/css-fonts/",)),
    Part(
        "#727",
        "Box tree, block layout, positioning",
        (
            "css/CSS2/",
            "css/css-position/",
            "css/css-sizing/",
            "css/css-overflow/",
            "css/css-display/",
            "css/css-contain/",
            "css/css-conditional/container-queries/",
            "css/css-anchor-position/",
            "css/css-viewport/",
            "css/css-shapes/",
            "css/css-lists/",
            "quirks/",
        ),
        ("css/css-overflow/scroll-markers/", "css/css-contain/content-visibility/"),
    ),
    Part(
        "#728",
        "Inline layout",
        (
            "css/css-text/",
            "css/css-text-decor/",
            "css/css-inline/",
            "css/css-ruby/",
            "css/css-writing-modes/",
            "html/rendering/bidi-rendering/",
        ),
    ),
    Part("#729", "Flexbox and grid", ("css/css-flexbox/", "css/css-grid/", "css/css-align/", "css/css-gaps/")),
    Part("#730", "Tables and multi-column", ("css/css-tables/", "css/css-multicol/", "css/css-break/")),
    Part(
        "#731",
        "Replaced elements and form controls",
        (
            "css/css-ui/",
            "css/css-forms/",
            "html/rendering/replaced-elements/",
            "html/rendering/widgets/",
            "density-size-correction/",
        ),
    ),
    # SMIL's animations are no part of M9, nor is printing.
    Part("#732", "SVG", ("svg/",), ("svg/animations/", "svg/print/")),
    Part(
        "#733",
        "CSSOM View and hit testing",
        ("css/cssom-view/", "css/css-transforms/", "css/geometry/", "css/motion/"),
        _SCROLLING_OF_CSSOM_VIEW,
    ),
    Part(
        "#734",
        "Scrolling and the viewport",
        (
            "css/css-scroll-snap/",
            "css/css-scroll-anchoring/",
            "css/css-overscroll-behavior/",
            "css/css-scrollbars/",
            "css/css-overflow/scroll-markers/",
            *_SCROLLING_OF_CSSOM_VIEW,
            "visual-viewport/",
        ),
    ),
    Part(
        "#735",
        "Rendering steps, observers, paint timing",
        (
            "intersection-observer/",
            "resize-observer/",
            "paint-timing/",
            "largest-contentful-paint/",
            "layout-instability/",
            "element-timing/",
            "long-animation-frame/",
            "css/css-contain/content-visibility/",
            "css/css-view-transitions/",
        ),
    ),
    Part(
        "#736",
        "Animations",
        ("web-animations/", "css/css-transitions/", "css/css-animations/", "css/css-easing/"),
        _SCROLL_DRIVEN_WEB_ANIMATIONS,
    ),
    # Tests of M9 that CI runs, for behaviour that no ticket brings.
    Part("out", "Scroll-driven animations", ("scroll-animations/", *_SCROLL_DRIVEN_WEB_ANIMATIONS)),
    Part(
        "#737",
        "Focus",
        (
            "focus/",
            "inert/",
            "html/interaction/",
            "html/editing/focus/",
            "html/semantics/popovers/",
            "css/selectors/focus-visible-",
        ),
        # Interest invokers are out of M9.
        ("html/semantics/popovers/popover-hint-loseinterest-",),
    ),
    Part("#738", "Selection", ("selection/", "css/css-highlight-api/")),
    Part(
        "#739",
        "Pointer and mouse input",
        (
            "pointerevents/",
            "uievents/",
            "event-timing/",
            "html/user-activation/",
            "html/editing/dnd/",
            "html/editing/activation/",
            "css/selectors/hover-",
            "css/selectors/active-",
            "css/selectors/user-action-",
        ),
        # Pointer lock is out of M9.
        ("uievents/keyboard/", "uievents/textInput/", "pointerevents/pointerlock/"),
    ),
    # editing/run/ drives execCommand() alone, whose rest stays a Known Gap: it is no part of M9.
    Part(
        "#740",
        "Keyboard input and typing",
        (
            "editing/",
            "input-events/",
            "contenteditable/",
            "uievents/keyboard/",
            "uievents/textInput/",
            "is-input-pending/",
            "close-watcher/",
            "html/editing/editing-0/",
            "html/editing/the-hidden-attribute/",
            "css/selectors/user-valid",
            "css/selectors/user-invalid",
        ),
        ("editing/run/", "editing/other/paste_text_with_text_transform.html"),
    ),
)
"""The parts of M9 that web-platform-tests cover, as #720 gave them. The copy takes only the testharness.js tests that
they hold, with what those need. MathML, canvas, fullscreen, pointer lock, the clipboard, touch events, text fragments,
the permission element, the tentative interest invokers and menus, animation worklets and the CSS layout API are in
none of them."""

_ELEMENT, _OFFSCREEN = "html/canvas/element/", "html/canvas/offscreen/"
_AUDIO = "webaudio/the-audio-api/"

_DRAWN_ELEMENTS = (f"{_ELEMENT}manual/draw-element-image/", f"{_OFFSCREEN}manual/draw-element-image/")
"""The tests of `drawElementImage()`, which stays a Known Gap."""

_TEXT_ON_A_CANVAS = (
    f"{_ELEMENT}text/",
    f"{_ELEMENT}manual/text/",
    f"{_OFFSCREEN}text/",
    f"{_OFFSCREEN}manual/text/",
    f"{_OFFSCREEN}manual/draw-generic-family/",
)

_BITMAPS = (f"{_ELEMENT}manual/imagebitmap/", "imagebitmap-renderingcontext/")

_PAUSED_AUDIO = (f"{_AUDIO}media-playback-while-not-visible-permission-policy/",)
"""The tests of a permission policy that pauses the audio of hidden frames, which no ticket brings."""

_AUDIO_OF_DEVICES = (
    f"{_AUDIO}the-mediaelementaudiosourcenode-interface/",
    f"{_AUDIO}the-mediastreamaudiosourcenode-interface/",
    f"{_AUDIO}the-mediastreamaudiodestinationnode-interface/",
    f"{_AUDIO}the-audiocontext-interface/audiocontext-sinkid-",
    f"{_AUDIO}the-audiocontext-interface/context-time-monotonic-on-setsinkid",
)

_RUNNING_AUDIO = (
    f"{_AUDIO}the-audiocontext-interface/",
    f"{_AUDIO}the-audioworklet-interface/",
    f"{_AUDIO}the-scriptprocessornode-interface/",
    f"{_AUDIO}the-analysernode-interface/",
    f"{_AUDIO}processing-model/",
)

M10_PARTS = (
    Part("#970", "WebCrypto", ("WebCryptoAPI/",)),
    Part("#971", "Images decoded", ("png/",)),
    Part(
        "#972",
        "Canvas 2D",
        (
            _ELEMENT,
            "html/canvas/canvas-",
            "html/canvas/color",
            "html/canvas/historical",
            "html/semantics/embedded-content/the-canvas-element/",
            "css/css-color/canvas-",
            "css/compositing/canvas-",
        ),
        (*_DRAWN_ELEMENTS, *_TEXT_ON_A_CANVAS, *_BITMAPS),
    ),
    Part("#974", "Text on a canvas", _TEXT_ON_A_CANVAS),
    Part("#975", "OffscreenCanvas and ImageBitmap", (_OFFSCREEN, *_BITMAPS), (*_DRAWN_ELEMENTS, *_TEXT_ON_A_CANVAS)),
    Part("#978", "WebGL", ("webgl/", f"{KHRONOS}conformance/", f"{KHRONOS}conformance2/")),
    # Tests of M10 that CI runs, for behaviour that no ticket brings.
    Part("out", "Audio of media elements, streams and other devices", _AUDIO_OF_DEVICES),
    Part("#979", "Web Audio's graph, offline", ("webaudio/",), (*_RUNNING_AUDIO, *_PAUSED_AUDIO, *_AUDIO_OF_DEVICES)),
    Part("#980", "AudioContext and audio worklets", _RUNNING_AUDIO, _AUDIO_OF_DEVICES),
    Part("#981", "Codecs", ("media-capabilities/", "html/semantics/embedded-content/media-elements/mime-types/")),
)
"""The parts of M10 that tests cover, as #968 gave them, whose tests the copy takes as it takes M9's. Left out are the
tests of `drawElementImage()` and of the policy that pauses hidden audio, and of Khronos' suite all but #968's choice."""

PARTS = (*_M8_PARTS, *M9_PARTS, *M10_PARTS)
"""The parts of M8, M9 and M10 that the tests cover. A test belongs to at most one."""

_TICKET_LIST = (
    "html/syntax/parsing/",
    "html/semantics/scripting-1/",
    "html/webappapis/",
    "html/browsers/",
    "html/semantics/forms/",
    "dom/",
    "domparsing/",
    "custom-elements/",
    "shadow-dom/",
    "webmessaging/",
    "webstorage/",
    "IndexedDB/",
    "xhr/",
    "fetch/",
    "FileAPI/",
    "encoding/",
    "workers/",
)
"""The directories that #260's ticket listed, which the copy takes whole."""


def _directories() -> tuple[str, ...]:
    named = {prefix for part in _M8_PARTS for prefix in part.include if prefix.endswith("/")} | set(_TICKET_LIST)
    # A directory inside another that the copy takes whole adds nothing to the copy.
    return tuple(sorted(d for d in named if not any(d != other and d.startswith(other) for other in named)))


DIRECTORIES = _directories()
"""M8's directories, which the copy takes whole, each ending in "/"."""

_PLACES = tuple(
    sorted(
        {*_TICKET_LIST, *(prefix for part in PARTS for prefix in (*part.include, *part.exclude))},
        key=len,
        reverse=True,
    )
)


def part_of(test: str) -> Part | None:
    """The part of M8, M9 or M10 that a test, by its path from the root of web-platform-tests, belongs to, if any."""
    return next((part for part in PARTS if part.holds(test)), None)


def milestone_of(test: str) -> Milestone | None:
    """Whose tests a test is, by its path from the root of web-platform-tests: M8's if it is in one of M8's
    directories, which hold a few of M9's parts' tests too, M9's or M10's if a part of that one holds it, and None if
    neither, as for a file of a directory that the copy takes only for what a test names."""
    if test.startswith(DIRECTORIES):
        return "M8"
    if any(part.holds(test) for part in M9_PARTS):
        return "M9"
    if any(part.holds(test) for part in M10_PARTS):
        return "M10"
    return None


def directory_of(test: str) -> str:
    """Where a test is, as the tables of #260, #720 and #968 count it: the longest directory or start of a name that a
    part or #260's list names and that holds the test, such as "dom/nodes/MutationObserver-" or "fetch/".

    Raises:
        ValueError: No such place holds the test.
    """
    for place in _PLACES:
        if test.startswith(place):
            return place
    raise ValueError(f"{test} is in none of the directories of web-platform-tests that the Runtime is held to")
