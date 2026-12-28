// The sizes of date and time inputs, which tests/test_page_date_fields.py runs in the Page program and compares with
// what Chrome 157 gave for the same script on the same page, in tests/data/date_field_cases.json. In the page's font each
// letter is as wide as 0.6 of the font size, 12 pixels, and each line as high as that size, and its other font has digits
// that are all of another width. The value is the record as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  await Promise.all([document.fonts.load("20px even"), document.fonts.load("20px digits")]);
  const run = async (name, f) => {
    work.textContent = "";
    try {
      cases[name] = String(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const build = (html) => {
    work.innerHTML = html;
    return work.querySelector("input");
  };
  const number = (value) => String(Math.round(value * 1e4) / 1e4);
  const size = (element) => {
    const rect = element.getBoundingClientRect();
    return `${number(rect.width)}x${number(rect.height)}`;
  };
  const sizes = (markups) => markups.map((markup) => size(build(markup))).join(" ");
  const list = "<datalist id=l><option>1</datalist>";

  const values = {
    "date": "2026-02-13", "time": "12:34", "datetime-local": "2026-02-13T12:34", "month": "2026-02", "week": "2026-W07",
  };
  for (const [type, value] of Object.entries(values)) {
    await run(`${type}: fonts`, () => sizes(["10px", "13.3333px", "20px", "33px"].flatMap((font) =>
      ["", `value="${value}"`].map((attribute) => `<input type=${type} ${attribute} style="font: ${font} even">`))));
    await run(`${type}: attributes`, () => sizes([
      `min="${value}" max="${value}"`, "step=1", "step=0.001", "step=any", "required", "readonly", "disabled",
      "lang=de", "list=l", "size=30",
    ].map((attributes) => `<input type=${type} value="${value}" ${attributes}>${list}`)));
    await run(`${type}: styles`, () => sizes([
      "appearance: none", "padding: 0; border: 0", "padding: 5px 9px", "width: 80px", "height: 50px",
      "line-height: 40px", "writing-mode: vertical-rl", "direction: rtl", "field-sizing: content", "display: block",
      "width: min-content", "zoom: 1.5", "letter-spacing: 3px",
    ].map((style) => `<input type=${type} value="${value}" style="${style}">`)));
  }

  // A field has room for the end of its range, and where the digits differ in width, that shows in the size.
  const ranges = {
    "date": [["", ""], ["2026-02-13", "2026-02-17"], ["2026-03-05", "2026-10-17"], ["2001-05-11", "2035-02-10"],
      ["", "2035-02-10"], ["2001-05-11", ""], ["2035-02-10", "2001-05-11"]],
    "time": [["", ""], ["01:02", "08:50"], ["13:02", "19:50"], ["10:02", "13:50"], ["00:10", "00:17"],
      ["12:10", "12:10:30"], ["12:10:10", "12:10:10.250"], ["22:05", "02:10"]],
    "datetime-local": [["", ""], ["2026-02-13T01:02", "2026-02-13T08:50"], ["2026-02-13T12:10", "2026-02-13T12:10"],
      ["2026-02-13T01:02", "2026-02-17T08:50"], ["2026-03-05T01:02", "2026-10-17T08:50"]],
    "month": [["", ""], ["2026-02", "2026-10"], ["2001-05", "2035-02"], ["2035-02", "2001-05"]],
    "week": [["", ""], ["2026-W07", "2026-W11"], ["2026-W11", "2026-W07"], ["2001-W07", "2035-W11"]],
  };
  const far = {
    "date": "12026-12-28", "time": "20:58:59.858", "datetime-local": "12026-12-28T20:58:59.858", "month": "12026-02",
    "week": "12026-W28",
  };
  for (const [type, all] of Object.entries(ranges)) {
    await run(`${type}: ranges`, () => all.map(([min, max]) => sizes(["", values[type], far[type]].map((value) =>
      `<input type=${type} min="${min}" max="${max}" value="${value}" style="font-family: digits">`))).join(" | "));
    await run(`${type}: changes by a script`, () => {
      const input = build(`<form><input type=${type}></form>`);
      const sizesThen = [size(input)];
      const then = (change) => {
        change();
        sizesThen.push(size(input));
      };
      then(() => (input.value = values[type]));
      then(() => (input.max = values[type]));
      then(() => (input.min = values[type]));
      then(() => (input.value = far[type]));
      then(() => input.form.reset());
      then(() => (input.step = "0.5"));
      then(() => input.removeAttribute("step"));
      then(() => input.removeAttribute("max"));
      then(() => input.setAttribute("value", far[type]));
      then(() => (input.type = "checkbox"));
      then(() => (input.type = type));
      then(() => (input.style.fontSize = "10px"));
      return sizesThen.join(" ");
    });
  }

  const rules = [
    "::-webkit-calendar-picker-indicator { display: none }",
    "::-webkit-calendar-picker-indicator { width: 50px; height: 60px; padding: 0 }",
    "::-webkit-calendar-picker-indicator { position: absolute }",
    "::-webkit-datetime-edit { padding: 3px 4px }",
    "::-webkit-datetime-edit { width: 300px }",
    "::-webkit-datetime-edit { letter-spacing: 2px }",
    "::-webkit-datetime-edit-fields-wrapper { padding: 5px 0 }",
    "::-webkit-datetime-edit-fields-wrapper { font-size: 40px }",
    "::-webkit-datetime-edit-text { padding: 0 9px }",
    "::-webkit-datetime-edit-year-field { display: none }",
    "::-webkit-inner-spin-button { width: 50px; height: 60px }",
  ];
  await run("the page's rules for the parts", () =>
    rules.map((rule) => `${sizes([`<style>#work input${rule}</style><input type=date>`])}`).join(" "));
  await run("room", () =>
    ["", "width: 80px", "width: 80px; height: 10px", "width: 400px; height: 80px", "overflow: visible; width: 80px"]
      .map((style) => {
        const input = build(`<input type=date style="${style}">`);
        return `${input.clientWidth}x${input.clientHeight} of ${input.scrollWidth}x${input.scrollHeight}`;
      }).join(" "));
  await run("on the line", () =>
    ["", "overflow: visible", "height: 60px", "padding: 9px 0", "vertical-align: top", "display: inline",
      "display: inline-flex", "display: contents", "display: none"]
      .map((style) => {
        const input = build(`<p style="margin: 0; font: 40px/70px even">x
          <input type=date style="font: 20px/20px even; ${style}">x</p>`);
        const [rect, around] = [input.getBoundingClientRect(), work.firstChild.getBoundingClientRect()];
        return `${size(input)}@${number(rect.left)},${number(rect.top)} in ${number(around.height)}`;
      }).join(" | "));
  await run("direction", () =>
    ["<input type=date dir=rtl>", "<input type=date style='direction: rtl'>", "<p dir=rtl><input type=date></p>",
      "<input type=text dir=rtl>", "<p dir=rtl><input type=text></p>"]
      .map((markup) => getComputedStyle(build(markup)).direction).join(" "));
  await run("a font that comes later", async () => {
    const face = new FontFace("late", "url(late.ttf)");
    document.fonts.add(face);
    const input = build("<input type=date style='font-family: late'>");
    size(input);
    await face.load();
    await document.fonts.ready;
    const loaded = size(input);
    document.fonts.delete(face);
    return loaded;
  });
  await run("what a script sees", () => {
    const input = build("<input type=date>");
    const rect = input.getBoundingClientRect();
    const hits = [20, 100, rect.width - 10].map((x) => document.elementFromPoint(x, rect.height / 2) === input);
    return [input.shadowRoot, input.childNodes.length, work.querySelectorAll("*").length, ...hits].join(" ");
  });

  work.textContent = "";
  return JSON.stringify(cases);
})()
