// Constructed style sheets and adoptedStyleSheets, which tests/test_page_cssom_constructed.py runs in the Page program
// and compares with what Chrome 157 gave for the same script, in tests/data/cssom_constructed_cases.json. Its value is
// a promise of the record as JSON: what each case gave, by name.

(async () => {
  "use strict";
  const cases = {};
  const names = new Map();
  const describe = (value) => {
    if (value === undefined) {
      return "<undefined>";
    }
    if (typeof value === "symbol" || typeof value === "function" || typeof value === "bigint") {
      return `<${typeof value}>`;
    }
    if (value === null || typeof value !== "object") {
      return value;
    }
    if (names.has(value)) {
      return `<${names.get(value)}>`;
    }
    if (Array.isArray(value)) {
      return value.map(describe);
    }
    return Object.getPrototypeOf(value) === Object.prototype
      ? Object.fromEntries(Object.entries(value).map(([name, member]) => [name, describe(member)]))
      : `<${Object.prototype.toString.call(value)}>`;
  };
  const attempt = (f) => {
    try {
      return f();
    } catch (e) {
      return `threw ${e.name}: ${e.message}`;
    }
  };
  const rejection = (promise) => promise.then((value) => describe(value), (e) => `rejected ${e.name}: ${e.message}`);
  const run = async (name, f) => {
    let value;
    try {
      value = await f();
    } catch (e) {
      value = `threw ${e.name}: ${e.message}`;
    }
    cases[name] = describe(value);
    names.clear();
    document.adoptedStyleSheets = [];
    document.head.textContent = "";
    document.body.textContent = "";
  };
  const named = (name, value) => {
    names.set(value, name);
    return value;
  };
  const sheetOf = (text, options) => {
    const sheet = new CSSStyleSheet(options);
    sheet.replaceSync(text);
    return sheet;
  };
  const textOf = (sheet) => [...sheet.cssRules].map((rule) => rule.cssText).join(" ");

  // The constructor.
  await run("a new sheet", () => {
    const sheet = new CSSStyleSheet();
    return [
      String(sheet), sheet.type, sheet.href, sheet.ownerNode, sheet.ownerRule, sheet.parentStyleSheet, sheet.title,
      sheet.media.length, sheet.media.mediaText, sheet.disabled, sheet.cssRules.length, sheet.rules === sheet.cssRules,
      sheet.cssRules === sheet.cssRules, CSSStyleSheet.length, document.styleSheets.length,
      attempt(() => CSSStyleSheet()), attempt(() => new StyleSheet()),
    ];
  });

  await run("the options", () => [
    undefined, null, {}, { media: "print" }, { media: "PRINT,  screen and (min-width:1px)" }, { media: "" }, { media: "(" },
    { media: null }, { media: undefined }, { media: 1 }, { disabled: true }, { disabled: 0 }, { disabled: "a" },
    { alternate: true }, { title: "a" }, { baseURL: "http://other.test/" }, { baseURL: "http://a b/" }, 1, "print", [],
  ].map((options) => attempt(() => {
    const sheet = new CSSStyleSheet(options);
    return [sheet.media.mediaText, sheet.disabled, sheet.title, sheet.href];
  })));

  await run("a media list as an option", () => {
    const style = document.createElement("style");
    style.media = "print, screen";
    document.head.append(style);
    const { media } = style.sheet;
    const sheet = new CSSStyleSheet({ media });
    const before = [sheet.media === media, sheet.media.mediaText];
    sheet.media.appendMedium("tty");
    media.mediaText = "all";
    sheet.disabled = true;
    return [before, sheet.media.mediaText, media.mediaText, sheet.disabled];
  });

  await run("the order in which the options are read", () => {
    const read = [];
    new CSSStyleSheet({
      get media() { read.push("media"); return { toString() { read.push("media's text"); return "all"; } }; },
      get disabled() { read.push("disabled"); },
      get alternate() { read.push("alternate"); },
      get baseURL() { read.push("baseURL"); },
    });
    return read;
  });

  // Their rules.
  await run("replaceSync()", () => {
    const sheet = new CSSStyleSheet();
    return [
      "a { color: red }", "", "a { } b { } @media print { c { } }", "nonsense", "@import 'a.css'; a { }", "@import 'a.css';",
      "@charset 'utf-8'; a { }", "@namespace a url(b); a|c { }", "@namespace a url(b); @import 'c.css'; d { }",
      "@layer a; @import 'b.css'; c { }", "</style> a { }", "a { color: red", undefined, null, 1,
    ].map((text) => [attempt(() => sheet.replaceSync(text)), sheet.cssRules.length, textOf(sheet)]);
  });

  await run("rules after replaceSync()", () => {
    const sheet = sheetOf("a { color: red } @media print { b { } }");
    const { cssRules } = sheet;
    const [rule, group] = cssRules;
    const [inner] = group.cssRules;
    sheet.replaceSync("c { } d { }");
    rule.style.color = "blue";
    rule.selectorText = "x";
    inner.selectorText = "y";
    return [
      cssRules === sheet.cssRules, cssRules.length, rule.parentStyleSheet, rule.cssText, group.parentStyleSheet,
      inner.parentRule === group, inner.parentStyleSheet, inner.cssText, textOf(sheet), cssRules[0] === sheet.cssRules[0],
    ];
  });

  await run("replace()", async () => {
    const sheet = named("sheet", new CSSStyleSheet());
    const log = [];
    const promise = sheet.replace("a { }");
    log.push(textOf(sheet), String(promise), promise === sheet.replace("b { }"), textOf(sheet));
    promise.then((value) => log.push(["first", describe(value), textOf(sheet)]));
    Promise.resolve().then(() => log.push("microtask"));
    log.push(await rejection(sheet.replace("@import 'a.css'; c { }")), textOf(sheet));
    log.push(attempt(() => String(sheet.replace())));
    log.push(await rejection(sheet.replace()));
    return log;
  });

  await run("a sheet that is not constructed", async () => {
    const style = document.createElement("style");
    style.textContent = "a { }";
    document.head.append(style);
    const { sheet } = style;
    return [
      attempt(() => sheet.replaceSync("b { }")), await rejection(sheet.replace("b { }")), textOf(sheet),
      attempt(() => { document.adoptedStyleSheets = [sheet]; }), attempt(() => document.adoptedStyleSheets.push(sheet)),
      document.adoptedStyleSheets.length,
    ];
  });

  await run("insertRule() and deleteRule()", () => {
    const sheet = sheetOf("a { }");
    return [
      attempt(() => sheet.insertRule("b { }")), attempt(() => sheet.insertRule("c { }", 2)),
      attempt(() => sheet.insertRule("@import 'a.css';")), attempt(() => sheet.insertRule("@import 'a.css';", 3)),
      attempt(() => sheet.insertRule("@import 'a.css';", 9)), attempt(() => sheet.insertRule("@namespace a url(b);")),
      attempt(() => sheet.insertRule("nonsense")), attempt(() => sheet.deleteRule(9)),
      attempt(() => sheet.deleteRule(0)), attempt(() => sheet.addRule("d", "color: red")), textOf(sheet),
      attempt(() => new CSSStyleSheet().insertRule("@import 'a.css';")),
      attempt(() => new CSSStyleSheet().insertRule("@namespace a url(b);")),
    ];
  });

  await run("two sheets of the same text", () => {
    const [a, b] = [sheetOf("a { color: red }"), sheetOf("a { color: red }")];
    a.cssRules[0].style.color = "blue";
    b.insertRule("b { }");
    return [textOf(a), textOf(b), textOf(sheetOf("a { color: red }")), a.cssRules[0] === b.cssRules[0]];
  });

  // adoptedStyleSheets.
  await run("the array", () => {
    const array = document.adoptedStyleSheets;
    const descriptor = Object.getOwnPropertyDescriptor(Document.prototype, "adoptedStyleSheets");
    return [
      array === document.adoptedStyleSheets, Array.isArray(array), Object.prototype.toString.call(array),
      Object.getPrototypeOf(array) === Array.prototype, array.length, array.constructor === Array, JSON.stringify(array),
      typeof descriptor.get, typeof descriptor.set, descriptor.enumerable, descriptor.configurable,
      Object.getOwnPropertyDescriptor(ShadowRoot.prototype, "adoptedStyleSheets") !== undefined,
      Object.isExtensible(array), attempt(() => Object.freeze(array)), attempt(() => Object.preventExtensions(array)),
      Reflect.preventExtensions(array), attempt(() => Object.seal(array)), Object.isFrozen(array),
    ];
  });

  await run("the array's own properties", () => {
    const [a, b] = [named("a", new CSSStyleSheet()), named("b", new CSSStyleSheet())];
    document.adoptedStyleSheets = [a, b];
    const array = document.adoptedStyleSheets;
    array.extra = 1;
    array[Symbol.for("s")] = 2;
    const of = (key) => Object.getOwnPropertyDescriptor(array, key);
    const result = [
      Reflect.ownKeys(array).map(String), Object.keys(array), [...array], of("0"), of("2"), of("length"), of("extra"),
      "0" in array, "2" in array, "length" in array, "extra" in array, "push" in array, "none" in array, "-1" in array,
      array[2], array[-1], array["00"], array.at(-1), array.extra, array[Symbol.for("s")], array["4294967295"],
    ];
    delete array.extra;
    delete array[Symbol.for("s")];
    return [...result, Reflect.ownKeys(array)];
  });

  const changes = (writes) => {
    const [a, b, c] = ["a", "b", "c"].map((name) => named(name, new CSSStyleSheet()));
    return writes.map((write) => {
      document.adoptedStyleSheets = [a, b];
      const result = attempt(() => write(document.adoptedStyleSheets, { a, b, c }));
      return [result, [...document.adoptedStyleSheets]];
    });
  };

  await run("writes by index", () => changes([
    (array, { c }) => Reflect.set(array, "2", c),
    (array, { c }) => Reflect.set(array, "0", c),
    (array, { a }) => Reflect.set(array, "1", a),
    (array, { c }) => Reflect.set(array, "3", c),
    (array, { c }) => { array[3] = c; },
    (array) => Reflect.set(array, "0", {}),
    (array) => Reflect.set(array, "0", null),
    (array) => Reflect.set(array, "5", null),
    (array) => Reflect.set(array, "0", undefined),
    (array) => Reflect.set(array, "2", 1),
    (array, { c }) => Reflect.set(array, "4294967295", c),
    (array, { c }) => { const inherits = Object.create(array); inherits[0] = c; return Reflect.ownKeys(inherits); },
  ]));

  await run("deletes", () => changes([
    (array) => Reflect.deleteProperty(array, "0"),
    (array) => Reflect.deleteProperty(array, "1"),
    (array) => Reflect.deleteProperty(array, "2"),
    (array) => Reflect.deleteProperty(array, "length"),
    (array) => Reflect.deleteProperty(array, "none"),
    (array) => { delete array[0]; },
  ]));

  await run("writes of the length", () => changes([
    (array) => Reflect.set(array, "length", 0),
    (array) => Reflect.set(array, "length", 1),
    (array) => Reflect.set(array, "length", 2),
    (array) => Reflect.set(array, "length", 3),
    (array) => Reflect.set(array, "length", "1"),
    (array) => Reflect.set(array, "length", -1),
    (array) => Reflect.set(array, "length", 1.5),
    (array) => Reflect.set(array, "length", "a"),
    (array) => Reflect.set(array, "length", {}),
    (array) => Reflect.set(array, "length", undefined),
    (array) => Reflect.set(array, "length", null),
    (array) => Reflect.set(array, "length", Symbol()),
    (array) => Reflect.set(array, "length", 4294967296),
    (array) => {
      const read = [];
      const result = attempt(() => Reflect.set(array, "length", { valueOf() { read.push("valueOf"); return 1; } }));
      return [result, read];
    },
    (array) => { array.length = 5; },
  ]));

  await run("definitions", () => changes([
    (array, { c }) => Reflect.defineProperty(array, "0", { value: c }),
    (array, { c }) => Reflect.defineProperty(array, "0", { value: c, writable: false }),
    (array, { c }) => Reflect.defineProperty(array, "0", { value: c, enumerable: false }),
    (array, { c }) => Reflect.defineProperty(array, "0", { value: c, configurable: false }),
    (array, { c }) => Reflect.defineProperty(array, "0", { value: c, writable: true, enumerable: true, configurable: true }),
    (array) => Reflect.defineProperty(array, "0", { get() {} }),
    (array) => Reflect.defineProperty(array, "0", {}),
    (array) => Reflect.defineProperty(array, "0", { writable: true }),
    (array, { c }) => Reflect.defineProperty(array, "3", { value: c }),
    (array) => Reflect.defineProperty(array, "0", { value: 1 }),
    (array) => Reflect.defineProperty(array, "length", { value: 1 }),
    (array) => Reflect.defineProperty(array, "length", { value: 9 }),
    (array) => Reflect.defineProperty(array, "length", { writable: false }),
    (array) => Reflect.defineProperty(array, "length", {}),
    (array) => Reflect.defineProperty(array, "length", { value: 1, configurable: true }),
    (array) => Reflect.defineProperty(array, "none", { value: 1, configurable: true }),
    (array) => attempt(() => Reflect.defineProperty(array, "other", { value: 1 })),
    (array) => attempt(() => Object.defineProperty(array, "0", { value: 1 })),
  ]));

  // V8 reads a descriptor's `set` last, and gives the array an object of what it read, which inherits the rest from
  // Object.prototype.
  const define = (array, key, fields, name, value) => {
    const descriptor = new Proxy(fields, {
      has(target, field) {
        if (field === "set") {
          Object.prototype[name] = value;
        }
        return Object.hasOwn(target, field);
      },
    });
    try {
      return Reflect.defineProperty(array, key, descriptor);
    } finally {
      delete Object.prototype[name];
    }
  };
  for (const key of ["0", "length", "other"]) {
    await run(`definitions of ${key} whose descriptor changes`, () => changes([
      (array) => define(array, key, {}, "get", 1),
      (array) => define(array, key, {}, "get", {}),
      (array) => define(array, key, {}, "get", undefined),
      (array) => define(array, key, {}, "get", () => 5),
      (array) => define(array, key, {}, "set", 1),
      (array) => define(array, key, {}, "set", undefined),
      (array) => define(array, key, { get: undefined }, "set", 1),
      (array) => define(array, key, { get: undefined }, "value", 1),
      (array) => define(array, key, { get: undefined }, "writable", false),
      (array) => define(array, key, {}, "value", 1),
      (array) => define(array, key, { value: 1 }, "get", undefined),
      (array) => define(array, key, { value: 1 }, "enumerable", false),
    ]));
  }

  await run("lookups whose descriptor inherits a field", () => {
    const array = document.adoptedStyleSheets;
    document.adoptedStyleSheets = [new CSSStyleSheet()];
    const look = (key, name, value) => {
      Object.prototype[name] = value;
      try {
        return Reflect.ownKeys(Reflect.getOwnPropertyDescriptor(array, key) ?? {});
      } catch (e) {
        return `threw ${e.name}: ${e.message}`;
      } finally {
        delete Object.prototype[name];
      }
    };
    const record = ["0", "length", "1"].map((key) => [
      key, look(key, "get", undefined), look(key, "get", 1), look(key, "set", () => {}), look(key, "value", 2),
    ]);
    document.adoptedStyleSheets = [];
    return record;
  });

  await run("the array's methods", () => changes([
    (array, { c }) => array.push(c),
    (array, { a }) => array.push(a, a),
    (array) => array.push(1),
    (array) => array.push(),
    (array) => array.pop(),
    (array) => array.shift(),
    (array, { c }) => array.unshift(c),
    (array, { c }) => array.splice(0, 1, c),
    (array, { c }) => array.splice(1, 0, c),
    (array) => array.reverse() === array,
    (array) => array.sort(() => 1) === array,
    (array, { c }) => array.fill(c) === array,
    (array, { c }) => array.concat([c]),
    (array) => [Array.isArray(array.slice()), array.slice(1)],
    (array, { b, c }) => [array.indexOf(b), array.includes(c), array.map((sheet) => sheet === b)],
    (array) => array.copyWithin(0, 1) === array,
  ]));

  await run("assignments", () => changes([
    (array, { c }) => { document.adoptedStyleSheets = [c]; return array === document.adoptedStyleSheets; },
    (array, { a }) => { document.adoptedStyleSheets = [a, a]; },
    (array, { c }) => { document.adoptedStyleSheets = new Set([c]); },
    (array, { a, b }) => { document.adoptedStyleSheets = [b, a, b]; },
    (array) => { document.adoptedStyleSheets = array; },
    (array) => { document.adoptedStyleSheets = null; },
    () => { document.adoptedStyleSheets = undefined; },
    () => { document.adoptedStyleSheets = 1; },
    () => { document.adoptedStyleSheets = {}; },
    () => { document.adoptedStyleSheets = ""; },
    (array, { c }) => { document.adoptedStyleSheets = [c, 1]; },
    (array, { c }) => { document.adoptedStyleSheets = [c, null]; },
    (array, { c }) => {
      const style = document.createElement("style");
      document.head.append(style);
      document.adoptedStyleSheets = [c, style.sheet];
    },
    () => { document.adoptedStyleSheets = { [Symbol.iterator]() { throw new Error("iterator"); } }; },
  ]));

  await run("a shadow root's", () => {
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "open" });
    const sheet = named("sheet", sheetOf("a { }"));
    const results = [root.adoptedStyleSheets === document.adoptedStyleSheets, root.adoptedStyleSheets];
    root.adoptedStyleSheets.push(sheet);
    document.adoptedStyleSheets = [sheet];
    document.body.append(host);
    results.push(root.adoptedStyleSheets, root.styleSheets.length, document.styleSheets.length);
    host.remove();
    results.push(root.adoptedStyleSheets, document.adoptedStyleSheets);
    const clonable = document.createElement("div");
    clonable.attachShadow({ mode: "open", clonable: true }).adoptedStyleSheets = [sheet];
    results.push(clonable.cloneNode(true).shadowRoot.adoptedStyleSheets);
    return results;
  });

  await run("sheets of other documents", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const { contentWindow: window_, contentDocument: document_ } = frame;
    const theirs = named("theirs", new window_.CSSStyleSheet());
    const ours = named("ours", new CSSStyleSheet());
    const results = [
      attempt(() => { document.adoptedStyleSheets = [theirs]; }), document.adoptedStyleSheets.length,
      attempt(() => { document_.adoptedStyleSheets = [ours]; }), attempt(() => document_.adoptedStyleSheets.push(theirs)),
      document_.adoptedStyleSheets.length, document_.adoptedStyleSheets instanceof Array,
      document_.adoptedStyleSheets instanceof window_.Array,
    ];
    const created = document.implementation.createHTMLDocument("");
    results.push(
      attempt(() => { created.adoptedStyleSheets = [ours]; }), created.adoptedStyleSheets.length,
      created.adoptedStyleSheets === created.adoptedStyleSheets,
    );
    frame.remove();
    results.push(
      attempt(() => new window_.CSSStyleSheet().cssRules.length), attempt(() => document_.adoptedStyleSheets.length),
      attempt(() => { theirs.replaceSync("a { }"); return textOf(theirs); }),
    );
    return results;
  });

  await run("a shadow root that moves to another document", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "open" });
    const sheet = named("sheet", sheetOf("a { }"));
    const array = root.adoptedStyleSheets;
    root.adoptedStyleSheets = [sheet, sheet];
    const results = [root.adoptedStyleSheets];
    frame.contentDocument.body.append(host);
    results.push(root.adoptedStyleSheets, array === root.adoptedStyleSheets, attempt(() => root.adoptedStyleSheets.push(sheet)));
    document.body.append(host);
    results.push(root.adoptedStyleSheets, attempt(() => root.adoptedStyleSheets.push(sheet)));
    const inner = document.createElement("div");
    const innerRoot = inner.attachShadow({ mode: "open" });
    innerRoot.adoptedStyleSheets = [sheet];
    root.append(inner);
    frame.contentDocument.adoptNode(host);
    results.push(root.adoptedStyleSheets, innerRoot.adoptedStyleSheets);
    return results;
  });

  await run("a shadow root that moves to a template", () => {
    const template = document.createElement("template");
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "open" });
    const sheet = named("sheet", sheetOf("a { }"));
    root.adoptedStyleSheets = [sheet];
    template.content.append(host);
    const results = [root.adoptedStyleSheets, attempt(() => root.adoptedStyleSheets.push(sheet))];
    document.body.append(host);
    results.push(root.adoptedStyleSheets, attempt(() => root.adoptedStyleSheets.push(sheet)));
    return results;
  });

  await run("a sheet that is refused in the place of another", () => {
    const style = document.createElement("style");
    document.head.append(style);
    const sheet = named("sheet", sheetOf("a { }"));
    const array = document.adoptedStyleSheets;
    array.push(sheet);
    return [attempt(() => { array[0] = style.sheet; }), array, attempt(() => array.pop()), array];
  });

  await run("the parent of a constructed sheet's rules", () => {
    const sheet = named("sheet", sheetOf("a { b { } }"));
    const [rule] = sheet.cssRules;
    return [
      rule.parentStyleSheet, rule.parentRule, rule.cssRules[0].parentStyleSheet, rule.style.parentRule === rule,
      rule.style.cssText,
    ];
  });

  await run("the namespaces of a text that another replaces", async () => {
    const texts = (sheet) => Array.from(sheet.cssRules, (rule) => rule.cssText);
    const record = [];
    const sheet = sheetOf('@namespace p "urn:a"; p|a { }');
    for (const text of ["p|b { } q|b { } *|c { }", '@namespace p "urn:b"; p|b { }', '@namespace "urn:c"; d { }']) {
      sheet.replaceSync(text);
      record.push(texts(sheet));
    }
    await sheet.replace("p|e { } e { } *|e { } |e { }");
    record.push(texts(sheet), sheet.insertRule("p|f { }"), attempt(() => sheet.insertRule("q|f { }")));
    const inserted = new CSSStyleSheet();
    inserted.insertRule('@namespace p "urn:a"');
    inserted.deleteRule(0);
    inserted.insertRule("p|g { }");
    record.push(texts(inserted));
    inserted.replaceSync("p|h { }");
    return [...record, texts(inserted)];
  });

  // A shadow tree with another inside it, each with an adopted sheet, and the colors that its elements have in the
  // document that they are in.
  const treeWithSheets = () => {
    const tree = { host: document.createElement("div"), inner: document.createElement("div") };
    tree.root = tree.host.attachShadow({ mode: "open" });
    tree.innerRoot = tree.inner.attachShadow({ mode: "open" });
    tree.root.append(document.createElement("span"), tree.inner);
    tree.innerRoot.append(document.createElement("span"));
    tree.sheet = sheetOf(":host { color: blue; } span { color: green; }");
    tree.innerSheet = sheetOf("span { color: purple; }");
    tree.root.adoptedStyleSheets = [tree.sheet];
    tree.innerRoot.adoptedStyleSheets = [tree.innerSheet];
    tree.colors = () => [tree.host, tree.root.firstChild, tree.inner, tree.innerRoot.firstChild].map(
      (element) => element.ownerDocument.defaultView.getComputedStyle(element).color,
    );
    return tree;
  };
  const red = ":host { color: red; } span { color: red; }";

  await run("the styles of a shadow tree whose host was out of the document", () => {
    const changes = {
      "no change": () => {},
      "another sheet": ({ root, sheet }) => { root.adoptedStyleSheets = [sheet, sheetOf(red)]; },
      "another sheet by push()": ({ root }) => { root.adoptedStyleSheets.push(sheetOf(red)); },
      "a sheet in the place of another": ({ root }) => { root.adoptedStyleSheets[0] = sheetOf(red); },
      "no sheet": ({ root }) => { root.adoptedStyleSheets = []; },
      "another sheet in the tree inside": ({ innerRoot }) => { innerRoot.adoptedStyleSheets = [sheetOf(red)]; },
      "no sheet in the tree inside": ({ innerRoot }) => { innerRoot.adoptedStyleSheets.length = 0; },
      "another rule": ({ sheet }) => { sheet.insertRule("span { color: red; }", 2); },
      "no rule": ({ sheet }) => { sheet.deleteRule(1); },
      "another declaration": ({ sheet }) => { sheet.cssRules[0].style.color = "red"; },
      "another text": ({ sheet, innerSheet }) => { sheet.replaceSync(red); innerSheet.replaceSync(red); },
      "a disabled sheet": ({ sheet }) => { sheet.disabled = true; },
      "other media": ({ sheet }) => { sheet.media.mediaText = "print"; },
    };
    return Object.fromEntries(Object.entries(changes).map(([name, change]) => {
      const tree = treeWithSheets();
      document.body.append(tree.host);
      const before = tree.colors();
      tree.host.remove();
      const out = tree.colors();
      change(tree);
      document.body.append(tree.host);
      const after = tree.colors();
      tree.host.remove();
      return [name, { before, out, after }];
    }));
  });

  await run("the styles of a shadow tree that moves in the document", () => {
    const parent = document.createElement("p");
    document.body.append(parent);
    const moves = {
      "append()": (host) => parent.append(host),
      "moveBefore()": (host) => parent.moveBefore(host, null),
    };
    return Object.fromEntries(Object.entries(moves).map(([name, move]) => {
      const tree = treeWithSheets();
      document.body.append(tree.host);
      const results = [tree.colors()];
      move(tree.host);
      results.push(tree.colors());
      tree.sheet.replaceSync(red);
      results.push(tree.colors());
      tree.host.remove();
      return [name, results];
    }));
  });

  await run("the styles of a shadow tree that moves to another document", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const { contentWindow: window_, contentDocument: document_ } = frame;
    const moves = {
      "append()": (host, to) => to.body.append(host),
      "adoptNode()": (host, to) => to.body.append(to.adoptNode(host)),
    };
    return Object.fromEntries(Object.entries(moves).map(([name, move]) => {
      const tree = treeWithSheets();
      document.body.append(tree.host);
      const results = [tree.colors()];
      move(tree.host, document_);
      results.push(tree.colors());
      const theirs = new window_.CSSStyleSheet();
      theirs.replaceSync(red);
      tree.root.adoptedStyleSheets = [theirs];
      results.push(tree.colors());
      move(tree.host, document);
      results.push(tree.colors());
      tree.root.adoptedStyleSheets = [tree.sheet];
      results.push(tree.colors());
      tree.host.remove();
      return [name, results];
    }));
  });

  return JSON.stringify(cases);
})();
