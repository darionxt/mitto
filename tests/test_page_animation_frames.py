"""Tests of animation frame callbacks in a Page: requestAnimationFrame(), webkitRequestAnimationFrame() and
cancelAnimationFrame(), with the frames that the Page begins at its Machine's refresh rate.

The tests of the Page program run where MITTO_PAGE_PROGRAM names it, as tests/test_page_events.py does, at the refresh
rate of 60 Hz that the program has without a Session. Those of a Session need a native library with the Page program
beside it, as tests/test_page.py does. What they hold a Page to is what Chrome 157.0.8103.51 gave for the same scripts.
Times are checked against each other, never against the wall clock, since a busy runner can make a frame late.
"""

import ctypes
import itertools
import json
import os
import subprocess
import sys
import time
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60

# The refresh rate of the Page program without a Session.
_DEFAULT_REFRESH_RATE = 60

# Those of the Machines that the tests of a Session open a Page with.
_REFRESH_RATES = (24, 60, 75, 144, 165, 240, 1000)

# How far the clamping of 100 microseconds can take a time from the one it coarsens, either way. A frame's time is clamped
# once, and what performance.now() gives twice: the time and the time origin that it counts from, each by itself.
_CLAMPING_MS = 0.1

# How long after its vsync a frame starts, which the Page takes from Chrome.
_BEGIN_FRAME_LATENCY_MS = 1.2

