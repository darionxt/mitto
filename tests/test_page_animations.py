"""Tests of the Web Animations API in a Page: animate(), Animation, KeyframeEffect, document.timeline and getAnimations(),
with the promises and the events of an animation and the frames that move it on.

They run in the Page program that MITTO_PAGE_PROGRAM names, as tests/test_page_events.py does, but for those that need a
Page of a Session: they need a native library with the Page program beside it, as tests/test_page.py does. What they hold a Page to
is what Blink's own tests of the same classes hold Chrome to, and the web-platform-tests of Web Animations that Chrome
passes. A time that a test checks is one that the script itself set in the same task, while the timeline stands still, or
is compared with another that the Page gave. Only a time read once an animation is ready is held to within 5 seconds.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPT_THREW = 1
_TIMEOUT_SECONDS = 60

# What the scripts below share.
_PRELUDE = """
  const error = (f) => { try { f(); return null; } catch (e) { return `${e.name}: ${e.message}`; } };
  const nextFrame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  // A time, without what is left over from counting it from the timeline's. The difference of an animation's time and the
  // timeline's needs it too: Chrome keeps the one in seconds and the other in microseconds, so that the same time may
  // differ in its last digit as each gives it in milliseconds.
  const time = (value) => value === null ? null : Math.round(value * 1000) / 1000 + 0;
  const addDiv = (parent = document.body) => parent.appendChild(document.createElement('div'));
"""


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


def _run(program: Path, body: str) -> subprocess.CompletedProcess[str]:
    """Run the body of an async function, whose result the program prints as JSON."""
    return subprocess.run(
        [program, "-"],
        input=f"(async () => {{ {_PRELUDE} {body} }})().then((value) => JSON.stringify(value))",
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )


def _evaluate(program: Path, body: str) -> Any:
    """Return what the body of an async function returns, as JSON keeps it."""
    result = _run(program, body)
    assert (result.returncode, result.stderr) == (0, "")
    return json.loads(result.stdout)


# States and times

# What a script does with an animation of 30 seconds, and the play state, whether it is pending, the current time and how
# long ago it started, each time the script calls log(). The animation is ready and at its start when the script begins.
# The promise of a ready animation is settled in a task of its own, by when its time may have gone on a little, so
# logRoughly() rounds both times to 10 seconds.
_STATE_CASES: dict[str, tuple[str, list[Any]]] = {
    "running": ("log();", [["running", False, 0, 0]]),
    "seeks": (
        """
        a.currentTime = 10000; log();
        a.currentTime = -10000; log();
        a.currentTime = 50000; log();
        a.playbackRate = -2; log();
        a.currentTime = -10000; log();
        """,
        [
            ["running", False, 10000, 10000],
            ["running", False, -10000, -10000],
            ["finished", False, 50000, 50000],
            ["running", False, 50000, -25000],
            ["finished", False, -10000, 5000],
        ],
    ),
    "start times": (
        """
        const now = document.timeline.currentTime;
        a.startTime = now - 10000; log();
        a.startTime = now - 50000; log();
        a.playbackRate = -1; log();
        a.startTime = now - 100000; log();
        a.startTime = null; log();
        """,
        [
            ["running", False, 10000, 10000],
            ["finished", False, 50000, 50000],
            ["running", False, 50000, -50000],
            ["finished", False, -100000, 100000],
            ["paused", False, -100000, None],
        ],
    ),
    "pause and finish": (
        "a.pause(); log(); await a.ready; a.currentTime = 5000; log(); a.finish(); log();",
        [["paused", True, 0, 0], ["paused", False, 5000, None], ["finished", False, 30000, 30000]],
    ),
    "finish and pause": (
        "a.finish(); log(); a.pause(); log(); await a.ready; log();",
        [["finished", False, 30000, 30000], ["paused", True, 30000, 30000], ["paused", False, 30000, None]],
    ),
    "pause and play": (
        "a.pause(); await a.ready; a.currentTime = 10000; log(); a.play(); log(); await a.ready; logRoughly();",
        [["paused", False, 10000, None], ["running", True, 10000, None], ["running", False, 10000, 10000]],
    ),
    "a rate of zero": (
        """
        a.currentTime = 40000; a.playbackRate = 0; log();
        a.play(); log();
        a.currentTime = -10000; a.play(); log();
        """,
        [["running", False, 40000, 40000], ["running", True, 40000, None], ["running", True, -10000, None]],
    ),
    "a rate of zero while paused": (
        "a.pause(); a.playbackRate = 0; await a.ready; log(); a.play(); log();",
        [["paused", False, 0, None], ["running", True, 0, None]],
    ),
    "play goes back to the start": (
        """
        a.currentTime = 35000; a.play(); log();
        a.currentTime = 40000; a.play(); log();
        await a.ready; a.currentTime = -10000; log();
        a.play(); log();
        """,
        [
            ["running", True, 0, None],
            ["running", True, 0, None],
            ["running", False, -10000, -10000],
            ["running", True, 0, None],
        ],
    ),
    "play goes back to the end in reverse": (
        """
        a.playbackRate = -1; a.play(); log();
        a.currentTime = 40000; log(); a.play(); log();
        await a.ready; a.currentTime = -10000; a.play(); log();
        """,
        [
            ["running", True, 30000, None],
            ["running", True, 40000, None],
            ["running", True, 30000, None],
            ["running", True, 30000, None],
        ],
    ),
    "reverse": (
        """
        a.pause(); await a.ready; a.currentTime = 10000;
        a.reverse(); log(); out.push(a.playbackRate);
        await a.ready; logRoughly(); out.push(a.playbackRate);
        """,
        [["running", True, 10000, None], 1, ["running", False, 10000, -10000], -1],
    ),
    "reverse past an end": (
        """
        a.currentTime = 40000; a.reverse(); log(); await a.ready;
        a.currentTime = 35000; a.reverse(); log(); await a.ready;
        a.currentTime = -10000; a.reverse(); log();
        """,
        [["running", True, 30000, None], ["running", True, 0, None], ["running", True, 30000, None]],
    ),
    "finish": (
        "a.currentTime = 40000; a.finish(); log(); a.playbackRate = -1; a.finish(); log();",
        [["finished", False, 30000, 40000], ["finished", False, 0, 0]],
    ),
    "cancel": (
        "a.cancel(); log(); a.play(); log(); await a.ready; logRoughly();",
        [["idle", False, None, None], ["running", True, 0, None], ["running", False, 0, 0]],
    ),
    "cancel and reverse": (
        "a.cancel(); a.reverse(); log(); await a.ready; logRoughly();",
        [["running", True, 30000, None], ["running", False, 30000, -30000]],
    ),
    "cancel and finish": ("a.cancel(); a.finish(); log();", [["finished", False, 30000, 30000]]),
    "cancel and pause": (
        "a.cancel(); a.pause(); log(); await a.ready; log();",
        [["paused", True, 0, None], ["paused", False, 0, None]],
    ),
    "cancel, and a start time": (
        "a.cancel(); a.startTime = document.timeline.currentTime - 1000; log(); a.currentTime = 5; log();",
        [["running", False, 1000, 1000], ["running", False, 5, 5]],
    ),
    "a current time while idle": ("a.cancel(); a.currentTime = 1000; log();", [["paused", False, 1000, None]]),
    "no effect": ("a.effect = null; log();", [["finished", False, 0, 0]]),
    "another effect": (
        """
        a.currentTime = 40000;
        a.effect = new KeyframeEffect(null, null, 60000); log();
        a.effect = new KeyframeEffect(null, null, 10000); log();
        """,
        [["running", False, 40000, 40000], ["finished", False, 40000, 40000]],
    ),
    "no timeline": (
        "a.currentTime = 1000; a.timeline = null; log(); a.timeline = document.timeline; log();",
        [["running", False, None, 1000], ["running", False, 1000, 1000]],
    ),
}


@pytest.mark.parametrize(("script", "expected"), _STATE_CASES.values(), ids=_STATE_CASES)
def test_states_and_times_of_an_animation(program: Path, script: str, expected: list[Any]) -> None:
    body = f"""
      const a = addDiv().animate(null, 30000);
      const out = [];
      const push = (rounded) => out.push([
        a.playState, a.pending, rounded(a.currentTime),
        a.startTime === null ? null : rounded(document.timeline.currentTime - a.startTime),
      ]);
      const log = () => push(time);
      const logRoughly = () => push((value) => value === null ? null : Math.round(value / 10000) * 10000 + 0);
      // Each cancel() rejects it.
      a.finished.catch(() => {{}});
      await a.ready;
      a.startTime = document.timeline.currentTime;
      {script}
      return out;
    """

    assert _evaluate(program, body) == expected


def test_update_playback_rate_waits_for_a_running_animation_only(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const out = {};
        const a = addDiv().animate(null, 30000);
        await a.ready;
        a.updatePlaybackRate(2);
        out.running = [a.playbackRate, a.pending];
        await a.ready;
        out.ready = [a.playbackRate, a.pending];
        a.pause();
        a.updatePlaybackRate(3);
        out.pausing = [a.playbackRate, a.pending];
        await a.ready;
        out.paused = [a.playbackRate, a.pending];
        a.updatePlaybackRate(4);
        out.whilePaused = [a.playbackRate, a.pending];
        a.finish();
        a.updatePlaybackRate(-1);
        out.finished = [a.playbackRate, a.pending, a.playState];
        return out;
        """,
    )

    assert out == {
        "running": [1, True],
        "ready": [2, False],
        "pausing": [2, True],
        "paused": [3, False],
        "whilePaused": [4, False],
        "finished": [-1, False, "running"],
    }


