// What a page's script can learn of the user agent's shadow trees of text fields and textareas, which
// tests/test_page_inner_editors.py runs in the Page program and compares with what Chrome 157 gave for the same script
// on the same markup, in tests/data/inner_editor_cases.json: by the trees, text and markup of a document, its events,
// mutation observers, focus, selection, ranges and hits. No node of such a tree may show, and a control stands for what
// is inside it. Each case builds what it asks about in #work, whose controls #a and #b have boxes of set places and
// sizes, and starts with no focus and no selection. Its value is the record as JSON, each case's value or error by
// name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
  const run = async (name, f) => {
    document.activeElement.blur();
    getSelection().removeAllRanges();
    work.textContent = "";
    await frame();
    try {
      cases[name] = String(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const attempt = (f) => {
    try {
      return String(f());
    } catch (e) {
      return `${e.name}: ${e.message}`;
    }
  };
  const $ = (id) => document.getElementById(id);
  // Builds markup in #work, with the shadow trees in it, and lays it out.
  const build = (html) => {
    work.setHTMLUnsafe(html);
    work.getBoundingClientRect();
  };
  const name = (node) => {
    if (node === null) return "null";
    if (node === undefined) return "undefined";
    if (node === window) return "window";
    if (node.nodeType === Node.TEXT_NODE) return JSON.stringify(node.data);
    if (node.nodeType === Node.DOCUMENT_NODE) return "#document";
    if (node.nodeType === Node.DOCUMENT_FRAGMENT_NODE) return "#fragment";
    return node.id ? "#" + node.id : node.nodeName.toLowerCase();
  };
  const names = (nodes) => Array.from(nodes, name).join(" ");
  const point = (node, offset) => `${name(node)}@${offset}`;
  const range = (r) => `${point(r.startContainer, r.startOffset)}-${point(r.endContainer, r.endOffset)}`;
  const selection = () => {
    const s = getSelection();
    return `${s.type}|${s.rangeCount}|${point(s.anchorNode, s.anchorOffset)}|${point(s.focusNode, s.focusOffset)}|${s.isCollapsed}`;
  };
  const field = '<input id=a value="abc def" placeholder=hint>';
  const area = "<textarea id=b placeholder=hint>one\ntwo</textarea>";
  const both = field + area;

  // The trees, and what is in them.
  await run("tree: shadowRoot", () => {
    build(both);
    return `${$("a").shadowRoot}|${$("b").shadowRoot}`;
  });
  await run("tree: attachShadow()", () => {
    build(both);
    return ["a", "b"].map((id) => attempt(() => $(id).attachShadow({ mode: "open" }))).join("|");
  });
  await run("tree: children", () => {
    build(both);
    return `${names($("a").childNodes)}|${names($("b").childNodes)}|${work.querySelectorAll("*").length}`;
  });
  await run("tree: a walk", () => {
    build(both);
    const walker = document.createTreeWalker(work, NodeFilter.SHOW_ALL);
    const nodes = [];
    while (walker.nextNode()) nodes.push(walker.currentNode);
    return names(nodes);
  });
  await run("tree: selectors and ids", () => {
    build(both);
    return [
      document.getElementById("placeholder"),
      document.getElementById("textarea-placeholder-break"),
      document.querySelector("#work div"),
      document.querySelector("#work br"),
      document.querySelector("input > *"),
      document.querySelector(":placeholder-shown"),
    ].map(name).join(" ");
  });
  await run("tree: getRootNode()", () => {
    build(both);
    return ["a", "b"].map((id) => `${name($(id).getRootNode())} ${name($(id).getRootNode({ composed: true }))}`).join("|");
  });
  await run("tree: placeholder-shown follows the value", () => {
    build(both);
    const shown = () => names(document.querySelectorAll(":placeholder-shown"));
    const results = [shown()];
    $("a").value = "";
    results.push(shown());
    $("b").value = "";
    results.push(shown());
    $("a").placeholder = "";
    results.push(shown());
    return results.join("|");
  });

  // Text and markup.
  await run("text: textContent and innerText", () => {
    build(`<p id=p>x${both}y</p>`);
    $("b").value = "new";
    return JSON.stringify([$("p").textContent, $("p").innerText, $("a").innerText, $("b").innerText, $("b").textContent]);
  });
  await run("markup: innerHTML and outerHTML", () => {
    build(both);
    $("a").value = "new";
    $("b").value = "new";
    return `${work.innerHTML}|${$("a").outerHTML}|${$("b").outerHTML}`;
  });
  await run("markup: getHTML()", () => {
    build(`<div id=host><template shadowrootmode=open shadowrootserializable>${field}</template></div>${area}`);
    return `${work.getHTML({ serializableShadowRoots: true })}|${$("b").getHTML({ serializableShadowRoots: true })}`;
  });
  await run("markup: XMLSerializer", () => {
    build(both);
    return new XMLSerializer().serializeToString(work);
  });
  await run("clone: cloneNode() and importNode()", () => {
    build(both);
    $("a").value = "new";
    $("b").value = "new";
    return [work.cloneNode(true), document.importNode(work, true)].map((copy) =>
      `${copy.querySelectorAll("*").length} ${copy.innerHTML} ${copy.querySelector("input").value} ${copy.querySelector("textarea").value}`).join("|");
  });

  // Mutation observers, of the document and of the controls.
  await run("observer: values, placeholders and types", async () => {
    build(both);
    const describe = (records) => records.map((r) => `${r.type}:${name(r.target)}:${r.attributeName}`).join(" ");
    const delivered = [];
    const observer = new MutationObserver((records) => delivered.push(describe(records)));
    const options = { subtree: true, childList: true, characterData: true, attributes: true };
    for (const node of [document, $("a"), $("b")]) observer.observe(node, options);
    const taken = () => describe(observer.takeRecords());
    const results = [];
    $("a").value = "one";
    $("b").value = "one\ntwo\n";
    results.push(taken());
    $("a").value = "";
    $("b").value = "";
    work.getBoundingClientRect();
    results.push(taken());
    $("a").focus();
    $("a").setRangeText("xyz");
    results.push(taken());
    $("a").placeholder = "other";
    $("b").removeAttribute("placeholder");
    results.push(taken());
    $("a").type = "checkbox";
    $("a").type = "search";
    work.getBoundingClientRect();
    results.push(taken());
    // The trees that come with a frame give a callback nothing either.
    $("a").type = "text";
    await frame();
    results.push(delivered.join(","));
    observer.disconnect();
    return results.join("|");
  });

  // Hits.
  await run("hit: elementFromPoint()", () => {
    build(both);
    return [[22, 130], [120, 130], [218, 130], [22, 202], [120, 230], [218, 258]]
      .map(([x, y]) => name(document.elementFromPoint(x, y))).join(" ");
  });
  await run("hit: elementsFromPoint()", () => {
    build(both);
    return `${names(document.elementsFromPoint(120, 130))}|${names(document.elementsFromPoint(22, 210))}`;
  });
  await run("hit: a placeholder", () => {
    build("<input id=a placeholder=hint><textarea id=b placeholder=hint></textarea>");
    return [[22, 130], [22, 210]].map(([x, y]) => names(document.elementsFromPoint(x, y))).join("|");
  });
  await run("hit: caretPositionFromPoint()", () => {
    build(both);
    return [[20, 130], [215, 130], [20, 210], [215, 210], [20, 230], [215, 230]].map(([x, y]) => {
      const position = document.caretPositionFromPoint(x, y);
      return point(position.offsetNode, position.offset);
    }).join(" ");
  });
  await run("hit: caretPositionFromPoint() over and below placeholders", () => {
    build(`<input id=a placeholder=hint><textarea id=b placeholder=hint></textarea>
      <div style="position: absolute; left: 300px; top: 100px; width: 200px; height: 200px">
        <input id=c placeholder=hint style="display: block; position: static"></div>`);
    return [[22, 130], [215, 130], [22, 210], [215, 250], [310, 110], [310, 290], [490, 290]].map(([x, y]) => {
      const position = document.caretPositionFromPoint(x, y);
      return point(position.offsetNode, position.offset);
    }).join(" ");
  });
  // Another value takes the text away that the position is in, which then is in no control.
  await run("hit: caret positions kept over changes of the value", () => {
    build(both);
    const kept = [document.caretPositionFromPoint(215, 130), document.caretPositionFromPoint(215, 230)];
    const seen = () => kept.map((position) => point(position.offsetNode, position.offset)).join(" ");
    const results = [seen()];
    for (const [ofField, ofArea] of [["abc def", "one\ntwo"], ["x", "y"], ["abc def", "one\ntwo"]]) {
      $("a").value = ofField;
      $("b").value = ofArea;
      results.push(seen());
    }
    return results.join("|");
  });
  // The value loses its space, and the editor keeps it until the value is set.
  await run("hit: in an email field that gets multiple addresses", () => {
    build("<input id=a type=email>");
    const results = [];
    const read = () => {
      const position = document.caretPositionFromPoint(215, 130);
      results.push(`${$("a").value} ${point(position.offsetNode, position.offset)}`);
    };
    $("a").value = "a@b, c@d";
    read();
    $("a").multiple = true;
    read();
    $("a").value = "x@y";
    read();
    return results.join("|");
  });
  await run("hit: caretRangeFromPoint()", () => {
    build(both);
    return [[20, 130], [215, 130], [215, 230]].map(([x, y]) => range(document.caretRangeFromPoint(x, y))).join(" ");
  });
  await run("hit: in a shadow tree", () => {
    build(`<div id=host><template shadowrootmode=open><style>#a { position: absolute; left: 20px; top: 100px; width: 200px; height: 60px }</style>${field}</template></div>`);
    const root = $("host").shadowRoot;
    const position = document.caretPositionFromPoint(215, 130);
    const inside = document.caretPositionFromPoint(215, 130, { shadowRoots: [root] });
    return `${name(document.elementFromPoint(120, 130))} ${name(root.elementFromPoint(120, 130))} ${point(position.offsetNode, position.offset)} ${point(inside.offsetNode, inside.offset)}`;
  });

  // The focus, and its events.
  await run("focus: activeElement", () => {
    build(both);
    const results = [name(document.activeElement)];
    for (const id of ["a", "b"]) {
      $(id).focus();
      results.push(`${name(document.activeElement)} ${$(id).matches(":focus")} ${work.matches(":focus-within")}`);
    }
    $("b").blur();
    results.push(name(document.activeElement));
    return results.join("|");
  });
  await run("focus: in a shadow tree", () => {
    build(`<div id=host><template shadowrootmode=open>${field}</template></div>`);
    const root = $("host").shadowRoot;
    root.getElementById("a").focus();
    return `${name(document.activeElement)} ${name(root.activeElement)}`;
  });
  await run("focus: events", () => {
    build(both);
    const log = [];
    const listener = (event) => {
      if (event.currentTarget === window) {
        log.push(`${event.type} ${name(event.target)} ${name(event.relatedTarget)} [${names(event.composedPath())}]`);
      }
    };
    const types = ["focus", "blur", "focusin", "focusout"];
    for (const type of types) addEventListener(type, listener, true);
    $("a").focus();
    $("b").focus();
    $("b").blur();
    for (const type of types) removeEventListener(type, listener, true);
    return log.join("|");
  });

  // The selection, while a control has it.
  await run("selection: in a text field", () => {
    build(`<p id=p>x${field}y</p>`);
    $("a").focus();
    $("a").setSelectionRange(1, 5);
    const s = getSelection();
    return `${selection()}|${range(s.getRangeAt(0))}|${JSON.stringify(s.toString())}|${s.containsNode($("a"), true)}`;
  });
  await run("selection: in a textarea", () => {
    build(`<p id=p>x${area}y</p>`);
    $("b").focus();
    $("b").setSelectionRange(2, 6);
    const s = getSelection();
    return `${selection()}|${range(s.getRangeAt(0))}|${JSON.stringify(s.toString())}`;
  });
  await run("selection: a caret in a text field", () => {
    build(both);
    $("a").focus();
    $("a").setSelectionRange(2, 2);
    return `${selection()}|${JSON.stringify(getSelection().toString())}`;
  });
  await run("selection: select()", () => {
    build(both);
    $("a").select();
    const first = `${name(document.activeElement)}|${selection()}|${getSelection()}`;
    $("b").select();
    return `${first}|${name(document.activeElement)}|${selection()}|${JSON.stringify(String(getSelection()))}`;
  });
  await run("selection: getComposedRanges()", () => {
    build(both);
    $("a").focus();
    $("a").setSelectionRange(1, 5);
    return getSelection().getComposedRanges().map(range).join(" ");
  });
  await run("selection: in a shadow tree", () => {
    build(`<div id=host><template shadowrootmode=open>${field}</template></div>`);
    const root = $("host").shadowRoot;
    root.getElementById("a").focus();
    root.getElementById("a").setSelectionRange(1, 5);
    return `${selection()}|${getSelection().getComposedRanges({ shadowRoots: [root] }).map(range).join(" ")}`;
  });
  await run("selection: the control's stays when the document's moves", () => {
    build(`<p id=p>text</p>${both}`);
    $("a").focus();
    $("a").setSelectionRange(1, 5);
    getSelection().collapse($("p").firstChild, 2);
    const results = [`${selection()} ${name(document.activeElement)} ${$("a").selectionStart},${$("a").selectionEnd}`];
    $("b").focus();
    $("a").focus();
    results.push(`${selection()} ${$("a").selectionStart},${$("a").selectionEnd}`);
    return results.join("|");
  });
  await run("selection: follows the value", () => {
    build(both);
    $("a").focus();
    $("a").setSelectionRange(1, 5);
    const results = [];
    for (const value of ["abc def", "xy", ""]) {
      $("a").value = value;
      results.push(`${$("a").selectionStart},${$("a").selectionEnd} ${selection()}`);
    }
    return results.join("|");
  });
  await run("selection: when the default value changes", () => {
    build(both);
    const results = [];
    const read = (id) => results.push(`${JSON.stringify($(id).value)} ${$(id).selectionStart},${$(id).selectionEnd} ${getSelection().type}`);
    $("a").focus();
    $("a").setSelectionRange(1, 3);
    read("a");
    $("a").defaultValue = "uvwxyz";
    read("a");
    $("a").setSelectionRange(2, 4);
    $("a").setAttribute("value", "uvwxyz");
    read("a");
    $("a").setAttribute("value", "xy");
    read("a");
    $("b").focus();
    $("b").setSelectionRange(1, 3);
    read("b");
    $("b").defaultValue = "other";
    read("b");
    return results.join("|");
  });
  await run("selection: when the default value changes without the focus", () => {
    build(both);
    const results = [];
    for (const id of ["a", "b"]) {
      $(id).setSelectionRange(1, 3);
      for (const value of ["uvwxyz", "x"]) {
        $(id).defaultValue = value;
        results.push(`${$(id).value} ${$(id).selectionStart},${$(id).selectionEnd}`);
      }
    }
    return results.join("|");
  });
  await run("selection: when the type changes", () => {
    build(both);
    $("a").focus();
    $("a").setSelectionRange(1, 5);
    const results = [];
    for (const type of ["password", "email", "text"]) {
      $("a").type = type;
      work.getBoundingClientRect();
      results.push(`${name(document.activeElement)} ${$("a").selectionStart},${$("a").selectionEnd} ${selection()}`);
    }
    return results.join("|");
  });
  await run("selection: selectionchange", async () => {
    build(both);
    const log = [];
    const listener = (event) => log.push(`${name(event.target)} [${names(event.composedPath())}]`);
    document.addEventListener("selectionchange", listener);
    $("a").focus();
    await frame();
    log.push("range");
    $("a").setSelectionRange(1, 5);
    await frame();
    log.push("textarea");
    $("b").focus();
    await frame();
    document.removeEventListener("selectionchange", listener);
    return log.join("|");
  });
  await run("selection: modify()", () => {
    build("<input id=a value='foo bar'><p id=p>text</p>");
    $("a").focus();
    $("a").setSelectionRange(0, 0);
    const results = [];
    for (const [alter, unit] of [["move", "character"], ["extend", "character"], ["extend", "lineboundary"], ["extend", "character"], ["move", "documentboundary"]]) {
      getSelection().modify(alter, "forward", unit);
      results.push(`${$("a").selectionStart},${$("a").selectionEnd} ${selection()}`);
    }
    return results.join("|");
  });

  // Ranges around controls, and a selection of the page over them.
  await run("range: over controls", () => {
    build(`<p id=p>x${both}y</p>`);
    const r = document.createRange();
    r.selectNodeContents($("p"));
    const copy = document.createElement("div");
    copy.append(r.cloneContents());
    return `${JSON.stringify(r.toString())}|${copy.innerHTML}|${range(r)}`;
  });
  await run("range: a selection over controls", () => {
    build(`<p id=p>x${both}y</p>`);
    getSelection().selectAllChildren($("p"));
    return `${selection()}|${JSON.stringify(getSelection().toString())}`;
  });
  await run("range: selectNode() of a control", () => {
    build(both);
    const r = document.createRange();
    r.selectNode($("a"));
    getSelection().addRange(r);
    return `${selection()}|${range(getSelection().getRangeAt(0))}|${name(document.activeElement)}|${JSON.stringify(getSelection().toString())}`;
  });

  // Styles.
  await run("style: ::placeholder", () => {
    build(`<style>#a::placeholder { color: rgb(1, 2, 3) }</style>${both}`);
    const values = (id) => {
      const style = getComputedStyle($(id), "::placeholder");
      return `${style.color} ${style.display}`;
    };
    const results = [values("a"), values("b")];
    $("a").value = "";
    $("b").value = "";
    results.push(values("a"), values("b"));
    return results.join("|");
  });
  await run("style: rules do not reach inside", () => {
    build(both);
    const before = $("a").getBoundingClientRect().height;
    const style = document.createElement("style");
    style.textContent = "#work div, input *, textarea * { display: none; height: 500px }";
    work.append(style);
    const hit = document.caretPositionFromPoint(215, 130);
    return `${before === $("a").getBoundingClientRect().height} ${point(hit.offsetNode, hit.offset)}`;
  });

  document.activeElement.blur();
  getSelection().removeAllRanges();
  work.textContent = "";
  return JSON.stringify(cases);
})()