# How long after a request a missed frame starts, which the Page takes from Chrome too.
_MISSED_BEGIN_FRAME_LATENCY_MS = 0.15


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _evaluate(program: Path, script: str) -> Any:
    """Return what the script's result, written as JSON by the script itself, holds."""
    result = subprocess.run(
        [program, "-"],
        input=f"Promise.resolve(({script})).then(value => JSON.stringify(value))",
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return json.loads(result.stdout)


def _period_ms(refresh_rate: int) -> float:
    """Return the period between two vsyncs that Chrome works out from a refresh rate: whole microseconds."""
    return round(1_000_000 / refresh_rate) / 1000


def _is_whole_periods(difference: float, period: float) -> bool:
    """Return whether two times of frames are a whole number of periods apart, give or take the clamping of each."""
    periods = round(difference / period)
    return periods >= 1 and abs(difference - periods * period) < 2 * _CLAMPING_MS


def _assert_frames_a_period_apart(frames: list[list[float]], period: float) -> int:
    """Assert that frames come at the vsyncs of a period, from what each callback got and by when its frame had ended.

    Each frame's time is a whole number of periods after the last. A frame that ended before the deadline of the next
    vsync's BeginFrame is followed by the frame of that vsync: the vsync after it, as the compositor's frame waits for a
    main frame until then, or on a display faster than a frame takes to start, that BeginFrame's arrival, which is a
    frame's start after its vsync. One that ended later, as when a busy runner holds up the Page, misses vsyncs, as a
    busy Chrome does, so its successor is only held to whole periods. Each end is read in a task that the frame's
    callback posts, which runs once the frame has ended, so a runner that holds up the Page can only make it look
    later. What holds it up after that makes the next frame late, and leaves its time, which the Page chose as the frame
    ended.

    Three clampings can make a frame look shorter than it was: those of its time, of the end that performance.now() gives
    and of the time origin that this counts from.

    Returns how many frames ended in time to be held to the next vsync.
    """
    times = [time for time, _ in frames]
    differences = [later - earlier for earlier, later in itertools.pairwise(times)]

    # Strings say which frames, since pytest shows only the start of a list.
    assert all(_is_whole_periods(difference, period) for difference in differences), f"{frames} at {period} ms"
    assert all(round(time * 10) / 10 == time for time in times)
    deadline = period + max(period, _BEGIN_FRAME_LATENCY_MS) - 3 * _CLAMPING_MS
    in_time = [later - time for (time, end), later in zip(frames, times[1:], strict=False) if end - time < deadline]
    assert all(abs(difference - period) < 2 * _CLAMPING_MS for difference in in_time), f"{frames} at {period} ms"
    return len(in_time)


# Records the time that each of a run of animation frame callbacks gets, each requested from the one before, and by
# when its frame had ended, which a task that the callback posts reads. Each callback holds the thread until the given
# number of milliseconds after its frame's time, as a busy script would. It starts a while after the document's zero,
# which a frame's time counts from: a frame that began before it gets 0.
_FRAMES_SCRIPT = """
  new Promise((resolve) => {
    const frames = [];
    const loop = (time) => {
      const frame = [time];
      frames.push(frame);
      const last = frames.length >= %d;
      if (!last) {
        requestAnimationFrame(loop);
      }
      while (performance.now() < time + %r);
      setTimeout(() => {
        frame.push(performance.now());
        if (last) {
          resolve(frames);
        }
      });
    };
    setTimeout(() => requestAnimationFrame(loop), 50);
  })
"""


def test_animation_frame_callbacks_run_as_chrome_runs_them(program: Path) -> None:
    # What Chrome 157 gave: IDs from 1 up, shared with webkitRequestAnimationFrame(); every callback of a frame gets
    # its time, which is a vsync before it runs and, but for one asked for just before a vsync, never later than when
    # it was asked for; undefined as `this`; the microtasks of each callback before the next; a callback cancelled by an
    # earlier one of its frame does not run, and one that throws is reported and stops none of the others; a callback
    # asked for in a frame runs in the next.
    script = """
      new Promise((started) => setTimeout(started, 50)).then(() => new Promise((resolve) => {
        const error = (f) => { try { f(); return null; } catch (e) { return `${e.name}: ${e.message}`; } };
        const out = {};
        out.errors = {
          noArgs: error(() => requestAnimationFrame()),
          notFunction: error(() => requestAnimationFrame(5)),
          cancelNoArgs: error(() => cancelAnimationFrame()),
          webkitNotFunction: error(() => webkitRequestAnimationFrame({})),
        };
        out.cancels = [cancelAnimationFrame(0), cancelAnimationFrame(-1), cancelAnimationFrame("x"),
                       cancelAnimationFrame(123456), webkitCancelAnimationFrame(123456)];
        const log = [];
        const asked = performance.now();
        let second;
        const first = requestAnimationFrame(function (time) {
          'use strict';
          log.push('first');
          out.first = {time, now: performance.now(), thisIsUndefined: this === undefined, args: arguments.length};
          Promise.resolve().then(() => log.push('microtask of first'));
          cancelAnimationFrame(second);
          requestAnimationFrame((next) => {
            log.push('next');
            out.next = next;
            out.log = log;
            resolve(out);
          });
        });
        const askedBy = performance.now();
        second = requestAnimationFrame(() => log.push('second'));
        const third = requestAnimationFrame(function (time) {
          log.push('third');
          out.third = {time, thisIsWindow: this === window};
          throw new Error('from an animation frame callback');
        });
        const legacy = webkitRequestAnimationFrame((time) => {
          log.push('legacy');
          out.legacy = time;
        });
        const cancelled = requestAnimationFrame(() => log.push('cancelled'));
        webkitCancelAnimationFrame(cancelled);
        const fourth = requestAnimationFrame((time) => { log.push('fourth'); out.fourth = time; });
        out.ids = [first, second, third, legacy, cancelled, fourth];
        out.asked = asked;
        out.askedBy = askedBy;
        out.timeOrigin = performance.timeOrigin;
      }))
    """
    result = subprocess.run(
        [program, "-"],
        input=f"Promise.resolve(({script})).then(value => JSON.stringify(value))",
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert result.returncode == 0
    assert result.stderr == "Uncaught Error: from an animation frame callback\n"
    out = json.loads(result.stdout)

    assert out["errors"] == {
        "noArgs": "TypeError: Failed to execute 'requestAnimationFrame' on 'Window': 1 argument required, but only 0 "
        "present.",
        "notFunction": "TypeError: Failed to execute 'requestAnimationFrame' on 'Window': parameter 1 is not of type "
        "'Function'.",
        "cancelNoArgs": "TypeError: Failed to execute 'cancelAnimationFrame' on 'Window': 1 argument required, but only 0 "
        "present.",
        "webkitNotFunction": "TypeError: Failed to execute 'webkitRequestAnimationFrame' on 'Window': parameter 1 is not "
        "of type 'Function'.",
    }
    assert out["cancels"] == [None] * 5
    assert out["ids"] == [1, 2, 3, 4, 5, 6]
    assert out["log"] == ["first", "microtask of first", "third", "legacy", "fourth", "next"]
    first = out["first"]
    assert (first["thisIsUndefined"], first["args"], out["third"]["thisIsWindow"]) == (True, 1, True)
    # The frame that a request starts is a missed one, with the time of the vsync before it, unless the request came so
    # close before the next vsync that the missed frame would start after it, past its deadline: the frame is then the
    # next vsync's, which is less than the missed frame's latency after the request. The request comes between `asked`
    # and `askedBy`. Its callbacks run no sooner after its vsync than that latency, which is more than one clamping.
    assert out["asked"] - _period_ms(_DEFAULT_REFRESH_RATE) - 3 * _CLAMPING_MS < first["time"]
    assert first["time"] < out["askedBy"] + _MISSED_BEGIN_FRAME_LATENCY_MS + 3 * _CLAMPING_MS
    assert first["time"] < first["now"] + 2 * _CLAMPING_MS
    assert out["third"]["time"] == out["fourth"] == first["time"]
    # The frame's time is coarsened from the document's zero, to whole tenths of a millisecond.
    assert round(first["time"] * 10) / 10 == first["time"]
    # A legacy callback gets that time on the wall clock, as precise as the clock is.
    assert abs(out["legacy"] - (out["timeOrigin"] + first["time"])) < 1
    assert _is_whole_periods(out["next"] - first["time"], _period_ms(_DEFAULT_REFRESH_RATE))


def test_frames_come_a_vsync_apart_at_60_hz_without_a_session(program: Path) -> None:
    # Chrome gave 16.6 and 16.7 at 60 Hz.
    _assert_frames_a_period_apart(_evaluate(program, _FRAMES_SCRIPT % (30, 0)), _period_ms(_DEFAULT_REFRESH_RATE))


def test_a_frame_that_ends_after_the_next_vsyncs_begin_frame_is_followed_by_that_vsyncs(program: Path) -> None:
    # Chrome for Testing 157.0.8103.79 gave each frame of a script that held every callback until 19 to 32 milliseconds
    # after its frame's vsync, past the BeginFrame of the next, the time of that vsync, a period after the last, as its
    # compositor's frame for that vsync waits for a main frame until the vsync after it. Here each callback holds the
    # thread until 2 milliseconds past that BeginFrame, and at least one frame ends before the deadline.
    period = _period_ms(_DEFAULT_REFRESH_RATE)
    frames = _evaluate(program, _FRAMES_SCRIPT % (20, period + _BEGIN_FRAME_LATENCY_MS + 2))

    assert _assert_frames_a_period_apart(frames, period) > 0, frames


def test_idle_periods_end_with_each_frame_and_are_long_again_once_frames_stop(program: Path) -> None:
    # While frames come, an idle period ends by the vsync after the frame before it, and once they stop, one lasts up to
    # 50 milliseconds. A frame that ends past the next vsync, as when a busy runner wakes the Page late, starts no idle
    # period, as in Chrome, so an idle callback asked for in it can wait until frames stop and run in a long period.
    # Only those that run while another frame is asked for are held to the vsync, and frames go on until five have, or
    # until 60 frames have begun. Each period's end is checked rather than the time left, which a callback held up loses.
    script = """
      new Promise((resolve) => {
        const between = [];
        let frames = 0;
        let lastFrame;
        let asked = false;
        const loop = (time) => {
          lastFrame = time;
          frames++;
          requestIdleCallback((deadline) => {
            const read = [performance.now(), deadline.timeRemaining()];
            if (asked) between.push([...read, lastFrame]);
          });
          asked = between.length < 5 && frames < 60;
          if (asked) {
            requestAnimationFrame(loop);
            return;
          }
          setTimeout(() => {
            const posted = performance.now();
            requestIdleCallback((deadline) => {
              resolve({between, after: deadline.timeRemaining() + performance.now() - posted});
            });
          }, 100);
        };
        requestAnimationFrame(loop);
      })
    """
    out = _evaluate(program, script)

    period = _period_ms(_DEFAULT_REFRESH_RATE)
    # Each callback between frames reads the time before the time left, so that a stall between the two can only make
    # its period's end look earlier. One held up past that end has no time left, which says only that it had passed. The
    # time left is clamped too, which makes four clampings with those of the time and of the frame's.
    ends = [(now + remaining, frame) for now, remaining, frame in out["between"] if remaining > 0]
    assert all(end <= frame + period + 4 * _CLAMPING_MS for end, frame in ends), out
    # The one after frames stop reads them the other way round, so that a stall can only make the end look later.
    assert out["after"] > period + 2 * _CLAMPING_MS, out


# A Page of a Session


@pytest.fixture
def page_program(native_library: Any, both_apis: str) -> None:
    """Run a test through each API in turn, or skip it if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture(params=_REFRESH_RATES)
def machine_page(request: pytest.FixtureRequest, page_program: None) -> Iterator[tuple[mitto.Machine, Page]]:
    machine = mitto.Machine.draw(seed=4, refresh_rate=request.param)
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        yield machine, page


def test_frames_come_at_the_machines_refresh_rate(machine_page: tuple[mitto.Machine, Page]) -> None:
    # Even a display faster than a frame takes to start, such as one of 1000 Hz, gets the next vsync's frame.
    machine, page = machine_page
    _assert_frames_a_period_apart(page.evaluate(_FRAMES_SCRIPT % (60, 0)), _period_ms(machine.refresh_rate))


class _Usage(ctypes.Structure):
    """What macOS counts for a process: struct rusage_info_v0 of <sys/resource.h>."""

    _fields_ = (
        ("uuid", ctypes.c_uint8 * 16),
        *(
            (name, ctypes.c_uint64)
            for name in (
                "user_time",
                "system_time",
                "idle_wakeups",
                "interrupt_wakeups",
                "pageins",
                "wired_size",
                "resident_size",
                "footprint",
                "start",
                "exit",
            )
        ),
    )


def _wakeups(pid: int) -> int:
    """Return how often timers and the like have woken a process so far."""
    usage = _Usage()
    assert ctypes.CDLL("/usr/lib/libproc.dylib").proc_pid_rusage(pid, 0, ctypes.byref(usage)) == 0
    return usage.interrupt_wakeups


def _fewest_wakeups_in_a_second(pid: int) -> int:
    """Return the fewest of three seconds, as something else may wake a process once."""
    counts: list[int] = []
    for _ in range(3):
        before = _wakeups(pid)
        time.sleep(1)
        counts.append(_wakeups(pid) - before)
    return min(counts)


@pytest.mark.skipif(sys.platform != "darwin", reason="counts what the frames' strict timer does on macOS")
def test_a_page_wakes_for_frames_only_while_something_asks_for_them(page_program: None) -> None:
    machine = mitto.Machine.draw(seed=4, refresh_rate=60)
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        [pid] = map(
            int,
            subprocess.run(
                ["pgrep", "-P", str(os.getpid()), "-x", "mitto_page"], capture_output=True, text=True, check=True
            ).stdout.split(),
        )
        woken = {"a new page": _fewest_wakeups_in_a_second(pid)}
        for name, script in {
            "after callbacks": """(async () => {
              for (let i = 0; i < 10; ++i) await new Promise(requestAnimationFrame);
            })()""",
            "after an animation": "document.body.animate([{ opacity: 0 }, { opacity: 1 }], 100).finished.then(() => {})",
            "after a smooth scroll": """(async () => {
              document.body.style.height = "5000px";
              const ended = new Promise((resolve) => addEventListener("scrollend", resolve, { once: true }));
              scrollTo({ top: 300, behavior: "smooth" });
              await ended;
            })()""",
            # The compositor turns the second element, which has nothing to do with the anchor that would move.
            "beside a paused anchor": """(() => {
              document.body.innerHTML = `
                <div style="anchor-name: --a; width: 200px; height: 50px"></div>
                <div style="width: 50px; height: 50px; background: green"></div>
                <p style="position: absolute; width: 50px; height: 50px; left: anchor(--a right)"></p>`;
              const [anchor, other] = document.body.children;
              window.moving = anchor.animate({ transform: ["none", "translateX(200px)"] }, 100000);
              moving.pause();
              other.animate({ rotate: ["0deg", "360deg"] }, { duration: 1000, iterations: Infinity });
            })()""",
            "beside an anchor that moves": "moving.play()",
            "without the anchor": "moving.cancel()",
            "with callbacks": "(() => { const frame = () => { requestAnimationFrame(frame); }; frame(); })()",
        }.items():
            page.evaluate(script)
            time.sleep(0.5)
            woken[name] = _fewest_wakeups_in_a_second(pid)

    # One for each frame, 60 in a second, of which a busy Mac misses some.
    assert woken.pop("beside an anchor that moves") >= 20, woken
    assert woken.pop("with callbacks") >= 20, woken
    assert all(count < 5 for count in woken.values()), woken