def test_an_animation_stops_at_its_end_and_tells_its_promise_and_its_listeners(program: Path) -> None:
    # One millisecond has passed by the next frame but one, however slow the machine.
    out = _evaluate(
        program,
        """
        const a = addDiv().animate(null, 1);
        const event = await new Promise((resolve) => { a.onfinish = resolve; });
        const inEvent = document.timeline.currentTime;
        const finished = await a.finished;
        await nextFrame();
        return {
          same: finished === a,
          state: [a.playState, a.pending, a.currentTime],
          event: [event.type, event instanceof AnimationPlaybackEvent, event.isTrusted, event.bubbles, event.cancelable,
                  event.target === a, event.currentTime, time(event.timelineTime - inEvent)],
          listed: document.getAnimations().length,
        };
        """,
    )

    assert out == {
        "same": True,
        "state": ["finished", False, 1],
        "event": ["finish", True, True, False, False, True, 1, 0],
        "listed": 0,
    }


def test_order_of_what_finish_and_cancel_tell(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const log = [];
        const a = addDiv().animate(null, 1000);
        a.ready.then(() => log.push('ready'));
        a.finished.then(() => log.push('finished'));
        a.onfinish = (event) => log.push(`finish at ${event.currentTime}`);
        a.oncancel = (event) => log.push(`cancel at ${event.currentTime}, ${event.timelineTime === null}`);
        a.finish();
        log.push('called finish');
        await a.finished;
        log.push('awaited');
        await nextFrame();
        const before = a.finished;
        a.currentTime = 0;
        const replaced = a.finished !== before;
        a.finished.catch((e) => log.push(`${e.name}: ${e.message} ${e instanceof DOMException}`));
        a.cancel();
        const afterCancel = await a.ready === a;
        log.push('called cancel');
        await nextFrame();
        return {log, replaced, afterCancel};
        """,
    )

    assert out == {
        "log": [
            "called finish",
            "ready",
            "finished",
            "awaited",
            "finish at 1000",
            "AbortError: The user aborted a request. true",
            "called cancel",
            "cancel at null, false",
        ],
        "replaced": True,
        "afterCancel": True,
    }


def test_an_animation_that_leaves_its_end_in_the_same_task_has_not_finished(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const log = [];
        const a = addDiv().animate(null, 100000);
        a.onfinish = () => log.push('event');
        a.finished.then(() => log.push('promise'));
        await a.ready;
        a.currentTime = 100000;
        log.push(a.playState);
        a.currentTime = 0;
        await nextFrame();
        await nextFrame();
        return [...log, a.playState];
        """,
    )

    assert out == ["finished", "running"]


def test_events_of_animations_that_end_in_a_frame_come_in_the_order_of_the_animations(program: Path) -> None:
    # The standard sorts them by when each ended first, which Chrome does not. All of these end between two frames.
    out = _evaluate(
        program,
        """
        // The first frame may come at once, with a time from before the timeline's zero, and the second then at any time
        // after it. From there on, a frame is at least a sixtieth of a second after the last one.
        await nextFrame();
        await nextFrame();
        const log = [];
        const animations = [3, 1, 2, 1].map((duration, i) => {
          const a = addDiv().animate(null, duration);
          a.onfinish = () => log.push(i);
          return a;
        });
        await Promise.all(animations.map((a) => new Promise((resolve) => a.addEventListener('finish', resolve))));
        return log;
        """,
    )

    assert out == [0, 1, 2, 3]


def test_a_script_waits_for_an_animation_in_its_delay_and_its_end_delay(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const delayed = await addDiv().animate(null, {duration: 1, delay: 200}).finished;
        const lingering = await addDiv().animate(null, {duration: 1, endDelay: 200}).finished;
        return [delayed, lingering].map((a) => [a.playState, time(a.currentTime)]);
        """,
    )

    assert out == [["finished", 201], ["finished", 201]]


@pytest.mark.parametrize("stop", ["pause()", "cancel()", "timeline = new ScrollTimeline()"])
def test_a_script_does_not_wait_for_the_delay_of_an_animation_that_it_stopped(program: Path, stop: str) -> None:
    # The delay is longer than the program may take.
    result = _run(
        program,
        f"""
        const a = addDiv().animate(null, {{duration: 1, delay: 1e6}});
        await a.ready;
        a.finished.catch(() => {{}});
        a.{stop};
        await a.finished;
        """,
    )

    assert (result.returncode, result.stderr) == (_SCRIPT_THREW, "the promise did not settle\n")


# The timeline and its frames


def test_the_timeline_stands_still_in_a_task_before_the_first_frame(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const nextTask = () => new Promise((resolve) => setTimeout(resolve));
        const now = () => document.timeline.currentTime;
        const wait = () => { const until = performance.now() + 60; while (performance.now() < until); };
        await nextTask();
        const before = now();
        wait();
        const after = now();
        // Later tasks find it at what a frame would have given it.
        await nextTask();
        const later = now();
        wait();
        return [after === before, later > after, now() === later];
        """,
    )

    assert out == [True, True, True]


