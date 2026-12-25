// Details of styles that go by more than a rule and its element, which tests/test_page_style_details.py runs in the
// Page program and on a Session, and compares with what Chrome 157 gave for the same script, in
// tests/data/style_detail_cases.json. Its value is the cases as JSON, each by its name.

(() => {
  const cases = {};
  const sheets = [];
  const sheetOf = (text, parent = document.head) => {
    const style = document.createElement("style");
    style.textContent = text;
    parent.append(style);
    sheets.push(style);
    return style;
  };
  // Each case has a document without sheets and an empty body.
  const run = (name, f) => {
    try {
      cases[name] = f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    for (const style of sheets.splice(0)) {
      style.remove();
    }
    document.adoptedStyleSheets = [];
    document.body.textContent = "";
  };
  const show = (html) => {
    document.body.innerHTML = html;
    return document.body.firstElementChild;
  };
  const byId = (id, tree = document) => tree.getElementById(id);
  const valuesOf = (element, names, pseudo) => {
    const style = getComputedStyle(element, pseudo);
    return names.split(" ").map((name) => style.getPropertyValue(name));
  };

  // Which of the selectors match an element whose attribute has another case than they ask for.
  const XML = "http://www.w3.org/XML/1998/namespace";
  run("the case of an attribute's value, by its namespace", () => {
    const elements = {
      align: (p) => p.setAttribute("align", "left"),
      "xml:lang": (p) => p.setAttributeNS(XML, "xml:lang", "a"),
      lang: (p) => p.setAttribute("lang", "a"),
      title: (p) => p.setAttribute("title", "a"),
    };
    const selectors = {
      align: ["[align=LEFT]", "[|align=LEFT]", "[*|align=LEFT]", "[|align=LEFT i]", "[|align=left]", "[align=LEFT s]"],
      "xml:lang": ["[x|lang=A]", "[*|lang=A]", "[x|lang=A i]", "[*|lang=A i]", "[x|lang=a]", "[*|lang=a]"],
      lang: ["[lang=A]", "[|lang=A]", "[*|lang=A]", "[x|lang=A]", "[*|lang=a]"],
      title: ["[title=A]", "[|title=A]", "[*|title=A]", "[title=A i]", "[*|title=A i]"],
    };
    const matching = {};
    for (const [name, change] of Object.entries(elements)) {
      const p = document.body.appendChild(document.createElement("p"));
      change(p);
      matching[name] = selectors[name].filter((selector) => {
        const style = sheetOf(`@namespace x "${XML}"; p${selector} { z-index: 1 }`);
        const matches = getComputedStyle(p).zIndex === "1";
        style.remove();
        return matches;
      });
    }
    return matching;
  });

  const SIBLINGS = "z-index: sibling-index(); order: sibling-count()";
  const inTree = (host, html) => {
    const tree = host.attachShadow({ mode: "open" });
    tree.innerHTML = html;
    return tree;
  };
  run("siblings by the tree of the sheet", () => {
    show("<i></i><div id=host><b></b><u id=slotted></u></div><i></i><i></i>");
    const host = byId("host");
    const tree = inTree(
      host,
      `<style>:host { ${SIBLINGS} } ::slotted(u) { ${SIBLINGS} } #own { ${SIBLINGS} }
       #inner::part(deep) { ${SIBLINGS} } #styled { --n: sibling-index() }</style>
       <i></i><i id=part part=part></i><i id=both part=both></i><i id=own></i><div id=inner exportparts="deep: far"></div>
       <i id=styled part=styled></i><slot></slot>`,
    );
    const inner = inTree(byId("inner", tree), "<i></i><i></i><i id=deep part=deep></i>");
    sheetOf(`#host::part(part), #host::part(far), #host::part(both) { ${SIBLINGS} }
      #host::part(both) { width: calc(10px * sibling-count()); --m: sibling-index(); height: calc(1px * var(--m)) }
      #host::part(styled) { z-index: var(--n) }
      #host::part(part)::before { content: ""; ${SIBLINGS} }`);
    const names = "z-index order";
    return {
      host: valuesOf(host, names),
      slotted: valuesOf(byId("slotted"), names),
      own: valuesOf(byId("own", tree), names),
      part: valuesOf(byId("part", tree), names),
      before: valuesOf(byId("part", tree), names, "::before"),
      both: valuesOf(byId("both", tree), `${names} width height --m`),
      styled: valuesOf(byId("styled", tree), "z-index --n"),
      deep: valuesOf(byId("deep", inner), names),
    };
  });
  run("siblings in a value that takes no tree", () => {
    show("<div id=host></div>");
    const tree = inTree(byId("host"), "<i></i><i></i><i id=part part=part></i>");
    sheetOf(`@function --twice(--x <number>) returns <number> { result: calc(var(--x) * 2) }
      @function --plain(--x) { result: calc(var(--x) * 2) }
      #host::part(part) { z-index: sibling-index(); order: --twice(sibling-index()); orphans: --plain(sibling-index());
        transition-duration: 1s, calc(1s * sibling-index()); transform: translateX(calc(1px * sibling-index()));
        color: rgb(calc(sibling-index() * 1) 0 0); background-size: calc(1px * sibling-index()) 1px;
        font-size: calc(10px * sibling-index()); margin-left: calc(1em * sibling-index());
        width: if(style(sibling-index() = 3): 3px; else: 1px) }`);
    const names = "z-index order orphans transition-duration transform color background-size font-size margin-left width";
    return valuesOf(byId("part", tree), names);
  });
  run("siblings by the tree of the rule that is reverted", () => {
    show("<i></i><div id=host></div>");
    const tree = inTree(
      byId("host"),
      `<style>i { ${SIBLINGS} }</style><i></i><i id=layer part=layer></i><i id=rule part=rule></i>`,
    );
    sheetOf(`#host::part(layer) { z-index: revert-layer; order: revert-layer }
      #host::part(rule) { z-index: revert-rule; order: revert-rule }`);
    return ["layer", "rule"].map((id) => valuesOf(byId(id, tree), "z-index order"));
  });

  // What a slotted element has as its host changes: the slot, or what it is in, keeps its own style.
  run("contenteditable through a slot as the host changes", () =>
    ["<slot></slot>", "<div><slot></slot></div>"].map((html) => {
      show("<div id=host><b id=slotted></b></div>");
      const host = byId("host");
      inTree(host, html);
      const read = () => valuesOf(byId("slotted"), "-webkit-user-modify")[0];
      const steps = [read()];
      for (const change of [
        () => (host.style.webkitUserModify = "read-write"),
        () => (host.style.webkitUserModify = ""),
        () => (host.contentEditable = "true"),
        () => (host.style.color = "red"),
        () => host.removeAttribute("contenteditable"),
        () => (byId("slotted").title = "a"),
        () => (byId("slotted").style.width = "1px"),
      ]) {
        change();
        steps.push(read());
      }
      return steps;
    }));

  // What an element in a shadow tree of Chrome's own takes from its slot with `inherit`.
  const INHERIT = "display: inherit; margin-left: inherit; border-top-style: inherit; border-top-width: inherit";
  const INHERITED = "display margin-left border-top-style border-top-width color -webkit-user-modify";
  const HOST = "display: grid; margin-left: 3px; border: 5px solid; color: red";
  run("inherit in a slot of Chrome's", () => {
    const taken = {};
    for (const [name, html] of Object.entries({
      "option in a menu": "<select HOST><option id=e INHERIT>a</select>",
      "option in a list": "<select multiple HOST><option id=e INHERIT>a</select>",
      "div in a menu": "<select HOST><div id=e INHERIT>a</div></select>",
      "optgroup in a list": "<select size=3 HOST><optgroup id=e INHERIT></optgroup></select>",
      "option in an optgroup": "<select multiple><optgroup HOST><option id=e INHERIT>a</optgroup></select>",
      summary: "<details HOST><summary id=e INHERIT>a</summary></details>",
      "second summary": "<details open HOST><summary></summary><summary id=e INHERIT>a</summary></details>",
      "content of details": "<details open HOST><p id=e INHERIT>a</p></details>",
      marquee: "<marquee HOST><p id=e INHERIT>a</p></marquee>",
      object: "<object HOST><p id=e INHERIT>a</p></object>",
      "zoomed option": "<select multiple style='zoom: 2; border: 5px solid'><option id=e INHERIT>a</select>",
      "option in what is edited": "<div contenteditable><select multiple HOST><option id=e INHERIT>a</select></div>",
      "summary in what is edited": "<div contenteditable><details HOST><summary id=e INHERIT>a</summary></details></div>",
      "div in a div": "<div HOST><p id=e INHERIT>a</p></div>",
    })) {
      show(html.replace("HOST", `style="${HOST}"`).replace("INHERIT", `style="${INHERIT}"`));
      taken[name] = valuesOf(byId("e"), INHERITED);
    }
    return taken;
  });
  run("a slot of Chrome's follows its host", () => {
    const select = show(`<select multiple style="color: red"><option style="${INHERIT}; color: inherit">a</select>`);
    const option = select.firstElementChild;
    const values = [valuesOf(option, INHERITED)];
    select.style.color = "blue";
    values.push(valuesOf(option, INHERITED));
    select.style.zoom = "3";
    values.push(valuesOf(option, INHERITED));
    select.multiple = false;
    values.push(valuesOf(option, INHERITED));
    select.style.display = "none";
    values.push(valuesOf(option, INHERITED));
    return values;
  });

  // The colors that the sheets A and B give, by their order, adopted by the document, by a shadow root, or as the text of
  // <style> elements.
  run("the layers of a sheet that comes twice", () => {
    const layered = (layer, end = "") => ["green", "red"].map((color, i) => `${layer[i]} { p { color: ${color}${end} } }`);
    const kinds = {
      "anonymous layers": layered(["@layer", "@layer"]),
      "important in anonymous layers": layered(["@layer", "@layer"], " !important"),
      "named layers": layered(["@layer a", "@layer b"]),
      "a layer and none": ["@layer { p { color: green } }", "p { color: red }"],
      "no layers": ["p { color: green }", "p { color: red }"],
      "two anonymous layers in one": ["@layer { p { color: green } } @layer { p { color: blue } }", "@layer { p { color: red } }"],
    };
    const colors = {};
    for (const [kind, texts] of Object.entries(kinds)) {
      const [a, b] = texts.map((text) => {
        const sheet = new CSSStyleSheet();
        sheet.replaceSync(text);
        return sheet;
      });
      for (const order of ["AB", "ABA", "AAB", "BAA", "ABAB"]) {
        const host = show("<div></div>");
        const shadow = host.attachShadow({ mode: "open" });
        shadow.innerHTML = "<p></p>";
        const outside = document.body.appendChild(document.createElement("p"));
        const ordered = [...order].map((name) => (name === "A" ? a : b));
        shadow.adoptedStyleSheets = ordered;
        const inside = getComputedStyle(shadow.firstChild).color;
        document.adoptedStyleSheets = ordered;
        const adopted = getComputedStyle(outside).color;
        document.adoptedStyleSheets = [];
        const elements = [...order].map((name) => sheetOf(texts["AB".indexOf(name)]));
        colors[`${kind}, ${order}`] = [adopted, inside, getComputedStyle(outside).color];
        elements.forEach((element) => element.remove());
      }
    }
    return colors;
  });

  // The color of `target` after each change.
  const colorsAfter = (target, changes) => [
    getComputedStyle(target).color,
    ...changes.map((change) => {
      change();
      return getComputedStyle(target).color;
    }),
  ];
  const queried = (query, style = '--p: "ok"') => {
    sheetOf(`#target { color: red } @container ${query} { #target { color: green } } .big { font-size: 40px }
      .other { --q: 1 }`);
    const container = show("<div data-v=no><p id=target></p></div>");
    container.style.cssText = style;
    return [container, byId("target")];
  };
  run("attr() in style() after its attribute changed", () => {
    const query = "style(--p: attr(data-v))";
    const change = (container) => () => container.setAttribute("data-v", "ok");
    const after = {};
    for (const [name, next] of Object.entries({
      nothing: () => {},
      "the target's class": (container, target) => (target.className = "a"),
      "the target's font": (container, target) => (target.className = "big"),
      "the target's own variable": (container, target) => (target.className = "other"),
      "the container's font": (container) => (container.className = "big"),
      "the container's variables": (container) => (container.className = "other"),
      "the container's variable to the same": (container) => container.style.setProperty("--p", '"ok"'),
      "a new target": (container, target) => target.parentNode.append(target),
      "the container out and in": (container) => document.body.append(container),
      "a sheet": () => sheetOf("#target { top: 0 }"),
    })) {
      const [container, target] = queried(query);
      after[name] = colorsAfter(target, [change(container), () => next(container, target)]);
      for (const style of sheets.splice(0)) {
        style.remove();
      }
    }
    return after;
  });
  run("attr() in other queries after its attribute changed", () => {
    const after = {};
    for (const [name, query] of Object.entries({
      number: "style(attr(data-v type(<number>), 0) > 1)",
      "a range of a variable": "style(--n < attr(data-v type(<number>), 0))",
      "a second query": "style(--p: attr(data-v)) or style(--n: 7)",
    })) {
      const [container, target] = queried(query, '--p: "2"; --n: 1');
      after[name] = colorsAfter(target, [
        () => container.setAttribute("data-v", "2"),
        () => container.style.setProperty("--n", "0"),
      ]);
      for (const style of sheets.splice(0)) {
        style.remove();
      }
    }
    return after;
  });

  // The attributes that the body of a frame's document gets from the margins of its element.
  const attributesOf = (element) => [...element.attributes].map((attribute) => `${attribute.name}=${attribute.value}`);
  run("a frame's margins", () => {
    const given = {};
    for (const value of ["0", "7", " 12px", "3.9", "50%", "-0", "-1", "", "x", "+4", "4294967295", "4294967296"]) {
      const frame = document.createElement("iframe");
      frame.setAttribute("marginwidth", value);
      document.body.append(frame);
      const body = frame.contentDocument.body;
      given[value] = [attributesOf(body), getComputedStyle(body).marginLeft, getComputedStyle(body).marginTop];
      frame.remove();
    }
    return given;
  });
  run("a frame's margins that change", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const inner = frame.contentDocument;
    const steps = [attributesOf(inner.body)];
    const step = (change) => {
      change();
      steps.push([attributesOf(inner.body), getComputedStyle(inner.body).marginRight]);
    };
    step(() => frame.setAttribute("marginwidth", "5"));
    step(() => frame.setAttribute("marginheight", "6"));
    step(() => inner.body.setAttribute("marginwidth", "9"));
    step(() => frame.setAttribute("marginwidth", "5px"));
    step(() => frame.setAttribute("marginwidth", "10"));
    step(() => frame.removeAttribute("marginwidth"));
    step(() => (inner.body = inner.createElement("body")));
    step(() => (frame.marginWidth = "11"));
    step(() => inner.documentElement.append(inner.createElement("body")));
    steps.push([...inner.querySelectorAll("body")].map(attributesOf));
    const apart = inner.implementation.createHTMLDocument("");
    steps.push(attributesOf(apart.body));
    const copy = frame.cloneNode();
    document.body.append(copy);
    steps.push(attributesOf(copy.contentDocument.body));
    return steps;
  });
  // The color scheme that a frame's document prefers, by its media queries and by the styles that use it.
  run("the units of the initial font in media queries", () => {
    sheetOf("html { font: 40px/3 monospace } p { font: initial; position: absolute }");
    const p = show("<p></p>");
    const matching = {};
    for (const unit of ["em", "ex", "ch", "ic", "cap", "lh", "rem", "rex", "rch", "ric", "rcap", "rlh"]) {
      // The initial font's size, which the root's own unit does not have.
      p.style.width = `1000${unit.replace(/^r/, "")}`;
      const count = innerWidth / (parseFloat(getComputedStyle(p).width) / 1000);
      const near = `(min-width: ${count - 0.01}${unit}) and (max-width: ${count + 0.01}${unit})`;
      const rule = sheetOf(`@media ${near} { p { z-index: 1 } }`);
      matching[unit] = [matchMedia(near).matches, matchMedia(`(min-width: ${count + 0.01}${unit})`).matches,
        getComputedStyle(p).zIndex];
      rule.remove();
    }
    return matching;
  });

  run("::scroll-button() by its direction", () => {
    const button = (direction, text) => `#e::scroll-button(${direction}) { ${text} }`;
    const COLORS = [button("up", "content: 'a'; color: lime"), button("down", "content: 'b'; color: blue"),
      button("inline-start", "content: 'c'; color: red")].join(" ");
    const NAMES = "content color display";
    const values = {};
    for (const [name, [rules, html]] of Object.entries({
      "a box that does not scroll": [COLORS, "<div><p id=e></p></div>"],
      "a box that scrolls": [`${COLORS} #e { overflow: auto; width: 9px; height: 9px }`, "<div><p id=e>text</p></div>"],
      "vertical lines": [`${COLORS} #e { writing-mode: vertical-rl }`, "<div><p id=e></p></div>"],
      "lines from right to left": [COLORS, "<div><p id=e dir=rtl></p></div>"],
      "no content": [button("up", "color: lime") + button("down", "color: blue"), "<div><p id=e></p></div>"],
      "a button that is hidden": [`${COLORS} ${button("up", "display: none")}`, "<div><p id=e></p></div>"],
      "in a flexbox": [COLORS, "<div style='display: flex'><p id=e></p></div>"],
      "a flexbox": [COLORS, "<div><p id=e style='display: flex'></p></div>"],
      "no box in a flexbox": [COLORS,
        "<div style='display: flex'><div><p id=e style='display: contents'></p></div></div>"],
      "hidden in a flexbox": [COLORS, "<div style='display: flex'><p id=e style='display: none'></p></div>"],
      "in the content of a details": [`${COLORS} details::details-content { display: flex }`,
        "<details open><summary></summary><p id=e></p></details>"],
      "no box in the content of a details": [`${COLORS} details::details-content { display: flex }`,
        "<details open><summary></summary><p id=e style='display: contents'></p></details>"],
      "no box in the content of a flexbox": [COLORS, "<details open style='display: flex'><summary></summary>"
        + "<p id=e style='display: contents'></p></details>"],
    })) {
      const style = sheetOf(rules);
      const p = show(html).querySelector("#e");
      values[name] = Object.fromEntries(["up", "down", "left", "right", "inline-start", "block-end"].map((direction) =>
        [direction, valuesOf(p, NAMES, `::scroll-button(${direction})`)]));
      style.remove();
    }
    return values;
  });

  const DARK = "(prefers-color-scheme: dark)";
  run("the color scheme that the page prefers", () => (matchMedia(DARK).matches ? "dark" : "light"));
  const frameIn = (parent, style = "") => {
    const frame = parent.createElement("iframe");
    frame.style.cssText = style;
    parent.body.append(frame);
    return frame;
  };
  const isDark = (frame) => frame.contentWindow.matchMedia(DARK).matches;
  const colorIn = (frame) => {
    const { body } = frame.contentDocument;
    body.style.cssText = "color-scheme: light dark; color: light-dark(red, green)";
    return frame.contentWindow.getComputedStyle(body).color;
  };
  run("a frame's color scheme by its element", () => {
    const schemes = {};
    for (const style of ["", "color-scheme: normal", "color-scheme: light", "color-scheme: dark",
      "color-scheme: light dark", "color-scheme: only dark", "color-scheme: dark; display: none",
      "color-scheme: light; display: none"]) {
      const frame = frameIn(document, style);
      schemes[style] = [isDark(frame), colorIn(frame), isDark(frame)];
      frame.remove();
    }
    return schemes;
  });
  run("a frame's color scheme by what is around its element", () => {
    const steps = [];
    const frame = frameIn(document);
    const step = (change) => {
      change();
      steps.push([isDark(frame), colorIn(frame), isDark(frame)]);
    };
    const meta = document.createElement("meta");
    meta.name = "color-scheme";
    step(() => {});
    step(() => (document.body.style.colorScheme = "dark"));
    step(() => (document.body.style.display = "none"));
    step(() => (document.body.style.colorScheme = "light"));
    step(() => (document.body.style.cssText = ""));
    step(() => {
      meta.content = "dark";
      document.head.append(meta);
    });
    step(() => (meta.content = "light"));
    step(() => meta.remove());
    step(() => (document.body.style.colorScheme = "light"));
    step(() => (document.body.style.display = "none"));
    step(() => (document.body.style.display = ""));
    document.body.removeAttribute("style");
    return steps;
  });
  run("a frame's color scheme after a style, without a layout", () =>
    [["dark", "light"], ["light", "dark"]].map(([before, after]) => {
      const frame = frameIn(document, `color-scheme: ${before}`);
      const color = colorIn(frame);
      frame.style.colorScheme = after;
      const read = [color, isDark(frame), colorIn(frame), isDark(frame)];
      frame.remove();
      return read;
    }));
  run("a hidden frame's color scheme as it shows, with boxes but no layout", () => {
    const frame = frameIn(document, "color-scheme: light; display: none");
    const { paddingBlock } = frame.contentWindow.getComputedStyle(frame.contentDocument.body);
    frame.style.display = "";
    const read = [paddingBlock, isDark(frame), colorIn(frame), isDark(frame)];
    frame.remove();
    return read;
  });
  run("the color scheme of a frame in a dark frame", () => {
    const outer = frameIn(document, "color-scheme: dark");
    const before = [isDark(outer), colorIn(outer), isDark(outer)];
    outer.contentDocument.body.removeAttribute("style");
    const inner = frameIn(outer.contentDocument);
    const light = frameIn(outer.contentDocument, "color-scheme: light");
    const first = [inner, light].map(isDark);
    const read = [inner, light].map((frame) => [colorIn(frame), isDark(frame)]);
    outer.style.colorScheme = "light";
    const after = [inner, light].map((frame) => [isDark(frame), colorIn(frame), isDark(frame)]);
    return { before, first, read, after };
  });
  run("a frame's rules of a color scheme", () => {
    const frame = frameIn(document);
    const inner = frame.contentDocument;
    inner.head.innerHTML = `<style>@media ${DARK} { body { width: 7px } } html { color: CanvasText }</style>`;
    const read = () => {
      const style = frame.contentWindow.getComputedStyle(inner.body);
      return [style.width === "7px", style.color];
    };
    const steps = [read()];
    for (const scheme of ["dark", "light"]) {
      frame.style.colorScheme = scheme;
      steps.push(read());
    }
    return steps;
  });
  run("a table in quirks mode as the first body changes", () => {
    const frame = frameIn(document);
    const tree = frame.contentDocument;
    const root = tree.documentElement;
    const first = tree.body;
    const [table, second] = ["table", "body"].map((name) => tree.createElement(name));
    const colorOf = (element) => frame.contentWindow.getComputedStyle(element).color;
    const steps = [tree.compatMode];
    const step = (...elements) => steps.push(elements.map(colorOf));
    first.style.color = "red";
    second.style.color = "green";
    root.append(table);
    step(table);
    root.append(second);
    step(table);
    first.remove();
    step(table);
    root.prepend(first);
    step(table);
    // The table's own style is found again, and that of no body.
    table.style.width = "1px";
    step(table);
    first.style.color = "blue";
    step(table, first, second);
    root.append(first);
    step(table);
    first.remove();
    second.remove();
    step(table);
    frame.remove();
    return steps;
  });
  run("tables in quirks mode by the style that is asked for first", () => {
    const colors = {};
    for (const first of ["html", "#first", "#second", "#before", "#in", "#hidden", "#between", "#last", "#after"]) {
      const frame = frameIn(document);
      const tree = frame.contentDocument;
      const root = tree.documentElement;
      const add = (parent, name, id, style = "") => {
        const element = tree.createElement(name);
        element.id = id;
        element.style.cssText = style;
        return parent.appendChild(element);
      };
      tree.body.remove();
      // Those in the root element have styles of their own, as Chrome gives a table the color of an earlier one that
      // matched the same declarations there (docs/runtime.md, the Known Gaps of the cascade).
      add(root, "table", "before");
      const red = add(root, "body", "first", "color: red");
      add(red, "table", "in");
      add(add(red, "div", "", "display: none"), "table", "hidden");
      add(root, "table", "between", "order: 1");
      add(add(root, "body", "second", "color: green"), "table", "last");
      add(root, "table", "after", "order: 2");
      const colorOf = (selector) => frame.contentWindow.getComputedStyle(tree.querySelector(selector)).color;
      colors[first] = [colorOf(first), ...["before", "in", "hidden", "between", "last", "after"].map((id) =>
        colorOf(`#${id}`))];
      frame.remove();
    }
    return colors;
  });
  run("::scroll-button() of a body without a box in a flexbox", () => {
    const frame = frameIn(document);
    const tree = frame.contentDocument;
    const style = tree.createElement("style");
    style.textContent = "html { display: flex } body { display: contents } body::scroll-button(up) { content: 'a' }";
    tree.head.append(style);
    const { display } = frame.contentWindow.getComputedStyle(tree.body, "::scroll-button(up)");
    frame.remove();
    return display;
  });
  run("an object's margins", () => {
    const object = document.createElement("object");
    object.setAttribute("marginwidth", "5");
    object.type = "text/html";
    object.data = "about:blank";
    document.body.append(object);
    return object.contentDocument ? attributesOf(object.contentDocument.body) : "no document";
  });

  return JSON.stringify(cases);
})();
