// The declarations that script reads and writes: `style` of rules and of elements, and getComputedStyle()'s object,
// which tests/test_page_cssom_declarations.py runs in the Page program and compares with what Chrome 157 gave for the
// same script, in tests/data/cssom_declaration_cases.json. Its value is the record as JSON: what each case gave, by
// name. No case shows a computed value.

(() => {
  const cases = {};
  const describe = (value) => {
    if (value === undefined) {
      return "<undefined>";
    }
    if (typeof value === "symbol" || typeof value === "function") {
      return `<${typeof value}>`;
    }
    if (value === null || typeof value !== "object") {
      return value;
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
  const run = (name, f) => {
    cases[name] = describe(attempt(f));
    document.head.textContent = "";
    document.body.textContent = "";
  };
  const sheetOf = (text) => {
    const style = document.createElement("style");
    style.textContent = text;
    document.head.append(style);
    return style.sheet;
  };
  const ruleOf = (text) => sheetOf(text).cssRules[0];
  const elementOf = (markup) => {
    document.body.innerHTML = markup;
    return document.body.firstChild;
  };
  // What each write gives, and the declarations after it.
  const steps = (style, writes) => writes.map((write) => [attempt(() => write(style)), style.cssText]);

  // The members, on a rule.
  run("the members", () => {
    const rule = ruleOf("a { color: red; margin: 1px 2px; --x:  y ; width: 3px !important }");
    const { style } = rule;
    return [
      style === rule.style, String(style), style.length, [...style], style[0], style[7], style.item(1), style.item(99),
      style.parentRule === rule, style.cssText, rule.cssText,
      ["color", "COLOR", "margin", "margin-left", "--x", "--X", "width", "height", "none-such", ""].map((name) => [
        style.getPropertyValue(name), style.getPropertyPriority(name),
      ]),
      attempt(() => style.getPropertyValue()), attempt(() => style.setProperty("color")), attempt(() => style.item()),
    ];
  });
  run("setProperty()", () => steps(ruleOf("a { color: red; top: 1px }").style, [
    (s) => s.setProperty("color", "blue"),
    (s) => s.setProperty("color", "no-color"),
    (s) => s.setProperty("COLOR", "GREEN"),
    (s) => s.setProperty("color", "green", "important"),
    (s) => s.setProperty("color", "green", "IMPORTANT"),
    (s) => s.setProperty("color", "blue", "!important"),
    (s) => s.setProperty("color", "blue", "very"),
    (s) => s.setProperty("color", "blue !important"),
    (s) => s.setProperty("color", "blue", null),
    (s) => s.setProperty("color", "red", undefined),
    (s) => s.setProperty("margin", "1px 2px 3px"),
    (s) => s.setProperty("margin-left", "9px"),
    (s) => s.setProperty("margin", "1px", "important"),
    (s) => s.setProperty("margin-top", "2px"),
    (s) => s.setProperty("top", ""),
    (s) => s.setProperty("color", null),
    (s) => s.setProperty("--x", "  a  b "),
    (s) => s.setProperty("--x", " "),
    (s) => s.setProperty("--X", "1", "important"),
    (s) => s.setProperty("--x", ""),
    (s) => s.setProperty("--", "1"),
    (s) => s.setProperty("--y", "a ; b"),
    (s) => s.setProperty("--y", "a)"),
    (s) => s.setProperty("--y", "initial"),
    (s) => s.setProperty("none-such", "1"),
    (s) => s.setProperty("width", "calc(1px + 2em)"),
    (s) => s.setProperty("height", "var(--x)"),
    (s) => s.setProperty("border", "var(--x) solid"),
    (s) => s.setProperty("border-left-width", "1px"),
    (s) => s.setProperty("-webkit-box-sizing", "border-box"),
    (s) => s.setProperty("all", "unset"),
  ]));
  run("removeProperty()", () => steps(
    ruleOf("a { color: red; margin: 1px 2px; --x: y; border-top: 1px solid red; box-sizing: border-box }").style,
    [
      (s) => s.removeProperty("color"),
      (s) => s.removeProperty("color"),
      (s) => s.removeProperty("none-such"),
      (s) => s.removeProperty("margin-left"),
      (s) => s.removeProperty("margin"),
      (s) => s.removeProperty("--x"),
      (s) => s.removeProperty("--x"),
      (s) => s.removeProperty("BORDER-TOP"),
      (s) => s.removeProperty("-webkit-box-sizing"),
      (s) => s.removeProperty(),
    ],
  ));
  run("cssText", () => steps(ruleOf("a { color: red }").style, [
    (s) => { s.cssText = "top: 1px; left: 2px; top: 3px"; },
    (s) => { s.cssText = "top: 1px !important; left: 2px"; },
    (s) => { s.cssText = "top: 1px !important; left: 2px; top: 5px; width: 1px"; },
    (s) => { s.cssText = "top: 1px } left: 2px"; },
    (s) => { s.cssText = "nonsense; color blue; color: blue; b { top: 1px } left: 4px"; },
    (s) => { s.cssText = "color: red; all: initial; top: 1px"; },
    (s) => { s.cssText = "--a: 1; --b: 2; --a: 3"; },
    (s) => { s.cssText = "--a: 1 !important; --b: 2"; },
    (s) => { s.cssText = "margin-top: 1px; margin-right: 1px; margin-bottom: 1px; margin-left: 1px"; },
    (s) => { s.cssText = null; },
    (s) => { s.cssText = "color: red"; },
    (s) => { s.cssText = ""; },
    (s) => { s.cssText = Symbol.iterator; },
  ]));
  run("cssFloat", () => {
    const { style } = ruleOf("a { float: left }");
    return [style.cssFloat, style.float, "float" in style, ...steps(style, [
      (s) => { s.cssFloat = "right"; },
      (s) => { s.cssFloat = "up"; },
      (s) => { s.float = "none"; },
      (s) => { s.cssFloat = null; },
    ])];
  });

  // The named properties.
  run("the names of properties", () => {
    const { style } = ruleOf("a { background-color: red; box-sizing: border-box; border-top: 1px solid }");
    return [
      "backgroundColor", "background-color", "BackgroundColor", "BACKGROUND-COLOR", "background-Color", "backgroundcolor",
      "webkitBoxSizing", "WebkitBoxSizing", "-webkit-box-sizing", "-webkitBoxSizing", "webkit-box-sizing", "MozBoxSizing",
      "boxSizing", "borderTop", "border-top", "borderTopColor", "--x", "", "-", "a", "none", "cssFloat", "float",
      "webkit", "webkitFoo", "epubWordBreak", "wordWrap", "overflowWrap", "src", "fontDisplay", "baseVal", "0", "length",
    ].map((name) => [name, style[name], name in style, Object.hasOwn(style, name)]);
  });
  run("the list of the names", () => {
    const { style } = ruleOf("a { color: red; top: 1px }");
    const names = Object.keys(style);
    const listed = [];
    for (const name in style) {
      listed.push(name);
    }
    return [
      names.length, names.slice(0, 8), names.slice(-4), listed.length, listed.slice(-12),
      names.filter((name) => name.includes("-")).length, names.filter((name) => /^webkit/i.test(name)).length,
      Object.getOwnPropertyNames(style).length, names.slice(2).every((name, i, all) => !i || all[i - 1] < name),
      Object.getOwnPropertyDescriptor(style, "color"), Object.getOwnPropertyDescriptor(style, "left"),
      Object.getOwnPropertyDescriptor(style, "0"), Object.getOwnPropertyDescriptor(style, "noSuch"),
    ];
  });
  run("writes by name", () => steps(elementOf("<p>").style, [
    (s) => { s.backgroundColor = "red"; },
    (s) => { s["background-color"] = "blue"; },
    (s) => { s.backgroundColor = "nonsense"; },
    (s) => { s.backgroundColor = "green !important"; },
    (s) => { s.backgroundColor = undefined; },
    (s) => { s.backgroundColor = null; },
    (s) => { s.color = { toString: () => "red" }; },
    (s) => { s.color = { toString() { throw new RangeError("mine"); } }; },
    (s) => { s.color = Symbol.iterator; },
    (s) => { s.noSuch = Symbol.iterator; return typeof s.noSuch; },
    (s) => { s["--x"] = "1"; return [s["--x"], s.getPropertyValue("--x")]; },
    (s) => { s.webkitBoxSizing = "border-box"; },
    (s) => { s.color = ""; },
    (s) => { s[0] = "top"; return s[0]; },
    (s) => { s[9] = "top"; return s[9]; },
    (s) => { "use strict"; s[0] = "top"; },
    (s) => { "use strict"; s.length = 4; },
    (s) => { s.length = 4; return s.length; },
  ]));
  run("writes of numbers", () => steps(elementOf("<p>").style, [
    (s) => { s.opacity = 0.5; },
    (s) => { s.opacity = "0.25"; },
    (s) => { s.opacity = 2; },
    (s) => { s.opacity = NaN; },
    (s) => { s.opacity = Infinity; },
    (s) => { s.opacity = -0; },
    (s) => { s.opacity = 1e-7; },
    (s) => { s.opacity = 1 / 3; },
    (s) => { s.cssText = ""; s.zIndex = 3; },
    (s) => { s.zIndex = 2.5; },
    (s) => { s.zIndex = "2.5"; },
    (s) => { s.zIndex = 1e10; },
    (s) => { s.cssText = ""; s.width = 5; },
    (s) => { s.width = 0; },
    (s) => { s.cssText = ""; s.lineHeight = 1.5; s.widows = -1; s.orphans = 2; s.zIndex = 1.5; s.zoom = 2; },
    (s) => { s.cssText = ""; s.mathDepth = 1; s.fontWeight = 700; s.fontSize = 12; s.fontSizeAdjust = 2; s.orphans = 0; },
    (s) => { s.cssText = ""; s.strokeOpacity = 3; s.fillOpacity = 0.5; s.widows = 2; s.tabSize = 4; },
    (s) => { s.cssText = "opacity: 1 !important"; s.opacity = 0.5; },
    (s) => { s.cssText = ""; s.opacity = new Number(0.5); s.zIndex = true; s.order = 4n; },
  ]));
  run("other properties of the object", () => {
    const { style } = elementOf("<p style='color: red'>");
    const before = Object.keys(style).length;
    const added = attempt(() => { style.mine = 1; return [style.mine, Object.keys(style).length - before]; });
    const removed = [delete style.mine, style.mine, delete style.color, style.color, delete style[0], style[0]];
    const defined = attempt(() => Object.defineProperty(style, "color", { value: "blue" }) === style);
    const strict = attempt(() => { "use strict"; return [delete style.color, delete style.noSuch]; });
    return [added, removed, defined, style.color, strict, attempt(() => Object.freeze(style) === style), style.cssText,
      attempt(() => Object.setPrototypeOf(style, null) === style), style.color];
  });
  run("a setter's side effects", () => {
    const { style } = elementOf("<p>");
    const log = [];
    const value = (name) => ({ toString() { log.push(name); return "red"; } });
    style.color = value("color");
    style.noSuch = value("noSuch");
    style.setProperty("no-such", value("setProperty"));
    style.setProperty({ toString() { log.push("name"); return "color"; } }, value("value"), value("priority"));
    return [log, style.cssText, typeof style.noSuch];
  });

  // The declarations of each kind of rule.
  run("the style of a font face", () => {
    const rule = ruleOf("@font-face { font-family: a; src: url(b.woff) format('woff'); font-weight: 400 }");
    const { style } = rule;
    return [[...style], style.src, style.fontFamily, style.color, ...steps(style, [
      (s) => { s.fontFamily = "c"; },
      (s) => s.setProperty("font-display", "swap"),
      (s) => s.setProperty("font-weight", "100 900"),
      (s) => s.setProperty("font-style", "normal", "important"),
      (s) => s.setProperty("color", "red"),
      (s) => s.setProperty("src", "nonsense(1)"),
      (s) => s.setProperty("unicode-range", "U+41-5a, u+3??"),
      (s) => s.removeProperty("src"),
      (s) => { s.cssText = "font-family: d; ascent-override: 90%; color: red"; },
    ]), rule.cssText, style.parentRule === rule];
  });
  run("a descriptor with a shorthand's name", () => {
    const rule = ruleOf("@font-face { font-family: a; font-variant: small-caps }");
    const { style } = rule;
    return [[...style], style.fontVariant, style.fontVariantCaps, ...steps(style, [
      (s) => { s.cssText = "font-family: b; font-variant: normal"; },
      (s) => s.setProperty("font-variant", "small-caps"),
      (s) => { s.fontVariant = "small-caps, normal"; },
      (s) => s.getPropertyValue("font-variant"),
      (s) => s.removeProperty("font-variant"),
      (s) => { s.fontVariant = "nonsense"; },
    ]), rule.cssText];
  });
  run("the style of a keyframe", () => {
    const rules = ruleOf("@keyframes k { from { color: red; --x: 1 } 50% { top: 1px } }");
    const rule = rules.cssRules[0];
    return [...steps(rule.style, [
      (s) => { s.color = "blue"; },
      (s) => s.setProperty("color", "green", "important"),
      (s) => s.setProperty("--x", "2"),
      (s) => { s.cssText = "left: 1px !important; right: 2px; animation-name: a; float: left"; },
      (s) => { s.animationName = "b"; },
      (s) => { s.animationDuration = "1s"; },
    ]), rules.cssText, rules.cssRules[0] === rule, rule.style.parentRule === rule];
  });
  run("the style of a page and its margins", () => {
    const rule = ruleOf("@page :first { margin: 1px; width: 5px; @top-left { font-size: 1px; color: red } }");
    const margin = rule.cssRules[0];
    return [...steps(rule.style, [
      (s) => { s.margin = "2px"; },
      (s) => { s.width = "6px"; },
      (s) => { s.color = "red"; },
      (s) => { s.cssText = "margin-top: 1cm; width: 4in"; },
    ]), ...steps(margin.style, [
      (s) => { s.fontSize = "2px"; },
      (s) => s.removeProperty("color"),
    ]), rule.cssText, rule.cssRules[0] === margin];
  });
  run("the style of nested declarations", () => {
    const rule = ruleOf("a { color: red; b { top: 1px } left: 2px; @media all { right: 3px } }");
    const [nested, late, media] = rule.cssRules;
    const inner = media.cssRules[0];
    nested.style.top = "4px";
    late.style.left = "5px";
    late.style.setProperty("width", "6px", "important");
    inner.style.right = "7px";
    rule.style.color = "blue";
    return [rule.cssText, late.cssText, inner.cssText, [...rule.cssRules].map(String), rule.cssRules[0] === nested,
      rule.cssRules[1] === late, media.cssRules[0] === inner, late.style.parentRule === late];
  });
  run("the rules that have a style", () => {
    const sheet = sheetOf("a { } @media all { } @layer b; @namespace c url(d); @keyframes e { } @supports (top: 0) { }");
    return [...sheet.cssRules].map((rule) => [String(rule), "style" in rule, "styleMap" in rule]);
  });
  run("a change of a rule and its sheet", () => {
    const sheet = sheetOf("@media all { a { color: red } b { top: 1px } }");
    const media = sheet.cssRules[0];
    const [a, b] = media.cssRules;
    const { style } = a;
    style.color = "blue";
    const changed = media.cssText;
    media.insertRule("c { left: 1px }", 0);
    style.color = "green";
    const moved = media.cssText;
    media.deleteRule(1);
    style.color = "red";
    const deleted = [a.cssText, media.cssText, style.parentRule === a, a.parentRule];
    b.style.top = "2px";
    sheet.deleteRule(0);
    b.style.top = "3px";
    a.selectorText = "d";
    style.setProperty("top", "1px");
    return [changed, moved, deleted, media.cssText, a.cssText];
  });
  run("a rule's style is assigned", () => {
    const rule = ruleOf("a { color: red }");
    const { style } = rule;
    rule.style = "top: 1px";
    const first = rule.cssText;
    rule.style = { toString: () => "left: 1px" };
    return [first, rule.cssText, rule.style === style, Object.getOwnPropertyDescriptor(CSSStyleRule.prototype, "style")];
  });
  run("all, which others go with", () => {
    const changes = {
      removed: (style) => style.removeProperty("all"),
      same: (style) => style.setProperty("all", "initial"),
      other: (style) => { style.all = "unset"; },
      empty: (style) => { style.all = ""; },
      invalid: (style) => { style.all = "nonsense"; },
    };
    const of = (change, text) => {
      const rule = ruleOf(`a { ${text} }`);
      const { parentStyleSheet: sheet, style } = rule;
      const p = elementOf("<p>");
      p.setAttribute("style", text);
      const values = [change(style), change(p.style)];
      return [...values, style.cssText, rule.cssText, sheet.cssRules[0].cssText, p.style.cssText, p.outerHTML,
        p.cloneNode().style.cssText].map((value) => value === undefined ? value : value.slice(0, 80));
    };
    return Object.entries(changes).map(([name, change]) => [name, ...[
      "color: red", "color: red; --a: 1; direction: rtl", "all: initial; color: red; --a: 1",
      "color: red; all: initial; top: 1px",
    ].map((text) => of(change, text))]);
  });
  run("the same values of others", () => {
    const rule = ruleOf("a { top: 1px; left: 2px }");
    const { parentStyleSheet: sheet, style } = rule;
    const p = elementOf("<p style='top: 1px; left: 2px'>");
    const values = [];
    for (const text of ["right: 1px; left: 2px", "left: 1px; right: 2px", "--a: 2px; --b: 2px", "--b: 2px; --a: 2px"]) {
      style.cssText = p.style.cssText = text;
      values.push([style.cssText, rule.cssText, sheet.cssRules[0].cssText, p.outerHTML]);
    }
    return values;
  });
  run("quirks of a rule", () => {
    const quirks = new DOMParser().parseFromString("<style>a { width: 10; color: ff0000 }</style>", "text/html");
    const { sheet } = quirks.querySelector("style");
    return [quirks.compatMode, sheet && sheet.cssRules[0].cssText, ...steps(ruleOf("a { width: 10 }").style, [
      (s) => { s.width = "10"; },
      (s) => { s.color = "ff0000"; },
    ])];
  });

  // An element's inline style and its style attribute.
  run("the inline style", () => {
    const p = elementOf("<p style='color: red; nonsense; top:1px'>");
    const { style } = p;
    const before = [style === p.style, style.cssText, p.getAttribute("style"), style.parentRule, style.length];
    style.left = "2px";
    return [before, p.getAttribute("style"), p.outerHTML, Object.getOwnPropertyDescriptor(HTMLElement.prototype, "style")];
  });
  run("the attribute and the inline style", () => {
    const p = elementOf("<p>");
    const { style } = p;
    const log = [];
    const note = () => log.push([p.getAttribute("style"), style.cssText, p.outerHTML]);
    note();
    p.setAttribute("style", "color: red");
    note();
    p.setAttribute("style", "color: nonsense");
    note();
    p.setAttribute("STYLE", "top: 1px");
    note();
    p.setAttributeNS("http://example.com/", "style", "left: 1px");
    note();
    p.removeAttributeNS("http://example.com/", "style");
    p.setAttributeNS(null, "style", "left: 1px");
    note();
    p.removeAttribute("style");
    note();
    p.style = "right: 1px";
    note();
    style.cssText = "right: 1px;nonsense";
    note();
    style.right = "";
    note();
    p.removeAttribute("style");
    note();
    p.toggleAttribute("style");
    note();
    p.toggleAttribute("style");
    note();
    return log;
  });
  run("the attribute comes when it is read", () => {
    const readers = {
      getAttribute: (p) => p.getAttribute("style"), hasAttribute: (p) => p.hasAttribute("style"),
      other: (p) => p.getAttribute("class"), hasAttributes: (p) => p.hasAttributes(),
      attributes: (p) => p.attributes.length, map: (p) => p.attributes, item: (p) => p.attributes.style,
      names: (p) => p.getAttributeNames().length, node: (p) => p.getAttributeNode("style")?.value,
      nodeNS: (p) => p.getAttributeNodeNS(null, "style")?.value, outerHTML: (p) => p.outerHTML,
      innerHTML: (p) => p.innerHTML, clone: (p) => p.cloneNode().outerHTML, equal: (p) => p.isEqualNode(p.cloneNode()),
      matches: (p) => p.matches("[style]"), matchesUpper: (p) => p.matches("[STYLE]"), matchesId: (p) => p.matches("[id]"),
      matchesValue: (p) => p.matches("[style='color: red;']"), query: () => document.querySelectorAll("[style]").length,
      cssText: (p) => p.style.cssText, dataset: (p) => Object.keys(p.dataset).length,
      xpath: (p) => document.evaluate("count(@*)", p).numberValue, upper: (p) => p.getAttribute("STYLE"),
      namespace: (p) => p.lookupPrefix("a"), setAgain: (p) => p.setAttribute("style", "top: 1px"),
      toggle: (p) => p.toggleAttribute("style"), toggleOn: (p) => p.toggleAttribute("style", true),
      remove: (p) => p.removeAttribute("style"), removeNS: (p) => p.removeAttributeNS(null, "style"),
      removeItem: (p) => attempt(() => p.attributes.removeNamedItem("style").value),
      removeItemNS: (p) => attempt(() => p.attributes.removeNamedItemNS(null, "style").value),
      removeOther: (p) => p.removeAttribute("title"), setOther: (p) => p.setAttribute("title", "t"),
      setNode: (p) => p.setAttributeNode(document.createAttribute("title")),
      setStyleNode: (p) => {
        const attr = document.createAttribute("style");
        attr.value = "top: 2px";
        return p.setAttributeNode(attr)?.value;
      },
      compare: (p) => p.compareDocumentPosition(p.attributes[0]) > 0, normalize: (p) => p.normalize(),
      serialize: (p) => new XMLSerializer().serializeToString(p), idl: (p) => p.className,
    };
    return Object.fromEntries(Object.entries(readers).map(([name, read]) => {
      const p = elementOf("<p>");
      p.style.color = "red";
      const gave = read(p);
      p.id = "after";
      return [name, [gave, p.getAttributeNames(), p.outerHTML, p.style.cssText]];
    }));
  });
  run("a style attribute that was never written is removed", () => {
    const of = (f) => {
      const p = elementOf("<p id=a>");
      f(p);
      return [p.outerHTML, p.style.cssText, p.hasAttribute("style"), p.outerHTML];
    };
    return [
      of((p) => { p.style.color = "red"; p.removeAttribute("style"); }),
      of((p) => { p.style.color = "red"; p.style.color = ""; p.removeAttribute("style"); }),
      of((p) => { p.style.color = ""; }),
      of((p) => { p.style.color = "nonsense"; }),
      of((p) => { p.style.cssText = ""; }),
      of((p) => { p.style.removeProperty("color"); }),
      of((p) => { p.style.setProperty("color", ""); }),
      of((p) => { p.style.color = "red"; p.removeAttribute("STYLE"); }),
      of((p) => { p.style.color = "red"; p.removeAttributeNS(null, "style"); }),
      of((p) => { p.setAttribute("style", "top: 1px"); p.style.color = "red"; p.removeAttribute("style"); }),
      of((p) => { p.setAttribute("style", "top: 1px"); p.style.color = "red"; p.removeAttributeNS(null, "style"); }),
      of((p) => { p.style.color = "red"; p.hasAttribute("style"); p.removeAttribute("style"); }),
    ];
  });
  run("an attribute's node", () => {
    const p = elementOf("<p style='color: red'>");
    const attr = p.getAttributeNode("style");
    const values = [attr.value];
    p.style.top = "1px";
    values.push(attr.value);
    attr.value = "left: 1px";
    values.push(p.style.cssText, p.outerHTML);
    p.style.right = "1px";
    p.removeAttributeNode(attr);
    values.push(attr.value, p.style.cssText, p.outerHTML);
    p.setAttributeNode(attr);
    values.push(p.style.cssText, p.getAttributeNode("style") === attr);
    return values;
  });
  run("all in an attribute and in cssText", () => {
    const text = "color: red; top: 1px; all: initial; left: 1px; top: 2px";
    const p = elementOf(`<p style="${text}">`);
    const values = [p.style.cssText, [...p.style], p.style.color];
    p.setAttribute("style", `${text} `);
    values.push(p.style.cssText);
    p.style.cssText = text;
    values.push(p.style.cssText);
    const fresh = document.createElement("p");
    fresh.setAttribute("style", text);
    fresh.setAttribute("style", `${text} `);
    values.push(fresh.style.cssText, fresh.getAttribute("style"));
    return values;
  });
  run("the order in an attribute and in cssText", () => {
    const of = (text) => {
      const p = elementOf("<p>");
      p.setAttribute("style", text);
      const parsed = p.style.cssText;
      p.setAttribute("style", `${text} `);
      return [parsed, p.style.cssText];
    };
    return [
      of("top: 1px !important; left: 2px"), of("top: 1px !important; left: 2px; right: 3px"),
      of("--a: 1 !important; --b: 2"), of("top: 1px; left: 2px; top: 3px"), of("margin: 1px !important; top: 1px"),
    ];
  });
  run("copies", () => {
    const p = elementOf("<p style='color: red'><b></b></p>");
    p.firstChild.style.top = "1px";
    const copy = p.cloneNode(true);
    copy.style.color = "blue";
    p.style.left = "1px";
    copy.firstChild.style.top = "2px";
    const other = document.implementation.createHTMLDocument();
    const imported = other.importNode(p, true);
    other.body.append(p);
    p.style.color = "green";
    return [p.outerHTML, copy.outerHTML, imported.outerHTML, imported.style.cssText];
  });
  run("elements of other namespaces", () => {
    const of = (namespace, name) => {
      const element = document.createElementNS(namespace, name);
      element.setAttribute("style", "color: red; width: 10");
      const style = element.style;
      if (!style) {
        return [String(element), describe(style), "style" in element, element.outerHTML];
      }
      const values = [String(element), style.cssText];
      style.width = "20";
      style.color = "00ff00";
      values.push(style.cssText);
      const fresh = document.createElementNS(namespace, name);
      fresh.style.width = "30";
      return [...values, fresh.outerHTML, element.cloneNode().style.cssText];
    };
    return [
      of("http://www.w3.org/1999/xhtml", "p"), of("http://www.w3.org/1999/xhtml", "no-such"),
      of("http://www.w3.org/2000/svg", "rect"), of("http://www.w3.org/2000/svg", "noSuch"),
      of("http://www.w3.org/1998/Math/MathML", "mi"), of("http://example.com/", "p"), of(null, "p"),
    ];
  });
  run("quirks of an element", () => {
    const quirks = new DOMParser().parseFromString("<p style='width: 10; color: ff0000'>", "text/html");
    const p = quirks.querySelector("p");
    const values = [quirks.compatMode, p.style.cssText];
    p.style.height = "20";
    p.style.cssText += "; top: 5";
    values.push(p.style.cssText, document.importNode(p).style.cssText);
    const moved = document.adoptNode(p);
    moved.style.left = "6";
    values.push(moved.style.cssText);
    moved.setAttribute("style", "left: 7");
    values.push(moved.style.cssText);
    moved.removeAttribute("style");
    moved.setAttribute("style", "left: 8");
    values.push(moved.style.cssText);
    return values;
  });

  run("quirks of a copy", () => {
    const imported = (attributes, change) => {
      const quirks = new DOMParser().parseFromString(`<p ${attributes} style='width: 10'>`, "text/html");
      const p = quirks.querySelector("p");
      if (change) {
        change(p);
      }
      const copy = document.importNode(p);
      const values = [copy.style.cssText];
      copy.style.height = "20";
      return [...values, copy.style.cssText, p.style.cssText, document.importNode(copy).style.cssText, copy.outerHTML];
    };
    const unparsed = new DOMParser().parseFromString("", "text/html");
    const created = unparsed.createElement("p");
    created.id = "a";
    created.setAttribute("style", "width: 10");
    unparsed.body.innerHTML = "<p id='a' style='width: 10'>";
    const standard = document.createElement("div");
    standard.innerHTML = "<p id='a' style='width: 10'></p><p style='width: 10'></p>";
    const exported = [...standard.children].map((p) => {
      const copy = unparsed.importNode(p);
      return [p.style.cssText, copy.style.cssText, unparsed.importNode(p).style.cssText];
    });
    return [
      imported(""), imported("id='a'"), imported("class='a'"), imported("id"), imported("class"), imported("class=' '"),
      imported("id='a'", (p) => p.style), imported("id='a'", (p) => p.style.width),
      imported("id='a'", (p) => { p.style.left = "3"; }), imported("id='a'", (p) => p.setAttribute("style", "width: 11")),
      imported("id='a'", (p) => { p.title = "b"; }), imported("id='a' title='b'", (p) => { p.title = "b"; }),
      imported("id='a' title='b'", (p) => p.removeAttribute("title")), imported("", (p) => { p.id = "a"; }),
      imported("id='a'", (p) => p.removeAttribute("id")), imported("id='a'", (p) => { p.title = "b"; p.cloneNode(); }),
      imported("id='a'", (p) => { p.style.left = "3"; p.cloneNode(); }),
      document.importNode(created).style.cssText, document.importNode(unparsed.body.firstChild).style.cssText, exported,
    ];
  });

  // What a write tells.
  const recordsOf = (options, f, markup = "<p>") => {
    const p = elementOf(markup);
    const observer = new MutationObserver(() => {});
    observer.observe(p, options);
    f(p);
    return observer.takeRecords().map((record) => [record.type, record.attributeName, record.attributeNamespace,
      record.oldValue]).concat([p.outerHTML]);
  };
  run("mutation records", () => {
    const writes = {
      named: (p) => { p.style.color = "red"; p.style.color = "blue"; },
      same: (p) => { p.style.color = "red"; p.style.color = "red"; },
      invalid: (p) => { p.style.color = "nonsense"; },
      cssText: (p) => { p.style.cssText = ""; p.style.cssText = "top: 1px"; p.style.cssText = "top: 1px"; },
      remove: (p) => { p.style.top = "1px"; p.style.removeProperty("top"); p.style.removeProperty("top"); },
      attribute: (p) => { p.setAttribute("style", "top: 1px"); p.style.left = "1px"; p.removeAttribute("style"); },
      removeAttribute: (p) => { p.style.left = "1px"; p.removeAttribute("style"); p.id = "a"; },
      forward: (p) => { p.style = "left: 1px"; },
      number: (p) => { p.style.opacity = 1; p.style.opacity = 1; },
    };
    return Object.fromEntries(Object.entries(writes).map(([name, f]) => [name, [
      recordsOf({ attributes: true }, f), recordsOf({ attributeOldValue: true }, f),
      recordsOf({ attributes: true, attributeFilter: ["id"] }, f),
      recordsOf({ attributeOldValue: true, attributeFilter: ["style"] }, f, "<p style='color:red'>"),
    ]]));
  });
  run("an observer and the order of attributes", () => {
    const of = (options) => recordsOf(options, (p) => { p.style.color = "red"; p.id = "a"; p.style.color = "blue"; });
    return [of({ attributes: true }), of({ attributeOldValue: true }), of({ childList: true })];
  });
  run("a custom element's attributeChangedCallback", () => {
    const log = [];
    const define = (name, observed) => customElements.define(name, class extends HTMLElement {
      static observedAttributes = observed;
      attributeChangedCallback(...given) {
        log.push([name, ...given, this.style.cssText]);
      }
    });
    define("style-observer", ["style", "id"]);
    define("id-observer", ["id"]);
    return ["style-observer", "id-observer"].map((name) => {
      log.length = 0;
      const element = document.createElement(name);
      element.style.color = "red";
      element.style.color = "red";
      element.style.color = "nonsense";
      element.style.setProperty("no-such", "1");
      element.style.removeProperty("top");
      element.style.removeProperty("no-such");
      element.id = "a";
      element.style.cssText = "top: 1px";
      element.style.opacity = 1;
      element.style = "left: 1px";
      element.setAttribute("style", "left: 1px");
      element.removeAttribute("style");
      element.style.top = "2px";
      element.removeAttribute("style");
      return [[...log], element.outerHTML];
    });
  });
  run("the upgrade of a custom element with an inline style", () => {
    const log = [];
    document.body.innerHTML = "<late-a></late-a><late-b></late-b>";
    const [a, b] = document.body.children;
    a.style.color = "red";
    b.style.color = "red";
    const define = (name, observed) => customElements.define(name, class extends HTMLElement {
      static observedAttributes = observed;
      attributeChangedCallback(...given) {
        log.push([name, ...given]);
      }
    });
    define("late-a", ["style"]);
    define("late-b", ["id"]);
    a.id = "a";
    b.id = "b";
    return [log, document.body.innerHTML];
  });

  // getComputedStyle()'s object, without a value.
  run("the computed object", () => {
    const p = elementOf("<p style='--x: 1'>");
    const style = getComputedStyle(p);
    const write = (f) => attempt(() => f(style));
    return [
      String(style), style === getComputedStyle(p), style.cssText, style.parentRule, style.getPropertyPriority("color"),
      style.getPropertyValue("no-such"), style.getPropertyValue(""), style.item(0), style[0], style.item(5), style.item(1e6),
      style[1e6], "color" in style, "noSuch" in style, style.noSuch, Object.keys(style).length - style.length,
      write((s) => { s.cssText = "top: 1px"; }), write((s) => { s.color = "red"; }), write((s) => { s.opacity = 1; }),
      write((s) => { s.webkitBoxSizing = "border-box"; }), write((s) => { s.wordWrap = "normal"; }),
      write((s) => { s.cssFloat = "left"; }), write((s) => { s.noSuch = 1; return s.noSuch; }),
      write((s) => s.setProperty("color", "red")), write((s) => s.setProperty("COLOR", "red")),
      write((s) => s.setProperty("no-such", "red")), write((s) => s.setProperty("color", "red", "very")),
      write((s) => s.removeProperty("color")), write((s) => s.removeProperty("No-Such")),
      write((s) => s.setProperty("--x", "1")), write((s) => { s.color = Symbol.iterator; }), write((s) => delete s.color),
      attempt(() => getComputedStyle()), attempt(() => getComputedStyle(document)), attempt(() => getComputedStyle(null)),
    ];
  });
  run("the list of the computed object", () => {
    const style = getComputedStyle(elementOf("<p>"));
    return [style.length, [...style].join(" ")];
  });
  run("the elements with a computed style", () => {
    const has = (element) => getComputedStyle(element).length > 0;
    const p = elementOf("<p>");
    const style = getComputedStyle(p);
    const values = [has(p), has(document.documentElement), has(document.createElement("p"))];
    p.remove();
    values.push(style.length, style.item(0), style.getPropertyValue("color"));
    document.body.append(p);
    values.push(style.length > 0);
    const other = document.implementation.createHTMLDocument();
    values.push(has(other.body));
    document.body.append(document.createElementNS("http://example.com/", "p"));
    values.push(has(document.body.lastChild));
    const host = document.body.appendChild(document.createElement("div"));
    host.attachShadow({ mode: "open" }).innerHTML = "<b></b>";
    values.push(has(host.shadowRoot.firstChild));
    return values;
  });
  run("the pseudo-elements that have a computed style", () => {
    const p = elementOf("<p>");
    const has = (...given) => attempt(() => getComputedStyle(p, ...given).length > 0);
    const names = [
      "", "before", ":before", "::before", ":::before", "::BEFORE", "::before ", " ::before", "::before::after", "::b\\65 fore",
      ":after", "::after", "::first-line", ":first-line", ":first-letter", "first-letter", "::marker", ":marker", "marker",
      "::selection", ":selection", "::placeholder", "::backdrop", ":backdrop", "::file-selector-button", "::no-such",
      ":no-such", "no-such", "::-webkit-scrollbar", ":-webkit-scrollbar", "::-webkit-no-such", "-webkit-no-such",
      "::-webkit-input-placeholder", "::-internal-no-such", "::slotted(a)", "::slotted", "::part(a)", "::cue", "::cue(a)",
      "::highlight(a)", "::highlight()", "::highlight", "::highlight(a, b)", ":highlight(a)", "::target-text",
      "::spelling-error", "::grammar-error", "::search-text", "::details-content", "::checkmark", "::picker-icon",
      "::picker(select)", "::picker(a)", "::scroll-marker", "::scroll-marker-group", "::scroll-button(left)",
      "::scroll-button(*)", "::scroll-button(a)", "::column", "::view-transition", "::view-transition-group(a)",
      "::view-transition-group(*)", "::view-transition-group(a.b)", "::view-transition-group(.b)",
      "::view-transition-image-pair(a)", "::view-transition-old(a)", "::view-transition-new(a)", "::view-transition-new",
      "::view-transition-group-children(a)", ":hover", "hover", "a", "::a:hover", "::before:hover", "é", "::é", "1", ":1", "::1",
      ":", "::", ":::", "*", "::*", "::before/**/", "/**/::before", "::/**/before",
    ];
    return [has(), has(undefined), has(null), attempt(() => has({ toString: () => "::no-such" })),
      ...names.map((name) => [name, has(name)])];
  });

  // Other windows, on a Session, as the Page program has no frames.
  run("a frame's elements", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const inner = frame.contentDocument;
    const p = inner.body.appendChild(inner.createElement("p"));
    p.style.color = "red";
    const { style } = p;
    const computed = frame.contentWindow.getComputedStyle(p);
    const ours = getComputedStyle(p);
    const values = [
      style instanceof CSSStyleDeclaration, style instanceof frame.contentWindow.CSSStyleDeclaration,
      computed instanceof frame.contentWindow.CSSStyleDeclaration, ours instanceof CSSStyleDeclaration,
      computed.length > 0, ours.length > 0, inner.compatMode, p.style.cssText,
    ];
    frame.remove();
    style.color = "blue";
    style.setProperty("top", "1px");
    style.left = "1px";
    style.mine = "2";
    p.style.right = "1px";
    return [...values, p.outerHTML, computed.length, style.color, typeof style.mine];
  });
  run("a policy that refuses styles", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const inner = frame.contentDocument;
    const before = inner.body.appendChild(inner.createElement("p"));
    before.setAttribute("style", "top: 1px");
    const meta = inner.createElement("meta");
    meta.httpEquiv = "Content-Security-Policy";
    meta.content = "style-src 'none'";
    inner.head.append(meta);
    const p = inner.body.appendChild(inner.createElement("p"));
    p.setAttribute("style", "top: 1px");
    const values = [p.style.cssText, p.outerHTML];
    p.style.color = "red";
    values.push(p.style.cssText, p.outerHTML);
    p.setAttribute("style", "left: 1px");
    values.push(p.style.cssText, p.outerHTML);
    p.style.cssText = "right: 1px";
    values.push(p.style.cssText, p.outerHTML);
    before.setAttribute("style", "left: 2px");
    values.push(before.style.cssText, before.outerHTML, before.cloneNode().style.cssText);
    const refused = inner.createElement("p");
    refused.setAttribute("style", "top: 3px");
    const copy = refused.cloneNode();
    values.push(copy.style.cssText, refused.style.cssText);
    const read = inner.createElement("p");
    read.setAttribute("style", "top: 4px");
    values.push(read.style.cssText, read.cloneNode().style.cssText, read.style.cssText);
    return values;
  });

  return JSON.stringify(cases);
})();
