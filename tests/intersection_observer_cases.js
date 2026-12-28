// IntersectionObserver in a Page that a Session opened at an empty page, which
// tests/test_page_intersection_observer.py runs and compares with what Chrome 157 gave for the same script on the same
// page, in tests/data/intersection_observer_cases.json. Its value is a promise of the results as JSON, by the cases'
// names. No case has text or a scrollbar in it, whose sizes go by the platform, and what goes by the window's size is
// told as the difference from it.

(async () => {
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  // A task after the one that runs now, which for a frame's callback is the frame's.
  const task = () =>
    new Promise((resolve) => {
      const { port1, port2 } = new MessageChannel();
      port1.onmessage = () => resolve(port1.close());
      port2.postMessage(null);
    });
  const settle = async (count = 2) => {
    for (let i = 0; i < count; ++i) await frame();
    await task();
    await task();
  };
  const add = (html, parent = document.body) => {
    const template = document.createElement("template");
    template.innerHTML = html;
    const e = template.content.firstElementChild;
    parent.append(e);
    return e;
  };
  // Without the noise of the sines, and without -0.
  const round = (value) => Math.round(value * 1000) / 1000 + 0;
  const rect = (r) => r && [r.x, r.y, r.width, r.height].map(round);
  // Those of the implicit root, as the difference from the window, which none has that was not computed. innerWidth and
  // innerHeight round what a scale of the display makes of the window's size.
  const windowRect = (r) =>
    r && (r.width && r.height ? [r.x, r.y, r.right - visualViewport.width, r.bottom - visualViewport.height].map(round) : rect(r));
  const plain = (entry, bounds = rect) => ({
    bounds: bounds(entry.rootBounds),
    target: rect(entry.boundingClientRect),
    shown: rect(entry.intersectionRect),
    ratio: round(entry.intersectionRatio),
    is: entry.isIntersecting,
  });
  // What an observer with `options` hears first of the element with the id t in `html`. Its root is the element with
  // the id `rootId`, if there is one. `prepare` gets the added element first.
  const first = async (html, options = {}, prepare = () => {}, rootId = "r") => {
    const e = add(html);
    const byId = (id) => (e.id === id ? e : e.querySelector(`#${id}`));
    prepare(e, byId);
    const root = byId(rootId);
    let heard = null;
    const observer = new IntersectionObserver(
      (entries) => {
        heard ??= plain(entries[0], root ? rect : windowRect);
      },
      { root, ...options },
    );
    observer.observe(byId("t"));
    await settle();
    observer.disconnect();
    e.remove();
    return heard;
  };
  // Each case is markup, or the arguments of first().
  const each = async (cases) => {
    const results = {};
    for (const [name, value] of Object.entries(cases)) results[name] = await first(...[value].flat());
    return results;
  };
  const at = (left, top, width, height, style = "", content = "", attributes = "id=t") =>
    `<div ${attributes} style="position: absolute; left: ${left}px; top: ${top}px; width: ${width}px; height: ${height}px;
      ${style}">${content}</div>`;
  const around = (style, content = at(5, 5, 20, 10), attributes = "") =>
    at(10, 20, 100, 80, style, content, attributes);
  // The same at a place between two pixels.
  const between = (style, content = at(5.4, 5.4, 20, 10), attributes = "") =>
    at(10.3, 20.6, 100, 80, style, content, attributes);
  const scrollTo = (left, top) => (e, byId) => {
    (byId("s") ?? byId("r")).scrollLeft = left;
    (byId("s") ?? byId("r")).scrollTop = top;
  };
  const fixed = (left, top, width, height) =>
    `<div id=t style="position: fixed; left: ${left}px; top: ${top}px; width: ${width}px; height: ${height}px"></div>`;
  const mask = "mask-image: linear-gradient(black, black)";
  const svg = (style) => `<svg style="position: absolute; left: 10px; top: 20px; width: 100px; height: 80px;
    ${style}"><rect id=t x=90 y=60 width=50 height=50 /></svg>`;
  const clipper = (shapes, content, attributes = "") => `<div><svg width=0 height=0 style="position: absolute"><clipPath
    id=c ${attributes}>${shapes}</clipPath></svg>${content}</div>`;
  const clipRect = "<rect x=5 y=10 width=50 height=40 />";
  const clippedShape = (style) =>
    `<svg width=100 height=100><g style="${style}"><rect id=t width=50 height=50 /></g></svg>`;
  const wide = `<div style="width: 500px; height: 500px"></div>`;
  const caught = (f) => {
    try {
      return String(f());
    } catch (e) {
      return `${e.name}: ${e.message}`;
    }
  };
  // Runs `run` with a log, to which each frame adds "frame" until `count` have run. What it returns undoes what it did,
  // but for the observers that it made with observing().
  const observers = [];
  const observing = (callback, options) => {
    const observer = new IntersectionObserver(callback, options);
    observers.push(observer);
    return observer;
  };
  const logged = async (run, count = 5) => {
    const log = [];
    await settle(1);
    const undo = await run((line) => log.push(line));
    for (let i = 0; i < count; ++i) {
      await frame();
      log.push("frame");
    }
    await task();
    await task();
    const result = [...log];
    for (const observer of observers.splice(0)) observer.disconnect();
    undo();
    return result;
  };
  // A frame of this page's origin with `html` in it, and without scrollbars. It has the size that a frame has of its own,
  // as every frame's viewport has in a Page so far.
  const framed = async (html, style = "", parent = document.body, attributes = "") => {
    const iframe = document.createElement("iframe");
    iframe.style.cssText = `position: absolute; left: 10px; top: 20px; width: 300px; height: 150px; border: 0; ${style}`;
    for (const name of attributes.split(" ").filter(Boolean)) iframe.setAttribute(name, "");
    iframe.srcdoc = `<!doctype html><style>html { overflow: hidden }</style><body style="margin: 0">${html}`;
    const loaded = new Promise((resolve) => (iframe.onload = resolve));
    parent.append(iframe);
    await loaded;
    return iframe;
  };
  // What an observer of this page, and one of the frame, hear first of the element with the id t in a frame.
  const inFrame = async (html, style, { options = {}, prepare = () => {}, parent, attributes } = {}) => {
    const iframe = await framed(html, style, parent, attributes);
    const inner = iframe.contentWindow;
    prepare(iframe, inner);
    const heard = {};
    const make = (name, Observer) => {
      const observer = new Observer((entries) => {
        heard[name] ??= plain(entries[0], windowRect);
      }, options);
      observer.observe(inner.document.getElementById("t"));
      return observer;
    };
    const both = [make("ours", IntersectionObserver), make("its", inner.IntersectionObserver)];
    await settle();
    for (const observer of both) observer.disconnect();
    iframe.remove();
    return heard;
  };
  // What an observer in a frame of an origin of its own tells of an element there, with `options` as JSON. It starts
  // after a while, as Chrome tells a frame of another process late what the window shows of it.
  const inForeignFrame = async (attribute, options, style = "") => {
    const iframe = document.createElement("iframe");
    iframe.style.cssText = `position: absolute; left: -50px; top: 20px; width: 300px; height: 150px; border: 0; ${style}`;
    const html = `<!doctype html><body style="margin: 0"><div id=t style="width: 100px; height: 50px"></div>
      <div style="height: 1000px"></div><style>html { overflow: hidden }</style><script>
      const round = (value) => Math.round(value * 1000) / 1000 + 0;
      const rect = (r) => r && [r.x, r.y, r.width, r.height].map(round);
      setTimeout(() => new IntersectionObserver(([e]) => parent.postMessage([rect(e.rootBounds),
        rect(e.boundingClientRect), rect(e.intersectionRect), round(e.intersectionRatio), e.isIntersecting], "*"),
        ${options}).observe(t), 200);
      </script>`;
    if (attribute === "sandbox") {
      iframe.setAttribute("sandbox", "allow-scripts");
      iframe.srcdoc = html;
    } else {
      iframe.src = `data:text/html,${encodeURIComponent(html)}`;
    }
    const message = new Promise((resolve) => addEventListener("message", (event) => resolve(event.data), { once: true }));
    document.body.append(iframe);
    const data = await message;
    iframe.remove();
    return data;
  };

  const cases = {
    // What each kind of box is, in the window.
    boxes: () =>
      each({
        plain: at(10, 20, 100, 50),
        fraction: at(10.3, 20.6, 20.7, 10.2),
        edges: at(10, 20, 100, 50, "border: 3px solid; padding: 2px; margin: 4px"),
        no_box: at(10, 20, 100, 50, "display: none"),
        in_no_box: around("display: none"),
        contents: `<div id=t style="display: contents"><div style="width: 9px; height: 9px"></div></div>`,
        no_size: at(10, 20, 0, 0),
        no_width: at(10, 20, 0, 30),
        no_width_turned: at(10, 20, 0, 30, "transform: rotate(45deg)"),
        invisible: at(10, 20, 100, 50, "visibility: hidden; opacity: 0"),
        hidden_content: around("content-visibility: hidden"),
        with_hidden_content: at(10, 20, 100, 50, "content-visibility: hidden"),
        closed_details: `<details><div id=t style="width: 100px; height: 50px"></div></details>`,
        inline: `<div style="width: 60px; font-size: 0"><span id=t style="padding: 5px"><span style="display:
          inline-block; width: 30px; height: 20px"></span><wbr><span style="display: inline-block; width: 40px;
          height: 20px"></span></span></div>`,
        table_cell: `<table style="border-spacing: 4px"><tr><td id=t style="width: 40px; height: 30px; padding: 3px"></td></tr></table>`,
        table_row: `<table style="border-spacing: 4px"><tr id=t><td style="width: 40px; height: 30px; padding: 0"></td></tr></table>`,
        columns: `<div style="columns: 2; width: 200px; column-gap: 0; height: 50px"><div id=t style="height: 80px"></div></div>`,
        in_columns: `<div style="columns: 2; width: 200px; column-gap: 0; height: 50px"><div style="height: 60px"></div>
          <div id=t style="height: 20px; width: 30px"></div></div>`,
        vertical: `<div style="writing-mode: vertical-rl; width: 200px; height: 90px"><div style="width: 20px"></div>
          <div id=t style="width: 30px; height: 40px"></div></div>`,
        zoomed: `<div style="zoom: 2">${at(10, 20, 100, 50.3)}</div>`,
        relative: `<div id=t style="position: relative; left: 7.7px; top: 1.2px; width: 30px; height: 10px"></div>`,
        svg: `<svg id=t width=30 height=20 style="border: 1px solid; position: absolute; left: 5.5px"></svg>`,
        circle: `<svg width=200 height=200><circle id=t cx=100 cy=100 r=50 stroke=black stroke-width=4 /></svg>`,
        scaled_rect: `<svg width=100 height=100 viewBox="-10 10 100 200" preserveAspectRatio=none>
          <rect id=t y=1 width=20 height=20 /></svg>`,
        turned_rect: `<svg width=100 height=100 style="position: absolute; left: 10.3px"><rect id=t x=50 y=50 width=10
          height=20 transform="rotate(45 50 50)" /></svg>`,
        inner_svg: `<svg width=100 height=100><svg x=20 y=20 width=30 height=30><rect id=t x=-10 y=5 width=100
          height=10 /></svg></svg>`,
        no_overflow_svg: `<svg width=50 height=50><rect id=t x=40 y=40 width=20 height=20 /></svg>`,
        marker: `<svg width=100 height=100><marker id=m markerWidth=10 markerHeight=10 refX=5 refY=5
          markerUnits=userSpaceOnUse><rect width=10 height=10 /></marker><path id=t d="M 30 30 H 60" stroke=black
          stroke-width=2 marker-end="url(#m)" /></svg>`,
        overflow_svg: `<svg width=50 height=50 style="overflow: visible"><rect id=t x=40 y=40 width=20 height=20 /></svg>`,
      }),

    // Which part of a box the window shows.
    window: () =>
      each({
        left: at(-30, 20, 100, 50),
        corner: at(-30, -20, 100, 50),
        beyond: at(-130, 20, 100, 50),
        at_the_edge: at(-100, 20, 100, 50),
        at_the_corner: at(-100, -50, 100, 50),
        no_size_at_the_corner: at(0, 0, 0, 0),
        no_size_beyond: at(-1, 0, 0, 0),
        margin: [at(-130, 20, 100, 50), { rootMargin: "0px 0px 0px 50px" }],
        margin_in: [at(0, 0, 100, 50), { rootMargin: "-10px -20px -30px -40px" }],
        margin_fraction: [at(0, 0, 100, 50), { rootMargin: "-1.7px -1.2px -3.9px -4.5px" }],
        scroll_margin: [at(-130, 20, 100, 50), { scrollMargin: "0px 0px 0px 50px" }],
        both_margins: [at(-130, 20, 100, 50), { rootMargin: "0px 0px 0px 20px", scrollMargin: "0px 0px 0px 20px" }],
        fixed: `<div id=t style="position: fixed; left: -10px; top: 5px; width: 40px; height: 40px"></div>`,
      }),

    // Transforms: a target's rect goes by one transform, and one of a space of its own starts on a whole pixel.
    transforms: () =>
      each({
        moved: at(10.3, 20.6, 20, 10, "transform: translate(10.5px, 0.25px)"),
        scaled: at(10.3, 20.6, 20, 10, "transform: scale(1.5)"),
        scaled_along: at(10.3, 20.6, 20, 10, "transform: scaleX(1.5)"),
        turned: at(30.3, 40.6, 20, 10, "transform: rotate(30deg)"),
        flipped: at(30.3, 40.6, 20, 10, "transform: scaleX(-1)"),
        will_change: at(10.3, 20.6, 20, 10, "will-change: transform"),
        isolated: at(10.3, 20.6, 20, 10, "contain: paint"),
        in_moved: between("transform: translate(10.5px, 0.25px)"),
        in_scaled: between("transform: scale(1.5)"),
        in_scaled_along: between("transform: scaleX(1.5)"),
        in_turned: between("transform: rotate(30deg)"),
        in_will_change: between("will-change: transform"),
        in_isolated: between("contain: paint"),
        in_contained: between("contain: layout style"),
        in_layout_contained: between("contain: layout"),
        in_scroller: between("overflow: hidden"),
        in_two_moved: between("transform: translateX(0.4px)", at(5.4, 5.4, 60, 50, "transform: translateX(0.4px)", at(0.4, 0.4, 9, 9), "")),
        turned_twice: around("transform: rotate(45deg)", at(0, 0, 100, 80, "transform: rotate(45deg)")),
        turned_back: around("transform: rotate(30deg)", at(10, 10, 40, 20, "transform: rotate(-30deg)")),
        flat: around("transform: rotateX(-45deg)", at(0, 0, 100, 80, "transform: rotateX(45deg)")),
        in_3d: around("transform: rotateX(-45deg); transform-style: preserve-3d", at(0, 0, 100, 80, "transform: rotateX(45deg)")),
        perspective: around("perspective: 100px", at(0, 0, 100, 80, "transform: rotateY(45deg)")),
        perspective_far: around("perspective: 100px", `<div>${at(0, 0, 100, 80, "transform: rotateY(45deg)")}</div>`),
        edge_on: around("transform: rotateY(90deg)"),
        behind: at(10, 20, 30, 30, "transform: perspective(50px) translateZ(60px)"),
        individual: at(30.3, 40.6, 20, 10, "translate: 3.3px; rotate: 20deg; scale: 1.2"),
        path: at(30, 40, 20, 10, "offset-path: path('M 0 0 L 50 50'); offset-distance: 50%"),
        backface: at(10, 20, 30, 30, "transform: rotateY(180deg); backface-visibility: hidden"),
        zoomed: `<div style="zoom: 1.5">${between("transform: rotate(10deg)")}</div>`,
      }),

    // Clips on the way to the root: each goes by its own transform.
    clips: () =>
      each({
        hidden: around("overflow: hidden; border: 5px solid", at(-10, 60, 50, 50)),
        out_of_hidden: around("overflow: hidden", at(-60, 0, 50, 50)),
        beside_hidden: around("overflow: hidden", at(100, 0, 50, 50)),
        scrolled: [
          around("overflow: hidden", at(20, 30, 50, 50) + wide, "id=s"),
          {},
          scrollTo(30, 40),
        ],
        scrolled_away: [around("overflow: hidden", at(20, 30, 50, 50) + wide, "id=s"), {}, scrollTo(100, 0)],
        clip: around("overflow: clip", at(-10, 60, 50, 50)),
        clip_margin: around("overflow: clip; overflow-clip-margin: 7px", at(-10, 60, 50, 50)),
        clip_x: around("overflow-x: clip", at(-10, 60, 50, 50)),
        two: around("overflow: hidden", at(50, 40, 80, 80, "overflow: hidden", at(-10, -10, 200, 200), "")),
        // Two that do not meet leave an empty rect at the page's origin, which a target there still touches.
        apart: at(0, 0, 100, 80, "overflow: hidden", at(200, 0, 100, 80, "overflow: hidden", at(-200, 0, 50, 50), ""), ""),
        apart_off_the_origin: at(0, 0, 100, 80, "overflow: hidden", at(200, 0, 100, 80, "overflow: hidden", at(-190, 10, 50, 50),
          ""), ""),
        rounded: around("overflow: hidden; border-radius: 50%", at(0, 0, 10, 10)),
        paint: around("contain: paint", at(-10, 60, 50, 50)),
        css: around("clip: rect(10px, 50px, 40px, 5px)", at(0, 0, 100, 80)),
        css_fixed: around(
          "clip: rect(10px, 50px, 40px, 5px)",
          `<div id=t style="position: fixed; left: 0; top: 0; width: 100px; height: 100px"></div>`,
        ),
        fixed_out: around("overflow: hidden", `<div id=t style="position: fixed; left: 0; top: 0; width: 40px; height: 40px"></div>`),
        turned: around("overflow: hidden; transform: rotate(45deg)", at(0, 0, 100, 80)),
        turned_back: around("overflow: hidden; transform: rotate(45deg)", at(0, 0, 100, 80, "transform: rotate(-45deg)")),
        perspective: around(
          "perspective: 100px",
          at(0, 0, 100, 80, "overflow: hidden; transform: rotateY(45deg)", at(-50, -50, 200, 200), ""),
        ),
        fraction: between("overflow: hidden", at(80.5, 5.4, 50, 10)),
        fraction_turned: between("overflow: hidden; transform: rotate(10deg)", at(80.5, 5.4, 50, 10)),
        path_circle: around("clip-path: circle(20px)", at(0, 0, 100, 80)),
        path_inset: around("clip-path: inset(5px 10px 15px 20px)", at(0, 0, 100, 80)),
        path_box: around("clip-path: content-box; padding: 5px", at(0, 0, 200, 200)),
        own_path: at(10, 20, 100, 80, "clip-path: circle(20px)"),
        own_path_turned: at(10, 20, 100, 80, "clip-path: inset(10px); transform: rotate(45deg)"),
        own_path_none: at(10, 20, 100, 80, "clip-path: inset(50%)"),
        // A <clipPath> cuts by the bounds of what is in it.
        path_url: clipper(clipRect, around("clip-path: url(#c)", at(0, 0, 100, 80))),
        path_url_units: clipper(
          "<rect x=0.1 y=0.2 width=0.5 height=0.25 />",
          around("clip-path: url(#c)", at(0, 0, 100, 80)),
          "clipPathUnits=objectBoundingBox",
        ),
        path_url_zoomed: `<div style="zoom: 2">${clipper(clipRect, around("clip-path: url(#c)", at(0, 0, 100, 80)))}</div>`,
        path_url_fixed: clipper(clipRect, around("clip-path: url(#c)", fixed(0, 0, 40, 40))),
        path_url_gone: around("clip-path: url(#gone)", at(0, 0, 100, 80)),
        path_url_empty: clipper("", around("clip-path: url(#c)", at(0, 0, 100, 80))),
        path_url_svg: clipper(clipRect, clippedShape("clip-path: url(#c)")),
        path_shape_svg: clippedShape("clip-path: inset(5px)"),
        own_path_url: clipper(clipRect, `<svg width=100 height=100><rect id=t width=50 height=50 clip-path="url(#c)" /></svg>`),
        // A clip path and a mask cut all that is in their box, wherever it is positioned, and that also by the clips
        // around the box.
        path_absolute: `<div style="width: 100px; height: 80px; clip-path: inset(10px)">${at(0, 0, 200, 200)}</div>`,
        path_fixed: around("clip-path: inset(10px)", fixed(0, 0, 200, 200)),
        path_absolute_in_hidden: `<div style="width: 30px; height: 30px; overflow: hidden"><div style="width: 100px;
          height: 80px; clip-path: inset(0)">${at(0, 0, 200, 200)}</div></div>`,
        mask: around(mask, at(-10, 60, 50, 50)),
        mask_fixed: around(mask, fixed(0, 0, 40, 40)),
        mask_no_clip: around("mask: linear-gradient(black, black) no-clip", at(-10, 60, 50, 50)),
        mask_no_clip_in_hidden: `<div style="width: 30px; height: 30px; overflow: hidden"><div style="width: 100px;
          height: 80px; mask: linear-gradient(black, black) no-clip">${at(0, 0, 200, 200)}</div></div>`,
        mask_inline: `<div style="font-size: 0"><span style="padding-top: 10px; ${mask}"><span id=t style="display:
          inline-block; position: relative; left: 10px; width: 30px; height: 10px"></span></span></div>`,
        mask_outset: around(
          "-webkit-mask-box-image: linear-gradient(black, black); -webkit-mask-box-image-outset: 7px",
          at(-10, 60, 50, 50),
        ),
        mask_svg: `<svg width=100 height=100><mask id=m><rect width=10 height=10 fill=white /></mask><g mask="url(#m)"><rect
          id=t width=50 height=50 /></g></svg>`,
        own_mask: at(10, 20, 100, 80, mask),
        svg_margin: svg("overflow: clip; overflow-clip-margin: 7px"),
        svg_x: svg("overflow-x: clip; overflow-y: visible"),
        sticky: [
          around("overflow: hidden", `<div style="height: 30px"></div><div id=t style="position: sticky; top: 3px;
            width: 20px; height: 10px"></div>${wide}`, "id=s"),
          {},
          scrollTo(0, 60),
        ],
      }),

    // Another root than the window.
    roots: () =>
      each({
        plain: around("", at(-10, 5, 50, 50), "id=r"),
        hidden: around("overflow: hidden; border: 5px solid", at(-10, 60, 50, 50), "id=r"),
        padded: around("overflow: hidden; padding: 5px", at(0, 0, 200, 200), "id=r"),
        border: around("border: 5px solid", at(-10, 60, 50, 50), "id=r"),
        clip: around("overflow: clip; overflow-clip-margin: 7px", at(-10, 60, 50, 50), "id=r"),
        clip_x: around("overflow-x: clip", at(-10, 60, 50, 50), "id=r"),
        scrolled: [around("overflow: hidden", at(20, 30, 50, 50) + wide, "id=r"), {}, scrollTo(30, 40)],
        margin: [around("overflow: hidden", at(-20, 75, 50, 50), "id=r"), { rootMargin: "1px 2% 3px 10%" }],
        margin_turned_in: [around("overflow: hidden", at(0, 0, 100, 80), "id=r"), { rootMargin: "-60%" }],
        margin_huge: [around("overflow: hidden", at(0, 90, 50, 50), "id=r"), { rootMargin: "99999999999px" }],
        margin_huge_percent: [around("overflow: hidden", at(0, 90, 50, 50), "id=r"), { rootMargin: "1e30%" }],
        margin_no_clip: [around("", at(-20, 85, 50, 50), "id=r"), { rootMargin: "10px" }],
        margin_zoomed: [
          `<div style="zoom: 2">${around("overflow: hidden", at(-20, 85, 50, 50), "id=r")}</div>`,
          { rootMargin: "10px" },
        ],
        turned: around("overflow: hidden; transform: rotate(45deg)", at(-20, 0, 50, 50), "id=r"),
        in_turned: around("transform: rotate(30deg)", at(10, 10, 50, 50, "overflow: hidden", at(20, 20, 60, 60), "id=r")),
        fraction: between("overflow: hidden", at(80.5, 5.4, 50, 10), "id=r"),
        fraction_turned: between("transform: rotate(10deg)", at(3.3, 3.3, 50, 50, "overflow: hidden", at(20.4, 20.4, 60, 60), "id=r")),
        perspective: around("overflow: hidden; perspective: 100px", at(0, 0, 100, 80, "transform: rotateY(45deg)"), "id=r"),
        beyond_the_window: at(-200, 0, 100, 100, "", at(10, 10, 20, 20), "id=r"),
        not_around: `<div><div id=r style="width: 90px; height: 90px"></div>${at(0, 0, 50, 50)}</div>`,
        parent_that_contains_not: `<div id=r style="width: 90px; height: 90px">${at(0, 0, 50, 50)}</div>`,
        itself: [at(10, 20, 100, 50), {}, () => {}, "t"],
        inline: `<div style="font-size: 0"><span id=r><span id=t style="display: inline-block; width: 30px;
          height: 10px"></span></span></div>`,
        no_box: `<div id=r style="display: contents">${at(0, 0, 50, 50)}</div>`,
        svg: `<svg id=r width=100 height=100 viewBox="0 0 50 50"><rect id=t x=40 y=40 width=20 height=20 /></svg>`,
        svg_away: `<svg id=r style="position: absolute; left: 40px; top: 30px" width=100 height=100 viewBox="0 0 50 50"><rect
          id=t x=10 y=5 width=20 height=10 /></svg>`,
        svg_between: `<svg id=r style="position: absolute; left: 40.4px; top: 30.6px" width=100 height=100
          viewBox="0 0 50 50"><rect id=t x=40 y=45 width=20 height=10 /></svg>`,
        svg_with_edges: `<svg id=r style="position: absolute; left: 40px; top: 30px; border: 3px solid; padding: 5px"
          width=100 height=100 viewBox="0 0 50 50"><rect id=t x=10 y=5 width=20 height=10 /></svg>`,
        svg_turned: `<svg id=r style="position: absolute; left: 40px; top: 30px; transform: rotate(90deg)" width=100
          height=100 viewBox="0 0 50 50"><rect id=t x=10 y=5 width=20 height=10 /></svg>`,
        svg_not_scaled: `<svg id=r style="position: absolute; left: 40.4px; top: 30.6px" width=100 height=100><rect id=t x=10
          y=5 width=20 height=10 /></svg>`,
        group: `<svg width=100 height=100><g id=r><rect id=t x=40 y=40 width=20 height=20 /></g></svg>`,
        columns: `<div id=r style="columns: 2; width: 200px; column-gap: 0; height: 50px"><div id=t style="height: 80px"></div></div>`,
      }),

    // The margin of the scrollers on the way.
    scroll_margins: () => {
      const scroller = (style, content, attributes = "") => around(`overflow: hidden; ${style}`, content, attributes);
      const below = at(0, 90, 50, 50);
      return each({
        none: scroller("", below),
        reached: [scroller("", below), { scrollMargin: "20px" }],
        percent: [scroller("", below), { scrollMargin: "50%" }],
        not_reached: [scroller("", below), { scrollMargin: "9px" }],
        in: [scroller("", at(0, 0, 100, 80)), { scrollMargin: "-10px -20px" }],
        nested: [scroller("", at(0, 0, 300, 300, "overflow: hidden", at(0, 290, 50, 50), "")), { scrollMargin: "20px" }],
        nested_reached: [scroller("", at(0, 0, 100, 85, "overflow: hidden", at(0, 80, 50, 50), "")), { scrollMargin: "20px" }],
        clip: [around("overflow: clip", below), { scrollMargin: "20px" }],
        path: [scroller("clip-path: inset(10px)", below), { scrollMargin: "20px" }],
        turned: [scroller("transform: rotate(45deg)", below), { scrollMargin: "20px" }],
        root: [scroller("", below, "id=r"), { scrollMargin: "20px" }],
        root_and_margin: [scroller("", below, "id=r"), { scrollMargin: "10px", rootMargin: "10px" }],
        in_root: [at(0, 0, 300, 300, "", scroller("", below), "id=r"), { scrollMargin: "20px" }],
        zoomed: [
          `<div style="position: relative; top: -20px; zoom: 2">${scroller("", below)}</div>`,
          { scrollMargin: "20px" },
        ],
      });
    },

    // Targets in frames of this origin.
    frames: async () => {
      const box = at(10.3, 5.6, 50, 50);
      return {
        plain: await inFrame(box),
        between_pixels: await inFrame(box, "left: 10.4px; top: 20.6px"),
        edges: await inFrame(at(-10, -10, 50, 50), "border: 3px solid; padding: 5px"),
        scaled: await inFrame(box, "transform: scale(1.5); transform-origin: 0 0"),
        turned: await inFrame(box, "top: 80px; transform: rotate(30deg)"),
        // At a whole pixel, as the zoom of its element is not the frame's in a Page so far, which rounds by it.
        zoomed: await inFrame(at(10, 5, 50, 50), "zoom: 2"),
        cut: await inFrame(at(280, 130, 50, 50)),
        out_of_the_frame: await inFrame(at(400, 0, 50, 50)),
        out_of_the_window: await inFrame(box, "left: -300px"),
        partly_out: await inFrame(box, "left: -30px"),
        margin: await inFrame(box, "left: -100px", { options: { rootMargin: "50px" } }),
        scroll_margin: await inFrame(at(310, 0, 50, 50), "", { options: { scrollMargin: "20px" } }),
        scrolled: await inFrame(box + wide, "", {
          prepare: (iframe, inner) => inner.scrollTo(20, 30),
        }),
        no_box: await inFrame(box, "display: none"),
        invisible: await inFrame(box, "visibility: hidden"),
        nested: await (async () => {
          const outer = await framed("", "left: 10.3px");
          const heard = await inFrame(box, "left: 5.3px; top: 5.3px", { parent: outer.contentDocument.body });
          outer.remove();
          return heard;
        })(),
      };
    },

    // The document of a frame as the root, with its margin.
    frame_roots: async () => {
      const results = {};
      for (const [name, rootMargin] of [["none", "0px"], ["out", "20px"], ["in", "-20px"]]) {
        const iframe = await framed(at(-10, 140, 50, 50), "left: -100px");
        const { document: root } = iframe.contentWindow;
        let heard = null;
        const observer = new IntersectionObserver(([entry]) => (heard ??= plain(entry)), { root, rootMargin });
        observer.observe(root.getElementById("t"));
        await settle();
        observer.disconnect();
        iframe.remove();
        results[name] = heard;
      }
      // A root in another document than the target is never reached.
      const iframe = await framed(at(0, 0, 50, 50));
      const observer = new IntersectionObserver(([entry]) => (results.other = plain(entry, windowRect)), { root: document });
      observer.observe(iframe.contentDocument.getElementById("t"));
      await settle();
      observer.disconnect();
      iframe.remove();
      return results;
    },

    // Frames of an origin of their own, in the process of the page and in another.
    foreign_frames: async () => {
      const results = {};
      for (const kind of ["data", "sandbox"]) {
        results[kind] = {
          plain: await inForeignFrame(kind, "{}"),
          margins: await inForeignFrame(kind, `{ rootMargin: "20px", scrollMargin: "20px" }`),
          document: await inForeignFrame(kind, `{ root: document, rootMargin: "20px" }`),
          out_of_the_window: await inForeignFrame(kind, "{}", "left: -300px"),
        };
      }
      // Chrome tells a frame of another process of its place in whole pixels, which a Page has no part for.
      results.data.between_pixels = await inForeignFrame("data", "{}", "left: -50.4px; top: 20.6px");
      results.data.turned = await inForeignFrame("data", "{}", "left: 10px; top: 100px; transform: rotate(30deg)");
      return results;
    },

    // The members of an observer and of its entries.
    members: async () => {
      const root = add(at(0, 0, 10, 10, "", "", ""));
      const callback = () => {};
      const observer = new IntersectionObserver(callback, {
        root,
        rootMargin: "1px 2%",
        scrollMargin: "3.9px",
        threshold: [1, 0.1, 0],
        delay: 12.7,
      });
      const plainObserver = new IntersectionObserver(callback);
      const names = ["root", "rootMargin", "scrollMargin", "thresholds", "delay", "trackVisibility"];
      const members = (o) => names.map((name) => (name === "root" ? o.root === root || o.root : o[name]));
      const { thresholds } = observer;
      const results = {
        given: members(observer),
        plain: members(plainObserver),
        document: new IntersectionObserver(callback, { root: document }).root === document,
        same_thresholds: observer.thresholds === observer.thresholds,
        frozen: Object.isFrozen(thresholds),
        records: observer.takeRecords().length,
      };
      let entries;
      let args;
      const heard = new IntersectionObserver(function (...all) {
        args = [all.length, all[1] === heard, this === heard, Array.isArray(all[0]), Object.isFrozen(all[0])];
        entries = all[0];
      });
      heard.observe(root);
      await settle();
      const [entry] = entries;
      results.args = args;
      results.entry = [
        entries.length,
        entry instanceof IntersectionObserverEntry,
        entry.target === root,
        entry.isVisible,
        entry.rootBounds instanceof DOMRectReadOnly,
        entry.rootBounds instanceof DOMRect,
        entry.rootBounds === entry.rootBounds,
        entry.boundingClientRect === entry.boundingClientRect,
        entry.intersectionRect === entry.intersectionRect,
      ];
      heard.disconnect();
      root.remove();
      return results;
    },

    // What the constructor and observe() refuse, and the margins and thresholds that they take.
    arguments: () => {
      const make = (options) => caught(() => {
        const o = new IntersectionObserver(() => {}, options);
        return [o.rootMargin, o.scrollMargin, o.thresholds.join(), o.delay, o.trackVisibility].join(" | ");
      });
      const observer = new IntersectionObserver(() => {});
      return {
        margins: Object.fromEntries(
          ["", " 1px ", "1px 2px", "1px 2px 3px", "1px 2px 3px 4px", "1px 2px 3px 4px 5px", "1", "0", "1em", "1vw",
            "-1.5px", "1.5%", "33.333333%", "1cm", "1in", "1pt", "1PX", "1e2px", "3e9%", "1px, 2px", "calc(1px)",
            "auto", "1px/**/2px", "1px;", "+1px", "99999999999px", "-99999999999px"].map((margin) => [margin, make({ rootMargin: margin })]),
        ),
        scroll_margin: ["1px 2px 3px 4px 5px", "1em", "0px", "1.5%"].map((scrollMargin) => make({ scrollMargin })),
        thresholds: [0.3, [], [0.5, 0.25, 0.25], -0.1, 1.1, [0, 2], NaN, "0.5", [1e-50], 1 + 1e-9].map((threshold) =>
          make({ threshold }),
        ),
        delay: [-5, 0.9, 100, 1e12].map((delay) => make({ delay })),
        visibility: [undefined, 99, 100].map((delay) => make({ delay, trackVisibility: true })),
        both_wrong: make({ rootMargin: "1", threshold: 5, trackVisibility: true }),
        root: caught(() => new IntersectionObserver(() => {}, { root: 1 })),
        root_text: caught(() => new IntersectionObserver(() => {}, { root: new Text("") })),
        no_callback: caught(() => new IntersectionObserver()),
        callback: caught(() => new IntersectionObserver(5)),
        options: make(5),
        read_in_order: (() => {
          const read = [];
          const options = {};
          for (const key of ["threshold", "root", "scrollMargin", "rootMargin", "delay", "trackVisibility"]) {
            Object.defineProperty(options, key, { get: () => void read.push(key) });
          }
          new IntersectionObserver(() => {}, options);
          return read;
        })(),
        observe: caught(() => observer.observe()),
        observe_text: caught(() => observer.observe(new Text(""))),
        unobserve: caught(() => observer.unobserve(document.body)),
        no_new: caught(() => IntersectionObserver(() => {})),
        entry: caught(() => new IntersectionObserverEntry({})),
      };
    },

    // Each threshold that a target crosses is told of, and nothing else.
    thresholds: async () => {
      const results = {};
      for (const [name, threshold] of [
        ["zero", 0],
        ["one", 1],
        ["some", [0, 0.25, 0.5, 1]],
        ["not_zero", [0.25, 0.75]],
      ]) {
        const target = add(at(-200, 0, 100, 50));
        const heard = [];
        const observer = new IntersectionObserver(
          (entries) => heard.push(...entries.map((e) => [target.offsetLeft, round(e.intersectionRatio), e.isIntersecting])),
          { threshold },
        );
        observer.observe(target);
        await settle();
        for (const left of [-100, -99, -80, -75, -60, -50, -20, 0, 10, -1, -101]) {
          target.style.left = `${left}px`;
          await settle();
        }
        observer.disconnect();
        target.remove();
        results[name] = heard;
      }
      return results;
    },

    // When a callback runs: in a task after the frame, before the next. Chrome calls those of several observers in no
    // fixed order, so no case tells it.
    order: () =>
      logged((log) => {
        const target = add(at(0, 0, 100, 50));
        const other = add(at(0, 0, 100, 50, "", "", ""));
        const observer = observing((entries) => {
          log(entries.map((e) => (e.target === target ? "target" : "other")).join());
          Promise.resolve().then(() => log("microtask"));
        });
        observer.observe(other);
        observer.observe(target);
        observer.observe(other);
        const sizes = new ResizeObserver(() => log("resize observer"));
        sizes.observe(target);
        requestAnimationFrame(() => {
          log("callback");
          const { port1, port2 } = new MessageChannel();
          port1.onmessage = () => log("message");
          port2.postMessage(null);
          observer.observe(target);
        });
        return () => {
          sizes.disconnect();
          target.remove();
          other.remove();
        };
      }),

    // What happens between frames.
    changes: () =>
      logged(async (log) => {
        // Small enough for any window to show the whole of the target.
        const outer = add(at(0, 0, 200, 100, "overflow: hidden", at(0, 0, 100, 50) + wide, "id=s"));
        const target = outer.querySelector("#t");
        const observer = observing(
          (entries) => log(entries.map((e) => [round(e.intersectionRatio), e.isIntersecting])),
          { threshold: [0, 0.5, 1] },
        );
        const step = async (label, act) => {
          log(label);
          act();
          await settle();
        };
        await step("observe", () => observer.observe(target));
        await step("again", () => observer.observe(target));
        await step("color", () => (target.style.color = "red"));
        await step("there and back", () => {
          target.style.left = "-500px";
          target.offsetLeft;
          target.style.left = "0";
        });
        await step("size", () => (target.style.height = "150px"));
        await step("scroll", () => (outer.scrollTop = 125));
        await step("scroll away", () => (outer.scrollTop = 150));
        await step("scroll back", () => (outer.scrollTop = 0));
        await step("transform", () => (outer.style.transform = "translateX(-500px)"));
        await step("no transform", () => (outer.style.transform = ""));
        await step("no box", () => (target.style.display = "none"));
        await step("a box", () => (target.style.display = ""));
        await step("remove", () => target.remove());
        await step("append", () => outer.append(target));
        await step("move", () => document.body.append(target));
        await step("remove and append", () => {
          target.remove();
          outer.prepend(target);
        });
        await step("unobserve and observe", () => {
          observer.unobserve(target);
          observer.observe(target);
        });
        await step("disconnect", () => {
          target.remove();
          observer.disconnect();
        });
        return () => outer.remove();
      }, 1),

    // Taking what a callback would get, and ending an observer, between the frame and its callback.
    records: () =>
      logged((log) => {
        const targets = [0, 1, 2, 3].map((i) => add(at(0, 0, 10, 10, "", "", `data-name=${i}`)));
        const names = (entries) => entries.map((e) => e.target.dataset.name).join();
        const make = (label) => {
          const observer = observing((entries) => log(`${label}'s callback: ${names(entries)}`));
          for (const target of targets) observer.observe(target);
          return observer;
        };
        const [taken, ended, partly] = ["taken", "ended", "partly"].map(make);
        requestAnimationFrame(() => {
          const { port1, port2 } = new MessageChannel();
          port1.onmessage = () => {
            log(`taken: ${names(taken.takeRecords())}; ${names(taken.takeRecords())}`);
            ended.disconnect();
            log(`ended: ${names(ended.takeRecords())}`);
            partly.unobserve(targets[1]);
          };
          port2.postMessage(null);
        });
        return () => targets.forEach((target) => target.remove());
      }),

    // An observer that moves its target.
    moves_in_a_callback: () =>
      logged((log) => {
        const target = add(at(0, 0, 100, 50));
        let moves = 0;
        observing((entries, observer) => {
          log(entries.map((e) => e.isIntersecting));
          if (moves++ < 2) target.style.left = moves % 2 ? "-500px" : "0";
          else observer.disconnect();
        }).observe(target);
        return () => target.remove();
      }),

    // An observer that starts another.
    starts_in_a_callback: () =>
      logged((log) => {
        const target = add(at(0, 0, 100, 50));
        observing((entries, observer) => {
          observer.disconnect();
          log("starts another");
          observing(() => log("the other")).observe(target);
        }).observe(target);
        return () => target.remove();
      }, 3),

    // The time of an entry is that of the frame that made it, the same for all.
    time: async () => {
      const targets = [0, 1].map(() => add(at(0, 0, 10, 10)));
      const heard = [];
      const make = () => new IntersectionObserver((entries) => heard.push(...entries));
      const both = [make(), make()];
      const start = await frame();
      for (const observer of both) for (const target of targets) observer.observe(target);
      const next = await frame();
      const during = performance.now();
      await task();
      await task();
      const now = performance.now();
      for (const observer of both) observer.disconnect();
      for (const target of targets) target.remove();
      const times = heard.map((entry) => entry.time);
      return {
        count: heard.length,
        same: new Set(times).size,
        not_before_the_frame: times[0] >= start,
        next_frame_is_later: next > start && during >= next,
        not_after_now: times[0] <= now,
      };
    },

    // What changes a target's document, or takes its frame, as this page's observer, the frame's, and one with a root in
    // the frame hear of it.
    documents: async () => {
      const observed = (make) =>
        logged(async (log) => {
          const iframe = await framed(at(0, 0, 50, 50));
          const inner = iframe.contentWindow;
          const target = inner.document.getElementById("t");
          const observer = make(inner, (entries) => log(entries.map((e) => [e.isIntersecting, !!e.rootBounds])));
          observers.push(observer);
          const step = async (label, act) => {
            log(label);
            act();
            await settle();
          };
          await step("observe", () => observer.observe(target));
          await step("move here", () => document.body.append(target));
          await step("move back", () => inner.document.body.append(target));
          await step("remove the frame", () => iframe.remove());
          await step("move out of the frame that is gone", () => document.body.append(target));
          await step("no box", () => (target.style.display = "none"));
          return () => target.remove();
        }, 1);
      return {
        ours: await observed((inner, callback) => new IntersectionObserver(callback)),
        its: await observed((inner, callback) => new inner.IntersectionObserver(callback)),
        rooted: await observed(
          (inner, callback) => new IntersectionObserver(callback, { root: inner.document.documentElement }),
        ),
        rooted_in_its_document: await observed(
          (inner, callback) => new IntersectionObserver(callback, { root: inner.document }),
        ),
      };
    },

    // With a delay an observer hears once in that time at most, however often its target moves.
    delays: async () => {
      const target = add(at(0, 0, 50, 50));
      const heard = [];
      const observer = new IntersectionObserver((entries) => heard.push(...entries), { delay: 300 });
      observer.observe(target);
      for (let i = 0; i < 4; ++i) {
        while (heard.length === i) await new Promise((resolve) => setTimeout(resolve, 20));
        target.style.left = i % 2 ? "0" : "-500px";
      }
      observer.disconnect();
      target.remove();
      return heard.map((entry, i) => [entry.isIntersecting, i === 0 || entry.time - heard[i - 1].time >= 299]);
    },

    // A target or a root that goes before the delay is over gives no entry for that, not even once it is over.
    removals_with_a_delay: async () => {
      const removal = async (delay, wait, what) => {
        const e = add(around("overflow: hidden", at(5, 5, 20, 10), "id=r"));
        const target = e.querySelector("#t");
        const heard = [];
        const observer = new IntersectionObserver((entries) => heard.push(...entries.map((entry) => entry.isIntersecting)), {
          delay,
          root: what === "root" ? e : null,
        });
        observer.observe(target);
        while (!heard.length) await task();
        if (wait) await new Promise((resolve) => setTimeout(resolve, wait));
        (what === "root" ? e : target).remove();
        await new Promise((resolve) => setTimeout(resolve, delay + 500));
        observer.disconnect();
        e.remove();
        return heard;
      };
      const [target, root] = await Promise.all([removal(1000, 0, "target"), removal(1000, 0, "root")]);
      // Each alone, as any other change would have its observer look again, and so begin the delay anew.
      const later_target = await removal(50, 200, "target");
      const later_root = await removal(50, 200, "root");
      return { target, root, later_target, later_root };
    },
  };

  // A frame whose rendering waits for a style sheet, which /held.css never gives. A frame of the page lays it out for a
  // target that was just observed, and for nothing else, so that later changes in it are not seen.
  cases.waiting_frame = () =>
    logged(async (log) => {
      const iframe = document.createElement("iframe");
      iframe.style.cssText = "position: absolute; left: 0; top: 0; width: 300px; height: 150px; border: 0";
      iframe.srcdoc = `<!doctype html><link rel=stylesheet href=/held.css><body>${at(10, 5, 50, 50)}`;
      document.body.append(iframe);
      let target = null;
      while (!target) {
        await frame();
        target = iframe.contentDocument.getElementById("t");
      }
      const step = async (label, act) => {
        log(label);
        act();
        await settle(3);
      };
      const observer = observing((entries) => log(entries.map((entry) => plain(entry, windowRect))));
      await step("observe", () => observer.observe(target));
      await step("move the target", () => (target.style.left = "-500px"));
      await step("move the frame", () => (iframe.style.left = "5px"));
      await step("read", () => log(target.offsetLeft));
      await step("move the frame again", () => (iframe.style.left = "10px"));
      await step("move the target back", () => (target.style.left = "20px"));
      await step("observe another", () => observer.observe(iframe.contentDocument.body));
      return () => iframe.remove();
    }, 1);

  const results = {};
  for (const [name, run] of Object.entries(cases)) results[name] = await run();
  return JSON.stringify(results);
})()
