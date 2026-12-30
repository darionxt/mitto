// What a click does by what it meets in a summary or in an editing host. Whoever plays the mouse, a Page's input or the
// recorder of Chrome's, asks start() for the place of the click, presses and releases the left button there, waits for
// settled() after each and reads result().
globalThis.clickCases = (() => {
  "use strict";
  const find = (id) => document.getElementById(id);
  const TARGET = `id="a"`;
  // Whether the click at #a opened the details around the summary.
  const summary = (inside) => ({
    html: `<details id="d"><summary>${inside}</summary>more</details>`,
    report: () => (find("d").open ? "open" : "closed"),
  });
  // Whether it followed the link #a, whether the link was :active under the button, and whether the caret is in it now.
  const link = (html) => {
    let active = false;
    return {
      html,
      setup: () => find("a").addEventListener("mousedown", () => {
        requestAnimationFrame(() => { active = find("a").matches(":active"); });
      }),
      report: () => `${location.hash || "stayed"}${active ? ", active" : ""}` +
        `${find("a").contains(getSelection().focusNode) ? ", caret" : ""}`,
    };
  };
  const field = (type, more = "") => summary(`<input ${TARGET} type="${type}" ${more}>`);
  const shadow = (inside) => `<span ${TARGET}><template shadowrootmode="open">${inside}</template></span>`;

  const CASES = {
    "the text of a summary": summary(`<span ${TARGET}>text</span>`),
    "a text field in a summary": field("text", `value="text"`),
    "a search field in a summary": field("search"),
    "a password field in a summary": field("password", `value="text"`),
    "a number field in a summary": field("number", `value="1"`),
    "a date field in a summary": field("date"),
    "a slider in a summary": field("range"),
    "a checkbox in a summary": field("checkbox"),
    "a textarea in a summary": summary(`<textarea ${TARGET}>text</textarea>`),
    "a button in a summary": summary(`<button ${TARGET}>text</button>`),
    "text in a button in a summary": summary(`<button><b ${TARGET}>text</b></button>`),
    "an output in a summary": summary(`<output ${TARGET}>text</output>`),
    "text in an output in a summary": summary(`<output><b ${TARGET}>text</b></output>`),
    "a label in a summary": summary(`<label ${TARGET}>text</label>`),
    "a link in a summary": summary(`<a ${TARGET} href="#there">text</a>`),
    "a shadow tree in a summary": summary(shadow("<b>text</b>")),
    "a button's text in a shadow tree in a summary": summary(shadow("<button><b>text</b></button>")),
    "a shadow tree in a label in a summary": summary(`<label>${shadow("<b>text</b>")}</label>`),
    "a link": link(`<a ${TARGET} href="#there">text</a>`),
    "a link that is editable": link(`<a ${TARGET} href="#there" contenteditable>text</a>`),
    "a link in an editing host": link(`<p contenteditable>to <a ${TARGET} href="#there">text</a></p>`),
    "a link in an editing host that is not editable":
      link(`<p contenteditable>to <a ${TARGET} href="#there" contenteditable="false">text</a></p>`),
  };
  let current = null;
  const settled = async () => {
    for (let i = 0; i < 3; ++i) {
      await new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
    }
  };

  // What a script's click does at a link in an editing host, by what comes between the link and the click. Nothing here
  // reads a style or a place.
  const SCRIPTED = {
    "nothing": () => {},
    "a frame": settled,
    "a frame and a text beside it": async () => { await settled(); document.body.append("text"); },
    "a frame and the end of the host": async () => { await settled(); find("host").removeAttribute("contenteditable"); },
    "a frame, for a link that is not editable": async () => {
      find("a").setAttribute("contenteditable", "false");
      await settled();
    },
  };

  return {
    names: () => JSON.stringify(Object.keys(CASES)),
    start: (name) => {
      current = CASES[name];
      history.replaceState(null, "", location.pathname);
      getSelection().removeAllRanges();
      document.body.setHTMLUnsafe(current.html);
      current.setup?.();
      const { left, top, width, height } = find("a").getBoundingClientRect();
      return JSON.stringify([left + width / 2, top + height / 2]);
    },
    settled,
    result: () => current.report(),
    scripted: async () => {
      const results = {};
      for (const [name, between] of Object.entries(SCRIPTED)) {
        history.replaceState(null, "", location.pathname);
        document.body.innerHTML = `<p id="host" contenteditable>to <a ${TARGET} href="#there">text</a></p>`;
        await between();
        find("a").click();
        await settled();
        results[name] = location.hash || "stayed";
      }
      return JSON.stringify(results);
    },
  };
})();
