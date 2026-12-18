// The style sheets of style elements and their rules, which tests/test_page_cssom.py runs in the Page program and
// compares with what Chrome 157 gave for the same script, in tests/data/cssom_cases.json. Its value is the record as
// JSON: what each case gave, by name. A declaration stands only where no text of a rule shows it.

(() => {
  const cases = {};
  // A value as JSON has it, or the name of an object or of undefined in angle brackets. `known` names the objects of a
  // case.
  let known = new Map();
  const describe = (value) => {
    if (value === undefined) {
      return "<undefined>";
    }
    if (value === null || typeof value !== "object") {
      return value;
    }
    if (Array.isArray(value)) {
      return value.map(describe);
    }
    if (known.has(value)) {
      return `<${known.get(value)}>`;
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
  const run = (name, f) => {
    cases[name] = describe(attempt(f));
    known = new Map();
    document.head.textContent = "";
  };
  const addStyle = (text, attributes = {}, parent = document.head) => {
    const style = document.createElement("style");
    for (const [name, value] of Object.entries(attributes)) {
      style.setAttribute(name, value);
    }
    style.textContent = text;
    parent.append(style);
    return style;
  };
  const sheetOf = (text) => addStyle(text).sheet;
  const texts = (owner) => Array.from(owner.cssRules, (rule) => rule.cssText);
  // Each call and the rules after it.
  const steps = (owner, calls) => calls.map((call) => [attempt(() => call(owner)), texts(owner)]);

  // StyleSheetList.
  run("the sheets of the document", () => {
    const first = addStyle("a { }", { id: "first" });
    const second = addStyle("b { }");
    const list = document.styleSheets;
    known.set(first.sheet, "first's").set(second.sheet, "second's").set(list, "the list");
    return [
      list === document.styleSheets, list.length, list[0], list[1], list[2], list.item(0), list.item(2), list.first,
      list.namedItem, "first" in list, "0" in list, "2" in list, Object.keys(list), Object.getOwnPropertyNames(list),
      [...list], attempt(() => list.item()), String(list),
    ];
  });
  run("a name gives only a style element's sheet", () => {
    const list = document.styleSheets;
    const div = document.createElement("div");
    div.id = "a-div";
    document.head.append(div, document.createElement("style"));
    document.head.lastChild.title = "a-title";
    document.head.lastChild.setAttribute("name", "a-name");
    addStyle("", { id: "length" });
    return [list["a-div"], list["a-title"], list["a-name"], list.length, "a-div" in list, list[""]];
  });
  run("the sheets follow the tree", () => {
    const a = addStyle("a { }");
    const b = addStyle("b { }");
    const sheet = a.sheet;
    known.set(sheet, "a's").set(b.sheet, "b's");
    const before = [...document.styleSheets];
    document.head.append(a);
    known.set(a.sheet, "a's second");
    const moved = [...document.styleSheets];
    b.remove();
    return [before, moved, [...document.styleSheets], b.sheet, sheet.ownerNode, sheet === a.sheet];
  });
  run("the order of a document's sheets as elements move", () => {
    const [a, b, c] = ["a", "b", "c"].map((title) => addStyle("a { }", { title }));
    const order = () => Array.from(document.styleSheets, (sheet) => sheet.title).join(" ");
    const record = [order()];
    const step = (f) => {
      f();
      record.push(order());
    };
    const box = document.createElement("div");
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "open" });
    step(() => document.head.insertBefore(c, a));
    step(() => document.head.moveBefore(b, c));
    step(() => c.sheet.insertRule("b { }"));
    step(() => document.head.prepend(box));
    step(() => box.append(a));
    step(() => document.head.append(box));
    step(() => box.remove());
    step(() => box.append(b));
    step(() => document.head.prepend(box, host));
    step(() => root.append(c));
    record.push(Array.from(root.styleSheets, (sheet) => sheet.title).join(" "));
    step(() => host.before(c));
    record.push(root.styleSheets.length);
    step(() => (document.head.innerHTML = "<style title=d></style><p><style title=e></style></p>"));
    step(() => document.head.replaceChildren(...[...document.head.childNodes].reverse()));
    return record;
  });
  run("the sheets of a shadow root", () => {
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "open" });
    const style = addStyle("a { }", { title: "t", id: "i" }, root);
    const disconnected = [root.styleSheets.length, style.sheet];
    document.head.append(host);
    known.set(style.sheet, "the sheet");
    const list = root.styleSheets;
    const connected = [list.length, list[0], list.i, style.sheet.title, document.styleSheets.length];
    host.remove();
    return [disconnected, connected, list.length, style.sheet, list === root.styleSheets];
  });
  run("the sheets of a document of no window", () => {
    const other = document.implementation.createHTMLDocument("");
    const list = other.styleSheets;
    const first = addStyle("a { }", {}, other.head);
    const lengths = [list.length];
    const second = addStyle("b { }", {}, other.head);
    lengths.push(list.length);
    first.remove();
    lengths.push(list.length);
    return [lengths, first.sheet, texts(second.sheet), other.styleSheets === list];
  });

  // StyleSheet and the style element's members.
  run("the members of a sheet", () => {
    const style = addStyle("a { }", { title: "t", media: "screen, print" });
    const { sheet } = style;
    known.set(style, "the element").set(sheet.media, "its media").set(sheet.cssRules, "its rules");
    return [
      String(sheet), sheet.type, sheet.href, sheet.ownerNode, sheet.parentStyleSheet, sheet.ownerRule, sheet.title,
      sheet.media, sheet.media.mediaText, sheet.disabled, sheet.cssRules, sheet.rules, sheet === style.sheet,
    ];
  });
  run("a sheet without a title", () => [sheetOf("").title, addStyle("", { title: "" }).sheet.title]);
  run("a title that changes", () => {
    const style = addStyle("", { title: "a" });
    const { sheet } = style;
    const titles = [sheet.title];
    style.title = "b";
    titles.push(sheet.title);
    style.removeAttribute("title");
    titles.push(sheet.title);
    style.title = "c";
    titles.push(sheet.title, style.sheet === sheet);
    return titles;
  });
  run("media that changes", () => {
    const style = addStyle("", { media: "screen" });
    const { sheet } = style;
    const { media } = sheet;
    const texts = [media.mediaText];
    style.media = "PRINT, (min-width:1px)";
    texts.push(media.mediaText);
    sheet.media = "tty";
    texts.push(media.mediaText, style.media);
    style.removeAttribute("media");
    texts.push(media.mediaText, sheet.media === media, style.sheet === sheet);
    return texts;
  });
  run("disabled", () => {
    const style = document.createElement("style");
    style.disabled = true;
    const alone = style.disabled;
    document.head.append(style);
    const connected = [style.disabled, style.sheet.disabled];
    style.disabled = true;
    const disabled = [style.disabled, style.sheet.disabled, style.hasAttribute("disabled"), [...document.styleSheets]];
    style.sheet.disabled = 0;
    const enabled = [style.disabled, style.sheet.disabled];
    style.sheet.disabled = true;
    style.textContent = "a { }";
    return [alone, connected, disabled, enabled, style.disabled];
  });
  run("a sheet that its element lets go of", () => {
    const style = addStyle("a { }");
    const old = style.sheet;
    const rule = old.cssRules[0];
    style.append("b { }");
    known.set(old, "the old").set(style.sheet, "the new");
    old.insertRule("c { }", 1);
    return [old.ownerNode, rule.parentStyleSheet, texts(old), texts(style.sheet), [...document.styleSheets]];
  });
  run("a style element of another type", () => [
    addStyle("a { }", { type: "text/plain" }).sheet, addStyle("a { }", { type: "TEXT/CSS" }).sheet !== null,
    addStyle("a { }", { type: "text/css; a" }).sheet, addStyle("a { }", { type: "" }).sheet !== null,
  ]);
  run("a type that changes", () => {
    const style = addStyle("a { }");
    style.type = "text/plain";
    const none = [style.sheet, document.styleSheets.length];
    style.type = "text/css";
    return [none, texts(style.sheet)];
  });

  // The rules of a sheet.
  run("cssRules", () => {
    const sheet = sheetOf("a { } b { }");
    const list = sheet.cssRules;
    const [a, b] = list;
    known.set(list, "the list").set(a, "a").set(b, "b").set(sheet, "the sheet");
    const before = [
      list === sheet.cssRules, sheet.rules, list.length, list[0], list.item(1), list[2], list.item(2),
      Object.keys(list), attempt(() => list.item()), String(list), a.parentStyleSheet, a.parentRule,
    ];
    sheet.insertRule("c { }", 1);
    const inserted = [list.length, list[0], list[1].selectorText, list[2]];
    sheet.deleteRule(0);
    return [before, inserted, [list.length, list[1]], a.parentStyleSheet, a.parentRule, a.cssText, b.parentStyleSheet];
  });
  run("insertRule()", () =>
    steps(sheetOf("a { } b { }"), [
      (sheet) => sheet.insertRule("c { }"),
      (sheet) => sheet.insertRule("d { }", 3),
      (sheet) => sheet.insertRule("e { }", 5),
      (sheet) => sheet.insertRule("e { }", -1),
      (sheet) => sheet.insertRule("e { }", 1.9),
      (sheet) => sheet.insertRule(),
      (sheet) => sheet.insertRule(""),
      (sheet) => sheet.insertRule("e"),
      (sheet) => sheet.insertRule("f { } g { }"),
      (sheet) => sheet.insertRule("& { }"),
      (sheet) => sheet.insertRule("/**/ h { } /**/"),
      (sheet) => sheet.insertRule("i {"),
      (sheet) => sheet.insertRule("} { }"),
      (sheet) => sheet.insertRule("@charset 'utf-8';"),
      (sheet) => sheet.insertRule("@unknown { }"),
      (sheet) => sheet.insertRule("@media print { j { } }", 1),
    ]));
  run("deleteRule()", () =>
    steps(sheetOf("a { } b { } c { }"), [
      (sheet) => sheet.deleteRule(),
      (sheet) => sheet.deleteRule(3),
      (sheet) => sheet.deleteRule(-1),
      (sheet) => sheet.deleteRule(1),
      (sheet) => sheet.deleteRule("0"),
      (sheet) => sheet.deleteRule(0),
      (sheet) => sheet.deleteRule(0),
    ]));
  run("addRule() and removeRule()", () =>
    steps(sheetOf("a { }"), [
      (sheet) => sheet.addRule("b", ""),
      (sheet) => sheet.addRule("c", "", 0),
      (sheet) => sheet.addRule("d", "", 9),
      (sheet) => sheet.addRule(""),
      (sheet) => sheet.addRule("e,", ""),
      (sheet) => sheet.addRule("f { } g", ""),
      (sheet) => sheet.removeRule(),
      (sheet) => sheet.removeRule(1),
      (sheet) => sheet.removeRule(9),
    ]));
  run("addRule() of nothing", () => {
    const sheet = sheetOf("");
    return [sheet.addRule(), sheet.cssRules.length, sheet.cssRules[0].selectorText];
  });
  run("the order of statements", () =>
    steps(sheetOf("@layer a; @namespace b 'b'; @layer c;"), [
      (sheet) => sheet.insertRule("@namespace d 'd';", 2),
      (sheet) => sheet.insertRule("@namespace d 'd';", 0),
      (sheet) => sheet.insertRule("@layer e;", 1),
      (sheet) => sheet.insertRule("@layer e;", 0),
      (sheet) => sheet.insertRule("f { }", 0),
      (sheet) => sheet.insertRule("f { }", 9),
      (sheet) => sheet.insertRule("d|f { }", 5),
      (sheet) => sheet.insertRule("g|f { }", 5),
      (sheet) => sheet.insertRule("@namespace h 'h';", 1),
      (sheet) => sheet.deleteRule(1),
      (sheet) => sheet.deleteRule(0),
    ]));
  run("a namespace rule goes while no other rule stands", () =>
    steps(sheetOf("@namespace a 'a'; @namespace 'b';"), [
      (sheet) => sheet.insertRule("@namespace c 'c';", 2),
      (sheet) => sheet.insertRule("@namespace c 'c';", 0),
      (sheet) => sheet.deleteRule(1),
      (sheet) => sheet.insertRule("a|b { }", 2),
      (sheet) => sheet.deleteRule(0),
      (sheet) => sheet.deleteRule(2),
      (sheet) => sheet.deleteRule(0),
    ]));

  // The rules of each kind.
  const members = [
    "type", "cssText", "selectorText", "conditionText", "name", "nameList", "keyText", "length", "prefix",
    "namespaceURI", "syntax", "inherits", "initialValue",
  ];
  const describeRule = (rule) => {
    const record = { is: String(rule) };
    for (const name of members) {
      if (name in rule) {
        record[name] = rule[name];
      }
    }
    if ("media" in rule) {
      record.media = [String(rule.media), rule.media.mediaText, rule.media === rule.media];
    }
    if ("cssRules" in rule) {
      record.cssRules = [rule.cssRules === rule.cssRules, Array.from(rule.cssRules, describeRule)];
      record.parents = Array.from(rule.cssRules, (child) => [
        child.parentRule === rule, child.parentStyleSheet === rule.parentStyleSheet,
      ]);
    }
    return record;
  };
  for (const text of [
    "a { }", "A , .B>c{}", "a { & b { } > c { } }", "a { @media print { d { } } }", "::-webkit-none, a { }",
    "@media screen { }", "@media { a { } }", "@MEDIA  SCREEN and (Min-Width:1PX) , print{a{}b{}}",
    "@media not-a-medium, (unknown) { }", "@media screen { @media print { a { } } }",
    "@supports (display:block) { a { } }", "@supports not (  a : b ) { }", "@supports selector(a > b) { a { } }",
    "@layer { a { } }", "@layer a.b { }", "@layer a, b.c;", "@layer a { @layer b { } @layer c; }",
    "@starting-style { a { } }", "a { @starting-style { & { } } }",
    "@keyframes k { }", "@keyframes 'a k' { from { } 50%,TO { } }", "@-webkit-keyframes K { 0% { } }",
    "@keyframes 'none' { }", "@page { }", "@page :LEFT { }", "@page a:first { }",
    "@page a { @top-left { } @bottom-center { } }",
    "@font-face { }", "@namespace a url(b);", "@namespace 'c\"d';",
    "@property --a { syntax: '*'; inherits: false; }",
    "@property --B { inherits: TRUE; initial-value: 1px ; syntax: '<length>'; }",
  ]) {
    run(`the rule ${text}`, () => {
      const { cssRules } = sheetOf(text);
      return [cssRules.length, describeRule(cssRules[0])];
    });
  }
  run("a rule that does not parse", () =>
    ["a b c", "{ }", "a, { }", "@layer;", "@layer a, b { }", "@keyframes { }", "@keyframes none { }", "@page a b { }",
     "@page a, b { }", "@property a { syntax: '*'; inherits: false; }", "@property --a { inherits: false; }",
     "@property --a { syntax: '<length>'; inherits: false; }", "@namespace;", "@supports { }", "@top-left { }",
    ].map((text) => [text, texts(sheetOf(text))]));
  run("cssText set", () => {
    const sheet = sheetOf("a { }");
    sheet.cssRules[0].cssText = "b { }";
    return texts(sheet);
  });

  // The setters of rules.
  run("selectorText", () => {
    const sheet = sheetOf("@namespace n 'n'; a { b { c { } } }");
    const rule = sheet.cssRules[1];
    const child = rule.cssRules[0];
    known.set(child, "the child");
    const set = (target, text) => {
      target.selectorText = text;
      return [target.selectorText, sheet.cssRules[1].cssText];
    };
    return [
      ...["D , e>f", "", "g,", "n|h", "o|i", "& j", "> k", "::before"].map((text) => set(rule, text)),
      ...["l", "> m", "& + n", "o &", "p, > q", "", "r {"].map((text) => set(child, text)),
      rule.cssRules[0], sheet.cssRules[1] === rule, child.cssRules[0].selectorText,
    ];
  });
  run("selectorText of a page rule", () => {
    const [rule] = sheetOf("@page a { }").cssRules;
    return ["b:First", ":left", "", "c d", ":none", "e, f", null].map((text) => {
      rule.selectorText = text;
      return [rule.selectorText, rule.cssText];
    });
  });
  run("insertRule() of a group", () =>
    steps(sheetOf("@media print { a { } b { } }").cssRules[0], [
      (rule) => rule.insertRule("c { }"),
      (rule) => rule.insertRule("d { }", 3),
      (rule) => rule.insertRule("e { }", 5),
      (rule) => rule.insertRule("e", 0),
      (rule) => rule.insertRule("", 0),
      (rule) => rule.insertRule("@import 'e';", 0),
      (rule) => rule.insertRule("@namespace e 'e';", 0),
      (rule) => rule.insertRule("@layer e;", 0),
      (rule) => rule.insertRule("@media tty { f { } }", 1),
      (rule) => rule.insertRule("& { }", 0),
      (rule) => rule.insertRule("> g { }", 0),
      (rule) => rule.insertRule("e", 99),
      (rule) => rule.insertRule(),
      (rule) => rule.deleteRule(),
      (rule) => rule.deleteRule(99),
      (rule) => rule.deleteRule(0),
      (rule) => rule.deleteRule(0),
    ]));
  run("insertRule() of a style rule", () =>
    steps(sheetOf("a { b { } }").cssRules[0], [
      (rule) => rule.insertRule("c { }"),
      (rule) => rule.insertRule("> d { }", 2),
      (rule) => rule.insertRule("&.e { }", 9),
      (rule) => rule.insertRule("@media print { f { } }", 0),
      (rule) => rule.insertRule("@media print { > f { } & { } }", 0),
      (rule) => rule.insertRule("@layer g { }", 0),
      (rule) => rule.insertRule("@layer g;", 0),
      (rule) => rule.insertRule("@keyframes g { }", 0),
      (rule) => rule.insertRule("@font-face { }", 0),
      (rule) => rule.insertRule("@page { }", 0),
      (rule) => rule.insertRule("@starting-style { }", 0),
      (rule) => rule.insertRule("", 0),
      (rule) => rule.deleteRule(0),
      (rule) => rule.deleteRule(9),
    ]));
  run("the rules of a page rule", () =>
    steps(sheetOf("@page { @top-left { } }").cssRules[0], [
      (rule) => rule.insertRule("@top-right { }", 1),
      (rule) => rule.insertRule("a { }", 0),
      (rule) => rule.insertRule("@media print { }", 0),
      (rule) => rule.deleteRule(0),
      (rule) => rule.deleteRule(7),
    ]));
  // The kinds of rule, at any depth, with the selectors of those that have any. It stands in for the text of the rules
  // whose interfaces have members that are Known Gaps.
  const tree = (owner) =>
    Array.from(owner.cssRules, (rule) => {
      const name = [rule.constructor.name, rule.selectorText].filter((part) => part !== undefined).join(" ");
      return rule.cssRules === undefined ? name : [name, tree(rule)];
    });
  const treeSteps = (owner, calls) => calls.map((call) => [attempt(() => call(owner)), tree(owner)]);
  run("the kinds of rule", () => {
    const sheet = sheetOf(
      "@counter-style a { } @font-feature-values a { @swash { b: 1; } } @font-palette-values --a { } " +
      "@position-try --a { } @view-transition { } @function --a() { --b: 1; @media print { result: 1 } result: 2 } " +
      "@container a (width > 1px) { b { } c { @container (width > 1px) { d { } top: 1px } } } " +
      "@scope (a) to (b) { > c { } d { e { } } & f { } top: 1px; @layer g { h { } } }");
    return [tree(sheet), Array.from(sheet.cssRules, (rule) => rule.type)];
  });
  run("insertRule() of a container rule", () =>
    treeSteps(sheetOf("@container (width > 1px) { a { } }").cssRules[0], [
      (rule) => rule.insertRule("b { }", 1),
      (rule) => rule.insertRule("> c { }", 0),
      (rule) => rule.insertRule("top: 1px", 0),
      (rule) => rule.insertRule("@layer d { }", 0),
      (rule) => rule.insertRule("@import 'e';", 0),
      (rule) => rule.insertRule("@container foo bar { }", 0),
      (rule) => rule.cssRules[0].insertRule("@container e { f { } }"),
      (rule) => { rule.cssRules[1].selectorText = "g, h"; },
      (rule) => rule.deleteRule(0),
      (rule) => rule.deleteRule(9),
    ]));
  run("insertRule() of a scope rule", () =>
    treeSteps(sheetOf("@scope (a) { }").cssRules[0], [
      (rule) => rule.insertRule("b { }"),
      (rule) => rule.insertRule("> c { }"),
      (rule) => rule.insertRule("& d { }"),
      (rule) => rule.insertRule(":scope e { }"),
      (rule) => rule.insertRule("top: 1px"),
      (rule) => rule.insertRule("top: 1px; f { }"),
      (rule) => rule.insertRule("@layer f { }"),
      (rule) => rule.insertRule("@keyframes f { }"),
      (rule) => rule.insertRule("@scope (> g) to (& h) { > i { } }"),
      (rule) => rule.insertRule("@media print { > j { } top: 1px }"),
      (rule) => rule.insertRule("@namespace k 'k';"),
      (rule) => { rule.cssRules[0].cssRules[0].selectorText = "+ k"; },
      (rule) => rule.deleteRule(0),
    ]));
  run("insertRule() of a scope rule in a style rule", () => {
    const [style] = sheetOf("a { @scope (& b) { c { } } }").cssRules;
    return treeSteps(style.cssRules[0], [
      (rule) => rule.insertRule("> d { }"),
      (rule) => rule.insertRule("top: 1px"),
      (rule) => rule.insertRule("@container e { > f { } }"),
      (rule) => rule.insertRule("@layer e { }"),
      (rule) => rule.insertRule("@layer e;"),
      (rule) => rule.insertRule("@font-face { }"),
      (rule) => rule.cssRules[0].insertRule("@layer e { }"),
      (rule) => { rule.cssRules[0].cssRules[0].selectorText = "& g"; },
      () => { style.selectorText = "h"; },
      () => style.insertRule("@scope { i { } }"),
    ]).concat([tree(style)]);
  });
  // A rule that is inserted parses without what is around it, so a scope keeps what one in a style rule's text may not
  // hold.
  run("insertRule() of a scope rule with a rule that may not nest", () => {
    const inner = "@scope { @font-face { } i { } }";
    const [parsed] = sheetOf(`a { ${inner} }`).cssRules;
    const [style] = sheetOf("a { @scope { } }").cssRules;
    return [tree(parsed)].concat(treeSteps(style, [
      (rule) => rule.insertRule(inner),
      (rule) => rule.cssRules[1].insertRule(inner),
      (rule) => rule.cssRules[1].insertRule("@font-face { }"),
      (rule) => rule.insertRule("@media all { @font-face { } i { } }"),
    ]));
  });
  run("insertRule() of a function rule", () =>
    treeSteps(sheetOf("@function --a() { result: 1 }").cssRules[0], [
      (rule) => rule.insertRule("@media print { b { } result: 1 }"),
      (rule) => rule.insertRule("b { }"),
      (rule) => rule.insertRule("result: 1"),
      (rule) => rule.insertRule("--b: 1"),
      (rule) => rule.insertRule("@function --b() { }"),
      (rule) => rule.insertRule("@layer b { }"),
      (rule) => rule.deleteRule(0),
    ]));
  run("a rule that goes with its group", () => {
    const sheet = sheetOf("@media print { a { } }");
    const [group] = sheet.cssRules;
    const [rule] = group.cssRules;
    known.set(group, "the group").set(sheet, "the sheet");
    sheet.deleteRule(0);
    const deleted = [group.parentStyleSheet, rule.parentStyleSheet, rule.parentRule];
    rule.selectorText = "b";
    group.insertRule("c { }", 1);
    const changed = texts(group);
    group.deleteRule(0);
    return [deleted, changed, rule.parentRule, rule.parentStyleSheet, rule.cssText];
  });

  // Keyframes.
  run("the keyframes of a rule", () => {
    const [rule] = sheetOf("@keyframes k { from { } 50% { } 50%, to { } }").cssRules;
    const [from, half, last] = rule.cssRules;
    known.set(from, "from").set(half, "50%").set(last, "50%, to");
    return [
      rule.length, rule[0], rule[1], rule[3], "3" in rule, Object.keys(rule), from.parentRule === rule,
      ...["from", "0%", "0", "50%", "50.0%", "50%,to", " 50% , 100% ", "100%", "to, 50%", "", "a", "from from"].map(
        (key) => [key, rule.findRule(key)],
      ),
      attempt(() => rule.findRule()),
    ];
  });
  run("appendRule() and deleteRule() of keyframes", () =>
    steps(sheetOf("@keyframes k { from { } 50% { } 50% { } }").cssRules[0], [
      (rule) => rule.appendRule("to { }"),
      (rule) => rule.appendRule("25%, 75.5% { }"),
      (rule) => rule.appendRule("101% { }"),
      (rule) => rule.appendRule("a { }"),
      (rule) => rule.appendRule(""),
      (rule) => rule.appendRule("from { } to { }"),
      (rule) => rule.appendRule(),
      (rule) => rule.deleteRule("50%"),
      (rule) => rule.deleteRule("0%"),
      (rule) => rule.deleteRule("a"),
      (rule) => rule.deleteRule("75.5%, 25%"),
      (rule) => rule.deleteRule("25%, 75.5%"),
    ]));
  run("keyText", () => {
    const [group] = sheetOf("@keyframes k { from { } }").cssRules;
    const [rule] = group.cssRules;
    return ["to", "FROM, 12.50%", "1e1%", "33.3333333%", "-1%", "101%", "50", "", "a", "cover 10%"].map((text) => [
      attempt(() => (rule.keyText = text)), rule.keyText, group.cssText,
    ]);
  });
  run("the name of keyframes", () => {
    const [rule] = sheetOf("@keyframes k { }").cssRules;
    return ["a b", "", "none", "INITIAL", "1a", "é", "\0"].map((name) => {
      rule.name = name;
      return [rule.name, rule.cssText];
    });
  });

  // MediaList.
  run("a media list", () => {
    const { media } = addStyle("", { media: " Screen ,(MIN-width:  1px),print " }).sheet;
    return [
      String(media), media.length, media[0], media[1], media[3], media.item(2), media.item(3), media.mediaText,
      Object.keys(media), [...media], attempt(() => media.item()),
    ];
  });
  run("a media list that changes", () => {
    const [rule] = sheetOf("@media screen { }").cssRules;
    const { media } = rule;
    return [
      () => media.appendMedium("print"),
      () => media.appendMedium("SCREEN"),
      () => media.appendMedium("a, b"),
      () => media.appendMedium(""),
      () => media.appendMedium("(min-width:1px)"),
      () => media.deleteMedium("print"),
      () => media.deleteMedium("print"),
      () => media.deleteMedium(""),
      () => media.deleteMedium("(min-width: 1px)"),
      () => media.deleteMedium(),
      () => (media.mediaText = "tty, not all and (color)"),
      () => (media.mediaText = "(("),
      () => (media.mediaText = ""),
      () => (media.mediaText = null),
      () => (rule.media = "print"),
    ].map((change) => [attempt(change), media.mediaText, media.length, rule.conditionText, rule.cssText]);
  });
  run("deleteMedium() of two that are the same", () => {
    const { media } = addStyle("", { media: "print, screen, print" }).sheet;
    media.deleteMedium("PRINT");
    return media.mediaText;
  });

  // The interfaces.
  run("the interfaces make no objects", () =>
    ["StyleSheet", "StyleSheetList", "CSSRule", "CSSRuleList", "CSSStyleRule", "MediaList"].map((name) =>
      attempt(() => new self[name]())));
  run("the interfaces of a rule", () => {
    const names = [];
    const [rule] = sheetOf("@media print { }").cssRules;
    for (let proto = Object.getPrototypeOf(rule); proto !== null; proto = Object.getPrototypeOf(proto)) {
      names.push(proto.constructor.name);
    }
    return [names, rule instanceof CSSConditionRule, attempt(() => CSSStyleRule.prototype.selectorText)];
  });

  return JSON.stringify(cases);
})();
