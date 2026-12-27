// Scroll anchoring in a Page that a Session opened at an empty page, which tests/test_page_scrolling.py runs and
// compares with what Chrome 157 gave for the same script on the same page, in tests/data/scroll_anchor_cases.json:
// which box or text a scroller holds on to, how far it scrolls as a layout moves that, what turns that off, and what
// the page hears of it. Its value is a promise of the record as JSON, each case's value or error by name. No case
// depends on a font, shows a scrollbar, or depends on how large the window is.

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
  // A task after all that earlier scrolls and layouts still had to tell.
  const settled = async () => {
    for (let i = 0; i < 4; ++i) await frame();
    await task();
  };
  // Runs `f` with `markup` in the document until it ends, and leaves the viewport where it starts.
  const holding = async (markup, f) => {
    const root = document.createElement("div");
    root.innerHTML = markup;
    document.body.append(root);
    try {
      return await f((id) => root.querySelector(`#${id}`), root);
    } finally {
      root.remove();
      scrollTo({ left: 0, top: 0, behavior: "instant" });
    }
  };
  // The value of `f` for each name, one after the other.
  const entriesOf = async (names, f) => {
    const values = {};
    for (const name of names) values[name] = await f(name);
    return values;
  };
  const fromMarkup = (markup) => {
    const template = document.createElement("template");
    template.innerHTML = markup;
    return template.content.firstChild;
  };

  const SCROLLER = "position: relative; width: 100px; height: 100px; overflow: hidden";
  const block = (height, style = "", content = "") =>
    `<div data-p style="height: ${height}px; ${style}">${content}</div>`;
  const blocks = (count, height = 40, style = "") => block(height, style).repeat(count);

  // What the scroller holds on to.

  // How far a scroller of 100px by 100px, scrolled by `top`, goes as something comes before each `data-p` in it, by
  // one after the other. It goes for all up to the one that it holds on to, and for none after that.
  const COMES = {
    "": "<div style='height: 10px'></div>",
    br: "<br>",
    tr: "<tr style='height: 10px'><td style='padding: 0; width: 30px'></td></tr>",
  };
  const found = async (markup, style = "", top = 50) => {
    const moves = [];
    let count = 1;
    for (let i = 0; i < count; ++i) {
      await holding(`<div id=s style="${SCROLLER}; ${style}">${markup}<p style="height: 1000px; margin: 0"></p></div>`,
        ($, root) => {
          const marks = root.querySelectorAll("[data-p]");
          count = marks.length;
          $("s").scrollTop = top;
          marks[i].before(fromMarkup(COMES[marks[i].dataset.p]));
          moves.push($("s").scrollTop - top);
        });
    }
    return moves.join(" ");
  };
  const LINES = "font-size: 10px; line-height: 20px";
  const lines = (count) => "<span data-p=br>x</span><br>".repeat(count);
  const INLINE_BLOCK =
    "<b data-p=br style='display: inline-block; width: 90px; height: 20px; vertical-align: top'></b>";
  const row = "<tr data-p=tr style='height: 40px'><td style='padding: 0; width: 30px'></td></tr>";

  await run("the box that is held", () => {
    const markups = {
      blocks: blocks(6),
      "one that starts where the scroller shows": block(50) + blocks(4),
      "one that ends there": block(20) + block(30) + blocks(3),
      "one that shows whole in one that does not": block(20) + block(300, "", block(20) + blocks(5)),
      "one in one in one": block(300, "", block(300, "", block(300, "", ""))),
      "one that is higher than its box": block(10, "", block(80)) + blocks(4),
      "the same, clipped": block(10, "overflow: hidden", block(80)) + blocks(4),
      "the same, clipped along the other axis": block(10, "overflow-x: clip", block(80)) + blocks(4),
      "one of no height": block(0, "", block(45) + block(30)) + blocks(4),
      "one of no width": block(60, "width: 0") + blocks(4),
      "a margin of less than nothing": block(60) + block(40, "margin-top: -30px") + blocks(3),
      "a float": block(80, "float: left; width: 30px") + blocks(6),
      "a float in a box of no height": `<div>${block(80, "float: left; width: 30px")}</div>${blocks(6)}`,
      "visibility: hidden": block(40) + block(40, "visibility: hidden") + blocks(3),
      "opacity: 0": block(40) + block(40, "opacity: 0") + blocks(3),
      "a transform": block(40, "transform: translateY(30px)") + blocks(4),
      "display: contents": block(40) + block(0, "display: contents", blocks(2)) + blocks(3),
      "display: flow-root": block(40) + block(80, "display: flow-root", blocks(2)) + blocks(3),
      "a column of flex items": block(400, "display: flex; flex-direction: column", blocks(5)),
      "a grid": block(400, "display: grid; grid-template-rows: repeat(5, 40px)", blocks(5)),
      "a table": `<table data-p style="border-spacing: 0">${row.repeat(5)}</table>`,
      "two columns": block(80, "columns: 2; column-fill: auto; column-gap: 0", blocks(4)) + blocks(4),
      "an image": block(40) + "<img data-p style='display: block' width=30 height=40>" + blocks(3),
      "an svg element": block(40)
        + "<svg data-p style='display: block' width=30 height=40><rect width=30 height=40 /></svg>" + blocks(3),
      "another scroller": block(40) + block(60, "overflow: hidden", blocks(5)) + blocks(3),
      "a button": block(40) + "<button data-p style='display: block; height: 40px'></button>" + blocks(3),
    };
    return entriesOf(Object.keys(markups), (name) => found(markups[name]));
  });

  await run("the text or the box in a line that is held", () => {
    const markups = {
      lines: `<div data-p style="${LINES}">${lines(8)}</div>`,
      "lines beside blocks": `<div style="${LINES}">${block(30)}${lines(3)}${block(30)}${lines(3)}</div>`,
      "lines in an inline box": `<div style="${LINES}"><i>${lines(8)}</i></div>`,
      "inline blocks": `<div data-p style="font-size: 0; line-height: 0">${INLINE_BLOCK.repeat(8)}</div>`,
      "an empty inline box": `<div style="${LINES}">${block(40)}<i data-p=br></i>${blocks(4)}</div>`,
    };
    return entriesOf(Object.keys(markups), (name) => found(markups[name]));
  });

  await run("positions of the box that is held", () => {
    const inset = "top: 45px; left: 0; width: 30px";
    const markups = {
      relative: block(40, "position: relative; top: 20px") + blocks(4),
      absolute: block(300, "", block(20, `position: absolute; ${inset}`) + blocks(5)),
      "absolute and nothing else": block(20, `position: absolute; ${inset}`),
      "absolute in a relative one": block(60, "position: relative", block(20, `position: absolute; ${inset}`))
        + blocks(4),
      "absolute in one of no height": block(0, "", block(20, `position: absolute; ${inset}`)) + blocks(4),
      fixed: block(40, `position: fixed; ${inset}`) + blocks(5),
      "in a fixed one": block(40, `position: fixed; ${inset}`, blocks(2)) + blocks(5),
      sticky: block(40, "position: sticky; top: 0") + blocks(5),
      "sticky to nothing": block(60, "position: sticky") + blocks(4),
      "in a sticky one": block(60, "position: sticky; top: 0", blocks(1)) + blocks(4),
    };
    return entriesOf(["position: relative", "position: static"], (style) =>
      entriesOf(Object.keys(markups), (name) => found(markups[name], style)));
  });

  await run("overflow-anchor and scroll-padding", () => {
    const none = "overflow-anchor: none";
    const nested = (outer, inner) => block(20) + block(200, outer, block(50, inner) + blocks(3)) + blocks(2);
    const markups = {
      "none for the first one": [block(60, none) + blocks(4)],
      "none for the one around": [nested(none, "")],
      "none around auto": [nested(none, "overflow-anchor: auto")],
      "none for one in it": [nested("", none)],
      "none for the scroller": [blocks(5), none],
      "scroll-padding-top": [blocks(5), "scroll-padding-top: 35px"],
      "scroll-padding of a half": [blocks(5), "scroll-padding: 50%"],
      "scroll-padding of all": [blocks(5), "scroll-padding: 60px"],
      "a border and padding": [blocks(5), "border: 7px solid; padding: 11px"],
    };
    return entriesOf(Object.keys(markups), (name) => found(...markups[name]));
  });

  await run("how far it has scrolled", () =>
    entriesOf([0, 1, 40, 79, 80, 81, 240, 500], (top) => found(blocks(6), "", top)));

  // The layouts.

  // A scroller that shows the end of #b1 and #b2, with #room before them.
  const LIST = "<div id=room style='height: 60px'></div>"
    + [0, 1, 2, 3, 4].map((i) => `<div id=b${i} style="height: 40px"><div id=c${i} style="height: 10px"></div></div>`)
      .join("") + "<div id=rest style='height: 600px'></div>";
  const list = (f, style = "", markup = LIST) =>
    holding(`<div id=s style="${SCROLLER}; ${style}">${markup}</div>`, async ($, root) => {
      $("s").scrollTop = 120;
      return await f($("s"), $, root);
    });
  const grow = ($) => { $("room").style.height = "90px"; };

  await run("changes that a scroller goes along with", () => {
    const changes = {
      nothing: () => {},
      "more before it": grow,
      "less before it": ($) => { $("room").style.height = "10px"; },
      "nothing before it": ($) => { $("room").remove(); },
      "the room is hidden": ($) => { $("room").style.display = "none"; },
      "a new one before it": ($) => { $("b0").before(fromMarkup("<div style='height: 33px'></div>")); },
      "it grows": ($) => { $("b1").append(fromMarkup("<div style='height: 77px'></div>")); },
      "more after it": ($) => { $("b2").style.height = "80px"; },
      "it goes": ($) => { $("b1").remove(); },
      "it goes, and more before it": ($) => {
        $("b1").remove();
        grow($);
      },
      "it is hidden, and more before it": ($) => {
        $("b1").style.display = "none";
        grow($);
      },
      "it moves to the end": ($) => { $("rest").before($("b1")); },
      "it moves to the start": ($) => { $("room").before($("b1")); },
      "all is new": ($, s) => { s.innerHTML = s.innerHTML; },
      "all is new, with more before": ($, s) => { s.innerHTML = s.innerHTML.replace("60px", "90px"); },
      "the scroller gets padding": ($, s) => { s.style.paddingTop = "20px"; },
      "the scroller grows": ($, s) => { s.style.height = "150px"; },
      "the scroller has another box": ($, s) => {
        s.style.display = "none";
        s.scrollTop;
        s.style.display = "";
        grow($);
      },
      "the scroller has another box and a layout": ($, s) => {
        s.style.display = "none";
        s.scrollTop;
        s.style.display = "";
        s.scrollTop;
        grow($);
      },
      "it scrolls no more for a while": ($, s) => {
        s.style.overflow = "visible";
        s.scrollTop;
        s.style.overflow = "hidden";
        grow($);
      },
      "less than it has scrolled by": ($) => { $("rest").style.height = "0"; },
      "that and more before it": ($) => {
        $("rest").style.height = "0";
        grow($);
      },
      "less before it, and less after": ($) => {
        $("room").style.height = "10px";
        $("rest").style.height = "0";
      },
    };
    return entriesOf(Object.keys(changes), (name) =>
      list(async (s, $) => {
        changes[name]($, s);
        const first = s.scrollTop;
        $("s").prepend(fromMarkup("<div style='height: 5px'></div>"));
        return `${first} ${s.scrollTop}`;
      }));
  });

  await run("the scrolls and layouts one after the other", () => {
    const steps = {
      "two layouts": (s, $, say) => {
        grow($);
        say();
        $("room").style.height = "130px";
      },
      "a scroll between": (s, $, say) => {
        grow($);
        s.scrollTop = 30;
        say();
        $("room").style.height = "130px";
      },
      "a scroll before the layout": (s, $) => {
        s.scrollTop = 200;
        grow($);
      },
      "to the start and back": (s, $, say) => {
        s.scrollTop = 0;
        grow($);
        say();
        s.scrollTop = 120;
        $("room").style.height = "130px";
      },
      "scrollBy() after the change": (s, $) => {
        grow($);
        s.scrollBy(0, 7);
      },
      "scrollIntoView() after the change": (s, $) => {
        grow($);
        $("b3").scrollIntoView();
      },
      "a scroll to where it is": (s, $, say) => {
        grow($);
        say();
        s.scrollTop = s.scrollTop;
        $("b0").style.height = "50px";
      },
      "along the other axis": (s, $, say) => {
        $("b4").style.width = "500px";
        s.scrollLeft = 50;
        grow($);
        say();
        s.scrollTop = 0;
        $("room").style.height = "60px";
      },
    };
    return entriesOf(Object.keys(steps), (name) =>
      list((s, $) => {
        const said = [];
        const say = () => said.push(`${s.scrollLeft},${s.scrollTop}`);
        steps[name](s, $, say);
        say();
        return said.join(" ");
      }));
  });

  // Neither has a fixed width, as Chrome may start a layout at a scroller of a fixed size, and then nothing says which
  // of the two scrolls first.
  await run("a scroller in another", () => {
    const outer = (inner) => `<div id=o style="${SCROLLER}; height: 200px; width: auto"><div id=before style="height:`
      + ` 50px"></div>${inner}<div style="height: 900px"></div></div>`;
    const steps = {
      "more in the inner one": ($) => grow($),
      "more before it": ($) => { $("before").style.height = "80px"; },
      both: ($) => {
        grow($);
        $("before").style.height = "80px";
      },
      "the inner one scrolls between": ($) => {
        $("before").style.height = "80px";
        $("s").scrollTop = 130;
        grow($);
      },
      "the outer one scrolls between": ($) => {
        grow($);
        $("o").scrollTop = 90;
        $("before").style.height = "80px";
      },
      "the inner one goes": ($) => {
        $("before").style.height = "80px";
        $("s").remove();
      },
    };
    return entriesOf(["", "overflow-anchor: none"], (style) =>
      entriesOf(Object.keys(steps), (name) =>
        holding(outer(`<div id=s style="${SCROLLER}; width: auto; ${style}">${LIST}</div>`), ($) => {
          const [s, o] = [$("s"), $("o")];
          s.scrollTop = 120;
          o.scrollTop = 70;
          steps[name]($);
          return `${s.scrollTop} ${o.scrollTop}`;
        })));
  });

  await run("fractions of a pixel", () =>
    entriesOf(["60.4", "60.5", "60.6", "61", "61.3", "59.7", "59.4"], (height) =>
      entriesOf(["0", "0.3", "0.5"], (more) =>
        list((s, $) => {
          $("b0").style.height = `${40 + Number(more)}px`;
          s.scrollTop = 120;
          $("room").style.height = `${height}px`;
          return s.scrollTop;
        }))));

  await run("lines that wrap as the scroller narrows", () =>
    list((s) => {
      s.scrollTop = 45;
      s.style.width = "60px";
      return s.scrollTop;
    }, "font-size: 0; line-height: 0",
    "<b style='display: inline-block; width: 45px; height: 20px; vertical-align: top'></b>".repeat(40)));

  await run("writing modes", () => {
    const modes = ["horizontal-tb", "vertical-rl", "vertical-lr", "sideways-rl", "sideways-lr"];
    return entriesOf(modes, (mode) =>
      entriesOf(["ltr", "rtl"], (direction) =>
        holding(
          `<div id=s style="${SCROLLER}; writing-mode: ${mode}; direction: ${direction}">`
          + [0, 1, 2, 3, 4, 5, 6, 7].map((i) => `<div id=b${i} style="block-size: 40px"></div>`).join("") + "</div>",
          ($) => {
            const s = $("s");
            const at = () => `${s.scrollLeft},${s.scrollTop}`;
            const by = { "horizontal-tb": [0, 90], "vertical-rl": [-90, 0], "sideways-rl": [-90, 0] }[mode] ?? [90, 0];
            s.scrollTo(...by);
            $("b0").style.blockSize = "65px";
            const more = at();
            $("b1").style.blockSize = "11px";
            return `${more} ${at()}`;
          })));
  });

  // The styles that turn it off, for the box that is held, one around it, the scroller, and one that is neither.
  const STYLES = [
    "color: red", "opacity: 0.5", "width: 90px", "height: 45px", "min-width: 1px", "min-height: 1px",
    "max-width: 900px", "max-height: 900px", "margin-left: 1px", "margin-top: 1px", "padding-left: 1px",
    "padding-top: 1px", "border-top: 1px solid", "position: relative", "position: absolute", "top: 1px", "left: 1px",
    "bottom: 1px", "inset-inline-end: 1px", "display: flow-root", "display: flex", "float: left", "transform: scale(1)",
    "transform: translateX(1px)", "translate: 1px", "rotate: 1deg", "scale: 1.01", "perspective: 100px",
    "transform-origin: 0 0", "offset-path: path('M0,0')", "will-change: transform", "filter: blur(1px)",
    "line-height: 30px", "font-size: 20px", "box-sizing: border-box", "overflow-anchor: none", "overflow: hidden",
    "contain-intrinsic-size: 1px 1px", "contain: layout", "z-index: 1", "aspect-ratio: 1", "zoom: 1.5",
    "visibility: hidden", "order: 1", "direction: rtl", "text-align: right", "column-count: 1", "background: red",
  ];
  const styled = (f) => entriesOf(["c1", "b1", "s", "b2"], (id) =>
    entriesOf(STYLES, (style) =>
      list(async (s, $) => {
        await f(s, $, () => { $(id).style.cssText += `; ${style}`; });
        return s.scrollTop;
      })));
  await run("a style that changes in the same layout", () =>
    styled((s, $, change) => {
      change();
      grow($);
    }));
  await run("a style that changes after that layout has begun to hold on", () =>
    styled((s, $, change) => {
      $("room").style.height = "61px";
      s.scrollTop;
      change();
      grow($);
    }));
  // Chrome lays nothing out for some of them.
  await run("a style that changes a layout before", () =>
    styled((s, $, change) => {
      change();
      s.scrollTop;
      grow($);
    }));

  // Chrome lays the box out for none of these but those that start or end a stacking context, so that what such a style
  // turns off stays off until something else lays it out, be it in the same layout or in a later one.
  const without_layout = (is_after) => {
    const styles = {
      "a transform": ["transform: translateX(1px)", "transform: translateX(2px)"],
      "a first transform": ["", "transform: translateX(1px)"],
      "a transform that goes": ["transform: translateX(1px)", "transform: none"],
      "a first transform of a stacking context": ["opacity: 0.5", "transform: translateX(1px)"],
      translate: ["translate: 1px", "translate: 2px"],
      "offset-distance": ["offset: path('M0,0 L9,0')", "offset-distance: 10%"],
      perspective: ["perspective: 100px", "perspective: 200px"],
      "transform-origin": ["", "transform-origin: 0 0"],
      opacity: ["opacity: 0.5", "opacity: 0.6"],
      "top of a static box": ["", "top: 1px"],
      "left of a relative box": ["position: relative; left: 1px", "left: 2px"],
      "height, which has one": ["", "height: 41px"],
    };
    const changes = {
      nothing: () => {},
      "a frame": frame,
      "a layout of what is in it": (s, $) => { $("c1").style.height = "12px"; },
      "a layout of another": (s, $) => { $("b3").style.width = "50px"; },
      "a color": (s, $) => { $("b1").style.color = "red"; },
      "a width of its own": (s, $) => { $("b1").style.width = "80px"; },
      "a width of the scroller": (s) => { s.style.width = "80px"; },
      "a scroll": (s) => { s.scrollTop += 1; },
    };
    return entriesOf(Object.keys(styles), (style) =>
      entriesOf(Object.keys(changes), (name) =>
        list(async (s, $) => {
          const [from, to] = styles[style];
          $("b1").style.cssText += `; ${from}`;
          $("room").style.height = "61px";
          s.scrollTop;
          $("b1").style.cssText += `; ${to}`;
          if (is_after) s.scrollTop;
          await changes[name](s, $);
          s.scrollTop;
          grow($);
          const first = s.scrollTop;
          $("room").style.height = "120px";
          return `${first} ${s.scrollTop}`;
        })));
  };
  await run("a style without a layout of its own, and what comes after it", () => without_layout(true));
  await run("a style without a layout of its own, and what comes with it", () => without_layout(false));

  // The same for a box around the one that is held, whose `left` changes, and for others further down in it.
  await run("such a style around the box that is held, and what changes in it", async () => {
    const LEFT = "left: 2px";
    const TRANSFORM = "transform: translateX(2px)";
    const HEIGHT = "height: 12px";
    const changes = {
      "nothing": {},
      "the left of another": { inner: LEFT },
      "a transform of another": { inner: TRANSFORM },
      "a height further down": { innermost: HEIGHT },
      "a height in what gets a left": { inner: LEFT, innermost: HEIGHT },
      "a height in what gets a transform": { inner: TRANSFORM, innermost: HEIGHT },
      "a left between": { middle: LEFT },
      "a transform between, and a height": { middle: TRANSFORM, innermost: HEIGHT },
      "a transform between, and a left": { middle: TRANSFORM, inner: LEFT },
      "transforms between and further down": { middle: TRANSFORM, inner: TRANSFORM },
      "the left of an absolute box": { absolute: LEFT },
      "a transform of an absolute box": { absolute: TRANSFORM },
      "the height of an absolute box": { absolute: HEIGHT },
    };
    const relative = (id, style, content) =>
      `<div id=${id} style="position: relative; left: 1px; ${style}">${content}</div>`;
    const moved = "transform: translateX(1px)";
    const markup = "<div id=room style='height: 60px'></div>" + relative("outer", "",
      `<div style="height: 120px"></div>${relative("middle", moved,
        relative("inner", moved, "<div id=innermost style='height: 10px'></div>"))}
        <div id=absolute style="position: absolute; left: 1px; height: 10px; ${moved}"></div>`)
      + "<div style='height: 600px'></div>";
    const values = (style, is_after) =>
      entriesOf(Object.keys(changes), (name) =>
        list((s, $) => {
          if (style === TRANSFORM) $("outer").style.transform = "translateX(1px)";
          $("room").style.height = "61px";
          s.scrollTop;
          $("outer").style.cssText += `; ${style}`;
          if (is_after) s.scrollTop;
          for (const [id, change] of Object.entries(changes[name])) $(id).style.cssText += `; ${change}`;
          s.scrollTop;
          grow($);
          return s.scrollTop;
        }, "", markup));
    return {
      "with a left": await values(LEFT, false),
      "with a transform": await values(TRANSFORM, false),
      "after a left": await values(LEFT, true),
      "after a transform": await values(TRANSFORM, true),
    };
  });
  // Which other styles have Chrome lay the box out as they change together with a transform.
  await run("a transform that changes with another style", () => {
    const from = "position: relative; transform: translateX(1px); z-index: 1; border: 1px solid; font-size: 10px";
    const styles = [
      "z-index: 2", "z-index: auto", "visibility: hidden", "visibility: collapse", "opacity: 0.5", "color: red",
      "background: red", "background-image: linear-gradient(red, blue)", "border-color: red", "border-style: dashed",
      "border-style: hidden", "border-width: 2px", "border-radius: 3px", "outline: 1px solid", "box-shadow: 1px 1px",
      "text-shadow: 1px 1px", "text-decoration: underline", "text-transform: uppercase", "font-size: 11px",
      "letter-spacing: 1px", "line-height: 20px", "cursor: pointer", "pointer-events: none", "filter: blur(1px)",
      "backdrop-filter: blur(1px)", "clip-path: inset(1px)", "mask-image: linear-gradient(red, blue)",
      "mix-blend-mode: multiply", "isolation: isolate", "will-change: opacity", "contain: paint", "object-fit: cover",
      "resize: both", "user-select: none", "scroll-snap-align: start", "scroll-margin: 1px",
      "overscroll-behavior: none", "scrollbar-color: red blue", "scrollbar-width: thin", "column-rule: 1px solid",
      "column-gap: 1px",
      "overflow: clip", "overflow-anchor: auto", "order: 1", "caret-color: red", "accent-color: red",
      "color-scheme: dark", "transform-style: preserve-3d", "backface-visibility: hidden", "counter-reset: a",
      "--a: 1", "left: 1px", "transition: all 9s", "container-name: a", "view-transition-name: a", "stroke: red",
      "text-align: right", "white-space: pre", "word-spacing: 1px", "tab-size: 3", "width: 80px", "height: 41px",
    ];
    return entriesOf(styles, (style) =>
      list((s, $) => {
        $("b1").style.cssText += `; ${from}`;
        $("room").style.height = "61px";
        s.scrollTop;
        const top = s.scrollTop;
        $("b1").style.cssText += `; transform: translateX(2px); ${style}`;
        s.scrollTop;
        grow($);
        return s.scrollTop - top;
      }));
  });
  await run("such a style of other kinds of boxes", () => {
    const styles = {
      "left": ["position: relative; left: 1px", "left: 2px"],
      "a transform": ["transform: translateX(1px)", "transform: translateX(2px)"],
      "transform-origin": ["", "transform-origin: 0 0"],
      "left and a color": ["position: relative; left: 1px", "left: 2px; color: red"],
    };
    const changes = {
      "nothing": () => {},
      "a height in it": ($) => { $("c").style.height = "12px"; },
      "a height beside it": ($) => { $("d").style.height = "12px"; },
      "a width around it": ($) => { $("h").parentNode.style.width = "70px"; },
    };
    const around = (style, held = "") => `<div style="${style}">
      <div id=h style="height: 80px; ${held}"><div id=c style="height: 10px"></div></div>
      <div id=d style="height: 10px"></div></div>`;
    const kinds = {
      "a block": around(""),
      "a block with a width": around("", "width: 50px"),
      "a block with a text": `<div id=h style="height: 80px; ${LINES}">x<div id=c style="height: 10px"></div></div>
        <div id=d style="height: 10px"></div>`,
      "an item of a row": around("display: flex", "width: 50px"),
      "a stretched item of a row": around("display: flex; height: 80px", "width: 50px; height: auto"),
      "an item of a column": around("display: flex; flex-direction: column"),
      "a growing item of a column": around("display: flex; flex-direction: column; height: 90px",
        "height: auto; flex: 1"),
      "an item of a grid": around("display: grid"),
      "a stretched item of a grid": around("display: grid; grid-template-rows: 80px 10px", "height: auto"),
      "a cell": `<table cellspacing=0><tr><td id=h style="height: 80px; padding: 0; width: 30px">
        <div id=c style="height: 10px"></div></td><td><div id=d style="height: 10px"></div></td></tr></table>`,
      "an inline-block": `<div style="${LINES}"><span id=h style="display: inline-block; width: 50px; height: 80px">
        <div id=c style="height: 10px"></div></span><div id=d style="height: 10px"></div></div>`,
      "a float": around("display: flow-root", "float: left; width: 50px"),
      "a box in columns": around("columns: 1"),
    };
    return entriesOf(Object.keys(kinds), (kind) =>
      entriesOf(Object.keys(styles), async (style) => {
        const values = [];
        for (const change of Object.values(changes)) {
          values.push(await list((s, $) => {
            const [from, to] = styles[style];
            $("h").style.cssText += `; ${from}`;
            $("room").style.height = "101px";
            s.scrollTop;
            const top = s.scrollTop;
            $("h").style.cssText += `; ${to}`;
            change($);
            s.scrollTop;
            $("room").style.height = "121px";
            return s.scrollTop - top;
          }, "", `<div id=room style="height: 100px"></div>${kinds[kind]}<div style="height: 600px"></div>`));
        }
        return values.join(" ");
      }));
  });
  await run("a layer that comes or goes with such a style", () => {
    const HIDDEN = "backface-visibility: hidden";
    const styles = {
      "none": ["", ""],
      "one that comes": ["", HIDDEN],
      "one that goes": [HIDDEN, "backface-visibility: visible"],
      "one that comes beside a color": ["", `${HIDDEN}; color: red`],
      "a box that clips": ["overflow: hidden", HIDDEN],
      "a relative box": ["position: relative", HIDDEN],
      "a box with a transform": ["transform: translateX(1px)", HIDDEN],
    };
    return entriesOf(Object.keys(styles), (name) =>
      list((s, $) => {
        const [from, to] = styles[name];
        $("b1").style.cssText += `; ${from}`;
        s.scrollTop;
        $("room").style.height = "61px";
        const top = s.scrollTop;
        $("b1").style.cssText += `; transform-origin: 0 0; ${to}`;
        s.scrollTop;
        $("room").style.height = "81px";
        return s.scrollTop - top;
      }));
  });
  await run("such a style around a box that Chrome lays out alone", () => {
    const SIZE = "width: 50px; height: 40px";
    const ALONG_X = "overflow-x: auto; overflow-y: clip";
    const boxes = {
      "in the flow": "height: 40px",
      "contain: strict": "contain: strict; height: 40px",
      "contain: size layout": "contain: size layout; height: 40px",
      "contain: size": "contain: size; height: 40px",
      "a size of its own": `position: relative; overflow: hidden; ${SIZE}`,
      "no layer of its own": `overflow: hidden; ${SIZE}`,
      "nothing that clips": `position: relative; ${SIZE}`,
      "one that clips along one axis": `position: relative; overflow-x: clip; ${SIZE}`,
      "a width in percent": `position: relative; overflow: hidden; width: 50%; height: 40px`,
      "a height of its content": `position: relative; overflow: hidden; width: 50px`,
      "an absolute box": `position: absolute; left: 0; top: 0; overflow: hidden; ${SIZE}`,
      "an absolute box where it would be": `position: absolute; overflow: hidden; ${SIZE}`,
      "an item of a row": `position: relative; overflow: hidden; ${SIZE}`,
      "an item of a grid": `position: relative; overflow: hidden; ${SIZE}`,
      "a box in columns": `position: relative; overflow: hidden; ${SIZE}`,
      "one that a sticky box is in": "contain: strict; height: 40px",
      "a scroller that a sticky box is in": `position: relative; overflow: hidden; ${SIZE}`,
      "one that a sticky box without an inset is in": "contain: strict; height: 40px",
      "a scroller along x that a box sticks in along y": `position: relative; ${ALONG_X}; ${SIZE}`,
      "a scroller along x that a box sticks in along x": `position: relative; ${ALONG_X}; ${SIZE}`,
      "one around a scroller along x that a box sticks in along y": "contain: strict; height: 40px",
      "one that a box that snaps is in": "contain: strict; height: 40px",
      "a scroller along x that a box that snaps is in": `position: relative; ${ALONG_X}; ${SIZE}`,
      "a box with an absolute one in it": `overflow: hidden; backface-visibility: hidden; ${SIZE}`,
    };
    const held = {
      "an item of a row": "display: flex",
      "an item of a grid": "display: grid",
      "a box in columns": "columns: 1",
    };
    const sticky = (inset) => `<div style="position: sticky; ${inset}"></div>`;
    const SNAPS = '<div style="scroll-snap-align: start"></div>';
    const inside = {
      "one that a sticky box is in": sticky("top: 0"),
      "a scroller that a sticky box is in": sticky("top: 0"),
      "one that a sticky box without an inset is in": sticky(""),
      "a scroller along x that a box sticks in along y": sticky("top: 0"),
      "a scroller along x that a box sticks in along x": sticky("left: 0"),
      "one around a scroller along x that a box sticks in along y": `<div style="${ALONG_X}">${sticky("top: 0")}</div>`,
      "one that a box that snaps is in": SNAPS,
      "a scroller along x that a box that snaps is in": SNAPS,
      "a box with an absolute one in it": '<i style="position: absolute"></i>',
    };
    const changes = {
      "alone": () => {},
      "a height beside it": ($) => { $("d").style.height = "12px"; },
      "a height around the scroller": ($, root) => { root.style.height = "300px"; },
      "an inset of the box that is held": ($) => { $("h").style.left = "1px"; },
    };
    return entriesOf(Object.keys(boxes), async (name) => {
      const values = [];
      const markup = `<div id=room style="height: 120px"></div>
        <div id=h style="height: 80px; position: relative; ${held[name] ?? ""}">
        <div style="${boxes[name]}"><div id=c style="height: 10px"></div>${inside[name] ?? ""}</div></div>
        <div id=d style="height: 10px"></div><div style="height: 600px"></div>`;
      for (const change of Object.values(changes)) {
        values.push(await list((s, $, root) => {
          $("h").style.transform = "translateX(1px)";
          s.scrollTop;
          $("room").style.height = "121px";
          s.scrollTop;
          const top = s.scrollTop;
          $("h").style.transform = "translateX(2px)";
          $("c").style.height = "12px";
          change($, root);
          s.scrollTop;
          $("room").style.height = "141px";
          return s.scrollTop - top;
        }, "", markup));
      }
      return values.join(" ");
    });
  });
  {
    const box = (id, width) => `<b ${id} style="display: inline-block; width: ${width}px; height: 40px;
      vertical-align: top"></b>`;
    const HELD = box("id=h", 30);
    const LAST = `<i id=t>yy</i>${box("id=m", 5)}<br>zz`;
    const rows = (count) => "xx<br>".repeat(count);
    const breaks = `${rows(1)}${HELD}<br>${rows(6)}${LAST}`;
    const changes = {
      "nothing": () => {},
      "a width": ($) => { $("m").style.width = "6px"; },
      "a text": ($) => { $("t").firstChild.data = "yyy"; },
      "a text at the end": ($) => { $("b").append("w"); },
      "a style of a text": ($) => { $("t").style.letterSpacing = "1px"; },
    };
    // The style of the block, what is in it, and the style of the box around it.
    const below = (kinds) => entriesOf(Object.keys(kinds), (kind) => {
      const [style, lines, around = ""] = kinds[kind];
      return entriesOf(Object.keys(changes), (name) =>
        list((s, $) => {
          $("h").style.transform = "translateX(1px)";
          s.scrollTop;
          $("room").style.height = "81px";
          const top = s.scrollTop;
          $("h").style.transform = "translateX(2px)";
          changes[name]($);
          s.scrollTop;
          $("room").style.height = "101px";
          return s.scrollTop - top;
        }, "", `<div id=room style="height: 80px"></div><div style="${around}">
          <div id=b style="font-size: 10px; line-height: 40px; ${style}">${lines}</div></div>
          <div style="height: 600px"></div>`));
    });
    await run("a transform of a box in a line, and what changes further down in its block", () => below({
      "lines that break": ["", breaks],
      "a text beside it": ["", `${rows(1)}a${HELD}b<br>${rows(6)}${LAST}`],
      "lines that wrap": ["width: 90px", box("", 30).repeat(3) + HELD + box("", 30).repeat(26) + LAST],
      "a box on the baseline": ["", breaks.replace("vertical-align: top", "")],
      "a block of a fixed size": ["width: 90px; height: 500px", breaks],
      "many lines": ["", `${rows(1)}${HELD}<br>${rows(60)}${LAST}`],
      "an item of a column": ["", breaks, "display: flex; flex-direction: column"],
      "an item of a row": ["", breaks, "display: flex"],
    }));
    await run("a transform of a box in a line of a block with a formatting context of its own", () => below({
      "flow-root": ["display: flow-root", breaks],
      "overflow: hidden": ["overflow: hidden", breaks],
      "an inline-block": ["display: inline-block", breaks],
      "a float": ["float: left", breaks],
      "contain: content": ["contain: content", breaks],
    }));
  }
  await run("such a style of an inline box around the text that is held", () => {
    const styles = {
      "left": ["position: relative; left: 1px", "left: 2px"],
      "top of a static box": ["", "top: 1px"],
      "a transform": ["", "transform: translateX(1px)"],
    };
    const changes = {
      "nothing": () => {},
      "a color of its block": ($) => { $("b").style.color = "red"; },
      "a padding of its block": ($) => { $("b").style.paddingLeft = "1px"; },
      "a height in its block": ($) => { $("a").style.height = "6px"; },
      "a height of another": ($) => { $("other").style.height = "601px"; },
    };
    const markup = `<div id=room style="height: 60px"></div>
      <div id=b style="${LINES}"><span id=i>${"x<br>".repeat(20)}
      <b id=a style="display: inline-block; width: 5px; height: 5px"></b></span></div>
      <div id=other style="height: 600px"></div>`;
    return entriesOf(Object.keys(styles), (style) =>
      entriesOf(Object.keys(changes), (name) =>
        list((s, $) => {
          const [from, to] = styles[style];
          $("i").style.cssText = from;
          $("room").style.height = "61px";
          s.scrollTop;
          $("i").style.cssText += `; ${to}`;
          changes[name]($);
          s.scrollTop;
          grow($);
          return s.scrollTop;
        }, "", markup)));
  });

  await run("overflow-anchor that changes", () => {
    const none = (e) => { e.style.overflowAnchor = "none"; };
    const steps = {
      "of the scroller, and back": (s, $) => {
        none(s);
        grow($);
        s.scrollTop;
        s.style.overflowAnchor = "";
        $("room").style.height = "100px";
      },
      "of the one that is held": (s, $) => {
        $("room").style.height = "61px";
        s.scrollTop;
        none($("b1"));
        $("b1").style.height = "50px";
        grow($);
      },
    };
    return entriesOf(Object.keys(steps), (name) =>
      list((s, $) => {
        steps[name](s, $);
        return s.scrollTop;
      }));
  });

  await run("a position that changes beside it", () =>
    entriesOf(["b0", "b1", "b3"], (id) =>
      entriesOf(["absolute", "fixed", "relative", "sticky"], (position) =>
        list((s, $) => {
          $(id).style.position = position;
          grow($);
          const there = s.scrollTop;
          $(id).style.position = "";
          $("room").style.height = "100px";
          return `${there} ${s.scrollTop}`;
        }))));

  // What comes first.

  await run("the element that has the focus", () => {
    const elements = {
      "a contenteditable div": "<div id=f contenteditable></div>",
      "plaintext-only": "<div id=f contenteditable=plaintext-only></div>",
      "one in a contenteditable div": "<div contenteditable><div id=f tabindex=0></div></div>",
      "a div": "<div id=f tabindex=0></div>",
      "a button": "<button id=f></button>",
      "a text field": "<input id=f>",
      "a textarea": "<textarea id=f></textarea>",
      "one in a sticky box": "<div style='position: sticky; top: 0'><div id=f contenteditable></div></div>",
      "one in a box without anchors": "<div style='overflow-anchor: none'><div id=f contenteditable></div></div>",
      "an inline one": "<div><i id=f contenteditable></i></div>",
    };
    return entriesOf(Object.keys(elements), (name) =>
      list((s, $) => {
        const f = $("f");
        f.style.cssText += "; display: block; height: 10px; margin: 0; border: 0; padding: 0; box-sizing: border-box";
        s.scrollTop = 60;
        f.focus({ preventScroll: true });
        // Between the first box that shows and the one with the focus.
        $("b1").before(fromMarkup("<div style='height: 13px'></div>"));
        const with_focus = s.scrollTop;
        f.blur();
        $("b1").before(fromMarkup("<div style='height: 17px'></div>"));
        return `${with_focus} ${s.scrollTop}`;
      }, "", LIST.replace("<div id=b2", `${elements[name]}<div id=b2`)));
  });

  await run("a command of an editor in its scroller", () => {
    const line = "<div style='height: 20px; line-height: 20px; font-size: 10px'>x</div>";
    return entriesOf(["insertParagraph", "insertText", "delete"], (command) =>
      holding(`<div id=s contenteditable style="${SCROLLER}">${line.repeat(20)}</div>`, ($) => {
        const s = $("s");
        s.focus({ preventScroll: true });
        s.scrollTop = 50;
        getSelection().collapse(s.children[4].firstChild, 1);
        const done = document.execCommand(command, false, "y");
        const there = s.scrollTop;
        s.prepend(fromMarkup("<div style='height: 5px'></div>"));
        const later = s.scrollTop;
        s.blur();
        getSelection().removeAllRanges();
        return `${done} ${s.childElementCount} ${there} ${later}`;
      }));
  });

  // The events, and scrolls that run.

  const heardOf = async (target, f, waits = settled) => {
    const heard = [];
    const listener = (e) => heard.push(`${e.type} at ${(target.scrollingElement ?? target).scrollTop}`);
    target.addEventListener("scroll", listener);
    target.addEventListener("scrollend", listener);
    await f(heard);
    await waits();
    target.removeEventListener("scroll", listener);
    target.removeEventListener("scrollend", listener);
    return heard;
  };
  await run("events", () => {
    const changes = {
      "a task": (s, $) => grow($),
      "a task that reads the offset": (s, $) => {
        grow($);
        s.scrollTop;
      },
      "a frame": async (s, $, heard) => {
        await frame();
        heard.push("frame");
        grow($);
        for (let i = 0; i < 3; ++i) {
          await frame();
          heard.push("frame");
        }
      },
      "a scroll event's listener": (s, $) => {
        s.addEventListener("scroll", () => grow($), { once: true });
        s.scrollTop = 130;
      },
      "a scroll in the same task": (s, $) => {
        grow($);
        s.scrollTop = 170;
      },
      "there and back": (s, $) => {
        grow($);
        s.scrollTop;
        $("room").style.height = "60px";
        s.scrollTop;
      },
      "nothing moves": (s, $) => { $("rest").style.height = "700px"; },
    };
    return entriesOf(Object.keys(changes), (name) =>
      list(async (s, $) => {
        await settled();
        return await heardOf(s, (heard) => changes[name](s, $, heard));
      }));
  });

  const ended = (target) => new Promise((resolve) => target.addEventListener("scrollend", resolve, { once: true }));
  await run("a smooth scroll that a layout moves", () =>
    entriesOf([1, 3], (frames) =>
      list(async (s, $) => {
        await settled();
        const end = ended(s);
        s.scrollTo({ top: 420, behavior: "smooth" });
        for (let i = 0; i < frames; ++i) await frame();
        grow($);
        await end;
        await settled();
        return s.scrollTop;
      })));

  // One to an area that moves meanwhile ends where the area was, and the next layout that moves an area goes to it. The
  // areas stand 150px from one to the next, so the scroll is long enough for a busy machine.
  await run("a smooth scroll to an area that a layout moves", () =>
    entriesOf(["auto", "none"], (anchor) =>
      list(async (s, $) => {
        await settled();
        const end = ended(s);
        s.scrollTo({ top: 1260, behavior: "smooth" });
        for (let i = 0; i < 2; ++i) await frame();
        grow($);
        await end;
        const offsets = [s.scrollTop];
        await settled();
        s.style.outline = "1px solid";
        offsets.push(s.scrollTop);
        $("room").style.height = "100px";
        offsets.push(s.scrollTop);
        return offsets.join(" ");
      }, `scroll-snap-type: y mandatory; overflow-anchor: ${anchor}`, "<div id=room style='height: 60px'></div>"
        + "<div style='height: 60px; margin-bottom: 90px; scroll-snap-align: start'></div>".repeat(10)
        + "<div style='height: 600px'></div>")));

  await run("a scroller that snaps", () => {
    const changes = {
      "more before it": grow,
      "it grows": ($) => { $("b2").style.height = "70px"; },
      "it goes": ($) => { $("b2").remove(); },
      "it aligns no more, and more before it": ($) => {
        $("b2").style.scrollSnapAlign = "none";
        grow($);
      },
    };
    return entriesOf(["y mandatory", "y proximity"], (type) =>
      entriesOf(Object.keys(changes), (name) =>
        list(async (s, $) => {
          s.scrollTop = 145;
          const before = s.scrollTop;
          changes[name]($);
          const after = s.scrollTop;
          await settled();
          return `${before} ${after} ${s.scrollTop}`;
        }, `scroll-snap-type: ${type}`, LIST.replaceAll("height: 40px", "height: 40px; scroll-snap-align: start"))));
  });

  await run("a scroll-initial-target", () =>
    entriesOf(["before a scroll", "after one"], (when) =>
      holding(`<div id=s style="${SCROLLER}">`
        + `${LIST.replace("id=b2 style=\"", "id=b2 style=\"scroll-initial-target: nearest; ")}</div>`, ($) => {
        const s = $("s");
        const start = s.scrollTop;
        if (when === "after one") s.scrollTop = start - 3;
        grow($);
        return `${start} ${s.scrollTop}`;
      })));

  // Another zoom of a scroller, its own or that of a box around it, keeps what shows at its start.
  await run("a zoom that changes", () => {
    const changes = {
      "of the scroller": (s) => { s.style.zoom = 2; },
      "of a box around it": (s, $, root) => { root.style.zoom = 2; },
      "there and back": (s) => {
        s.style.zoom = 2;
        s.scrollTop;
        s.style.zoom = "";
      },
      "there and back in one layout": (s) => {
        s.style.zoom = 2;
        s.style.zoom = "";
      },
      "as the content reaches less far": (s, $) => {
        s.style.zoom = 2;
        for (const id of ["b3", "b4", "rest"]) $(id).remove();
      },
    };
    return entriesOf(["none", "auto"], (anchor) =>
      entriesOf(Object.keys(changes), (name) =>
        list(async (s, $, root) => {
          s.scrollTop = 110;
          await settled();
          const heard = await heardOf(s, () => changes[name](s, $, root));
          return `${s.scrollTop}: ${heard.join(", ")}`;
        }, `overflow-anchor: ${anchor}`)));
  });

  // Trees of other kinds.

  await run("a shadow tree", () =>
    entriesOf(["the scroller in it", "the scroller around it", "a slot"], (kind) =>
      holding(
        kind === "the scroller around it" ? `<div id=s style="${SCROLLER}"><div id=h></div></div>` : "<div id=h></div>",
        ($) => {
          const host = $("h");
          const shadow = host.attachShadow({ mode: "open" });
          if (kind === "a slot") {
            shadow.innerHTML = `<div id=s style="${SCROLLER}"><slot></slot></div>`;
            host.innerHTML = LIST;
          } else {
            shadow.innerHTML = kind === "the scroller in it" ? `<div id=s style="${SCROLLER}">${LIST}</div>` : LIST;
          }
          const s = $("s") ?? shadow.getElementById("s");
          s.scrollTop = 120;
          (shadow.getElementById("room") ?? $("room")).style.height = "90px";
          return s.scrollTop;
        },
      )));

  // The viewport.

  const TALL = "<div id=room style='height: 700px'></div><div id=a style='height: 100px'></div>"
    + "<div id=b style='height: 5000px'></div>";
  await run("the viewport", () => {
    const [html, body] = [document.documentElement, document.body];
    const steps = {
      "more before": () => {},
      "none for the body": () => { body.style.overflowAnchor = "none"; },
      "none for the root": () => { html.style.overflowAnchor = "none"; },
      "none for the body, that gives it its overflow": () => {
        body.style.overflow = "hidden";
        body.style.overflowAnchor = "none";
      },
      "none for the root, where the body gives it its overflow": () => {
        body.style.overflow = "hidden";
        html.style.overflowAnchor = "none";
      },
      "none for the body, as the root has an overflow": () => {
        html.style.overflow = "hidden";
        body.style.overflowAnchor = "none";
      },
      "a style of the root": () => { html.style.paddingLeft = "1px"; },
      "a style of the body": () => { body.style.paddingLeft = "1px"; },
      "a position of the body": () => { body.style.position = "relative"; },
    };
    return entriesOf(Object.keys(steps), (name) =>
      holding(TALL, ($) => {
        scrollTo(0, 750);
        try {
          steps[name]();
          $("room").style.height = "760px";
          const there = scrollY;
          $("room").style.height = "800px";
          return `${there} ${scrollY}`;
        } finally {
          for (const e of [html, body]) {
            for (const p of ["overflow", "overflow-anchor", "padding-left", "position"]) e.style.removeProperty(p);
          }
        }
      }));
  });
  await run("events of the viewport", () =>
    holding(TALL, async ($) => {
      scrollTo(0, 750);
      await settled();
      return await heardOf(document, () => { $("room").style.height = "760px"; });
    }));

  await run("a frame", () => {
    const steps = {
      "more in it": (d) => { d.getElementById("room").style.height = "760px"; },
      "more before it": (d, $) => { $("before").style.height = "860px"; },
      both: (d, $) => {
        $("before").style.height = "860px";
        d.getElementById("room").style.height = "760px";
      },
      "it gets another size": (d, $, iframe) => { iframe.style.height = "150px"; },
      "it gets another zoom": (d, $, iframe) => { iframe.style.zoom = 2; },
    };
    return entriesOf(Object.keys(steps), (name) =>
      holding("<div id=before style='height: 800px'></div><iframe id=f style='display: block; border: 0; width: 200px;"
        + " height: 200px'></iframe><div style='height: 5000px'></div>", async ($) => {
        const iframe = $("f");
        const loaded = new Promise((resolve) => iframe.addEventListener("load", resolve, { once: true }));
        iframe.srcdoc = `<!doctype html><style>html { overflow: hidden } body { margin: 0 }</style>${TALL}`;
        await loaded;
        const [d, view] = [iframe.contentDocument, iframe.contentWindow];
        view.scrollTo(0, 750);
        scrollTo(0, 850);
        await settled();
        const heard = await heardOf(d, () => steps[name](d, $, iframe));
        return `${view.scrollY} ${scrollY}: ${heard.join(", ")}`;
      }));
  });

  return JSON.stringify(cases);
})()
