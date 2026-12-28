"""Pages whose entries of paint timing hang on the user, on when something comes, or on where a frame is.

tests/test_page_paint_timing.py opens each in a Page and compares what its script tells with what Chrome gave for it, in
tests/data/paint_timing_pages.json. Chrome had the steps from its DevTools Protocol.
"""

import base64
import json
from dataclasses import dataclass, field

from tests.page_fonts import font
from tests.script_pages import Case, Route

__all__ = ["PAGES", "PaintedPage"]

_HTML = "text/html; charset=utf-8"
# A's box is as wide as the font size and draws nothing outside, so that a text's size is known.
_LETTER = font({"A": 1000}, side_bearing=100)
_FONT = base64.b64encode(_LETTER).decode()
_FONT_FACE = f"@font-face {{ font-family: T; src: url(data:font/ttf;base64,{_FONT}) }}"

# What each document has: a font, and functions that say what its entries are. tell() waits until those of the changes
# before it have come.
_HEAD = """<!doctype html><meta charset=utf-8><title>t</title>
<style>$FONT_FACE
body, p { margin: 0 } body { font: 20px/1 T } iframe { border: 0; width: 200px; height: 150px }</style>
<script>
const frames = async (count) => { for (let i = 0; i < count; ++i) await new Promise(requestAnimationFrame); };
const pause = (time) => new Promise((resolve) => setTimeout(resolve, time));
const loaded = new Promise((resolve) => addEventListener("load", () => setTimeout(resolve)));
const heard = { paint: [], "largest-contentful-paint": [], element: [] };
const observe = (type, more) => new PerformanceObserver((list) => heard[type].push(...list.getEntries())).observe({ type, ...more });
const rect = ({ x, y, width, height }) => [x, y, width, height].map(Math.round);
const add = (id, content, style = "") =>
  document.body.insertAdjacentHTML("beforeend", `<p id=${id} elementtiming=${id} style="${style}">${content}</p>`);
const settled = async () => { await loaded; await frames(3); await pause(200); await frames(2); };
const said = () => ({
  paint: heard.paint.map(({ name }) => name).join(" "),
  largest: heard["largest-contentful-paint"].map(({ id, size }) => [id, size]),
  element: heard.element.map(({ identifier, intersectionRect }) => [identifier, rect(intersectionRect)]) });
const largest = (id) => heard["largest-contentful-paint"].find((entry) => entry.id === id);
</script>
"""
_OBSERVED = "<script>for (const type in heard) observe(type);</script>"
# An observer that comes once the page has loaded, as those of the libraries that measure pages do.
_ASKED_LATE = """await settled();
for (const type of ["paint", "largest-contentful-paint"]) observe(type, { buffered: true });
await pause(300);"""
_TELL = "await settled(); return said();"
# What the document of a frame tells the page around it, once that asks.
_TELLS_PARENT = (
    """<script>onmessage = async ({ source }) => { await settled(); source.postMessage(said(), "*"); };</script>"""
)
_ASK_FRAME = """await loaded; const frame = document.querySelector("iframe");
frame.contentWindow.postMessage(0, "*");
const inside = await new Promise((resolve) => (onmessage = ({ data }) => resolve(data)));"""


@dataclass(frozen=True)
class PaintedPage:
    """A page, what is done to it, and the script that then tells of it.

    A step is `move X Y`, `click X Y` or `press KEY`, or else a script. `tells` is the body of an async function.
    """

    body: str
    tells: str = _TELL
    steps: tuple[str, ...] = ()
    is_observed: bool = True
    has_font: bool = True
    # The body of the document at /frame.
    frame: str = ""
    routes: dict[str, Route] = field(default_factory=dict[str, Route])

    @property
    def case(self) -> Case:
        head = _HEAD.replace("$FONT_FACE", _FONT_FACE if self.has_font else "")
        page = head + (_OBSERVED if self.is_observed else "") + "<body>" + self.body
        frame = head + _OBSERVED + _TELLS_PARENT + "<body>" + self.frame
        documents = {"/": Route(page, _HTML), "/frame": Route(frame, _HTML)}
        return Case(documents | self.routes)


