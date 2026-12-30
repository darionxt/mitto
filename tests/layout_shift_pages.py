"""Pages whose layout shifts come after what the user does, or in frames.

tests/test_page_layout_shift.py opens each in a Page and compares what its script tells with what Chrome gave for it, in
tests/data/layout_shift_pages.json. Chrome had the steps from its DevTools Protocol.
"""

from dataclasses import dataclass

from tests.script_pages import Case, Route

__all__ = ["PAGES", "ShiftedPage"]

_HTML = "text/html; charset=utf-8"

# What each document has: a box of 60 by 50 px that shift() moves by 20 px, and told(), which says of each entry the area
# times the distance in px, whether an input came shortly before it, whether one had come at all, and how many boxes moved.
_HEAD = """<!doctype html><meta charset=utf-8><title>t</title>
<style>html { overflow: hidden } body { margin: 0 } iframe { border: 0; width: 200px; height: 150px; position: absolute }
#b { position: absolute; top: 60px; left: 0; width: 60px; height: 50px; background: red }</style>
<script>
const frames = async (count) => { for (let i = 0; i < count; ++i) await new Promise(requestAnimationFrame); };
const pause = (time) => new Promise((resolve) => setTimeout(resolve, time));
const loaded = new Promise((resolve) => addEventListener("load", () => setTimeout(resolve)));
const heard = [];
const observe = (more) =>
  new PerformanceObserver((list) => heard.push(...list.getEntries())).observe({ type: "layout-shift", ...more });
const settled = async () => { await loaded; await frames(3); await pause(50); await frames(2); };
const shift = () => { b.style.top = `${b.offsetTop + 20}px`; };
const told = () => heard.map(({ value, hadRecentInput, lastInputTime, sources }) =>
  [Math.round(value * innerWidth * innerHeight * Math.max(innerWidth, innerHeight)), hadRecentInput, lastInputTime > 0,
   sources.length]);
</script>
"""
_OBSERVED = "<script>observe();</script>"
_BOX = "<div id=b></div>"
_TELL = "await settled(); return told();"
# What the document of a frame does and tells once the page around it asks.
_TELLS_PARENT = """<script>addEventListener("message", async ({ source, data }) => {
  if (data === "tell") { await settled(); source.postMessage(told(), "*"); } });</script>"""
_TELL_BOTH = """await settled(); const frame = document.querySelector("iframe");
frame.contentWindow.postMessage("tell", "*");
return [told(), await new Promise((resolve) => (onmessage = ({ data }) => resolve(data)))];"""
_FRAME = "<iframe src=/frame style='top: 0; left: 200px'></iframe>"
_IN_COLUMNS = (
    "<div style='columns: 2; column-gap: 0; width: 400px; height: 150px'>"
    "<iframe src=/frame style='position: static'></iframe></div>"
)
_OTHER_ORIGIN = """<script>
const frame = document.createElement("iframe");
frame.src = `http://localhost:${location.port}/frame`;
frame.style.cssText = "top: 0; left: 200px";
document.body.append(frame);
</script>"""
# Moves the box at the first event of a type.
_AT = "<script>addEventListener('$TYPE', shift, { once: true });</script>"
# Each document moves its box when a button or a key goes up in it or in the other.
_SHIFTS_BOTH = """<script>
const isPage = top === window;
const all = () => { shift(); (isPage ? document.querySelector("iframe").contentWindow : parent).postMessage("shift", "*"); };
addEventListener("mouseup", all); addEventListener("keyup", all);
addEventListener("message", ({ data }) => { if (data === "shift") shift(); });
</script>"""

_ADD = "document.body.append(document.createElement('div'))"
_ADD_BOX = "document.body.insertAdjacentHTML('beforeend', '<div id=b></div>')"
# A change in a task between two frames, the second of which asks for shifts and moves the box.
_BETWEEN_FRAMES = (
    "frames(1).then(() => { setTimeout(() => $CHANGE); return frames(1); }).then(() => { observe(); shift(); })"
)


