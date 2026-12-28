// What queries for the scroll-state() of a container find, in a Page that a Session opened at an empty page, which
// tests/test_page_scrolling.py runs and compares with what Chrome 157 gave for the same script on the same page, in
// tests/data/scroll_state_cases.json: whether the container is stuck, snapped, scrollable or scrolled, along which axes
// and in which writing modes, and when the styles of what is in it follow. Its value is a promise of the record as
// JSON, each case's value or error by name. No case depends on a font, on scrollbars or on how large the window is, and
// every length is a whole number of pixels at the scales of the display that the record has.

(async () => {
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = await f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
  };
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const task = () => new Promise((resolve) => setTimeout(resolve, 0));
  // Until a frame that begins from now on is over, with its layout.
  const wholeFrame = async () => {
    await frame();
    await task();
  };

  const EDGES = ["top", "left", "bottom", "right", "block-start", "inline-start", "block-end", "inline-end"];
  const VALUES = {
    stuck: ["none", ...EDGES],
    snapped: ["none", "x", "y", "block", "inline", "both"],
    scrollable: ["none", ...EDGES, "x", "y", "block", "inline"],
    scrolled: ["none", ...EDGES, "x", "y", "block", "inline"],
  };
  // Each em asks for all of them, of the nearest .c around it.
  const RULES = Object.entries(VALUES).map(([feature, values]) =>
    `@container scroll-state(${feature}) { em { --${feature}-any: 1 } }` + values.map((value) =>
      `@container scroll-state(${feature}: ${value}) { em { --${feature}-${value}: 1 } }`).join("")).join("");
  const CSS = `.c { container-type: scroll-state } ${RULES}`;
  document.head.append(Object.assign(document.createElement("style"), { textContent: CSS }));
  // Those that hold for the em, such as "any top y".
  const read = (em, feature) => {
    const style = getComputedStyle(em);
    return ["any", ...VALUES[feature]].filter((value) => style.getPropertyValue(`--${feature}-${value}`)).join(" ");
  };

  // Runs `f` with `markup` in the document until it ends, once a frame has shown it.
  const holding = async (markup, f, { shown = true } = {}) => {
    const root = document.createElement("div");
    root.innerHTML = markup;
    document.body.append(root);
    if (shown) await wholeFrame();
    try {
      return await f((id) => root.querySelector(`#${id}`), root);
    } finally {
      root.remove();
    }
  };
  // The value of `f` for each name and what it stands for, one after the other.
  const entriesOf = async (entries, f) => {
    const values = {};
    for (const [name, entry] of Object.entries(entries)) values[name] = await f(entry, name);
    return values;
  };

  const S = "overflow: hidden; width: 100px; height: 100px";
  const WIDE = "<div id=wide style='width: 300px; height: 300px'></div>";
  const MODES = {
    "horizontal-tb": "",
    "horizontal-tb, rtl": "direction: rtl",
    "vertical-rl": "writing-mode: vertical-rl",
    "vertical-lr": "writing-mode: vertical-lr",
    "vertical-lr, rtl": "writing-mode: vertical-lr; direction: rtl",
    "sideways-lr": "writing-mode: sideways-lr",
  };

  // A box of 20 by 20 at 40, 40 in a content that leaves it room on every side.
  const sticky = (style) => `<div id=s style="${S}"><div style="width: 300px; height: 300px; font-size: 0">
    <div style="height: 40px"></div><i style="display: inline-block; width: 40px"></i><div class=c
    style="display: inline-block; vertical-align: top; position: sticky; width: 20px; height: 20px; ${style}">
    <em></em></div></div></div>`;
  await run("the edge that it is stuck at", () =>
    entriesOf({
      "top": ["top: 0", 0, 60],
      "top, not yet": ["top: 0", 0, 40],
      "left": ["left: 0", 60, 0],
      "bottom": ["bottom: 60px", 0, 0],
      "right": ["right: 60px", 0, 0],
      "two of them": ["top: 0; right: 60px", 0, 60],
      "not sticky": ["position: relative; top: 4px", 0, 60],
    }, ([style, left, top]) =>
      holding(sticky(style), async ($, root) => {
        $("s").scrollTo(left, top);
        await wholeFrame();
        return read(root.querySelector("em"), "stuck");
      })));

  await run("stuck in a writing mode", () =>
    entriesOf(MODES, (style) =>
      holding(sticky(`top: 0; ${style}`), async ($, root) => {
        $("s").scrollTo(0, 60);
        await wholeFrame();
        return read(root.querySelector("em"), "stuck");
      })));

  const scroller = (style = "", content = WIDE) => `<div id=s class=c style="${S}; ${style}"><em></em>${content}</div>`;
  await run("where there is more to scroll to", () =>
    entriesOf({
      "at the start": ["", 0, 0],
      "in between": ["", 60, 60],
      "at the end": ["", 200, 200],
      "along one axis": ["", 200, 60],
      "overflow: auto": ["overflow: auto; scrollbar-width: none", 0, 60],
      "overflow: clip": ["overflow: clip", 0, 0],
      "overflow: visible": ["overflow: visible", 0, 0],
      "content that fits": ["width: 300px; height: 300px", 0, 0],
    }, ([style, left, top]) =>
      holding(scroller(style), async ($, root) => {
        $("s").scrollTo(left, top);
        await wholeFrame();
        return read(root.querySelector("em"), "scrollable");
      })));

  await run("scrollable in a writing mode", () =>
    entriesOf(MODES, (style) =>
      holding(scroller(style), async ($, root) => read(root.querySelector("em"), "scrollable"))));

  const scrolls = {
    "scrollBy(0, 60)": (s) => s.scrollBy(0, 60),
    "scrollBy(60, 0)": (s) => s.scrollBy(60, 0),
    "scrollTo(0, 0)": (s) => s.scrollTo(0, 0),
    "scrollBy(20, 20)": (s) => s.scrollBy(20, 20),
    "scrollBy(0, -20)": (s) => s.scrollBy(0, -20),
    "scrollBy(0, 0)": (s) => s.scrollBy(0, 0),
    "scrollTop = 100": (s) => { s.scrollTop = 100; },
    "scrollBy(-60, 500)": (s) => s.scrollBy(-60, 500),
    "scrollBy(0, 4) at the end": (s) => s.scrollBy(0, 4),
    "scrollIntoView()": (s) => s.querySelector("#wide").scrollIntoView(),
    "a smooth scrollBy(40, 0)": (s) => new Promise((resolve) => {
      s.addEventListener("scrollend", resolve, { once: true });
      s.scrollBy({ left: 40, behavior: "smooth" });
    }),
    "a smooth scrollTo(0, 60)": (s) => new Promise((resolve) => {
      s.addEventListener("scrollend", resolve, { once: true });
      s.scrollTo({ left: 0, top: 60, behavior: "smooth" });
    }),
  };
  await run("where the last scrolls went", () =>
    holding(scroller(), async ($, root) => {
      const values = { "at first": read(root.querySelector("em"), "scrolled") };
      return Object.assign(values, await entriesOf(scrolls, async (scroll) => {
        await scroll($("s"));
        await wholeFrame();
        return read(root.querySelector("em"), "scrolled");
      }));
    }));

  await run("scrolled in a writing mode", () =>
    entriesOf(MODES, (style) =>
      holding(scroller(style), async ($, root) => {
        // Each has its start at another corner.
        $("s").scrollBy(-20, -20);
        $("s").scrollBy(20, 20);
        await wholeFrame();
        return read(root.querySelector("em"), "scrolled");
      })));

  // Three areas of 100 by 100: `b` to the right of `a`, `c` below it.
  const area = (id, left, top, style = "") => `<div id=${id} class=c style="position: absolute; left: ${left}px;
    top: ${top}px; width: 100px; height: 100px; scroll-snap-align: start; ${style}"><em></em></div>`;
  const areas = (type, style = "") => `<div id=s style="${S}; position: relative; scroll-snap-type: ${type}">
    ${area("a", 0, 0, style)}${area("b", 100, 0, style)}${area("c", 0, 100, style)}</div>`;
  const snapped = ($, ids) => [...ids].map((id) => `${id}: ${read($(id).querySelector("em"), "snapped")}`).join("; ");
  await run("what a scroller is snapped to", () =>
    entriesOf({ "both": "both mandatory", "x": "x mandatory", "y": "y mandatory", "none": "none" }, (type) =>
      holding(areas(type), async ($) => {
        const values = [snapped($, "abc")];
        for (const [left, top] of [[100, 0], [0, 100], [0, 0]]) {
          $("s").scrollTo(left, top);
          await wholeFrame();
          values.push(snapped($, "abc"));
        }
        $("s").style.scrollSnapType = "none";
        await wholeFrame();
        return [...values, snapped($, "abc")];
      })));

  await run("snapped to by the first scroll", () =>
    holding(`<div id=s style="${S}; position: relative; scroll-snap-type: y proximity">${area("c", 0, 200)}</div>`,
      async ($) => {
        const values = [snapped($, "c")];
        $("s").scrollTo(0, 200);
        values.push(snapped($, "c"));
        await wholeFrame();
        return [...values, snapped($, "c")];
      }));

  await run("snapped in a writing mode", () =>
    entriesOf(MODES, (style) =>
      holding(areas("y mandatory", style), async ($) => snapped($, "a"))));

  await run("when a script sees it", () =>
    holding(sticky("top: 0") + "<div id=sized style='width: 20px; height: 20px'></div>", async ($, root) => {
      const now = () => read(root.querySelector("em"), "stuck");
      const values = { "at first": now() };
      const heard = new Promise((resolve) => {
        $("s").addEventListener("scroll", () => resolve(now()), { once: true });
      });
      $("s").scrollTo(0, 60);
      values["right after the scroll"] = now();
      $("sized").style.height = "40px";
      values["after another layout"] = `${$("sized").offsetHeight} ${now()}`;
      const next = frame().then(() => now());
      const observed = new Promise((resolve) => {
        const observer = new ResizeObserver(() => {
          resolve(now());
          observer.disconnect();
        });
        observer.observe($("sized"));
      });
      values["in the scroll event"] = await heard;
      values["in the frame's callback"] = await next;
      values["in a resize observer"] = await observed;
      await task();
      values["after the frame"] = now();
      return values;
    }));

  await run("before the first frame", () =>
    holding(scroller(), async ($, root) => {
      const now = () => ["scrollable", "scrolled"].map((feature) => read(root.querySelector("em"), feature)).join(", ");
      const values = [now()];
      $("s").scrollBy(0, 60);
      values.push(now(), `${$("s").scrollTop} ${now()}`);
      await wholeFrame();
      return [...values, now()];
    }, { shown: false }));

  await run("an answer that changes what it is about", () =>
    holding(`<style>#in { height: 200px } @container scroll-state(scrollable) { #in { height: 60px } }</style>
      <div id=s class=c style="${S}"><div id=in></div></div>`, async ($) => {
      const values = [$("in").offsetHeight];
      for (let i = 0; i < 5; ++i) {
        await wholeFrame();
        values.push(`${$("in").offsetHeight} ${$("in").offsetHeight}`);
      }
      return values;
    }));

  // What the first container's answer makes of the second one is seen a frame later.
  await run("a container in another", () =>
    holding(`<style>@container one scroll-state(scrolled) { #two { height: 60px } }</style>
      <div id=one class=c style="${S}; container-name: one"><div id=two class=c style="overflow: hidden; width: 60px">
      <em></em><div style="width: 60px; height: 100px"></div></div>${WIDE}</div>`, async ($, root) => {
      const now = () => `${$("two").offsetHeight}: ${read(root.querySelector("em"), "scrollable")}`;
      const values = [now()];
      $("one").scrollBy(0, 20);
      for (let i = 0; i < 3; ++i) {
        await wholeFrame();
        values.push(now());
      }
      return values;
    }));

  await run("what it keeps", () =>
    entriesOf({
      "another container-type": (s) => { s.style.containerType = "normal"; },
      "another container-type, with a style() query": (s) => { s.style.containerType = "normal"; },
      "another container-type, with a query for the name": (s) => { s.style.containerType = "normal"; },
      "container-type: size": (s) => { s.style.containerType = "size"; },
      "display: none": (s) => { s.style.display = "none"; },
      "display: contents": (s) => { s.style.display = "contents"; },
      "overflow: visible": (s) => { s.style.overflow = "visible"; },
      "a move": (s) => s.parentNode.prepend(s),
    }, (change, name) =>
      holding(`<style>${name.endsWith("a style() query") ? "@container style(--a) { em { --b: 1 } }" : ""}
        ${name.endsWith("the name") ? "#s { container-name: n } @container n { em { --b: 1 } }" : ""}</style>
        <div></div>${scroller()}`, async ($, root) => {
        const now = () => ["scrollable", "scrolled"].map((feature) => read(root.querySelector("em"), feature))
          .join(", ");
        const s = $("s");
        s.scrollBy(0, 60);
        await wholeFrame();
        change(s);
        const values = [now()];
        await wholeFrame();
        values.push(now());
        s.style.cssText = S;
        values.push(now());
        await wholeFrame();
        return [...values, now()];
      })));

  await run("hidden content", () =>
    holding(`<div id=s class=c style="${S}">${WIDE}<p hidden><em></em></p></div>`, async ($, root) => {
      const now = () => read(root.querySelector("em"), "scrollable");
      const values = [now(), now()];
      await wholeFrame();
      values.push(now());
      $("s").scrollTo(0, 200);
      await wholeFrame();
      return [...values, now()];
    }));

  // What `content-visibility: hidden` hides has a layout only for a read that asks for one.
  const HIDE = "content-visibility: hidden";
  const hiddenSteps = {
    rect: ($) => $("s").firstElementChild.getBoundingClientRect(),
    scroll: ($) => $("s").scrollBy(0, 60),
    end: ($) => $("s").scrollTo(0, 200),
    across: ($) => $("s").scrollBy(60, 0),
    drop: ($) => { $("c").style.scrollSnapAlign = "none"; },
    ask: ($) => $("c").append(document.createElement("em")),
    visible: ($) => { $("s").style.overflow = "visible"; },
    clipped: ($) => { $("s").style.overflow = "hidden"; },
    change: ($) => { $("s").style.color = "red"; },
    hide: ($) => { $("h").style.cssText = HIDE; },
    show: ($) => { $("h").style.cssText = ""; },
    reveal: ($) => ["ask", "visible", "show"].forEach((step) => hiddenSteps[step]($)),
  };
  const hidden = (content) => `<div id=h style="${HIDE}">${content}</div>`;
  // What the queries find at first and after each of the steps.
  const walk = ([markup, feature, steps]) =>
    holding(markup, async ($, root) => {
      const now = () => feature !== "snapped" ? read(root.querySelector("em"), feature) :
        snapped($, $("c").firstChild ? "ac" : "a");
      const values = [now()];
      for (const step of steps.split(" ")) {
        // What waits for the promise of a scroll may run after another frame.
        if (step === "frame") await wholeFrame();
        else hiddenSteps[step]($);
        values.push(`${step}: ${now()}`);
      }
      return values;
    });
  const SNAPPED = areas("y mandatory");
  const ASKS_LATER = SNAPPED.replace(/(id=c [^>]*>)<em><\/em>/, "$1");
  await run("in content-visibility: hidden", () =>
    entriesOf({
      "read before a layout": [hidden(scroller()), "scrollable", "frame change frame"],
      "laid out by a read":
        [hidden(scroller()), "scrollable", "rect frame scroll frame change frame end frame"],
      "hidden later":
        [`<div id=h>${scroller()}</div>`, "scrollable", "hide frame scroll frame change frame show frame"],
      "that hides its own content": [scroller(HIDE), "scrollable", "rect frame scroll frame"],
      "scrolled": [hidden(scroller()), "scrolled", "scroll frame change rect frame end frame"],
      "scrolled, and hidden later":
        [`<div id=h>${scroller()}</div>`, "scrolled", "scroll frame hide frame change frame show frame"],
      "scrolled each way, and hidden in between":
        [`<div id=h>${scroller()}</div>`, "scrolled", "across frame hide frame show frame scroll frame"],
      "that scrolls no more once it is shown":
        [`<div id=h>${scroller()}</div>`, "scrolled", "scroll frame hide frame visible show frame clipped frame"],
      "stuck": [hidden(sticky("top: 0")), "stuck", "rect frame scroll frame change rect frame"],
      "snapped": [hidden(SNAPPED), "snapped", "rect frame end frame change frame scroll frame"],
      "snapped, and hidden later":
        [`<div id=h>${SNAPPED}</div>`, "snapped", "end frame hide frame change frame show frame"],
      "snapped to another while hidden":
        [`<div id=h>${SNAPPED}</div>`, "snapped", "end frame hide frame drop frame show frame frame"],
      "snapped, and asked only while hidden":
        [`<div id=h>${ASKS_LATER}</div>`, "snapped", "end frame hide frame ask frame show frame"],
    }, walk));

  await run("snapped to by what scrolls no more", () =>
    entriesOf({
      "asked before": [`<div id=h>${SNAPPED}</div>`, "snapped", "end frame visible frame change frame"],
      "asked with the change": [`<div id=h>${ASKS_LATER}</div>`, "snapped", "end frame reveal frame change frame"],
      "asked as it is shown again":
        [`<div id=h>${ASKS_LATER}</div>`, "snapped", "end frame hide frame reveal frame change frame"],
    }, walk));

  await run("in what gets display: none", () =>
    entriesOf({
      "read at each step": "none read frame read show read frame read",
      "without a frame": "none read show read frame read",
      "read once it is shown": "none frame show read frame read",
    }, (steps) =>
      holding(`<div id=h>${scroller()}</div>`, async ($, root) => {
        const now = () => ["scrollable", "scrolled"].map((feature) => read(root.querySelector("em"), feature))
          .join(", ");
        $("s").scrollBy(0, 60);
        await wholeFrame();
        const values = [now()];
        for (const step of steps.split(" ")) {
          if (step === "read") values.push(now());
          else if (step === "frame") await wholeFrame();
          else $("h").style.display = step === "none" ? "none" : "";
        }
        return values;
      })));

  await run("a query that comes later", () =>
    holding(`<style>@container scroll-state(scrollable) { .late { --late: yes } }</style>
      <div id=s class=c style="${S}"><b></b>${WIDE}<i></i></div>`, async ($, root) => {
      const late = async (name) => {
        const element = root.querySelector(name);
        element.className = "late";
        const now = () => getComputedStyle(element).getPropertyValue("--late") || "no";
        const before = now();
        await wholeFrame();
        return `${before}, then ${now()}`;
      };
      return [await late("b"), await late("i")];
    }));

  await run("along with other conditions", () =>
    holding(`<style>#s { container-type: size scroll-state; --a: b }
      @container (width > 60px) and scroll-state(scrollable: top) { em { --w: and } }
      @container (width > 500px) or scroll-state(scrollable: top) { b { --w: or } }
      @container not scroll-state(scrollable: top) { i { --w: not } }
      @container style(--a: b) and scroll-state((scrollable: top) and (not (scrollable: left))) { u { --w: style } }
      </style><div id=s class=c style="${S}"><em></em><b></b><i></i><u></u>${WIDE}</div>`, async ($, root) => {
      const now = () => ["em", "b", "i", "u"].map((name) =>
        getComputedStyle(root.querySelector(name)).getPropertyValue("--w") || "-").join(" ");
      const values = [now()];
      $("s").scrollTo(0, 60);
      await wholeFrame();
      values.push(now());
      $("s").scrollTo(60, 60);
      await wholeFrame();
      return [...values, now()];
    }));

  await run("pseudo-elements", () =>
    holding(`<style>#s::before { content: "a"; --w: no } #t::before { content: "b"; --w: no }
      @container scroll-state(scrollable: top) { #s::before, #t::before { --w: yes } }</style>
      <div id=s class=c style="${S}"><div id=t></div>${WIDE}</div>`, async ($) => {
      const now = () => ["s", "t"].map((id) => getComputedStyle($(id), "::before").getPropertyValue("--w")).join(" ");
      const values = [now()];
      $("s").scrollTo(0, 60);
      await wholeFrame();
      return [...values, now()];
    }));

  // The value of `f` for a frame of 200 by 200 with `markup`, once it has been shown.
  const inFrame = async (markup, f) => {
    const element = document.createElement("iframe");
    element.style.cssText = "width: 200px; height: 200px; border: 0";
    element.srcdoc = markup;
    const loaded = new Promise((resolve) => { element.onload = resolve; });
    document.body.append(element);
    try {
      await loaded;
      await wholeFrame();
      return await f(element.contentWindow, element.contentDocument);
    } finally {
      element.remove();
    }
  };

  await run("the viewport", () =>
    entriesOf({
      "the root element": ["viewport", "html { container-type: scroll-state; overflow: hidden }"],
      "the root element, in quirks mode": ["viewport", "html { container-type: scroll-state; overflow: hidden }", ""],
      "a body whose overflow is the viewport's":
        ["viewport", "body { container-type: scroll-state; overflow: hidden }"],
      "a body that scrolls itself":
        ["body", "html { overflow: hidden } body { container-type: scroll-state; overflow: hidden; height: 100px }"],
    }, ([scroller, style, doctype = "<!doctype html>"]) =>
      inFrame(`${doctype}<style>${RULES} body { margin: 0 } ${style}</style><body><em></em>${WIDE}`,
        async (view, { body }) => {
          const now = () => ["scrollable", "scrolled"].map((feature) => read(body.querySelector("em"), feature))
            .join(", ");
          const values = [now()];
          (scroller === "viewport" ? view : body).scrollBy(0, 60);
          await wholeFrame();
          return [...values, now()];
        })));

  // Nothing has asked for a style of the document before. A frame has what it shows, and only that.
  await run("the first read", () =>
    entriesOf({
      "of an element": ["", ""],
      "of an element, after a change": ["", "change"],
      "of a pseudo-element without a box": ["::before", ""],
      "of a pseudo-element without a box, after a change": ["::before", "change"],
    }, ([pseudo, change]) =>
      inFrame(`<!doctype html><style>@container scroll-state(scrollable) { em${pseudo} { --a: 1 } }</style>
        <div style="container-type: scroll-state; ${S}"><em></em>${WIDE}</div>`, async (view, { body }) => {
        const now = () => view.getComputedStyle(body.querySelector("em"), pseudo).getPropertyValue("--a") || "none";
        if (change) body.style.color = "red";
        const values = [now(), now()];
        for (const color of ["green", "blue"]) {
          body.style.color = color;
          values.push(now());
          await wholeFrame();
          values.push(now());
        }
        return values;
      })));

  return JSON.stringify(cases);
})()
