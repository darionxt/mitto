// What keys scroll: key_case_harness.js says what a case is. A case waits until nothing has moved for 20 frames.
keyCases.add((() => {
  "use strict";
  const { find, note, nameOf } = keyCases;
  const still = async () => {
    const read = () => [scrollX, scrollY, find("s")?.scrollLeft, find("s")?.scrollTop].join();
    for (let same = 0, last = read(); same < 20; last = read()) {
      await new Promise((resolve) => requestAnimationFrame(resolve));
      same = read() === last ? same + 1 : 0;
    }
  };
  // How far down a page and the end of the document are hangs on the window, so they go by their names.
  const place = () => {
    const { clientHeight, scrollHeight } = document.scrollingElement;
    const names = { [Math.trunc(clientHeight * 0.875)]: "a page", [scrollHeight - clientHeight]: "the end" };
    return [scrollX, names[scrollY] ?? scrollY, ...(find("s") ? [find("s").scrollLeft, find("s").scrollTop] : [])].join();
  };
  const long = `<div style="width: 3000px; height: 5000px"></div>`;
  const box = (inside = `<div style="width: 500px; height: 2000px">b</div>`, more = `tabindex="0"`) =>
    `<div id="s" ${more} style="width: 200px; height: 200px; overflow: auto">${inside}</div>${long}`;
  // Its content, below the legend, is 200px high, and has no scrollbar on any system. It is never narrower than its
  // content, so an arrow to the right goes to the document.
  const fieldset = (height, legend = "") =>
    `<fieldset id="s" tabindex="0" style="width: 200px; height: 220px; margin: 0; border: 0; padding: 0;` +
    ` overflow: auto; scrollbar-width: none"><legend style="width: 60px; height: 20px; padding: 0">${legend}</legend>` +
    `<div style="width: 500px; height: ${height}px"></div></fieldset>${long}`;
  const one = (html, keys, more = {}) => ({
    html, skip: ["keydown", "keypress", "keyup", "focus", "blur"], still, report: place, keys, ...more,
  });
  // Where a text control is, by the names of its ends, since how wide its text is hangs on the font.
  const within = () => {
    const { scrollLeft, scrollWidth, clientWidth, scrollTop, scrollHeight, clientHeight } = find("s");
    const name = (now, most) => (most <= 0 ? "-" : now <= 0 ? "start" : now >= most - 1 ? "end" : "between");
    return `${name(Math.abs(scrollLeft), scrollWidth - clientWidth)},${name(scrollTop, scrollHeight - clientHeight)}`;
  };
  const control = (html, keys, more = {}) => ({
    html: `${html}<button id="b">b</button>`, focus: "s", still, describe: within, report: within, keys,
    skip: ["keydown", "keypress", "keyup", "beforeinput", "input", "selectstart", "select", "change"],
    last: () => find("s").setSelectionRange(1000, 1000), ...more,
  });
  const text = "a long text that is wider than the field";
  const field = (attributes, keys, more) =>
    control(`<input id="s" style="width: 95px; font: 20px/20px Arial" ${attributes}>`, keys, more);
  const area = (keys) =>
    control(`<textarea id="s" style="width: 95px; height: 60px; font: 20px/20px Arial">` +
      `${"0123456789".split("").join("\n")}</textarea>`, keys);
  // A listener of the field's own at the first event of a type, which the result does not name.
  const at = (type, act) => ({
    last: () => {
      const field = find("s");
      field.setSelectionRange(1000, 1000);
      field.addEventListener(type, () => act(field), { once: true });
    },
  });
  // A key that is held, and what gets a `scrollend`. The key x then has a script scroll, whose own comes at once.
  const held = (html, keys, more = {}) => one(html, [...keys, "down:x"], {
    skip: ["keypress", "focus", "blur"],
    setup: () => {
      window.keyScroll?.abort();
      window.keyScroll = new AbortController();
      document.addEventListener("scrollend", (event) => note(`scrollend:${nameOf(event.target)}`),
        { capture: true, signal: window.keyScroll.signal });
    },
    on: {
      keydown: (event) => {
        if (event.key === "x") (find("s") ?? window).scrollTo({ top: 100, behavior: "instant" });
      },
    },
    ...more,
  });
  return {
    // A page is 87.5% of what is seen, a line 40 pixels.
    "the arrows scroll a document": one(long, ["ArrowDown", "ArrowDown", "ArrowRight", "ArrowUp"]),
    "Space scrolls a document by a page": one(long, ["Space"]),
    "Shift and Space scroll a document back": one(long, ["Space", "Space", "Shift+Space"]),
    "the page keys scroll a document": one(long, ["PageDown", "PageDown", "PageUp"]),
    "End scrolls a document": one(long, ["End"]),
    "Control and End scroll a document": one(long, ["Control+End"]),
    "Control and an arrow scroll nothing": one(long, ["Control+ArrowDown", "Shift+ArrowDown", "Alt+ArrowDown"]),
    "the keys scroll the element with the focus": one(box(), ["ArrowDown", "PageDown", "ArrowRight"],
      { focus: "s" }),
    "the keys of an element at its end scroll the document": one(box(`<div style="height: 300px"></div>`),
      ["End", "ArrowDown"], { focus: "s" }),
    // Chrome for Testing 157 on a Mac played the cases of fieldsets, text fields and textareas.
    "the keys scroll the content of a fieldset": one(fieldset(2000), ["ArrowDown", "PageDown", "ArrowRight"],
      { focus: "s" }),
    "an arrow in the legend scrolls the content of its fieldset": one(
      fieldset(2000, `<a id="a" href="#x" style="display: block; width: 50px; height: 10px"></a>`), ["ArrowDown"],
      { focus: "a" }),
    "the keys of a fieldset at its end scroll the document": one(fieldset(300), ["End", "ArrowDown"],
      { focus: "s" }),
    "Space on a button scrolls nothing": one(`<button id="a">a</button>${long}`, ["Space"],
      { focus: "a", skip: ["keydown", "keypress", "keyup", "focus", "blur", "click"] }),
    "Space on a link scrolls": one(`<a id="a" href="#x">a</a>${long}`, ["Space"], { focus: "a" }),
    "an arrow at the end of an editing host scrolls nothing": one(`<div id="e" contenteditable>a|</div>${long}`,
      ["ArrowDown"]),
    "PageDown in an editing host": one(`<div id="e" contenteditable>a|</div>${long}`, ["PageDown"]),
    "the caret's keys scroll it into view": one(
      `<div id="s" contenteditable style="width: 200px; height: 100px; overflow: auto; font: 20px/20px Arial">` +
      `|${"0123456789".split("").join("<br>")}</div>${long}`,
      ["ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown"]),
    "the arrows of a list box scroll it": one(
      `<select id="s" size="4" style="font: 16px Arial">${"abcdefgh".split("").map((o) => `<option>${o}`).join("")}</select>`,
      ["ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown", "ArrowDown"],
      { focus: "s", skip: ["keydown", "keypress", "keyup", "focus", "blur", "input", "change"] }),
    "typing past the width of a field scrolls it": field("", [..."wwwwwwwwww"]),
    "a field goes back to its start as it loses the focus": field(`value="${text}"`, ["x", "Tab", "Shift+Tab"]),
    "a field goes back behind the listeners of its blur": field(`value="${text}"`, ["x", "Tab"],
      at("blur", (field) => { field.scrollLeft = 30; })),
    "a field goes back at a script's blur()": field(`value="${text}"`, ["x"],
      at("keyup", (field) => field.blur())),
    "a field stays at a script's blur event": field(`value="${text}"`, ["x"],
      at("keyup", (field) => field.dispatchEvent(new Event("blur")))),
    "a field stays at a script's focusout event": field(`value="${text}"`, ["x"],
      at("keyup", (field) => field.dispatchEvent(new Event("focusout", { bubbles: true })))),
    "a field that a script scrolls goes back": field(`value="${text}"`, ["Tab"],
      { last: () => { find("s").setSelectionRange(0, 0); find("s").scrollLeft = 1000; } }),
    "a field without the focus stays where a script scrolls it": field(`value="${text}"`, ["Shift"],
      { focus: "b", last: () => { find("s").scrollLeft = 1000; } }),
    "a field that gets disabled stays": field(`value="${text}"`, ["x", "Tab"],
      at("keyup", (field) => { field.disabled = true; })),
    "a read-only field goes back": field(`readonly value="${text}"`, ["Tab"],
      { last: () => { find("s").scrollLeft = 1000; } }),
    "a password field goes back": field(`type="password" value="${text}"`, ["x", "Tab"]),
    "a search field goes back": field(`type="search" value="${text}"`, ["x", "Tab"], { skip: ["keydown", "keypress",
      "keyup", "beforeinput", "input", "selectstart", "select", "change", "search"] }),
    "a field from right to left goes back": field(`dir="rtl" value="${text}"`, ["x", "ArrowLeft", "End", "Tab"]),
    "a textarea stays": area(["x", "Tab"]),
    "an arrow scrolls a textarea": area(["ArrowUp", "ArrowUp", "ArrowUp", "ArrowUp"]),
    "the events of a scroll": one(long, ["PageDown"], {
      setup: () => {
        const seen = new Set();
        window.keyScroll?.abort();
        window.keyScroll = new AbortController();
        for (const type of ["scroll", "scrollend"]) {
          document.addEventListener(type, () => {
            if (!seen.has(type)) note(type);
            seen.add(type);
          }, { signal: window.keyScroll.signal });
        }
      },
      last: () => {},
    }),
    // Chrome for Testing 157 on a Mac played these. A key that comes again takes the `scrollend` of the scroll before it
    // away, even if it finds nothing to scroll.
    "a held key has a scrollend as it comes up": held(long, ["down:End", "up:End"]),
    "a held key comes again and scrolls nothing": held(long, ["down:End", "down:End", "up:End"]),
    "a held key comes again and scrolls nothing in an element": held(
      `<div id="s" tabindex="0" style="width: 200px; height: 200px; overflow: auto">` +
      `<div style="height: 2000px"></div></div>`, ["down:End", "down:End", "up:End"], { focus: "s" }),
    "a held key comes again and scrolls the document": held(box(), ["down:End", "down:End", "up:End"],
      { focus: "s" }),
  };
})());
