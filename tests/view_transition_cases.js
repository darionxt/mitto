// What `startViewTransition()` does and when its promises settle, in a Page that a Session opened at an empty page, which
// tests/test_page_view_transitions.py runs and compares with what Chrome 157 gave for the same script on the same page,
// in tests/data/view_transition_cases.json. The server has the same page at /first, /second and /third too, each of which
// it holds back until it is asked for /mark/first and so on. Its value is a promise of the results as JSON, by the cases' names. Most of
// them say in which order things came: `frame` is the callbacks of one or more frames, one after another.

(async () => {
  const root = document.documentElement;
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const frames = async (count) => { for (let i = 0; i < count; ++i) await frame(); };
  const pause = (time) => new Promise((resolve) => setTimeout(resolve, time));
  const never = new Promise(() => {});
  const byId = (id) => document.getElementById(id);
  const said = (error) => (error instanceof DOMException || error instanceof Error ? `${error.name}: ${error.message}` : String(error));
  const QUICK = "::view-transition-group(*), ::view-transition-image-pair(*), ::view-transition-old(*), ::view-transition-new(*) { ";
  const results = {};
  let log = [], logs = false;
  // When the callback of a transition was called that is not ready yet, and whether a frame came too soon after it.
  let called = -Infinity, hurried = false;
  const tell = (what) => {
    if (/callback$/.test(what)) called = performance.now();
    else if (/ready/.test(what)) called = -Infinity;
    if (what !== "frame" || log.at(-1) !== "frame") log.push(what);
  };
  (function eachFrame(time) {
    if (logs) {
      tell("frame");
      hurried ||= time - called < 5;
    }
    requestAnimationFrame(eachFrame);
  })();
  // Tells when each promise of a transition settles, and settles as the last of them does.
  const follow = (transition, name = "") => Promise.all(["updateCallbackDone", "ready", "finished"].map((key) => transition[key].then(
    (value) => tell(`${name}${key}${value === undefined ? "" : " with a value"}`), (error) => tell(`${name}${key} ${said(error)}`)))).then(() => {});
  const unhandled = [];
  addEventListener("unhandledrejection", (event) => { event.preventDefault(); unhandled.push(said(event.reason)); });
  // A frame that takes long has the next one follow at once, which then comes before the display has answered, in Chrome too,
  // so that `ready` is after it. That is another order than after a quick frame, so the case has another try: many, as a
  // busy machine is late in most of them. The late tries of all cases have a minute together, and one that is late to the
  // end says so.
  let timeForLateTries = 60000;
  const cases = async (group, list, style = "animation-duration: 20ms") => {
    results[group] = {};
    for (const [name, run] of Object.entries(list)) {
      for (let tries = 1; ; tries++) {
        const start = performance.now();
        document.body.innerHTML = `<style>${QUICK}${style} }</style><div id=a></div><div id=b></div>`;
        await frames(3);
        log = [];
        called = -Infinity;
        hurried = false;
        logs = true;
        const value = await run();
        logs = false;
        results[group][name] = value === undefined ? [...log] : value;
        document.activeViewTransition?.skipTransition();
        root.removeAttribute("style");
        await pause(0);
        await frames(2);
        if (!hurried) break;
        timeForLateTries -= performance.now() - start;
        if (timeForLateTries < 0) {
          results[group][name] = `a frame was late in each of ${tries} tries`;
          break;
        }
      }
    }
  };
  const update = (name = "") => () => tell(`${name}callback`);
  const start = (callback = update(), name = "") => follow(document.startViewTransition(callback), name);

  // Each case starts in the callback of a frame, unless it says otherwise.
  await cases("order", {
    in_a_frame: () => start(),
    in_a_task: async () => { await pause(0); await start(); },
    microtasks: () => start(() => { tell("callback"); Promise.resolve().then(() => tell("microtask")); }),
    a_task: () => start(() => { tell("callback"); setTimeout(() => tell("task")); return pause(50); }),
    no_callback: () => follow(document.startViewTransition()),
    null_callback: () => follow(document.startViewTransition(null)),
    options: () => follow(document.startViewTransition({ update: update() })),
    a_value: () => start(() => { tell("callback"); return 7; }),
    a_promise_of_a_value: () => start(async () => { tell("callback"); await pause(20); tell("later"); return 7; }),
    throws: () => start(() => { tell("callback"); throw new RangeError("x"); }),
    rejects: () => start(async () => { tell("callback"); await pause(20); throw new RangeError("x"); }),
    rejects_with_nothing: () => start(() => { tell("callback"); return Promise.reject(); }),
  });

  await cases("skipped", {
    at_once: async () => { const t = document.startViewTransition(update()); const all = follow(t); t.skipTransition(); tell("skipped"); await all; },
    before_a_callback_that_throws: async () => {
      const t = document.startViewTransition(() => { tell("callback"); throw new RangeError("x"); });
      const all = follow(t);
      t.skipTransition();
      await all;
    },
    without_a_callback: async () => { const t = document.startViewTransition(); const all = follow(t); t.skipTransition(); await all; },
    in_the_callback: async () => {
      const t = document.startViewTransition(() => { tell("callback"); t.skipTransition(); });
      await follow(t);
    },
    in_a_callback_that_goes_on: async () => {
      const t = document.startViewTransition(async () => { tell("callback"); await pause(20); t.skipTransition(); await pause(50); tell("later"); });
      await follow(t);
    },
    once_ready: async () => {
      const t = document.startViewTransition(update());
      const all = follow(t);
      await t.ready;
      t.skipTransition();
      tell("skipped");
      await all;
    },
    twice: async () => { const t = document.startViewTransition(update()); const all = follow(t); t.skipTransition(); t.skipTransition(); await all; },
    once_finished: async () => { const t = document.startViewTransition(update()); await follow(t); t.skipTransition(); await pause(20); },
  });

  await cases("more_than_one", {
    at_once: async () => { await Promise.all([start(update("1 "), "1 "), start(update("2 "), "2 ")]); },
    three_at_once: async () => { await Promise.all([start(update("1 "), "1 "), start(update("2 "), "2 "), start(update("3 "), "3 ")]); },
    in_the_callback: async () => {
      let second;
      await start(() => { tell("1 callback"); second = start(update("2 "), "2 "); }, "1 ");
      await second;
    },
    while_the_callback_goes_on: async () => {
      const first = start(async () => { tell("1 callback"); await pause(400); tell("1 later"); }, "1 ");
      await pause(30);
      await Promise.all([first, start(update("2 "), "2 ")]);
    },
    once_ready: async () => {
      const t = document.startViewTransition(update("1 "));
      const first = follow(t, "1 ");
      await t.ready;
      await Promise.all([first, start(update("2 "), "2 ")]);
    },
    after_a_skipped_one: async () => {
      const t = document.startViewTransition(update("1 "));
      const first = follow(t, "1 ");
      t.skipTransition();
      await Promise.all([first, start(update("2 "), "2 ")]);
    },
    after_two_skipped_ones: async () => {
      const skipped = ["1 ", "2 "].map((name) => {
        const t = document.startViewTransition(update(name));
        const all = follow(t, name);
        t.skipTransition();
        return all;
      });
      await Promise.all([...skipped, start(update("3 "), "3 ")]);
    },
    of_two_elements: async () => {
      a.style.contain = b.style.contain = "layout";
      a.style.viewTransitionName = "a";
      b.style.viewTransitionName = "b";
      await Promise.all([follow(b.startViewTransition(update("b ")), "b "), follow(a.startViewTransition(update("a ")), "a ")]);
      // Which one is ready first is chance.
      return [log.slice(0, 4), log.slice(4).sort()];
    },
    // One is skipped while it waits for the callback of the one before to be called.
    styles_of_one_that_waits: async () => {
      document.body.insertAdjacentHTML("beforeend", "<style>:active-view-transition { outline-color: red }</style>");
      const element = byId("a");
      const red = (of) => getComputedStyle(of).outlineColor === "rgb(255, 0, 0)";
      const given = [];
      for (const [scope, read] of [
        [document, () => [red(root)]],
        [element, () => [red(element), getComputedStyle(element).viewTransitionScope]],
      ]) {
        const first = scope.startViewTransition(), second = scope.startViewTransition();
        first.ready.catch(() => {});
        second.ready.catch(() => {});
        given.push(read());
        second.skipTransition();
        given.push(read());
        await Promise.all([first.finished, second.finished]);
      }
      return given;
    },
  });

  // The name of an element that both have.
  const twice = () => { byId("a").style.viewTransitionName = byId("b").style.viewTransitionName = "n"; };
  await cases("not_possible", {
    names_given_twice: () => { twice(); return start(); },
    names_given_twice_in_the_callback: () => start(() => { tell("callback"); twice(); }),
    names_of_what_is_hidden: () => { twice(); byId("b").style.display = "none"; return start(); },
    root_hidden: () => { root.style.display = "none"; return start(); },
    root_hidden_in_the_callback: () => start(() => { tell("callback"); root.style.display = "none"; }),
    root_without_a_name: () => { root.style.viewTransitionName = "none"; return start(); },
    an_element_that_is_in_no_document: () => follow(document.createElement("div").startViewTransition(update())),
    an_element_without_containment: () => follow(byId("a").startViewTransition(update())),
    an_element_that_goes: () => { byId("a").style.contain = "layout"; return follow(byId("a").startViewTransition(() => { tell("callback"); byId("a").remove(); })); },
    a_document_without_a_window: () => follow(document.implementation.createHTMLDocument("").startViewTransition(update())),
    a_document_without_an_element: () => { const other = document.implementation.createHTMLDocument(""); other.documentElement.remove(); return [String(other.startViewTransition())]; },
    a_callback_that_never_ends: () => { start(() => { tell("callback"); return never; }); return pause(4600); },
  });

  const framed = async () => {
    document.body.insertAdjacentHTML("beforeend", "<iframe id=f srcdoc='<!doctype html><body>t'></iframe>");
    await new Promise((resolve) => (byId("f").onload = resolve));
    await frames(2);
    log = [];
    return byId("f").contentDocument;
  };
  // A transition in the first page of a frame, whose window the next page takes over. The server holds that one back until
  // the case asks for it.
  const replaced = async (path, start, until) => {
    document.body.insertAdjacentHTML("beforeend", `<iframe id=f src="${path}"></iframe>`);
    const inside = byId("f").contentDocument;
    inside.defaultView.kept = true;
    inside.body.innerHTML = "<style>::view-transition-group(*) { animation-play-state: paused }</style><div id=e style='contain: layout'>t</div>";
    await frames(3);
    log = [];
    logs = false;
    const loaded = new Promise((resolve) => (byId("f").onload = resolve));
    const t = start(inside, loaded);
    const all = follow(t);
    await until(t);
    tell("goes");
    fetch(`/mark${path}`);
    await loaded;
    tell("loaded");
    await Promise.race([all, pause(300)]);
    const next = byId("f").contentWindow;
    await Promise.race([new Promise((resolve) => next.requestAnimationFrame(resolve)).then(() => tell("next page's frame")), pause(1000)]);
    tell(next.kept);
  };
  await cases("frames", {
    in_a_frame: async () => follow((await framed()).startViewTransition(async () => { tell("callback"); await pause(60); tell("later"); })),
    the_page_of_a_frame: async () => {
      const inside = (await framed()).defaultView;
      let count = 0;
      (function each() { ++count; inside.requestAnimationFrame(each); })();
      const given = [];
      await document.startViewTransition(async () => { const before = count; await pause(80); given.push(count - before); }).finished;
      return given;
    },
    removed_at_once: async () => {
      const t = (await framed()).startViewTransition(update());
      follow(t);
      byId("f").remove();
      await pause(60);
    },
    removed_in_the_callback: async () => {
      const t = (await framed()).startViewTransition(() => { tell("callback"); byId("f").remove(); });
      follow(t);
      await pause(60);
    },
    hidden_from_the_start: async () => {
      document.body.insertAdjacentHTML("beforeend", "<iframe id=f style='display: none' srcdoc='<!doctype html><body>t'></iframe>");
      await new Promise((resolve) => (byId("f").onload = resolve));
      await frames(2);
      log = [];
      follow(byId("f").contentDocument.startViewTransition(update()));
      return pause(300);
    },
    // Whose window hears of promises that nobody asked for, and whose they are.
    a_callback_from_outside_that_throws: async () => {
      const inside = (await framed()).defaultView;
      const heard = [];
      inside.addEventListener("unhandledrejection", (event) => { event.preventDefault(); heard.push(said(event.reason)); });
      unhandled.length = 0;
      const t = inside.document.startViewTransition(() => { throw new RangeError("x"); });
      await pause(100);
      return [heard, [...unhandled], t.ready instanceof inside.Promise, t.ready instanceof Promise];
    },
    replaced_with_one_of_an_element: () => replaced("/first", (inside) => inside.getElementById("e").startViewTransition(update()), (t) => t.ready),
    replaced_with_one_of_the_document: () => replaced("/second", (inside) => inside.startViewTransition(update()), (t) => t.ready),
    replaced_in_the_callback: () => {
      let called;
      const until = new Promise((resolve) => (called = resolve));
      return replaced("/third", (inside, loaded) => inside.startViewTransition(async () => { tell("callback"); called(); await loaded; tell("later"); }), () => until);
    },
    hidden: async () => { const inside = await framed(); byId("f").style.display = "none"; follow(inside.startViewTransition(update())); return pause(300); },
  });

  // What stands still between the capture and the end of the callback, and what does not.
  await cases("while_the_callback_runs", {
    frames: async () => {
      let count = 0;
      (function each() { ++count; requestAnimationFrame(each); })();
      let given;
      await document.startViewTransition(async () => { const before = count; await pause(100); given = count - before; }).finished;
      return given;
    },
    timeline: async () => {
      let given;
      await document.startViewTransition(async () => {
        const before = document.timeline.currentTime;
        await pause(100);
        given = document.timeline.currentTime === before;
      }).finished;
      return given;
    },
    animations: async () => {
      const animation = byId("a").animate({ opacity: [0, 1] }, 60000);
      await animation.ready;
      let given;
      await document.startViewTransition(async () => {
        const before = animation.currentTime;
        await pause(100);
        given = animation.currentTime === before;
      }).finished;
      return given;
    },
    observers: async () => {
      let given = 0;
      const seen = new IntersectionObserver(() => ++given);
      const sized = new ResizeObserver(() => ++given);
      const counts = [];
      await document.startViewTransition(async () => {
        seen.observe(byId("a"));
        sized.observe(byId("a"));
        await pause(100);
        counts.push(given);
      }).ready;
      await frames(3);
      return [...counts, given];
    },
    layout: async () => {
      let given;
      await document.startViewTransition(async () => { byId("a").style.height = "70px"; await 0; given = byId("a").offsetHeight; }).finished;
      return given;
    },
    scroll_events: async () => {
      byId("a").style.height = "9000px";
      const counts = [];
      let count = 0;
      const listen = () => ++count;
      addEventListener("scroll", listen);
      await document.startViewTransition(async () => { scrollTo(0, 100); await pause(100); counts.push(count); }).ready;
      await frames(3);
      removeEventListener("scroll", listen);
      return [...counts, count];
    },
  });

  // The end goes by the animations of the pseudo-elements. A timer says after what time it comes.
  const NOTHING_ENDS = false;
  const timed = async (more, time, ends = true, prepare = () => {}) => {
    if (more) byId("a").insertAdjacentHTML("beforebegin", `<style>${more}</style>`);
    const t = document.startViewTransition();
    await t.ready;
    log = [];
    logs = false;
    prepare();
    const finished = t.finished.then(() => tell("finished"));
    await Promise.all([pause(time).then(() => tell(time)), ends && finished]);
  };
  await cases("end", {
    by_default: () => timed("", 180),
    longer: () => timed("::view-transition-group(root) { animation-duration: 0.6s }", 500),
    of_the_old_image: () => timed("::view-transition-old(root) { animation-duration: 0.6s }", 500),
    shorter: () => timed("::view-transition-group(*), ::view-transition-old(*), ::view-transition-new(*) { animation-duration: 0s }", 180),
    delayed: () => timed("::view-transition-new(root) { animation-delay: 0.4s }", 500),
    delayed_before_the_start: () => timed("::view-transition-group(*), ::view-transition-old(*), ::view-transition-new(*) { animation-delay: -10s }", 180),
    repeated: () => timed("::view-transition-new(root) { animation-iteration-count: 3 }", 600),
    without_end: () => timed("::view-transition-new(root) { animation-iteration-count: infinite }", 400, NOTHING_ENDS),
    paused: () => timed("::view-transition-new(root) { animation-play-state: paused }", 400, NOTHING_ENDS),
    no_animation: () => timed("::view-transition-group(*), ::view-transition-old(*), ::view-transition-new(*) { animation: none }", 180),
    of_its_own: () => timed("@keyframes k { to { opacity: 0.5 } } ::view-transition { animation: k 0.6s }", 500),
    of_unknown_keyframes: () => timed("::view-transition-group(*), ::view-transition-old(*), ::view-transition-new(*) { animation: none } ::view-transition-new(root) { animation: unknown 0.6s }", 180),
    hidden: () => timed("::view-transition { display: none }", 180),
    // What skips its contents gives those in it no style, and so no animation.
    a_group_with_hidden_content: () => timed("::view-transition-group(root) { content-visibility: hidden } ::view-transition-new(root) { animation-play-state: paused }", 1000),
    hidden_content: () => timed("::view-transition { content-visibility: hidden } ::view-transition-group(root), ::view-transition-new(root) { animation-play-state: paused }", 1000),
    root_without_a_name: () => timed(":root { view-transition-name: none }", 180),
    of_an_element: () => timed(":root { view-transition-name: none } #a { view-transition-name: a; height: 9px } ::view-transition-group(a) { animation-duration: 0.6s }", 500),
    a_class: () => timed("#a { view-transition-name: a; view-transition-class: c; height: 9px } ::view-transition-group(.c) { animation-duration: 0.6s }", 500),
    // In a task right after a frame it is still there, and it ends before the next frame.
    between_two_frames: async () => {
      byId("a").insertAdjacentHTML("beforebegin", "<style>::view-transition-group(*) { animation-duration: 0s }</style>");
      const t = document.startViewTransition();
      await t.ready;
      log = [];
      logs = false;
      await frame();
      await pause(0);
      tell(document.activeViewTransition === t);
      const next = frame().then(() => tell("next frame"));
      await t.finished;
      tell(document.activeViewTransition === null);
      await next;
    },
    // It goes by the time of the frames, which callbacks that take long do not move on.
    in_slow_frames: async () => {
      byId("a").insertAdjacentHTML("beforebegin", "<style>::view-transition-group(root) { animation-duration: 0.25s }</style>");
      const t = document.startViewTransition();
      await t.ready;
      let first, last, goes_on = true;
      requestAnimationFrame(function slow(now) {
        first ??= now;
        last = now;
        for (const end = performance.now() + 100; performance.now() < end;);
        if (goes_on) requestAnimationFrame(slow);
      });
      await t.finished;
      goes_on = false;
      return [last - first >= 249];
    },
    animated_by_a_script: () => timed("", 500, true, () => root.animate({ opacity: [0, 1] }, { duration: 600, pseudoElement: "::view-transition-new(root)" })),
  }, "");

  // Styles that change once the transition is ready.
  const changed = async (more, changes, time) => {
    let steps;
    await timed(more, time, true, () => { steps = Promise.all(changes.map(([at, name]) => pause(at).then(() => { root.className = name; }))); });
    await steps;
    root.removeAttribute("class");
  };
  await cases("end_after_a_change", {
    shorter: () => changed("::view-transition-new(root) { animation-duration: 3s } .c::view-transition-new(root) { animation-duration: 0.3s }", [[100, "c"]], 1500),
    longer: () => changed("::view-transition-new(root) { animation-duration: 0.6s } .c::view-transition-new(root) { animation-duration: 1.2s }", [[200, "c"]], 900),
    another_animation: () => changed("@keyframes k { to { opacity: 0.5 } } ::view-transition-new(root) { animation-duration: 0.6s } .c::view-transition { animation: k 0.6s }", [[400, "c"]], 800),
    paused_for_a_while: () => changed("::view-transition-new(root) { animation-duration: 0.6s } .c::view-transition-new(root) { animation-play-state: paused }", [[200, "c"], [700, ""]], 900),
    gone: () => changed("::view-transition-new(root) { animation-duration: 3s } .c::view-transition { display: none }", [[100, "c"]], 1500),
    // Contents that are skipped later keep the animations that they have, and those that are skipped first get theirs later.
    content_hidden_as_it_runs: () => changed("::view-transition-new(root) { animation-duration: 0.9s } .c::view-transition-group(root) { content-visibility: hidden }", [[100, "c"]], 600),
    content_hidden_for_a_while: () => changed("::view-transition-group(root) { animation-duration: 0.6s } ::view-transition-new(root) { animation-duration: 0.9s } .c::view-transition-group(root) { content-visibility: hidden }", [[0, "c"], [400, ""]], 1100),
    content_shown: () => changed("::view-transition-group(root) { animation-duration: 0.6s; content-visibility: hidden } ::view-transition-new(root) { animation-duration: 0.9s } .c::view-transition-group(root) { content-visibility: visible }", [[400, "c"]], 1100),
    a_css_transition: () => changed("::view-transition { transition: opacity 0.9s } .c::view-transition { opacity: 0.5 }", [[100, "c"]], 600),
    // In the second frame, which comes late.
    in_a_late_frame: async () => {
      await timed("@keyframes k { to { opacity: 0.5 } } .c::view-transition { animation: k 0.4s }", 250, true, () => {
        for (const end = performance.now() + 300; performance.now() < end;);
        root.className = "c";
      });
      root.removeAttribute("class");
    },
  }, "");

  // Names like those that Chrome gives itself.
  await cases("names_like_chromes", {
    an_animation_that_is_there: () => timed("::view-transition-new(root) { animation: -ua-view-transition-group-anim-root 0.6s }", 500),
    an_animation_that_is_not: () => timed("::view-transition-new(root) { animation: -ua-view-transition-group-anim-x 0.6s infinite }", 500),
    beside_match_element: () => timed(":root { view-transition-name: none } #a { view-transition-name: -ua-auto-0 } #b { view-transition-name: match-element } "
      + "::view-transition-group(*) { animation-duration: 0.6s } ::view-transition-group(-ua-auto-0) { animation-duration: 0.1s }", 500),
  }, "");

  // The size of an element whose content shrinks in the callback of its own transition: before it, twice in the callback,
  // once it is ready and at the end.
  const sizes = async (style, change = async () => {}) => {
    const a = byId("a");
    a.style.cssText = `contain: layout; width: fit-content; ${style}`;
    a.innerHTML = "<div style='width: 120px; height: 40px'></div>";
    const seen = [];
    const look = () => seen.push(`${a.offsetWidth} ${a.offsetHeight}`);
    look();
    const t = a.startViewTransition(async () => { a.firstChild.style.cssText = "width: 10px; height: 10px"; look(); await change(a); look(); });
    await t.ready;
    look();
    t.skipTransition();
    await t.finished;
    look();
    return seen;
  };
  const resized = async (a) => {
    a.style.width = "200px";
    a.style.height = "90px";
    await frames(3);
    a.style.width = "fit-content";
    a.style.height = "";
  };
  const skipsElsewhere = () => byId("b").style.setProperty("content-visibility", "auto");
  await cases("its_own_size", {
    alone: () => sizes(""),
    beside_an_element_with_auto: () => { skipsElsewhere(); return sizes(""); },
    with_an_intrinsic_size: () => sizes("contain-intrinsic-size: 30px 20px"),
    with_a_remembered_one: () => sizes("contain-intrinsic-size: auto 30px"),
    resized_for_some_frames: () => sizes("", resized),
    resized_beside_auto: () => { skipsElsewhere(); return sizes("", resized); },
  });

  // The names, classes and keyframes of the style sheets in shadow trees.
  const shadow = (html, light = "", host = byId("a")) => {
    host.innerHTML = light;
    const inside = host.shadowRoot || host.attachShadow({ mode: "open" });
    inside.innerHTML = html;
    return inside;
  };
  const outer = (rules) => document.body.insertAdjacentHTML("afterbegin", `<style>${rules}</style>`);
  // Which of `names` take part, by the animation that Chrome's own sheet gives each group.
  const named = async (names) => {
    const t = document.startViewTransition();
    t.finished.catch(() => {});
    try { await t.ready; } catch (error) { return said(error); }
    const given = names.filter((name) => getComputedStyle(root, `::view-transition-group(${name})`).animationName !== "none");
    t.skipTransition();
    return given;
  };
  const LONG = "animation-duration: 0.6s";
  const NO_ROOT = ":root { view-transition-name: none }";
  // The transition of an element in the shadow tree of #a.
  const inside = async (rules, time) => {
    const t = shadow(`<style>#s { contain: layout } ${rules}</style><div id=s><p>t</p></div>`).getElementById("s").startViewTransition();
    await t.ready;
    log = [];
    logs = false;
    await Promise.all([pause(time).then(() => tell(time)), t.finished.then(() => tell("finished"))]);
  };
  await cases("trees", {
    a_name_inside: () => { shadow("<style>p { view-transition-name: n }</style><p>t</p>"); return named(["root", "n"]); },
    parts_with_names_inside: () => {
      for (const id of ["a", "b"]) shadow("<style>p { view-transition-name: n }</style><p part=x>t</p>", "", byId(id));
      return named(["root", "n"]);
    },
    a_part_named_outside: () => {
      outer("::part(x) { view-transition-name: o }");
      shadow("<style>p { view-transition-name: n }</style><p part=x>t</p>");
      return named(["root", "n", "o"]);
    },
    a_host: () => { shadow("<style>:host { view-transition-name: h; display: block }</style>t"); return named(["root", "h"]); },
    a_slotted_one: () => { shadow("<style>::slotted(p) { view-transition-name: s }</style><slot></slot>", "<p>t</p>"); return named(["root", "s"]); },
    a_pseudo_element: () => { outer("#a::before { content: 't'; display: block; view-transition-name: b }"); return named(["root", "b"]); },
    an_attribute_inside: () => { shadow("<p style='view-transition-name: n'>t</p>"); return named(["root", "n"]); },
    match_element_inside: () => { shadow("<style>p { view-transition-name: match-element }</style><p>t</p>"); return timed(`${NO_ROOT} ::view-transition-group(*) { ${LONG} }`, 400); },
    a_class_inside: () => {
      shadow("<style>p { view-transition-class: c }</style><p part=x>t</p>");
      return timed(`${NO_ROOT} ::part(x) { view-transition-name: o } ::view-transition-group(.c) { ${LONG} }`, 400);
    },
    an_element_inside: () => inside(`p { view-transition-name: n } #s::view-transition-group(n) { ${LONG} }`, 400),
    an_element_inside_with_match_element: () => inside(`p { view-transition-name: match-element } #s::view-transition-group(*) { ${LONG} } #s::view-transition-group(root) { animation-duration: 0.1s }`, 400),
    keyframes_inside: () => inside(`@keyframes k { to { opacity: 0.5 } } #s::view-transition { animation: k 0.6s }`, 400),
  }, "");

  const awaited = async (wait, time = 300) => {
    const t = document.startViewTransition(update());
    const all = follow(t);
    await t.ready;
    wait(t);
    const timer = setTimeout(() => tell("timer"), time - 100);
    await all;
    // One that a short transition didn't wait for would tell the next case.
    clearTimeout(timer);
  };
  await cases("wait_until", {
    a_timer: () => awaited((t) => t.waitUntil(pause(300))),
    two: () => awaited((t) => { t.waitUntil(pause(300)); t.waitUntil(pause(50)); }),
    one_that_rejects: () => awaited((t) => t.waitUntil(pause(300).then(() => Promise.reject(1)))),
    a_value: () => awaited((t) => t.waitUntil(1), 200),
    before_the_callback: async () => {
      const t = document.startViewTransition(update());
      const all = follow(t);
      t.waitUntil(pause(400));
      setTimeout(() => tell("timer"), 250);
      await all;
    },
    then_skipped: async () => {
      const t = document.startViewTransition(update());
      const all = follow(t);
      t.waitUntil(never);
      await t.ready;
      t.skipTransition();
      await all;
    },
  });

  // Whether an element with a name is in a box, far below the window, that skips its contents.
  const far = async (style) => {
    byId("a").style.height = "3000px";
    byId("b").innerHTML = "<p id=p tabindex=0 style='view-transition-name: p'>t</p>";
    byId("b").style.cssText = style;
    await frames(3);
  };
  const isSkipped = () => !byId("p").checkVisibility({ contentVisibilityAuto: true });
  await cases("in_a_box_that_skips", {
    the_focus_goes_in_the_callback: async () => {
      await far("content-visibility: auto");
      const at = [isSkipped()];
      byId("p").focus({ preventScroll: true });
      await frames(3);
      at.push(isSkipped());
      const t = document.startViewTransition(async () => {
        at.push(isSkipped());
        byId("p").blur();
        at.push(isSkipped());
        await pause(50);
        at.push(isSkipped());
      });
      await t.ready;
      at.push(isSkipped());
      await t.finished;
      await frames(3);
      return [...at, isSkipped()];
    },
    from_when_it_is_ready: async () => {
      await far("");
      byId("a").insertAdjacentHTML("beforebegin", "<style>::view-transition-group(p) { animation-play-state: paused }</style>");
      const t = document.startViewTransition();
      await t.ready;
      const at = [isSkipped()];
      byId("b").style.contentVisibility = "auto";
      await frames(4);
      at.push(isSkipped());
      t.skipTransition();
      await t.finished;
      await frames(4);
      return [...at, isSkipped()];
    },
  });

  const hits = async (rules) => {
    byId("a").insertAdjacentHTML("beforebegin", `<style>${rules} ::view-transition-group(*) { animation-duration: 3s }</style>`);
    byId("a").style.cssText = "view-transition-name: a; height: 50px";
    const at = [];
    const look = () => { const hit = document.elementFromPoint(20, 20); at.push(hit && (hit.id || hit.localName)); };
    look();
    const t = document.startViewTransition(look);
    await t.ready;
    await frames(2);
    look();
    t.skipTransition();
    await t.finished;
    look();
    return at;
  };
  const attempt = (run) => { try { return String(run()); } catch (error) { return said(error); } };
  await cases("members", {
    itself: async () => {
      let inside;
      const t = document.startViewTransition(function (...given) { inside = [this === undefined || this === window, given.length]; });
      const value = [Object.prototype.toString.call(t), t.ready === t.ready, t.finished === t.finished, t.updateCallbackDone === t.updateCallbackDone, t.transitionRoot === root, t.types === t.types];
      await t.finished;
      return [...value, ...inside, attempt(() => new ViewTransition())];
    },
    active: async () => {
      const at = [document.activeViewTransition];
      const t = document.startViewTransition(() => at.push(document.activeViewTransition === t));
      at.push(document.activeViewTransition === t, root.activeViewTransition === t, byId("a").activeViewTransition);
      await t.ready;
      at.push(document.activeViewTransition === t);
      await t.finished;
      at.push(document.activeViewTransition);
      return at;
    },
    active_of_an_element: async () => {
      byId("a").style.contain = "layout";
      const t = byId("a").startViewTransition();
      const at = [document.activeViewTransition, byId("a").activeViewTransition === t, t.transitionRoot === byId("a")];
      await t.finished;
      return [...at, byId("a").activeViewTransition];
    },
    active_once_skipped: async () => { const t = document.startViewTransition(); t.skipTransition(); follow(t); return [document.activeViewTransition]; },
    selectors: async () => {
      const matches = () => [":active-view-transition", ":active-view-transition-type(x)", ":active-view-transition-type(y, z)"].map((each) => +root.matches(each)).join("");
      const at = [matches()];
      const t = document.startViewTransition({ update: () => { at.push(matches()); }, types: ["x"] });
      at.push(matches());
      await t.ready;
      at.push(matches());
      t.types.add("z");
      at.push(matches());
      t.types.delete("x");
      at.push(matches());
      t.types.clear();
      at.push(matches());
      await t.finished;
      at.push(matches());
      return at;
    },
    types: async () => {
      const t = document.startViewTransition({ types: ["x", "y", "x"] });
      const of = () => [...t.types].join(" ");
      const at = [of(), t.types.size, t.types.has("y"), t.types.add("w") === t.types, of(), t.types.delete("q"), t.types.delete("x"), of(), Object.prototype.toString.call(t.types)];
      t.skipTransition();
      follow(t);
      t.types.add("later");
      return [...at, of(), document.startViewTransition().types.size, attempt(() => t.types.add("none")), attempt(() => t.types.add("-ua-x")), of()];
    },
    arguments: () => [
      attempt(() => document.startViewTransition("x")), attempt(() => document.startViewTransition(1)), attempt(() => document.startViewTransition({ update: 1 })),
      attempt(() => document.startViewTransition({ types: 1 })), attempt(() => document.startViewTransition({ types: null })), attempt(() => document.startViewTransition(undefined)), attempt(() => document.startViewTransition({})),
    ],
    animations: async () => {
      const t = document.startViewTransition();
      const at = [document.getAnimations().length];
      await t.ready;
      at.push(document.getAnimations().map((each) => `${each.effect.pseudoElement} ${each.animationName}`).sort());
      return at;
    },
    styles: async () => {
      const width = (pseudo) => getComputedStyle(root, pseudo).width;
      const t = document.startViewTransition();
      const at = [width("::view-transition-group(root)")];
      await t.ready;
      return [...at, width("::view-transition-group(root)") === `${innerWidth}px`, width("::view-transition-group(n)")];
    },
    isolation: async () => {
      byId("a").style.cssText = "view-transition-name: a; height: 9px";
      const of = (name) => getComputedStyle(root, `::view-transition-image-pair(${name})`).isolation;
      const at = [];
      const t = document.startViewTransition(() => { at.push(of("root"), of("a")); byId("a").style.viewTransitionName = "none"; });
      await t.ready;
      await frames(2);
      return [...at, of("root"), of("a")];
    },
    blending: async () => {
      byId("a").style.cssText = "view-transition-name: a; height: 9px";
      const t = document.startViewTransition(() => { byId("a").style.viewTransitionName = "none"; });
      await t.ready;
      await frames(2);
      return ["old(root)", "new(root)", "old(a)"].map((of) => getComputedStyle(root, `::view-transition-${of}`).mixBlendMode);
    },
    // What is at a point of an element with a name: before, in the callback, once it is ready and at the end.
    hit_tests: () => hits(""),
    hit_tests_that_go_through: () => hits(":root { view-transition-name: none } ::view-transition { pointer-events: none }"),
    // Of promises that nobody asked for.
    unhandled: async () => {
      const at = [];
      const given = async (run) => { unhandled.length = 0; run(); await pause(80); at.push([...unhandled]); };
      await given(() => document.startViewTransition().skipTransition());
      await given(() => document.startViewTransition(() => { throw new RangeError("x"); }));
      await given(() => { const t = document.startViewTransition(() => { throw new RangeError("x"); }); t.skipTransition(); });
      await given(() => { document.startViewTransition(); document.startViewTransition(); });
      return at;
    },
  });
  document.body.innerHTML = "";
  return JSON.stringify(results);
})()
