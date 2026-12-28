// What the style of a scroll container does in a Page that a Session opened at an empty page, which
// tests/test_page_scrolling.py runs and compares with what Chrome 157 gave for the same script on the same page, in
// tests/data/scroll_container_cases.json: how much room its scrollbars take that ::-webkit-scrollbar styles. Its value
// is a promise of the record as JSON, each case's value or error by name. No value depends on the size of a font, on
// how wide the theme's own scrollbars are, or on how large the window is.

(async () => {
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = await f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
  };
  // Runs `f` with `markup` in the document until it ends.
  const holding = async (markup, f) => {
    const root = document.createElement("div");
    root.innerHTML = markup;
    document.body.append(root);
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

  // The room that the scrollbars of a box take: the vertical one's width and the horizontal one's height.
  const room = (s) => `${s.offsetWidth - s.clientWidth} ${s.offsetHeight - s.clientHeight}`;
  const scroller = (css, style, content = "") =>
    `<style>${css}</style><div id=s style="width: 100px; height: 100px; ${style}">${content}</div>`;
  // The same with one box in it, and how wide that is.
  const TALL = "<div id=c style='height: 200px'></div>";
  const withContent = ($) => `${room($("s"))}, ${$("c").offsetWidth}`;
  // No theme has scrollbars of this width.
  const OWN = "#s::-webkit-scrollbar { width: 37px; height: 37px }";
  const isOwn = (s) => (s.offsetWidth - s.clientWidth === 37 ? "its own" : "not its own");

  await run("the size of a scrollbar", () =>
    entriesOf({
      "both": "width: 8px; height: 6px",
      "a width alone": "width: 8px; height: 0",
      "parts of a pixel": "width: 8.9px; height: 6.5px",
      "a share": "width: 50%; height: 10%",
      "a share and more": "width: calc(50% + 5px); height: calc(10% + 7px)",
      "at least and at most": "width: 5px; min-width: 9px; height: 20px; max-height: 12px",
      "at least more than at most": "width: 8px; min-width: 12px; max-width: 5px; height: 0",
      "a share at least": "width: 5px; min-width: 50%; height: 7px; max-height: 50%",
      "display: none": "width: 8px; height: 6px; display: none",
      "display: inline": "width: 8px; height: 6px; display: inline",
      "visibility: hidden": "width: 8px; height: 6px; visibility: hidden",
      "with a padding, a border and a margin": "width: 8px; height: 6px; padding: 5px; border: 3px solid; margin: 2px",
      "by its own font": "font-size: 5px; width: 2em; height: 3em",
      "by the font of the box": "width: 1em; height: .5em",
      "zoom": "width: 8px; height: 6px; zoom: 2",
      "position: fixed": "width: 8px; height: 6px; position: fixed; left: 0; right: 0",
    }, (declarations) =>
      holding(scroller(`#s::-webkit-scrollbar { ${declarations} }`, "overflow: scroll; font-size: 12px"),
        ($) => room($("s")))));

  await run("whether it has its own", () =>
    entriesOf({
      "scrollbar-width: auto": [OWN, "scrollbar-width: auto"],
      "scrollbar-width: thin": [OWN, "scrollbar-width: thin"],
      "scrollbar-width: none": [OWN, "scrollbar-width: none"],
      "scrollbar-color: auto": [OWN, "scrollbar-color: auto"],
      "scrollbar-color: red blue": [OWN, "scrollbar-color: red blue"],
      "for one axis alone": ["#s::-webkit-scrollbar:vertical { width: 37px }", ""],
      "of its thumb alone": ["#s::-webkit-scrollbar-thumb { width: 37px }", ""],
      "of the box around it": [":has(> #s)::-webkit-scrollbar { width: 37px }", ""],
      "of any element": ["::-webkit-scrollbar { width: 37px }", ""],
      "in a query that does not hold": [`@media (width < 0px) { ${OWN} }`, ""],
      "in a layer": [`@layer { ${OWN} }`, ""],
    }, ([css, style]) => holding(scroller(css, `overflow: scroll; ${style}`), ($) => isOwn($("s")))));

  // The base is 5 by 6, and what the selector gives 15 by 16. The content goes beyond the box along the vertical axis.
  await run("the states of a scrollbar", () =>
    entriesOf(Object.fromEntries([
      ":horizontal", ":vertical", ":enabled", ":disabled", ":hover", ":active", ":start", ":end", ":increment",
      ":decrement", ":single-button", ":double-button", ":no-button", ":corner-present", ":not(:vertical)",
      ":not(:hover)", ":horizontal:disabled", ":vertical:disabled", ":vertical:enabled:not(:disabled)",
    ].map((state) => [state, state])), (state) =>
      holding(scroller(`#s::-webkit-scrollbar { width: 5px; height: 6px }
        #s::-webkit-scrollbar${state} { width: 15px; height: 16px }`, "overflow: scroll", TALL),
        ($) => room($("s")))));

  const STATE = (state) => `#s::-webkit-scrollbar { width: 5px; height: 6px }
    #s::-webkit-scrollbar${state} { width: 15px; height: 16px }`;
  await run("a scrollbar that is needed no longer", () =>
    holding(scroller(STATE(":disabled"), "overflow: scroll", TALL), ($) => {
      const values = [withContent($)];
      for (const size of ["height: 10px", "width: 200px; height: 200px"]) {
        $("c").style.cssText = size;
        values.push(withContent($));
      }
      return values;
    }));

  await run("a corner that comes with the content", () =>
    holding(scroller(STATE(":corner-present"), "overflow: auto", "<div style='width: 200px; height: 200px'></div>"),
      ($) => {
        const values = [room($("s"))];
        $("s").style.color = "red";
        values.push(room($("s")));
        $("s").style.overflowX = "hidden";
        values.push(room($("s")));
        return values;
      }));

  await run("a corner for a resizer", () =>
    holding(scroller(STATE(":corner-present"), "overflow: hidden scroll; resize: both", TALL), ($) => {
      const values = [room($("s"))];
      $("s").style.color = "red";
      values.push(room($("s")));
      return values;
    }));

  await run("scrollbars that come with the content", () =>
    entriesOf({
      "one": ["width: 8px; height: 6px", TALL],
      "one that makes the other": ["width: 8px; height: 6px", "<div id=c style='width: 100px; height: 200px'></div>"],
      "one that takes no room": ["display: none", "<div id=c style='width: 100px; height: 200px'></div>"],
      "none": ["width: 8px; height: 6px", "<div id=c style='height: 100px'></div>"],
    }, ([declarations, content]) =>
      holding(scroller(`#s::-webkit-scrollbar { ${declarations} }`, "overflow: auto", content), ($) => {
        const s = $("s");
        s.scrollTop = 1000;
        return `${withContent($)}, ${s.scrollWidth} by ${s.scrollHeight}, at ${s.scrollTop}`;
      })));

  // What one takes can make the other needed, or no longer.
  await run("scrollbars that go by each other", () =>
    entriesOf({
      "both from the start": ["6px", "3px", "96px"],
      "neither at first": ["6px", "3px", "80px", "96px"],
      "one that is higher without anything to scroll to": ["3px", "20px", "90px"],
    }, ([enabled, disabled, ...heights]) =>
      holding(scroller(`#s::-webkit-scrollbar { width: 15px; height: ${enabled} }
        #s::-webkit-scrollbar:disabled { height: ${disabled} }`, "overflow: scroll auto",
        "<div id=c style='width: 90px'></div>"), ($) =>
        heights.map((height) => {
          $("c").style.height = height;
          return room($("s"));
        }))));

  await run("elementFromPoint() over a scrollbar", () =>
    entriesOf({ "its own": OWN, "none": "#s::-webkit-scrollbar { display: none }" }, (css) =>
      holding(scroller(css, "overflow-y: scroll", TALL), ($) => {
        const { right, top } = $("s").getBoundingClientRect();
        return [1, 30, 45].map((x) => document.elementFromPoint(right - x, top + 50).id);
      })));

  await run("a scrollbar that changes", () => {
    const TWO = ".a::-webkit-scrollbar { width: 8px } .b::-webkit-scrollbar { width: 12px }";
    const steps = {
      "by the class of the box": [TWO, ($) => { $("s").className = "b"; }],
      "by a class around it": [".a #s::-webkit-scrollbar { width: 8px } .b #s::-webkit-scrollbar { width: 12px }",
        ($) => { $("s").parentNode.className = "b"; }],
      "by its rule": ["#s::-webkit-scrollbar { width: 8px }",
        ($, root) => { root.firstChild.sheet.cssRules[0].style.width = "12px"; }],
      "by a variable": ["#s { --w: 8px } #s::-webkit-scrollbar { width: var(--w) }",
        ($) => { $("s").style.setProperty("--w", "12px"); }],
      "by the font of the box": ["#s { font-size: 8px } #s::-webkit-scrollbar { width: 1em }",
        ($) => { $("s").style.fontSize = "12px"; }],
      "by display: none": [TWO + ".b::-webkit-scrollbar { display: none }", ($) => { $("s").className = "b"; }],
    };
    return entriesOf(steps, ([css, step]) =>
      holding(scroller(css, "overflow: auto", TALL), ($, root) => {
        root.className = "a";
        $("s").className = "a";
        const before = withContent($);
        step($, root);
        return [before, withContent($)];
      }));
  });

  await run("a scrollbar that changes in a box as wide as its content", () =>
    holding(scroller(".a::-webkit-scrollbar { width: 8px } .b::-webkit-scrollbar { width: 12px; height: 0 }",
      "width: max-content; overflow-y: scroll", "<div id=c><div style='width: 50px; height: 200px'></div></div>"),
      ($) => ["a", "b"].map((name) => {
        $("s").className = name;
        return withContent($);
      })));

  await run("a scrollbar that gets its own style and loses it", () =>
    entriesOf({
      "by a class": ["", (s, on) => s.classList.toggle("own", on)],
      "by scrollbar-width": ["", (s, on) => { s.className = "own"; s.style.scrollbarWidth = on ? "" : "thin"; }],
      "by scrollbar-color": ["", (s, on) => { s.className = "own"; s.style.scrollbarColor = on ? "" : "red blue"; }],
    }, ([, step]) =>
      holding(scroller(".own::-webkit-scrollbar { width: 37px }", "overflow: scroll", TALL), ($) =>
        [false, true, false, true].map((on) => {
          step($("s"), on);
          return isOwn($("s"));
        }))));

  await run("the gutter of a scrollbar", () =>
    entriesOf({
      "stable": "overflow: auto; scrollbar-gutter: stable",
      "stable where nothing scrolls": "overflow: hidden; scrollbar-gutter: stable",
      "at both edges": "overflow: auto; scrollbar-gutter: stable both-edges",
      "in a vertical writing mode": "overflow: auto; scrollbar-gutter: stable; writing-mode: vertical-lr",
    }, (style) =>
      holding(scroller("#s::-webkit-scrollbar { width: 8px; height: 6px }", style, "<div id=c>&nbsp;</div>"), ($) =>
        `${room($("s"))}, at ${$("c").offsetLeft - $("s").offsetLeft}`)));

  await run("a gutter that changes", () =>
    holding(scroller(".a::-webkit-scrollbar { width: 8px } .b::-webkit-scrollbar { width: 12px }",
      "overflow: auto; scrollbar-gutter: stable", "<div id=c style='height: 10px'></div>"), ($) => {
      const values = [];
      for (const step of [(s) => { s.className = "a"; }, (s) => { s.className = "b"; },
        (s) => { s.style.height = "90px"; }]) {
        step($("s"));
        values.push(withContent($));
      }
      return values;
    }));

  await run("a scrollbar that goes by a font", () => {
    const css = "#s::-webkit-scrollbar { font: 10px of-the-scrollbar, monospace; width: 1ch }";
    return holding(scroller(css, "overflow: scroll", TALL), async ($) => {
      const width = () => $("s").offsetWidth - $("s").clientWidth;
      const before = width();
      const face = new FontFace("of-the-scrollbar", "local(Arial)", { sizeAdjust: "300%" });
      document.fonts.add(face);
      await face.load();
      const isWider = width() > before;
      document.fonts.delete(face);
      return [isWider, width() === before];
    });
  });

  await run("a fieldset", () =>
    holding("<style>.a::-webkit-scrollbar { width: 8px } .b::-webkit-scrollbar { width: 12px }</style>"
      + "<fieldset id=s style='width: 100px; height: 100px; margin: 0; border: 0; padding: 0; overflow: scroll'>"
      + `${TALL}</fieldset>`, ($) =>
      ["a", "b"].map((name) => {
        $("s").className = name;
        return $("c").offsetWidth;
      })));

  // What is in it keeps its layout until something there changes.
  await run("a fieldset that gets its own style and loses it", () =>
    holding("<style>.own::-webkit-scrollbar { width: 37px }</style>"
      + "<fieldset id=s style='width: 100px; height: 100px; margin: 0; border: 0; padding: 0; overflow: scroll'>"
      + `${TALL}</fieldset>`, ($) =>
      [["", "200px"], ["own", "200px"], ["own", "300px"], ["", "300px"], ["", "200px"]].map(([name, height]) => {
        $("s").className = name;
        $("c").style.height = height;
        return $("c").offsetWidth === 63 ? "its own" : "not its own";
      })));

  // How wide it is by itself goes by its font.
  await run("a textarea", () =>
    holding("<style>.own::-webkit-scrollbar { width: 37px }</style>"
      + "<textarea id=s class=own style='border: 0; overflow-y: scroll'></textarea>"
      + "<textarea id=other style='border: 0; overflow-y: scroll'></textarea>", ($) => {
      const isAsWide = $("s").offsetWidth === $("other").offsetWidth;
      $("s").style.width = "100px";
      return [isOwn($("s")), isAsWide];
    }));

  // The viewport of a frame.

  const inFrame = (css, f) =>
    holding("<iframe id=f style='border: 0; width: 300px; height: 200px'></iframe>", async ($) => {
      const iframe = $("f");
      const loaded = new Promise((resolve) => iframe.addEventListener("load", resolve, { once: true }));
      iframe.srcdoc = `<!doctype html><style>body { margin: 0 } ${css}</style>`
        + "<div id=c style='height: 1000px'></div>";
      await loaded;
      return f(iframe.contentDocument, iframe.contentWindow);
    });
  const roomIn = (d) => {
    const view = d.defaultView;
    const width = view.innerWidth - d.documentElement.clientWidth;
    if (width === 37) return "its own";
    return `${width} ${view.innerHeight - d.documentElement.clientHeight}`;
  };
  const ROOT = ":root::-webkit-scrollbar { width: 8px; height: 6px }";
  const BODY = "body::-webkit-scrollbar { width: 7px; height: 5px }";

  await run("whose scrollbar the viewport has", () =>
    entriesOf({
      "the root element's": ROOT,
      "the body's": BODY,
      "either's": ROOT + BODY,
      "that of any element": "::-webkit-scrollbar { width: 9px }",
      "either's, and the body has a color": `${ROOT}${BODY} body { scrollbar-color: red blue }`,
      "either's, and the body has a width": `${ROOT}${BODY} body { scrollbar-width: thin }`,
      "either's, and the body has the overflow": `${ROOT}${BODY} body { overflow: scroll }`,
      "either's, and the root element has the overflow": `${ROOT}${BODY} :root { overflow: scroll }`,
      "either's, and the body is inline": `${ROOT}${BODY} body { display: inline }`,
      "either's, and the body has contents alone": `${ROOT}${BODY} body { display: contents }`,
      "one that is not there": ":root::-webkit-scrollbar { display: none }",
      "a gutter": `${ROOT} :root { scrollbar-gutter: stable } #c { display: none }`,
    }, (css) => inFrame(css, (d, view) => {
      view.scrollTo(0, 50);
      return `${roomIn(d)}, ${d.getElementById("c").offsetWidth}, ${view.visualViewport.width}, at ${view.scrollY}`;
    })));

  await run("a viewport whose root element has a color", () =>
    inFrame(":root { scrollbar-color: red blue } body::-webkit-scrollbar { width: 37px }", (d) =>
      roomIn(d) === "its own"));

  await run("100vw", () =>
    inFrame(`${ROOT} :root { overflow-y: scroll } #c { width: 100vw }`, (d) => d.getElementById("c").offsetWidth));

  // Without a change of the viewport's own style, nothing asks again for a scrollbar of the root element's while the
  // body has the overflow.
  await run("a viewport that gets another style too", () => {
    const wide = `${ROOT} .wide::-webkit-scrollbar { width: 12px }`;
    const layers = "} :root { background-image: linear-gradient(red, blue), linear-gradient(red, blue)";
    return entriesOf({
      "nothing": "",
      "the color": "color: red",
      "the same color": "color: canvastext",
      "a background's color": "background-color: red",
      "a background's image": "background-image: linear-gradient(red, blue)",
      "a size without a background": "background-size: 10px",
      "a background's repetition": `background-repeat: no-repeat, repeat ${layers}`,
      "the same repetition in full": `background-repeat: repeat, repeat ${layers}`,
      "where a background ends": `background-clip: content-box, content-box ${layers}`,
      "a background that scrolls with the content": `background-attachment: local, local ${layers}`,
      "a background that never scrolls": `background-attachment: fixed, fixed ${layers}`,
      "a dark color scheme": "color-scheme: dark",
      "a light color scheme": "color-scheme: light",
      "how images are drawn": "image-rendering: pixelated",
      "what a touch does": "touch-action: none",
      "forced colors": "forced-color-adjust: none",
      "the axis of a scroll": "scroll-axis-lock: none",
      "how it scrolls": "scroll-behavior: smooth",
      "the size of the font": "font-size: 30px",
      "the body's color": "} .body { color: red",
      "the body's background": "} .body { background-color: red",
      "the body's background under the same": "} :root { background-color: blue } .body { background-color: red",
    }, (style) =>
      inFrame(`${wide} .wide { ${style} }`, (d) => {
        const width = () => d.defaultView.innerWidth - d.documentElement.clientWidth;
        const before = width();
        d.documentElement.className = "wide";
        d.body.className = "body";
        return [before, width()];
      }));
  });

  await run("the viewport's scrollbar changes", () => {
    const rule = (width) => (d) => { d.styleSheets[0].cssRules[1].style.width = width; };
    const higher = (d) => { d.getElementById("c").style.height = "2000px"; };
    return entriesOf({
      "the rule for the root element": [ROOT, rule("12px"), higher],
      "the same with an overflow": [`${ROOT} :root { overflow: auto }`, rule("12px"), higher],
      "the same with an overflow of the body": [`${ROOT} body { overflow: auto }`, rule("12px"), higher],
      "the rule for the body": [BODY, rule("12px"), higher],
      "the root element gets one": [".root::-webkit-scrollbar { width: 8px }",
        (d) => { d.documentElement.className = "root"; }],
      "the body gets one": [`${ROOT} .own::-webkit-scrollbar { width: 11px }`,
        (d) => { d.body.className = "own"; }, (d) => { d.body.className = ""; }],
      "the body goes": [`${ROOT}${BODY} :root { overflow-y: scroll }`, (d) => d.body.remove()],
      "the rule for the body goes": [BODY, (d) => { d.styleSheets[0].cssRules[1].selectorText = "p"; }],
    }, ([css, ...steps]) =>
      inFrame(css, (d) => {
        const values = [];
        // The theme's own is as wide as the theme has it.
        const read = () => {
          const width = d.defaultView.innerWidth - d.documentElement.clientWidth;
          return [7, 8, 11, 12].includes(width) ? width : "another";
        };
        values.push(read());
        for (const step of steps) {
          step(d);
          values.push(read());
        }
        return values;
      }));
  });

  return JSON.stringify(cases);
})()
