"""Pages that ask for images, and what Chrome made of the priority of each image's request.

tests/data/image_priorities.json keeps, for each case, the priorities that each image's request had in Chrome for
Testing 157.0.8103.79, headless on macOS, from its own network log: the one it started with, and each that it got while
it ran, as net::RequestPriority names them. No image gets an answer while a case runs. tests/test_page_program.py
compares them with what a Page asks its Session for.
"""

import json
from dataclasses import dataclass
from pathlib import Path

__all__ = ["BLOCKING_SCRIPT", "CASES", "CHROME", "Case"]

# The script that holds the parser back in a case of the preload scanner. It is to be answered, with nothing, once the
# scanner has asked for the images behind it.
BLOCKING_SCRIPT = "blocks.js"

# `frames(count)` is a promise of the frame `count` frames on, and `done` settles once the case is over.
_HEAD = (
    "<!doctype html><link rel=icon href='data:,'>"
    "<style>body { margin: 0 } .in { position: absolute; top: 0; left: 0 } .below { position: absolute; top: 9000px }"
    " .box { width: 9px; height: 9px }</style>"
    "<script>"
    "const frames = async (count) => { while (count--) await new Promise((r) => requestAnimationFrame(r)); };"
    "let finish; window.done = new Promise((resolve) => { finish = resolve; });"
    "</script>"
)


@dataclass(frozen=True)
class Case:
    """A page that has three frames, runs `script`, the body of an async function, and has three more.

    A script inserts `markup`, so that the preload scanner does not see it, unless `is_scanned`: then the markup is the
    page's own, behind a script that holds the parser back. `head` ends the page's head. One that `lays_out` has its
    body laid out as soon as the markup is in it.
    """

    markup: str
    script: str = ""
    head: str = ""
    is_scanned: bool = False
    lays_out: bool = False

    def page(self) -> str:
        end = f"(async () => {{ await frames(3); {self.script} await frames(3); finish(null); }})();"
        if self.lays_out:
            end = f"document.body.offsetHeight; {end}"
        if self.is_scanned:
            body = f"<script src={BLOCKING_SCRIPT}></script>{self.markup}<script>{end}</script>"
        else:
            body = f"<script>document.body.insertAdjacentHTML('beforeend', `{self.markup}`); {end}</script>"
        return f"{_HEAD}{self.head}<body>{body}"


# An image far below the viewport, and one at the top of it. Both are too small for the higher priority that the preload
# scanner gives the first few images.
_BELOW = "<img class=below src=below width=9 height=9>"
_IN = "<img class=in src=seen width=9 height=9>"
# One at the end of a box that scrolls.
_SCROLLED = (
    "<div id=box style='overflow: scroll; height: 50px'><div style='height: 8000px'></div>"
    "<img src=seen width=9 height=9></div>"
)
_FOREIGN = (
    "<svg class=in height=9><foreignObject width=9 height=9><img src=seen width=9 height=9></foreignObject></svg>"
)
# One of a high priority that no element of the document shows.
_HIGH = "const high = new Image(9, 9); high.fetchPriority = 'high'; high.src = 'seen';"
_PRELOAD = "<link rel=preload as=image href=seen>"


def _styled(declarations: str, place: str = "in") -> Case:
    return Case(f"<div class='{place} box' style='{declarations}'></div>")


