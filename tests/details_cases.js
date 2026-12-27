// The boxes of a details element's summary and content, and the symbols that list markers draw, a summary's triangle
// among them, which tests/test_page_details.py runs in the Page program and compares with what Chrome 157 gave for the
// same script on the same page, in tests/data/details_cases.json. In the page's font each letter is as wide as 0.6 of
// the font size, 12 pixels, and each line as high as that size. The value is the record as JSON, each case's value or
// error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  await document.fonts.load("20px even");
  const record = async (name, f) => {
    work.textContent = "";
    try {
      cases[name] = String(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const build = (html) => {
    work.innerHTML = html;
    return work.querySelector("details");
  };
  const number = (value) => String(Math.round(value * 100) / 100);
  // Where an element is in the details, or "none" for one that has no box or that a closed details hides.
  const place = (element, details) => {
    if (!element.checkVisibility()) {
      return "none";
    }
    const [rect, around] = [element.getBoundingClientRect(), details.getBoundingClientRect()];
    const [left, top] = [rect.left - around.left, rect.top - around.top];
    return `${number(rect.width)}x${number(rect.height)}@${number(left)},${number(top)}`;
  };
  const content = (details, ...names) => {
    const style = getComputedStyle(details, "::details-content");
    return names.map((name) => style.getPropertyValue(name)).join(" ");
  };
  const all = (details) => {
    const inside = Array.from(details.querySelectorAll("*"), (element) => place(element, details)).join(" ");
    return `${place(details, details)} [${inside}] ${content(details, "display", "width", "height")}`;
  };

  // What is in a details.
  const summary = "<summary>ab</summary>";
  const contents = {
    "empty": "",
    "a summary": summary,
    "a summary and a text": `${summary}cd`,
    "a text": "cd",
    "a block": "<p style='margin: 5px 0'>cd</p>",
    "a summary and blocks": `${summary}<p style='margin: 5px 0'>cd</p><p style='margin: 7px'>ef</p>`,
    "a text before the summary": `cd${summary}ef`,
    "a block before the summary": `<div>cd</div>${summary}<div>ef</div>`,
    "two summaries": `${summary}<summary>cd</summary>ef`,
    "a comment": "<!--x-->",
    "a float": `${summary}<div style='float: left; width: 30px; height: 50px'></div>`,
    "a details": `${summary}<details open><summary>cd</summary>ef</details>`,
    "a details without a summary": `${summary}<details open>ef</details>`,
    "a summary that is no child": `<div>${summary}</div>cd`,
  };
  for (const [name, html] of Object.entries(contents)) {
    await record(`${name}, closed`, () => all(build(`<details>${html}</details>`)));
    await record(`${name}, open`, () => all(build(`<details open>${html}</details>`)));
  }

  // The browser's own summary, "Details" after a triangle, which no rule of the page reaches.
  await record("without a summary: as wide as the browser's", () => {
    const details = build("<style>summary { list-style: none; width: 300px }</style>" +
      "<details style='display: inline-block'></details>");
    const seen = [place(details, details)];
    details.open = true;
    seen.push(place(details, details));
    details.style.listStyle = "none";
    seen.push(place(details, details));
    details.innerHTML = "<summary></summary>";
    seen.push(place(details, details));
    details.textContent = "";
    details.open = false;
    seen.push(place(details, details));
    return seen.join(" ");
  });

  // Rules for the content.
  const both = `${summary}<p id=p style='margin: 0'>cd</p>`;
  const rules = {
    "padding": "padding: 5px 7px",
    "a border and a margin": "border: 2px solid; margin: 3px 4px",
    "a size": "width: 200px; height: 30px",
    "a percentage": "width: 50%; height: 50%",
    "a flexible box": "display: flex; justify-content: end",
    "a grid": "display: grid; grid-template-columns: 50px; justify-content: center",
    "inline": "display: inline",
    "inline-block": "display: inline-block",
    "contents": "display: contents",
    "none": "display: none",
    "a position": "position: absolute; right: 10px; top: 5px",
    "a float": "float: right",
    "columns": "columns: 2; column-gap: 0; height: 20px",
    "hidden": "content-visibility: hidden",
    "shown": "content-visibility: visible",
    "a transform": "transform: translate(10px, 20px)",
    "scrolled": "height: 10px; overflow: hidden",
    "vertical": "writing-mode: vertical-rl",
  };
  for (const [name, rule] of Object.entries(rules)) {
    for (const open of ["", " open"]) {
      await record(`content: ${name},${open || " closed"}`, () =>
        all(build(`<style>#d::details-content { ${rule} }</style><details id=d${open}>${both}</details>`)));
    }
  }

  // The style of the element itself.
  const styles = {
    "a flexible box": "display: flex; gap: 10px",
    "a flexible column": "display: flex; flex-direction: column-reverse; height: 100px",
    "a grid": "display: grid; grid-template-columns: 100px 200px",
    "inline": "display: inline",
    "inline-block": "display: inline-block",
    "contents": "display: contents",
    "none": "display: none",
    "columns": "columns: 2; column-gap: 0",
    "a height": "height: 70px",
    "a table": "display: table",
    "right to left": "direction: rtl",
    "vertical": "writing-mode: vertical-lr",
    "a larger font": "font-size: 40px",
  };
  for (const [name, style] of Object.entries(styles)) {
    for (const open of ["", " open"]) {
      await record(`${name},${open || " closed"}`, () =>
        all(build(`<details${open} style="${style}">${both}</details>`)));
    }
  }
  await record("as wide as its content", () =>
    all(build(`<details open style="width: max-content">${both}<div>abcdefgh</div></details>`)));
  await record("as wide as its content, closed", () =>
    all(build(`<details style="width: max-content"><summary style="display: block">ab</summary>abcdefgh</details>`)));

  // What changes.
  await record("opened and closed", () => {
    const details = build(`<details>${both}</details>`);
    const values = [all(details)];
    details.open = true;
    values.push(all(details));
    details.open = false;
    values.push(all(details));
    return values.join("; ");
  });
  await record("a summary comes and goes", () => {
    const details = build("<details open><p style='margin: 0'>ab</p></details>");
    const values = [all(details)];
    const added = details.appendChild(document.createElement("summary"));
    added.style.height = "33px";
    values.push(all(details));
    details.prepend(document.createElement("summary"));
    values.push(all(details));
    added.remove();
    details.firstChild.remove();
    values.push(all(details));
    return values.join("; ");
  });
  await record("what a child inherits", () => {
    const details = build("<style>#d::details-content { color: red; text-indent: 3px }</style>" +
      "<details id=d open>a<summary></summary><summary></summary><p></p></details>");
    const values = [];
    const colors = () => values.push(Array.from(details.children, (child) => getComputedStyle(child).color).join(" "));
    colors();
    details.firstElementChild.remove();
    colors();
    details.prepend(document.createElement("summary"));
    colors();
    details.style.color = "lime";
    colors();
    return values.join("; ");
  });
  await record("moved to a frame and back", () => {
    const details = build("<details open><summary style='display: block; height: 11px'></summary>" +
      "<p style='margin: 0; height: 12px'></p></details>");
    const frame = work.appendChild(document.createElement("iframe"));
    frame.contentDocument.body.append(details);
    const height = number(details.getBoundingClientRect().height);
    work.append(details);
    return `${height}; ${all(details)}`;
  });
  await record("a copy", () => {
    const details = build(`<details open>${both}</details>`);
    return all(work.appendChild(details.cloneNode(true)));
  });
  await record("no document", () => {
    const details = document.createElement("details");
    details.open = true;
    return `[${content(details, "display", "width", "height", "content-visibility")}]`;
  });
  await record("read before any layout", () => {
    const details = document.createElement("details");
    work.append(details);
    return content(details, "display", "content-visibility", "height");
  });

  // Containers.
  const queried = `<style>#d::details-content { container-type: size; width: 200px; height: 90px }
    #p { width: 50cqw; height: 50cqh } @container (width = 200px) { #p { margin-left: 5px !important } }
    @container (height > 100px) { #p { margin-top: 5px !important } }</style>`;
  await record("the content as a container", () => all(build(`${queried}<details id=d open>${both}</details>`)));
  await record("the content as a container, opened later", () => {
    const details = build(`${queried}<details id=d>${both}</details>`);
    const before = all(details);
    details.open = true;
    return `${before}; ${all(details)}`;
  });

  // What a script finds.
  await record("elements at points", () => {
    const found = [];
    for (const html of [both, "<p id=p style='margin: 0'>cd</p>"]) {
      for (const open of ["", " open"]) {
        const details = build(`<details id=d${open}>${html}</details>`);
        const { left, top } = details.getBoundingClientRect();
        for (const y of [10, 30]) {
          const element = document.elementFromPoint(left + 5, top + y);
          found.push(element.id || element.localName);
        }
      }
    }
    return found.join(" ");
  });
  await record("carets at points", () => {
    const found = [];
    for (const html of [both, "<p id=p style='margin: 0'>cd</p>"]) {
      const details = build(`<details id=d open>${html}</details>`);
      const { left, top } = details.getBoundingClientRect();
      for (const y of [10, 30]) {
        const { offsetNode, offset } = document.caretPositionFromPoint(left + 300, top + y);
        found.push(`${offsetNode.id || offsetNode.nodeName} ${offset}`);
      }
    }
    return found.join(", ");
  });
  await record("texts", () => {
    const found = [];
    for (const html of [both, "cd", `ef${both}`]) {
      for (const open of ["", " open"]) {
        const details = build(`<div>x<details${open}>${html}</details>y</div>`);
        getSelection().selectAllChildren(work);
        found.push(details.innerText, work.innerText, getSelection().toString());
      }
    }
    getSelection().removeAllRanges();
    return JSON.stringify(found);
  });
  await record("the parent of the positions in it", () => {
    const details = build("<style>#d::details-content { position: relative; left: 10px; padding: 5px }</style>" +
      `<details id=d open>${both}</details>`);
    const p = details.lastChild;
    return `${p.offsetParent.id || p.offsetParent.localName} ${p.offsetLeft} ${p.offsetTop}`;
  });
  await record("a transition of the content", async () => {
    const details = build("<style>#d::details-content { height: 0; transition: height 100000s linear }" +
      `#d[open]::details-content { height: 100px }</style><details id=d>${both}</details>`);
    const found = [content(details, "height")];
    // It runs so slowly that the height stays 0px. Whatever hears of it does so in the time of some frames.
    const heard = [];
    const hear = (event) => heard.push(`${event.target.localName} ${event.propertyName} [${event.pseudoElement}]`);
    details.addEventListener("transitionrun", hear);
    document.addEventListener("transitionrun", hear, true);
    details.open = true;
    found.push(content(details, "height"));
    found.push(document.getAnimations().length, details.getAnimations({ subtree: true }).length);
    for (let i = 0; i < 4; i++) {
      await new Promise(requestAnimationFrame);
    }
    document.removeEventListener("transitionrun", hear, true);
    found.push(heard.join(" and ") || "no event");
    found.push(content(details, "height"), details.offsetHeight);
    return found.join(", ");
  });
  await record("an animation of the content", () => {
    const details = build(`<details open>${both}</details>`);
    const animation = details.animate({ height: ["0px", "100px"] },
      { duration: 1000, pseudoElement: "::details-content" });
    animation.pause();
    animation.currentTime = 500;
    const { target, pseudoElement } = animation.effect;
    return `${target.localName} ${pseudoElement} ${content(details, "height")} ${details.offsetHeight}`;
  });

  // Symbols. Where an item's text is in the item, how large the item is around its content, and which pixels before and
  // after it are the item's too, which are those of a marker outside of it.
  const SHEET = `<style>
    @counter-style triangle { system: extends disclosure-closed; suffix: "xx" }
    @counter-style twice { system: extends triangle; suffix: "" }
    @counter-style padded { system: extends disclosure-open; pad: 3 "a" }
    @counter-style unseen { system: extends disclosure-open; pad: 3 "\\200B" }
    ul { margin: 0; padding: 0 60px; list-style-type: inherit }
    li { width: max-content }
  </style>`;
  const textIn = (element) => {
    const range = document.createRange();
    range.selectNodeContents(element);
    return range.getBoundingClientRect();
  };
  const measure = (item) => {
    const [box, text] = [item.getBoundingClientRect(), textIn(item.lastChild)];
    const found = [];
    for (const from of [box.left - 50, box.right]) {
      const hits = [];
      for (let x = from + 0.5; x < from + 50; x++) {
        if (document.elementFromPoint(x, box.top + 1) === item) {
          hits.push(Math.floor(x - box.left));
        }
      }
      found.push(hits.length ? `${hits[0]}..${hits.at(-1)}` : "none");
    }
    const at = `${number(text.left - box.left)},${number(text.top - box.top)}`;
    return `${at} in ${number(box.width)}x${number(box.height)}, ${found.join(" ")}`;
  };
  const item = (style, html = "ab") => {
    work.innerHTML = `${SHEET}<ul style="${style}"><li>${html}</li></ul>`;
    return work.querySelector("li");
  };
  const types = ["disc", "circle", "square", "disclosure-open", "disclosure-closed", "triangle", "twice"];
  const settings = {
    "": "",
    ", 33 pixels": "font-size: 33px",
    ", 9 pixels": "font-size: 9px",
    ", no font size": "font-size: 0",
    ", right to left": "direction: rtl",
    ", vertical": "writing-mode: vertical-rl",
    ", zoomed": "zoom: 1.5",
    ", spaced": "letter-spacing: 5px; word-spacing: 3px",
    ", indented": "text-indent: 10px",
  };
  for (const [name, style] of Object.entries(settings)) {
    for (const position of ["outside", "inside"]) {
      await record(`symbols ${position}${name}`, () =>
        types.map((type) => measure(item(`list-style: ${type} ${position}; ${style}`))).join("; "));
    }
  }
  await record("symbols of inline items", () =>
    types.map((type) => {
      const element = item(`list-style: ${type}`, `<i style="display: inline list-item; font-style: normal">cd</i>`);
      const [box, text] = [element.getBoundingClientRect(), textIn(element.firstChild.lastChild)];
      return `${number(text.left - box.left)} ${number(box.width)}`;
    }).join("; "));
  await record("items without a text", () =>
    types.map((type) => ["ltr", "rtl"].map((direction) => {
      const box = item(`list-style: ${type} inside; direction: ${direction}`, "").getBoundingClientRect();
      return `${number(box.width)}x${number(box.height)}`;
    }).join(" ")).join("; "));
  await record("items as narrow as they can be", () =>
    types.map((type) => {
      const element = item(`list-style: ${type} inside`, "ab cd");
      element.style.width = "min-content";
      return measure(element);
    }).join("; "));
  await record("symbols in lines of the font's height", () =>
    types.map((type) => measure(item(`list-style: ${type} inside; line-height: normal`))).join("; "));
  await record("the style of a symbol's box", () =>
    types.flatMap((type) => ["outside", "inside"].map((position) => {
      const style = getComputedStyle(item(`list-style: ${type} ${position}`), "::marker");
      return `${style.width} ${style.marginLeft} ${style.marginRight}`;
    })).join("; "));
  await record("a list that changes its symbol", () => {
    const element = item("list-style: 'x ' inside");
    const values = [measure(element)];
    for (const type of [...types, "'x'", "disc", "none"]) {
      element.parentNode.style.listStyleType = type;
      values.push(measure(element));
    }
    element.parentNode.style.listStyleType = "square";
    element.style.fontSize = "40px";
    values.push(measure(element));
    element.parentNode.style.listStylePosition = "outside";
    values.push(measure(element));
    return values.join("; ");
  });
  await record("a summary's triangle", () => {
    const values = [];
    for (const html of ["<summary>ab</summary>cd", "cd"]) {
      for (const style of ["", "direction: rtl", "font-size: 40px", "zoom: 2"]) {
        const details = build(`<details open style="width: max-content; ${style}">${html}</details>`);
        values.push(place(details, details));
        const child = details.querySelector("summary");
        if (child) {
          values.push(number(textIn(child).left - details.getBoundingClientRect().left));
        }
      }
    }
    return values.join("; ");
  });
  const counted = {
    "one": "counter(c, disclosure-open)",
    "one with a text around it": "'a' counter(c, disclosure-closed) 'b'",
    "several": "counters(c, '-', disclosure-open)",
    "several without a separator": "counters(c, '', triangle)",
    "several with a long separator": "counters(c, 'abc', twice)",
    "one that is padded": "counter(c, padded)",
    "one that is padded with nothing to see": "counter(c, unseen)",
  };
  for (const [name, value] of Object.entries(counted)) {
    await record(`triangles of counters: ${name}`, () => {
      work.innerHTML = `${SHEET}<style>.c { counter-reset: c 1 } #c::before { content: ${value} }</style>
        <div class=c><div class=c><div class=c><b id=c style="display: inline-block; font-weight: 400"></b></div></div>
        </div>`;
      const { width, height } = work.querySelector("#c").getBoundingClientRect();
      return `${number(width)}x${number(height)}`;
    });
  }

  // An outside marker with a content of its own ends where the item starts, whatever is in it.
  for (const [name, value] of Object.entries({
    "a triangle": "counter(list-item, disclosure-open)",
    "a triangle and a text": "counter(list-item, disclosure-closed) 'cd'",
    "a text and a triangle": "'cd' counter(list-item, disclosure-closed)",
    "a text": "'cde'",
  })) {
    await record(`markers of their own content: ${name}`, () =>
      ["disc", "disclosure-open", "decimal"].flatMap((type) => ["ltr", "rtl"].map((direction) => {
        work.innerHTML = `${SHEET}<style>li::marker { content: ${value} }</style>
          <ul style="list-style: ${type}; direction: ${direction}"><li>ab</li></ul>`;
        return measure(work.querySelector("li"));
      })).join("; "));
  }

  work.textContent = "";
  return JSON.stringify(cases);
})()