@dataclass(frozen=True)
class ShiftedPage:
    """A page, what is done to it, and the script that then tells of it.

    A step is `move X Y`, `down`, `up`, `click X Y`, `drag X Y X Y` or `press KEY`, or else a script to wait for. `tells`
    is the body of an async function.
    """

    body: str = _BOX
    tells: str = _TELL
    steps: tuple[str, ...] = ()
    is_observed: bool = True
    # The body of the document at /frame.
    frame: str = _BOX

    @property
    def case(self) -> Case:
        page = _HEAD + (_OBSERVED if self.is_observed else "") + "<body>" + self.body
        frame = _HEAD + _OBSERVED + _TELLS_PARENT + "<body>" + self.frame
        return Case({"/": Route(page, _HTML), "/frame": Route(frame, _HTML)})


PAGES: dict[str, ShiftedPage] = {
    "nothing_done": ShiftedPage(steps=("shift()",)),
    # The box moves as soon as the event comes, so that a slow computer changes nothing.
    "after_a_click": ShiftedPage(_BOX + _AT.replace("$TYPE", "mouseup"), steps=("click 150 20",)),
    "long_after_a_click": ShiftedPage(steps=("click 150 20", "pause(700)", "shift()")),
    "after_a_move": ShiftedPage(_BOX + _AT.replace("$TYPE", "mousemove"), steps=("move 150 20",)),
    "after_a_key": ShiftedPage(_BOX + _AT.replace("$TYPE", "keyup"), steps=("press a",)),
    "after_a_modifier": ShiftedPage(_BOX + _AT.replace("$TYPE", "keyup"), steps=("press Shift",)),
    "long_after_a_key": ShiftedPage(steps=("press a", "pause(700)", "shift()")),
    # What moves while a button is down is told of once it is up, as one shift without its boxes.
    "while_a_button_is_down": ShiftedPage(
        tells="await settled(); return [before, told()];",
        steps=("move 150 20", "down", "shift()", "shift()", "globalThis.before = told()", "up"),
    ),
    "long_after_a_button_went_down": ShiftedPage(steps=("move 150 20", "down", "pause(700)", "shift()", "up")),
    # The system has the end of a drag, so the document takes the button for pressed ever after.
    "after_a_drag": ShiftedPage(
        _BOX
        + "<div id=d draggable=true style='position: absolute; top: 0; left: 100px; width: 60px; height: 50px'></div>"
        "<script>const ended = new Promise((resolve) => addEventListener('dragend', resolve));</script>",
        tells="await settled(); return [before, told()];",
        steps=(
            "drag 120 20 250 100",
            "ended.then(() => 0)",
            "shift()",
            "globalThis.before = told()",
            "click 150 120",
            "pause(700)",
            "shift()",
        ),
    ),
    "before_a_button_is_down": ShiftedPage(steps=("shift()", "move 150 20", "down", "up")),
    "after_a_change": ShiftedPage(
        _BOX + "<input id=i style='position: absolute; top: 0; left: 100px' onchange='shift()'>",
        steps=("i.focus()", "press a", "pause(700)", "i.blur()"),
    ),
    "after_a_change_by_a_script": ShiftedPage(
        _BOX + "<input id=i style='position: absolute; top: 0; left: 100px' onchange='shift()'>",
        steps=("i.dispatchEvent(new Event('change', { bubbles: true }))",),
    ),
    "after_a_scroll_by_a_script": ShiftedPage(
        _BOX + "<div style='height: 3000px'></div>", steps=("scrollTo(0, 30)", "shift()")
    ),
    "a_click_in_the_page": ShiftedPage(
        _BOX + _FRAME + _SHIFTS_BOTH, _TELL_BOTH, ("click 150 20",), frame=_BOX + _SHIFTS_BOTH
    ),
    "a_click_in_a_frame": ShiftedPage(
        _BOX + _FRAME + _SHIFTS_BOTH, _TELL_BOTH, ("click 350 20",), frame=_BOX + _SHIFTS_BOTH
    ),
    "a_key_in_a_frame": ShiftedPage(
        _BOX + _FRAME + _SHIFTS_BOTH,
        _TELL_BOTH,
        ("document.querySelector('iframe').contentWindow.focus()", "press a"),
        frame=_BOX + _SHIFTS_BOTH,
    ),
    "a_click_in_another_origin": ShiftedPage(
        _BOX + _OTHER_ORIGIN + _SHIFTS_BOTH, _TELL_BOTH, ("click 350 20",), frame=_BOX + _SHIFTS_BOTH
    ),
    "a_click_beside_another_origin": ShiftedPage(
        _BOX + _OTHER_ORIGIN + _SHIFTS_BOTH, _TELL_BOTH, ("click 150 20",), frame=_BOX + _SHIFTS_BOTH
    ),
    # Its box moves along with its right edge, and the page has given it another size, which is no input.
    "a_frame_of_another_size": ShiftedPage(
        _FRAME,
        _TELL_BOTH,
        ("document.querySelector('iframe').style.width = '240px'",),
        frame="<div id=b style='left: auto; right: 0'></div>",
    ),
    # By a step in the middle of the animation, which no script and no style sheet changes anything for.
    "a_frame_whose_size_is_animated": ShiftedPage(
        _FRAME,
        _TELL_BOTH,
        (
            "document.querySelector('iframe').animate({ width: ['200px', '240px'] }, "
            "{ duration: 200, easing: 'steps(2)', fill: 'forwards' }).finished.then(() => 0)",
        ),
        frame="<div id=b style='left: auto; right: 0'></div>",
    ),
    # What is around a frame of the same process hides what is in it from the look.
    "a_frame_at_opacity_0": ShiftedPage(
        f"<div style='opacity: 0'>{_FRAME}</div>",
        _TELL_BOTH,
        ("document.querySelector('iframe').contentWindow.eval('shift()')",),
    ),
    "another_origin_at_opacity_0": ShiftedPage(
        "<style>iframe { opacity: 0 }</style>" + _OTHER_ORIGIN,
        _TELL_BOTH,
        ("document.querySelector('iframe').contentWindow.postMessage('shift', '*')",),
        frame=_BOX + _SHIFTS_BOTH,
    ),
    # The first move of a box that the document came with is not told of, also in a document after the first one.
    "a_frame_in_columns": ShiftedPage(
        _IN_COLUMNS, _TELL_BOTH, ("document.querySelector('iframe').contentWindow.eval('shift()')",) * 2
    ),
    "another_document_in_columns": ShiftedPage(
        _IN_COLUMNS,
        _TELL_BOTH,
        (
            "new Promise((resolve) => { const frame = document.querySelector('iframe'); "
            "frame.onload = () => resolve(0); frame.contentWindow.location.reload(); })",
            "document.querySelector('iframe').contentWindow.eval('shift()')",
        ),
    ),
    "a_frame_that_moves": ShiftedPage(_FRAME, _TELL_BOTH, ("document.querySelector('iframe').style.top = '30px'",)),
    "asked_just_before": ShiftedPage(steps=("(observe(), shift())",), is_observed=False),
    "asked_just_after": ShiftedPage(steps=("(shift(), observe())",), is_observed=False),
    # Something else has changed since the last frame, as another task or the asking one has done.
    "asked_after_another_change": ShiftedPage(steps=(f"({_ADD}, observe(), shift())",), is_observed=False),
    "asked_after_another_tasks_change": ShiftedPage(
        steps=(_BETWEEN_FRAMES.replace("$CHANGE", _ADD),), is_observed=False
    ),
    # No frame has had the box in its first place.
    "asked_for_a_new_box": ShiftedPage("", steps=(f"({_ADD_BOX}, observe(), shift())",), is_observed=False),
    "asked_for_another_tasks_new_box": ShiftedPage(
        "", steps=(_BETWEEN_FRAMES.replace("$CHANGE", _ADD_BOX),), is_observed=False
    ),
    "asked_in_the_second_frame": ShiftedPage(
        _BOX + "<script>frames(2).then(() => { observe(); shift(); });</script>", is_observed=False
    ),
    "asked_before_the_first_frame": ShiftedPage(_BOX + "<script>observe(); shift();</script>", is_observed=False),
    "asked_late": ShiftedPage(steps=("shift()", "observe({ buffered: true })", "shift()"), is_observed=False),
}
