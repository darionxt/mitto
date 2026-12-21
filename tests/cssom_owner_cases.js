// The style sheets of SVG `style` elements and of `xml-stylesheet` processing instructions, which
// tests/test_page_cssom_owners.py runs in a Page, as a function of the URL of another origin, and compares with what
// Chrome 157 gave for the same script and the same server, in tests/data/cssom_owner_cases.json. Its value is the record
// as JSON: what each case gave, by name. A request for /release-N lets the server answer /held-N.css.

(async (other) => {
  const cases = {};
  const svgNamespace = "http://www.w3.org/2000/svg";
  const url = (text) =>
    typeof text === "string" ? text.replaceAll(location.origin, "ORIGIN").replaceAll(other, "OTHER") : text;
  const attempt = (f) => {
    try {
      return f();
    } catch (e) {
      return `threw ${e.name}: ${url(e.message)}`;
    }
  };
  const run = async (name, f) => {
    try {
      cases[name] = await f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${url(e.message)}`;
    }
    document.body.textContent = "";
  };
  // A case waits for what it can see. A wait of a fixed time only bounds a check that nothing happens, which nothing
  // can show, and a slow Page only passes such a check.
  const wait = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  // Waits until `f` gives something true, and gives that.
  const until = async (f) => {
    for (let i = 0; i < 1000; ++i) {
      const value = f();
      if (value) {
        return value;
      }
      await wait(5);
    }
    return "nothing in five seconds";
  };
  const release = (n) => fetch(`/release-${n}`);
  // Releases sheet `n` once the document of `frame` has what loads it, which `find` finds there.
  const releaseOnceMade = async (frame, find, n) => {
    await until(() => frame.contentDocument && find(frame.contentDocument));
    await release(n);
  };
  const texts = (sheet) => attempt(() => Array.from(sheet.cssRules, (rule) => rule.cssText));
  const describe = (sheet) =>
    sheet && {
      href: url(sheet.href), title: sheet.title, media: sheet.media.mediaText, disabled: sheet.disabled,
      owner: sheet.ownerNode && sheet.ownerNode.nodeName, type: sheet.type, rules: texts(sheet),
    };
  const sheetsOf = (root) => Array.from(root.styleSheets, (sheet) => [sheet.ownerNode.nodeName, ...texts(sheet)]);
  const makeStyle = (text = "", attributes = {}) => {
    const style = document.createElementNS(svgNamespace, "style");
    for (const [name, value] of Object.entries(attributes)) {
      style.setAttribute(name, value);
    }
    style.textContent = text;
    return style;
  };
  const add = (node, parent = document.body) => parent.appendChild(node);
  // The events at `element` that `f` makes: until the first if one `fires`, and otherwise in the time that follows its
  // sheet's load.
  const eventsOf = async (element, f, fires = false) => {
    const events = [];
    element.addEventListener("load", (event) => events.push(event.type));
    element.addEventListener("error", (event) => events.push(event.type, event.bubbles, event.isTrusted));
    await f();
    await (fires ? until(() => events.length) : wait(100));
    return events;
  };
  const makeFrame = async (src, whileLoading = () => {}) => {
    const frame = document.createElement("iframe");
    frame.src = src;
    const loaded = new Promise((resolve) => (frame.onload = resolve));
    add(frame);
    await whileLoading(frame);
    await loaded;
    return frame;
  };
  // Waits until the scripts of `frame` have logged `count` times, and then so long that another script would have run.
  const scriptsRan = async (frame, count) => {
    await until(() => frame.contentWindow.logged?.length >= count);
    await wait(200);
  };
  const instructionOf = (root) => Array.from(root.childNodes).find((node) => node.nodeType === 7);

  await run("an SVG style element's members", () => {
    const style = makeStyle();
    const read = () => [style.type, style.media, style.title, style.disabled, style.sheet];
    const alone = read();
    style.setAttributeNS("http://namespace.test/", "type", "another");
    style.setAttributeNS("http://namespace.test/", "media", "another");
    style.setAttributeNS("http://namespace.test/", "title", "another");
    const namespaced = read();
    style.type = "text/css";
    style.media = "print";
    style.title = "T";
    style.disabled = true;
    return [alone, namespaced, read(), style.outerHTML, (style.type = null), style.getAttribute("type")];
  });
  await run("an SVG style element's sheet", () => {
    const svg = add(document.createElementNS(svgNamespace, "svg"));
    const style = makeStyle("a { color: red } b { }", { title: "T", media: "Print", id: "named" });
    const alone = style.sheet;
    add(style, svg);
    const { sheet } = style;
    const html = add(document.createElement("style"));
    html.textContent = "c { }";
    const record = [
      alone, describe(sheet), sheet === style.sheet, sheet.ownerNode === style, sheetsOf(document),
      String(document.styleSheets.named), sheet.insertRule("d { }"), texts(sheet),
    ];
    style.disabled = true;
    record.push(sheet.disabled, style.disabled);
    style.remove();
    return [...record, style.sheet, sheet.ownerNode, sheetsOf(document)];
  });
  await run("what changes an SVG style element's sheet", () => {
    const style = add(makeStyle("a { }"));
    const record = [];
    const change = (name, f) => {
      const before = style.sheet;
      f();
      record.push([name, style.sheet === before, describe(style.sheet)]);
    };
    change("title", () => style.setAttribute("title", "T"));
    change("media", () => style.setAttribute("media", "print"));
    change("no media", () => style.removeAttribute("media"));
    change("another type", () => style.setAttribute("type", "text/plain"));
    change("the type in capitals", () => (style.type = "TEXT/CSS"));
    change("a text node", () => style.append("b { }"));
    change("the text node's data", () => (style.lastChild.data = "c { }"));
    change("an element in it", () => style.append(document.createElement("i")));
    change("an empty type", () => (style.type = ""));
    return record;
  });
  await run("an SVG style element of another type", () => {
    const style = add(makeStyle("a { }", { type: "text/plain" }));
    return [style.sheet, style.disabled, document.styleSheets.length];
  });
  await run("an SVG style element in a shadow tree", () => {
    const root = add(document.createElement("div")).attachShadow({ mode: "open" });
    const style = add(makeStyle("a { }", { title: "T" }), root);
    return [describe(style.sheet), root.styleSheets[0] === style.sheet, document.styleSheets.length];
  });
  await run("the events of an SVG style element", async () => {
    const record = [];
    for (const text of ["a { }", "@import 'plain.css';", "@import 'missing.css';", "@import '';"]) {
      const style = makeStyle(text);
      record.push([text, await eventsOf(style, () => add(style), text.includes("missing"))]);
    }
    const style = add(makeStyle());
    record.push(await eventsOf(style, () => style.sheet.insertRule("@import 'missing.css?inserted';"), true));
    return record;
  });
  await run("SVG style elements that the HTML parser makes", async () => {
    const sheetOfStyle = (root) => root.getElementById("s")?.sheet;
    const frame = await makeFrame("/svg-in-html.html", (loading) => releaseOnceMade(loading, sheetOfStyle, 1));
    const { contentDocument, contentWindow } = frame;
    return [contentWindow.logged, sheetsOf(contentDocument)];
  });
  await run("SVG style elements that the HTML parser makes closed", async () => {
    const frame = await makeFrame("/closed-svg.html");
    const root = frame.contentDocument;
    const styles = Array.from(root.querySelectorAll("style"));
    const record = [frame.contentWindow.logged, styles.map((style) => describe(style.sheet)), sheetsOf(root)];
    styles[0].textContent = "a { }";
    const parsed = add(document.createElement("div"));
    parsed.innerHTML = "<svg><style/><style>b { }</style></svg>";
    return [...record, describe(styles[0].sheet), Array.from(parsed.firstChild.childNodes, (s) => describe(s.sheet))];
  });
  await run("an SVG document's style elements", async () => {
    const frame = await makeFrame("/document.svg");
    return [frame.contentWindow.logged, sheetsOf(frame.contentDocument)];
  });
  await run("an SVG style element that the policies refuse", async () => {
    const frame = await makeFrame("/refused.html");
    await until(() => frame.contentWindow.logged.length > 1);
    return [frame.contentWindow.logged, sheetsOf(frame.contentDocument)];
  });

  await run("a processing instruction's sheet", async () => {
    const frame = await makeFrame("/sheet.xml");
    const root = frame.contentDocument;
    const instruction = instructionOf(root);
    const { sheet } = instruction;
    const [entry] = frame.contentWindow.performance.getEntriesByName(sheet.href);
    return [
      describe(sheet), instruction.sheet === sheet, sheet.ownerNode === instruction, root.styleSheets[0] === sheet,
      String(sheet), String(sheet.ownerRule), String(sheet.parentStyleSheet), sheetsOf(root),
      [entry.initiatorType, entry.renderBlockingStatus], Object.prototype.toString.call(root),
    ];
  });
  await run("a processing instruction that an XHTML parser runs scripts after", async () => {
    const frame = await makeFrame("/scripts.xhtml", (loading) => releaseOnceMade(loading, instructionOf, 2));
    return [frame.contentWindow.logged, sheetsOf(frame.contentDocument)];
  });
  await run("what a processing instruction's data says", async () => {
    const frame = await makeFrame("/empty.xml");
    const root = frame.contentDocument;
    const record = [];
    const giveNone = new Set([
      'href="plain.css" type="TEXT/CSS"', 'href="plain.css" type="text/plain"', 'href="plain.css" alternate="yes"',
      'href="#id"',
    ]);
    for (const data of [
      'href="plain.css"', 'href="plain.css" type="text/css"', 'href="plain.css" type="TEXT/CSS"',
      'href="plain.css" type="text/plain"', 'href="plain.css" title="T"', 'href="plain.css" alternate="yes"',
      'href="plain.css" alternate="yes" title="U"', 'href="plain.css" alternate="no"', 'href="plain.css" media="Print, TV"',
      'href="imports.css"', 'href="missing.css"', 'href="text.css"', 'href="unlabelled.css"', 'href="#id"', 'href="#"',
      'href="http://[/"', `href="${other}/plain.css"`, 'href="charset.css"', 'href="charset.css" charset="windows-1251"',
      'href="charset.css" charset="none"', "href='plain.css' Type='text/css'", 'href="plain.css', "plain.css",
      'href="data:text/css,a%7B%7D"', 'href="redirect.css"', 'href="plain.css?a&amp;b"',
    ]) {
      const instruction = root.createProcessingInstruction("xml-stylesheet", data);
      root.insertBefore(instruction, root.documentElement);
      const immediate = instruction.sheet && describe(instruction.sheet);
      await (giveNone.has(data) ? wait(60) : until(() => instruction.sheet));
      record.push([url(data), immediate, describe(instruction.sheet), root.styleSheets.length]);
      const { sheet } = instruction;
      instruction.remove();
      record.push([instruction.sheet, sheet && sheet.ownerNode, root.styleSheets.length]);
    }
    return record;
  });
  await run("processing instructions that are no style sheet", async () => {
    const frame = await makeFrame("/empty.xml");
    const root = frame.contentDocument;
    const make = (target, parent, before = null) =>
      parent.insertBefore(root.createProcessingInstruction(target, 'href="plain.css"'), before);
    const alone = root.createProcessingInstruction("xml-stylesheet", 'href="plain.css"');
    const instructions = [
      alone, make("xml-stylesheet", root.documentElement), make("stylesheet", root), make("XML-stylesheet", root),
      make("xml-stylesheet", root),
    ];
    await until(() => instructions.at(-1).sheet);
    return [instructions.map((instruction) => describe(instruction.sheet)), root.styleSheets.length];
  });
  await run("a processing instruction whose data changes", async () => {
    const frame = await makeFrame("/empty.xml");
    const root = frame.contentDocument;
    const instruction = root.createProcessingInstruction("xml-stylesheet", 'href="plain.css"');
    root.insertBefore(instruction, root.documentElement);
    const first = await until(() => instruction.sheet);
    const record = [describe(first)];
    const change = async (name, f, gives = true) => {
      f();
      const immediate = instruction.sheet;
      await (gives ? until(() => instruction.sheet) : wait(60));
      record.push([name, immediate, describe(instruction.sheet), instruction.sheet === first, first.ownerNode]);
    };
    await change("data", () => (instruction.data = 'href="sub/plain.css" title="T"'));
    await change("the same data", () => (instruction.data = instruction.data));
    await change("appendData()", () => instruction.appendData(" media='print'"));
    await change("setAttribute()", () => instruction.setAttribute("title", "U"));
    await change("removeAttribute()", () => instruction.removeAttribute("href"));
    await change("another type", () => (instruction.data = 'href="plain.css" type="a/b"'), false);
    await change("nothing", () => (instruction.data = ""));
    return [...record, root.styleSheets.length];
  });
  await run("processing instructions of a document whose frame goes", async () => {
    const frame = await makeFrame("/empty.xml");
    const root = frame.contentDocument;
    const make = (data) =>
      root.insertBefore(root.createProcessingInstruction("xml-stylesheet", data), root.documentElement);
    const first = make('href="data:text/css,a%7B%7D"');
    const { sheet } = first;
    frame.remove();
    const others = [make('href="data:text/css,b%7B%7D"'), make('href="#id" type="text/xsl"')];
    const record = [String(sheet), first.sheet === sheet, others.map((other) => other.sheet), root.styleSheets.length];
    first.data = 'href="data:text/css,c%7B%7D"';
    record.push(first.sheet === sheet);
    first.remove();
    return [...record, first.sheet, root.styleSheets.length];
  });
  await run("the order of sheets and the preferred set", async () => {
    const frame = await makeFrame("/order.xml");
    const root = frame.contentDocument;
    return [sheetsOf(root), Array.from(root.styleSheets, (sheet) => [sheet.title, sheet.disabled])];
  });
  await run("a processing instruction in an HTML document", async () => {
    const instruction = document.createProcessingInstruction("xml-stylesheet", 'href="plain.css"');
    document.insertBefore(instruction, document.documentElement);
    const loading = [instruction.sheet, document.styleSheets.length];
    const sheet = await until(() => instruction.sheet);
    const record = [loading, describe(sheet), document.styleSheets[0] === sheet];
    sheet.insertRule("z { }");
    record.push(texts(sheet));
    instruction.remove();
    return [...record, instruction.sheet, document.styleSheets.length];
  });
  await run("scripts after a processing instruction that loads", async () => {
    const frame = await makeFrame("/blocking.html", (loading) => releaseOnceMade(loading, instructionOf, 3));
    return frame.contentWindow.logged;
  });
  await run("scripts after a processing instruction that changes as it loads", async () => {
    const frame = document.createElement("iframe");
    frame.src = "/changing.html";
    add(frame);
    await until(() => frame.contentDocument.firstChild?.nextSibling?.data === 'href="plain.css"');
    // Both waits bound checks that no script runs.
    await wait(200);
    const before = [...frame.contentWindow.logged];
    await release(4);
    await wait(200);
    return [before, frame.contentWindow.logged, frame.contentDocument.readyState];
  });
  await run("scripts after a processing instruction that goes as it loads", async () => {
    const frame = await makeFrame("/removed.html");
    await release(5);
    return frame.contentWindow.logged;
  });
  // One of XSLT counts among the sheets that scripts wait for only as it goes, once its data names no sheet.
  for (const [place, transform, sheet, count] of [["head", 6, 7, 4], ["body", 8, 9, 2]]) {
    await run(`scripts and a sheet in the ${place} after a transform that names no sheet and goes`, async () => {
      const frame = document.createElement("iframe");
      frame.src = `/miscounted-${place}.html`;
      add(frame);
      await scriptsRan(frame, count);
      const before = [...frame.contentWindow.logged];
      const link = await until(() => frame.contentDocument.querySelector("link"));
      await release(sheet);
      await until(() => link.sheet);
      await release(transform);
      // In the head, the document then completes; in the body, a script still waits, which a fixed time bounds.
      await (place === "head" ? until(() => frame.contentDocument.readyState === "complete") : wait(200));
      return [before, frame.contentWindow.logged, frame.contentDocument.readyState];
    });
  }
  await run("the sheet of a processing instruction of XSLT", async () => {
    const frame = await makeFrame("/empty.xml");
    const root = frame.contentDocument;
    const instruction = root.createProcessingInstruction("xml-stylesheet", 'href="sheet.xsl" type="text/xsl"');
    root.insertBefore(instruction, root.documentElement);
    const loading = instruction.sheet;
    const sheet = await until(() => instruction.sheet);
    const record = [
      loading, String(sheet), sheet.type, url(sheet.href), sheet.title, sheet.media, sheet.disabled,
      sheet.parentStyleSheet, sheet.ownerNode === instruction, root.styleSheets.length,
    ];
    sheet.disabled = true;
    return [...record, sheet.disabled];
  });
  await run("a processing instruction of XSLT that names an element", async () => {
    const frame = await makeFrame("/empty.xml");
    const root = frame.contentDocument;
    const instruction = root.createProcessingInstruction("xml-stylesheet", 'href="#sheet" type="text/xsl"');
    root.insertBefore(instruction, root.documentElement);
    const { sheet } = instruction;
    const describeXsl = (xsl) =>
      xsl && [String(xsl), xsl.type, url(xsl.href), xsl.title, xsl.media, xsl.disabled, xsl.ownerNode === instruction];
    const record = [describeXsl(sheet), root.styleSheets.length];
    const change = (data) => {
      const before = instruction.sheet;
      instruction.data = data;
      record.push([data, describeXsl(instruction.sheet), instruction.sheet === before, before && before.ownerNode]);
    };
    for (const href of ["#other", "#http://a.example/b", "#", "#sheet"]) {
      change(`href="${href}" type="text/xsl"`);
    }
    change('href="#sheet" type="text/css"');
    change('href="#sheet" type="text/xsl" alternate="yes"');
    change('href="#sheet" type="text/xsl"');
    await wait(60);
    const last = instruction.sheet;
    instruction.remove();
    return [...record, instruction.sheet, last && last.ownerNode];
  });

  return JSON.stringify(cases);
})
