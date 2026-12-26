// Smooth scrolls in a Page that a Session opened at an empty page, which tests/test_page_scrolling.py runs and compares
// with what Chrome 157 gave for the same scrolls on the same page, in tests/data/smooth_scroll_cases.json. Its value is
// a function that takes a case's name, or none for the names of all, and gives a promise of its record as JSON. A
// record has where the box was in the callbacks of each frame, and what was heard of the scroll in order: the scroll
// and scrollend events, each with its frame and where the box was then, and the calls' promises, each with the last
// frame before it. A frame counts from the first one after the call, by its time rather than by how many came, because
// a busy machine misses some.

(() => {
  const FRAME = 1000 / 60;
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const scroller = (style, content = "width: 5000px; height: 30000px") => {
    const e = document.createElement("div");
    e.style.cssText = `width: 100px; height: 100px; ${style}`;
    e.innerHTML = `<div style="${content}"></div>`;
    document.body.append(e);
    return e;
  };

  // Runs `scroll` from a task of its own, and `then`, if there is one, in the callbacks of frame 9, or in a task after
  // frame `after`, and watches until the calls' promises are settled and nothing has been heard for some frames. Gives
  // null if a frame is missing where the record depends on it: the first four, and from the fourth before `then` to the
  // third after it, or as many as `settling` says. In between, where the box is depends on a frame's time alone. Gives
  // null too if `then` runs once the next vsync has come: the next frame then goes before the task that settles the
  // promise of the scroll that `then` ends.
  const watch = async ({ events, read, scroll, then, after, settling = 3 }) => {
    for (let i = 0; i < 5; ++i) await frame();
    await new Promise((resolve) => setTimeout(resolve, 3));
    const frames = [];
    const heard = [];
    let first = null;
    let quiet = 0;
    let pending = 0;
    let is_called = false;
    let is_late = false;
    const say = (what, ...at) => {
      heard.push([what, document.timeline.currentTime, ...at]);
      quiet = 0;
    };
    const listener = (e) => say(e.type, read());
    const say_when_done = async (which, promise) => {
      ++pending;
      const { interrupted } = await promise;
      --pending;
      say(`${which} ${interrupted ? "interrupted" : "finished"}`);
    };
    for (const type of ["scroll", "scrollend"]) events.addEventListener(type, listener);
    const at = after ?? 9;
    const start = performance.now();
    say_when_done("first", scroll());
    const call = () => {
      const promise = then();
      if (promise) say_when_done("second", promise);
    };
    while ((pending || quiet++ < 8) && performance.now() - start < 10000) {
      const time = await frame();
      first ??= time;
      frames.push([Math.round((time - first) / FRAME), read()]);
      if (!then || is_called || frames.at(-1)[0] < at) continue;
      is_called = true;
      const is_past_vsync = () => performance.now() - time >= FRAME;
      if (after === undefined) {
        is_late = is_past_vsync();
        call();
        continue;
      }
      const last = frames.length;
      setTimeout(() => {
        is_late = frames.length !== last || is_past_vsync();
        call();
      });
    }
    for (const type of ["scroll", "scrollend"]) events.removeEventListener(type, listener);
    const seen = new Set(frames.map(([index]) => index));
    const needed = [0, 1, 2, 3];
    for (let index = at - 4; then && index <= at + settling; ++index) needed.push(index);
    if (is_late || !needed.every((index) => seen.has(index))) return null;
    return { frames, heard: heard.map(([what, time, ...at]) => [what, Math.round((time - first) / FRAME), ...at]) };
  };

  // The scrolls of a box, whose `style` says whether Chrome's compositor scrolls it.
  const COMPOSITED = "overflow: auto; background: white";
  const NOT_COMPOSITED = "border-radius: 10px; opacity: 0.9; overflow: hidden";
  const in_box = (style, scroll, then, { after, settling, content, from = 0 } = {}) => async () => {
    const e = scroller(style, content);
    e.scrollTop = from;
    const record = await watch({
      events: e,
      read: () => [e.scrollLeft, e.scrollTop],
      scroll: () => scroll(e),
      then: then && (() => then(e)),
      after,
      settling,
    });
    e.remove();
    return record;
  };
  const in_viewport = (scroll, behavior = "") => async () => {
    const tall = document.createElement("div");
    tall.style.cssText = "height: 30000px";
    document.body.append(tall);
    document.documentElement.style.scrollBehavior = behavior;
    const record = await watch({ events: window, read: () => [scrollX, scrollY], scroll });
    document.documentElement.style.scrollBehavior = "";
    // scrollTo(0, 0) updates no style, so it would still scroll smoothly, into the next try.
    scrollTo({ top: 0, behavior: "instant" });
    tall.remove();
    return record;
  };
  const smoothly = (options) => ({ ...options, behavior: "smooth" });
  const smoothly_to = (top) => (e) => e.scrollTo(smoothly({ top }));
  const instantly_to = (top) => (e) => e.scrollTo({ top, behavior: "instant" });
  // What the user scrolls along one axis, and overflows along the other.
  const ACROSS = "overflow-x: auto; overflow-y: hidden";
  const TALL = { content: "width: 50px; height: 30000px" };
  const cases = {
    "composited, 1": in_box(COMPOSITED, (e) => e.scrollTo(smoothly({ top: 1 }))),
    "composited, 100": in_box(COMPOSITED, (e) => e.scrollTo(smoothly({ top: 100 }))),
    "composited, 1000": in_box(COMPOSITED, (e) => e.scrollTo(smoothly({ top: 1000 }))),
    "composited, 10000": in_box(COMPOSITED, (e) => e.scrollTo(smoothly({ top: 10000 }))),
    "not composited, 1": in_box(NOT_COMPOSITED, (e) => e.scrollTo(smoothly({ top: 1 }))),
    "not composited, 100": in_box(NOT_COMPOSITED, (e) => e.scrollTo(smoothly({ top: 100 }))),
    "not composited, 1000": in_box(NOT_COMPOSITED, (e) => e.scrollTo(smoothly({ top: 1000 }))),
    "both axes, 300 and 900": in_box("overflow: auto", (e) => e.scrollTo(smoothly({ left: 300, top: 900 }))),
    "another target at frame 10": in_box(
      "overflow: auto",
      (e) => e.scrollTo(smoothly({ top: 1000 })),
      (e) => e.scrollTo(smoothly({ top: 200 })),
    ),
    "scrollBy() at frame 10": in_box(
      "overflow: auto",
      (e) => e.scrollBy(smoothly({ top: 500 })),
      (e) => e.scrollBy(smoothly({ top: 500 })),
    ),
    "an instant scroll at frame 10": in_box(
      "overflow: auto",
      (e) => e.scrollTo(smoothly({ top: 1000 })),
      (e) => e.scrollTo({ top: 50, behavior: "instant" }),
    ),
    "content that shrinks at frame 10": in_box(
      "overflow: auto",
      (e) => e.scrollTo(smoothly({ top: 1000 })),
      (e) => void (e.firstChild.style.height = "300px"),
    ),
    // Whether the compositor scrolls a box that nobody can click, or that the user cannot scroll where it overflows.
    "pointer-events: none, another target after frame 10": in_box(
      "overflow: auto; pointer-events: none",
      smoothly_to(1000),
      smoothly_to(200),
      { after: 10 },
    ),
    "visibility: hidden, another target after frame 10": in_box(
      "overflow: auto; visibility: hidden",
      smoothly_to(1000),
      smoothly_to(200),
      { after: 10 },
    ),
    "across the user's axis": in_box(ACROSS, smoothly_to(300), undefined, TALL),
    "across the user's axis, from 100": in_box(ACROSS, smoothly_to(400), undefined, { ...TALL, from: 100 }),
    "across the user's axis, overscroll-behavior": in_box(
      `${ACROSS}; overscroll-behavior: contain`,
      smoothly_to(300),
      undefined,
      TALL,
    ),
    // How soon a scroll starts after another one, which ends in frame 32 at a scale of 1.
    "a new scroll after frame 32": in_box("overflow: auto", smoothly_to(1000), smoothly_to(1400), { after: 32 }),
    "a new scroll after frame 33": in_box("overflow: auto", smoothly_to(1000), smoothly_to(1400), { after: 33 }),
    "a new scroll after frame 34": in_box("overflow: auto", smoothly_to(1000), smoothly_to(1400), { after: 34 }),
    "an instant scroll after frame 10, and the first one again": in_box(
      "overflow: auto",
      smoothly_to(1000),
      (e) => {
        instantly_to(50)(e);
        return smoothly_to(1000)(e);
      },
      { after: 10 },
    ),
    "an instant scroll after frame 10, and a smooth one after frame 12": in_box(
      "overflow: auto",
      smoothly_to(1000),
      async (e) => {
        instantly_to(50)(e);
        for (let i = 0; i < 2; ++i) await frame();
        await new Promise((resolve) => setTimeout(resolve));
        return smoothly_to(1000)(e);
      },
      { after: 10, settling: 6 },
    ),
    "the viewport, 100": in_viewport(() => scrollTo(smoothly({ top: 100 }))),
    "the viewport, 1000": in_viewport(() => scrollTo(smoothly({ top: 1000 }))),
    "the viewport by scroll-behavior": in_viewport(() => scrollTo(0, 1000), "smooth"),
  };

  return async (name) => {
    if (name === undefined) return JSON.stringify(Object.keys(cases));
    let record = null;
    for (let tries = 0; !record && tries < 20; ++tries) record = await cases[name]();
    return JSON.stringify(record);
  };
})()