def _image(width: int, height: int, hold: str | None = None) -> Route:
    comment = "x" * 200
    svg = f"<svg xmlns='http://www.w3.org/2000/svg' width='{width}' height='{height}'><!--{comment}--></svg>"
    return Route(svg, "image/svg+xml", hold=hold)


_TEXT = "<p id=a elementtiming=a>AA</p>"
_LATER = 'add("b", "AAAA"); add("c", "AAAAA");'
_OTHER_ORIGIN = """<script>
const frame = document.createElement("iframe");
frame.src = `http://localhost:${location.port}/frame`;
frame.style.cssText = "position: absolute; $STYLE";
document.body.append(frame);
</script>"""
# Its text comes once the frame knows where in the page it is, which it may not yet at its first paint in Chrome.
_LATE_TEXT = "<script>settled().then(() => add('a', '$TEXT'));</script>"
_ASK_OTHER_ORIGIN = "await loaded; await pause(800);" + _ASK_FRAME + "return { page: said(), inside };"
# Whether the frame after one that paints comes behind a task that was posted before anybody asked for the frame. The one
# that paints takes longer than from one vsync to the next, so another that nobody asked for would come right behind it:
# after the message that it posted itself, and before the task that this one posts. The change comes in a task of its own,
# as settled() ends within a frame, which would lay it out itself, or in the frame's callback. The text makes the page no
# longer, as one that gets scrollbars has the next frame come in Chrome.
_NEXT_FRAME = """await settled();
const post = (task) => {
  const { port1, port2 } = new MessageChannel();
  port1.onmessage = task;
  port2.postMessage(0);
};
const next = async (change, is_within = false, length = 40) => {
  const change_with_text = () => { add("n", "AAAA", "position: absolute; top: 0"); change(); };
  await pause(0);
  if (!is_within) change_with_text();
  await new Promise((resolve) => requestAnimationFrame(() => {
    if (is_within) change_with_text();
    post(resolve);
    for (const end = performance.now() + length; performance.now() < end;);
  }));
  const order = [];
  post(() => order.push("task"));
  await new Promise((resolve) => requestAnimationFrame(() => resolve(order.push("frame"))));
  await settled();
  return order.join(" ");
};
"""
_CHANGES_WITHIN = """const a = document.getElementById("a"); const orders = [];
for (const change of [() => {}, () => { a.style.color = "red"; }, () => getSelection().selectAllChildren(a),
                      () => document.body.append(document.createElement("input"))]) orders.push(await next(change, true));
"""
# What only the first layout of an element makes: the trees inside of form controls and details, the copy of a <use>, the
# boxes of markers and generated content, the parts of a scrollbar, a frame's document. None that starts an animation: the
# frame that this asks for comes before the task or after it, by where between two vsyncs the long one ends.
_FIRST_LAYOUTS = {
    "a text field": "<input value=x>",
    "a button of a form": "<input type=submit>",
    "a file input": "<input type=file>",
    "a text area": "<textarea>x</textarea>",
    "a select": "<select><option>x</select>",
    "a list box": "<select size=2><option>x</select>",
    "a select that the page styles": "<select style='appearance: base-select'><option>x</select>",
    "details": "<details open><summary>s</summary>x</details>",
    "details without a summary": "<details open>x</details>",
    "a copy in SVG": "<svg width=9 height=9><defs><rect id=r width=5 height=5 /></defs><use href=#r /></svg>",
    "a marker": "<ul><li>x</ul>",
    "a marker with content": "<style>.m::marker { content: 'm' }</style><ul><li class=m>x</ul>",
    "generated content": "<q>x</q>",
    "a first letter": "<style>.f::first-letter { color: red }</style><p class=f>xy</p>",
    "a scrollbar": "<div style='overflow: scroll; height: 50px'><p style='height: 90px'></div>",
    "a scrollbar that the page styles": "<style>.s { overflow: scroll; height: 50px } .s::-webkit-scrollbar { width: 9px }"
    "</style><div class=s><p style='height: 90px'></div>",
    "a frame": "<iframe></iframe>",
}
_FRAME = "<iframe src=/frame style='position: absolute; $STYLE'></iframe>"
_TELL_BOTH = _ASK_FRAME + "return { page: said(), inside };"
# Holds the page's load until it has painted something, and 300 ms more.
_LOADS_LATE = """<img src=/last.svg width=1 height=1 style="position: absolute; opacity: 0"><script>
new PerformanceObserver(async () => { $THEN await pause(300); fetch("/mark/last"); }).observe({ type: "paint" });
</script>"""
_LAST = {"/last.svg": _image(1, 1, hold="last")}
# An image that is there before its element has a box, and no frame between them.
_KNOWN_IMAGE = """const image = new Image(60, 50); image.id = "i"; image.src = "/image.svg"; await image.decode();
document.body.append(image); const end = performance.now() + 20; while (performance.now() < end); performance.mark("f");"""
# Fills the document that a window has, and tells whether it then had a frame, and its entries.
_FILLED = """const filled = async (view) => {
  let framed = false;
  view.requestAnimationFrame(() => { framed = true; });
  view.document.body.innerHTML = "<p id=a>AAAA</p>";
  await pause(500);
  const largest = [];
  new view.PerformanceObserver((list) => largest.push(...list.getEntries())).observe({ type: "largest-contentful-paint", buffered: true });
  await pause(300);
  return [framed, view.performance.getEntriesByType("paint").map(({ name }) => name).join(" "), largest.map(({ id }) => id).join(" ")];
};
"""
_BEFORE_LOAD = """const [{ loadEventStart }] = performance.getEntriesByType("navigation");
const first = performance.getEntriesByName("first-contentful-paint")[0].startTime;
const before = (id) => { const entry = largest(id); return !!entry && first < entry.startTime && entry.startTime < loadEventStart; };"""

