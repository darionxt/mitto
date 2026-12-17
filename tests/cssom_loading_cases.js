// The style sheets that links and @import rules load, which tests/test_page_cssom.py runs in a Page, as a function of
// the URL of another origin, and compares with what Chrome 157 gave for the same script and the same server, in
// tests/data/cssom_loading_cases.json. Its value is the record as JSON: what each case gave, by name.

(async (other) => {
  const cases = {};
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
    document.head.textContent = "";
  };
  const makeLink = (href, attributes = {}) => {
    const link = document.createElement("link");
    for (const [name, value] of Object.entries({ rel: "stylesheet", href, ...attributes })) {
      link.setAttribute(name, value);
    }
    return link;
  };
  // The type of the next load or error event at the element, which comes at once from this server.
  const ended = (element) =>
    new Promise((resolve) => {
      element.onload = element.onerror = (event) => resolve(event.type);
      setTimeout(resolve, 1000, "no event");
    });
  const add = async (element) => {
    const end = ended(element);
    document.head.append(element);
    return await end;
  };
  const texts = (sheet) => attempt(() => Array.from(sheet.cssRules, (rule) => rule.cssText));
  const describe = (sheet) =>
    sheet && {
      href: url(sheet.href), title: sheet.title, media: sheet.media.mediaText, disabled: sheet.disabled,
      owner: sheet.ownerNode && sheet.ownerNode.localName, ownerRule: String(sheet.ownerRule),
      parent: sheet.parentStyleSheet && url(sheet.parentStyleSheet.href), rules: texts(sheet),
    };
  const describeImport = (rule) => ({
    type: rule.type, href: rule.href, media: rule.media.mediaText, layerName: rule.layerName,
    supportsText: rule.supportsText, cssText: rule.cssText, sheet: describe(rule.styleSheet),
  });

  await run("a link's sheet", async () => {
    const link = makeLink("plain.css", { title: "T", media: "Screen" });
    const alone = link.sheet;
    const end = add(link);
    const loading = [link.sheet, document.styleSheets.length];
    return [
      alone, loading, await end, describe(link.sheet), link.sheet === link.sheet, link.sheet.ownerNode === link,
      document.styleSheets[0] === link.sheet,
    ];
  });
  await run("a link's sheet after a redirect", async () => {
    const link = makeLink("redirect.css");
    return [await add(link), describe(link.sheet), describe(link.sheet.cssRules[0].styleSheet)];
  });
  await run("sheets that fail to load or are of another type", async () => {
    const record = [];
    for (const href of ["missing.css", "text.css", "data:text/css,a{}", "http://[/", ""]) {
      const link = makeLink(href);
      const end = add(link);
      const loads = href !== "" && href !== "http://[/";
      record.push([href, loads && (await end), describe(link.sheet), document.styleSheets.length]);
      link.remove();
    }
    return record;
  });
  await run("a sheet of another origin", async () => {
    const link = makeLink(`${other}/plain.css`, { title: "t" });
    const end = await add(link);
    const { sheet } = link;
    return [
      end, describe(sheet), attempt(() => sheet.rules), attempt(() => sheet.insertRule("", 9)),
      attempt(() => sheet.insertRule()), attempt(() => sheet.deleteRule(9)), attempt(() => sheet.addRule()),
      attempt(() => sheet.removeRule()), (sheet.disabled = true), (sheet.media.mediaText = "print"),
      document.styleSheets[0] === sheet,
    ];
  });
  await run("a sheet of another origin that CORS allows", async () => {
    const link = makeLink(`${other}/cors.css`, { crossorigin: "" });
    return [await add(link), describe(link.sheet)];
  });
  await run("imports", async () => {
    const link = makeLink("imports.css");
    const end = await add(link);
    const [rule] = link.sheet.cssRules;
    return [
      end, Array.from(link.sheet.cssRules, (each) => (each.type === 3 ? describeImport(each) : each.cssText)),
      rule.styleSheet === rule.styleSheet, rule.media === rule.styleSheet.media,
      rule.styleSheet.ownerRule === rule, rule.styleSheet.parentStyleSheet === link.sheet,
      describeImport(rule.styleSheet.cssRules[0]), document.styleSheets.length,
      attempt(() => Object.keys(Object.getPrototypeOf(rule))),
    ];
  });
  await run("the media of an import", async () => {
    const style = document.createElement("style");
    style.textContent = "@import 'plain.css' print;";
    await add(style);
    const [rule] = style.sheet.cssRules;
    const record = [];
    for (const change of [
      () => (rule.media = "screen"),
      () => rule.media.appendMedium("tty"),
      () => (rule.styleSheet.media.mediaText = ""),
    ]) {
      change();
      record.push([rule.cssText, rule.styleSheet.media.mediaText, style.sheet.cssRules[0] === rule]);
    }
    return record;
  });
  await run("an import that a script inserts", async () => {
    const record = [];
    const link = makeLink("plain.css");
    const importing = makeLink("redirect.css");
    const style = document.createElement("style");
    const same = document.createElement("style");
    const again = document.createElement("style");
    same.textContent = again.textContent = "f { }";
    for (const element of [link, importing, style, same, again]) {
      await add(element);
      const { sheet } = element;
      const end = ended(element);
      const index = sheet.insertRule("@import 'cors.css' screen;");
      const [rule] = sheet.cssRules;
      const loading = [index, rule.styleSheet, document.styleSheets.length, element.sheet === sheet];
      record.push([loading, await end, describeImport(rule), document.styleSheets.length, texts(sheet)]);
      element.remove();
    }
    return record;
  });
  await run("an import that a script inserts into a link's sheet", async () => {
    const record = [];
    const names = ["empty", "unknown-first", "unknown-second", "charset", "charset-bad", "charset-wrong"];
    for (const href of names.map((name) => `${name}.css`)) {
      const link = makeLink(href);
      await add(link);
      const end = ended(link);
      link.sheet.insertRule("@import 'cors.css';");
      record.push([href, await end, texts(link.sheet)]);
      link.remove();
    }
    return record;
  });
  await run("an import that a script inserts into an imported sheet", async () => {
    const link = makeLink("redirect.css");
    await add(link);
    const record = [document.styleSheets.length];
    const { styleSheet } = link.sheet.cssRules[0];
    const end = ended(link);
    styleSheet.insertRule("@import 'cors.css';");
    record.push(document.styleSheets.length, await end, document.styleSheets.length);
    record.push(describe(styleSheet.cssRules[0].styleSheet));
    document.head.append(document.createElement("style"));
    return [...record, document.styleSheets.length];
  });
  await run("an import that a script inserts into one of two equal inline sheets", async () => {
    const record = [];
    const insert = async (style, rule = "@import 'cors.css';") => {
      const end = ended(style);
      style.sheet.insertRule(rule);
      record.push([await end, texts(style.sheet)]);
    };
    const make = async (text) => {
      const style = document.createElement("style");
      style.textContent = text;
      await add(style);
      return style;
    };
    // The first alone, and the second once the first's sheet has changed.
    await insert(await make("x1 { }"));
    await insert(await make("x1 { }"));
    // One of two, a third of that text while the first has its sheet as it came, and the first, twice.
    const [first, second] = [await make("x2 { }"), await make("x2 { }")];
    const third = await make("x3 { }");
    await insert(second);
    await insert(await make("x2 { }"));
    await insert(first);
    await insert(first, "@import 'plain.css';");
    await insert(third);
    // One that moves, and the sheets of texts that start with no rule.
    const moved = await make("x4 { }");
    await add(moved);
    await insert(moved);
    await make("");
    await insert(await make(""));
    await make("@x; x5 { }");
    await insert(await make("@x; x5 { }"));
    // One of another base URL.
    await make("x6 { }");
    const base = document.createElement("base");
    base.href = "sub/";
    document.head.append(base);
    await insert(await make("x6 { }"));
    return record;
  });
  await run("whether an import that a script inserts blocks rendering", async () => {
    const frame = document.createElement("iframe");
    frame.src = "blocking.html";
    await add(frame);
    const { contentDocument: inner, contentWindow: window } = frame;
    const status = (name) => window.performance.getEntriesByName(new URL(name, inner.URL).href)[0]?.renderBlockingStatus;
    const record = [status("plain.css")];
    for (const [i, { sheet }] of [...inner.querySelectorAll("link, style")].entries()) {
      sheet.insertRule(`@import 'cors.css?${i}';`);
      for (let j = 0; j < 100 && !status(`cors.css?${i}`); j++) {
        await new Promise((resolve) => setTimeout(resolve, 10));
      }
      record.push(status(`cors.css?${i}`));
    }
    return record;
  });
  await run("a change in another tree while an import of an import loads", async () => {
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "open" });
    root.append(document.createElement("style"));
    document.head.append(host);
    const link = makeLink("redirect.css");
    await add(link);
    const counts = () => [document.styleSheets.length, root.styleSheets.length];
    const record = [counts()];
    const { styleSheet } = link.sheet.cssRules[0];
    styleSheet.insertRule("@import 'cors.css';");
    record.push(counts());
    root.firstChild.sheet.insertRule("a { }");
    record.push(counts());
    root.append(document.createElement("style"));
    record.push(counts());
    document.head.append(document.createElement("style"));
    record.push(counts());
    return record;
  });
  await run("the base URL of an import", async () => {
    const base = document.createElement("base");
    base.href = "sub/";
    const style = document.createElement("style");
    document.head.append(base);
    await add(style);
    base.remove();
    const end = ended(style);
    style.sheet.insertRule("@import 'plain.css?\u00e9';");
    return [await end, url(style.sheet.cssRules[0].styleSheet.href)];
  });
  await run("scripts after an import that a script inserts", async () => {
    const record = [];
    for (const href of ["import.html", "import-deleted.html"]) {
      const frame = document.createElement("iframe");
      frame.src = href;
      window.ran = false;
      const end = ended(frame);
      document.head.append(frame);
      record.push([href, await end, window.ran, frame.contentDocument.readyState]);
      frame.remove();
    }
    return record;
  });
  await run("an import that fails", async () => {
    const style = document.createElement("style");
    style.textContent = "@import 'missing.css';";
    const ends = [await add(style), describeImport(style.sheet.cssRules[0])];
    const end = ended(style);
    style.sheet.insertRule("@import 'plain.css';", 1);
    return [...ends, await end, describeImport(style.sheet.cssRules[1])];
  });
  await run("an import that goes while it loads", async () => {
    const style = document.createElement("style");
    await add(style);
    const { sheet } = style;
    const end = ended(style);
    sheet.insertRule("@import 'plain.css';");
    const [rule] = sheet.cssRules;
    sheet.deleteRule(0);
    const deleted = [rule.parentStyleSheet, rule.styleSheet, rule.cssText, texts(sheet)];
    sheet.insertRule("@import 'sub/plain.css';");
    return [deleted, await end, describe(sheet.cssRules[0].styleSheet)];
  });
  await run("the sheet of an import that went while it loaded", async () => {
    const gone = async (document, href) => {
      const { sheet } = document.querySelector("style");
      sheet.insertRule(`@import '${href}';`);
      const [rule] = sheet.cssRules;
      sheet.deleteRule(0);
      for (let i = 0; i < 100 && !rule.styleSheet; i++) {
        await new Promise((resolve) => setTimeout(resolve, 10));
      }
      const { styleSheet } = rule;
      return [
        describeImport(rule), styleSheet && styleSheet.ownerRule === rule,
        styleSheet && attempt(() => String(styleSheet.cssRules[0].styleSheet)),
      ];
    };
    await add(document.createElement("style"));
    const record = [await gone(document, "redirect.css"), await gone(document, "missing.css")];
    const frame = document.createElement("iframe");
    frame.src = "quirks.html";
    await add(frame);
    const inner = frame.contentDocument;
    record.push(inner.compatMode, await gone(inner, "text.css"));
    const { sheet } = inner.querySelector("style");
    sheet.insertRule("@import 'text.css?kept';");
    await ended(inner.querySelector("style"));
    return [...record, describe(sheet.cssRules[0].styleSheet)];
  });
  await run("the place of an import", async () => {
    const style = document.createElement("style");
    style.textContent = "@layer a; b { }";
    await add(style);
    const { sheet } = style;
    const end = ended(style);
    const record = ["@import 'plain.css';", "@import 'sub/plain.css';", "@layer c;", "@namespace 'd';"].map(
      (text) => [0, 1, 2].map((index) => [attempt(() => sheet.insertRule(text, index)), texts(sheet)]));
    return [record, await end];
  });
  await run("an import of another origin", async () => {
    const style = document.createElement("style");
    style.textContent = `@import '${other}/plain.css';`;
    const end = await add(style);
    const { sheet } = style;
    return [end, sheet.cssRules.length, describe(sheet.cssRules[0].styleSheet)];
  });
  await run("a sheet that nothing owns imports nothing", async () => {
    const link = makeLink("plain.css");
    await add(link);
    const { sheet } = link;
    link.remove();
    const index = sheet.insertRule("@import 'never.css';");
    const [rule] = sheet.cssRules;
    await fetch("plain.css");
    return [link.sheet, index, describe(sheet), rule.styleSheet, document.styleSheets.length];
  });
  await run("a link that a script disables and enables", async () => {
    const link = makeLink("plain.css");
    await add(link);
    const { sheet } = link;
    link.disabled = true;
    const disabled = [link.sheet, sheet.ownerNode, sheet.disabled, document.styleSheets.length];
    const end = ended(link);
    link.disabled = false;
    const enabled = [link.sheet, document.styleSheets.length];
    return [disabled, enabled, await end, describe(link.sheet), link.sheet === sheet];
  });
  await run("a link that changes", async () => {
    const link = makeLink("plain.css", { title: "a" });
    await add(link);
    const { sheet } = link;
    const record = [];
    link.title = "b";
    link.media = "PRINT";
    record.push(describe(sheet), link.sheet === sheet);
    const end = ended(link);
    link.href = "sub/plain.css";
    record.push(link.sheet === sheet, document.styleSheets.length, await end, describe(link.sheet), sheet.ownerNode);
    link.rel = "a";
    record.push(link.sheet, document.styleSheets.length);
    return record;
  });
  await run("an alternate sheet", async () => {
    const link = makeLink("plain.css", { rel: "alternate stylesheet", title: "t" });
    return [await add(link), describe(link.sheet), document.styleSheets.length];
  });

  return JSON.stringify(cases);
})
