// Scroll snapping in a Page that a Session opened at an empty page, which tests/test_page_scrolling.py runs and
// compares with what Chrome 157 gave for the same script on the same page, in tests/data/scroll_snap_cases.json: where
// a script's scrolls and a layout leave a scroller with `scroll-snap-type`, what the scrollsnapchanging and
// scrollsnapchange events tell and when, and where a scroller with a `scroll-initial-target` starts. Its value is a
// promise of the record as JSON, each case's value or error by name. No case has text or a scrollbar whose size shows,
// or depends on how large the window is.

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
  const at = (e) => `${e.scrollLeft},${e.scrollTop}`;
  const entries = (names, f) => Object.fromEntries(names.map((name) => [name, f(name)]));
  // The same for what takes its time, one after the other.
  const entriesOf = async (names, f) => {
    const values = {};
    for (const name of names) values[name] = await f(name);
    return values;
  };

  // A scroller of 100px by 100px with boxes at the places that `boxes` gives, each [style, left, top, width, height].
  const SCROLLER = "position: relative; width: 100px; height: 100px; overflow: hidden";
  const box = ([style, left, top, width, height], i) =>
    `<div id=b${i} style="position: absolute; left: ${left}px; top: ${top}px; width: ${width}px; height: ${height}px;`
    + ` ${style}"></div>`;
  const scroller = (style, boxes, room = "width: 1000px; height: 1000px") =>
    `<div id=s style="${SCROLLER}; ${style}"><div id=room style="${room}"></div>${boxes.map(box).join("")}</div>`;
  // Five boxes in a row and five in a column, 150px from one to the next.
  const row = (style) => [0, 1, 2, 3, 4].map((i) => [style, 150 * i, 0, 60, 40]);
  const column = (style) => [0, 1, 2, 3, 4].map((i) => [style, 0, 150 * i, 40, 60]);
  const TYPES = ["none", "x proximity", "x mandatory", "y mandatory", "both mandatory", "inline mandatory", "x"];
  const ENDS = [0, 20, 40, 74, 76, 110, 140, 160, 290, 640, 1000];
  // Where each scroll to one of `ends` along an axis leaves the scroller.
  const scrollsTo = (s, ends, side = "left") => ends.map((end) => {
    s.scrollTo({ [side]: end });
    return at(s);
  }).join(" ");

  // The calls.

  await run("scrollTo() with each type", () =>
    entriesOf(TYPES, (type) =>
      holding(scroller(`scroll-snap-type: ${type}`, row("scroll-snap-align: start")), ($) =>
        scrollsTo($("s"), ENDS))));

  await run("scrollTo() with each alignment", () =>
    entriesOf(["start", "center", "end", "none", "none center", "center none"], (align) =>
      holding(scroller("scroll-snap-type: x mandatory", row(`scroll-snap-align: ${align}`)), ($) =>
        scrollsTo($("s"), ENDS))));

  // Only a setter looks for the nearest place before anything rounds its offset, and it rounds the viewport's.
  await run("scrolls to about the middle of two places", () =>
    entriesOf(["scrollLeft", "scrollTo()", "scrollBy()"], (call) =>
      entriesOf([0, 150], (from) =>
        holding(scroller("scroll-snap-type: x mandatory", row("scroll-snap-align: start")), ($) =>
          [74.4, 74.6, 74.9, 75, 75.1, 75.25, 75.4, 75.6].map((end) => {
            const s = $("s");
            s.scrollLeft = from;
            if (call === "scrollLeft") s.scrollLeft = end;
            if (call === "scrollTo()") s.scrollTo(end, 0);
            if (call === "scrollBy()") s.scrollBy(end - s.scrollLeft, 0);
            return at(s);
          }).join(" ")))));

  await run("a call names one axis", () =>
    holding(
      scroller("scroll-snap-type: both mandatory", [
        ["scroll-snap-align: start", 200, 0, 50, 50],
        ["scroll-snap-align: start", 0, 200, 50, 50],
        ["scroll-snap-align: start", 200, 200, 50, 50],
        ["scroll-snap-align: start", 420, 430, 50, 50],
      ]),
      ($) => {
        const s = $("s");
        const calls = {
          "nothing yet": () => {},
          "left alone": () => s.scrollTo({ left: 190 }),
          "top alone": () => s.scrollTo({ top: 210 }),
          both: () => s.scrollTo(400, 400),
          "neither": () => s.scrollTo({}),
          "scrollLeft": () => { s.scrollLeft = 210; },
          "scrollTop": () => { s.scrollTop = 10; },
          "scrollLeft to where it is": () => { s.scrollLeft = s.scrollLeft; },
        };
        return entries(Object.keys(calls), (name) => {
          calls[name]();
          return at(s);
        });
      },
    ));

  await run("scrollBy()", () =>
    entriesOf(["x proximity", "x mandatory"], (type) =>
      holding(scroller(`scroll-snap-type: ${type}`, row("scroll-snap-align: start")), ($) =>
        [1, 40, 74, 76, 160, 290, 1000, -1, -40, -76, -160].map((left) => {
          $("s").scrollTo({ left: 300 });
          $("s").scrollBy({ left });
          return at($("s"));
        }).join(" "))));

  await run("scroll-snap-stop", () =>
    entriesOf(["normal", "always"], (stop) =>
      holding(
        scroller("scroll-snap-type: x mandatory", row(`scroll-snap-align: start; scroll-snap-stop: ${stop}`)),
        ($) => [350, 550, -350].map((left) => {
          $("s").scrollTo({ left: left < 0 ? 600 : 0 });
          $("s").scrollBy({ left });
          const by = at($("s"));
          $("s").scrollTo({ left: 450 });
          return `${by} ${at($("s"))}`;
        }))));

  await run("scroll-padding and scroll-margin", () =>
    entriesOf([
      "scroll-padding: 10px 20px", "scroll-padding: 10%", "scroll-padding-left: auto", "scroll-padding: 60px",
      "border: 5px solid; padding: 7px", "--m: 10px 20px", "--m: 0 0 0 -30px", "scroll-padding-left: 5px; --m: 8px",
    ], (style) =>
      entriesOf(["start", "center", "end"], (align) =>
        holding(
          scroller(
            `scroll-snap-type: both mandatory; ${style}`,
            [["", 150, 160, 60, 40], ["", 450, 470, 60, 40]]
              .map(([, ...rect]) => [`scroll-snap-align: ${align}; scroll-margin: var(--m, 0)`, ...rect]),
          ),
          ($) => [[100, 100], [500, 500]].map(([left, top]) => {
            $("s").scrollTo(left, top);
            return at($("s"));
          }).join(" ")))));

  await run("directions", () =>
    entriesOf(["direction: rtl", "writing-mode: vertical-rl", "writing-mode: vertical-lr; direction: rtl"], (style) =>
      entriesOf(["x mandatory", "block mandatory", "inline mandatory"], (type) =>
        entriesOf(["start none", "none start"], (align) =>
          holding(
            // The last one is wider and higher than the scroller, so it goes by its own direction.
            scroller(`scroll-snap-type: ${type}; ${style}`, [
              [`scroll-snap-align: ${align}`, -300, 200, 60, 40],
              [`scroll-snap-align: ${align}; direction: ltr; writing-mode: horizontal-tb`, -700, 500, 130, 140],
            ]),
            ($) => [[-280, 210], [-600, 520], [-900, 900]].map(([left, top]) => {
              $("s").scrollTo(left, top);
              return at($("s"));
            }).join(" "))))));

  await run("an area larger than the scroller", () =>
    entriesOf(["mandatory", "proximity"], (strictness) =>
      holding(
        scroller(`scroll-snap-type: y ${strictness}`, [
          ["scroll-snap-align: start", 0, 100, 50, 400],
          ["scroll-snap-align: start", 0, 600, 50, 50],
        ]),
        ($) => scrollsTo($("s"), [0, 90, 130, 300, 390, 420, 480, 560, 700], "top"))));

  await run("areas in an area", () =>
    holding(
      `<div id=s style="${SCROLLER}; scroll-snap-type: y mandatory">`
      + "<div style='scroll-snap-align: start; height: 500px; padding-top: 100px; margin-top: 50px'>"
      + "<div style='scroll-snap-align: start; height: 50px'></div>"
      + "<div style='scroll-snap-align: start; height: 50px; margin-top: 150px'></div></div>"
      + "<div style='height: 1000px'></div></div>",
      ($) => scrollsTo($("s"), [0, 60, 120, 180, 230, 290, 340, 420, 500, 700], "top")));

  await run("areas that do not show at once", () =>
    holding(
      scroller("scroll-snap-type: both mandatory", [
        ["scroll-snap-align: start none", 0, 300, 50, 50],
        ["scroll-snap-align: none start", 300, 0, 50, 50],
        ["scroll-snap-align: start", 500, 500, 50, 50],
      ]),
      ($) => [[0, 0], [290, 280], [300, 20], [20, 300], [450, 450], [450, 300], [700, 500]].map(([left, top]) => {
        $("s").scrollTo(left, top);
        return at($("s"));
      }).join(" ")));

  await run("a pair of axes", () =>
    holding(
      scroller("scroll-snap-type: pair mandatory", [
        ["scroll-snap-align: start none", 200, 210, 50, 50],
        ["scroll-snap-align: start", 400, 410, 50, 50],
        ["scroll-snap-align: start", 600, 20, 50, 50],
      ]),
      ($) => [[0, 0], [200, 210], [390, 420], [600, 400], [560, 40]].map(([left, top]) => {
        $("s").scrollTo(left, top);
        return at($("s"));
      }).join(" ")));

  await run("what is an area", () => {
    const area = "scroll-snap-align: start; ";
    const kinds = {
      block: `<div style="${area} height: 20px"></div>`,
      inline: `<span style="${area}"><span style="display: inline-block; width: 20px; height: 20px"></span></span>`,
      "inline-block": `<span style="${area} display: inline-block; width: 20px; height: 20px"></span>`,
      "display: contents": `<div style="${area} display: contents"><div style="height: 20px"></div></div>`,
      "display: none": `<div style="${area} display: none"></div>`,
      "visibility: hidden": `<div style="${area} visibility: hidden; height: 20px"></div>`,
      empty: `<div style="${area}"></div>`,
      fixed: `<div style="${area} position: fixed; width: 20px; height: 20px"></div>`,
      "in a scroller": `<div style="overflow: hidden"><div style="${area} height: 20px"></div></div>`,
      "in a clip": `<div style="overflow: clip"><div style="${area} height: 20px"></div></div>`,
      "a scroller": `<div style="${area} overflow: hidden; height: 20px"></div>`,
      transformed: `<div style="${area} height: 20px; transform: translateY(13px) scale(2)"></div>`,
      relative: `<div style="${area} height: 20px; position: relative; top: 11px"></div>`,
      "a table cell": `<table cellspacing=0 cellpadding=0><tr><td style="${area} height: 20px; width: 20px"></table>`,
      "not rendered": `<div style="content-visibility: hidden"><div style="${area} height: 20px"></div></div>`,
    };
    return entriesOf(Object.keys(kinds), (kind) =>
      holding(
        `<div id=s style="${SCROLLER}; font-size: 0; line-height: 0; scroll-snap-type: y mandatory">`
        + `<div style='height: 200px'></div>${kinds[kind]}<div style='height: 600px'></div></div>`,
        ($) => scrollsTo($("s"), [0, 450], "top")));
  });

  await run("scrolls into view", () =>
    holding(
      `<div id=s style="${SCROLLER}; scroll-snap-type: y mandatory">`
      + [0, 1, 2, 3].map((i) =>
        `<div style='height: 150px; scroll-snap-align: start; padding-top: 60px'>`
        + `<div id=t${i} tabindex=0 style='height: 10px'></div></div>`).join("") + "</div>",
      ($) => {
        const s = $("s");
        const calls = {
          "scrollIntoView()": () => $("t2").scrollIntoView(),
          "to the end": () => $("t1").scrollIntoView({ block: "end" }),
          "nearest": () => $("t3").scrollIntoView({ block: "nearest" }),
          "scrollIntoViewIfNeeded()": () => $("t0").scrollIntoViewIfNeeded(),
          "focus()": () => $("t2").focus(),
        };
        const values = entries(Object.keys(calls), (name) => {
          calls[name]();
          return at(s);
        });
        document.activeElement.blur();
        return values;
      },
    ));

  // The viewport takes the type of the document element, but not that of the body.
  await run("the viewport", () =>
    entriesOf(["documentElement", "body"], (name) =>
      holding(
        [900, 2100, 3300].map((top) =>
          `<div style="position: absolute; left: 0; top: ${top}px; width: 9px; height: 1200px;`
          + " scroll-snap-align: start\"></div>").join("") + "<div style='height: 9000px'></div>",
        async () => {
          document[name].style.scrollSnapType = "y mandatory";
          const first = scrollY;
          scrollTo(0, 2000);
          const second = scrollY;
          scrollTo(0, 0);
          const third = scrollY;
          document[name].style.scrollSnapType = "";
          return [first, second, third, scrollY].join(" ");
        })));

  // What a layout scrolls.

  await settled();
  await run("the first layout", () =>
    entriesOf(TYPES, (type) =>
      holding(scroller(`scroll-snap-type: ${type}`, [["scroll-snap-align: start", 30, 40, 60, 40]]), ($) =>
        at($("s")))));

  await run("a frame without a script that asks", () =>
    holding(
      scroller("scroll-snap-type: both mandatory", [["scroll-snap-align: start", 130, 140, 60, 40]]),
      async ($) => {
        const heard = [];
        $("s").addEventListener("scroll", () => heard.push(`scroll at ${at($("s"))}`));
        await frame();
        heard.push("frame");
        await settled();
        $("b0").style.top = "240px";
        await settled();
        return heard;
      },
    ));

  // `overflow-anchor: none` keeps scroll anchoring out of what follows.
  await run("changes that a snapped scroller follows", () => {
    // Each takes the scroller, snapped to the third of its boxes, that box and the room before the first one.
    const changes = {
      nothing: () => {},
      "content before it": (s, b, room) => { room.style.height = "70px"; },
      "the area moves": (s, b) => { b.style.marginTop = "33px"; },
      "the area grows": (s, b) => { b.style.height = "90px"; },
      "scroll-snap-align": (s, b) => { b.style.scrollSnapAlign = "end"; },
      "no scroll-snap-align": (s, b) => { b.style.scrollSnapAlign = "none"; },
      "scroll-margin": (s, b) => { b.style.scrollMargin = "12px"; },
      "scroll-padding": (s) => { s.style.scrollPadding = "9px"; },
      transform: (s, b) => { b.style.transform = "translateY(-21px)"; },
      "the area goes": (s, b) => { b.remove(); },
      "display: none": (s, b) => { b.style.display = "none"; },
      "another before it": (s, b) => {
        b.insertAdjacentHTML("beforebegin", "<div style='height: 55px; scroll-snap-align: start'></div>");
      },
      "the scroller shrinks": (s) => { s.style.height = "50px"; },
      "no scroll-snap-type": (s, b, room) => {
        s.style.scrollSnapType = "none";
        room.style.height = "70px";
      },
      "a type again": (s) => {
        s.style.scrollSnapType = "none";
        s.scrollTop = 200;
        s.style.scrollSnapType = "y mandatory";
      },
      "another box": (s) => {
        s.style.display = "none";
        s.scrollTop;
        s.style.display = "";
      },
    };
    return entriesOf(Object.keys(changes), (name) =>
      holding(
        `<div id=s style="${SCROLLER}; overflow-anchor: none; scroll-snap-type: y mandatory">`
        + "<div id=room style='height: 40px'></div>"
        + [0, 1, 2, 3].map((i) => `<div id=b${i} style='height: 60px; margin-bottom: 40px; scroll-snap-align: start'>`
          + "</div>").join("") + "<div style='height: 500px'></div></div>",
        ($) => {
          const s = $("s");
          s.scrollTop = 235;
          const before = s.scrollTop;
          changes[name](s, $("b2"), $("room"));
          return `${before} to ${s.scrollTop}`;
        }));
  });

  // Of the areas at one place, the scroller follows the one with the focus, then the :target, then the first.
  await run("the area that is followed", () => {
    const prefer = {
      neither: () => {},
      focus: ($) => $("c1").focus({ preventScroll: true }),
      "focus in it": ($) => $("c1").firstElementChild.focus({ preventScroll: true }),
      target: () => { location.hash = "c1"; },
      "target and focus": ($) => {
        location.hash = "c1";
        $("c0").focus({ preventScroll: true });
      },
      "a focus that has gone": ($) => {
        $("c1").focus({ preventScroll: true });
        $("c1").blur();
      },
    };
    return entriesOf(Object.keys(prefer), (name) =>
      holding(
        scroller("scroll-snap-type: x mandatory", []).replace("</div></div>", "</div>"
          + [0, 1].map((i) => `<div id=c${i} tabindex=0 style="position: absolute; left: 200px; top: 50px; width: 40px;`
            + " height: 20px; scroll-snap-align: start\"><i tabindex=0></i></div>").join("") + "</div>"),
        ($) => {
          const s = $("s");
          s.scrollLeft = 200;
          prefer[name]($);
          s.scrollLeft = 200;
          $("c0").style.left = "300px";
          $("c1").style.left = "400px";
          const value = s.scrollLeft;
          document.activeElement.blur();
          if (location.hash) history.replaceState(null, "", location.pathname);
          return value;
        }));
  });

  // The events.

  await settled();
  const NAMES = ["scrollsnapchanging", "scrollsnapchange", "scroll", "scrollend"];
  const nameOf = (node) => (node ? node.id || node.localName || node.nodeName : null);
  // What `target` hears once `f` has run, each `scroll` event after the first one left out.
  const heard = async (target, f, waits = settled) => {
    const list = [];
    const listener = (e) => {
      if (e.type === "scroll" && list.includes("scroll")) return;
      const names = "snapTargetBlock" in e ? ` ${nameOf(e.snapTargetBlock)} ${nameOf(e.snapTargetInline)}` : "";
      list.push(e.type + names);
    };
    for (const type of NAMES) target.addEventListener(type, listener);
    await f();
    await waits();
    for (const type of NAMES) target.removeEventListener(type, listener);
    return list;
  };
  const ended = (target) => () =>
    new Promise((resolve) => target.addEventListener("scrollend", () => settled().then(resolve), { once: true }));

  await run("events of the first layout", () =>
    holding("", async (_, root) => {
      const list = {};
      for (const place of [0, 30]) {
        const holder = document.createElement("div");
        holder.innerHTML = scroller("scroll-snap-type: both mandatory", [
          ["scroll-snap-align: start", place, place, 60, 40],
        ]);
        list[place] = await heard(holder.firstChild, () => root.append(holder));
        list[`${place}, then to where it is`] = await heard(holder.firstChild, () => holder.firstChild.scrollTo(0, 0));
      }
      return list;
    }));

  await run("events of a scroll", () =>
    entriesOf(["instant", "smooth"], (behavior) =>
      entriesOf(["x mandatory", "both mandatory", "x proximity"], (type) =>
        holding(scroller(`scroll-snap-type: ${type}`, row("scroll-snap-align: start")), async ($) => {
          const s = $("s");
          await settled();
          const to = (left) => heard(s, () => { s.scrollTo({ left, behavior }); }, ended(s));
          return {
            "to an area": await to(170),
            "to another": await to(420),
            "to none": await to(900),
            "to where it is": await heard(s, () => { s.scrollTo({ left: s.scrollLeft, behavior }); }),
            at: at(s),
          };
        }))));

  await run("events of two scrolls in one frame", () =>
    holding(scroller("scroll-snap-type: x mandatory", row("scroll-snap-align: start")), async ($) => {
      await settled();
      const s = $("s");
      return {
        "to two areas": await heard(s, () => {
          s.scrollTo({ left: 150 });
          s.scrollTo({ left: 300 });
        }),
        "there and back": await heard(s, () => {
          s.scrollTo({ left: 450 });
          s.scrollTo({ left: 300 });
        }),
      };
    }));

  await run("events of a change", () => {
    const changes = {
      "the area moves": ($) => { $("b0").style.left = "20px"; },
      "the area goes": ($) => { $("b0").remove(); },
      "the areas go": ($) => { for (const id of ["b0", "b1", "b2", "b3", "b4"]) $(id).remove(); },
      "no type": ($) => { $("s").style.scrollSnapType = "none"; },
      "along the other axis": ($) => { $("s").style.scrollSnapType = "y mandatory"; },
      "another writing mode": ($) => { $("s").style.writingMode = "vertical-lr"; },
      "nothing that counts": ($) => { $("room").style.width = "1100px"; },
    };
    return entriesOf(Object.keys(changes), (name) =>
      holding(scroller("scroll-snap-type: x mandatory", row("scroll-snap-align: start")), async ($) => {
        await settled();
        const s = $("s");
        const list = await heard(s, () => changes[name]($));
        return [...list, at(s)];
      }));
  });

  await run("the event", () =>
    holding(scroller("scroll-snap-type: x mandatory", row("scroll-snap-align: start")), async ($, root) => {
      await settled();
      const s = $("s");
      const list = [];
      s.onscrollsnapchanging = (e) => list.push(["handler", e.type, e === event]);
      root.addEventListener("scrollsnapchange", (e) => list.push(["capture", e.eventPhase]), true);
      root.addEventListener("scrollsnapchange", () => list.push(["bubble"]));
      s.addEventListener("scrollsnapchange", (e) => list.push([
        e.constructor.name, Object.prototype.toString.call(e),
        Object.getPrototypeOf(SnapEvent.prototype) === Event.prototype, Object.keys(SnapEvent.prototype).join(),
        e.bubbles, e.cancelable, e.composed, e.isTrusted, e.target.id, e.eventPhase,
        e.snapTargetInline === $("b1"), e.snapTargetBlock,
      ]));
      s.scrollTo({ left: 150 });
      await settled();
      let error = null;
      try {
        new SnapEvent("scrollsnapchange");
      } catch (e) {
        error = `${e.name}: ${e.message}`;
      }
      return { list, error, handler: typeof window.onscrollsnapchange, document: "onscrollsnapchanging" in document };
    }));

  await run("events of the viewport", () =>
    holding(
      [900, 2100].map((top, i) =>
        `<div id=v${i} style="position: absolute; left: 0; top: ${top}px; width: 9px; height: 1200px;`
        + " scroll-snap-align: start\"></div>").join("") + "<div style='height: 9000px'></div>",
      async () => {
        const list = [];
        const listener = (e) => {
          const where = `at ${nameOf(e.currentTarget) ?? "window"} of ${nameOf(e.target)}`;
          list.push(`${e.type} ${where} for ${nameOf(e.snapTargetBlock)}, ${e.bubbles}`);
        };
        for (const target of [document, window]) {
          for (const type of NAMES.slice(0, 2)) target.addEventListener(type, listener);
        }
        document.documentElement.style.scrollSnapType = "y mandatory";
        await settled();
        scrollTo(0, 2000);
        await settled();
        document.documentElement.style.scrollSnapType = "";
        await settled();
        for (const target of [document, window]) {
          for (const type of NAMES.slice(0, 2)) target.removeEventListener(type, listener);
        }
        return list;
      }));

  await run("events for a pseudo-element and a shadow tree", () =>
    holding(
      "<style>#p::before, #q::after { content: ''; display: block; height: 60px; scroll-snap-align: start }</style>"
      + `<div id=s style="${SCROLLER}; scroll-snap-type: y mandatory"><div id=p></div><div style='height: 90px'></div>`
      + "<div id=q></div><div style='height: 90px'></div><div id=h></div><div style='height: 600px'></div></div>",
      async ($) => {
        $("h").attachShadow({ mode: "open" }).innerHTML =
          "<div id=inside style='height: 60px; scroll-snap-align: start'></div>";
        await settled();
        const s = $("s");
        return {
          after: await heard(s, () => s.scrollTo(0, 150)),
          shadow: await heard(s, () => s.scrollTo(0, 300)),
          before: await heard(s, () => s.scrollTo(0, 0)),
        };
      }));

  // scroll-initial-target.

  const INITIAL = "scroll-initial-target: nearest";
  await run("scroll-initial-target", () =>
    entriesOf(["", "scroll-snap-align: start", "scroll-snap-align: center", "scroll-snap-align: end none",
      "scroll-margin: 10px", "display: none", "visibility: hidden"], (style) =>
      entriesOf(["", "scroll-padding: 15px", "direction: rtl", "scroll-behavior: smooth"], (of) =>
        holding(scroller(of, [[`${INITIAL}; ${style}`, of.includes("rtl") ? -300 : 200, 300, 40, 30]]), ($) =>
          at($("s"))))));

  await run("the scroll-initial-target of several", () =>
    entriesOf(["overflow: visible", "overflow: hidden; width: 80px; height: 80px"], (style) =>
      holding(
        `<div id=s style="${SCROLLER}; overflow-anchor: none"><div style='height: 200px'></div>`
        + `<div id=i style="overflow-anchor: none; ${style}">`
        + `<div style='height: 100px'></div><div id=a style="height: 20px; ${INITIAL}"></div>`
        + `<div id=b style="height: 20px; ${INITIAL}"></div><div style='height: 300px'></div></div>`
        + `<span id=c style="${INITIAL}"><i style='display: inline-block; width: 5px; height: 5px'></i></span>`
        + "<div style='height: 600px'></div></div>",
        ($) => {
          const values = [];
          const say = () => values.push(`${$("s").scrollTop} ${$("i").scrollTop}`);
          say();
          $("a").style.scrollInitialTarget = "none";
          say();
          $("b").remove();
          say();
          return values;
        })));

  await run("how long a scroll-initial-target counts", () =>
    entriesOf(["scrollTo()", "to where it is", "a layout", "a move of the target", "another box", "scrollIntoView()"],
      (what) =>
        holding(scroller("", [[INITIAL, 0, 300, 40, 30]]), async ($) => {
          const s = $("s");
          const list = await heard(s, () => {
            s.scrollTop;
            if (what === "scrollTo()") s.scrollTo(0, 100);
            if (what === "to where it is") s.scrollTo(0, s.scrollTop);
            if (what === "a layout") $("room").style.height = "2000px";
            if (what === "scrollIntoView()") $("room").scrollIntoView();
            if (what === "another box") {
              s.style.display = "none";
              s.scrollTop;
              s.style.display = "";
            }
          });
          const before = s.scrollTop;
          $("b0").style.top = "500px";
          return [...list, `${before} to ${s.scrollTop}`];
        })));

  await run("scroll-initial-target and scroll-snap-type", () =>
    holding(
      scroller("scroll-snap-type: y mandatory", [...column("scroll-snap-align: start"), [INITIAL, 0, 330, 40, 30]]),
      async ($) => {
        const list = await heard($("s"), () => {});
        return [...list, at($("s"))];
      }));

  // Each container scrolls when its own layout ends, and the scroll events come in that order. A flexbox first lays out
  // an item without a height at its full one, where nothing in it overflows downwards.
  await run("the order of several scroll-initial-targets", () => {
    const TARGET = `<div style="height: 300px"></div><div style="height: 20px; ${INITIAL}"></div>`;
    const BESIDE = `<div style="width: 320px; height: 300px"></div>`
      + `<div style="margin-left: 250px; width: 20px; height: 20px; ${INITIAL}"></div>`;
    const one = (id, { style = "", before = "", target = TARGET, after = "" } = {}) =>
      `<div id=${id} style="${SCROLLER}; ${style}">${before}${target}${after}</div>`;
    const flexbox = (item) =>
      `<div style="display: flex; flex-direction: column; height: 200px">${one("s0", { style: "flex: none" })}`
      + `${one("s1", { style: "height: auto; min-height: 0", ...item })}</div>`;
    const documents = {
      "beside each other": [0, 1, 2, 3, 4, 5, 6, 7].map((i) => one(`s${i}`)).join(""),
      "in each other, before the target": one("s0", { before: one("s1", { before: one("s2") }) }) + one("s3"),
      "in each other, after the target": one("s0", { after: one("s1", { after: one("s2") }) }) + one("s3"),
      "an absolute one": one("s0") + one("s1", { style: "position: absolute" }) + one("s2"),
      "a float": one("s0") + one("s1", { style: "float: left" }) + one("s2"),
      "in a flexbox with an order": `<div style="display: flex">${one("s0", { style: "order: 2" })}${one("s1")}`
        + `${one("s2", { style: "order: 1" })}</div>`,
      "in a flexbox that shrinks one": flexbox({}),
      "in a flexbox that shrinks a wide one": flexbox({ before: `<div style="width: 320px; height: 1px"></div>` }),
      "in a flexbox that shrinks one with a target beside": flexbox({ target: BESIDE }),
    };
    return entriesOf(Object.keys(documents), (name) =>
      holding(documents[name], async ($, root) => {
        const order = [];
        root.addEventListener("scroll", (event) => order.push(event.target.id), true);
        await settled();
        return order.join(" ");
      }));
  });

  // Each in a frame of its own, whose viewport no script has scrolled yet.
  await run("the scroll-initial-target of a viewport", () => {
    const TARGET = "<div style='height: 300px'></div><div id=t style='height: 20px'></div><div style='height: 900px'>";
    const calls = {
      nothing: () => {},
      "scrollTo(0, 0)": (view) => view.scrollTo(0, 0),
      "scrollTo({ top: 0 })": (view) => view.scrollTo({ top: 0 }),
      "scrollTo({})": (view) => view.scrollTo({}),
      "scrollBy(0, 0)": (view) => view.scrollBy(0, 0),
      scrollTop: (view) => { view.document.documentElement.scrollTop = 0; },
    };
    // `script` runs in the head, before the document has a layout, `call` after that.
    const inFrame = (style, script, call) =>
      holding("", async (_, root) => {
        const frame = document.createElement("iframe");
        frame.srcdoc = `<!doctype html><style>body { margin: 0 } ${style}</style><script>${script}</script>${TARGET}`;
        const loaded = new Promise((resolve) => frame.addEventListener("load", resolve));
        root.append(frame);
        await loaded;
        await settled();
        const view = frame.contentWindow;
        const before = view.scrollY;
        call(view);
        view.document.getElementById("t").style.scrollInitialTarget = "nearest";
        const at_once = view.scrollY;
        await settled();
        return `${before} ${at_once} ${view.scrollY}`;
      });
    return entriesOf(["before the CSS", "beside other CSS", "in the head"], (when) =>
      entriesOf(Object.keys(calls), (name) =>
        when === "in the head"
          ? inFrame("#t { scroll-initial-target: nearest }", `(${calls[name]})(window)`, () => {})
          : inFrame(when === "before the CSS" ? "" : "#t { scroll-snap-align: start }", "", calls[name])));
  });

  // Runs `hide` with a frame that starts at a target and that `change` may have scrolled since, and tells the offset of
  // its viewport and that of a scroller in it, and their events.
  const inTargetedFrame = (hide, style, change) =>
    holding("", async (_, root) => {
      const frame = document.createElement("iframe");
      const before = (height) => `<div style="height: ${height}"></div><div style="height: 20px; ${INITIAL}"></div>`;
      frame.srcdoc = `<!doctype html><style>body { margin: 0 } ${style}</style>${before("300px")}`
        + `<div id=s style="${SCROLLER}">${before("200px")}</div><div id=room style="height: 900px"></div>`;
      const loaded = new Promise((resolve) => frame.addEventListener("load", resolve));
      root.append(frame);
      await loaded;
      await settled();
      const view = frame.contentWindow;
      const s = view.document.getElementById("s");
      change(view);
      await settled();
      const list = [];
      const hears = ({ type, target }) => list.push(`${type} ${target.id ?? "document"}`);
      for (const type of ["scroll", "scrollend"]) view.document.addEventListener(type, hears, true);
      const say = () => list.push(`${view.scrollY} ${s.scrollTop}`);
      say();
      await hide(frame, view, say);
      say();
      await settled();
      say();
      return list;
    });
  const FRAME_STYLES = { "with scrollbars": "", "without scrollbars": "html { scrollbar-width: none }" };

  // A frame that loses its box and gets it back starts at its target again, unless a script has scrolled it. Then it
  // goes back to where it was, if its content is as large in the first pass of its layout, which has no scrollbar yet.
  await run("a viewport at its scroll-initial-target that is hidden", () => {
    const hidden = (between) => async (frame, view, say) => {
      frame.style.display = "none";
      await between(view, say);
      frame.style.display = "";
    };
    const ways = {
      "and shown at once": hidden(() => {}),
      "and read, and shown at once": hidden((_, say) => say()),
      "and shown some frames later": hidden(async (_, say) => { await settled(); say(); }),
      "and read, and grows, and shown at once": hidden((view, say) => {
        say();
        view.document.getElementById("room").style.height = "2000px";
      }),
      "and grows, and shown some frames later": hidden(async (view, say) => {
        view.document.getElementById("room").style.height = "2000px";
        await settled();
        say();
      }),
    };
    const changes = { nothing: () => {}, "scrollTo(0, 100)": (view) => view.scrollTo(0, 100) };
    return entriesOf(Object.keys(FRAME_STYLES), (style) =>
      entriesOf(Object.keys(changes), (change) =>
        entriesOf(Object.keys(ways), (way) => inTargetedFrame(ways[way], FRAME_STYLES[style], changes[change]))));
  });

  // The page has not heard of the layout's move yet when the frame loses its box.
  await run("a viewport that a layout has just moved, and that is hidden", () => {
    const moves = {
      "to where its content ends": (d) => { d.getElementById("room").style.height = "0"; },
      "to its start": (d) => { d.body.style.display = "none"; },
    };
    const inFrame = (move, shown, style) =>
      inTargetedFrame((frame, view, say) => {
        move(view.document);
        say();
        frame.style.display = "none";
        say();
        if (shown) frame.style.display = "";
      }, style, (view) => view.scrollTo(0, 400));
    return entriesOf(Object.keys(FRAME_STYLES), (style) =>
      entriesOf(Object.keys(moves), (move) =>
        entriesOf(["and shown at once", "and stays so"], (then) =>
          inFrame(moves[move], then === "and shown at once", FRAME_STYLES[style]))));
  });

  // Styles that come from elsewhere than the page's own markup.
  await run("where the style comes from", () => {
    const markup = scroller("", [["scroll-snap-align: start", 0, 130, 60, 40]]);
    const ways = {
      "style.scrollSnapType": (s) => { s.style.scrollSnapType = "y mandatory"; },
      "style.cssText": (s) => { s.style.cssText += "; scroll-snap-type: y mandatory"; },
      attributeStyleMap: (s) => { s.attributeStyleMap.set("scroll-snap-type", "y mandatory"); },
      "a variable": (s) => { s.style.cssText += "; --t: y mandatory; scroll-snap-type: var(--t)"; },
      "a style sheet": (s, root) => {
        root.insertAdjacentHTML("afterbegin", "<style>#s { scroll-snap-type: y mandatory }</style>");
      },
      "insertRule()": (s, root) => {
        const style = root.appendChild(document.createElement("style"));
        style.sheet.insertRule("#s { scroll-snap-type: y mandatory }");
      },
      "another document": (s, root) => {
        const other = new DOMParser().parseFromString(
          markup.replace("overflow: hidden", "overflow: hidden; scroll-snap-type: y mandatory"), "text/html");
        s.replaceWith(document.adoptNode(other.body.firstChild));
      },
    };
    return entriesOf(Object.keys(ways), (way) =>
      holding(markup, async ($, root) => {
        await settled();
        ways[way]($("s"), root);
        const value = at($("s"));
        await settled();
        return `${value} ${at($("s"))}`;
      }));
  });

  // In a frame whose other CSS names nothing by which a layout may scroll something.
  await run("a scroll-initial-target that a script gives a keyframe", () =>
    entriesOf(["read at once", "read some frames later"], (when) =>
      holding("", async (_, root) => {
        const frame = document.createElement("iframe");
        frame.srcdoc = "<!doctype html><style>body { margin: 0 } @keyframes k { 0%, 100% { opacity: 1 } }</style>"
          + "<div style='height: 300px'></div><div style='height: 20px; animation: k 100s'></div>"
          + "<div style='height: 900px'></div>";
        const loaded = new Promise((resolve) => frame.addEventListener("load", resolve));
        root.append(frame);
        await loaded;
        await settled();
        const view = frame.contentWindow;
        const list = [view.scrollY];
        view.addEventListener("scroll", () => list.push(`scroll at ${view.scrollY}`));
        view.document.styleSheets[0].cssRules[1].cssRules[0].style.scrollInitialTarget = "nearest";
        if (when === "read at once") list.push(view.scrollY);
        await settled();
        return [...list, view.scrollY];
      })));

  return JSON.stringify(cases);
})()
