// What the keys do that type nothing: key_case_harness.js says what a case is. The input that gets the focus back, the
// keys beside selects in an editing host, the page keys that select, and what undo and one deletion after another leave
// are from Chrome 157 for Testing on a Mac, where a DevTools client sent Windows' commands for the page keys, for
// deletions and for undo. Enter on a link that is editable, Tab through what a popover has and Tab through positioned
// items of a reading flow are from it on Windows.
keyCases.add((() => {
  "use strict";
  const { find, nameOf, note, tree } = keyCases;
  const FORM = (inside) => `<form id="f">${inside}</form><button id="after">after</button>`;
  const checked = () => [...document.querySelectorAll(":checked")].map((node) => node.id).join("+") || "nothing";
  const at_hash = () => {
    const { hash } = location;
    history.replaceState(null, "", location.pathname);
    return hash || "no hash";
  };
  const values = (id) => () => `${[...find(id).selectedOptions].map((option) => option.value).join("+") || "nothing"}`;
  const flags = (event) => [event.shiftKey && "shift", event.ctrlKey && "control", event.altKey && "alt",
    event.metaKey && "meta"].filter(Boolean).join("+");
  const SELECT = (attributes, options = "abcdef") => FORM(
    `<select id="s" ${attributes}>${[...options].map((o) => `<option value="${o}">${o}${o}</option>`).join("")}</select>`);
  const RADIOS = FORM(["a", "b", "c", "d"].map((id) =>
    `<input type="radio" name="r" id="${id}" ${id === "c" ? "disabled" : ""} ${id === "a" ? "checked" : ""}>`).join(""));
  const LINES = `<div id="e" contenteditable style="font: 20px/20px Arial; width: 400px">`;
  const selects = (inside, keys) => ({
    html: `${LINES}${inside}</div>`, keys, skip: ["keydown", "keypress", "keyup", "selectstart"],
    report: () => tree(find("e")),
  });
  // Where the caret is after each key in an editing host.
  const steps = (inside, ...keys) => ({
    html: `${LINES}${inside}</div>`, keys, skip: ["keydown", "keypress", "selectstart"],
    describe: () => `${nameOf(getSelection().focusNode)} ${getSelection().focusOffset}`, report: () => tree(find("e")),
  });
  const PICK = (attributes) => `<select ${attributes}><option>c</option><option>d</option></select>`;
  const times = (count, key) => Array(count).fill(key);
  const PLAIN = ["keydown", "keypress", "keyup", "selectstart"];
  // What an editing host has after each key, without the caret: only a Mac selects what an undone deletion brings back,
  // and leaves out the beforeinput of a step whose selection was in an element that has gone.
  const after_each = (inside, keys, more) => ({
    html: `${LINES}${inside}</div>`, keys, skip: [...PLAIN, "beforeinput", "input"],
    still: () => note(tree(find("e")).replace(/[|^]/g, "")), ...more,
  });
  // With the input types.
  const types = (inside, keys) => after_each(inside, keys, { skip: PLAIN, describe: ({ inputType }) => inputType });
  // Where the caret is after each of `count` keys that move it by words.
  const words = (text, way, count) => ({
    html: `<div id="e" contenteditable style="font: 20px/20px Arial; width: 400px; white-space: pre-wrap">` +
      `${way === "Right" ? `|${text}` : `${text}|`}</div>`,
    keys: Array(count).fill(`Control+Arrow${way}`), skip: ["keydown", "keypress", "selectstart"],
    describe: () => String(getSelection().focusOffset),
  });
  const TOOLBAR = (value, items = "abc", style = "") => `<div id="t" focusgroup="${value}" style="${style}">` +
    `${[...items].map((id) => `<button id="${id}">${id}</button>`).join("")}</div><button id="after">after</button>`;
  const TABS = `<button id="a">a</button><input id="b"><button id="c">c</button>`;
  const DIALOG = `<button id="o">o</button><dialog id="d"><button id="i">i</button></dialog>`;
  const POPOVER = (value) => `<button id="o" popovertarget="p">o</button><div id="p" popover="${value}">p</div>`;
  const stop = (id) => `<div id="${id}" tabindex="0"></div>`;
  // What Tab reaches after each of its keyups, in the shadow trees too.
  const reached = (inside, keys, start, more = {}) => ({
    html: `${stop("before")}<div id="in"></div>${stop("after")}`,
    setup: () => {
      find("in").setHTMLUnsafe(inside);
      find("in").replaceWith(...find("in").childNodes);
    },
    last: start,
    keys,
    skip: ["keydown", "keypress", "focus", "blur"],
    describe: () => {
      const names = [];
      for (let root = document; root?.activeElement; root = root.activeElement.shadowRoot) {
        names.push(root.activeElement.id || root.activeElement.localName);
      }
      return names.join("/");
    },
    ...more,
  });
  const HOST = `<div id="host"><template shadowrootmode="open">${stop("s1")}${stop("s2")}</template></div>`;
  const SLOTS = `<div id="host"><template shadowrootmode="open">${stop("x")}<slot></slot>${stop("y")}</template>` +
    `${stop("a")}${stop("b")}</div>`;
  const GROUP = (more = "") => ["r1", "r2", "r3"].map((id) =>
    `<input id="${id}" type="radio" name="r" ${id === "r2" ? more : ""}>`).join("");
  const POPOVERS = `<button id="source"></button><div id="p1" popover="manual">${stop("p1a")}</div>` +
    `<div id="p2" popover="manual">${stop("p2a")}</div>`;
  // Items that `reading-flow` puts in the order i1 i2 i3 p1 p2 p3, of which the last three are positioned.
  const READING = (container, style = "") => {
    const at = (left) => `; position: absolute; left: ${left}px`;
    const ITEMS = { p1: `9${at(0)}`, i2: "2", p2: `3${at(60)}`, i1: "1", p3: `0${at(120)}`, i3: "4" };
    return `<style>#box :focus { ${style} }</style><div id="box" style="${container}; position: relative">` +
      Object.entries(ITEMS).map(([id, order]) => `<div id="${id}" tabindex="0" style="order: ${order}">${id}</div>`)
        .join("") + `</div>`;
  };
  const GRID = "display: grid; reading-flow: grid-order";
  const FLEX = "display: flex; reading-flow: flex-flow";
  const all_in = (inside, more = {}) => reached(inside, Array(7).fill("Tab"), () => find("before").focus(), more);
  // `act` runs as i2 gets the focus, so its change and that of the ring come with one layout.
  const as_second_gets_it = (inside, count, act) => reached(inside, Array(count).fill("Tab"), () => {
    find("i2").addEventListener("focus", act, { once: true });
    find("before").focus();
  });
  const item = (id, order) => `<div id="${id}" tabindex="0" style="order: ${order}">${id}</div>`;
  // Three columns fit i1 and i2 in the first row and i3 and i4 in the second, two i1 alone, then i2 and i4, then i3.
  const DENSE = (style = "", more = "") => `<div id="around" style="width: 150px"><div style="display: grid; ` +
    `reading-flow: grid-rows; grid: auto-flow dense / repeat(auto-fill, 50px); ${style}">` +
    `${[["i1", 2], ["i2", 1], ["i3", 2], ["i4", 1]].map(([id, span]) =>
      `<div id="${id}" tabindex="0" style="grid-column: span ${span}">${id}</div>`).join("")}${more}</div></div>`;
  // The container's own layout takes several passes there.
  const IN_COLUMN = (inside) => `<div style="display: flex; flex-direction: column">${inside}</div>`;
  const wider = () => {
    document.body.offsetWidth;
    find("p2").style.width = "50px";
    document.body.offsetWidth;
    find("before").focus();
  };
  const show_both = () => {
    for (const id of ["p1", "p2"]) find(id).showPopover({ source: find("source") });
  };
  const inner = (id) => find("host").shadowRoot.getElementById(id);
  const watch = (name, more = {}) => {
    const watcher = new CloseWatcher();
    for (const type of ["cancel", "close"]) {
      watcher.addEventListener(type, (event) => {
        keyCases.note(`${name}.${type}${event.cancelable ? "" : "!"}`);
        if (more.keep && type === "cancel") event.preventDefault();
      });
    }
    return watcher;
  };

  return {
    // Tab through what has a reading-flow, as the ring of the focus comes and goes or a script changes the items.
    // They come first, since the drop-down's picker leaves a style that goes by layout for every case after it.
    "Tab through a grid with positioned items": all_in(READING(GRID)),
    "Tab back through a grid with positioned items": reached(READING(GRID), Array(7).fill("Shift+Tab"),
      () => find("after").focus()),
    "Tab through a flex container with positioned items": all_in(READING(FLEX)),
    "Tab through a grid with positioned items without rings": all_in(READING(GRID, "outline: none")),
    "Tab through a grid whose focus makes an item of another color": all_in(READING(GRID, "color: green")),
    "Tab through a grid whose focus moves a positioned item": all_in(READING(GRID, "margin-left: 5px")),
    "Tab through a grid after a positioned item gets another width":
      reached(READING(GRID), Array(7).fill("Tab"), wider),
    "Tab through a grid in a column with positioned items": all_in(IN_COLUMN(READING(GRID))),
    "Tab through a grid in a column whose focus moves a positioned item":
      all_in(IN_COLUMN(READING(GRID, "margin-left: 5px"))),
    "Tab through a grid in a column after a positioned item gets another width":
      reached(IN_COLUMN(READING(GRID)), Array(7).fill("Tab"), wider),
    "Tab through a grid that gets narrower at a focus":
      as_second_gets_it(DENSE(), 5, () => { find("around").style.width = "100px"; }),
    // Another transform alone needs no layout, but a first one does, and a scrollbar.
    "Tab through a grid that gets a scrollbar at a focus":
      as_second_gets_it(DENSE("position: relative; overflow: auto; height: 60px",
        `<div id="far" style="position: absolute; top: 0; width: 1px; height: 1px; ` +
        `transform: translateY(0)"></div>`), 5, () => { find("far").style.transform = "translateY(200px)"; }),
    "Tab through a grid that gets an item at a focus":
      as_second_gets_it(READING(GRID), 8, () => find("box").insertAdjacentHTML("beforeend", item("i4", 3))),
    "Tab through a grid that loses an item at a focus": as_second_gets_it(READING(GRID), 6, () => find("i3").remove()),
    "Tab through a grid that gets a positioned item at a focus":
      as_second_gets_it(READING(GRID), 8, () =>
        find("box").insertAdjacentHTML("beforeend", item("p4", "0; position: absolute"))),
    "Tab through a grid that loses a positioned item at a focus":
      as_second_gets_it(READING(GRID), 6, () => find("p2").remove()),

    // Buttons.
    "Enter on a button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Enter"],
    },
    "Space on a button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Space"],
    },
    "Enter held on a button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["down:Enter", "down:Enter", "down:Enter", "up:Enter"],
    },
    "Space held on a button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["down:Space", "down:Space", "up:Space"],
    },
    "a button is active while Space is down": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["down:Space"],
      report: () => find("a").matches(":active"),
    },
    "a button is active while Space is down, and not behind it": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Space"],
      report: () => find("a").matches(":active"),
    },
    "Enter leaves a button inactive": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["down:Enter"],
      report: () => find("a").matches(":active"),
    },
    "a canceled keydown of Space presses no button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Space"], cancel: ["keydown"],
    },
    "a canceled keypress of Space still presses a button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Space"], cancel: ["keypress"],
    },
    "a canceled keyup of Space presses no button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Space"], cancel: ["keyup"],
    },
    "a canceled keypress of Enter presses no button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Enter"], cancel: ["keypress"],
    },
    "Space loses its button as the focus moves": {
      html: `<button id="a">a</button><button id="b">b</button>`, focus: "a",
      keys: ["down:Space", "Tab", "up:Space"],
    },
    "Space holds an input button that gets the focus back": {
      html: `<input type="button" id="a" value="a"><button id="b">b</button>`, focus: "a", keys: ["Space"],
      on: { keypress: () => { find("b").focus(); find("a").focus(); } },
    },
    "Enter with modifiers on a button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Shift+Enter", "Control+Enter"],
      skip: ["keydown", "keyup"], describe: flags,
    },
    "Space with modifiers on a button": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Shift+Space", "Control+Space"],
      skip: ["keydown", "keyup", "keypress"], describe: flags,
    },
    "the click of a key": {
      html: `<button id="a" style="position: absolute; left: 10px; top: 20px; width: 40px; height: 30px">a</button>`,
      focus: "a", keys: ["Enter", "Space"], skip: ["keydown", "keyup", "keypress"],
      describe: (event) => [
        event.constructor.name, event.detail, event.pointerId, event.pointerType, event.button, event.buttons,
        event.clientX, event.clientY, event.composed, event.cancelable, event.view === window,
        event.sourceCapabilities && event.sourceCapabilities.firesTouchEvents,
      ].join(),
    },
    ...Object.fromEntries(["button", "submit", "reset"].flatMap((type) => ["Enter", "Space"].map((key) => {
      const event = { button: "", submit: " submit:f", reset: " reset:f" }[type];
      return [`${key} on an input of the type ${type}`, {
        html: FORM(`<input type="${type}" id="a">`), focus: "a", keys: [key],
      }];
    }))),
    ...Object.fromEntries(["file", "color"].flatMap((type) => ["Enter", "Space"].map((key) =>
      [`${key} on an input of the type ${type}`, {
        html: FORM(`<input type="${type}" id="a">`), focus: "a", keys: [key], cancel: ["click"],
      }]))),
    "Enter on an image button": {
      html: FORM(`<input type="image" id="a">`), focus: "a", keys: ["Enter"],
    },

    // Checkboxes and radio buttons.
    "Space on a checkbox": {
      html: FORM(`<input type="checkbox" id="a">`), focus: "a", keys: ["Space"], report: checked,
    },
    "Enter on a checkbox": {
      html: FORM(`<input type="checkbox" id="a"><button id="s">s</button>`), focus: "a", keys: ["Enter"], report: checked,
    },
    "Space on a radio button": {
      html: FORM(`<input type="radio" id="a">`), focus: "a", keys: ["Space", "Space"], report: checked,
    },
    "the arrows of radio buttons": {
      html: RADIOS, focus: "a", keys: ["ArrowDown", "ArrowRight", "ArrowRight"], report: checked,
    },
    "the arrows of radio buttons back": {
      html: RADIOS, focus: "a", keys: ["ArrowUp", "ArrowLeft"], report: checked,
    },
    "an arrow of a radio button with a modifier": {
      html: RADIOS, focus: "a", keys: ["Shift+ArrowDown", "Control+ArrowDown", "Alt+ArrowDown"], report: checked,
    },
    "an arrow of a radio button whose click a listener cancels": {
      html: RADIOS, focus: "a", keys: ["ArrowDown"], cancel: ["click"], report: checked,
    },
    "an arrow of radio buttons with none checked": {
      html: `<input type="radio" name="r" id="a"><input type="radio" name="r" id="b">`, focus: "a",
      keys: ["ArrowDown"], report: checked,
    },
    "an arrow of radio buttons of no name": {
      html: `<input type="radio" id="a"><input type="radio" id="b">`, focus: "a", keys: ["ArrowDown"], report: checked,
    },
    "the arrows of radio buttons from right to left": {
      html: `<div dir="rtl">${RADIOS}</div>`, focus: "a", keys: ["ArrowLeft"], report: checked,
    },

    // Implicit submission. The keys of a field that type fire beforeinput too, which key_control_cases.js has.
    "Enter in a field with a submit button": {
      html: FORM(`<input id="t"><input id="u"><button id="s">s</button>`), focus: "t", keys: ["Enter"],
      skip: ["beforeinput"],
    },
    "Enter in a field with a disabled submit button": {
      html: FORM(`<input id="t"><button id="s" disabled>s</button>`), focus: "t", keys: ["Enter"], skip: ["beforeinput"],
    },
    "Enter in the only field of a form": {
      html: FORM(`<input id="t">`), focus: "t", keys: ["Enter"], skip: ["beforeinput"],
    },
    "Enter in one of two fields of a form": {
      html: FORM(`<input id="t"><input id="u">`), focus: "t", keys: ["Enter"], skip: ["beforeinput"],
    },
    "Enter in a field of no form": {
      html: `<input id="t">`, focus: "t", keys: ["Enter"], skip: ["beforeinput"],
    },
    "Enter in an invalid form": {
      html: FORM(`<input id="t"><input id="u" required><button id="s">s</button>`), focus: "t", keys: ["Enter"],
      skip: ["beforeinput"],
    },
    "Enter on a radio button": {
      html: FORM(`<input type="radio" id="a"><button id="s">s</button>`), focus: "a", keys: ["Enter"], report: checked,
    },
    "Enter on a range": {
      html: FORM(`<input type="range" id="a"><button id="s">s</button>`), focus: "a", keys: ["Enter"],
    },

    // Summaries, links and elements that no key presses.
    "Enter on a summary": {
      html: `<details id="d"><summary id="a">a</summary>b</details>`, focus: "a", keys: ["Enter"],
      report: () => find("d").open,
    },
    "Space on a summary": {
      html: `<details id="d"><summary id="a">a</summary>b</details>`, focus: "a", keys: ["Space"],
      report: () => find("d").open,
    },
    "Enter on a summary that is not its details' first": {
      html: `<details id="d" open><summary>a</summary><summary id="b" tabindex="0">b</summary></details>`, focus: "b",
      keys: ["Enter", "Space"], report: () => find("d").open,
    },
    "Enter on a link": {
      html: `<a id="a" href="#there">a</a>`, focus: "a", keys: ["Enter"], report: at_hash,
    },
    "Space on a link": {
      html: `<a id="a" href="#there">a</a>`, focus: "a", keys: ["Space"], report: at_hash,
    },
    "Enter on a link that a listener keeps from its keydown": {
      html: `<a id="a" href="#there">a</a>`, focus: "a", keys: ["Enter"], cancel: ["keydown"], report: at_hash,
    },
    "Enter on a link that is editable": {
      html: `<a id="a" href="#there" contenteditable>a</a>`, focus: "a", keys: ["Enter"], cancel: ["beforeinput"],
      report: at_hash,
    },
    "Enter on an anchor that is no link": {
      html: `<a id="a" tabindex="0">a</a>`, focus: "a", keys: ["Enter"],
    },
    "Enter on the child of a link": {
      html: `<a href="#there"><span id="a" tabindex="0">a</span></a>`, focus: "a", keys: ["Enter"], report: at_hash,
    },
    "Enter held on a link": {
      html: `<a id="a" href="#there">a</a>`, focus: "a", keys: ["down:Enter", "down:Enter", "up:Enter"], report: at_hash,
    },
    "Enter on an area": {
      html: `<map name="m"><area id="a" href="#there" shape="rect" coords="0,0,9,9"></map>
        <img usemap="#m" width="9" height="9">`,
      focus: "a", keys: ["Enter"], report: at_hash,
    },
    "Enter and Space on an element with a tabindex": {
      html: `<div id="a" tabindex="0" role="button">a</div>`, focus: "a", keys: ["Enter", "Space"],
    },
    "Enter and Space on a label": {
      html: `<label id="a" tabindex="0">a<input type="checkbox" id="b"></label>`, focus: "a", keys: ["Enter", "Space"],
      report: checked,
    },

    // Access keys.
    "the access key of a button": {
      html: `<button id="o">o</button><button id="a" accesskey="k">a</button>`, focus: "o", keys: ["Alt+k"],
    },
    "the click of an access key": {
      html: `<button id="a" accesskey="k">a</button>`, keys: ["Alt+k"], skip: ["keydown", "keyup", "focus"],
      describe: (event) => [event.constructor.name, event.detail, event.pointerId, event.altKey, event.composed].join(),
    },
    "an access key in the other case": {
      html: `<button id="a" accesskey="K">a</button>`, keys: ["Alt+k", "Alt+Shift+k"],
    },
    "an access key with Control": {
      html: `<button id="a" accesskey="k">a</button>`, keys: ["Control+Alt+k"],
    },
    "an access key whose keydown a listener cancels": {
      html: `<button id="a" accesskey="k">a</button>`, keys: ["Alt+k"], cancel: ["keydown"],
    },
    "one access key of two elements": {
      html: `<button id="a" accesskey="k">a</button><button id="b" accesskey="k">b</button>`, keys: ["Alt+k", "Alt+k"],
    },
    "the access key of a field": {
      html: `<input id="a" accesskey="k" value="abc">`, keys: ["Alt+k"],
      report: () => `${find("a").selectionStart}-${find("a").selectionEnd}`,
    },
    "the access key of a checkbox": {
      html: `<input type="checkbox" id="a" accesskey="k">`, keys: ["Alt+k"], report: checked,
    },
    "the access key of a link": {
      html: `<a id="a" accesskey="k" href="#there">a</a>`, keys: ["Alt+k"], report: at_hash,
    },
    "the access key of a label": {
      html: `<label id="l" accesskey="k">l</label><input type="checkbox" id="b">`,
      setup: () => { find("l").htmlFor = "b"; }, keys: ["Alt+k"], report: checked,
    },
    "the access key of a legend": {
      html: `<fieldset><legend id="l" accesskey="k">l</legend><input type="checkbox" id="b"></fieldset>`,
      keys: ["Alt+k"], report: checked,
    },
    "the access key of an element that has no focus": {
      html: `<div id="a" accesskey="k">a</div>`, keys: ["Alt+k"],
    },
    "the access key of a disabled button": {
      html: `<button id="a" accesskey="k" disabled>a</button>`, keys: ["Alt+k"],
    },
    "the access key of a drop-down": {
      html: SELECT("accesskey=k"), keys: ["Alt+k"], report: values("s"),
    },
    "the access key of an option": {
      html: `<select id="s" size="3"><option value="a">a<option value="b" accesskey="k">b</select>`, keys: ["Alt+k"],
      report: values("s"),
    },
    "an access key in a shadow tree": {
      html: `<div id="h"></div>`,
      setup: () => { find("h").attachShadow({ mode: "open" }).innerHTML = `<button accesskey="k">a</button>`; },
      keys: ["Alt+k"],
    },

    // Tab.
    "Tab": {
      html: TABS, focus: "a", keys: ["Tab", "Tab"],
    },
    "Tab back": {
      html: TABS, focus: "c", keys: ["Shift+Tab", "Shift+Tab"],
    },
    "Tab from the body": {
      html: TABS, keys: ["Tab"],
    },
    "Tab from the selection": {
      html: `<button id="a">a</button><p>on|e</p><button id="c">c</button>`, keys: ["Tab"],
    },
    "Tab whose keydown a listener cancels": {
      html: TABS, focus: "a", keys: ["Tab"], cancel: ["keydown"],
    },
    "Tab with Control and with Alt": {
      html: TABS, focus: "a", keys: ["Control+Tab", "Alt+Tab"],
    },
    "Tab in an editing host": {
      html: `<div id="e" contenteditable>a|b</div><button id="c">c</button>`, keys: ["Tab"], report: () => find("e").innerHTML,
    },
    "Tab in a document in design mode": {
      html: `<p>a|b</p><button id="c">c</button>`, setup: () => { document.designMode = "on"; }, keys: ["down:Tab"],
      skip: ["keypress", "beforeinput", "input"],
    },
    "what moved the focus": {
      html: TABS, focus: "a", keys: ["Tab", "Shift+Tab"], skip: ["keydown", "keyup"],
      describe: (event) => `${event.relatedTarget?.id},${event.sourceCapabilities?.firesTouchEvents}`,
      report: () => find("a").matches(":focus-visible"),
    },
    "the focus is visible once a key goes down": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["x"], report: () => find("a").matches(":focus-visible"),
    },
    "Tab after the host of the focused element is removed": reached(HOST, ["Tab"],
      () => { inner("s1").focus(); find("host").remove(); }),
    "Tab back after the host of the focused element is removed": reached(HOST, ["Shift+Tab"],
      () => { inner("s2").focus(); find("host").remove(); }),
    "Tab after all children are removed, the host among them": reached(
      `<div id="box">${stop("in1")}${HOST}${stop("in2")}</div>`, ["Tab"],
      () => { inner("s1").focus(); find("box").replaceChildren(); }),
    "Tab after the focused slotted element is removed": reached(SLOTS, ["Tab"],
      () => { find("a").focus(); find("a").remove(); }),
    "Tab back after the focused slotted element is removed": reached(SLOTS, ["Shift+Tab"],
      () => { find("b").focus(); find("b").remove(); }),
    "Tab to a radio button that had the focus and lost its checked attribute": reached(GROUP("checked"), ["Tab", "Tab"],
      () => {
        find("before").focus();
        find("r2").focus();
        find("before").focus();
        find("r2").removeAttribute("checked");
      }),
    "Tab to a radio button that had the focus and was never checked": reached(GROUP(), ["Tab", "Tab"],
      () => { find("r3").focus(); find("before").focus(); }),
    "Tab past a radio button that had the focus and is disabled": reached(GROUP(), ["Tab", "Shift+Tab"],
      () => { find("r1").focus(); find("r1").disabled = true; }),
    "Tab past a radio button that had the focus and is hidden": reached(GROUP(), ["Tab", "Shift+Tab"],
      () => { find("r1").focus(); find("r1").hidden = true; }),
    "Tab from the invoker of two popovers": reached(POPOVERS, ["Tab", "Tab"],
      () => { show_both(); find("source").focus(); }),
    "Tab back to the invoker of two popovers": reached(POPOVERS, ["Shift+Tab", "Shift+Tab", "Shift+Tab"],
      () => { show_both(); find("after").focus(); }),
    "Tab from the invoker of two popovers, the last hidden": reached(POPOVERS, ["Tab"],
      () => { show_both(); find("p2").hidePopover(); find("source").focus(); }),

    // The arrow keys of a focusgroup.
    "the arrows of a toolbar": {
      html: TOOLBAR("toolbar"), focus: "a", keys: ["ArrowRight", "ArrowRight", "ArrowRight", "ArrowLeft"],
      skip: ["blur", "keyup"],
    },
    "the arrows of a toolbar go along its lines": {
      html: TOOLBAR("toolbar"), focus: "a", keys: ["ArrowDown", "ArrowUp"], skip: ["blur", "keyup"],
    },
    "the arrows of a focusgroup that wraps": {
      html: TOOLBAR("toolbar wrap"), focus: "a", keys: ["ArrowLeft", "ArrowRight"], skip: ["blur", "keyup"],
    },
    "the arrows of a focusgroup of blocks": {
      html: TOOLBAR("toolbar block"), focus: "a", keys: ["ArrowDown", "ArrowRight", "ArrowUp"], skip: ["blur", "keyup"],
    },
    "the arrows of a focusgroup from right to left": {
      html: TOOLBAR("toolbar", "abc", "direction: rtl"), focus: "a", keys: ["ArrowLeft"], skip: ["blur", "keyup"],
    },
    "the arrows of a vertical focusgroup": {
      html: TOOLBAR("toolbar", "abc", "writing-mode: vertical-rl"), focus: "a", keys: ["ArrowDown", "ArrowLeft"],
      skip: ["blur", "keyup"],
    },
    "Home and End of a focusgroup": {
      html: TOOLBAR("toolbar"), focus: "b", keys: ["End", "Home"], skip: ["blur", "keyup"],
    },
    "an arrow of a focusgroup with a modifier": {
      html: TOOLBAR("toolbar"), focus: "a", keys: ["Shift+ArrowRight", "Control+ArrowRight", "Control+End"],
      skip: ["blur", "keyup"],
    },
    "the arrows of a focusgroup pass over what has no focus": {
      html: `<div focusgroup="toolbar"><button id="a">a</button><button id="b" disabled>b</button><span id="x">x</span>` +
        `<div><button id="c">c</button></div></div>`,
      focus: "a", keys: ["ArrowRight"], skip: ["blur", "keyup"],
    },
    "the arrows of a field in a focusgroup": {
      html: `<div focusgroup="toolbar"><button id="a">a</button><input id="b" value="xy"><button id="c">c</button></div>`,
      focus: "a", keys: ["ArrowRight", "ArrowRight", "ArrowRight", "ArrowRight"], skip: ["blur", "keyup"],
    },
    "the arrows of a drop-down in a focusgroup": {
      html: `<div focusgroup="toolbar"><button id="a">a</button><select id="b"><option>1<option>2</select>` +
        `<button id="c">c</button></div>`,
      focus: "a", keys: ["ArrowRight", "ArrowRight", "ArrowRight"], skip: ["blur", "keyup"],
    },
    "an arrow of a focusgroup in another": {
      html: `<div focusgroup="toolbar"><button id="a">a</button><div focusgroup="toolbar"><button id="x">x</button>` +
        `<button id="y">y</button></div><button id="c">c</button></div>`,
      focus: "a", keys: ["ArrowRight", "Tab", "ArrowRight"], skip: ["blur", "keyup"],
    },

    // Escape and close watchers.
    "Escape closes a modal dialog": {
      html: DIALOG, setup: () => { find("o").focus(); find("d").showModal(); }, keys: ["Escape"],
      report: () => find("d").open, describe: (event) => (event.type === "cancel" ? event.cancelable : ""),
    },
    "Escape leaves a dialog that is not modal": {
      html: DIALOG, setup: () => find("d").show(), keys: ["Escape"], report: () => find("d").open,
    },
    "Escape closes a dialog that any request closes": {
      html: `<dialog id="d" closedby="any">d</dialog>`, setup: () => find("d").show(), keys: ["Escape"],
      report: () => find("d").open,
    },
    "Escape leaves a modal dialog that nothing closes": {
      html: `<dialog id="d" closedby="none"><button id="i">i</button></dialog>`, setup: () => find("d").showModal(),
      keys: ["Escape"], report: () => find("d").open,
    },
    "a canceled Escape closes nothing": {
      html: DIALOG, setup: () => find("d").showModal(), keys: ["Escape"], cancel: ["keydown"],
      report: () => find("d").open,
    },
    "a listener keeps a dialog open once the user was active": {
      html: DIALOG, setup: () => find("d").showModal(), keys: ["x", "Escape", "Escape"], cancel: ["cancel"],
      report: () => find("d").open, skip: ["keydown", "keyup", "keypress", "focus", "blur", "beforetoggle", "toggle"],
      describe: (event) => (event.type === "cancel" ? event.cancelable : ""),
    },
    "Escape closes a popover": {
      html: POPOVER("auto"), setup: () => { find("o").focus(); find("o").click(); }, keys: ["Escape"],
      report: () => find("p").matches(":popover-open"),
    },
    "Escape leaves a manual popover": {
      html: POPOVER("manual"), setup: () => { find("o").focus(); find("o").click(); }, keys: ["Escape"],
      report: () => find("p").matches(":popover-open"),
    },
    "Escape closes one popover of two": {
      html: `<div id="p" popover>p<div id="q" popover>q</div></div>`,
      setup: () => { find("p").showPopover(); find("q").showPopover(); }, keys: ["Escape"],
      report: () => ["p", "q"].map((id) => find(id).matches(":popover-open")).join(),
    },
    "Escape and the close watchers of a script": {
      html: `<button id="a">a</button>`, setup: () => { watch("first"); watch("second"); }, keys: ["Escape", "Escape"],
      skip: ["keyup"],
    },
    "a close watcher of a script that the user was active for": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["Enter", "Escape", "Escape"],
      setup: () => watch("first"), on: { click: () => watch("second") }, skip: ["keyup", "keypress"],
    },
    "a close watcher that a listener keeps": {
      html: `<button id="a">a</button>`, focus: "a", keys: ["x", "Escape", "Escape"],
      setup: () => watch("first", { keep: true }), skip: ["keyup", "keypress"],
    },

    // Drop-downs and list boxes.
    "the arrows of a drop-down": {
      html: SELECT(""), focus: "s", keys: ["ArrowDown", "ArrowRight", "ArrowUp", "ArrowLeft", "ArrowUp"],
      report: values("s"), skip: ["keyup"],
    },
    "Home, End and the page keys of a drop-down": {
      html: SELECT(""), focus: "s", keys: ["PageDown", "PageDown", "PageUp", "End", "Home"],
      report: () => find("s").value, on: { change: () => keyCases.note(find("s").value) },
      skip: ["keyup", "keydown", "input"],
    },
    "the arrows of a drop-down pass over what is disabled": {
      html: `<select id="s"><option value="a">a<option value="b" disabled>b<optgroup disabled label="g">` +
        `<option value="c">c</optgroup><option value="d" hidden>d<option value="e">e</select>`,
      focus: "s", keys: ["ArrowDown"], report: values("s"),
    },
    "the arrows of a drop-down with a modifier": {
      html: SELECT(""), focus: "s", keys: ["Shift+ArrowDown", "Control+ArrowDown"], report: values("s"),
    },
    "an arrow of a drop-down whose keydown a listener cancels": {
      html: SELECT(""), focus: "s", keys: ["ArrowDown"], cancel: ["keydown"], report: values("s"),
    },
    "typing finds an option of a drop-down": {
      html: `<select id="s"><option>apple<option>banana<option>blueberry<option>cherry</select>`, focus: "s",
      keys: ["b"], report: () => find("s").value,
    },
    "typing more letters finds an option of a drop-down": {
      html: `<select id="s"><option>apple<option>banana<option>blueberry<option>cherry</select>`, focus: "s",
      keys: ["b", "l"], report: () => find("s").value, skip: ["keydown", "keyup", "keypress"],
    },
    "typing one letter twice goes on to the next option": {
      html: `<select id="s"><option>apple<option>banana<option>blueberry<option>cherry</select>`, focus: "s",
      keys: ["b", "b", "b"], report: () => find("s").value, skip: ["keydown", "keyup", "keypress"],
    },
    "the arrows of a list box": {
      html: SELECT("size=4"), focus: "s", keys: ["ArrowDown", "ArrowDown", "ArrowUp", "End", "Home"], report: values("s"),
      skip: ["keyup", "keydown"], on: { change: () => keyCases.note(find("s").value) },
    },
    "the page keys of a list box": {
      html: SELECT("size=3"), focus: "s", keys: ["Home", "PageDown", "PageDown", "PageUp"], report: values("s"),
      skip: ["keyup", "keydown", "input"], on: { change: () => keyCases.note(find("s").value) },
    },
    "the arrows of a multiple select": {
      html: SELECT("multiple size=4"), focus: "s", keys: ["ArrowDown", "ArrowDown", "Shift+ArrowDown", "Shift+ArrowDown"],
      report: values("s"), skip: ["keyup", "keydown", "input"], on: { change: () => keyCases.note(values("s")()) },
    },
    "Control in a multiple select": {
      html: SELECT("multiple size=4"), focus: "s",
      keys: ["ArrowDown", "Control+ArrowDown", "Control+ArrowDown", "Control+Space", "Control+Space"],
      report: values("s"), skip: ["keyup", "keydown", "input"], on: { change: () => keyCases.note(values("s")()) },
    },
    "Control and A in a multiple select": {
      html: SELECT("multiple size=4", "abc"), focus: "s", keys: ["Control+a"], report: values("s"),
    },
    "Enter on a list box": {
      html: FORM(`<select id="s" size="3"><option>a<option>b</select><button id="b">b</button>`), focus: "s",
      keys: ["Enter"],
    },
    "a select that has to have a value once a key changed it": {
      html: `<select id="s" required><option value="">none<option>a</select><button id="b">b</button>`, focus: "s",
      keys: ["ArrowDown", "ArrowUp", "Tab"], skip: ["keydown", "keyup", "input", "change"],
      report: () => `${find("s").matches(":user-valid")},${find("s").matches(":user-invalid")}`,
    },

    // The caret in an editing host.
    "the arrows of a caret": {
      html: `${LINES}ab|c</div>`, keys: ["ArrowLeft", "ArrowLeft", "ArrowRight"], report: () => tree(find("e")),
    },
    "the arrows of a range": {
      html: `${LINES}a^bc|d</div>`, keys: ["ArrowLeft"], report: () => tree(find("e")),
    },
    "Shift and the arrows": {
      html: `${LINES}ab|cd</div>`, keys: ["Shift+ArrowRight", "Shift+ArrowRight", "Shift+ArrowLeft"],
      report: () => tree(find("e")),
    },
    "Shift and an arrow whose selectstart a listener cancels": {
      html: `${LINES}ab|cd</div>`, keys: ["Shift+ArrowRight"], cancel: ["selectstart"], report: () => tree(find("e")),
    },
    "Control and the arrows": {
      html: `${LINES}one t|wo three</div>`, keys: ["Control+ArrowRight", "Control+ArrowRight", "Control+ArrowLeft"],
      report: () => tree(find("e")),
    },
    "Control, Shift and an arrow": {
      html: `${LINES}one t|wo three</div>`, keys: ["Control+Shift+ArrowLeft"], report: () => tree(find("e")),
    },
    "Home and End": {
      html: `${LINES}one<br>t|wo<br>three</div>`, keys: ["End", "Home"], report: () => tree(find("e")),
    },
    "Shift and End": {
      html: `${LINES}one<br>t|wo<br>three</div>`, keys: ["Shift+End"], report: () => tree(find("e")),
    },
    "Control, Home and End": {
      html: `${LINES}one<br>t|wo<br>three</div>`, keys: ["Control+End", "Control+Shift+Home"],
      report: () => tree(find("e")),
    },
    "the arrows up and down": {
      html: `${LINES}lllll|l<br>ll<br>llllll</div>`, keys: ["ArrowDown", "ArrowDown", "ArrowUp"],
      report: () => tree(find("e")),
    },
    "an arrow at the ends of an editing host": {
      html: `${LINES}|a</div>`, keys: ["ArrowLeft", "ArrowUp", "ArrowDown", "ArrowDown", "ArrowRight"],
      report: () => tree(find("e")),
    },
    "Control and the arrows up and down": {
      html: `${LINES}<p>one</p><p>t|wo</p><p>three</p></div>`, keys: ["Control+ArrowDown", "Control+Shift+ArrowUp"],
      report: () => tree(find("e")),
    },
    "the page keys in an editing host that scrolls": {
      html: `<div id="e" contenteditable style="font: 20px/20px Arial; height: 100px; overflow: auto">` +
        `|${"0123456789ab".split("").join("<br>")}</div>`,
      keys: ["PageDown", "Shift+PageDown", "PageUp"], report: () => tree(find("e")),
    },
    ...Object.fromEntries([["Down", 2], ["Up", 9]].map(([way, at]) => [`Shift and Page ${way} select without selectstart`, {
      html: `<div id="e" contenteditable style="font: 20px/20px Arial; height: 100px; width: 400px; overflow: auto">` +
        `${[..."0123456789ab"].map((c, i) => (i === at ? `|${c}` : c)).join("<br>")}</div>`,
      keys: [`Shift+Page${way}`], cancel: ["selectstart"], report: () => tree(find("e")),
    }])),
    "the arrows of text from right to left": {
      html: `<div id="e" contenteditable dir="rtl" style="font: 20px/20px Arial">\u05d0|\u05d1\u05d2</div>`,
      keys: ["ArrowLeft"], report: () => tree(find("e")),
    },
    "the arrows of vertical text": {
      html: `<div id="e" contenteditable style="font: 20px/20px Arial; writing-mode: vertical-rl">a|b<br>cd</div>`,
      keys: ["ArrowDown", "ArrowLeft"], report: () => tree(find("e")),
    },
    // On Windows the caret goes over the spaces behind a word, and stops at punctuation behind a space.
    "right by words, dots behind a space": words("one, two ... three", "Right", 6),
    "left by words, dots behind a space": words("one, two ... three", "Left", 6),
    "right by words, two spaces and marks": words("a  b !!! c_d e-f", "Right", 8),
    "left by words, two spaces and marks": words("a  b !!! c_d e-f", "Left", 8),
    "right by words, a number and brackets": words(`it's 3.5 (x) $5 "q" end.`, "Right", 13),
    "left by words, a number and brackets": words(`it's 3.5 (x) $5 "q" end.`, "Left", 13),
    "right by words, dots before a line break": words("one ...\ntwo !!!", "Right", 6),
    "left by words, dots before a line break": words("one ...\ntwo !!!", "Left", 6),
    "right by words, a space at the end": words("one ... ", "Right", 4),
    // On Windows a selection keeps its anchor as its focus goes to the other side of it.
    "Control and Shift, left and then right":
      selects("one t|wo three", ["Control+Shift+ArrowLeft", "Control+Shift+ArrowRight"]),
    "Control and Shift, right and then left":
      selects("one t|wo three", ["Control+Shift+ArrowRight", "Control+Shift+ArrowLeft"]),
    "Shift, End and then Home": selects("one t|wo", ["Shift+End", "Shift+Home"]),
    "Shift, Home and then End": selects("one t|wo", ["Shift+Home", "Shift+End"]),
    "Control and Shift, End and then Home": selects("one<br>t|wo<br>three", ["Control+Shift+End", "Control+Shift+Home"]),
    "Shift and ArrowUp in the first line": selects("ab|cd<br>ef", ["Shift+ArrowUp"]),
    "Shift and ArrowDown in the last line": selects("ab<br>c|def", ["Shift+ArrowDown"]),
    "Control and A in an editing host": {
      html: `<p>x</p>${LINES}a<b>b|</b></div><p>y</p>`, keys: ["Control+a"], report: () => tree(find("e")),
    },
    "Control and A in an empty editing host": {
      html: `<p>x</p>${LINES}|<br></div>`, keys: ["Control+a"], report: () => tree(find("e")),
    },
    "Control and A in a document": {
      html: `<p>x</p><p>y</p>`, keys: ["Control+a"],
      report: () => `${getSelection().toString().trim()},${getSelection().anchorNode.nodeName}`,
    },
    "Control and A whose selectstart a listener cancels": {
      html: `<p>x</p>`, keys: ["Control+a"], cancel: ["selectstart"], report: () => getSelection().type,
    },
    "Shift and an arrow of a range that is not editable": {
      html: `<p>a^b|cd</p>`, keys: ["Shift+ArrowRight"], report: () => tree(),
    },
    "Shift and an arrow of a caret that is not editable": {
      html: `<p>ab|cd</p>`, keys: ["Shift+ArrowRight", "ArrowRight"], report: () => tree(),
    },
    "an arrow of a caret whose editing host lost the focus": {
      html: `${LINES}ab|c</div><button id="b">b</button>`, last: () => find("b").focus(),
      keys: ["ArrowLeft"], report: () => tree(find("e")),
    },
    "the arrows before a drop-down":
      steps(`<p>ab</p>|${PICK("")}<p>ef</p>`, "ArrowRight", "ArrowRight", "ArrowRight"),
    "Shift and the arrows before a drop-down":
      steps(`<p>ab</p>|${PICK("")}<p>ef</p>`, "Shift+ArrowRight", "Shift+ArrowRight", "Shift+ArrowRight"),
    "the arrows behind a drop-down": steps(`<p>ab</p>${PICK("")}|<p>ef</p>`, "ArrowLeft", "ArrowLeft", "ArrowLeft"),
    "the arrows before drop-downs that begin an editing host":
      steps(`|${PICK("")}<select></select>ef`, "ArrowRight", "ArrowRight", "ArrowRight"),
    "the arrows before a drop-down whose text cannot be selected":
      steps(`<p>ab</p>|${PICK(`style="user-select: none"`)}<p>ef</p>`, "ArrowRight", "ArrowRight"),
    "Delete before a drop-down": steps(`<p>ab</p>|${PICK("")}<p>ef</p>`, "Delete"),
    "Delete before a drop-down in a line of text": steps(`ab|${PICK("")}ef`, "Delete"),
    "Backspace behind a drop-down": steps(`<p>ab</p>${PICK("")}|<p>ef</p>`, "Backspace"),
    "Shift and the arrows before a list":
      steps(`<p>ab</p>|${PICK("multiple")}<p>ef</p>`, "Shift+ArrowRight", "Shift+ArrowRight"),
    "the arrows before an empty list":
      steps(`<p>ab</p>|<select size="2"></select><p>ef</p>`, "ArrowRight", "ArrowRight"),
    "Delete before a list": steps(`<p>ab</p>|${PICK("multiple")}<p>ef</p>`, "Delete"),
    // The third undo takes a step that "Tab in a document in design mode" left: in design mode a step outlives its host.
    "undo of Backspace out of an element":
      after_each("a<b>bc|</b>", [...times(3, "Backspace"), ...times(3, "Control+z"), ...times(3, "Control+y")]),
    "undo of Backspace of an element's last character":
      after_each("ab<b>c|</b>", [...times(3, "Backspace"), ...times(2, "Control+z")]),
    "undo of Backspace of one element after the other":
      after_each("a<b>b</b><i>c</i><u>d|</u>", [...times(3, "Backspace"), ...times(3, "Control+z")]),
    "undo of Backspace of typed text out of an element":
      after_each("a<b>b|</b>", ["x", ...times(3, "Backspace"), ...times(4, "Control+z")]),
    "undo of Backspace of images":
      after_each("a<img><img><img>|", [...times(3, "Backspace"), ...times(3, "Control+z")]),
    "undo of Delete out of an element": after_each("|<b>ab</b>c", [...times(3, "Delete"), ...times(3, "Control+z")]),
    "undo of a script's deletions out of an element": after_each("a<b>bc|</b>", ["d", "d", "d", "u", "u"], {
      skip: [...PLAIN.slice(1), "beforeinput", "input"], cancel: ["keydown"],
      on: { keydown: ({ key }) => document.execCommand(key === "d" ? "delete" : "undo") },
    }),
    "undo of Enter before elements":
      after_each("<p>ab|<b>cd</b><i>ef</i></p>", ["x", "Enter", "y", ...times(3, "Control+z")]),
    "undo of Enter in an element":
      after_each("<p>ab<b>c|d</b><i>ef</i></p>", ["x", "Enter", "y", ...times(3, "Control+z")]),
    "undo of Enter at the end": after_each("<p>ab|</p>", ["x", "Enter", "y", ...times(2, "Control+z")]),
    "undo of Shift and Enter before elements":
      after_each("<p>ab|<b>cd</b><i>ef</i></p>", ["x", "Shift+Enter", "y", ...times(2, "Control+z")]),
    "Backspace of a word, then of a character": types("one two three|", ["Control+Backspace", "Backspace"]),
    "Backspace of a character, then of a word":
      types("one two three|", ["Backspace", "Control+Backspace", "Backspace"]),
    "Backspace of a word, then Delete": types("one two| three", ["Control+Backspace", "Delete", "Backspace"]),
    // On Windows alone a word goes with the space behind it.
    "Delete of a word, then of a character": types("|one-two", ["Control+Delete", "Delete"]),
    "Delete of a word, then Backspace": types("a |one-two", ["Control+Delete", "Backspace", "Delete"]),
    "Enter in a search field without a form": {
      html: `<input type="search" id="a">`, focus: "a", keys: ["Enter"],
    },
    "Enter in a search field of a form": {
      html: `<form id="f"><input type="search" id="a"></form>`, focus: "a", keys: ["Enter"],
    },
    "Enter in a search field that is read-only": {
      html: `<input type="search" id="a" readonly>`, focus: "a", keys: ["Enter"],
    },
    "a canceled keypress of Enter in a search field": {
      html: `<input type="search" id="a">`, focus: "a", keys: ["Enter"], cancel: ["keypress"],
    },
    "a button is active in quirks mode": {
      html: `<iframe id="f"></iframe>`, keys: ["down:Space"],
      setup: () => { find("f").contentDocument.body.innerHTML = `<button id="b" class="c">b</button>`; },
      last: () => { find("f").contentDocument.getElementById("b").focus(); },
      report: () => {
        const { compatMode, activeElement: button } = find("f").contentDocument;
        const selectors = [
          ":active", "*:active", "button:active", ".c:active", ":active.c", "#b:active", ":focus:active", ":active:focus",
          ":active:hover", ":hover:active", ":is(:active)", ":not(:active)", "body :active", "body button:active",
        ];
        return `${compatMode} ${selectors.filter((selector) => button.matches(selector)).join(" ")}`;
      },
    },
    // A shadow tree in a popover, the page's or a control's own, is left for the rest of the popover. They come last,
    // since a key pressed in an open popover changes how many popovers the Escape of a later case closes.
    ...Object.fromEntries(Object.entries({
      "a shadow tree": `<div id="host"><template shadowrootmode="open">${stop("s1")}</template></div>`,
      "a slot": `<div id="host"><template shadowrootmode="open"><slot></slot></template>${stop("a")}</div>`,
      "a details": `<details><summary id="s">s</summary></details>`,
    }).flatMap(([name, inside]) => [["Tab", "source"], ["Shift+Tab", "after"]].map(([key, from]) => [
      `${key} through ${name} in a popover`,
      reached(`<button id="source"></button><div id="p" popover>${inside}${stop("last")}</div>`, [key, key, key],
        () => { find("p").showPopover({ source: find("source") }); find(from).focus(); }),
    ]))),
  };
})());
