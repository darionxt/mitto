// Scrolling into view in a Page that a Session opened at an empty page, which tests/test_page_scrolling.py runs and
// compares with what Chrome 157 gave for the same script on the same page, in tests/data/scroll_into_view_cases.json:
// how far scrollIntoView(), scrollIntoViewIfNeeded(), focus() and reportValidity() scroll each box and frame around an
// element, and the events and promises of it. Its value is a promise of the record as JSON, each case's value or error
// by name. No case has text whose size shows, or depends on how large the window is.

(async () => {
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = await f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
  };
  const FRAME = 1000 / 60;
  // When the latest frame was due, and whether one came so late that what is heard may come in another order.
  let last_frame = 0;
  let is_late = false;
  const frame = () =>
    new Promise((resolve) => requestAnimationFrame((time) => {
      last_frame = time;
      resolve();
    }));
  const task = () => new Promise((resolve) => setTimeout(resolve, 0));
  // A task after all that earlier scrolls and layouts still had to tell.
  const settled = async () => {
    for (let i = 0; i < 4; ++i) await frame();
    await task();
  };
  // Runs `f` with `markup` in the document until it ends, and leaves the viewport where it starts. A busy machine may
  // hold a frame back, and `f` then runs again.
  const holding = async (markup, f) => {
    for (let tries = 1; ; ++tries) {
      is_late = false;
      const root = document.createElement("div");
      root.innerHTML = markup;
      document.body.append(root);
      try {
        const value = await f((id) => root.querySelector(`#${id}`), root);
        if (!is_late || tries === 5) return value;
      } finally {
        root.remove();
        scrollTo({ left: 0, top: 0, behavior: "instant" });
        await settled();
      }
    }
  };
  const at = (e) => `${e.scrollLeft},${e.scrollTop}`;
  const viewportAt = (w = window) => `${w.scrollX},${w.scrollY}`;
  const entries = (names, f) => Object.fromEntries(names.map((name) => [name, f(name)]));
  // The same for what takes its time, one after the other.
  const entriesOf = async (names, f) => {
    const values = {};
    for (const name of names) values[name] = await f(name);
    return values;
  };

  // A scroller of 100px by 100px around a target of 30px by 20px that is 400px from its left and 500px from its top.
  const SCROLLER = "position: relative; width: 100px; height: 100px; overflow: hidden";
  const TARGET = "position: absolute; left: 400px; top: 500px; width: 30px; height: 20px";
  const CONTENT = "<div style='width: 1000px; height: 1100px'></div>";
  const scroller = (style = "", target = "") =>
    `<div id=s style="${SCROLLER}; ${style}">${CONTENT}<div id=t tabindex=0 style="${TARGET}; ${target}"></div></div>`;
  // Where the scroller is once `f` has scrolled it from `from`.
  const from = ($, [left, top], f) => {
    $("s").scrollTo({ left, top, behavior: "instant" });
    f($("t"));
    return at($("s"));
  };
  const POSITIONS = ["start", "center", "end", "nearest", "auto"];
  // Offsets at which the target is after, before, in and across an edge of what shows.
  const OFFSETS = [[0, 0], [700, 800], [350, 450], [390, 490], [415, 510], [315, 410], [310, 810]];

  // The alignments.

  await run("block and inline", () =>
    holding(scroller(), ($) =>
      entries(POSITIONS, (block) =>
        POSITIONS.map((inline) => from($, [1, 2], (t) => t.scrollIntoView({ block, inline }))).join(" "),
      )));

  await run("from each offset", () =>
    holding(scroller(), ($) =>
      entries(POSITIONS, (block) =>
        OFFSETS.map((offset) => from($, offset, (t) => t.scrollIntoView({ block, inline: block }))).join(" "),
      )));

  await run("the argument", () =>
    holding(scroller(), ($) => {
      const calls = {
        none: (t) => t.scrollIntoView(),
        undefined: (t) => t.scrollIntoView(undefined),
        null: (t) => t.scrollIntoView(null),
        true: (t) => t.scrollIntoView(true),
        false: (t) => t.scrollIntoView(false),
        "0": (t) => t.scrollIntoView(0),
        text: (t) => t.scrollIntoView("end"),
        "{}": (t) => t.scrollIntoView({}),
        "undefined members": (t) => t.scrollIntoView({ block: undefined, inline: undefined, behavior: undefined }),
      };
      return entries(Object.keys(calls), (name) => from($, [1, 2], calls[name]));
    }));

  await run("arguments that throw", () =>
    holding(scroller(), async ($) => {
      const values = [{ block: "top" }, { inline: "" }, { behavior: "fast" }, { container: "self" }];
      const results = [];
      for (const value of values) {
        try {
          const promise = $("t").scrollIntoView(value);
          results.push(await promise.then(() => "none", (e) => `rejected ${e.name}: ${e.message}`));
        } catch (e) {
          results.push(`threw ${e.name}: ${e.message}`);
        }
      }
      return [...results, at($("s"))];
    }));

  await run("scrollIntoViewIfNeeded()", () =>
    holding(scroller(), ($) => {
      const calls = {
        none: (t) => t.scrollIntoViewIfNeeded(),
        undefined: (t) => t.scrollIntoViewIfNeeded(undefined),
        null: (t) => t.scrollIntoViewIfNeeded(null),
        true: (t) => t.scrollIntoViewIfNeeded(true),
        false: (t) => t.scrollIntoViewIfNeeded(false),
      };
      const values = entries(Object.keys(calls), (name) =>
        OFFSETS.map((offset) => from($, offset, calls[name])).join(" "));
      return { ...values, value: String($("t").scrollIntoViewIfNeeded()) };
    }));

  await run("a target larger than the scroller", () =>
    holding(scroller("", "width: 150px; height: 160px"), ($) => {
      const offsets = [[0, 0], [700, 800], [420, 520], [380, 480], [480, 590], [330, 430]];
      return entries(POSITIONS, (block) =>
        offsets.map((offset) => from($, offset, (t) => t.scrollIntoView({ block, inline: block }))).join(" "),
      );
    }));

  await run("a target of no size", () =>
    holding(scroller("", "width: 0; height: 0"), ($) =>
      entries(POSITIONS, (block) => from($, [0, 0], (t) => t.scrollIntoView({ block, inline: block })))));

  await run("fractions of a pixel", () =>
    entriesOf([0.2, 0.4, 0.5, 0.6, 0.8], (part) =>
      holding(scroller("", `left: ${400 + part}px; top: ${500 + part}px; width: 30.5px; height: 20.3px`), ($) =>
        POSITIONS.map((block) => from($, [0, 0], (t) => t.scrollIntoView({ block, inline: block }))).join(" "))));

  // Inline boxes, whose own part on a line is of no height here but for padding, as their font is of no size.

  const INLINE = `<style>#i { position: absolute; left: 400px; top: 500px; width: 50px; font-size: 0; line-height: 0 }
    #i b { display: inline-block; vertical-align: top; width: 30px; height: 20px }</style>`;
  const inlineIn = (markup, style = "") =>
    `${INLINE}<div id=s style="${SCROLLER}">${CONTENT}<div id=i style="${style}">${markup}</div></div>`;

  await run("an inline box", () => {
    const LONG = "position: absolute; top: 60px; width: 90px; height: 5px";
    const targets = {
      "a box in it": ["<span id=t><b></b></span>"],
      "boxes on two lines": ["<span id=t><b></b><b style='width: 40px'></b></span>"],
      "empty, before a box": ["<span id=t></span><b></b>", "padding: 10px"],
      "empty, after a box": ["<b></b><span id=t></span>", "padding: 10px"],
      "empty in an empty one": ["<span><span id=t></span></span><b></b>", "padding: 10px"],
      "a block in it": ["<span id=t><b></b><div style='height: 10px'></div></span>"],
      "what overflows a block in it": [
        "<span id=t><div style='height: 10px'><div style='width: 90px; height: 50px'></div></div></span>",
      ],
      "what a block in it clips": [
        `<span id=t><div style="height: 10px; overflow: hidden"><div style="width: 90px; height: 50px"></div></div>
        </span>`,
      ],
      "a transform in it": ["<span id=t><b style='transform: translate(20px, 40px)'></b></span>"],
      "a relative box in it": ["<span id=t><b style='position: relative; left: 20px; top: 40px'></b></span>"],
      "an absolute box in it": [`<span id=t><b></b><i style="${LONG}"></i></span>`],
      "an absolute box in a link in it": [
        `<span id=t><a href="#" style="display: block; position: relative; height: 10px"><i style="${LONG}"></i></a>
        </span>`,
      ],
      padding: ["<span id=t style='padding: 5px'><b></b></span>"],
      "scroll-margin": ["<span id=t style='scroll-margin: 5px 7px 9px 11px'><b></b></span>"],
      vertical: ["<span id=t><b></b></span>", "height: 50px; writing-mode: vertical-rl"],
    };
    return entriesOf(Object.keys(targets), (name) =>
      holding(inlineIn(...targets[name]), ($) =>
        POSITIONS.map((block) => from($, [1, 2], (t) => t.scrollIntoView({ block, inline: block }))).join(" ")));
  });

  await run("an inline box by other calls", () =>
    holding(inlineIn("<span id=t tabindex=0><b></b></span>"), ($) => ({
      needed: from($, [1, 2], (t) => t.scrollIntoViewIfNeeded()),
      focus: from($, [1, 2], (t) => t.focus()),
    })));

  await run("an inline box in the viewport", () =>
    entriesOf(["<span id=t><b></b></span>", "<span id=t></span><b></b>", "<span id=t><div><b></b></div></span>"],
      (markup) =>
        holding(`<style>#i b { display: inline-block; vertical-align: top; width: 10px; height: 3000px }</style>
          <div style="height: 2000px"></div><div id=i>${markup}</div>`, ($) => {
          $("t").scrollIntoView();
          return viewportAt();
        })));

  // The scrollport.

  await run("scroll-margin and scroll-padding", () => {
    const styles = {
      margin: ["", "scroll-margin: 1px 2px 3px 4px"],
      "negative margin": ["", "scroll-margin: -5px -6px"],
      "fractional margin": ["", "scroll-margin: 1.5px 2.4px 3.6px 4.5px"],
      padding: ["scroll-padding: 5px 6px 7px 8px", ""],
      "padding in percent": ["scroll-padding: 10% 5% 20% 15%", ""],
      "padding of auto": ["scroll-padding: auto 6px", ""],
      both: ["scroll-padding: 5px 6px 7px 8px", "scroll-margin: 1px 2px 3px 4px"],
      "padding that leaves nothing": ["scroll-padding: 60px 70px", ""],
      "margin of the scroller": ["scroll-margin: 10px", ""],
    };
    return entriesOf(Object.keys(styles), (name) =>
      holding(scroller(...styles[name]), ($) => ({
        ...entries(["start", "center", "end"], (block) =>
          from($, [0, 0], (t) => t.scrollIntoView({ block, inline: block }))),
        nearest: [[0, 0], [700, 800], [400, 500], [399, 498], [330, 420], [428, 518]]
          .map((offset) => from($, offset, (t) => t.scrollIntoView({ block: "nearest" })))
          .join(" "),
        needed: [[0, 0], [700, 800], [400, 500], [328, 418], [429, 519]]
          .map((offset) => from($, offset, (t) => t.scrollIntoViewIfNeeded()))
          .join(" "),
      })));
  });

  await run("borders, padding and scrollbars", () => {
    const styles = {
      border: "border: solid; border-width: 3px 5px 7px 9px",
      padding: "padding: 11px 13px 17px 19px",
      scrollbars: "overflow: scroll",
      "scrollbars at the left": "overflow: scroll; direction: rtl",
      all: "overflow: scroll; border: solid; border-width: 3px 5px 7px 9px; padding: 11px 13px 17px 19px",
      "hidden scrollbars": "overflow: scroll; scrollbar-width: none",
    };
    return entriesOf(Object.keys(styles), (name) =>
      holding(scroller(styles[name]), ($) =>
        POSITIONS.map((block) => from($, [0, 0], (t) => t.scrollIntoView({ block, inline: block }))).join(" ")));
  });

  // The directions, which are the target's.

  const WRITING_MODES = ["horizontal-tb", "vertical-rl", "vertical-lr", "sideways-rl", "sideways-lr"];
  const directions = (f) =>
    entriesOf(WRITING_MODES.flatMap((mode) => [`${mode} ltr`, `${mode} rtl`]), (name) => {
      const [mode, direction] = name.split(" ");
      return f(`writing-mode: ${mode}; direction: ${direction}`);
    });
  const sides = ($) =>
    [["start", "nearest"], ["end", "nearest"], ["nearest", "start"], ["nearest", "end"], ["center", "end"]]
      .map(([block, inline]) => from($, [1, 2], (t) => t.scrollIntoView({ block, inline })))
      .join(" ");

  await run("a target of each writing mode", () =>
    directions((style) => holding(scroller("", style), sides)));

  await run("a scroller of each writing mode", () =>
    directions((style) =>
      holding(
        `<div id=s style="${SCROLLER}; ${style}"><div style="width: 1000px; height: 1100px">
          <div id=t style="position: relative; ${TARGET.slice(TARGET.indexOf("left"))}"></div></div></div>`,
        sides,
      )));

  // What is around the target.

  const NESTED = (outer = "", inner = "", target = "") => `
    <div id=o style="${SCROLLER}; width: 200px; height: 200px; ${outer}">
      <div style="width: 2000px; height: 700px"></div>
      <div style="padding-left: 600px"><div id=s style="${SCROLLER}; ${inner}">
        ${CONTENT}<div id=t tabindex=0 style="${TARGET}; ${target}"></div>
      </div></div>
      <div style="height: 2000px"></div>
    </div>`;
  const nested = ($, f) => {
    for (const id of ["o", "s"]) $(id).scrollTo({ left: 0, top: 0, behavior: "instant" });
    f($("t"));
    return `${at($("s"))} in ${at($("o"))}`;
  };

  await run("a scroller in a scroller", () =>
    holding(NESTED(), ($) => ({
      ...entries(POSITIONS, (block) => nested($, (t) => t.scrollIntoView({ block, inline: block }))),
      needed: nested($, (t) => t.scrollIntoViewIfNeeded()),
      "needed to an edge": nested($, (t) => t.scrollIntoViewIfNeeded(false)),
    })));

  await run("a scroller in a scroller, with margins", () =>
    holding(NESTED("scroll-padding: 9px", "border: 4px solid; scroll-margin: 50px", "scroll-margin: 3px 7px"), ($) =>
      entries(POSITIONS, (block) => nested($, (t) => t.scrollIntoView({ block, inline: block })))));

  await run("container", () =>
    holding(NESTED(), ($) => ({
      nearest: nested($, (t) => t.scrollIntoView({ container: "nearest" })),
      all: nested($, (t) => t.scrollIntoView({ container: "all" })),
      "nearest of the scroller": nested($, () => $("s").scrollIntoView({ container: "nearest" })),
    })));

  await run("content that does not reach far enough", () =>
    holding(NESTED("", "", "top: 1080px"), ($) =>
      entries(POSITIONS, (block) => nested($, (t) => t.scrollIntoView({ block, inline: block })))));

  await run("a target that scrolls", () =>
    holding(scroller("", "overflow: hidden; border: 2px solid"), ($) => {
      const t = $("t");
      t.innerHTML = CONTENT;
      const results = {};
      for (const name of ["scrollIntoView", "scrollIntoViewIfNeeded", "focus"]) {
        for (const style of ["", "scroll-margin: 15px"]) {
          t.style.cssText += style;
          t.scrollTo(50, 60);
          t.blur();
          results[`${name} ${style}`] = `${from($, [0, 0], () => t[name]())} ${at(t)}`;
        }
        t.style.scrollMargin = "";
      }
      return results;
    }));

  await run("what clips without scrolling", () =>
    entriesOf(["overflow: clip", "overflow: visible; clip-path: inset(0)", "contain: paint"], (style) =>
      holding(NESTED("", style), ($) => nested($, (t) => t.scrollIntoView()))));

  await run("a target whose container is farther out", () =>
    entriesOf(["position: static", "position: static; overflow: auto", "position: static; transform: none"], (style) =>
      holding(NESTED("", style), ($) => nested($, (t) => t.scrollIntoView({ block: "end", inline: "end" })))));

  await run("a fixed target", () =>
    entriesOf(["", "transform: translate(0)", "contain: layout"], (style) =>
      holding(NESTED(style, "", "position: fixed"), ($) => nested($, (t) => t.scrollIntoView()))));

  await run("a sticky target", () =>
    holding(
      `<div id=s style="${SCROLLER}">${CONTENT.replace("1100px", "300px")}
        <div id=t style="position: sticky; top: 10px; bottom: 5px; width: 30px; height: 20px"></div>${CONTENT}</div>`,
      ($) => entries(POSITIONS, (block) =>
        [[0, 0], [0, 250], [0, 600]]
          .map((offset) => from($, offset, (t) => t.scrollIntoView({ block, inline: "nearest" })))
          .join(" ")),
    ));

  await run("transforms and zoom", () => {
    const styles = {
      "a scaled scroller": ["", "transform: scale(2); transform-origin: 0 0", ""],
      "a scaled target": ["", "", "transform: scale(3)"],
      "a turned target": ["", "", "transform: rotate(45deg)"],
      "a turned scroller": ["", "transform: rotate(90deg)", ""],
      "a zoomed scroller": ["", "zoom: 2; scroll-padding: 5px", "scroll-margin: 3px"],
      "a zoomed target": ["", "", "zoom: 1.5; scroll-margin: 3px"],
    };
    return entriesOf(Object.keys(styles), (name) =>
      holding(NESTED(...styles[name]), ($) =>
        ["start", "end"].map((block) => nested($, (t) => t.scrollIntoView({ block, inline: block })))));
  });

  await run("a target without a box", () =>
    holding(scroller(), async ($) => {
      const results = {};
      for (const style of ["display: none", "display: contents"]) {
        $("t").style.cssText = style;
        const { interrupted } = await $("t").scrollIntoView();
        results[style] = `${interrupted} ${at($("s"))}`;
      }
      const { interrupted } = await document.createElement("div").scrollIntoView();
      return { ...results, "not in the document": interrupted };
    }));

  await run("a target in a shadow tree", () =>
    holding(scroller(), ($) => {
      const root = $("s").attachShadow({ mode: "open" });
      root.innerHTML = `<div id=i style="width: 50px; height: 40px; overflow: hidden"><slot></slot></div>`;
      const inner = root.querySelector("#i");
      $("t").style.cssText = "margin: 70px 0 0 80px; width: 300px; height: 10px";
      $("t").scrollIntoView({ block: "start", inline: "start" });
      return `${at(inner)} in ${at($("s"))}`;
    }));

  // The viewport.

  const FAR = "position: absolute; left: 3000px; top: 4000px; width: 30px; height: 20px";
  const ROOM = "<div style='width: 9000px; height: 9000px'></div>";
  const root = document.documentElement;

  await run("the viewport", () => {
    const styles = {
      plain: ["", ""],
      margin: ["", "scroll-margin: 5px 6px 7px 8px"],
      padding: ["scroll-padding: 50px 60px 70px 80px", ""],
      "overflow: hidden": ["overflow: hidden", ""],
      "overflow: clip": ["overflow: clip", ""],
      fractions: ["", "left: 3000.4px; top: 4000.6px"],
      "scroll-behavior": ["scroll-behavior: smooth", ""],
    };
    return entriesOf(Object.keys(styles), (name) =>
      holding(`${ROOM}<div id=t style="${FAR}; ${styles[name][1]}"></div>`, ($) => {
        root.style.cssText = styles[name][0];
        $("t").scrollIntoView({ block: "start", inline: "start" });
        const offset = viewportAt();
        $("t").scrollIntoView({ block: "start", inline: "start", behavior: "instant" });
        root.style.cssText = "";
        return `${offset} ${viewportAt()}`;
      }));
  });

  await run("a scroller in the viewport", () =>
    holding(`${ROOM}${scroller("position: absolute; left: 2000px; top: 1000px")}`, ($) => {
      $("t").scrollIntoView({ block: "start", inline: "start" });
      return `${at($("s"))} in ${viewportAt()}`;
    }));

  // Frames.

  // The size is an iframe's by default, which a frame's viewport has in a Page whatever the size of its box.
  const FRAMED = "width: 300px; height: 150px; border: solid; border-width: 3px 5px 7px 9px; padding: 11px 13px";
  const framed = (target = "") =>
    `<!doctype html><body style='margin: 0; width: 1000px; height: 1100px'>
    <div id=t tabindex=0 style='${TARGET}; ${target}'></div>`;
  // `f` with a frame in the scroller around it, once the frame has loaded.
  const with_frame = ({ srcdoc, sandbox, style = "" }, f) =>
    holding(NESTED(), async ($) => {
      const element = document.createElement("iframe");
      if (sandbox) element.setAttribute("sandbox", sandbox);
      element.style.cssText = `${FRAMED}; ${style}`;
      element.srcdoc = srcdoc;
      const loaded = new Promise((resolve) => element.addEventListener("load", resolve, { once: true }));
      $("s").replaceChildren(element);
      $("s").style.cssText = "display: inline-block";
      await loaded;
      await settled();
      return f($, element);
    });

  await run("a target in a frame", () => {
    const targets = {
      plain: "",
      margin: "scroll-margin: 5px 6px 7px 8px",
      fixed: "position: fixed; left: 150px; top: 70px",
      "fixed, below the frame": "position: fixed; left: 150px; top: 170px",
    };
    return entriesOf(Object.keys(targets), (name) =>
      with_frame({ srcdoc: framed(targets[name]), style: "scroll-margin: 40px" }, ($, element) => {
        const inner = element.contentWindow;
        const target = element.contentDocument.getElementById("t");
        const calls = {
          ...entries(POSITIONS, (block) => () => target.scrollIntoView({ block, inline: block })),
          "container: nearest": () => target.scrollIntoView({ container: "nearest" }),
          needed: () => target.scrollIntoViewIfNeeded(),
          focus: () => target.focus(),
        };
        return entries(Object.keys(calls), (call) => {
          inner.scrollTo(0, 0);
          $("o").scrollTo(0, 0);
          calls[call]();
          return `${viewportAt(inner)} in ${at($("o"))}`;
        });
      }));
  });

  // Chrome gives such a frame a process of its own, which asks the parent's to scroll. The frame runs what it is sent.
  await run("a target in a frame of another process", () => {
    const RUNNER = "<script>onmessage = async (e) => parent.postMessage(await eval(e.data), '*')</script>";
    const targets = {
      plain: "",
      margin: "scroll-margin: 5px 6px 7px 8px",
      fixed: "position: fixed; left: 150px; top: 70px",
      "fixed, across the frame's corner": "position: fixed; left: 290px; top: 140px",
      "fixed, below the frame": "position: fixed; left: 150px; top: 170px",
    };
    return entriesOf(Object.keys(targets), (name) =>
      with_frame({ srcdoc: framed(targets[name]) + RUNNER, sandbox: "allow-scripts", style: "scroll-margin: 40px" },
        async ($, element) => {
          const calls = {
            ...entries(POSITIONS, (block) => `t.scrollIntoView({ block: "${block}", inline: "${block}" })`),
            "container: nearest": "t.scrollIntoView({ container: 'nearest' })",
            needed: "t.scrollIntoViewIfNeeded()",
          };
          return entriesOf(Object.keys(calls), async (call) => {
            $("o").scrollTo(0, 0);
            const said = new Promise((resolve) => addEventListener("message", resolve, { once: true }));
            element.contentWindow.postMessage(
              `scrollTo(0, 0); ${calls[call]}; new Promise((f) => setTimeout(f, 200, scrollX + "," + scrollY))`, "*");
            const { data } = await said;
            await settled();
            return `${data} in ${at($("o"))}`;
          });
        }));
  });

  // The focus.

  await run("focus()", () => {
    const targets = {
      div: "<div id=t tabindex=0>",
      button: "<button id=t>",
      input: "<input id=t>",
      checkbox: "<input id=t type=checkbox>",
      select: "<select id=t>",
      iframe: "<iframe id=t>",
      "object without a frame": "<object id=t tabindex=0>",
    };
    return entriesOf(Object.keys(targets), (name) =>
      holding(`<div id=s style="${SCROLLER}">${CONTENT}</div>`, ($) => {
        $("s").insertAdjacentHTML("beforeend", targets[name]);
        const t = $("s").lastElementChild;
        t.style.cssText = `${TARGET}; margin: 0; border: 0; padding: 0; box-sizing: border-box`;
        const focused = (options) =>
          OFFSETS.map((offset) => {
            t.blur();
            return from($, offset, () => t.focus(options));
          }).join(" ");
        const values = {
          focus: focused(),
          "preventScroll: false": focused({ preventScroll: false }),
          "preventScroll: true": focused({ preventScroll: true }),
        };
        // The element has the focus already.
        t.focus({ preventScroll: true });
        return { ...values, again: from($, [0, 0], () => t.focus()) };
      }));
  });

  await run("reportValidity()", () => {
    const targets = {
      input: "<input id=t required>",
      checkbox: "<input id=t type=checkbox required>",
    };
    return entriesOf(Object.keys(targets), (name) =>
      holding(`<form id=f><div id=s style="${SCROLLER}">${CONTENT}</div></form>`, ($) => {
        $("s").insertAdjacentHTML("beforeend", targets[name]);
        const t = $("t");
        t.style.cssText = `${TARGET}; margin: 0; border: 0; padding: 0; box-sizing: border-box`;
        const reported = (report) =>
          OFFSETS.map((offset) => {
            t.blur();
            return from($, offset, report);
          }).join(" ");
        const values = {
          control: reported(() => t.reportValidity()),
          form: reported(() => $("f").reportValidity()),
          submission: reported(() => $("f").requestSubmit()),
          check: reported(() => $("f").checkValidity()),
        };
        t.addEventListener("invalid", (event) => event.preventDefault());
        return { ...values, canceled: reported(() => $("f").reportValidity()) };
      }));
  });

  await run("reportValidity() with a validation anchor", () => {
    class Anchored extends HTMLElement {
      static formAssociated = true;
      constructor() {
        super();
        this.internals = this.attachInternals();
        this.attachShadow({ mode: "open" });
      }
    }
    if (!customElements.get("anchored-control")) customElements.define("anchored-control", Anchored);
    // The control is at the start of the scroller, and its anchor where the other targets are.
    return entriesOf(["", "tabindex=0"], (anchor) =>
      holding(`<div id=s style="${SCROLLER}">${CONTENT}</div>`, ($) => {
        const control = document.createElement("anchored-control");
        control.tabIndex = 0;
        control.style.cssText = "position: absolute; left: 0; top: 0; width: 20px; height: 20px";
        control.shadowRoot.innerHTML = `<div id=anchor ${anchor} style="${TARGET}"></div>`;
        $("s").append(control);
        control.internals.setValidity({ customError: true }, "wrong", control.shadowRoot.firstChild);
        return OFFSETS.map((offset) => {
          control.blur();
          control.shadowRoot.firstChild.blur();
          return `${from($, offset, () => control.internals.reportValidity())} ${document.activeElement.localName}`;
        });
      }));
  });

  await run("focus() of an area", () =>
    holding(`<map name=m><area id=a href="#" shape=rect coords="0,0,9,9"></map>${scroller()}`, ($) => {
      $("t").outerHTML = `<img id=t usemap="#m" style="${TARGET}">`;
      return [from($, [0, 0], () => $("a").focus()), document.activeElement.id];
    }));

  await run("focus() in a smooth scroller", () =>
    holding(scroller("scroll-behavior: smooth"), async ($) => {
      const before = from($, [0, 0], (t) => t.focus());
      await new Promise((resolve) => $("s").addEventListener("scrollend", resolve, { once: true }));
      return `${before} ${at($("s"))}`;
    }));

  // Events and promises.

  // What is heard of `f`, in order, until nothing comes for ten frames: the first `scroll` event at each target, as how
  // many come in a smooth scroll is for tests/smooth_scroll_cases.js, each scrollend, and the promises' results.
  const heard = async (targets, f) => {
    const list = [];
    let quiet = 0;
    const say = (what) => {
      list.push(what);
      quiet = 0;
    };
    const listeners = Object.entries(targets).flatMap(([name, target]) =>
      ["scroll", "scrollend"].map((type) => {
        const what = `${name} ${type}`;
        const listener = () => (type === "scroll" && list.includes(what) ? (quiet = 0) : say(what));
        target.addEventListener(type, listener);
        return () => target.removeEventListener(type, listener);
      }));
    Object.entries(f()).forEach(async ([name, promise]) => {
      const { interrupted } = await promise;
      say(`${name} ${interrupted ? "interrupted" : "finished"}`);
    });
    // A frame that is due by now comes before the promises, and one that is held back may end two scrolls at once.
    if (performance.now() - last_frame >= FRAME) is_late = true;
    while (quiet++ < 10) {
      const before = last_frame;
      await frame();
      if (last_frame - before > 3 * FRAME) is_late = true;
    }
    for (const remove of listeners) remove();
    return list;
  };

  await run("events of nested scrollers", () =>
    entriesOf(["instant", "smooth"], (behavior) =>
      holding(NESTED(), async ($) => {
        const events = { inner: $("s"), outer: $("o"), viewport: document };
        const list = await heard(events, () => ({ call: $("t").scrollIntoView({ behavior }) }));
        // Both start in the same frame of a smooth scroll, where Chrome has their events in no order of its own.
        const ordered = behavior === "smooth" ? list.filter((what) => !what.endsWith(" scroll")) : list;
        return { heard: ordered, at: `${at($("s"))} in ${at($("o"))}` };
      })));

  await run("events of a target that shows", () =>
    holding(scroller(), async ($) => {
      $("s").scrollTo(400, 500);
      await settled();
      return heard({ scroller: $("s"), viewport: document }, () => ({ call: $("t").scrollIntoView() }));
    }));

  await run("events of the viewport", () =>
    entriesOf(["instant", "smooth"], (behavior) =>
      holding(`${ROOM}<div id=t style="${FAR}"></div>`, async ($) => {
        const call = () => ({ call: $("t").scrollIntoView({ behavior }) });
        return { first: await heard({ viewport: document }, call), again: await heard({ viewport: document }, call) };
      })));

  await run("events of the viewport at a fraction of a pixel", () =>
    entriesOf(["instant", "smooth"], (behavior) =>
      holding(`${ROOM}<div id=t style="${FAR}; left: 0; top: 4000.3px"></div>`, async ($) => {
        const call = () => ({ call: $("t").scrollIntoView({ behavior }) });
        const lists = [await heard({ viewport: document }, call), await heard({ viewport: document }, call)];
        return { first: lists[0], again: lists[1], at: viewportAt() };
      })));

  await run("events of a scroller at a fraction of a pixel", () =>
    holding(scroller("", "left: 0; top: 500.3px"), async ($) => {
      const call = () => ({ call: $("t").scrollIntoView() });
      return { first: await heard({ scroller: $("s") }, call), again: await heard({ scroller: $("s") }, call) };
    }));

  await run("a second call while the first one scrolls smoothly", () => {
    // Each takes the target and the content, which fills the scroller and so is where it should be.
    const calls = {
      "to the same place": (t) => t.scrollIntoView({ behavior: "smooth" }),
      "at once": (t) => t.scrollIntoView({ behavior: "instant" }),
      "to another place": (t) => {
        t.style.marginTop = "100px";
        return t.scrollIntoView({ behavior: "smooth" });
      },
      "to where it is": (_, content) => content.scrollIntoView({ behavior: "smooth", block: "nearest" }),
      "at once to where it is": (_, content) => content.scrollIntoView({ behavior: "instant", block: "nearest" }),
    };
    const both = async (name, target, content, events) =>
      heard(events, () => ({
        first: target.scrollIntoView({ behavior: "smooth" }),
        second: calls[name](target, content),
      }));
    return entriesOf(Object.keys(calls), async (name) => ({
      scroller: await holding(scroller(), async ($) =>
        [...(await both(name, $("t"), $("s").firstElementChild, { scroller: $("s") })), at($("s"))]),
      viewport: await holding(`${ROOM}<div id=t style="${FAR}; left: 0"></div>`, async ($, holder) =>
        [...(await both(name, $("t"), holder.firstElementChild, { viewport: document })), viewportAt()]),
    }));
  });

  return JSON.stringify(cases);
})()
