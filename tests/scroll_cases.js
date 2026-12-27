// Scrolling in a Page that a Session opened at an empty page, which tests/test_page_scrolling.py runs and compares with
// what Chrome 157 gave for the same script on the same page, in tests/data/scroll_cases.json: how far a script scrolls
// a box and the viewport, what scrolls at all, the scroll and scrollend events and their frames, the promises, what
// keeps an offset and what loses it, sticky boxes, hit tests, the scrollbars' sizes and visualViewport. Its value is a
// promise of the record as JSON, each case's value or error by name. No case has text whose size shows, scrolls
// smoothly, or depends on how large the window is.

(async () => {
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = await f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
  };
  // The callbacks of the next frame, after its events.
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
      scrollTo(0, 0);
      await settled();
    }
  };
  const SCROLLER = "width: 100px; height: 100px; overflow: hidden";
  const scroller = (id, style = "", content = "width: 300px; height: 250px") =>
    `<div id=${id} style="${SCROLLER}; ${style}"><div style="${content}"></div></div>`;
  const TALL = "<div style='width: 5000px; height: 9000px'></div>";
  const at = (e) => `${e.scrollLeft},${e.scrollTop}`;
  const viewportAt = (w = window) => `${w.scrollX},${w.scrollY}`;
  const round = (value) => Math.round(value * 1000) / 1000;
  // The farthest offsets of `e` at each end.
  const range = (e) => {
    e.scrollTo(-1e6, -1e6);
    const start = at(e);
    e.scrollTo(1e6, 1e6);
    return `${start} to ${at(e)}`;
  };
  // What `f` throws, or what its promise rejects with, and which of them it was.
  const error = async (f) => {
    try {
      const promise = f();
      return await promise.then(() => "none", (e) => `rejected ${e.name}: ${e.message}`);
    } catch (e) {
      return `threw ${e.name}: ${e.message}`;
    }
  };

  // Offsets.

  await run("scrollLeft and scrollTop", () =>
    holding(scroller("a"), ($) => {
      const a = $("a");
      const values = [0, 10, 10.4, 10.5, 10.6, -5, 1e6, "20", null, undefined, NaN, Infinity, -Infinity, 1e300];
      return values.map((value) => {
        a.scrollLeft = 7;
        a.scrollTop = 7;
        a.scrollLeft = value;
        a.scrollTop = value;
        return `${String(value)}: ${at(a)}`;
      });
    }));

  await run("scrollTo() and scrollBy()", () =>
    holding(scroller("a"), ($) => {
      const a = $("a");
      const calls = {
        "to 30,40": () => a.scrollTo(30, 40),
        "to left": () => a.scrollTo({ left: 5 }),
        "to top": () => a.scrollTo({ top: 6 }),
        "to nothing": () => a.scrollTo({}),
        "to no argument": () => a.scrollTo(),
        "to null": () => a.scrollTo(null),
        "to NaN": () => a.scrollTo({ left: NaN, top: 50 }),
        "to Infinity": () => a.scrollTo(Infinity, 60),
        "scroll()": () => a.scroll(12, 13),
        "by 1,2": () => a.scrollBy(1, 2),
        "by -5 left": () => a.scrollBy({ left: -5 }),
        "by fractions": () => a.scrollBy(0.4, 0.6),
        "by NaN": () => a.scrollBy(NaN, 5),
        "by too much": () => a.scrollBy(1e6, 1e6),
        "at once": () => a.scrollTo({ left: 1, top: 2, behavior: "instant" }),
      };
      return Object.entries(calls).map(([name, call]) => {
        call();
        return `${name}: ${at(a)}`;
      });
    }));

  await run("errors", () =>
    holding(scroller("a"), ($) =>
      Promise.all([
        () => $("a").scrollTo(1),
        () => $("a").scrollBy("x"),
        () => $("a").scrollTo({ behavior: "slow" }),
        () => scrollTo(1),
        () => scrollBy({ left: 1, behavior: "" }),
        () => Element.prototype.scrollTo.call(document, 1, 2),
      ].map(error))));

  await run("what scrolls", () =>
    holding(
      ["hidden", "auto", "scroll", "clip", "visible", "clip auto", "hidden visible", "visible hidden", "clip hidden"]
        .map((overflow, i) => scroller(`a${i}`, `overflow: ${overflow}`))
        .join(""),
      ($, root) =>
        [...root.querySelectorAll("[id]")].map((e) => {
          e.scrollTo(20, 30);
          return `${e.style.overflow}: ${at(e)}`;
        }),
    ));

  await run("elements of other kinds", () =>
    holding(
      `<div id=contents style="display: contents; overflow: scroll"><p style="height: 500px"></p></div>
       <span id=inline style="overflow: scroll"><span style="display: block; height: 500px"></span></span>
       <span id=inline_block style="display: inline-block; ${SCROLLER}"><p style="height: 500px"></p></span>
       <div id=flex style="display: flex; ${SCROLLER}"><div style="flex: none; width: 300px"></div></div>
       <div id=none style="display: none; overflow: scroll"></div>`,
      ($, root) =>
        [...root.querySelectorAll("[id]")].map((e) => {
          e.scrollTo(20, 30);
          return `${e.id}: ${at(e)}`;
        }),
    ));

  await run("ranges", () =>
    holding(
      scroller("plain") +
        scroller("small", "", "width: 10px; height: 10px") +
        scroller("padding", "padding: 10px; border: 3px solid") +
        scroller("rtl", "direction: rtl") +
        scroller("vertical_rl", "writing-mode: vertical-rl") +
        scroller("vertical_lr", "writing-mode: vertical-lr") +
        scroller("sideways_lr", "writing-mode: sideways-lr") +
        scroller("row_reverse", "display: flex; flex-direction: row-reverse", "flex: none; width: 300px") +
        scroller("column_reverse", "display: flex; flex-direction: column-reverse", "flex: none; height: 300px") +
        scroller("fraction", "width: 100.4px; height: 99.6px", "width: 200.3px; height: 200.7px") +
        scroller("zoomed", "zoom: 2") +
        scroller("zoomed_content", "", "zoom: 1.5; width: 201px; height: 101px"),
      ($, root) => Object.fromEntries([...root.querySelectorAll("[id]")].map((e) => [e.id, range(e)])),
    ));

  await run("an element outside the document", async () => {
    const e = document.createElement("div");
    e.style.cssText = SCROLLER;
    e.scrollTop = 10;
    const result = await e.scrollTo(1, 2);
    return [at(e), JSON.stringify(result)];
  });

  await run("the viewport", () =>
    holding(TALL + "<div id=fixed style='position: fixed; top: 5px; left: 6px'></div>", ($, root) => {
      const read = () => [
        viewportAt(),
        `${pageXOffset},${pageYOffset}`,
        `root ${at(document.documentElement)}`,
        `body ${at(document.body)}`,
        `content ${round(root.getBoundingClientRect().top)}`,
        `fixed ${$("fixed").getBoundingClientRect().x},${$("fixed").getBoundingClientRect().y}`,
        `offsetTop ${root.offsetTop}`,
      ].join("; ");
      const calls = {
        "scrollTo()": () => scrollTo(10, 200),
        "scroll()": () => scroll({ top: 300 }),
        "scrollBy()": () => scrollBy(5, -50),
        "the root's scrollTop": () => (document.documentElement.scrollTop = 80),
        "the root's scrollBy()": () => document.documentElement.scrollBy(1, 1),
        "the body's scrollTop": () => (document.body.scrollTop = 500),
        "negative": () => scrollTo(-10, -10),
      };
      return Object.entries(calls).map(([name, call]) => {
        call();
        return `${name}: ${read()}`;
      });
    }));

  await run("a viewport with nothing to scroll to", async () => {
    scrollTo(100, 100);
    return viewportAt();
  });

  // A frame with a document of `html`, loaded.
  const framed = (html, f) =>
    holding("<iframe></iframe>", async ($, root) => {
      const element = root.firstChild;
      const loaded = new Promise((resolve) => (element.onload = resolve));
      element.srcdoc = html;
      await loaded;
      await settled();
      return f(element.contentWindow, element.contentDocument, element);
    });

  await run("quirks mode", async () => {
    const read = (html) =>
      holding("<iframe></iframe>", async ($, root) => {
        const w = root.firstChild.contentWindow;
        w.document.write(html);
        w.document.close();
        const d = w.document;
        const scrolling = d.scrollingElement;
        d.body.scrollTop = 40;
        const body = `body ${d.body.scrollTop}, root ${d.documentElement.scrollTop}, window ${w.scrollY}`;
        d.documentElement.scrollTop = 25;
        const root_ = `body ${d.body.scrollTop}, root ${d.documentElement.scrollTop}, window ${w.scrollY}`;
        return `${d.compatMode} ${scrolling && scrolling.localName}: ${body}; ${root_}`;
      });
    return [
      await read(`<body style="margin: 0">${TALL}`),
      await read(`<body style="margin: 0; height: 100px; overflow: scroll">${TALL}`),
      await read(`<html style="overflow: hidden"><body style="margin: 0; height: 100px; overflow: scroll">${TALL}`),
    ];
  });

  // What keeps an offset.

  await run("a box that goes and comes back", () =>
    holding(scroller("a") + "<div id=b></div>", ($) => {
      const a = $("a");
      const after = (change) => {
        a.scrollTo(30, 40);
        change();
        return at(a);
      };
      const styled = (name, value, back) => () => {
        a.style.setProperty(name, value);
        a.offsetTop;
        a.style.setProperty(name, back);
      };
      return {
        "display: none": after(styled("display", "none", "block")),
        "display: none, read": after(() => {
          a.style.display = "none";
          at(a);
          a.style.display = "block";
        }),
        "display: inline-block": after(styled("display", "inline-block", "block")),
        "overflow: visible": after(styled("overflow", "visible", "hidden")),
        "overflow: clip": after(styled("overflow", "clip", "hidden")),
        "an ancestor's display": after(() => {
          a.parentNode.style.display = "none";
          a.offsetTop;
          a.parentNode.style.display = "";
        }),
        "removed": after(() => {
          const next = a.nextSibling;
          a.remove();
          next.before(a);
        }),
        "moved": after(() => $("b").append(a)),
        "moveBefore()": after(() => $("b").parentNode.moveBefore(a, $("b"))),
      };
    }));

  await run("content that reaches less far", () =>
    holding(scroller("a"), ($) => {
      const a = $("a");
      const content = a.firstChild;
      const values = [];
      a.scrollTo(150, 120);
      for (const height of ["180px", "250px", "50px", "250px"]) {
        content.style.height = height;
        values.push(at(a));
      }
      a.scrollTo(150, 120);
      // Unseen, as nothing lays it out in between.
      content.style.height = "50px";
      content.style.height = "250px";
      values.push(at(a));
      a.style.height = "200px";
      values.push(at(a));
      return values;
    }));

  await run("a viewport whose content reaches less far", () =>
    framed(`<!doctype html><body style="margin: 0"><div style="height: 1000px"></div>`, (w, d) => {
      const content = d.body.firstChild;
      const values = [];
      w.scrollTo(0, 500);
      for (const height of ["400px", "1000px", "10px", "1000px"]) {
        content.style.height = height;
        values.push(viewportAt(w));
      }
      return values;
    }));

  await run("a frame that is hidden and shown", () =>
    framed(
      `<!doctype html><body style="margin: 0">${scroller("a")}${TALL}`,
      async (w, d, element) => {
        const log = [];
        w.scrollTo(0, 300);
        d.getElementById("a").scrollTop = 50;
        await settled();
        for (const type of ["scroll", "scrollend"]) {
          d.addEventListener(type, (e) => log.push(`${type} ${e.target.id || "document"}`), true);
        }
        element.style.display = "none";
        await settled();
        log.push(`hidden ${viewportAt(w)} ${d.getElementById("a").scrollTop}`);
        w.scrollTo(0, 70);
        log.push(`scrolled ${viewportAt(w)}`);
        element.style.display = "";
        await settled();
        log.push(`shown ${viewportAt(w)} ${d.getElementById("a").scrollTop}`);
        return log;
      },
    ));

  // Runs `change` with a scrolled frame, and tells the frame's scroll events and offset then.
  const inFrame = (change) =>
    framed(`<!doctype html><body style="margin: 0">${TALL}`, async (w, d, element) => {
      const log = [];
      w.scrollTo(0, 300);
      await settled();
      for (const type of ["scroll", "scrollend"]) d.addEventListener(type, () => log.push(type));
      await change(element, d.body.firstChild, () => log.push(viewportAt(w)));
      await settled();
      return [...log, viewportAt(w)];
    });

  await run("a frame that is hidden and shown at once", () =>
    inFrame((element, content, read) => {
      element.style.display = "none";
      read();
      element.style.display = "";
      read();
    }));

  await run("a frame that changes while it is hidden", () =>
    inFrame(async (element, content) => {
      element.style.display = "none";
      await settled();
      content.style.height = "8000px";
      element.style.display = "";
    }));

  // Events.

  // Writes each scroll event at `targets`, by name, into a log, and each of the next frames' callbacks.
  const watching = (targets) => {
    const log = [];
    for (const [name, target] of Object.entries(targets)) {
      for (const type of ["scroll", "scrollend"]) target.addEventListener(type, () => log.push(`${type} ${name}`));
    }
    return {
      log,
      frames: async (count = 3) => {
        for (let i = 1; i <= count; ++i) {
          await frame();
          log.push(`frame ${i}`);
        }
        // Without what the listeners hear after the case.
        return [...log];
      },
    };
  };

  await run("events of the scrolls of a task", () =>
    holding(scroller("a") + scroller("b"), async ($) => {
      const [a, b] = [$("a"), $("b")];
      const { log, frames } = watching({ a, b });
      await settled();
      a.scrollTop = 10;
      b.scrollTop = 10;
      a.scrollTop = 20;
      log.push("scrolled");
      return frames();
    }));

  await run("events of the viewport and a box", () =>
    holding(TALL + scroller("a"), async ($) => {
      const { frames } = watching({ window, document, a: $("a") });
      await settled();
      $("a").scrollTop = 10;
      scrollTo(0, 10);
      return frames();
    }));

  await run("events of scrolls that go nowhere", () =>
    holding(scroller("a"), async ($) => {
      const a = $("a");
      const { log, frames } = watching({ a });
      a.scrollTo(200, 150);
      await settled();
      log.length = 0;
      a.scrollTo(200, 150);
      a.scrollTo(1e6, 1e6);
      a.scrollBy(0, 0.4);
      return frames();
    }));

  await run("events of a scroll there and back", () =>
    holding(scroller("a"), async ($) => {
      const { frames } = watching({ a: $("a") });
      await settled();
      $("a").scrollTop = 10;
      $("a").scrollTop = 0;
      return frames();
    }));

  await run("events of a scroll from a listener", () =>
    holding(scroller("a") + scroller("b"), async ($) => {
      const [a, b] = [$("a"), $("b")];
      const { frames } = watching({ a, b });
      a.addEventListener("scroll", () => (b.scrollTop = 10), { once: true });
      await settled();
      a.scrollTop = 10;
      return frames();
    }));

  await run("events of a scroll from a frame's callback", () =>
    holding(scroller("a"), async ($) => {
      const { frames } = watching({ a: $("a") });
      await settled();
      await frame();
      $("a").scrollTop = 10;
      return frames();
    }));

  await run("events of content that reaches less far", () =>
    holding(scroller("a"), async ($) => {
      const a = $("a");
      const { log, frames } = watching({ a });
      a.scrollTo(0, 150);
      await settled();
      log.length = 0;
      a.firstChild.style.height = "120px";
      return frames(4);
    }));

  await run("events of content that reaches less far, read at once", () =>
    holding(scroller("a"), async ($) => {
      const a = $("a");
      const { log, frames } = watching({ a });
      a.scrollTo(0, 150);
      await settled();
      log.length = 0;
      a.firstChild.style.height = "120px";
      log.push(at(a));
      return frames(4);
    }));

  await run("events of content that reaches less far, in a box that was hidden", () =>
    holding(scroller("a"), async ($) => {
      const a = $("a");
      const { log, frames } = watching({ a });
      a.scrollTo(0, 150);
      for (const display of ["none", "block"]) {
        a.style.display = display;
        await settled();
      }
      log.length = 0;
      a.firstChild.style.height = "120px";
      return frames(4);
    }));

  await run("a scrolled box that goes before the frame", () =>
    holding(scroller("a") + scroller("b"), async ($) => {
      const [a, b] = [$("a"), $("b")];
      const { frames } = watching({ a, b });
      await settled();
      a.scrollTop = 10;
      a.remove();
      b.scrollTop = 10;
      b.style.display = "none";
      return frames();
    }));

  await run("the events' members", () =>
    holding(TALL + scroller("a"), async ($) => {
      const log = [];
      const listener = (e) =>
        log.push([e.type, e.target.id || e.target.nodeName, Object.prototype.toString.call(e), e.bubbles, e.cancelable,
          e.composed, e.isTrusted, e.eventPhase].join(" "));
      await settled();
      for (const type of ["scroll", "scrollend"]) {
        addEventListener(type, listener, true);
        $("a").addEventListener(type, listener);
        document.body.addEventListener(type, listener);
      }
      $("a").scrollTop = 10;
      scrollTo(0, 10);
      await settled();
      for (const type of ["scroll", "scrollend"]) removeEventListener(type, listener, true);
      for (const type of ["scroll", "scrollend"]) document.body.removeEventListener(type, listener);
      return log;
    }));

  // Promises.

  await run("promises", () =>
    holding(scroller("a"), async ($) => {
      const a = $("a");
      const results = {
        "a scroll": a.scrollTo(0, 10),
        "one that goes nowhere": a.scrollTo(0, 10),
        "one by nothing": a.scrollBy(0, 0),
        "scroll()": a.scroll({ top: 20 }),
        "the viewport's": window.scrollTo(0, 0),
        "a box that does not scroll": document.body.scrollTo(0, 10),
      };
      const values = {};
      for (const [name, promise] of Object.entries(results)) {
        const value = await promise;
        values[name] = [
          Object.prototype.toString.call(promise),
          JSON.stringify(value),
          Object.getPrototypeOf(value) === Object.prototype,
        ].join(" ");
      }
      return values;
    }));

  await run("a promise settles after the script's own", () =>
    holding(scroller("a"), async ($) => {
      const log = [];
      const promise = $("a").scrollTo(0, 10).then(() => log.push("scrolled"));
      await Promise.resolve().then(() => log.push("microtask"));
      await promise;
      return log;
    }));

  // Sticky boxes.

  await run("sticky boxes", () =>
    holding(
      `<div id=a style="${SCROLLER}; position: relative">
         <div id=top style="position: sticky; top: 5px; height: 10px"></div>
         <div style="height: 60px"><div id=held style="position: sticky; top: 20px; height: 10px"></div></div>
         <div style="width: 250px; height: 300px">
           <div id=left style="position: sticky; left: 5px; width: 10px; height: 10px"></div>
         </div>
         <div id=bottom style="position: sticky; bottom: 0; height: 10px"></div>
       </div>`,
      ($) => {
        const a = $("a");
        const places = () =>
          ["top", "held", "left", "bottom"].map((id) => {
            const [box, inner] = [a.getBoundingClientRect(), $(id).getBoundingClientRect()];
            return `${id} ${round(inner.x - box.x)},${round(inner.y - box.y)} (${$(id).offsetTop})`;
          }).join("; ");
        const values = [places()];
        for (const [x, y] of [[0, 30], [40, 55], [1e6, 1e6], [0, 0]]) {
          a.scrollTo(x, y);
          values.push(`${at(a)}: ${places()}`);
        }
        return values;
      },
    ));

  // Hit tests of what has scrolled: each element by its id, or by its name if it has none.

  const nameOf = (e) => (e ? e.id || e.localName : null);
  const hit = (x, y, d = document) => nameOf(d.elementFromPoint(x, y));
  const hits = (x, y) => document.elementsFromPoint(x, y).map(nameOf).join(" ");
  // Cells of 50px by 50px that fill 300px by 250px, each named after its row and column.
  const cell = (r, c) =>
    `<div id=r${r}c${c} style="position: absolute; left: ${50 * c}px; top: ${50 * r}px; width: 50px; height: 50px"></div>`;
  const CELLS = `<div id=c style="position: relative; width: 300px; height: 250px">${
    [0, 1, 2, 3, 4].flatMap((r) => [0, 1, 2, 3, 4, 5].map((c) => cell(r, c))).join("")}</div>`;
  const AT = "position: fixed; left: 20px; top: 30px";
  const FAR = "position: absolute; left: 200px; top: 3000px";

  await run("elementFromPoint() in a scroller", () =>
    holding(`<div id=s style="${SCROLLER}; ${AT}">${CELLS}</div>`, ($) => {
      const before = hit(25, 35);
      $("s").scrollTo(30, 60);
      const points = [[25, 35], [70, 35], [119, 129], [19, 35], [25, 135]].map(([x, y]) => hit(x, y));
      const list = hits(25, 35);
      $("s").scrollTo(200, 150);
      return [before, points, list, hit(25, 35)];
    }));

  await run("elementFromPoint() over scrollbars", () =>
    holding(`<div id=s style="${SCROLLER}; ${AT}; overflow: scroll">${CELLS}</div>`, ($) => {
      $("s").scrollTo(30, 60);
      return [hit(100, 110), hit(115, 80), hit(70, 125), hit(115, 125)];
    }));

  await run("elementFromPoint() in a scrolled viewport", () =>
    holding(
      `${TALL}<div id=b style="${FAR}; width: 100px; height: 50px"></div>
      <div id=f style="position: fixed; left: 10px; top: 10px; width: 20px; height: 20px"></div>`,
      () => {
        const read = () => [hit(150, 120), hit(99, 120), hit(150, 99), hit(15, 15)];
        const before = read();
        scrollTo(100, 2900);
        return [before, read(), hits(150, 120)];
      }));

  await run("elementFromPoint() in a scroller in a scrolled viewport", () =>
    holding(`${TALL}<div id=s style="${SCROLLER}; ${FAR}">${CELLS}</div>`, ($) => {
      scrollTo(100, 2900);
      $("s").scrollTo(30, 60);
      return [hit(105, 105), hit(199, 199), hit(99, 105)];
    }));

  await run("elementFromPoint() under a sticky box", () =>
    holding(
      `<div id=s style="${SCROLLER}; ${AT}"><div id=h style="position: sticky; top: 0; height: 20px"></div>
      ${["a", "b", "d"].map((id) => `<div id=${id} style="height: 100px"></div>`).join("")}</div>`,
      ($) => {
        const read = () => [hit(25, 35), hit(25, 55)];
        const before = read();
        $("s").scrollTo(0, 130);
        return [before, read()];
      }));

  await run("elementFromPoint() in a scrolled frame", () =>
    framed(
      `<!doctype html><body style="margin: 0">${TALL}<div id=b style="${FAR}; width: 100px; height: 50px"></div>`,
      (w, d) => {
        const before = hit(150, 120, d);
        w.scrollTo(100, 2900);
        return [before, hit(150, 120, d), hit(99, 120, d)];
      }));

  // Scrollbars and visualViewport.

  await run("scrollbars of a box", () =>
    holding(
      ["auto", "thin", "none"]
        .map((width) =>
          `<div id=${width} style="width: 100px; height: 100px; overflow: scroll; scrollbar-width: ${width}">` +
          `<div style="width: 300px; height: 250px"></div></div>`)
        .join(""),
      ($, root) =>
        [...root.querySelectorAll("[id]")].map((e) => `${e.id}: ${e.clientWidth}x${e.clientHeight} ${range(e)}`),
    ));

  // By how many device pixels what shows of the viewport is less wide and high than `full`, its size without scrollbars,
  // which is a fraction in some windows. clientWidth is that size as a whole number, and a media query has the whole
  // window's.
  const viewportLess = (w, full) => {
    const viewport = w.visualViewport;
    const root = w.document.documentElement;
    const less = [full.width - viewport.width, full.height - viewport.height];
    return [
      `visual ${less.map((size) => Math.round(size * w.devicePixelRatio))}`,
      `client off ${root.clientWidth - Math.round(viewport.width)},${root.clientHeight - Math.round(viewport.height)}`,
      `width matches ${w.matchMedia(`(min-width: ${w.innerWidth - 1}px) and (max-width: ${w.innerWidth + 1}px)`).matches}`,
    ].join("; ");
  };

  await run("scrollbars of the viewport", async () => {
    const full = { width: visualViewport.width, height: visualViewport.height };
    const read = (style, content) =>
      holding(content, () => {
        document.documentElement.style.cssText = style;
        try {
          return viewportLess(window, full);
        } finally {
          document.documentElement.style.cssText = "";
        }
      });
    return {
      none: await read("", ""),
      vertical: await read("", "<div style='height: 9000px'></div>"),
      both: await read("", TALL),
      hidden: await read("overflow: hidden", TALL),
      thin: await read("scrollbar-width: thin", TALL),
      "no width": await read("scrollbar-width: none", TALL),
      gutter: await read("scrollbar-gutter: stable", ""),
    };
  });

  await run("scrollbars of a frame", () =>
    framed(`<!doctype html><body style="margin: 0">${TALL}`, (w) => [
      `${w.visualViewport.width}x${w.visualViewport.height}`,
      `${w.document.documentElement.clientWidth}x${w.document.documentElement.clientHeight}`,
      viewportLess(w, { width: 300, height: 150 }),
    ]));

  await run("visualViewport", () =>
    holding(TALL, () => {
      const viewport = visualViewport;
      const names = ["offsetLeft", "offsetTop", "pageLeft", "pageTop", "scale"];
      const read = () => names.map((name) => `${name} ${viewport[name]}`).join("; ");
      const before = read();
      scrollTo(10, 200);
      return [before, read(), viewport === visualViewport];
    }));

  await run("visualViewport of a frame that goes", () =>
    framed("<!doctype html><body>", (w, d, element) => {
      const viewport = w.visualViewport;
      element.remove();
      const names = ["offsetLeft", "offsetTop", "pageLeft", "pageTop", "width", "height", "scale"];
      return names.map((name) => viewport[name]);
    }));

  await run("visualViewport's resize", () =>
    holding("<div id=a></div>", async ($) => {
      const log = [];
      const listener = (e) => log.push(`${e.type} ${e.target === window ? "window" : "visualViewport"} ${e.bubbles}`);
      addEventListener("resize", listener);
      visualViewport.addEventListener("resize", listener);
      await settled();
      for (const height of ["9000px", "9500px", "0"]) {
        $("a").style.height = height;
        log.push(height);
        for (let i = 1; i <= 3; ++i) {
          await frame();
          log.push(`frame ${i}`);
        }
        await task();
      }
      removeEventListener("resize", listener);
      visualViewport.removeEventListener("resize", listener);
      return log;
    }));

  return JSON.stringify(cases);
})()
