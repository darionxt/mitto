// Where a navigation leaves the viewport, which tests/test_page_navigation_scrolling.py runs in a Page that a Session
// opened at an empty page, and compares with what Chrome 157 gave for the same script and the same documents, in
// tests/data/navigation_scroll_cases.json: a URL's fragment in a new document, after a redirect and within a document,
// what a traversal of the session history and a reload restore, and what the Navigation API's intercept() scrolls. Its
// value is a promise of the record as JSON, each case's value or error by name. Each case has a frame of its own, 300
// by 150, at tests/data/navigation_scroll_page.html, whose trace says what its events and its first frames found.

(async () => {
  const cases = {};
  const DOCUMENT = "/document";
  const frames = async (count) => {
    for (let i = 0; i < count; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
  };
  const loaded = (frame) => new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
  const at = (w) => `${w.scrollX},${w.scrollY}`;
  // Where the scroll events fall between the others is a matter of time, so they are apart.
  const isScroll = (line) => line.startsWith("scroll");
  const apart = (trace) => ({ lines: trace.filter((line) => !isScroll(line)), scrolls: trace.filter(isScroll) });
  // What the document of `frame` noted, once its first frames have ended. Whether a frame comes before the load event
  // is a matter of time too, and so is how often the scroll events of a document that nothing holds back come.
  const traced = async (frame, whole = false) => {
    const trace = frame.contentWindow.eval("trace");
    while (!trace.includes("done")) await frames(1);
    await frames(3);
    const { lines, scrolls } = apart(trace.filter((line) => line !== "done"));
    lines.push(`end ${at(frame.contentWindow)}`);
    return whole ? { lines, scrolls } : { lines, scrolled: scrolls.length > 0 };
  };
  // Where a smooth scroll ends, and whether it took more than a few frames.
  const smooth = async (frame) => {
    const trace = frame.contentWindow.eval("trace");
    while (!trace.some((line) => line.startsWith("scrollend"))) await frames(1);
    return [trace.filter((line) => line.startsWith("scroll ")).length > 5, at(frame.contentWindow)];
  };
  const open = async (url, options = {}, style = "") => {
    const frame = document.createElement("iframe");
    frame.style.cssText = `border: 0; width: 300px; height: 150px; ${style}`;
    frame.name = JSON.stringify(options);
    frame.src = url;
    document.body.append(frame);
    await loaded(frame);
    return frame;
  };
  const run = async (name, f) => {
    try {
      cases[name] = await f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    for (const frame of document.querySelectorAll("iframe")) frame.remove();
    document.body.replaceChildren();
    scrollTo(0, 0);
    await frames(2);
  };
  const opened = (url, options, style) => async () => traced(await open(url, options, style));
  // The server holds a script of each document that loads slowly until the case asks it to let go, so that the document
  // has its frames before its load event on a slow machine too.
  let waits = 0;
  const release = (number, type) => fetch(`/release?${number}-${type}`);

  // A new document with a fragment.

  // The page has `overflow-anchor: none`, so that only the cases that ask for it show what scroll anchoring does.
  const ANCHORS = "overflow-anchor: auto";
  const NEW = {
    "without a fragment": ["", {}],
    "an element": ["#target", {}],
    "an element, read by the events": ["#target", { reads: true }],
    "a named anchor": ["#named", {}],
    "nothing": ["#nothing", {}],
    "top": ["#top", {}],
    "content above it during parsing": ["#target", { above: "parsing" }],
    "content above it at DOMContentLoaded": ["#target", { above: "DOMContentLoaded" }],
    "content above it at load": ["#target", { above: "load" }],
    "content above it at load, read by the events": ["#target", { above: "load", reads: true }],
    "content above it at pageshow": ["#target", { above: "pageshow" }],
    "content above it in the first frame": ["#target", { above: "frame 1" }],
    "content above it in the second frame": ["#target", { above: "frame 2" }],
    "content above it in the second frame, with scroll anchoring": ["#target", { above: "frame 2", style: ANCHORS }],
    "a scroll at DOMContentLoaded": ["#target", { scroll: "DOMContentLoaded" }],
    "a scroll at load": ["#target", { scroll: "load" }],
    "a scroll at DOMContentLoaded and content above": ["#target", { scroll: "DOMContentLoaded", above: "load" }],
    "nothing below it until load": ["#target", { grow: "load" }],
    "nothing below it until the first frame": ["#target", { grow: "frame 1" }],
    "nothing below it until the second frame": ["#target", { grow: "frame 2" }],
    "a scroll padding": ["#target", { style: "scroll-padding-top: 30px" }],
    "manual restoration": ["#target", { restoration: "manual" }],
  };
  for (const [name, [fragment, options]] of Object.entries(NEW)) {
    await run(`new document: ${name}`, opened(DOCUMENT + fragment, options));
  }
  await run("new document: a smooth viewport", async () =>
    smooth(await open(`${DOCUMENT}#target`, { style: "scroll-behavior: smooth" })));
  // The document waits for a script that the server holds, with frames while it loads.
  const above = (w) => { w.document.getElementById("above").style.height = "500px"; };
  for (const [name, change] of Object.entries({
    "nothing changes": () => {},
    "content above it": above,
    "a scroll": (w) => w.scrollTo(0, 70),
    "a scroll and content above it": (w) => { w.scrollTo(0, 70); above(w); },
  })) {
    await run(`document that loads slowly: ${name}`, async () => {
      const frame = document.createElement("iframe");
      frame.style.cssText = "border: 0; width: 300px; height: 150px";
      frame.name = JSON.stringify({ waits: ++waits });
      frame.src = `${DOCUMENT}#target`;
      document.body.append(frame);
      const load = loaded(frame);
      while (frame.contentDocument.readyState !== "interactive" || frame.contentWindow.location.pathname !== DOCUMENT) {
        await frames(1);
      }
      await frames(4);
      const offsets = [at(frame.contentWindow)];
      change(frame.contentWindow);
      await frames(4);
      offsets.push(at(frame.contentWindow), frame.contentDocument.readyState);
      await release(waits, "navigate");
      await load;
      return { offsets, ...await traced(frame, true) };
    });
  }
  await run("redirect to a fragment", opened("/redirect-to-target", {}));
  await run("redirect that keeps the fragment", opened("/redirect#target", {}));
  await run("redirect with a fragment for another", opened("/redirect-to-target#named", {}));
  await run("focus of the target", async () => {
    const frame = await open(`${DOCUMENT}#target`);
    await traced(frame);
    return [frame.contentDocument.activeElement.id, frame.contentDocument.hasFocus(), document.activeElement.tagName];
  });
  await run("frame without a box until later", async () => {
    const frame = await open(`${DOCUMENT}#target`, {}, "display: none");
    await frames(3);
    const hidden = at(frame.contentWindow);
    frame.style.display = "";
    await frames(3);
    return [hidden, at(frame.contentWindow)];
  });
  for (const [name, origin] of [["same origin", ""], ["another origin", location.origin.replace("127.0.0.1", "localhost")]]) {
    for (const [what, fragment] of [["an element that takes the focus", "target"], ["another", "named"]]) {
      await run(`frame that does not show, of ${name}: ${what}`, async () => {
        document.body.innerHTML = "<div style='height: 5000px'></div>";
        await open(`${origin}${DOCUMENT}#${fragment}`, {}, "display: block");
        await frames(5);
        await new Promise((resolve) => setTimeout(resolve, 200));
        return scrollY > 0;
      });
    }
  }

  // Within a document.

  const within = (f, options) => async () => {
    const frame = await open(DOCUMENT, options);
    await traced(frame);
    const w = frame.contentWindow;
    const trace = w.eval("trace");
    trace.length = 0;
    const values = await f(w, async () => { await frames(4); await new Promise((resolve) => setTimeout(resolve, 0)); });
    return { values, ...apart(trace) };
  };
  const traversed = (w) => new Promise((resolve) => w.addEventListener("popstate", () => setTimeout(resolve, 0), { once: true }));
  await run("within: location.hash", within(async (w, settled) => {
    w.location.hash = "target";
    const values = [at(w)];
    await settled();
    values.push(at(w));
    w.scrollTo(0, 5);
    w.location.hash = "target";
    values.push(at(w));
    w.location.hash = "nothing";
    values.push(at(w));
    w.location.hash = "";
    values.push(at(w));
    await settled();
    return [...values, at(w)];
  }, { reads: true }));
  await run("within: a link, without a read", within(async (w, settled) => {
    const link = w.document.body.appendChild(Object.assign(w.document.createElement("a"), { href: "#target" }));
    link.click();
    await settled();
    return [at(w), w.document.activeElement.id];
  }));
  await run("within: content above it afterwards", within(async (w, settled) => {
    w.location.hash = "target";
    w.document.getElementById("above").style.height = "500px";
    const values = [at(w)];
    await settled();
    w.document.getElementById("above").style.height = "700px";
    await settled();
    return [...values, at(w)];
  }));
  await run("within: a smooth viewport", async () => {
    const frame = await open(DOCUMENT, { style: "scroll-behavior: smooth" });
    await traced(frame);
    frame.contentWindow.location.hash = "target";
    return [at(frame.contentWindow), ...await smooth(frame)];
  });
  await run("within: pushState and replaceState", within(async (w, settled) => {
    w.scrollTo(0, 40);
    w.history.pushState(1, "", "#target");
    w.history.replaceState(2, "", "#named");
    await settled();
    return at(w);
  }));
  for (const restoration of ["auto", "manual"]) {
    await run(`within: back and forward, ${restoration}`, within(async (w, settled) => {
      w.history.scrollRestoration = restoration;
      w.scrollTo(0, 40);
      w.location.hash = "target";
      w.scrollTo(0, 1200);
      w.history.pushState(1, "", "?pushed");
      w.scrollTo(0, 80);
      await settled();
      const values = [];
      for (const delta of [-1, -1, 1, 1]) {
        const event = traversed(w);
        w.history.go(delta);
        await event;
        values.push(at(w));
        await settled();
        values.push(at(w));
      }
      return values;
    }, { reads: true }));
  }

  // Back to a document, and a reload.

  // Goes to the document of `frame` again, up to its load event.
  const again = async (frame, options, type, go) => {
    const old = frame.contentDocument;
    const load = loaded(frame);
    go();
    if (options.waits) {
      const trace = () => frame.contentWindow.eval("typeof trace === 'undefined' ? [] : trace");
      const scrolled = () => frame.contentDocument !== old && trace().some((line) => line.startsWith("scrollend"));
      // Without a frame that the case asks for, as the document asks for the one that scrolls it.
      for (let i = 0; i < 1000 && !scrolled(); ++i) await new Promise((resolve) => setTimeout(resolve, 10));
      await frames(8);
      await release(options.waits, type);
    }
    await load;
  };
  const back = (fragment, options, f = () => {}, read = traced) => async () => {
    if (options.waits) release(options.waits, "navigate");
    const frame = await open(DOCUMENT + fragment, options);
    await traced(frame);
    frame.contentWindow.scrollTo(0, 1500);
    await f(frame.contentWindow);
    await frames(3);
    const load = loaded(frame);
    frame.contentWindow.location.href = "/";
    await load;
    await frames(2);
    await again(frame, options, "back_forward", () => history.back());
    return read(frame);
  };
  const reload = (fragment, options, f = () => {}, read = traced) => async () => {
    if (options.waits) release(options.waits, "navigate");
    const frame = await open(DOCUMENT + fragment, options);
    await traced(frame);
    frame.contentWindow.scrollTo(0, 1500);
    await f(frame.contentWindow);
    await frames(3);
    await again(frame, options, "reload", () => frame.contentWindow.location.reload());
    return read(frame);
  };
  // Has the document's next load find more above everything, by the options that the frame's name keeps.
  const growsAbove = (w) => { w.name = JSON.stringify({ above: "parsing", style: ANCHORS }); };
  for (const [kind, go] of Object.entries({ back, reload })) {
    const whole = (frame) => traced(frame, true);
    for (const [name, [fragment, options, f, read]] of Object.entries({
      "to an offset": ["", {}],
      "to an offset, read by the events": ["", { reads: true }],
      "to the start": ["", { reads: true }, (w) => w.scrollTo(0, 0)],
      "to an offset with a fragment": ["#target", {}],
      "to an offset with a fragment, read by the events": ["#target", { reads: true }],
      "to the start with a fragment": ["#target", {}, (w) => w.scrollTo(0, 0)],
      "a page that grows at load": ["", { grow: "load" }],
      "a page that grows at load, read by the events": ["", { grow: "load", reads: true }],
      "a page that grows in the first frame": ["", { grow: "frame 1" }],
      "a page that grows in the second frame": ["", { grow: "frame 2" }],
      "a page that has grown above": ["", { style: ANCHORS }, growsAbove],
      "a page that has grown above, with a fragment": ["#target", { style: ANCHORS }, growsAbove],
      "a page that scrolls at DOMContentLoaded": ["", { scroll: "DOMContentLoaded" }],
      "a page that scrolls at load": ["", { scroll: "load" }],
      "manual": ["", {}, (w) => { w.history.scrollRestoration = "manual"; }],
      "manual with a fragment": ["#target", {}, (w) => { w.history.scrollRestoration = "manual"; }],
      "a smooth viewport":
        ["", { style: "scroll-behavior: smooth" }, (w) => w.scrollTo({ top: 1500, behavior: "instant" }), smooth],
      "a document that loads slowly": ["", { waits: ++waits }, undefined, whole],
      "a document that loads slowly, with a fragment": ["#target", { waits: ++waits }, undefined, whole],
    })) {
      await run(`${kind}: ${name}`, go(fragment, options, f, read));
    }
  }

  // Intercepted navigations.

  const intercepted = (init, f = async () => {}) => within(async (w, settled) => {
    w.scrollTo(0, 40);
    const values = [];
    const done = Promise.withResolvers();
    w.navigation.addEventListener("navigate", (event) => event.intercept({
      ...init,
      handler: async () => {
        values.push(`handler ${at(w)}`);
        await f(event, w, values);
        await done.promise;
      },
    }), { once: true });
    w.navigation.addEventListener("navigatesuccess", () => values.push(`success ${at(w)}`), { once: true });
    const { finished } = w.navigation.navigate("?intercepted#target");
    await settled();
    values.push(`before ${at(w)}`);
    done.resolve();
    await finished;
    await settled();
    return [...values, `after ${at(w)}`];
  });
  await run("intercept: scrolls after it", intercepted({}));
  await run("intercept: after-transition", intercepted({ scroll: "after-transition" }));
  await run("intercept: manual", intercepted({ scroll: "manual" }));
  await run("intercept: a scroll() in the handler", intercepted({}, async (event, w, values) => {
    event.scroll();
    values.push(`scroll() ${at(w)}`);
    w.scrollTo(0, 60);
  }));
  await run("intercept: a manual one's scroll()", intercepted({ scroll: "manual" }, async (event, w, values) => {
    event.scroll();
    values.push(`scroll() ${at(w)}`);
  }));
  for (const scroll of ["after-transition", "manual"]) {
    await run(`intercept: a traversal, ${scroll}`, within(async (w, settled) => {
      w.scrollTo(0, 1500);
      w.history.pushState(1, "", "?pushed");
      w.scrollTo(0, 80);
      await settled();
      const values = [];
      w.navigation.addEventListener("navigate", (event) => event.intercept({
        scroll,
        handler: async () => { await frames(2); values.push(`handler ${at(w)}`); },
      }), { once: true });
      await w.navigation.back().finished;
      values.push(`finished ${at(w)}`);
      await settled();
      return [...values, `after ${at(w)}`];
    }));
  }

  return JSON.stringify(cases);
})()
