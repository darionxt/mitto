// What a click does by what it meets in a summary. Whoever plays the mouse, a Page's input or the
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
  };
  let current = null;

  return {
    names: () => JSON.stringify(Object.keys(CASES)),
    start: (name) => {
      current = CASES[name];
      document.body.setHTMLUnsafe(current.html);
      const { left, top, width, height } = find("a").getBoundingClientRect();
      return JSON.stringify([left + width / 2, top + height / 2]);
    },
    settled: async () => {
      for (let i = 0; i < 3; ++i) {
        await new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
      }
    },
    result: () => current.report(),
  };
})();
