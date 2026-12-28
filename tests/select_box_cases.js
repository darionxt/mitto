// The boxes of selects, their options and their groups, which tests/test_page_select_boxes.py runs in the Page program
// and compares with what Chrome 157 gave for the same script on the same page, in tests/data/select_box_cases.json. In
// the page's font each letter is as wide as 0.6 of the font size, 12 pixels, and each line as high as that size. The
// value is the record as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  await document.fonts.load("20px even");
  const run = (name, f) => {
    work.textContent = "";
    try {
      cases[name] = String(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  // The same for a case that waits for what the select hears of its options later.
  const runLater = async (name, f) => {
    let value;
    try {
      value = await f();
    } catch (e) {
      value = "threw " + e.name + ": " + e.message;
    }
    run(name, () => value);
  };
  const build = (html) => {
    work.innerHTML = html;
    return work.querySelector("select");
  };
  const number = (value) => String(Math.round(value * 100) / 100);
  const size = (element) => {
    const rect = element.getBoundingClientRect();
    return `${number(rect.width)}x${number(rect.height)}`;
  };
  // Where an element is in the select, or "none" without a box.
  const place = (element, select) => {
    if (!element.getClientRects().length) {
      return "none";
    }
    const [rect, around] = [element.getBoundingClientRect(), select.getBoundingClientRect()];
    return `${size(element)}@${number(rect.left - around.left)},${number(rect.top - around.top)}`;
  };
  const inside = (select) =>
    Array.from(select.querySelectorAll("*"), (element) => place(element, select)).join(" ");
  const room = (e) => `${e.clientWidth}x${e.clientHeight} of ${e.scrollWidth}x${e.scrollHeight}`;
  const all = (select) => `${size(select)} ${room(select)} [${inside(select)}]`;
  const options = (...texts) => texts.map((text) => `<option>${text}`).join("");
  const five = options("ab", "abcdef", "c", "d", "e");

  const selects = {
    "empty": "<select></select>",
    "one option": `<select>${options("ab")}</select>`,
    "two options": `<select>${options("ab", "abcdef")}</select>`,
    "groups": `<select><optgroup label=abcdefgh>${options("ab", "abc")}</optgroup></select>`,
    "size 1": `<select size=1>${options("ab")}</select>`,
    "size 4": `<select size=4>${options("ab", "abcdef")}</select>`,
    "size 4, many options": `<select size=4>${options(..."abcdefgh")}</select>`,
    "multiple": `<select multiple>${options("ab", "abcdef")}</select>`,
    "multiple, size 1": `<select multiple size=1>${options("ab", "abcdef")}</select>`,
    "size 6, groups":
      `<select size=6><optgroup label=abcdefgh>${options("ab", "abc")}</optgroup>${options("d")}</select>`,
    "size 4, empty": "<select size=4></select>",
    "disabled": `<select disabled>${options("ab")}</select>`,
    "a label": "<select><option label=abcdefghi>ab</select>",
    "a label in a list": "<select size=2><option label=abcdefghi>ab<option label=''>abc</select>",
    "hidden options": "<select><option>ab<option hidden>abcdefghi<option style='display: none'>abcdefghijk</select>",
    "hidden options in a list":
      "<select size=4><option>ab<option hidden>abcdefghi<option style='display: none'>abcdefghijk</select>",
    "separators": `<select>${options("ab")}<hr>${options("cd")}</select>`,
    "separators in a list": `<select size=4>${options("ab")}<hr>${options("cd")}</select>`,
    "spaces": "<select><option>  a   b  </select>",
    "a group in a group":
      "<select size=4><optgroup label=a><optgroup label=abcdef><option>abc</optgroup></optgroup></select>",
    "a group without a label": "<select size=4><optgroup><option>abc</optgroup></select>",
    "a group with a legend":
      "<select size=4><optgroup label=abcdef><legend>abcdefghi</legend><option>abc</optgroup></select>",
    "a hidden group": "<select size=4><optgroup label=abcdef hidden><option>abcdefgh</optgroup><option>a</select>",
    "other elements in a list": "<select size=4><div>abcdefgh<option>ab</div><span><option>cd</span></select>",
    "elements in an option": "<select size=4><option><b>ab</b><i style='display: none'>cd</i></select>",
  };
  for (const [name, markup] of Object.entries(selects)) {
    run(`select: ${name}`, () =>
      ["10px", "13.3333px", "20px", "33px"].map((px) => {
        const select = build(markup);
        select.style.font = `${px} even`;
        return all(select);
      }).join(" | "));
  }

  const kinds = ["", "size=4", "multiple size=2"];
  for (const look of [
    "appearance: none", "appearance: textfield", "appearance: button", "appearance: listbox", "appearance: base-select",
    "padding: 5px 9px", "padding: 0; border: 0", "border: 4px solid", "width: 80px", "height: 50px",
    "line-height: 40px", "writing-mode: vertical-rl", "writing-mode: vertical-lr", "writing-mode: sideways-lr",
    "direction: rtl", "field-sizing: content", "field-sizing: content; appearance: base-select",
    "field-sizing: content; appearance: none", "box-sizing: content-box; width: 100px", "display: block",
    "display: inline", "display: flex", "display: grid", "display: contents", "display: none", "float: left",
    "position: absolute", "width: min-content", "width: max-content", "width: 50%", "width: 100%", "min-width: 200px",
    "max-width: 40px", "min-height: 130px", "max-height: 15px", "aspect-ratio: 2", "zoom: 1.5", "zoom: .5",
    "scrollbar-width: none", "overflow: hidden", "overflow: visible", "text-indent: 20px", "letter-spacing: 3px",
    "word-spacing: 9px", "border-radius: 6px", "background: red", "contain: size", "contain: inline-size",
    "contain: size; contain-intrinsic-size: 30px 40px",
    "white-space: normal; width: 60px",
  ]) {
    run(`look: ${look}`, () =>
      kinds.map((attributes) => {
        const select = build(`<select ${attributes} style="${look}">${five}</select>`);
        return all(select);
      }).join(" | "));
  }

  run("look: content-visibility: hidden", () =>
    kinds.map((attributes) => {
      const select = build(`<select ${attributes} style="content-visibility: hidden">${five}</select>`);
      return `${size(select)} ${room(select)}`;
    }).join(" | "));
  for (const display of ["block", "flex", "grid", "inline", "inline-flex", "inline-grid", "table"]) {
    run(`options and groups with display: ${display}`, () =>
      ["", "<select>", "<select size=4>", `<select size=4 style="appearance: base-select">`].map((select) => {
        work.innerHTML =
          `${select}<option>ab<option label=abcd>c</option><optgroup label=abcdef><option>abc</optgroup>`;
        const elements = Array.from(work.querySelectorAll("option, optgroup"));
        for (const element of elements) {
          element.style.display = display;
        }
        return elements.map((element) => place(element, work)).join(" ");
      }).join(" | "));
  }

  for (const around of [
    "display: flex", "display: flex; height: 100px", "display: flex; flex-direction: column", "display: grid",
    "width: min-content", "display: table", "display: flex; width: 20px", "columns: 2", "writing-mode: vertical-rl",
    "position: relative; width: 300px; height: 40px",
  ]) {
    run(`in a box: ${around}`, () =>
      kinds.map((attributes) => size(build(`<div style="${around}"><select ${attributes}>${five}</select></div>`))));
  }
  run("in a box: a percentage in one as narrow as can be", () =>
    kinds.map((attributes) => {
      const select = build(`<div style="width: min-content">a<select style="width: 100%" ${attributes}>${five}</div>`);
      return `${size(select)} in ${size(work.firstChild)}`;
    }));

  // Beside a text, whose top shows where the select's baseline is.
  for (const style of ["", "height: 60px", "appearance: none", "appearance: base-select", "margin: 7px 0 9px"]) {
    run(`baselines: ${style || "as they are"}`, () =>
      kinds.map((attributes) => {
        const select = build(`<div><span>a</span><select ${attributes} style="${style}">${five}</select></div>`);
        const line = work.firstChild;
        return `${place(select, line)} ${place(line.firstChild, line)} ${size(line)}`;
      }).join("; "));
  }

  // What the sizes go by as the select changes.
  const steps = (markup, ...changes) => {
    const select = build(markup);
    const seen = [size(select)];
    for (const change of changes) {
      change(select);
      seen.push(size(select));
    }
    return seen.join(" ");
  };
  const two = `<select>${options("ab", "abcd")}</select>`;
  run("change: another option is chosen", () =>
    steps(two, (s) => (s.selectedIndex = 1), (s) => (s.selectedIndex = -1)));
  run("change: an option comes and goes", () =>
    steps(two, (s) => s.add(new Option("abcdefg")), (s) => s.remove(2), (s) => s.remove(1), (s) => (s.length = 0)));
  // It goes on saying "2 selected" when a chosen one goes, until another choice.
  run("change: the options of a drop-down that takes several", () =>
    steps("<select multiple size=1 style='field-sizing: content'><option selected>abcdefghijklmnop<option selected>b" +
      "<option>c</select>", (s) => s.options[1].remove(), (s) => (s.options[1].selected = true),
    (s) => (s.options[1].selected = false), (s) => (s.length = 0)));
  run("change: the text of the chosen option", () => steps(two, (s) => (s.options[0].text = "abcdefgh")));
  run("change: the text of another option", () =>
    steps(two, (s) => (s.options[1].text = "abcdefgh"), (s) => (s.style.color = "red"),
      (s) => (s.style.padding = "1px"), (s) => s.append("x"), (s) => s.append(document.createElement("option"))));
  run("change: the label of an option", () =>
    steps(two, (s) => (s.options[0].label = "abcdefgh"), (s) => (s.options[1].label = "abcdefghij"),
      (s) => s.append(document.createElement("option"))));
  run("change: an option into a group", () =>
    steps(two, (s) => {
      const group = document.createElement("optgroup");
      s.append(group);
      group.append(s.options[1]);
    }));
  run("change: the text of an option in a list", () =>
    steps(`<select size=2>${options("ab", "abcd")}</select>`, (s) => (s.options[1].text = "abcdefgh"),
      (s) => (s.options[0].label = "abcdefghij"), (s) => s.options[0].removeAttribute("label")));
  run("change: the label of a group", () =>
    steps(`<select size=4><optgroup label=abcd>${options("a")}</optgroup></select>`,
      (s) => (s.firstChild.label = "abcdefgh"), (s) => s.firstChild.removeAttribute("label"),
      (s) => s.firstChild.prepend(document.createElement("legend")),
      (s) => s.firstChild.firstChild.append("abcdefghij"), (s) => s.firstChild.firstChild.remove()));
  run("change: how many rows", () =>
    steps(two, (s) => (s.size = 3), (s) => (s.size = 5), (s) => (s.size = 1), (s) => (s.multiple = true),
      (s) => (s.size = 0), (s) => (s.multiple = false)));
  run("change: the font", () =>
    steps(two, (s) => (s.style.fontSize = "10px"), (s) => (s.style.fontSize = ""),
      () => (work.style.fontSize = "30px"), () => (work.style.fontSize = "")));
  run("change: the look", () =>
    steps(two, (s) => (s.style.appearance = "base-select"), (s) => (s.style.appearance = "none"),
      (s) => (s.style.appearance = "")));
  run("change: the look of a list", () =>
    steps(`<select size=3>${options("ab", "abcd")}</select>`, (s) => (s.style.appearance = "base-select"),
      (s) => (s.style.appearance = "none"), (s) => (s.style.appearance = "")));
  run("change: a higher option", () =>
    steps(`<select size=3>${options("ab", "abcd")}</select>`, (s) => (s.options[1].style.fontSize = "40px"),
      (s) => (s.options[1].style.padding = "10px"), (s) => (s.options[0].style.height = "7px"),
      (s) => s.options[1].remove(), (s) => (s.options[0].style.minHeight = "0")));
  run("change: moved to another place", () => {
    const select = build(two);
    const seen = [all(select)];
    const list = document.createElement("div");
    work.append(list);
    list.append(select);
    seen.push(all(select));
    select.size = 2;
    seen.push(all(select));
    list.remove();
    work.append(list);
    seen.push(all(select));
    seen.push(all(work.appendChild(select.cloneNode(true))));
    return seen.join(" | ");
  });
  run("change: into another document and back", () => {
    const select = build(`<select size=2>${options("ab", "abcd")}</select>`);
    const seen = [all(select)];
    const other = document.implementation.createHTMLDocument("");
    other.body.append(select);
    select.options[0].text = "abcdefg";
    seen.push(size(select));
    work.append(select);
    seen.push(all(select));
    return seen.join(" | ");
  });

  // The look that only CSS gives a select.
  const base = "appearance: base-select";
  const styled = (style, markup) => all(build(`<style>#work select { ${base}; ${style} }</style>${markup}`));
  run("base: a button", () => styled("", `<select><button>abcdefgh</button>${five}</select>`));
  run("base: a button with elements", () =>
    styled("", `<select><button><b>ab</b><div>abcdefgh</div></button>${five}</select>`));
  run("base: the chosen option's content", () =>
    styled("", "<select><button><selectedcontent></selectedcontent></button><option>ab<b>cd</b><option>e</select>"));
  run("base: a button that isn't first", () =>
    styled("", `<select><div></div><button>abcdefgh</button>${five}</select>`));
  run("base: a button in a list", () => styled("", `<select size=3><button>abcdefgh</button>${five}</select>`));
  run("base: other elements", () => styled("", "<select><div>abcdefgh<option>ab</div>text</select>"));
  run("base: groups in a list", () =>
    styled("", `<select size=6><optgroup label=abcdefgh>${options("ab", "abc")}</optgroup>${options("d")}</select>`));
  run("base: a legend in a list", () =>
    styled("", "<select size=6><optgroup label=abc><legend>abcdefgh</legend><option>ab</optgroup></select>"));
  run("base: elements in an option", () =>
    styled("", "<select size=3><option><b>ab</b><p>cd</p><option label=abcdefg><b>ab</b></select>"));
  run("base: a separator in a list", () => styled("", `<select size=3>${options("ab")}<hr>${options("cd")}</select>`));
  run("base: other sizes", () =>
    ["font-size: 40px", "font-size: 5px", "padding: 0; border: 0", "width: 200px", "gap: 40px", "display: block",
      "display: grid", "writing-mode: vertical-rl", "direction: rtl"]
      .map((style) => styled(style, `<select>${five}</select>`)).join(" | "));
  const ruled = (rules) => all(build(`<style>${rules}</style><select>${five}</select>`));
  run("base: without the picker's icon", () =>
    ruled(`#work select { ${base} } #work select::picker-icon { display: none }`));
  run("base: other pseudo-elements", () =>
    ["", base].map((style) => ruled(`#work select { ${style} } #work select::before { content: "abc" }`)).join(" | "));
  run("base: a button that comes and goes", () => {
    const select = build(`<select style="${base}">${five}</select>`);
    const seen = [size(select)];
    const button = document.createElement("button");
    button.textContent = "abcdefgh";
    select.prepend(button);
    seen.push(all(select));
    select.prepend(document.createElement("div"));
    seen.push(all(select));
    select.firstChild.remove();
    seen.push(all(select));
    button.remove();
    seen.push(all(select));
    return seen.join(" | ");
  });

  run("base: a button as a list becomes a drop-down", () => {
    const select = build(`<select size=3 style="${base}"><button>abcdefgh</button>${five}</select>`);
    return [3, 1, 4, 1].map((rows) => {
      select.size = rows;
      return all(select);
    }).join(" | ");
  });
  run("base: a picker that a rule shows", () => {
    const rules = `#work select { ${base} } #work select::picker(select) { display: block; position: static }`;
    const options = "<option>ab<option label=abcdefgh>c<optgroup label=abcd><option>c<option label=ab>cdefg</optgroup>";
    return ["", "multiple size=1", "size=5"].map((attributes) =>
      all(build(`<style>${rules}</style><select ${attributes}>${options}</select>`))).join(" | ");
  });
  run("base: the order of animations", () => {
    const parts = ["::picker-icon", "::after", "::backdrop", "::before"].map((part) =>
      `#work select${part} { content: "a"; animation: ${part === "::backdrop" ? "one 9s, two 9s" : "one 9s"} }`);
    const select = build(`<style>@keyframes one { to { opacity: 0 } } @keyframes two { to { opacity: .5 } }
      #work select { ${base} } ${parts.join(" ")}</style><select popover=manual>${five}</select>`);
    const seen = () => select.getAnimations({ subtree: true })
      .map((animation) => `${animation.effect.pseudoElement} ${animation.animationName}`).join(", ");
    const values = [seen()];
    select.showPopover();
    values.push(seen());
    select.hidePopover();
    return values.join(" | ");
  });
  run("a closed drop-down: animations and styles", () => {
    const animated = ["option", "optgroup", "option::before", "optgroup[hidden] option", "i", "div"]
      .map((selector) => `#work ${selector} { animation: one 9s }`);
    return ["", "multiple size=1", `style="${base}"`, "size=4", "style='display: none'"].map((attributes) => {
      const select = build(`<style>@keyframes one { to { opacity: 0 } } ${animated.join(" ")}
        #work option::before { content: "a" } #work select::picker(select) { ${base} }</style><select ${attributes}>
        <option>ab<i>e</i><optgroup label=ab><option>c</optgroup><optgroup hidden label=ab><option>d</optgroup>
        <div>f</div></select>`);
      const names = select.getAnimations({ subtree: true })
        .map(({ effect }) => `${effect.target.localName}${effect.pseudoElement ?? ""}`).sort().join(", ");
      const option = select.options[1];
      const style = getComputedStyle(option);
      const inside = getComputedStyle(select.querySelector("i")).display;
      return `${names} [${style.width} ${style.height} ${style.display} ${inside}] ${option.checkVisibility()}`;
    }).join(" | ");
  });
  run("a legend that goes and comes back", () => {
    const select = build("<select size=5><optgroup label=abcd><legend>abcdef</legend><option>ab</optgroup></select>");
    const legend = select.querySelector("legend");
    const seen = [all(select)];
    for (let i = 0; i < 2; ++i) {
      legend.remove();
      seen.push(all(select));
      select.firstChild.prepend(legend);
      seen.push(all(select));
    }
    return seen.join(" | ");
  });

  // What a script asks of the boxes.
  run("scrolling", () => {
    const select = build(`<select size=3>${options(..."abcdefgh")}</select>`);
    const seen = [select.scrollTop, room(select)];
    select.scrollTop = 30;
    seen.push(select.scrollTop, place(select.options[2], select));
    select.scrollTo(0, 1000);
    seen.push(select.scrollTop, place(select.options[7], select));
    select.scrollTop = 0;
    select.options[5].scrollIntoView({ block: "nearest" });
    seen.push(select.scrollTop, place(select.options[5], select));
    return seen.join(" ");
  });
  run("what a point hits", () => {
    const name = (element) => (element ? element.localName + (element.id ? `#${element.id}` : "") : "null");
    const at = (markup) => {
      const select = build(markup);
      const rect = select.getBoundingClientRect();
      return [5, 30, 55].map((y) => name(document.elementFromPoint(rect.left + 5, rect.top + y))).join(" ");
    };
    return [
      at(`<select style="height: 70px">${five}</select>`),
      at("<select size=3><option id=a>a<option id=b><b>b</b><option id=c>c</select>"),
      at("<select size=3><optgroup id=a label=a><option id=b>b</optgroup><option id=c>c</select>"),
      at(`<select style="height: 70px; ${base}"><button><b>abc</b></button>${five}</select>`),
    ].join("; ");
  });
  run("offsets of options", () =>
    ["", "size=4"].map((attributes) => {
      const select = build(`<select ${attributes}><optgroup label=a><option>ab</optgroup><option>c</select>`);
      return Array.from(select.querySelectorAll("*"), (element) => {
        const parent = element.offsetParent;
        return `${parent && parent.localName} ${element.offsetLeft},${element.offsetTop} ` +
          `${element.offsetWidth}x${element.offsetHeight} ${element.clientWidth}x${element.clientHeight}`;
      }).join("; ");
    }).join(" | "));
  run("sizes in styles", () =>
    ["", "size=4", `style="${base}"`, `size=4 style="${base}"`].map((attributes) => {
      const select = build(`<select ${attributes}><optgroup label=a><option>ab</optgroup><option>c</select>`);
      return [select, ...select.querySelectorAll("*")].map((element) => {
        const style = getComputedStyle(element);
        return `${style.width} ${style.height} ${style.display}`;
      }).join("; ");
    }).join(" | "));
  run("the picker's style", () =>
    ["", "size=4", `style="${base}"`].map((attributes) => {
      const style = getComputedStyle(build(`<select ${attributes}>${five}</select>`), "::picker(select)");
      return `${style.display} ${style.width} ${style.height} ${style.position}`;
    }).join(" | "));
  run("whether they are rendered", () =>
    ["", "size=4"].map((attributes) => {
      const select = build(`<select ${attributes}><optgroup label=a><option>ab</optgroup><option hidden>c</select>`);
      return [select, ...select.querySelectorAll("*")].map((element) => element.checkVisibility()).join(" ");
    }).join(" | "));
  run("texts", () =>
    ["", "size=4"].map((attributes) => {
      const select = build(`a<select ${attributes}><optgroup label=group><option>ab<option label=label>cd</optgroup>` +
        "<option hidden>e</select>b");
      return JSON.stringify([work.innerText, select.innerText, select.textContent, select.childNodes.length,
        ...Array.from(select.options, (option) => option.innerText)]);
    }).join(" | "));
  run("selections", () =>
    ["", "size=4"].map((attributes) => {
      build(`<p>before</p><select ${attributes}>${options("ab", "cd")}</select><p>after</p>`);
      getSelection().selectAllChildren(work);
      const text = getSelection().toString();
      getSelection().removeAllRanges();
      return JSON.stringify(text);
    }).join(" | "));
  run("ranges in options", () =>
    ["", "size=4"].map((attributes) => {
      const select = build(`<select ${attributes}>${options("ab", "cdef")}</select>`);
      const range = document.createRange();
      range.selectNodeContents(select.options[1]);
      return `${range.getClientRects().length} ${size(range)} "${range}"`;
    }).join(" | "));
  run("white space in a group's label", () =>
    ["ab cd", "  ab\n \tcd ", "\u2003ab\u2003\u2003cd\u2003", "\vab\vcd"].map((label) => {
      const select = build("<select size=4><optgroup><option>a</optgroup></select>");
      select.firstChild.label = label;
      return size(select);
    }).join(" "));
  // The text of an element in an option, before and after what decides who listens to it.
  const changes = async (markup, ...steps) => {
    const select = build(markup);
    const sizes = [size(select)];
    for (const step of steps) {
      step(select);
      // Chrome renews the label a task after the styles that call for it.
      size(select);
      await new Promise((resolve) => setTimeout(resolve, 10));
      sizes.push(size(select));
    }
    return sizes.join(" ");
  };
  const write = (text) => (select) => (select.querySelector("b").firstChild.data = text);
  const bold = "<option><b>ab</b></option>";
  await runLater("text in an option", () => changes(`<select>${bold}</select>`, write("abcd"), write("a")));
  await runLater("text in an option of a list", () =>
    changes(`<select size=4>${bold}</select>`, write("abcd"), write("a")));
  // Chrome listens to an option that comes into a list with its element only once the option is chosen or the list
  // looks otherwise. Its label keeps the old text until then.
  const list = "<select size=4><option>a</select>";
  const bring = (select) => {
    const option = document.createElement("option");
    option.innerHTML = "<b>ab</b>";
    select.append(option);
  };
  const choose = (select) => (select.options[1].selected = true);
  const look = (appearance) => (select) => (select.style.appearance = appearance);
  for (const [name, ...steps] of [
    ["came into a list with its element", bring, write("abcd"), write("a")],
    ["came into a list with its element and is written to at once",
      (select) => { bring(select); write("abcd")(select); }, write("a")],
    ["came into a list with its element, then chosen", bring, write("abcd"), choose, write("abcdef")],
    ["came into a list with its element, chosen at once",
      (select) => { bring(select); choose(select); }, write("abcd")],
    ["came into a list with its element, then of a base select for a while",
      bring, write("abcd"), look("base-select"), look(""), write("abcdef")],
    ["was parsed into a list with its element",
      (select) => (select.innerHTML = "<option>a<option><b>ab</b>"), write("abcd"), write("a")],
    ["got its element in a list",
      (select) => {
        const option = document.createElement("option");
        select.append(option);
        option.innerHTML = "<b>ab</b>";
      },
      write("abcd"), write("a")],
  ]) {
    await runLater(`text in an option that ${name}`, () => changes(list, ...steps));
  }
  for (const [name, base] of [["", ""], [" of a base select", "appearance: base-select"]]) {
    await runLater(`text in an option${name}, behind a button and without it`, () =>
      changes(`<select style="${base}"><button>abc</button>${bold}</select>`, write("abcd"),
        (select) => select.prepend(document.createElement("div")), write("abcdef"),
        (select) => select.firstChild.remove(), write("a")));
  }
  for (const hidden of ["the list", "what it is in"]) {
    await runLater(`text in an option of a list whose style was asked for while ${hidden} was hidden`, () =>
      changes(`<div style="display: none"><select size=4>${bold}</select></div>`,
        (select) => {
          if (hidden === "the list") {
            select.style.display = "none";
            select.parentNode.style.display = "";
          }
          getComputedStyle(select).color;
        },
        (select) => { select.style.display = select.parentNode.style.display = ""; }, write("abcd")));
  }
  // Whether an iterator of XPath goes on after a change, which ends it as each change of the document does.
  const goesOn = (markup, change) => {
    const select = build(markup);
    const nodes = document.evaluate("//option", document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE);
    nodes.iterateNext();
    change(select);
    try {
      nodes.iterateNext();
      return "on";
    } catch (e) {
      return e.name;
    }
  };
  for (const [name, change] of Object.entries({
    "nothing": () => {},
    "its style": (select) => getComputedStyle(select).color,
    "its style and size": (select) => `${getComputedStyle(select).color} ${size(select)}`,
    "its picker's style": (select) => getComputedStyle(select, "::picker(select)").color,
    "another value": (select) => (select.value = "cd"),
    "another value, then the size": (select) => { select.value = "cd"; size(select); },
    "the same value": (select) => (select.value = "ab"),
    "no value": (select) => (select.selectedIndex = -1),
    "an option selected": (select) => (select.options[1].selected = true),
    "a reset": (select) => select.form.reset(),
    "a label": (select) => (select.options[0].label = "abc"),
    "disabled": (select) => (select.disabled = true),
  })) {
    run(`an iterator after ${name}`, () =>
      ["", "size=4", "multiple"].map((attributes) =>
        goesOn(`<form><select ${attributes}>${options("ab", "cd")}</select></form>`, change)).join(" "));
  }
  // Which texts have a page's font fetched: the face is for the letter z alone.
  let faces = 0;
  const fetched = (markup) => {
    const family = `probe-${++faces}`;
    const face = new FontFace(family, `url(${family}.ttf)`, { unicodeRange: "U+7A" });
    document.fonts.add(face);
    const select = build(markup);
    select.style.fontFamily = `${family}, even`;
    size(select);
    const { status } = face;
    document.fonts.delete(face);
    return status;
  };
  run("fonts that are fetched", () =>
    [
      `<select>${options("z", "a")}</select>`, `<select>${options("a", "z")}</select>`,
      `<select>${options("a", "b")}</select>`, "<select><option>a<option label=z>b</select>",
      "<select><optgroup label=z><option>a</optgroup></select>", `<select size=4>${options("a", "z")}</select>`,
      "<select size=4><optgroup label=z><option>a</optgroup></select>",
      "<select size=4><option>a<option hidden>z</select>",
      `<select style="appearance: base-select">${options("a", "z")}</select>`,
      `<select style="appearance: base-select">${options("z", "a")}</select>`,
    ].map(fetched).join(" "));
  run("shadow roots and slots", () => {
    const select = build(`<select size=4><optgroup label=a>${options("b")}</optgroup></select>`);
    size(select);
    const option = select.options[0];
    return [select, select.firstChild, option].map((e) => `${e.shadowRoot} ${e.assignedSlot} ${e.childNodes.length}`)
      .concat(work.innerHTML, work.querySelectorAll("slot, span").length).join(" ");
  });
  run("the path of an event", () => {
    const select = build(`<select size=4><optgroup label=a>${options("b")}</optgroup></select>`);
    size(select);
    let path;
    select.addEventListener("x", (event) => {
      path = event.composedPath().map((node) => node.localName || node.nodeName || "window").join(" ");
    });
    select.options[0].dispatchEvent(new Event("x", { bubbles: true, composed: true }));
    return path;
  });

  work.textContent = "";
  return JSON.stringify(cases);
})()