PAGES: dict[str, PaintedPage] = {
    "nothing_done": PaintedPage(_TEXT, steps=(_LATER,)),
    "a_key": PaintedPage(_TEXT, steps=("press a", _LATER)),
    "a_move": PaintedPage(_TEXT, steps=("move 50 50", _LATER)),
    "a_click": PaintedPage(_TEXT, steps=("click 50 50", _LATER)),
    # The button goes down with the focus in the page, and up with it in the frame.
    "a_click_in_a_frame": PaintedPage(
        _TEXT + _FRAME.replace("$STYLE", "top: 100px; left: 0"),
        _TELL_BOTH,
        (
            "click 50 150",
            _LATER + ' frames(1).then(() => document.querySelector("iframe").contentWindow.eval(`add("d", "AAA")`));',
        ),
        frame=_TEXT,
    ),
    "two_clicks_in_a_frame": PaintedPage(
        _TEXT + _FRAME.replace("$STYLE", "top: 100px; left: 0"),
        _TELL_BOTH,
        ("click 50 150", "click 50 150", 'document.querySelector("iframe").contentWindow.eval(`add("d", "AAA")`);'),
        frame=_TEXT,
    ),
    # The document that a frame has from the start, which a script fills.
    "a_blank_frame": PaintedPage(
        _TEXT
        + """<iframe></iframe><script>
        frames(2).then(() => { document.querySelector("iframe").contentDocument.body.textContent = "AAAA"; });</script>""",
        """await settled(); const { performance } = document.querySelector("iframe").contentWindow;
        return [said(), performance.getEntriesByType("paint").map(({ name }) => name).join(" ")];""",
    ),
    # The one that a frame shows until its page comes, which never does here. It is filled at once, and after some frames.
    "frames_whose_page_never_comes": PaintedPage(
        _TEXT,
        "await settled();"
        + _FILLED
        + """const waiting = async (count) => {
  const frame = document.createElement("iframe"); frame.src = "/never"; document.body.append(frame);
  await frames(count);
  return filled(frame.contentWindow);
};
return [await waiting(0), await waiting(3)];""",
        routes={"/never": Route("", _HTML, hold="never")},
    ),
    # A window of no page, filled at once, and one whose page never comes, filled after some time, which has no frames.
    "windows_that_their_opener_fills": PaintedPage(
        _TEXT
        + "<script>"
        + _FILLED
        + """const windows = []; const size = "popup,width=300,height=200";
onclick = () => {
  if (windows.length) { const later = open("/never", "", size); windows.push(pause(300).then(() => filled(later))); }
  else windows.push(filled(open("", "", size)));
};</script>""",
        "await pause(1500); return Promise.all(windows);",
        ("click 50 50", "click 50 50"),
        routes={"/never": Route("", _HTML, hold="never")},
    ),
    # The page hears of neither, as the frame is of another process, which hears of the release once it has the focus.
    "a_click_in_a_frame_of_another_origin": PaintedPage(
        _TEXT + _OTHER_ORIGIN.replace("$STYLE", "top: 100px; left: 0"),
        _ASK_OTHER_ORIGIN,
        ("0;", "0;", "click 50 150", _LATER),
        frame=_LATE_TEXT.replace("$TEXT", "AA")
        + '<script>addEventListener("mouseup", () => frames(1).then(() => add("d", "AAA")));</script>',
    ),
    "asked_late": PaintedPage(_TEXT + "<p id=b>AAAA</p>", _ASKED_LATE + "return said();", is_observed=False),
    # What came before the load has the times of the frames that showed it.
    "texts_before_the_load": PaintedPage(
        _TEXT + _LOADS_LATE.replace("$THEN", 'add("b", "AAAA"); await pause(100); add("c", "AAAAA");'),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """return [said(), before("b"), before("c"), largest("b").startTime < largest("c").startTime];""",
        is_observed=False,
        routes=_LAST,
    ),
    # A text that gets its data only after it came.
    "a_text_filled_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            'add("b", ""); const text = new Text(); b.append(text); await pause(100); performance.mark("f"); text.data = "AAAA";',
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f");
        return [said(), before("b"), startTime < largest("b").startTime];""",
        is_observed=False,
        routes=_LAST,
    ),
    "an_image_before_the_load": PaintedPage(
        _TEXT
        + '<img id=i src=/image.svg width=60 height=50 style="display: block">'
        + _LOADS_LATE.replace("$THEN", 'fetch("/mark/image"); await new Promise((resolve) => (i.onload = resolve));'),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const { loadTime, renderTime } = largest("i");
        return [said(), before("i"), first < loadTime, loadTime < renderTime];""",
        is_observed=False,
        routes=_LAST | {"/image.svg": _image(60, 50, hold="image")},
    ),
    # Its box, which the frame makes, hears of it later than the element.
    "an_image_known_before_its_box": PaintedPage(
        f"<script>(async () => {{ {_KNOWN_IMAGE} }})();</script>",
        """await settled(); const [{ startTime }] = performance.getEntriesByName("f");
        const { loadTime, renderTime } = largest("i"); return [said(), startTime <= loadTime, loadTime < renderTime];""",
        routes={"/image.svg": _image(60, 50)},
    ),
    "an_image_laid_out_at_once": PaintedPage(
        f"""<script>(async () => {{ {_KNOWN_IMAGE}
        i.getBoundingClientRect(); performance.mark("g"); }})();</script>""",
        """await settled(); const [f, g] = ["f", "g"].map((name) => performance.getEntriesByName(name)[0].startTime);
        const { loadTime, renderTime } = largest("i");
        return [said(), f <= loadTime, loadTime <= g, g < renderTime];""",
        routes={"/image.svg": _image(60, 50)},
    ),
    "an_image_known_before_the_load": PaintedPage(
        _TEXT + _LOADS_LATE.replace("$THEN", _KNOWN_IMAGE),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f"); const { loadTime, renderTime } = largest("i");
        return [said(), before("i"), startTime <= loadTime, loadTime < renderTime];""",
        is_observed=False,
        routes=_LAST | {"/image.svg": _image(60, 50)},
    ),
    # The element has had its box for some frames when the image comes, and nothing asks for its layout until later.
    "a_late_image_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            """document.body.insertAdjacentHTML("beforeend", `<img id=i src=/image.svg width=60 height=50>`);
            await pause(100); performance.mark("f"); fetch("/mark/image");
            await new Promise((resolve) => (i.onload = resolve)); performance.mark("g");""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [f, g] = ["f", "g"].map((name) => performance.getEntriesByName(name)[0].startTime);
        const { loadTime } = largest("i"); return [said(), before("i"), f < loadTime, loadTime <= g];""",
        is_observed=False,
        routes=_LAST | {"/image.svg": _image(60, 50, hold="image")},
    ),
    # The page has it already when the element takes it.
    "an_image_taken_before_the_load": PaintedPage(
        _TEXT
        + '<img id=i width=60 height=50 style="display: block">'
        + _LOADS_LATE.replace(
            "$THEN",
            """const image = new Image(); image.src = "/image.svg"; await image.decode(); await pause(100);
            performance.mark("f"); i.src = "/image.svg";""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f"); const { loadTime, renderTime } = largest("i");
        return [said(), before("i"), startTime <= loadTime, loadTime < renderTime];""",
        is_observed=False,
        routes=_LAST | {"/image.svg": _image(60, 50)},
    ),
    # The same source again shows nothing new, so that the text after the image does not hide it.
    "an_image_set_again_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            """await pause(100);
            document.body.insertAdjacentHTML("beforeend", `<img id=i src=/image.svg width=60 height=50>`);
            await new Promise((resolve) => (i.onload = resolve)); await pause(100);
            add("b", "AAAAAAAA"); await pause(100); performance.mark("f"); i.src = i.src; await pause(100);""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f");
        return [said(), before("i"), largest("i").startTime < startTime, largest("b").startTime < startTime];""",
        is_observed=False,
        routes=_LAST | {"/image.svg": _image(60, 50)},
    ),
    # The style's image shows instead of the poster, which comes later.
    "a_poster_behind_content_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            """await pause(100);
            document.body.insertAdjacentHTML("beforeend", `<video id=i style="content: url(/image.svg)"></video>`);
            i.getBoundingClientRect(); await pause(200); performance.mark("f"); i.poster = "/poster.svg"; await pause(200);""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f");
        return [said(), before("i"), largest("i").startTime < startTime];""",
        is_observed=False,
        routes=_LAST | {"/image.svg": _image(60, 50), "/poster.svg": _image(60, 50)},
    ),
    # A font that comes later moves the text that waited for it and no other.
    "a_font_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            f"""await pause(100); performance.mark("f");
            const font = await (await fetch("data:font/ttf;base64,{_FONT}")).blob();
            document.head.insertAdjacentHTML("beforeend",
              `<style>@font-face {{ font-family: U; src: url(${{URL.createObjectURL(font)}}) }}</style>`);
            add("b", "AAAA", "font-family: U"); await document.fonts.load("20px U", "A");""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f");
        return [said(), before("b"), largest("a").startTime < startTime, startTime < largest("b").startTime];""",
        is_observed=False,
        routes=_LAST,
    ),
    # A text waits for each face of its font that it needs, and not for that of its spaces alone.
    "two_faces_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            """await pause(100);
            document.head.insertAdjacentHTML("beforeend", `<style>
              @font-face { font-family: U; src: url(/space.ttf); unicode-range: U+20 }
              @font-face { font-family: U; src: url(/letter.ttf); unicode-range: U+41 }</style>`);
            add("b", "AA AA", "font-family: U"); await document.fonts.load("20px U", " "); await pause(200);
            performance.mark("f"); fetch("/mark/letter"); await document.fonts.load("20px U", "A");""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f");
        return [said(), before("b"), largest("a").startTime < startTime, startTime < largest("b").startTime];""",
        is_observed=False,
        routes=_LAST
        | {
            "/space.ttf": Route(font({" ": 500}), "font/ttf"),
            "/letter.ttf": Route(_LETTER, "font/ttf", hold="letter"),
        },
    ),
    # A text waits for its font no longer than `font-display` says.
    "a_stand_in_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            """await pause(100);
            document.head.insertAdjacentHTML("beforeend",
              `<style>@font-face { font-family: U; src: url(/letter.ttf); font-display: fallback }</style>`);
            add("b", "AAAA", "font-family: U, T"); await pause(600);
            performance.mark("f"); fetch("/mark/letter"); await document.fonts.load("20px U", "A");""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f");
        return [said(), before("b"), largest("a").startTime < largest("b").startTime, largest("b").startTime < startTime];""",
        is_observed=False,
        routes=_LAST | {"/letter.ttf": Route(_LETTER, "font/ttf", hold="letter")},
    ),
    # It waits for a face of its font that another text needs, as long as that loads.
    "a_face_of_another_text_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            """await pause(100);
            document.head.insertAdjacentHTML("beforeend", `<style>
              @font-face { font-family: U; src: url(/first.ttf); unicode-range: U+41 }
              @font-face { font-family: U; src: url(/second.ttf); unicode-range: U+42 }</style>`);
            add("b", "AAAA", "font-family: U, T"); add("c", "B", "font-family: U, T");
            await document.fonts.load("20px U", "A"); await pause(200);
            performance.mark("f"); fetch("/mark/second"); await document.fonts.load("20px U", "B");""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f");
        return [said(), before("b"), startTime < largest("b").startTime];""",
        is_observed=False,
        routes=_LAST
        | {
            "/first.ttf": Route(_LETTER, "font/ttf"),
            "/second.ttf": Route(font({"B": 1000}, side_bearing=100), "font/ttf", hold="second"),
        },
    ),
    # One that begins to load once the text shows does not move it.
    "a_later_face_before_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace(
            "$THEN",
            """await pause(100);
            document.head.insertAdjacentHTML("beforeend", `<style>
              @font-face { font-family: U; src: url(/first.ttf); unicode-range: U+41 }
              @font-face { font-family: U; src: url(/second.ttf); unicode-range: U+42 }</style>`);
            add("b", "AAAA", "font-family: U, T"); await document.fonts.load("20px U", "A"); await pause(200);
            performance.mark("f"); await document.fonts.load("20px U", "B");""",
        ),
        _ASKED_LATE
        + _BEFORE_LOAD
        + """const [{ startTime }] = performance.getEntriesByName("f");
        return [said(), before("b"), largest("b").startTime < startTime];""",
        is_observed=False,
        routes=_LAST
        | {
            "/first.ttf": Route(_LETTER, "font/ttf"),
            "/second.ttf": Route(font({"B": 1000}, side_bearing=100), "font/ttf"),
        },
    ),
    "gone_before_the_load": PaintedPage(
        _TEXT + _LOADS_LATE.replace("$THEN", 'add("b", "AAAA"); await pause(100); b.remove();'),
        _ASKED_LATE + "return said();",
        is_observed=False,
        routes=_LAST,
    ),
    # Its request goes out as the load event fires, and it comes 300 ms later.
    "an_image_after_the_load": PaintedPage(
        _TEXT + '<script>onload = async () => { document.body.insertAdjacentHTML("beforeend", '
        '`<img id=i src=/image.svg width=60 height=50>`); await pause(300); fetch("/mark/image"); };</script>',
        "await loaded; await new Promise((resolve) => (i.complete ? resolve() : i.onload = resolve));"
        + _ASKED_LATE
        + "return said();",
        is_observed=False,
        routes={"/image.svg": _image(60, 50, hold="image")},
    ),
    "a_blob_after_the_load": PaintedPage(
        _TEXT
        + _LOADS_LATE.replace("$THEN", "await pause(100);")
        + """<script>onload = () => {
        const text = "<svg xmlns='http://www.w3.org/2000/svg' width='60' height='50'><!--" + "x".repeat(1 << 22) + "--></svg>";
        const url = URL.createObjectURL(new Blob([text], { type: "image/svg+xml" }));
        document.body.insertAdjacentHTML("beforeend", `<img id=i src="${url}" width=60 height=50>`); };</script>""",
        "await loaded; await new Promise((resolve) => (i.complete ? resolve() : i.onload = resolve));"
        + _ASKED_LATE
        + "return said();",
        is_observed=False,
        routes=_LAST,
    ),
    "a_text_after_the_load": PaintedPage(
        _TEXT, _ASKED_LATE + "return said();", ('settled().then(() => add("b", "AAAA"));',), is_observed=False
    ),
    # They change after the frame that painted the text, and before the display has shown that.
    "attributes_after_the_paint": PaintedPage(
        _TEXT,
        "await settled(); await pause(300); return said();",
        (
            """settled().then(() => { add("b", "AAAA"); requestAnimationFrame(() => setTimeout(() => {
            b.setAttribute("elementtiming", "c"); b.id = "d"; })); });""",
        ),
    ),
    "a_removed_element": PaintedPage(
        _TEXT,
        """await settled(); const entry = largest("a"); const element = a; const given = [entry.element === element];
        element.remove(); given.push(entry.element, entry.id); document.body.append(element); given.push(entry.element === element);
        return given;""",
    ),
    "a_frame_at_the_edge": PaintedPage(
        _FRAME.replace("$STYLE", "left: -50px; top: 0"), _TELL_BOTH, frame="<p id=a elementtiming=a>AAAA</p>"
    ),
    "another_origin_at_the_edge": PaintedPage(
        _OTHER_ORIGIN.replace("$STYLE", "left: -50px; top: 0"),
        _ASK_OTHER_ORIGIN,
        frame=_LATE_TEXT.replace("$TEXT", "AAAA"),
    ),
    "a_scaled_frame": PaintedPage(
        _FRAME.replace("$STYLE", "left: 0; top: 0; transform-origin: 0 0; transform: scale(2)"), _TELL_BOTH, frame=_TEXT
    ),
    "another_origin_scaled": PaintedPage(
        _OTHER_ORIGIN.replace("$STYLE", "left: 0; top: 0; transform-origin: 0 0; transform: scale(2)"),
        _ASK_OTHER_ORIGIN,
        frame=_LATE_TEXT.replace("$TEXT", "AA"),
    ),
    # What the frame shows only once the page around it has scrolled.
    "a_frame_scrolled_to": PaintedPage(
        _FRAME.replace("$STYLE", "left: 0; top: 6000px"),
        "await settled(); await pause(300);" + _TELL_BOTH,
        ("settled().then(() => scrollTo(0, 5900));",),
        frame=_TEXT,
    ),
    "a_frame_below": PaintedPage(_FRAME.replace("$STYLE", "left: 0; top: 2000px"), _TELL_BOTH, frame=_TEXT),
    "a_frame_far_below": PaintedPage(_FRAME.replace("$STYLE", "left: 0; top: 6000px"), _TELL_BOTH, frame=_TEXT),
    "a_task_before_the_next_frame": PaintedPage(
        _TEXT,
        _NEXT_FRAME
        + """const a = document.getElementById("a");
return [await next(() => {}), await next(() => { a.style.color = "red"; }), await next(() => getSelection().selectAllChildren(a)),
  heard.element.length];""",
    ),
    "a_task_before_the_next_frame_of_two_documents": PaintedPage(
        _FRAME.replace("$STYLE", "left: 0; top: 0"),
        _NEXT_FRAME
        + """const inside = window[0].document.getElementById("a");
return [await next(() => {}), await next(() => { inside.style.color = "red"; }), heard.element.length];""",
        frame=_TEXT,
    ),
    "a_task_before_the_next_frame_after_first_layouts": PaintedPage(
        _TEXT + "<div id=box></div>",
        _NEXT_FRAME
        + f"""const box = document.getElementById("box"); const orders = {{}};
for (const [name, markup] of Object.entries({json.dumps(_FIRST_LAYOUTS)}))
  orders[name] = await next(() => {{ box.innerHTML = markup; }});
return orders;""",
    ),
    "a_task_before_the_next_frame_after_changes_within_one": PaintedPage(
        _TEXT, _NEXT_FRAME + _CHANGES_WITHIN + "return [...orders, heard.element.length];", has_font=False
    ),
    # A font that the page names is one more thing that waits for changes.
    "a_task_before_the_next_frame_after_changes_within_one_beside_a_font": PaintedPage(
        _TEXT, _NEXT_FRAME + _CHANGES_WITHIN + "return [...orders, heard.element.length];"
    ),
    # So are observers. One that begins to observe asks for the next frame itself, which comes before the task unless the
    # long one ends right behind a vsync, so that it gets several lengths.
    "a_task_before_the_next_frame_after_changes_within_one_beside_observers": PaintedPage(
        _TEXT,
        _NEXT_FRAME
        + """const observers = [new ResizeObserver(() => {}), new IntersectionObserver(() => {})];
for (const observer of observers) observer.observe(document.getElementById("a"));
"""
        + _CHANGES_WITHIN
        + """for (const observer of observers) {
  const observe = () => { observer.disconnect(); observer.observe(a); };
  let order;
  for (let length = 40; length < 70 && order != "frame task"; length += 3) order = await next(observe, true, length);
  orders.push(order);
}
return orders;""",
        has_font=False,
    ),
    "a_white_page": PaintedPage("<style>body { background: white }</style>"),
    "a_half_white_page": PaintedPage("<style>body { background: rgb(255 255 255 / 0.5) }</style>"),
    "a_red_page": PaintedPage("<style>body { background: red }</style>"),
    "an_image_that_draws_nothing": PaintedPage(
        "<style>body { background: url(/i.svg) 0 0 / 0 0 }</style>", routes={"/i.svg": _image(60, 50)}
    ),
    "a_white_frame": PaintedPage(
        _FRAME.replace("$STYLE", "left: 0; top: 0"), _TELL_BOTH, frame="<style>body { background: white }</style>"
    ),
    "a_frame_with_a_missing_image": PaintedPage(
        _FRAME.replace("$STYLE", "left: 0; top: 0"), _TELL_BOTH, frame="<style>body { background: url(/none) }</style>"
    ),
    "a_dark_frame": PaintedPage(
        _FRAME.replace("$STYLE", "left: 0; top: 0; color-scheme: light"),
        _TELL_BOTH,
        frame="<style>:root { color-scheme: dark } body { background: white }</style>",
    ),
    "another_origin_in_white": PaintedPage(
        _OTHER_ORIGIN.replace("$STYLE", "left: 0; top: 0"),
        _ASK_OTHER_ORIGIN,
        frame="<style>body { background: white }</style>",
    ),
    "a_hidden_frame": PaintedPage(
        _FRAME.replace("$STYLE", "left: 0; top: 0; visibility: hidden"), _TELL_BOTH, frame=_TEXT
    ),
    "a_frame_at_opacity_0": PaintedPage(
        _FRAME.replace("$STYLE", "left: 0; top: 0; opacity: 0"), _TELL_BOTH, frame=_TEXT
    ),
}
