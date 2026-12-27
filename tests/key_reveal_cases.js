// How an edit, a move of the caret and the focus scroll the selection into view: key_case_harness.js says what a case
// is. A case waits until nothing has moved for 20 frames. The three in which a text control is in a box that scrolls
// are from Chrome 157 for Testing on a Mac, where every other case of x and Tab was as on Windows.
keyCases.add((() => {
  "use strict";
  const { find } = keyCases;
  const read = () => [scrollX, scrollY, ...(find("s") ? [find("s").scrollLeft, find("s").scrollTop] : [])].join();
  const still = async () => {
    for (let same = 0, last = read(); same < 20; last = read()) {
      await new Promise((resolve) => requestAnimationFrame(resolve));
      same = read() === last ? same + 1 : 0;
    }
  };
  const EVENTS = ["keydown", "keypress", "keyup", "focus", "blur", "beforeinput", "input", "selectstart", "select"];
  const one = (html, keys, more = {}) => ({ html, skip: EVENTS, still, report: read, keys, ...more });
  // A case that has something to do at an event does not skip it.
  const but = (type) => EVENTS.filter((event) => event !== type);
  const font = "font: 20px/20px Arial";
  const long = `<div style="height: 5000px"></div>`;
  const lines = (mark) => "0123456789".split("").map((line, i) => line + (i === mark ? "|" : "")).join("<br>");
  const small = `width: 200px; height: 100px; overflow: auto; ${font}`;
  const host = (inside, more = "") => `<div id="s" contenteditable style="${small}; ${more}">${inside}</div>${long}`;
  const wide = (more = "") => host("a long line of a text that is wider than its box|", `white-space: nowrap; ${more}`);
  const back = () => { find("s").scrollTop = find("s").scrollLeft = 0; };
  const top = { last: back };
  const area = (value) => `<textarea id="s" style="width: 200px; height: 100px; ${font}">${value}</textarea>${long}`;
  const toEnd = { focus: "s", last: () => { find("s").setSelectionRange(1000, 1000); back(); } };
  // The style of a text control in a box that scrolls. By its own width, which hangs on the font, the box may have a
  // scrollbar below.
  const control = (height) => `width: 150px; height: ${height}px; ${font}`;
  // A box that scrolls around `inside`, which is below what it shows.
  const below = (inside, more = "") => `<button id="b">b</button>` +
    `<div id="s" style="${small}; ${more}">` +
    `<div style="height: 300px"></div>${inside}<div style="height: 300px"></div></div>${long}`;
  const far = (inside) =>
    `<div style="height: 3000px"></div><div id="e" contenteditable style="${font}">${inside}</div>${long}`;
  // From the bottom of the host's box to that of what the viewport shows, as the window's height is no case's matter.
  const under = () => document.scrollingElement.clientHeight - Math.round(find("e").getBoundingClientRect().bottom);
  const middle = () => {
    const { top: above, bottom } = find("e").getBoundingClientRect();
    return Math.abs(Math.round(above + bottom - document.scrollingElement.clientHeight)) <= 4 ? "in the middle" : "not";
  };
  return {
    "a character below what shows": one(host(lines(9)), ["x"], top),
    "a character that shows": one(host(lines(2)), ["x"], top),
    "a character of which a part shows": one(host(lines(4), "height: 90px"), ["x"], top),
    "Enter below what shows": one(host(lines(9)), ["Enter"], top),
    "Shift and Enter below what shows": one(host(lines(9)), ["Shift+Enter"], top),
    "Backspace below what shows": one(host(lines(7)), ["Backspace"], top),
    "Backspace of which a part shows": one(host(lines(4), "height: 90px"), ["Backspace"], top),
    "Delete below what shows": one(host(lines(6)), ["Delete"], top),
    "Control and Backspace below what shows": one(host(lines(7)), ["Control+Backspace"], top),
    "Control and Backspace of a selection": one(host("0<br>1<br>2<br>3<br>4<br>5<br>6^<br>7|<br>8<br>9"),
      ["Control+Backspace"], top),
    "Backspace of a selection": one(host("0<br>1<br>2<br>3<br>4<br>5<br>6^<br>7|<br>8<br>9"), ["Backspace"], top),
    "an undo below what shows": one(host(lines(9)), ["x", "Control+z"],
      { ...top, skip: but("keydown"), on: { keydown: (event) => { if (event.key === "z") back(); } } }),
    "a canceled character": one(host(lines(9)), ["x"],
      { ...top, skip: but("beforeinput"), cancel: ["beforeinput"] }),
    "a script's command": one(host(lines(9)), ["x"], {
      ...top, skip: but("keydown"), cancel: ["keydown"],
      on: { keydown: () => document.execCommand("insertText", false, "y") },
    }),
    "an arrow from below what shows": one(host(lines(9)), ["ArrowUp"], top),
    "an arrow from above what shows": one(host(lines(1)), ["ArrowDown"],
      { last: () => { find("s").scrollTop = 100; } }),
    "a selection that goes on below": one(host(lines(3)),
      ["Shift+ArrowDown", "Shift+ArrowDown", "Shift+ArrowDown"], top),
    "select all": one(host(lines(9)), ["Control+a"], top),
    "Control and End": one(host(lines(0)), ["Control+End"], top),
    "Control and Home": one(host(lines(9)), ["Control+Home"],
      { last: () => { find("s").scrollTop = 100; } }),
    "PageDown in a host that scrolls": one(host(lines(0)), ["PageDown"], top),
    "End of a wide line": one(wide(), ["Home", "End"], top),
    "Home of a wide line": one(wide(), ["Home"], { last: () => { find("s").scrollLeft = 1000; } }),
    "a character at the end of a wide line": one(wide(), ["x"], top),
    "Backspace at the end of a wide line": one(wide(), ["Backspace"], top),
    "an arrow into a padding": one(host(lines(3), "padding: 10px"), ["ArrowDown", "ArrowDown"], top),
    "an arrow with scroll-padding": one(host(lines(2), "scroll-padding: 15px"), ["ArrowDown", "ArrowDown"], top),
    "a character with scroll-behavior": one(host(lines(9), "scroll-behavior: smooth"), ["x"], top),
    "a character in a hidden box": one(host(lines(9), "overflow: hidden"), ["x"], top),
    "a character in a box in a box": one(below(`<div id="e" contenteditable>ab|</div>`), ["x"], top),
    "Backspace in a box in a box": one(below(`<div id="e" contenteditable>ab|</div>`), ["Backspace"], top),
    "Tab to an editing host": one(below(`<div id="e" contenteditable>ab</div>`), ["Tab"], { focus: "b" }),
    "Tab to a tall editing host": one(below(`<div id="e" contenteditable style="height: 250px">ab</div>`), ["Tab"],
      { focus: "b" }),
    "Tab to a textarea": one(below(`<textarea id="e" style="${control(150)}">ab</textarea>`), ["Tab"],
      { focus: "b" }),
    "Tab to a text field": one(below(`<input id="e" value="ab" style="${control(30)}">`), ["Tab"],
      { focus: "b" }),
    "a character in a text field": one(below(`<input id="e" value="ab" style="${control(30)}">`), ["x"],
      { focus: "e", last: back }),
    "a character in a textarea": one(area("0\n1\n2\n3\n4\n5\n6\n7\n8\n9"), ["x"], toEnd),
    "Enter in a textarea": one(area("0\n1\n2\n3\n4\n5\n6\n7\n8\n9"), ["Enter"], toEnd),
    "Backspace in a textarea": one(area("0\n1\n2\n3\n4\n5\n6\n7\n8\n99"), ["Backspace"], toEnd),
    "an arrow in a textarea": one(area("0\n1\n2\n3\n4\n5\n6\n7\n8\n9"), ["ArrowUp"], toEnd),
    "a page with scroll-padding": one(below("", "scroll-padding: 20px 0 10px"), ["PageDown", "Space", "PageUp"],
      { last: () => { find("s").tabIndex = 0; find("s").focus({ preventScroll: true }); } }),
    "a page of what is less than its scroll-padding": one(below("", "scroll-padding: 60px 0"), ["PageDown"],
      { last: () => { find("s").tabIndex = 0; find("s").focus({ preventScroll: true }); } }),
    "a character below the viewport": one(far("ab|"), ["x"], { report: under }),
    "Backspace below the viewport": one(far("ab|"), ["Backspace"], { report: middle }),
    "an arrow below the viewport": one(far("ab|"), ["ArrowLeft"], { report: under }),
  };
})());