CASES: dict[str, Case] = {
    "img": Case(_IN),
    "img_below": Case(_BELOW),
    "img_beside": Case(_IN.replace("src", "style='left: 9000px' src")),
    # Its place counts without its transforms, its clips and its visibility.
    "img_transformed_out_of_view": Case(_IN.replace("src", "style='transform: translateX(-9000px)' src")),
    "img_transformed_into_view": Case(_BELOW.replace("src", "style='transform: translateY(-9000px)' src")),
    "img_clipped": Case(f"<div style='overflow: hidden; height: 0; width: 0; position: relative'>{_IN}</div>"),
    "img_not_visible": Case(_IN.replace("src", "style='visibility: hidden' src")),
    "img_not_rendered": Case(_IN.replace("src", "style='display: none' src")),
    "img_empty": Case("<img class=in src=seen style='width: 0; height: 0'>"),
    "img_without_a_size": Case("<img class=in src=seen>"),
    # Only a layout looks for the images in the viewport, and a scroll needs none.
    "img_scrolled_away": Case(_SCROLLED),
    "img_scrolled_to": Case(_SCROLLED, "box.scrollTop = 9000;"),
    "img_scrolled_to_and_laid_out": Case(_SCROLLED, "box.scrollTop = 9000; document.body.append('text');"),
    "img_moved_into_view": Case(_BELOW.replace("<img", "<img id=moved"), "moved.className = 'in';"),
    "img_moved_out_of_view": Case(_IN.replace("<img", "<img id=moved"), "moved.className = 'below';"),
    "img_not_inserted": Case("", "new Image(9, 9).src = 'seen';"),
    "img_inserted_later": Case(
        "",
        "const image = new Image(9, 9); image.src = 'seen'; image.className = 'in'; await frames(3);"
        " document.body.append(image);",
    ),
    "img_of_high_priority_below": Case(_BELOW.replace("src", "fetchpriority=high src")),
    "img_of_low_priority": Case(_IN.replace("src", "fetchpriority=low src")),
    # Below the page's viewport, in its frame's.
    "img_in_a_frame": Case("<iframe class=below srcdoc='<img src=seen width=9 height=9>'></iframe>"),
    # It loads as it comes near the viewport, and then comes into it.
    "lazy_img": Case(
        "<img id=lazy loading=lazy src=seen width=9 height=9 style='position: absolute; top: calc(100vh + 100px)'>",
        "lazy.style.top = 0;",
    ),
    "lazy_img_near": Case(
        "<img loading=lazy src=seen width=9 height=9 style='position: absolute; top: calc(100vh + 100px)'>",
        "document.body.append('text');",
    ),
    # It waits far below, so that its request goes with the priority of the one that starts it.
    "lazy_img_below_then_img_of_high_priority": Case(
        _BELOW.replace("<img", "<img loading=lazy"), _HIGH.replace("seen", "below")
    ),
    "lazy_img_below_of_high_priority_later": Case(
        _BELOW.replace("<img", "<img id=lazy loading=lazy"), "lazy.fetchPriority = 'high'; lazy.className = 'in';"
    ),
    "svg_image": Case("<svg class=in width=9 height=9><image href=seen width=9 height=9 /></svg>"),
    "svg_use_of_an_image": Case(
        "<svg class=in width=9 height=9><image id=used href=seen width=9 height=9 /><use href='#used' /></svg>"
    ),
    "foreign_object": Case(_FOREIGN),
    # The transforms inside an svg count, unlike those of a style around an image.
    "foreign_object_transformed_out_of_view": Case(_FOREIGN.replace("width", "transform='translate(0 9000)' width", 1)),
    "input": Case("<input type=image class='in box' src=seen>"),
    "poster": Case("<video class='in box' poster=seen></video>"),
    "object": Case("<object class='in box' type=image/png data=seen></object>"),
    "embed": Case("<embed class='in box' type=image/png src=seen>"),
    # Only an object or an embed starts its image before that layout, which raises it.
    "img_laid_out_at_once": Case(_IN, lays_out=True),
    "input_laid_out_at_once": Case("<input type=image class='in box' src=seen>", lays_out=True),
    "object_laid_out_at_once": Case("<object class='in box' type=image/png data=seen></object>", lays_out=True),
    "embed_laid_out_at_once": Case("<embed class='in box' type=image/png src=seen>", lays_out=True),
    "preload_unused": Case(_PRELOAD),
    "preload_then_img": Case(_PRELOAD, f"document.body.insertAdjacentHTML('beforeend', `{_IN}`);"),
    "preload_then_background": Case(
        _PRELOAD,
        "document.body.insertAdjacentHTML('beforeend', `<div class='in box' style='background: url(seen)'></div>`);",
    ),
    # Without a box, so by its use alone.
    "preload_then_img_of_high_priority": Case(_PRELOAD, _HIGH),
    # The page holds the preload back as long as it has no body and two requests run. It starts sooner by its use, and
    # yet with its first priority.
    "held_preload_then_img_of_high_priority": Case(
        "",
        head=f"<script async src=held-1></script><script async src=held-2></script>{_PRELOAD}<script>{_HIGH}</script>",
    ),
    "scanned_img": Case(_BELOW + _IN, is_scanned=True),
    # Both get the scanner's higher priority, as neither says that it is small.
    "scanned_big_img": Case("<img class=below src=below><img class=in src=seen>", is_scanned=True),
    # The scanner raises five images, and one whose URL has its request already counts again.
    "scanned_big_img_after_five_of_one_url": Case(
        "<img class=in src=seen>" * 5 + "<img class=below src=below>", is_scanned=True
    ),
    "background": _styled("background: url(seen)"),
    "background_below": _styled("background: url(seen)", place="below"),
    "background_of_a_set": _styled("background: image-set(url(seen) 1x)"),
    # An inline has no box that could say where it is.
    "background_of_an_inline": Case("<span style='background: url(seen)'>x</span>"),
    "cross_fade": _styled("background: -webkit-cross-fade(url(seen), url(data:,), 50%)"),
    "mask": _styled("mask: url(seen)"),
    "border": _styled("border: 1px solid; border-image: url(seen)"),
    "mask_border": _styled("-webkit-mask-box-image: url(seen)"),
    "reflection": _styled("-webkit-box-reflect: below 0 url(seen)"),
    "cursor": _styled("cursor: url(seen), auto"),
    "shape": _styled("shape-outside: url(seen); float: left; position: static"),
    "content": _styled("content: url(seen)"),
    "marker": Case("<ul class=in style='left: 50px; list-style-image: url(seen)'><li>x</ul>"),
}

_RECORDED = Path(__file__).parent / "data" / "image_priorities.json"
# The priorities of each image's request, by its name, for each case.
CHROME: dict[str, dict[str, list[str]]] = json.loads(_RECORDED.read_text(encoding="utf-8"))["priorities"]
