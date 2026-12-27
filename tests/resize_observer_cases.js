// ResizeObserver, its loop, and the change events of media queries in a Page that a Session opened at an empty page,
// which tests/test_page_resize_observer.py runs and compares with what Chrome 157 gave for the same script on the same
// page, in tests/data/resize_observer_cases.json. Its value is a promise of the results as JSON, by the cases' names.
// No case has text or a scrollbar in it, whose sizes go by the platform.

(async () => {
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  // A task after the one that runs now, which for a frame's callback is the frame's.
  const task = () =>
    new Promise((resolve) => {
      const { port1, port2 } = new MessageChannel();
      port1.onmessage = () => resolve(port1.close());
      port2.postMessage(null);
    });
  const settle = async (count = 3) => {
    for (let i = 0; i < count; ++i) await frame();
    await task();
  };
  const add = (html, parent = document.body) => {
    const template = document.createElement("template");
    template.innerHTML = html;
    const e = template.content.firstElementChild;
    parent.append(e);
    return e;
  };
  const sizes = (array) => array.map((size) => [size.inlineSize, size.blockSize]);
  const plain = (entry) => {
    const { x, y, width, height } = entry.contentRect;
    return {
      rect: [x, y, width, height],
      content: sizes(entry.contentBoxSize),
      border: sizes(entry.borderBoxSize),
      pixels: sizes(entry.devicePixelContentBoxSize),
    };
  };
  // What an observer of the element with the id t in `html` hears of it first.
  const first = async (html) => {
    const e = add(html);
    const target = e.id === "t" ? e : e.querySelector("#t");
    let heard = null;
    const observer = new ResizeObserver((entries) => {
      heard ??= plain(entries[0]);
    });
    observer.observe(target);
    await settle(2);
    observer.disconnect();
    e.remove();
    return heard;
  };
  const each = async (cases) => {
    const results = {};
    for (const [name, html] of Object.entries(cases)) results[name] = await first(html);
    return results;
  };
  const observers = [];
  const observing = (callback, Observer = ResizeObserver) => {
    const observer = new Observer(callback);
    observers.push(observer);
    return observer;
  };
  // Runs `run` with a log, to which each frame adds "frame" until `count` have run, and each error its message. What it
  // returns undoes what it did, but for the observers that it made with observing(). A case can end with something that
  // goes on, and a slow machine runs another frame before the last task, of which nothing counts.
  const logged = async (run, count = 6) => {
    const log = [];
    let isOver = false;
    const tell = (line) => {
      if (!isOver) log.push(line);
    };
    const onerror = (event) => {
      tell(`error: ${event.message}`);
      event.preventDefault();
    };
    addEventListener("error", onerror);
    await settle(1);
    const undo = await run(tell);
    for (let i = 0; i < count; ++i) {
      await frame();
      tell("frame");
    }
    requestAnimationFrame(() => (isOver = true));
    await task();
    const logged = [...log];
    for (const observer of observers.splice(0)) observer.disconnect();
    undo();
    removeEventListener("error", onerror);
    return logged;
  };
  const caught = (f) => {
    try {
      return String(f());
    } catch (e) {
      return `${e.name}: ${e.message}`;
    }
  };

  const cases = {
    boxes: () =>
      each({
        plain: `<div id=t style="width: 100px; height: 50px"></div>`,
        edges: `<div id=t style="width: 100px; height: 50px; padding: 1px 2px 3px 4px; border: 5px solid; margin: 6px"></div>`,
        border_box: `<div id=t style="box-sizing: border-box; width: 100px; height: 50px; padding: 10px; border: 1px solid"></div>`,
        vertical: `<div id=t style="writing-mode: vertical-rl; width: 100px; height: 50px; padding: 1px 2px 3px 4px"></div>`,
        sideways: `<div id=t style="writing-mode: sideways-lr; width: 100px; height: 50px"></div>`,
        fraction: `<div id=t style="width: 100.3px; height: 50.7px; padding: 0.4px"></div>`,
        no_size: `<div id=t style="width: 0"></div>`,
        no_box: `<div id=t style="display: none; width: 100px; height: 50px"></div>`,
        in_no_box: `<div style="display: none"><div id=t style="width: 100px; height: 50px"></div></div>`,
        contents: `<div id=t style="display: contents"><div style="width: 100px; height: 50px"></div></div>`,
        inline: `<span id=t style="padding: 5px"></span>`,
        inline_block: `<span id=t style="display: inline-block; width: 100px; height: 50px"></span>`,
        image: `<img id=t width=30 height=20 style="padding: 2px" alt="">`,
        svg: `<svg id=t width=30 height=20 style="border: 1px solid"></svg>`,
        cell: `<table style="border-spacing: 0"><tr><td id=t style="width: 40px; height: 30px; padding: 3px"></td></tr></table>`,
        row: `<table style="border-spacing: 0"><tr id=t><td style="width: 40px; height: 30px; padding: 3px"></td></tr></table>`,
        zoomed: `<div style="zoom: 2"><div id=t style="width: 100px; height: 50px; padding: 1px"></div></div>`,
        scaled: `<div id=t style="width: 100px; height: 50px; transform: scale(2)"></div>`,
        columns: `<div style="columns: 2; width: 200px; column-gap: 0; height: 50px"><div id=t style="height: 80px"></div></div>`,
        hidden_content: `<div style="content-visibility: hidden"><div id=t style="width: 100px; height: 50px"></div></div>`,
        with_hidden_content: `<div id=t style="content-visibility: hidden; width: 100px; height: 50px"></div>`,
        closed_details: `<details><div id=t style="width: 100px; height: 50px"></div></details>`,
        overflow_clip: `<div id=t style="overflow: hidden; width: 100px; height: 50px"><div style="height: 90px"></div></div>`,
      }),

    // The elements of an SVG image, whose size is their bounding box's, and which of their changes are heard of.
    svg: async () => {
      const image = (content, attributes = "") => `<svg width=200 height=200 ${attributes}>${content}</svg>`;
      const results = await each({
        circle: image(`<circle id=t cx=100 cy=100 r=50 stroke=black stroke-width=4 />`),
        ellipse: image(`<ellipse id=t cx=5 cy=5 rx=2.25 ry=5 />`, `viewBox="0 0 20 20"`),
        line: image(`<line id=t x1=0 y1=0 x2=10 y2=0 stroke=black />`),
        turned: image(`<rect id=t width=10 height=20 transform="rotate(45)" />`),
        group: image(
          `<g id=t><rect x=10 y=10 width=30 height=20 /><rect x=100 y=5 width=10 height=10 transform="scale(2)" /></g>`,
        ),
        empty_group: image(`<g id=t></g>`),
        inner_svg: image(`<svg id=t x=10 width=50 height=40><rect width=20 height=10 /></svg>`),
        gradient: image(`<linearGradient id=t><stop offset=0 /></linearGradient>`),
        no_box: image(`<circle id=t r=50 style="display: none" />`),
        zoomed: `<div style="zoom: 2">${image(`<rect id=t width=10.25 height=10 />`)}</div>`,
        // Its place counts for no pixel, where a box's would.
        at_half: `<div style="padding: 0.5px">${image(`<rect id=t width=10.5 height=10.5 />`)}</div>`,
      });
      const svg = add(image(`<circle r=50 />`));
      const circle = svg.firstChild;
      const heard = [];
      let change = "start";
      let same = null;
      const observer = new ResizeObserver(([entry]) => {
        heard.push(change);
        same ??= entry.contentBoxSize[0] === entry.borderBoxSize[0];
      });
      observer.observe(circle);
      await settle(2);
      for (const [name, value] of [
        ["r", "60"],
        ["cx", "10"],
        ["stroke-width", "5"],
        ["transform", "scale(2)"],
        ["display", "none"],
        ["display", "inline"],
      ]) {
        change = `${name}: ${value}`;
        circle.setAttribute(name, value);
        await settle(2);
      }
      observer.disconnect();
      svg.remove();
      return { ...results, heard, same };
    },

    // Where between two pixels a box is decides how many it has.
    pixels: async () => {
      const box = `<div id=t style="width: 10.5px; height: 10.5px"></div>`;
      const at = (style, content = box) => `<div style="padding: 0.5px; width: 20px; ${style}">${content}</div>`;
      const all = await each({
        whole: box,
        half: at(""),
        quarters: `<div style="padding: 0.25px">${at("padding: 0.25px")}</div>`,
        three_quarters: at("padding: 0.75px"),
        relative: `<div id=t style="position: relative; left: 0.5px; width: 10.5px; height: 10.5px"></div>`,
        absolute: `<div id=t style="position: absolute; left: 0.5px; top: 1.5px; width: 10.5px; height: 10.5px"></div>`,
        own_padding: `<div id=t style="padding: 0.5px; width: 10.5px; height: 10.5px"></div>`,
        vertical: at("", `<div id=t style="writing-mode: vertical-lr; width: 10.5px; height: 11.75px"></div>`),
        scroller: at("", `<div style="overflow: hidden; height: 20px">${box}</div>`),
        translated: at("", `<div style="transform: translateX(3px)">${box}</div>`),
        translated_by_half: at("", `<div style="transform: translateX(0.5px)">${box}</div>`),
        scaled: at("", `<div style="transform: scale(2)">${box}</div>`),
        scaled_in_x: at("", `<div style="transform: scaleX(2)">${box}</div>`),
        rotated: at("", `<div style="transform: rotate(90deg)">${box}</div>`),
        itself_rotated: at("", `<div id=t style="transform: rotate(90deg); width: 10.5px; height: 10.5px"></div>`),
        in_rotated: `<div style="transform: rotate(90deg)">${at("")}</div>`,
        will_change_transform: at("", `<div style="will-change: transform">${box}</div>`),
        will_change_translate: at("", `<div style="will-change: translate">${box}</div>`),
        will_change_opacity: at("", `<div style="will-change: opacity">${box}</div>`),
        paint_contained: at("", `<div style="contain: paint">${box}</div>`),
        itself_paint_contained: at("", `<div id=t style="contain: paint; width: 10.5px; height: 10.5px"></div>`),
        layout_and_style_contained: at("", `<div style="contain: layout style">${box}</div>`),
        layout_contained: at("", `<div style="contain: layout">${box}</div>`),
      });
      return Object.fromEntries(Object.entries(all).map(([name, { pixels }]) => [name, pixels[0]]));
    },

    // What a callback gets, and in which frame it hears of a box again.
    entries: async () => {
      const e = add(`<div style="width: 100px; height: 50px"></div>`);
      const results = {};
      let resolve;
      const observer = new ResizeObserver(function (entries, given) {
        const [entry] = entries;
        results.first ??= {
          self: this === observer,
          given: given === observer,
          count: arguments.length,
          is_array: Array.isArray(entries) && !Object.isFrozen(entries),
          target: entry.target === e,
          same_rect: entry.contentRect === entry.contentRect,
          rect: Object.prototype.toString.call(entry.contentRect),
          same_sizes: entry.contentBoxSize === entry.contentBoxSize,
          frozen: Object.isFrozen(entry.contentBoxSize),
          size: Object.prototype.toString.call(entry.contentBoxSize[0]),
        };
        resolve(entry);
      });
      const next = () => new Promise((r) => (resolve = r));
      observer.observe(e);
      const before = await next();
      e.style.width = "200px";
      const after = await next();
      // An entry keeps what it was made with.
      results.kept = [before.contentRect.width, sizes(before.contentBoxSize), after.contentRect.width];
      observer.disconnect();
      e.remove();
      return results;
    },

    errors: () => {
      const observer = new ResizeObserver(() => {});
      const e = document.createElement("div");
      return {
        call: caught(() => ResizeObserver(() => {})),
        nothing: caught(() => new ResizeObserver()),
        no_function: caught(() => new ResizeObserver({})),
        no_target: caught(() => observer.observe()),
        no_element: caught(() => observer.observe(document)),
        no_options: caught(() => observer.observe(e, 1)),
        no_box: caught(() => observer.observe(e, { box: "margin-box" })),
        null_options: caught(() => observer.observe(e, null)),
        undefined_box: caught(() => observer.observe(e, { box: undefined })),
        unobserve_none: caught(() => observer.unobserve(document.body)),
        unobserve_nothing: caught(() => observer.unobserve()),
        disconnect: caught(() => observer.disconnect()),
        no_entry: caught(() => new ResizeObserverEntry()),
        no_size: caught(() => new ResizeObserverSize()),
      };
    },

    // Which changes an observer hears of, by the box that it observes.
    observed_boxes: async () => {
      const results = {};
      for (const box of ["content-box", "border-box", "device-pixel-content-box"]) {
        const e = add(`<div style="width: 100px; height: 50px"></div>`);
        const heard = [];
        let change = "start";
        const observer = new ResizeObserver(() => heard.push(change));
        observer.observe(e, { box });
        await settle(2);
        for (const style of ["padding: 5px", "border: 1px solid", "width: 100.02px", "margin: 3px", "display: none", "display: block"]) {
          change = style;
          e.style.cssText += `; ${style}`;
          await settle(2);
        }
        // The same box is nothing new, and another one is.
        change = "again";
        observer.observe(e, { box });
        await settle(2);
        change = "another";
        observer.observe(e, { box: box === "content-box" ? "border-box" : "content-box" });
        await settle(2);
        observer.disconnect();
        e.remove();
        results[box] = heard;
      }
      return results;
    },

    // Leaving the document, coming back, and moving to a frame's.
    places: async () => {
      const e = add(`<div style="width: 100px; height: 50px"></div>`);
      const iframe = add(`<iframe srcdoc="<!doctype html><body style='margin: 0'>"></iframe>`);
      await new Promise((resolve) => (iframe.onload = resolve));
      const widths = [];
      const observer = new ResizeObserver(([entry]) => widths.push(entry.contentRect.width));
      observer.observe(e);
      const step = async (name, act) => {
        widths.push(name);
        act();
        await settle(2);
      };
      await step("start", () => {});
      await step("removed", () => e.remove());
      await step("detached change", () => (e.style.width = "120px"));
      await step("back", () => document.body.append(e));
      await step("moved", () => iframe.contentDocument.body.append(e));
      await step("changed there", () => (e.style.width = "50%"));
      await step("removed there", () => e.remove());
      await step("in a document without a window", () => new Document().adoptNode(e));
      await step("frame removed", () => {
        iframe.contentDocument.body.append(e);
        iframe.remove();
      });
      observer.disconnect();
      return widths;
    },

    // The rounds of a frame. The log has a "frame" where its callbacks run, before the observers'.
    deeper: () =>
      logged(async (log) => {
        const outer = add(`<div style="width: 100px; height: 50px"><div style="width: 10px; height: 10px"></div></div>`);
        const inner = outer.firstChild;
        const observer = observing((entries) => {
          log(entries.map(({ target }) => (target === outer ? "outer" : "inner")).join());
          if (entries[0].target === outer) inner.style.width = `${outer.offsetWidth / 2}px`;
        });
        observer.observe(inner);
        observer.observe(outer);
        await settle(2);
        log("change");
        outer.style.width = "200px";
        return () => outer.remove();
      }, 3),
    shallower: () =>
      logged(async (log) => {
        const outer = add(`<div style="width: 100px; height: 50px"><div style="width: 10px; height: 10px"></div></div>`);
        const inner = outer.firstChild;
        const observer = observing((entries) => {
          log(entries.map(({ target }) => (target === outer ? "outer" : "inner")).join());
          if (entries[0].target === inner) outer.style.width = `${inner.offsetWidth * 2}px`;
        });
        observer.observe(outer);
        observer.observe(inner);
        await settle(2);
        log("change");
        inner.style.width = "80px";
        return () => outer.remove();
      }, 3),
    itself: () =>
      logged((log) => {
        const e = add(`<div style="width: 100px; height: 50px"></div>`);
        const observer = observing(([entry]) => {
          log(`width ${entry.contentRect.width}`);
          if (entry.contentRect.width < 130) e.style.width = `${entry.contentRect.width + 10}px`;
        });
        observer.observe(e);
        return () => e.remove();
      }),
    // Observers of several depths, in the order they were made, and one that a callback makes.
    several: () =>
      logged((log) => {
        const a = add(`<div><div><div style="width: 10px; height: 10px"></div></div></div>`);
        const b = a.firstChild;
        const c = b.firstChild;
        const observe = (name, target, act = () => {}) => {
          const observer = observing(() => {
            log(name);
            queueMicrotask(() => log(`${name}'s microtask`));
            act();
          });
          observer.observe(target);
          return observer;
        };
        let once = () => {
          once = () => {};
          observe("made for the deepest", c);
          observe("made for the shallowest", a);
        };
        const deepest = observe("deepest", c);
        observe("shallowest", a, () => once());
        observe("middle", b, () => deepest.disconnect());
        return () => a.remove();
      }, 3),
    // What the error of the loop says, and that it comes once a frame.
    loop_error: async () => {
      const box = `<div style="width: 100px; height: 50px"></div>`;
      const targets = [add(box), add(box)];
      const errors = [];
      const heard = [];
      const listener = (event) => {
        const { message, filename, lineno, colno, error, bubbles, cancelable, isTrusted, target } = event;
        errors.push([message, filename === location.href, lineno, colno, String(error)]);
        errors.push([bubbles, cancelable, isTrusted]);
        errors.push([Object.prototype.toString.call(event), target === window]);
        event.preventDefault();
      };
      addEventListener("error", listener);
      onerror = (...given) => {
        heard.push(given.length, given[0], String(given[4]));
        return true;
      };
      let left = 1;
      for (const target of targets) {
        const change = () => {
          if (left > 0) target.style.width = `${target.offsetWidth + 1}px`;
        };
        observing(change).observe(target);
      }
      await frame();
      // The callbacks of the next frame run before its observers.
      await frame();
      left = 0;
      await settle(2);
      removeEventListener("error", listener);
      onerror = null;
      for (const observer of observers.splice(0)) observer.disconnect();
      for (const target of targets) target.remove();
      return { errors, heard };
    },
    // An error that a callback throws keeps no other from its call.
    throwing: () =>
      logged((log) => {
        const e = add(`<div style="width: 100px; height: 50px"></div>`);
        for (const name of ["first", "second"]) {
          const fail = () => {
            log(name);
            throw new Error(name);
          };
          observing(fail).observe(e);
        }
        return () => e.remove();
      }, 2),
    // A callback that stops what another is about to hear.
    stopped: () =>
      logged((log) => {
        const e = add(`<div><div style="width: 100px; height: 50px"></div><div style="width: 9px; height: 9px"></div></div>`);
        const [a, b] = e.children;
        const make = (name, act) => {
          const observer = observing((entries) => {
            log(`${name}: ${entries.map(({ target }) => (target === a ? "a" : "b")).join()}`);
            act?.();
          });
          observer.observe(a);
          observer.observe(b);
          return observer;
        };
        make("first", () => {
          second.unobserve(a);
          third.disconnect();
        });
        const second = make("second");
        const third = make("third");
        return () => e.remove();
      }, 2),
    // Whose window's frames the observers are of, and an observer whose frame goes.
    windows: () =>
      logged(async (log) => {
        const iframe = add(`<iframe srcdoc="<!doctype html><div style='width: 10px; height: 10px'></div>"></iframe>`);
        await new Promise((resolve) => (iframe.onload = resolve));
        const { contentWindow, contentDocument } = iframe;
        const inner = contentDocument.querySelector("div");
        const outer = add(`<div style="width: 100px; height: 50px"></div>`);
        const observe = (name, Observer, targets) => {
          const observer = observing((entries) => {
            log(`${name}: ${entries.map(({ target }) => (target === outer ? "outer" : "inner")).join()}`);
          }, Observer);
          for (const target of targets) observer.observe(target);
        };
        observe("the frame's", contentWindow.ResizeObserver, [inner, outer]);
        observe("ours", ResizeObserver, [inner, outer]);
        await settle(2);
        log("change");
        inner.style.width = "20px";
        await settle(2);
        // The frame's element has no size any more, but none is told of it. So it stays out of step for ours, and each
        // frame reports the loop's error and asks for the next one.
        log("removed");
        iframe.remove();
        outer.style.width = "120px";
        return () => outer.remove();
      }, 2),
    // A callback that resizes what a frame's own observer watches, which hears of it after the next layout.
    frames_in_turn: () =>
      logged(async (log) => {
        const iframe = add(`<iframe srcdoc="<!doctype html><div style='width: 10px; height: 10px'></div>"></iframe>`);
        await new Promise((resolve) => (iframe.onload = resolve));
        const { contentWindow, contentDocument } = iframe;
        contentWindow.onerror = (message) => {
          log(`the frame's error: ${message}`);
          return true;
        };
        const inner = contentDocument.querySelector("div");
        const outer = add(`<div style="width: 100px; height: 50px"></div>`);
        observing(([entry]) => {
          log(`outer ${entry.contentRect.width}`);
          inner.style.width = `${entry.contentRect.width / 5}px`;
        }).observe(outer);
        observing(([entry]) => log(`inner ${entry.contentRect.width}`), contentWindow.ResizeObserver).observe(inner);
        await settle(2);
        log("change");
        outer.style.width = "200px";
        return () => {
          iframe.remove();
          outer.remove();
        };
      }, 3),
    // Our callback opens the details that a frame's target is in, which has no size until the next layout.
    details_opened: () =>
      logged(async (log) => {
        const box = "<div style='width: 10px; height: 10px'></div>";
        const iframe = add(`<iframe srcdoc="<!doctype html><details><summary></summary>${box}</details>"></iframe>`);
        await new Promise((resolve) => (iframe.onload = resolve));
        const { contentWindow, contentDocument } = iframe;
        contentWindow.onerror = (message) => {
          log(`the frame's error: ${message}`);
          return true;
        };
        const outer = add(`<div style="width: 100px; height: 50px"></div>`);
        observing(([entry]) => {
          log(`ours ${entry.contentRect.width}`);
          // The read brings only the styles up to date, before the details is open.
          const details = contentDocument.querySelector("details");
          details.style.color = "red";
          log(contentWindow.getComputedStyle(details).color);
          details.open = true;
        }).observe(outer);
        observing(([entry]) => log(`the frame's ${entry.contentRect.width}`), contentWindow.ResizeObserver).observe(
          contentDocument.querySelector("div"),
        );
        return () => {
          iframe.remove();
          outer.remove();
        };
      }, 3),
    // What is in a frame whose element hides it, which an <iframe> can with any display.
    hidden_frames: async () => {
      const results = {};
      for (const display of ["inline", "block"]) {
        const iframe = add(
          `<iframe style="display: ${display}" srcdoc="<!doctype html><div style='width: 10px; height: 10px'></div>"></iframe>`,
        );
        await new Promise((resolve) => (iframe.onload = resolve));
        const inner = iframe.contentDocument.querySelector("div");
        const heard = [];
        for (const [name, Observer] of [
          ["ours", ResizeObserver],
          ["the frame's", iframe.contentWindow.ResizeObserver],
        ]) {
          observing(([entry]) => heard.push(`${name}: ${entry.contentRect.width}`), Observer).observe(inner);
        }
        for (const [name, act] of [
          ["start", () => {}],
          ["hidden", () => (iframe.style.contentVisibility = "hidden")],
          ["changed", () => (inner.style.width = "20px")],
          ["shown", () => (iframe.style.contentVisibility = "visible")],
        ]) {
          heard.push(name);
          act();
          await settle(3);
        }
        for (const observer of observers.splice(0)) observer.disconnect();
        iframe.remove();
        results[display] = heard;
      }
      return results;
    },
    // The steps of one frame: what a task changes, by when each thing hears of it.
    // Its iframe is light from the start, or it would have the color scheme that the machine prefers.
    steps: () =>
      logged(async (log) => {
        const iframe = add(`<iframe style="color-scheme: light" srcdoc="<!doctype html>"></iframe>`);
        await new Promise((resolve) => (iframe.onload = resolve));
        const query = iframe.contentWindow.matchMedia("(prefers-color-scheme: dark)");
        query.onchange = () => log(`change ${query.matches}`);
        const scroller = add(`<div style="overflow: hidden; width: 50px; height: 50px"><div style="height: 500px"></div></div>`);
        scroller.onscroll = () => log("scroll");
        const e = add(`<div style="width: 100px; height: 50px"></div>`);
        observing(() => log("resized")).observe(e);
        await settle(3);
        log("changes");
        scroller.scrollTop = 10;
        e.style.width = "120px";
        iframe.style.colorScheme = "dark";
        return () => {
          for (const each of [iframe, scroller, e]) each.remove();
        };
      }, 3),

    // A document with CSS animations and observers. A frame runs the events of its animations, then the callbacks, then
    // style and layout, which begin animations, then the observers, one of which can begin another.
    animations: () =>
      logged(async (log) => {
        const style = add(`<style>
          @keyframes wide { from, to { width: 60px } }
          @keyframes tall { from, to { height: 30px } }
          @keyframes grow { from { width: 200px } to { width: 100200px } }
          .wide { animation: wide 1000s }
          .grow { animation: grow 1000s linear }
          .tall { animation: tall 1000s }
        </style>`);
        const outer = add(`<div style="width: 100px; height: 50px"><div style="width: 10px; height: 10px"></div></div>`);
        const inner = outer.firstChild;
        let once = {};
        let width = 0;
        const heard = (what, type) => {
          log(what);
          const act = once[type];
          delete once[type];
          act?.();
        };
        for (const type of ["animationstart", "animationend", "animationcancel"]) {
          outer.addEventListener(type, ({ animationName }) => heard(`${type} ${animationName}`, type));
        }
        const observer = observing((entries) => {
          for (const { target, contentRect } of entries) {
            if (target.className === "grow") {
              log(contentRect.width > width ? "grows" : "does not grow");
              width = contentRect.width;
            } else {
              heard(`${target === outer ? "outer" : "inner"} ${contentRect.width} by ${contentRect.height}`, "resize");
            }
          }
        });
        observer.observe(outer);
        observer.observe(inner);
        const step = async (name, act) => {
          log(name);
          act();
          for (let i = 0; i < 3; ++i) {
            await frame();
            log("frame");
          }
          await task();
        };
        await step("start", () => {});
        await step("an animation", () => (outer.className = "wide"));
        await step("none", () => (outer.className = ""));
        await step("one that the observer begins", () => {
          once = { resize: () => (inner.className = "tall") };
          outer.style.width = "120px";
        });
        await step("none", () => (inner.className = ""));
        await step("one whose start changes a size", () => {
          once = { animationstart: () => (outer.style.height = "70px") };
          inner.className = "wide";
        });
        await step("its end", () => inner.getAnimations()[0].finish());
        log("one that goes on");
        outer.className = "grow";
        return () => {
          for (const each of [style, outer]) each.remove();
        };
      }, 3),
    media: async () => {
      const iframe = add(`<iframe style="color-scheme: light" srcdoc="<!doctype html>"></iframe>`);
      await new Promise((resolve) => (iframe.onload = resolve));
      const inner = iframe.contentWindow;
      await settle(2);
      const log = [];
      const dark = inner.matchMedia("(prefers-color-scheme: dark)");
      const light = inner.matchMedia("(prefers-color-scheme: light)");
      const both = inner.matchMedia("(prefers-color-scheme: dark), (prefers-color-scheme: light)");
      dark.onchange = (event) => {
        const { type, media, matches, bubbles, cancelable, isTrusted, target, currentTarget } = event;
        log.push([type, media, matches, bubbles, cancelable, isTrusted, target === dark, currentTarget === dark]);
        log.push(event instanceof inner.MediaQueryListEvent);
      };
      dark.addListener(() => log.push("listener"));
      dark.addEventListener("change", () => log.push("event listener"));
      light.addEventListener("change", (event) => log.push(`light ${event.matches}`));
      both.addEventListener("change", () => log.push("both"));
      const step = async (name, act) => {
        log.push(name);
        act();
        await settle(3);
      };
      await step("dark", () => (iframe.style.colorScheme = "dark"));
      // A read between the change and the frame sees the answer first, so that none is new to the frame.
      await step("light, read", () => {
        iframe.style.colorScheme = "light";
        log.push(dark.matches, light.matches);
      });
      await step("dark and back", () => {
        iframe.style.colorScheme = "dark";
        iframe.style.colorScheme = "light";
      });
      dark.onchange = null;
      // The event says what the list has when it is read.
      let kept;
      dark.addEventListener("change", (event) => (kept ??= event));
      await step("dark again", () => (iframe.style.colorScheme = "dark"));
      const then = kept.matches;
      await step("light again", () => (iframe.style.colorScheme = "light"));
      log.push(then, kept.matches);
      iframe.remove();
      return log;
    },
  };

  const results = {};
  for (const [name, run] of Object.entries(cases)) results[name] = await run();
  return JSON.stringify(results);
})()