def test_the_timeline_has_the_time_of_the_frame(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const first = document.timeline.currentTime;
        const a = addDiv().animate(null, 100000);
        const started = [a.startTime, a.currentTime, a.pending];
        const same = document.timeline.currentTime === first;
        const frames = [];
        for (let i = 0; i < 3; i++) {
          frames.push(await new Promise((resolve) => {
            requestAnimationFrame((now) => {
              const at = document.timeline.currentTime;
              // The time stands still for as long as a task runs.
              const until = performance.now() + 5;
              while (performance.now() < until);
              resolve([now === at, document.timeline.currentTime === at, at]);
            });
          }));
        }
        const times = frames.map((frame) => frame[2]);
        return {
          started, same,
          // It is ready in the first frame.
          ready: time((await a.ready).startTime - times[0]),
          frames: frames.map((frame) => frame.slice(0, 2)),
          // The first frame may come at once, with the time of the last vsync, which may be before the timeline's zero.
          rising: first <= times[0] && times[0] <= times[1] && times[1] < times[2],
          own: document.timeline === document.timeline && document.timeline instanceof DocumentTimeline,
          duration: document.timeline.duration,
        };
        """,
    )

    assert out == {
        "started": [None, 0, True],
        "same": True,
        "ready": 0,
        "frames": [[True, True]] * 3,
        "rising": True,
        "own": True,
        "duration": None,
    }


def test_timelines_of_a_script(program: Path) -> None:
    out = _evaluate(
        program,
        """
        await nextFrame();
        const now = document.timeline.currentTime;
        const early = new DocumentTimeline({originTime: 100});
        const late = new DocumentTimeline({originTime: -100});
        const a = new Animation(new KeyframeEffect(null, null, 1000), late);
        a.startTime = 0;
        const without = new Animation(new KeyframeEffect(null, null, 1000), null);
        without.play();
        const detached = document.implementation.createHTMLDocument().timeline;
        return {
          times: [time(early.currentTime - now), time(late.currentTime - now)],
          same: new DocumentTimeline().currentTime === now,
          on: [a.timeline === late, time(a.currentTime - now)],
          without: [without.timeline, without.playState, without.pending, without.currentTime],
          default: new Animation().timeline === document.timeline,
          undefined: new Animation(null, undefined).timeline === document.timeline,
          detached: [detached instanceof DocumentTimeline, detached.currentTime],
          errors: [error(() => new AnimationTimeline()), error(() => DocumentTimeline())],
        };
        """,
    )

    assert out == {
        "times": [-100, 100],
        "same": True,
        "on": [True, 100],
        "without": [None, "running", True, 0],
        "default": True,
        "undefined": True,
        "detached": [True, None],
        "errors": [
            "TypeError: Failed to construct 'AnimationTimeline': Illegal constructor",
            "TypeError: Failed to construct 'DocumentTimeline': Please use the 'new' operator, this DOM object "
            "constructor cannot be called as a function.",
        ],
    }


def test_a_frame_updates_animations_before_its_callbacks_and_starts_pending_ones_after(program: Path) -> None:
    out = _evaluate(
        program,
        """
        await nextFrame();
        const log = [];
        const ends = addDiv().animate(null, 1);
        ends.finished.then(() => log.push('finished'));
        ends.onfinish = () => log.push('finish event');
        await ends.ready;
        await new Promise((resolve) => {
          requestAnimationFrame(function wait() {
            if (ends.playState !== 'finished') {
              requestAnimationFrame(wait);
              return;
            }
            log.push('callback');
            const starts = addDiv().animate(null, 1000);
            const now = document.timeline.currentTime;
            starts.ready.then(() => {
              log.push('ready', time(starts.startTime - now));
              resolve();
            });
            Promise.resolve().then(() => log.push('microtask of the callback'));
          });
        });
        return log;
        """,
    )

    assert out == ["finished", "finish event", "callback", "microtask of the callback", "ready", 0]


def test_an_animation_of_the_compositor_starts_at_the_uncoarsened_time_of_its_frame(program: Path) -> None:
    """So does each that starts along with it. Any other starts at the timeline's time, which is coarsened. Chrome 157 gave
    numbers such as 43.77299998304807 for the first."""
    out = _evaluate(
        program,
        """
        const box = addDiv();
        box.textContent = 'box';
        // While a callback waits for the next frame, the timeline moves with the frames alone. Otherwise it also goes
        // on by itself, and the callbacks of a frame that comes late get that later time, and not the frame's.
        let waiting = requestAnimationFrame(function wait() {
          waiting = requestAnimationFrame(wait);
        });
        await nextFrame();
        const start = (keyframes) => new Promise((resolve) => {
          requestAnimationFrame(async (now) => {
            const animations = keyframes.map((frames) => box.animate(frames, 100000));
            await Promise.all(animations.map(({ready}) => ready));
            const [first, ...others] = animations.map(({startTime}) => startTime);
            animations.forEach((animation) => animation.cancel());
            resolve({
              together: others.every((other) => other === first),
              near: Math.abs(first - now) < 0.11,
              coarse: Math.abs(first * 10 - Math.round(first * 10)) < 0.001,
            });
          });
        });
        const sum = async (...keyframes) => {
          const starts = [];
          for (let i = 0; i < 10; ++i) {
            starts.push(await start(keyframes));
          }
          return ['together', 'near', 'coarse'].map((name) => starts.every((start) => start[name]));
        };
        const fade = {opacity: [0, 1]};
        const grow = {width: ['1px', '2px']};
        const sums = {
          fade: await sum(fade),
          both: await sum(grow, fade),
          grow: await sum(grow, {height: ['1px', '2px']}),
        };
        cancelAnimationFrame(waiting);
        return sums;
        """,
    )

    assert out == {"fade": [True, True, False], "both": [True, True, False], "grow": [True, True, True]}


# Gives the sign of the start times that all animations get which `animate` makes in a new document, in whose first frame
# the page around it still has a time from before it, or what there was instead.
_START_IN_A_FRAME_FROM_BEFORE = """
  // The first document of an iframe is there at once, so that the task that makes it asks for its frame too. That frame
  // has the time of the last vsync, unless one comes meanwhile, however long the frame itself takes. A vsync may come
  // right after the document too, whose callbacks then have 0 as well, as their time is coarsened. The time that the
  // page around it has for the same frame tells the two apart.
  const startInNewDocument = (markup, animate) => new Promise((resolve) => {
    const madeAt = performance.now();
    const frameTime = new Promise(requestAnimationFrame);
    const frame = document.createElement('iframe');
    document.body.append(frame);
    const {contentDocument, contentWindow} = frame;
    contentDocument.body.innerHTML = markup;
    contentWindow.requestAnimationFrame(async (time) => {
      const started = animate(contentDocument);
      await Promise.all(started.map(({ready}) => ready));
      const starts = started.map(({startTime}) => startTime);
      frame.remove();
      resolve({isFromBefore: await frameTime < madeAt - 1, time, starts});
    });
  });
  const startInFrameFromBefore = async (markup, animate) => {
    for (let i = 0; i < 30; ++i) {
      // Three vsyncs, after which no more frames are on their way for the last document.
      await new Promise((resolve) => setTimeout(resolve, 125));
      const {isFromBefore, time, starts} = await startInNewDocument(markup, animate);
      if (isFromBefore) {
        return time === 0 && starts.every((start) => start === starts[0]) ? Math.sign(starts[0]) : [time, starts];
      }
    }
    return 'no such frame';
  };
"""


@pytest.mark.usefixtures("page_program")
def test_an_animation_of_the_compositor_starts_at_the_time_of_a_frame_from_before_the_navigation() -> None:
    """A document that comes between two vsyncs gets a first frame that has the time of the earlier one, for which its
    timeline and its callbacks have 0. An animation that Chrome's compositor runs starts at the frame's own time then,
    which is negative, and so does each that starts along with it."""
    machine = mitto.Machine.draw(seed=4, refresh_rate=24)
    script = (
        f"""
      (async () => {{
        {_START_IN_A_FRAME_FROM_BEFORE}
"""
        + """
        const startsInFrameFromBefore = (...animations) => startInFrameFromBefore(
          '<div>box</div><div>box</div>',
          (document) => animations.map(([keyframes, options, style, box], index) => {
            const target = document.querySelectorAll('div')[box ?? index];
            target.style = style ?? '';
            return target.animate(keyframes, {duration: 100000, ...options});
          }));
        const move = {transform: ['none', 'rotate(1deg)']};
        const grow = {width: ['1px', '2px']};
        return {
          transform: await startsInFrameFromBefore([move]),
          opacity: await startsInFrameFromBefore([{opacity: [0, 1], scale: [1, 2]}]),
          width: await startsInFrameFromBefore([grow]),
          'width with transform': await startsInFrameFromBefore([grow], [move]),
          'transform and width': await startsInFrameFromBefore([{...move, ...grow}]),
          'transform that adds': await startsInFrameFromBefore([move, {composite: 'add'}]),
          'transform with an end delay': await startsInFrameFromBefore([move, {endDelay: 1}]),
          'transform without a box': await startsInFrameFromBefore([move, {}, 'display: none']),
          'transform of an inline box': await startsInFrameFromBefore([move, {}, 'display: inline']),
          'transform of an empty box': await startsInFrameFromBefore([move, {}, 'height: 0; overflow: hidden']),
          'transform of an empty box with text': await startsInFrameFromBefore([move, {}, 'height: 0']),
          'two transforms of one box': await startsInFrameFromBefore([move], [move, {}, '', 0]),
          'transform and opacity of one box': await startsInFrameFromBefore([move], [{opacity: [0, 1]}, {}, '', 0]),
          'opacity of a hidden box': await startsInFrameFromBefore([{opacity: [0, 1]}, {}, 'visibility: hidden']),
        };
      })()
    """
    )
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        out = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    assert out == {
        "transform": -1,
        "opacity": -1,
        "width": 0,
        "width with transform": -1,
        "transform and width": 0,
        "transform that adds": 0,
        "transform with an end delay": 0,
        "transform without a box": 0,
        "transform of an inline box": 0,
        "transform of an empty box": 0,
        "transform of an empty box with text": -1,
        "two transforms of one box": 0,
        "transform and opacity of one box": -1,
        "opacity of a hidden box": 0,
    }


@pytest.mark.usefixtures("page_program")
def test_which_animations_of_svg_the_compositor_runs() -> None:
    """Those start at the time of a frame from before the navigation, as the test before this one has it. A shape is painted
    if it has an area or a stroke, whatever it is filled with, and is in nothing that is never drawn. Of the transform
    properties, Chrome's compositor takes `transform` alone for an element of SVG, and only without a zoom, a transform
    that its content has besides, as the frame draws it, or a stroke that keeps its width, that of a text included.
    """
    machine = mitto.Machine.draw(seed=4, scale=1, refresh_rate=24)
    script = (
        f"""
      (async () => {{
        {_START_IN_A_FRAME_FROM_BEFORE}
"""
        + """
        const start = (keyframes, content, attributes = '', change = () => {}) => startInFrameFromBefore(
          `<svg width="100" height="100" ${attributes}>${content}</svg>`,
          (document) => {
            const target = document.getElementById('t') ?? document.querySelector('svg');
            change(target);
            return [target.animate(keyframes, 100000)];
          });
        const laidOut = (change) => (target) => {
          target.getBoundingClientRect();
          change(target);
        };
        const fade = {opacity: [0, 1]};
        const move = {transform: ['none', 'rotate(1deg)']};
        const rect = '<rect width="10" height="10"/>';
        const target = '<rect id="t" width="10" height="10"/>';
        const strokeOfOneWidth = '<rect width="10" height="10" stroke="red" vector-effect="non-scaling-stroke"/>';
        const unfilled = '<rect id="t" width="10" height="10" fill="none"/>';
        const defined = '<rect id="d" width="10" height="10"/>';
        const div = '<div style="height: 10px"></div>';
        const htmlTarget = '<div id="t" style="height: 10px"></div>';
        const pixel = 'data:image/gif;base64,R0lGODlhAQABAAAAACH5BAEKAAEALAAAAAABAAEAAAICTAEAOw==';
        return {
          'opacity of a rect': await start(fade, target),
          'transform of a rect': await start(move, target),
          'translate of a rect': await start({translate: ['0px', '1px']}, target),
          'opacity of an unfilled rect': await start(fade, unfilled),
          'opacity of a rect without a width': await start(fade, '<rect id="t" height="10"/>'),
          'opacity of a line without a stroke': await start(fade, '<line id="t" x2="10"/>'),
          'opacity of a line': await start(fade, '<line id="t" x2="10" stroke="red"/>'),
          'opacity of a hidden rect': await start(fade, '<rect id="t" width="10" height="10" visibility="hidden"/>'),
          'opacity of a rect in defs': await start(fade, `<defs>${target}</defs>`),
          'opacity of a rect in a clipPath': await start(fade, `<clipPath>${target}</clipPath>`),
          'opacity of a rect in an empty viewBox': await start(fade, target, 'viewBox="0 0 0 10"'),
          'opacity of a g': await start(fade, `<g id="t">${rect}</g>`),
          'opacity of an empty g': await start(fade, '<g id="t"></g>'),
          'transform of a g': await start(move, `<g id="t">${rect}</g>`),
          'transform with a stroke of one width': await start(move, `<g id="t">${strokeOfOneWidth}</g>`),
          'opacity with a stroke of one width': await start(fade, `<g id="t">${strokeOfOneWidth}</g>`),
          'transform with a text': await start(move, '<g id="t"><text y="20">x</text></g>'),
          'transform with a stroke of one width of a text': await start(
            move, '<g id="t"><text y="20" vector-effect="non-scaling-stroke">x</text></g>'),
          'transform with a stroke of one width in a text': await start(
            move, '<g id="t"><text y="20">x<tspan vector-effect="non-scaling-stroke">x</tspan></text></g>'),
          'opacity of a use': await start(fade, `<defs>${defined}</defs><use id="t" href="#d"/>`),
          'transform of a use': await start(move, `<defs>${defined}</defs><use id="t" href="#d"/>`),
          'transform of a use with an x': await start(move, `<defs>${defined}</defs><use id="t" href="#d" x="1"/>`),
          'transform of a use whose x goes': await start(
            move, `<defs>${defined}</defs><use id="t" href="#d" x="1"/>`, '', laidOut((use) => use.removeAttribute('x'))),
          'transform of a use that gets an x': await start(
            move, `<defs>${defined}</defs><use id="t" href="#d"/>`, '', laidOut((use) => use.setAttribute('x', '1'))),
          'opacity of a use with an x': await start(fade, `<defs>${defined}</defs><use id="t" href="#d" x="1"/>`),
          'opacity of a use of nothing': await start(fade, '<use id="t" href="#d"/>'),
          'transform of a use of a symbol with a viewBox': await start(
            move, `<symbol id="d" viewBox="0 0 9 9">${rect}</symbol><use id="t" href="#d"/>`),
          'opacity of a use of a symbol with an empty viewBox': await start(
            fade, `<symbol id="d" viewBox="0 0 0 9">${rect}</symbol><use id="t" href="#d"/>`),
          'opacity of an image': await start(fade, `<image id="t" width="10" height="10" href="${pixel}"/>`),
          'opacity of an image without a URL': await start(fade, '<image id="t" width="10" height="10"/>'),
          'opacity of an image without a width': await start(
            fade, `<image id="t" width="0" height="10" href="${pixel}"/>`),
          'transform of a foreignObject': await start(
            move, `<foreignObject id="t" width="10" height="10">${div}</foreignObject>`),
          'opacity of HTML in a foreignObject': await start(
            fade, `<foreignObject width="10" height="10">${htmlTarget}</foreignObject>`),
          'opacity of HTML in an empty viewBox': await start(
            fade, `<foreignObject width="10" height="10">${htmlTarget}</foreignObject>`, 'viewBox="0 0 0 10"'),
          'transform of an inner svg': await start(move, `<svg id="t">${rect}</svg>`),
          'transform of an inner svg with an x': await start(move, `<svg id="t" x="1">${rect}</svg>`),
          'transform of an inner svg whose x goes': await start(
            move, `<svg id="t" x="1">${rect}</svg>`, '', laidOut((svg) => svg.removeAttribute('x'))),
          'transform of an inner svg that gets an x': await start(
            move, `<svg id="t">${rect}</svg>`, '', laidOut((svg) => svg.setAttribute('x', '1'))),
          'opacity of an inner svg with an x': await start(fade, `<svg id="t" x="1">${rect}</svg>`),
          'transform with a zoom': await start(move, target, 'style="zoom: 2"'),
          'opacity with a zoom': await start(fade, target, 'style="zoom: 2"'),
          'transform of the outer svg': await start(move, rect),
          'translate of the outer svg': await start({translate: ['0px', '1px']}, rect),
        };
      })()
    """
    )
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        out = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    assert out == {
        "opacity of a rect": -1,
        "transform of a rect": -1,
        "translate of a rect": 0,
        "opacity of an unfilled rect": -1,
        "opacity of a rect without a width": 0,
        "opacity of a line without a stroke": 0,
        "opacity of a line": -1,
        "opacity of a hidden rect": 0,
        "opacity of a rect in defs": 0,
        "opacity of a rect in a clipPath": 0,
        "opacity of a rect in an empty viewBox": 0,
        "opacity of a g": -1,
        "opacity of an empty g": 0,
        "transform of a g": -1,
        "transform with a stroke of one width": 0,
        "opacity with a stroke of one width": -1,
        "transform with a text": -1,
        "transform with a stroke of one width of a text": 0,
        "transform with a stroke of one width in a text": 0,
        "opacity of a use": -1,
        "transform of a use": -1,
        "transform of a use with an x": 0,
        "transform of a use whose x goes": -1,
        "transform of a use that gets an x": 0,
        "opacity of a use with an x": -1,
        "opacity of a use of nothing": 0,
        "transform of a use of a symbol with a viewBox": -1,
        "opacity of a use of a symbol with an empty viewBox": 0,
        "opacity of an image": -1,
        "opacity of an image without a URL": 0,
        "opacity of an image without a width": 0,
        "transform of a foreignObject": -1,
        "opacity of HTML in a foreignObject": -1,
        "opacity of HTML in an empty viewBox": 0,
        "transform of an inner svg": -1,
        "transform of an inner svg with an x": 0,
        "transform of an inner svg whose x goes": -1,
        "transform of an inner svg that gets an x": 0,
        "opacity of an inner svg with an x": -1,
        "transform with a zoom": 0,
        "opacity with a zoom": -1,
        "transform of the outer svg": -1,
        "translate of the outer svg": 0,
    }


@pytest.mark.usefixtures("page_program")
def test_the_compositor_transforms_nothing_of_svg_on_a_scaled_display() -> None:
    """The scale counts as a zoom, with which it runs no such animation."""
    machine = mitto.Machine.draw(seed=4, scale=1.25, refresh_rate=24)
    script = (
        f"""
      (async () => {{
        {_START_IN_A_FRAME_FROM_BEFORE}
"""
        + """
        const start = (selector, keyframes) => startInFrameFromBefore(
          '<div>box</div><svg width="100" height="100"><rect width="10" height="10"/></svg>',
          (document) => [document.querySelector(selector).animate(keyframes, 100000)]);
        const move = {transform: ['none', 'rotate(1deg)']};
        return [
          await start('div', move),
          await start('svg', move),
          await start('rect', move),
          await start('rect', {opacity: [0, 1]}),
        ];
      })()
    """
    )
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        out = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    assert out == [-1, 0, 0, -1]


@pytest.mark.usefixtures("page_program")
def test_a_reversed_animation_of_the_compositor_finishes_after_its_delay() -> None:
    """A frame can find it right at the end of its start delay, as the times of frames are rounded to 0.1 ms. As in Blink,
    it needs no other frame then, though it finishes only at 0. Chrome's compositor asks for one if it runs it."""
    machine = mitto.Machine.draw(seed=4, refresh_rate=100)
    script = """
      (async () => {
        const target = document.body.appendChild(document.createElement('div'));
        target.textContent = 'box';
        // Without the compositor's frame, about one in six is never told.
        for (let i = 0; i < 40; ++i) {
          const animation = target.animate({opacity: [0, 1]}, {duration: 1000, delay: 10});
          await animation.ready;
          animation.currentTime = 20;
          animation.reverse();
          const isTold = await new Promise((resolve) => {
            const timeout = setTimeout(() => resolve(false), 3000);
            animation.finished.then(() => { clearTimeout(timeout); resolve(true); });
          });
          if (!isTold) {
            return i;
          }
          animation.cancel();
        }
        return 'all';
      })()
    """
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == "all"


@pytest.mark.usefixtures("page_program")
def test_an_animation_in_a_new_frame_is_replaced_by_the_time_it_has_finished() -> None:
    """The compositor runs no animation of an empty box, and none beside another of the same property. Such an animation
    starts at the time of the timeline, which is 0 in a first frame that has the time of an earlier vsync. The next frame
    finishes it, and the update that does so replaces it before its promise settles."""
    machine = mitto.Machine.draw(seed=4, refresh_rate=24)
    script = """
      (async () => {
        const states = [];
        for (let i = 0; i < 6; ++i) {
          // Three vsyncs, after which no more frames are on their way.
          await new Promise((resolve) => setTimeout(resolve, 125));
          const outer = document.createElement('iframe');
          document.body.append(outer);
          const inner = outer.contentDocument.createElement('iframe');
          outer.contentDocument.body.append(inner);
          const box = inner.contentDocument.createElement('div');
          box.textContent = i % 2 ? 'box' : '';
          inner.contentDocument.body.append(box);
          const [lower, upper] = [1, 2].map(() => box.animate({opacity: 1}, {duration: 1, fill: 'forwards'}));
          await lower.finished;
          states.push(`${lower.replaceState} ${upper.replaceState}`);
          outer.remove();
        }
        return states;
      })()
    """
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        out = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    assert out == ["removed active"] * 6


@pytest.mark.usefixtures("page_program")
def test_a_box_follows_an_anchor_that_the_compositor_moves() -> None:
    """The compositor runs the animation of a transform without frames of the page. But each step has one while a box goes
    by an anchor that such an animation moves, as the box needs another layout for it."""
    script = """
      (async () => {
        document.head.appendChild(document.createElement('style')).textContent =
            '@keyframes go { from { transform: translateX(0) } to { transform: translateX(200px) } }';
        const timing = {duration: 2000};
        const starts = {
          'its transform': ({anchor}) => anchor.animate({transform: ['translateX(0)', 'translateX(200px)']}, timing),
          'a keyframe that changes nothing at first': ({anchor}) =>
              anchor.animate({transform: ['translateX(0)', 'translateX(0)', 'translateX(200px)']}, timing),
          'translate of what is around it': ({around}) => around.animate({translate: ['0px', '200px']}, timing),
          'a CSS animation': ({anchor}) => {
            anchor.style.animation = 'go 2s linear';
            return anchor.getAnimations()[0];
          },
          'a box that comes later': ({anchor, box}) => {
            box.style.display = 'none';
            setTimeout(() => { box.style.display = 'block'; }, 200);
            return anchor.animate({transform: ['translateX(0)', 'translateX(200px)']}, timing);
          },
          'after a pause': ({anchor}) => {
            const animation = anchor.animate({transform: ['translateX(0)', 'translateX(200px)']}, timing);
            animation.pause();
            setTimeout(() => animation.play(), 200);
            return animation;
          },
          'back from its end': ({anchor}) => {
            const animation = anchor.animate(
                {transform: ['translateX(0)', 'translateX(200px)']}, {...timing, fill: 'forwards'});
            animation.finish();
            const finished = new Promise((resolve) => {
              setTimeout(() => {
                animation.reverse();
                animation.finished.then(resolve);
              }, 200);
            });
            return {finished};
          },
        };
        const seen = {};
        for (const [name, start] of Object.entries(starts)) {
          const block = document.body.appendChild(document.createElement('div'));
          block.style = 'position: relative; width: 400px; height: 100px';
          block.innerHTML = `
            <div><div style="anchor-name: --a; width: 200px; height: 50px"></div></div>
            <p style="position: absolute; margin: 0; height: 50px; position-anchor: --a; left: anchor(right); right: 0"></p>`;
          const [around, box] = block.children;
          const animation = start({around, anchor: around.firstChild, box});
          // The width goes from 200 to 0, or back. The box that comes later has a layout of its own at about 180.
          seen[name] = await new Promise((resolve) => {
            new ResizeObserver(([{contentRect: {width}}]) => {
              if (width > 20 && width < 120) {
                resolve(true);
              }
            }).observe(box);
            animation.finished.then(() => resolve(false));
          });
          block.remove();
        }
        return seen;
      })()
    """
    with mitto.Session() as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        out = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    assert out == {
        "its transform": True,
        "a keyframe that changes nothing at first": True,
        "translate of what is around it": True,
        "a CSS animation": True,
        "a box that comes later": True,
        "after a pause": True,
        "back from its end": True,
    }


# Effects


def test_specified_and_computed_timing(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const a = addDiv().animate(null, {
          delay: 100, endDelay: 50, duration: 1000, iterations: 2.5, iterationStart: 0.5, direction: 'alternate',
          easing: 'steps(4, end)', fill: 'both', id: 'one',
        });
        a.currentTime = 1475;
        const plain = new KeyframeEffect(null, null);
        const byNumber = new KeyframeEffect(null, null, 2.5);
        const early = addDiv().animate(null, {duration: 1000, delay: 10});
        early.currentTime = 5;
        return {
          id: a.id,
          timing: a.effect.getTiming(),
          order: Object.keys(a.effect.getComputedTiming()),
          computed: a.effect.getComputedTiming(),
          plain: plain.getTiming(),
          plainComputed: plain.getComputedTiming(),
          byNumber: byNumber.getTiming().duration,
          early: [early.effect.getComputedTiming().progress, early.effect.getComputedTiming().currentIteration],
        };
        """,
    )

    specified = {
        "delay": 100,
        "direction": "alternate",
        "duration": 1000,
        "easing": "steps(4)",
        "endDelay": 50,
        "fill": "both",
        "iterationStart": 0.5,
        "iterations": 2.5,
    }
    computed_only = {
        "activeDuration": 2500,
        "currentIteration": 1,
        "endTime": 2650,
        "localTime": 1475,
        # 1.875 iterations from the start of the first, in the second, which goes backwards.
        "progress": 0,
    }
    assert out["id"] == "one"
    assert out["timing"] == specified
    assert out["order"] == [*specified, *computed_only]
    assert out["computed"] == specified | computed_only
    plain = {
        "delay": 0,
        "direction": "normal",
        "duration": "auto",
        "easing": "linear",
        "endDelay": 0,
        "fill": "auto",
        "iterationStart": 0,
        "iterations": 1,
    }
    assert out["plain"] == plain
    assert out["plainComputed"] == plain | {
        "duration": 0,
        "fill": "none",
        "activeDuration": 0,
        "currentIteration": None,
        "endTime": 0,
        "localTime": None,
        "progress": None,
    }
    assert out["byNumber"] == 2.5
    assert out["early"] == [None, None]


def test_update_timing(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const a = addDiv().animate(null, 1000);
        a.currentTime = 1500;
        const states = [a.playState];
        a.effect.updateTiming({duration: 2000});
        states.push(a.playState);
        a.effect.updateTiming({iterations: 0.5, fill: 'forwards'});
        states.push(a.playState);
        a.effect.updateTiming();
        const wrong = {
          duration: [-1, NaN, -Infinity, 'x', '1000'], iterations: [-1, NaN, 'x'], iterationStart: [-1, NaN, Infinity],
          delay: [NaN, Infinity, '1s'], endDelay: [-Infinity], easing: ['', 'x', 'ease, linear', 'initial', 'var(--x)'],
          fill: ['x'], direction: ['x'],
        };
        const errors = {};
        for (const [name, values] of Object.entries(wrong)) {
          errors[name] = values.map((value) => error(() => a.effect.updateTiming({[name]: value})));
        }
        const right = {
          duration: [0, Infinity, 'auto'], iterations: [0, Infinity], iterationStart: [2.5], delay: [-5, '1000'],
          endDelay: [-2500], fill: ['none', 'backwards'], direction: ['reverse', 'alternate-reverse'],
          easing: ['ease-in-out', 'cubic-bezier(1, 1, 0.3, 0.3)', 'step-start', 'steps(3, jump-both)',
                   'linear(0, 0.5 25%, 1)', ' EASE '],
        };
        const got = {};
        for (const [name, values] of Object.entries(right)) {
          got[name] = values.map((value) => {
            a.effect.updateTiming({[name]: value});
            return String(a.effect.getTiming()[name]);
          });
        }
        return {states, errors, got};
        """,
    )

    prefix = "TypeError: Failed to execute 'updateTiming' on 'AnimationEffect': "
    assert out["states"] == ["finished", "running", "finished"]
    # Those that Blink's own code throws. The others are the bindings', whose words tests/test_page_bindings.py holds.
    assert out["errors"]["duration"] == [prefix + "duration must be non-negative or auto"] * 5
    assert out["errors"]["iterations"][0] == prefix + "iterationCount must be non-negative"
    assert out["errors"]["iterationStart"][0] == prefix + "iterationStart must be non-negative"
    assert out["errors"]["easing"] == [
        prefix + "Easing may not be the empty string",
        prefix + "'x' is not a valid value for easing",
        prefix + "Easing may not be set to a list of values",
        prefix + "'initial' is not a valid value for easing",
        prefix + "'var(--x)' is not a valid value for easing",
    ]
    for name, errors in out["errors"].items():
        assert all(error is not None and error.startswith("TypeError: ") for error in errors), name
    assert out["got"] == {
        "duration": ["0", "Infinity", "auto"],
        "iterations": ["0", "Infinity"],
        "iterationStart": ["2.5"],
        "delay": ["-5", "1000"],
        "endDelay": ["-2500"],
        "fill": ["none", "backwards"],
        "direction": ["reverse", "alternate-reverse"],
        "easing": [
            "ease-in-out",
            "cubic-bezier(1, 1, 0.3, 0.3)",
            "steps(1, start)",
            "steps(3, jump-both)",
            "linear(0 0%, 0.5 25%, 1 100%)",
            "ease",
        ],
    }


def test_computed_timing_that_stays(program: Path) -> None:
    """As in Blink, neither the loss of the animation nor another rate alone has the timing worked out anew."""
    got = _evaluate(
        program,
        """
        const animate = () => {
          const animation = addDiv().animate({ opacity: [0, 1] }, 1000);
          animation.pause();
          return animation;
        };
        const read = (effect) => {
          const { localTime, progress, currentIteration } = effect.getComputedTiming();
          return [localTime, progress, currentIteration];
        };
        const lost = animate();
        const { effect } = lost;
        lost.currentTime = 500;
        const before = read(effect);
        lost.effect = null;
        const backwards = animate();
        backwards.currentTime = 0;
        const rates = [read(backwards.effect)];
        backwards.playbackRate = -1;
        rates.push(read(backwards.effect));
        await nextFrame();
        rates.push(read(backwards.effect));
        // Any other change of the timing has the rate count.
        backwards.effect.updateTiming({ endDelay: 1 });
        rates.push(read(backwards.effect));
        return { before, after: read(effect), rates };
        """,
    )
    assert got == {
        "before": [500, 0.5, 0],
        "after": [500, 0.5, 0],
        "rates": [[0, 0, 0], [0, 0, 0], [0, 0, 0], [0, None, None]],
    }


# A keyframe as getKeyframes() gives it, but for its properties and its computed offset.
def _keyframe(computed_offset: float, **members: Any) -> dict[str, Any]:
    return {"offset": None, "easing": "linear", "composite": "auto", "computedOffset": computed_offset} | members


# Keyframes as a script gives them, and what getKeyframes() then gives.
_KEYFRAME_CASES: dict[str, tuple[str, list[dict[str, Any]]]] = {
    "null": ("null", []),
    "an empty list": ("[]", []),
    "a list": (
        "[{opacity: 0, left: '10px'}, {opacity: 0.5}, {left: '20px', easing: 'ease-in', composite: 'add'}]",
        [
            _keyframe(0, opacity="0", left="10px"),
            _keyframe(0.5, opacity="0.5"),
            _keyframe(1, left="20px", easing="ease-in", composite="add"),
        ],
    ),
    "offsets": (
        "[{offset: 0.2, left: '1px'}, {left: '2px'}, {left: '3px'}, {offset: '80%', left: '4px'}, {left: '5px'}]",
        [
            _keyframe(0.2, offset=0.2, left="1px"),
            _keyframe(0.4, left="2px"),
            _keyframe(0.6, left="3px"),
            _keyframe(0.8, offset=0.8, left="4px"),
            _keyframe(1, left="5px"),
        ],
    ),
    "an iterable": (
        "{[Symbol.iterator]: function* () { yield {left: '1px'}; yield null; yield undefined; }}",
        [_keyframe(0, left="1px"), _keyframe(0.5), _keyframe(1)],
    ),
    "lists by property": (
        "{opacity: [0, 0.5, 1], left: ['1px', '2px'], easing: ['ease', 'linear'], composite: ['add', 'auto']}",
        [
            _keyframe(0, opacity="0", left="1px", easing="ease", composite="add"),
            _keyframe(0.5, opacity="0.5"),
            _keyframe(1, opacity="1", left="2px", easing="ease", composite="add"),
        ],
    ),
    "one value by property": ("{left: '1px'}", [_keyframe(1, left="1px")]),
    "offsets by property": (
        "{left: ['1px', '2px', '3px'], offset: [0.1, null]}",
        [_keyframe(0.1, offset=0.1, left="1px"), _keyframe(0.55, left="2px"), _keyframe(1, left="3px")],
    ),
    "names of properties": (
        "[{cssFloat: 'left', float: 'right', cssOffset: 'none', backgroundColor: 'RED', 'margin-top': '1px',"
        " '--x': ' 1 ', nothing: '1px', animationName: 'x', transitionDuration: '1s', left: 'wrong'}]",
        [_keyframe(1, cssFloat="left", cssOffset="normal", backgroundColor="red", **{"--x": "1"})],
    ),
    "shorthands": (
        "[{margin: '1px 2px'}, {margin: 'var(--m)'}]",
        [_keyframe(0, margin="1px 2px"), _keyframe(1, margin="var(--m)")],
    ),
}


@pytest.mark.parametrize(("keyframes", "expected"), _KEYFRAME_CASES.values(), ids=_KEYFRAME_CASES)
def test_keyframes_that_a_script_reads_back(program: Path, keyframes: str, expected: list[dict[str, Any]]) -> None:
    out = _evaluate(
        program,
        f"""
        const constructed = new KeyframeEffect(null, {keyframes}).getKeyframes();
        const effect = addDiv().animate(null, 1000).effect;
        effect.setKeyframes({keyframes});
        return [constructed, effect.getKeyframes(), new KeyframeEffect(effect).getKeyframes()];
        """,
    )

    for keyframe in (keyframe for given in out for keyframe in given):
        keyframe["computedOffset"] = pytest.approx(keyframe["computedOffset"])
    assert out == [expected] * 3


def test_keyframes_that_throw(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const thrown = new Error('mine');
        const wrong = {
          unsorted: [{offset: 1}, {offset: 0}],
          unsortedWithNone: [{offset: 1}, {}, {offset: 0}],
          outOfRange: [{offset: 0}, {offset: 1.5}],
          negative: {left: ['1px', '2px'], offset: [-0.5]},
          number: [{left: '1px'}, 5],
          word: [{offset: 'x'}],
          easing: [{easing: 'x'}],
          unusedEasing: {left: '1px', easing: ['ease', 'x']},
          composite: [{composite: 'x'}],
        };
        const errors = {};
        for (const [name, keyframes] of Object.entries(wrong)) {
          errors[name] = error(() => new KeyframeEffect(null, keyframes));
        }
        const rethrown = (keyframes) => { try { new KeyframeEffect(null, keyframes); } catch (e) { return e === thrown; } };
        const getter = {get left() { throw thrown; }};
        const kept = new KeyframeEffect(null, {left: '1px'});
        try { kept.setKeyframes(wrong.unsorted); } catch {}
        return {
          errors,
          rethrown: [rethrown([getter]), rethrown(getter),
                     rethrown({[Symbol.iterator]() { throw thrown; }}),
                     rethrown([{left: {toString() { throw thrown; }}}])],
          kept: kept.getKeyframes().length,
        };
        """,
    )

    prefix = "TypeError: Failed to construct 'KeyframeEffect': "
    errors = out["errors"]
    unsorted = prefix + "Offsets must be monotonically non-decreasing."
    out_of_range = prefix + "Offsets must be null or in the range [0,1]."
    assert (errors["unsorted"], errors["unsortedWithNone"]) == (unsorted, unsorted)
    assert (errors["outOfRange"], errors["negative"]) == (out_of_range, unsorted)
    assert errors["number"] == prefix + "Keyframes must be objects, or null or undefined"
    assert errors["word"] == prefix + "timeline offset must be of the form [timeline-range-name] <percentage>"
    assert errors["easing"] == errors["unusedEasing"] == prefix + "'x' is not a valid value for easing"
    assert errors["composite"].startswith("TypeError: ")
    assert out["rethrown"] == [True] * 4
    assert out["kept"] == 1


@pytest.mark.usefixtures("page_program")
def test_keyframe_values_that_do_not_parse_give_console_warnings() -> None:
    with mitto.Session() as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        kept = page.evaluate("""
            (() => {
              const effects = [
                new KeyframeEffect(null, [{marginLeft: 'wrong', left: '1px'}, {left: ''}]),
                new KeyframeEffect(null, {opacity: ['0', 'x', '1'], unknown: 'y'}),
              ];
              return effects.map((effect) => effect.getKeyframes().map((k) => [k.marginLeft, k.left, k.opacity]
                  .filter((value) => value !== undefined)));
            })()
        """)
        console = [(message.level, message.text) for message in page.console_messages]

    assert kept == [[["1px"], []], [["0"], [], ["1"]]]
    assert console == [
        ("warning", "Invalid keyframe value for property marginLeft: wrong"),
        ("warning", "Invalid keyframe value for property opacity: x"),
    ]


def test_script_that_keyframes_run_goes_in_the_standards_order(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const log = [];
        const observed = (name, members) => new Proxy(members, {
          get(object, key) { if (typeof key === 'string') log.push(`${name}.${key}`); return object[key]; },
        });
        new KeyframeEffect(null, [observed('a', {width: '1px', left: '1px', nothing: 1}), observed('b', {top: '1px'})]);
        return log;
        """,
    )

    first = ["a.composite", "a.easing", "a.offset", "a.left", "a.width"]
    assert out == [*first, "b.composite", "b.easing", "b.offset", "b.top"]


def test_effects_and_their_targets(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const div = addDiv();
        const effect = new KeyframeEffect(div, {left: '1px'}, {pseudoElement: '::before', composite: 'add', duration: 5});
        const copy = new KeyframeEffect(effect);
        const before = [effect.target === div, effect.pseudoElement, effect.composite, 'iterationComposite' in effect];
        effect.target = null;
        effect.pseudoElement = null;
        effect.composite = 'accumulate';
        effect.composite = 'wrong';
        const first = new Animation(copy);
        const second = new Animation(copy);
        const old = div.animate(null, {pseudoElement: ':before'}).effect.pseudoElement;
        return {
          before,
          after: [effect.target, effect.pseudoElement, effect.composite],
          copy: [copy.target === div, copy.pseudoElement, copy.composite, copy.getTiming().duration],
          moved: [first.effect, second.effect === copy],
          old,
          errors: [
            error(() => new KeyframeEffect(div, null, {pseudoElement: 'before'})),
            error(() => { effect.pseudoElement = '::nothing'; }),
            error(() => new AnimationEffect()),
          ],
          kept: effect.pseudoElement,
        };
        """,
    )

    assert out == {
        # iterationComposite is one of Blink's experimental features.
        "before": [True, "::before", "add", False],
        "after": [None, None, "accumulate"],
        "copy": [True, "::before", "add", 5],
        "moved": [None, True],
        "old": "::before",
        "errors": [
            "SyntaxError: Failed to construct 'KeyframeEffect': before is a syntactically invalid pseudo-element",
            "SyntaxError: Failed to set the 'pseudoElement' property on 'KeyframeEffect': ::nothing is a syntactically "
            "invalid pseudo-element",
            "TypeError: Failed to construct 'AnimationEffect': Illegal constructor",
        ],
        "kept": None,
    }


def test_scroll_timelines_are_never_active(program: Path) -> None:
    # A Known Gap: a page can make one, with nothing behind it, and an animation of it waits to start, as Chrome's does
    # while the timeline's source does not scroll.
    out = _evaluate(
        program,
        """
        const read = (timeline) => [String(timeline), timeline instanceof AnimationTimeline, timeline.currentTime,
                                    timeline.duration];
        const timeline = new ScrollTimeline({source: document.documentElement});
        const a = addDiv().animate(null, {duration: 1000, timeline});
        let isReady = false;
        a.ready.then(() => { isReady = true; });
        await nextFrame();
        await nextFrame();
        const waiting = [a.timeline === timeline, a.pending, a.startTime, isReady];
        a.timeline = document.timeline;
        await a.ready;
        // Nor does one start that is at its end at once.
        const empty = addDiv().animate(null, {timeline});
        const moved = addDiv().animate(null, 1000);
        moved.currentTime = 1000;
        const settled = [];
        for (const [name, animation] of Object.entries({empty, moved})) {
          for (const promise of ['ready', 'finished']) {
            animation[promise].then(() => settled.push(`${name}.${promise}`));
          }
        }
        moved.timeline = timeline;
        await nextFrame();
        await nextFrame();
        const stopped = [empty.pending, empty.currentTime, moved.pending, [...settled]];
        moved.timeline = document.timeline;
        // Backwards from an end that never comes, it cannot play on the document's timeline.
        const effect = new KeyframeEffect(addDiv(), null, {duration: 1000, iterations: Infinity});
        const endless = new Animation(effect, timeline);
        endless.playbackRate = -1;
        endless.play();
        endless.timeline = document.timeline;
        await endless.ready;
        return {
          made: [timeline, new ViewTimeline({subject: document.body})].map(read),
          waiting,
          started: [a.pending, a.startTime !== null],
          stopped,
          kept: moved.currentTime,
          endless: [endless.pending, endless.playState],
        };
        """,
    )

    assert out == {
        "made": [["[object ScrollTimeline]", True, None, None], ["[object ViewTimeline]", True, None, None]],
        "waiting": [True, True, None, False],
        "started": [False, True],
        "stopped": [True, None, True, []],
        "kept": 1000,
        "endless": [False, "idle"],
    }


def test_errors_of_an_animation(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const a = addDiv().animate(null, {duration: 1000, iterations: Infinity});
        a.finished.catch(() => {});
        const out = {
          finish: error(() => a.finish()),
          reverse: error(() => a.reverse()),
          rateAfterReverse: a.playbackRate,
          unresolved: error(() => { a.currentTime = null; }),
          length: error(() => { a.currentTime = CSS.px(5); }),
          startLength: error(() => { a.startTime = CSS.percent(5); }),
          rate: error(() => { a.playbackRate = Infinity; }),
        };
        a.currentTime = CSS.s(2);
        out.seconds = a.currentTime;
        a.playbackRate = 0;
        out.finishAtZero = error(() => a.finish());
        a.cancel();
        a.currentTime = null;
        const without = new Animation(new KeyframeEffect(null, null, 1000), null);
        out.reverseWithout = error(() => without.reverse());
        out.animateWithout = error(() => document.body.animate());
        out.animateNumber = error(() => document.body.animate(5)).split(':')[0];
        out.constructor = error(() => new Animation(5)).split(':')[0];
        return out;
        """,
    )

    invalid = "CSSNumericValue must be either a number or a time value for time based animations."
    assert out == {
        "finish": "InvalidStateError: Failed to execute 'finish' on 'Animation': Cannot finish Animation with an infinite "
        "target effect end.",
        "reverse": "InvalidStateError: Failed to execute 'reverse' on 'Animation': Cannot play reversed Animation with "
        "infinite target effect end.",
        "rateAfterReverse": 1,
        "unresolved": "TypeError: Failed to set the 'currentTime' property on 'Animation': currentTime may not be changed "
        "from resolved to unresolved",
        "length": f"TypeError: Failed to set the 'currentTime' property on 'Animation': Invalid currentTime. {invalid}",
        "startLength": f"TypeError: Failed to set the 'startTime' property on 'Animation': Invalid startTime. {invalid}",
        "rate": "TypeError: Failed to set the 'playbackRate' property on 'Animation': The provided double value is "
        "non-finite.",
        "seconds": 2000,
        "finishAtZero": "InvalidStateError: Failed to execute 'finish' on 'Animation': Cannot finish Animation with a "
        "playbackRate of 0.",
        "reverseWithout": "InvalidStateError: Failed to execute 'reverse' on 'Animation': Cannot reverse an animation "
        "with no active timeline",
        "animateWithout": "TypeError: Failed to execute 'animate' on 'Element': 1 argument required, but only 0 present.",
        "animateNumber": "TypeError",
        "constructor": "TypeError",
    }


# getAnimations() and replaced animations


def test_animations_that_get_animations_lists(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const outer = addDiv();
        const inner = addDiv(outer);
        const root = addDiv().attachShadow({mode: 'open'});
        const shadow = addDiv(root);
        const names = (list) => list.map((a) => a.id);
        const played = [];
        const play = (element, id, options) => {
          played.push(element.animate(null, {duration: 100000, id, ...options}));
          return played.at(-1);
        };
        const second = play(inner, 'inner');
        const first = play(outer, 'outer');
        play(outer, 'before', {pseudoElement: '::before'});
        play(shadow, 'shadow');
        play(document.createElement('div'), 'detached');
        play(outer, 'delayed', {delay: 100000});
        play(outer, 'filling', {fill: 'forwards'}).finish();
        play(outer, 'done').finish();
        play(outer, 'cancelled').cancel();
        play(outer, 'paused').pause();
        // This ::before is there, and the one above is not.
        document.head.appendChild(document.createElement('style')).textContent = '.x::before { content: "x" }';
        inner.className = 'x';
        play(inner, 'generated', {pseudoElement: '::before'});
        const noTarget = new Animation(new KeyframeEffect(null, null, 100000));
        noTarget.play();
        const before = {
          document: names(document.getAnimations()),
          root: names(root.getAnimations()),
          outer: names(outer.getAnimations()),
          subtree: names(outer.getAnimations({subtree: true})),
          inner: names(inner.getAnimations()),
        };
        second.cancel();
        second.play();
        first.effect.target = inner;
        return {
          before,
          afterPlay: names(document.getAnimations()).slice(0, 2),
          moved: names(inner.getAnimations()),
          same: document.getAnimations()[1] === first,
        };
        """,
    )

    assert out == {
        "before": {
            "document": ["inner", "outer", "before", "delayed", "filling", "paused", "generated"],
            "root": ["shadow"],
            "outer": ["outer", "delayed", "filling", "paused"],
            "subtree": ["inner", "outer", "delayed", "filling", "paused", "generated"],
            "inner": ["inner"],
        },
        "afterPlay": ["inner", "outer"],
        "moved": ["inner", "outer"],
        "same": True,
    }


def test_a_filling_animation_that_another_covers_is_removed(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const div = addDiv();
        const log = [];
        const play = (id, keyframes) => {
          const a = div.animate(keyframes, {duration: 1, fill: 'forwards', id});
          a.onremove = (event) => log.push([id, event.type, event.currentTime]);
          return a;
        };
        const covered = play('covered', {left: '1px'});
        const persisted = play('persisted', {left: '1px'});
        persisted.persist();
        const other = play('other', {top: '1px'});
        const last = play('last', {left: '1px'});
        const all = [covered, persisted, other, last];
        await Promise.all(all.map((a) => a.finished));
        while (covered.replaceState === 'active') await nextFrame();
        await nextFrame();
        const states = all.map((a) => a.replaceState);
        const listed = div.getAnimations().map((a) => a.id);
        covered.persist();
        return {states, listed, log, after: covered.replaceState, back: div.getAnimations().length};
        """,
    )

    assert out == {
        "states": ["removed", "persisted", "active", "active"],
        "listed": ["persisted", "other", "last"],
        "log": [["covered", "remove", 1]],
        "after": "persisted",
        "back": 4,
    }


def test_an_animation_of_a_generated_pseudo_element_that_another_covers_is_removed(program: Path) -> None:
    # Nothing but the effects brings the element's style up to date, which is when it gets the pseudo-element.
    out = _evaluate(
        program,
        """
        document.head.appendChild(document.createElement('style')).textContent = 'div::before {content: "a"}';
        const div = addDiv();
        const options = {pseudoElement: '::before', duration: 1, fill: 'forwards'};
        const covered = div.animate({opacity: 1}, options);
        const above = div.animate({opacity: 0}, options);
        await Promise.all([covered.finished, above.finished]);
        for (let i = 0; i < 3 && covered.replaceState === 'active'; i++) await nextFrame();
        return [covered.replaceState, above.replaceState];
        """,
    )

    assert out == ["removed", "active"]


def test_an_effect_does_not_take_a_pseudo_element_that_comes_later(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const div = addDiv();
        const options = {pseudoElement: '::before', duration: 1, fill: 'forwards'};
        const early = div.animate({opacity: 1}, options);
        document.head.appendChild(document.createElement('style')).textContent = 'div::before {content: "a"}';
        const covered = div.animate({opacity: 1}, options);
        const above = div.animate({opacity: 0}, options);
        await Promise.all([early.finished, covered.finished, above.finished]);
        for (let i = 0; i < 3 && covered.replaceState === 'active'; i++) await nextFrame();
        const listed = () => div.getAnimations({subtree: true}).map((a) => [early, covered, above].indexOf(a));
        const before = listed();
        // Naming the pseudo-element again finds it.
        early.effect.pseudoElement = '::before';
        return [[early, covered, above].map((a) => a.replaceState), before, listed()];
        """,
    )

    assert out == [["active", "removed", "active"], [2], [0, 2]]


def test_an_animation_of_a_pseudo_element_that_went_is_the_documents_only(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const style = document.head.appendChild(document.createElement('style'));
        style.textContent = 'div::before {content: "a"}';
        const div = addDiv();
        div.animate(null, {pseudoElement: '::before', duration: 1e6});
        const count = () => [div.getAnimations({subtree: true}).length, div.getAnimations().length,
                             document.getAnimations().length];
        const before = count();
        style.remove();
        return [before, count()];
        """,
    )

    assert out == [[1, 0, 1], [0, 0, 1]]


def test_playback_events_of_a_script(program: Path) -> None:
    out = _evaluate(
        program,
        """
        const read = (event) => [event.type, event.currentTime, event.timelineTime, event.isTrusted, event.bubbles];
        return [
          read(new AnimationPlaybackEvent('a')),
          read(new AnimationPlaybackEvent('b', {currentTime: 5, timelineTime: null, bubbles: true})),
          error(() => new AnimationPlaybackEvent()),
        ];
        """,
    )

    assert out == [
        ["a", None, None, False, False],
        ["b", 5, None, False, True],
        "TypeError: Failed to construct 'AnimationPlaybackEvent': 1 argument required, but only 0 present.",
    ]


def test_an_animation_that_nothing_else_holds_still_finishes(program: Path) -> None:
    # What keeps it alive is that a script can still hear from it. The objects made meanwhile let the collector run.
    out = _evaluate(
        program,
        """
        const log = [];
        for (let i = 0; i < 50; i++) {
          document.createElement('div').animate(null, 20).onfinish = () => log.push(i);
        }
        while (log.length < 50) {
          for (let i = 0; i < 20000; i++) document.createElement('p');
          await nextFrame();
        }
        return log.every((value, i) => value === i);
        """,
    )

    assert out is True
