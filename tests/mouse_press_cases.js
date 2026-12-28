// What a press of the mouse leaves behind: where the keys scroll from, whether its focus shows a ring, whether the
// activation of the page is used up, and what gets the mouse until the button is up. Whoever plays the input, a Page's
// or the recorder of Chrome's, asks start() for a case's steps, plays each, waits for settled() after it and reads
// result().
//
// The steps: "down a" and "click a" press the left button in the middle of the element #a, "up a" lets it go there,
// "key x" presses a key, and "do" has the case act by itself, which act() does.
globalThis.pressCases = (() => {
  "use strict";
  const find = (id) => document.getElementById(id);
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));

  // Two boxes that scroll, one in the other, before a button in a third one, in a document that scrolls too. The result
  // names those that have moved.
  const BOX = "overflow: auto; width: 200px; height: 120px";
  const LONG = `<div style="height: 900px"></div>`;
  const boxes = (steps, more = {}) => ({
    html: `<div id="outer" style="${BOX}; width: 300px; height: 200px"><div id="inner" style="${BOX}">` +
      `<p id="p"><span id="a">text</span></p>${LONG}</div>${LONG}</div>` +
      `<div id="other" style="${BOX}"><button id="b">b</button>${LONG}</div><div style="height: 4000px"></div>`,
    steps,
    report: () => ["outer", "inner", "other"].filter((id) => find(id)?.scrollTop > 0)
      .concat(scrollY > 0 ? ["document"] : []).join(),
    ...more,
  });
  // What a script does between the click and the key.
  const between = (act) => boxes(["click a", "do", "key ArrowDown"], { act });
  const canceled = (type) => boxes(["click a", "key ArrowDown"], {
    setup: () => find("a").addEventListener(type, (event) => event.preventDefault()),
  });

  // What :focus and :focus-visible say of #a, as its focus event comes and later: what matches() finds, and the rules
  // that its style has.
  const ring = (html, more = {}) => {
    let seen = [];
    const look = () => {
      const has = (name) => getComputedStyle(find("a")).getPropertyValue(name);
      seen.push(`${find("a").matches(":focus-visible")}/${has("--focus")}/${has("--visible")}/${has("--hidden")}`);
    };
    return {
      html: `<style>#a { --focus: no; --visible: no; --hidden: no } #a:focus { --focus: yes }` +
        ` #a:focus-visible { --visible: yes } #a:focus:not(:focus-visible) { --hidden: yes }</style>${html}`,
      steps: ["click a"],
      setup: () => {
        seen = [];
        find("a").addEventListener("focus", look);
      },
      report: () => {
        look();
        return seen.join(" then ");
      },
      ...more,
    };
  };
  const atPress = (html, act) => {
    const one = ring(html);
    const { setup } = one;
    one.setup = () => {
      setup();
      find("a").addEventListener("mousedown", act);
    };
    return one;
  };

  // Whether the page still has the activation that the click gave it.
  const activation = (html, more = {}) => ({
    html, steps: ["click a"], report: () => (navigator.userActivation.isActive ? "active" : "used up"), ...more,
  });
  const input = (type, more) => activation(`<input id="a" type="${type}">`, more);
  // A click of the page's own, from the listener of a button's.
  const byScript = (type) => activation(`<button id="a">text</button><input id="i" type="${type}">`, {
    setup: () => find("a").addEventListener("click", () => find("i").click()),
  });

  // What gets the events of a press on #a that ends over #b, but for those of a move with no button down or to where
  // the last event went: the mouse of a Page moves a little of its own. No drag begins.
  let log = [];
  let last = "";
  const listen = (root) => {
    const PRESS = ["pointerdown", "mousedown", "pointerup", "mouseup", "click", "dragstart"];
    for (const type of ["pointermove", "mousemove", ...PRESS]) {
      root.addEventListener(type, ({ target, buttons }) => {
        const at = target.id || target.localName;
        if (!type.endsWith("move") || (buttons && at !== last)) log.push(`${type}>${at}`);
        if (type !== "pointermove") last = at;
      }, true);
    }
    root.addEventListener("dragstart", (event) => event.preventDefault());
  };
  const held = (html, more = {}) => ({
    html: `<style>#a { width: 100px; height: 100px }</style><div id="all">${html}<p id="b">text</p></div>`,
    steps: ["down a", "up b"],
    setup: async () => {
      log = [];
      listen(find("all"));
      if (more.loads) await new Promise((resolve) => find("a").addEventListener("load", resolve, { once: true }));
      await more.ready?.();
    },
    report: () => log.join(", "),
    ...more,
  });
  const OBJECT = `<object id="a"></object>`;
  const DOCUMENT = `type="text/html" data="/document"`;
  const GIF = "data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7";
  const inFrame = (html) => held(
    `<iframe id="a" srcdoc="<style>* { margin: 0; width: 100% }</style>${html}"></iframe>`,
    { loads: true, ready: () => listen(find("a").contentDocument) },
  );

  const CASES = {
    "a key after a click in a box": boxes(["click a", "key ArrowDown"]),
    "a space after a click in a box": boxes(["click a", "key Space"]),
    "the end after a click in a box": boxes(["click a", "key End"]),
    "a key under the button": boxes(["down a", "key ArrowDown", "up a"]),
    "a key after a click on the box in it": boxes(["click a", "click other", "key ArrowDown"]),
    "a key without a click": boxes(["key ArrowDown"]),
    "a key after a canceled mousedown": canceled("mousedown"),
    "a key after a canceled pointerdown": canceled("pointerdown"),
    "a key once what was clicked is gone": between(() => find("a").remove()),
    "a key once what is around it is gone": between(() => find("p").remove()),
    "a key once all in the box is gone": between(() => { find("inner").innerHTML = LONG; }),
    "a key once the box is gone": between(() => find("inner").remove()),
    "a key once what was clicked is elsewhere": between(() => find("other").append(find("a"))),
    "a key once what was clicked has no box": between(() => { find("a").style.display = "none"; }),
    "a key once something else has the focus": between(() => find("b").focus({ preventScroll: true })),
    "a key once that has lost the focus": between(() => {
      find("b").focus({ preventScroll: true });
      find("b").blur();
    }),

    "the ring of an editing host": ring(`<div id="a" contenteditable>text</div>`),
    "the ring of an editing host of plain text": ring(`<div id="a" contenteditable="plaintext-only">text</div>`),
    "the ring of an editing host in a line": ring(`<p>a <span id="a" contenteditable>text</span></p>`),
    "the ring of an element that its style makes editable":
      ring(`<div id="a" tabindex="0" style="-webkit-user-modify: read-write">text</div>`),
    "the ring of an element in an editing host": ring(`<div contenteditable><p id="a" tabindex="0">text</p></div>`),
    "the ring of an element that is not editable in one":
      ring(`<div contenteditable><p id="a" tabindex="0" contenteditable="false">text</p></div>`),
    "the ring of an element that takes the focus": ring(`<div id="a" tabindex="0">text</div>`),
    "the ring of a button": ring(`<button id="a">text</button>`),
    "the ring of a text field": ring(`<input id="a" value="text">`),
    "the ring of an element that the press makes editable":
      atPress(`<div id="a" tabindex="0">text</div>`, () => find("a").setAttribute("contenteditable", "")),
    "the ring of an editing host that the press ends":
      atPress(`<div id="a" tabindex="0" contenteditable>text</div>`,
        () => find("a").removeAttribute("contenteditable")),

    "the activation after a click on text": activation(`<p id="a">text</p>`),
    "the activation after a click on a button": activation(`<button id="a">text</button>`),
    "the activation after a click on a checkbox": input("checkbox"),
    "the activation after a click on a date field": input("date"),
    "the activation after a click on a color input": input("color"),
    "the activation after a click on a file input": input("file"),
    "the activation after a click on a color input that is disabled":
      activation(`<input id="a" type="color" disabled>`),
    "the activation after a click on a file input that is disabled": activation(`<input id="a" type="file" disabled>`),
    "the activation after a canceled click on a color input":
      input("color", { setup: () => find("a").addEventListener("click", (event) => event.preventDefault()) }),
    "the activation after a canceled click on a file input":
      input("file", { setup: () => find("a").addEventListener("click", (event) => event.preventDefault()) }),
    "the activation after a click on the label of a color input":
      activation(`<label id="a" for="i">text</label><input type="color" id="i">`),
    "the activation after a click on the label of a file input":
      activation(`<label id="a" for="i">text</label><input type="file" id="i">`),
    "the activation after a script's click on a color input": byScript("color"),
    "the activation after a script's click on a file input": byScript("file"),
    "the activation after a script's click on a date field": byScript("date"),

    "a press on an object": held(OBJECT),
    "a press on an object that ends there": held(OBJECT, { steps: ["click a"] }),
    "a press on an object and a click elsewhere": held(OBJECT, { steps: ["down a", "up b", "click b"] }),
    "a press on an object whose pointerdown is canceled": held(OBJECT, {
      ready: () => find("a").addEventListener("pointerdown", (event) => event.preventDefault()),
    }),
    "a press on an object that goes": held(OBJECT, {
      steps: ["down a", "do", "up b"],
      act: () => {
        const object = find("a");
        object.remove();
        listen(object);
      },
    }),
    "a press on an object that loses its box": held(OBJECT, {
      steps: ["down a", "do", "up b"], act: () => { find("a").style.display = "none"; },
    }),
    "a press on an object with a text in it": held(`<object id="a">text</object>`),
    "a press on an object of an unknown type": held(`<object id="a" type="application/x-none"></object>`),
    "a press on an embed of an unknown type": held(`<embed id="a" type="application/x-none">`),
    "a press on an object that shows an image":
      held(`<object id="a" type="image/gif" data="${GIF}"></object>`, { loads: true }),
    "a press on an object that shows a document": held(`<object id="a" ${DOCUMENT}></object>`, { loads: true }),
    "a press beside the document in an object":
      held(`<object id="a" ${DOCUMENT} style="width: 10px; padding-left: 200px"></object>`, { loads: true }),
    "a press on an object in a frame": inFrame("<object></object>"),
    "a press on a text in a frame": inFrame("<p>text</p>"),
    "a press on a box": held(`<div id="a"></div>`),
  };
  let current = null;

  return {
    names: () => JSON.stringify(Object.keys(CASES)),
    start: async (name) => {
      current = CASES[name];
      document.activeElement?.blur();
      getSelection().removeAllRanges();
      document.body.innerHTML = current.html;
      scrollTo(0, 0);
      await current.setup?.();
      await frame();
      return JSON.stringify(current.steps);
    },
    // Where the middle of the element is.
    place: (id) => {
      const { left, top, width, height } = find(id).getBoundingClientRect();
      return JSON.stringify([left + width / 2, top + height / 2]);
    },
    act: () => { current.act(); },
    // Until nothing has moved for 12 frames.
    settled: async () => {
      const read = () => [scrollY, ...["outer", "inner", "other"].map((id) => find(id)?.scrollTop)].join();
      for (let same = 0, last = read(); same < 12; last = read()) {
        await frame();
        same = read() === last ? same + 1 : 0;
      }
    },
    result: () => current.report(),
  };
})();
