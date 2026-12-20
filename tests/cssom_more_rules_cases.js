// The rules of the CSSOM with members of their own beside those of tests/cssom_cases.js: @container, @counter-style,
// @font-feature-values, @font-palette-values, @function, @position-try, @scope and @view-transition, which
// tests/test_page_cssom_more_rules.py runs in the Page program and compares with what Chrome 157 gave for the same
// script, in tests/data/cssom_more_rules_cases.json. Its value is the record as JSON: what each case gave, by name.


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
  // What each write gives, and what `text` reads after it.
  const steps = (writes, text) => writes.map((write) => [attempt(write), text()]);
  const own = (value) => Object.getOwnPropertyNames(Object.getPrototypeOf(value)).sort();

  run("the objects", () => [
    "@container (width > 1px) {}", "@counter-style a { symbols: a }", "@font-feature-values a {}",
    "@font-palette-values --a { font-family: b }", "@function --a() {}", "@position-try --a {}", "@scope {}",
    "@view-transition {}",
  ].map((text) => {
    const rule = ruleOf(text);
    return [
      String(rule), rule.type, rule.cssText, rule.parentStyleSheet === document.styleSheets[0], rule.parentRule,
      Object.prototype.toString.call(Object.getPrototypeOf(Object.getPrototypeOf(rule))), own(rule),
    ];
  }));
  run("the interface objects", () => [
    typeof CSSFontFeatureValuesMap, typeof CSSFunctionDescriptors, typeof CSSPositionTryDescriptors,
    typeof CSSGroupingRule, typeof CSSConditionRule, attempt(() => new CSSContainerRule()),
    attempt(() => new CSSPositionTryDescriptors()),
  ]);

  // @container.
  run("a container rule", () => [
    "@container (width > 1px) { a { top: 1px } }",
    "@container name (min-width:1px) and (height>=2px) { a { top: 1px } b {} }",
    "@container name { a {} }",
    "@container \\31 a style(--x: y) { }",
    "@container not (width > 1px) {}",
    "@container a (width > 1px), b (height > 2px) {}",
    "@container a, b {}",
    "@container style(--a) or scroll-state(stuck: top) {}",
    "@container (nonsense: 1px) {}",
    "@container NAME (WIDTH > 1PX) {}",
  ].map((text) => {
    const rule = ruleOf(text);
    return rule && [
      rule.containerName, rule.containerQuery, rule.conditionText, rule.conditions, rule.cssRules.length, rule.cssText,
    ];
  }));
  run("a container rule's conditions", () => {
    const rule = ruleOf("@container a (width > 1px), (height > 2px) {}");
    const { conditions } = rule;
    return [
      conditions === rule.conditions, Object.isFrozen(conditions), Object.isFrozen(conditions[0]),
      Object.keys(conditions[0]), attempt(() => { "use strict"; conditions.push(1); }),
      attempt(() => { rule.containerName = "b"; return rule.containerName; }),
    ];
  });
  run("a container rule's rules", () => {
    const rule = ruleOf("@container (width > 1px) { a { top: 1px } }");
    return [...steps([
      () => rule.insertRule("b { left: 1px }"),
      () => rule.insertRule("@media print {}", 2),
      () => rule.insertRule("@import 'a.css'"),
      () => rule.insertRule("top: 1px"),
      () => rule.deleteRule(0),
      () => { rule.cssRules[0].style.top = "2px"; },
      () => { rule.cssRules[0].selectorText = "c"; },
    ], () => rule.cssText), rule.containerQuery, rule.cssRules[0].parentRule === rule];
  });

  // @counter-style.
  const descriptors = [
    "system", "symbols", "additiveSymbols", "negative", "prefix", "suffix", "range", "pad", "speakAs", "fallback",
  ];
  const valuesOf = (rule) => Object.fromEntries(descriptors.map((name) => [name, rule[name]]));
  run("a counter style", () => [
    "@counter-style a { system: cyclic; symbols: a b; suffix: ' '; prefix: '-'; negative: '(' ')'; range: 1 4, 6 "
      + "infinite; pad: 2 '0'; speak-as: words; fallback: decimal }",
    "@counter-style B { system: additive; additive-symbols: 5 V, 1 'I' }",
    "@counter-style \\31 { system: extends  decimal }",
    "@counter-style c { system: fixed 3; symbols: \\31 'x'; range: auto }",
    "@counter-style d { system: nonsense; pad: -1 '0' }",
  ].map((text) => {
    const rule = ruleOf(text);
    return rule && [rule.name, valuesOf(rule), rule.cssText];
  }));
  run("a counter style's name", () => {
    const rule = ruleOf("@counter-style a { symbols: a }");
    return steps(["b", "B C", " d", "e ", "none", "decimal", "DISC", "Upper-Roman", "", "\\31", "'f'", "initial", "f/**/"]
      .map((name) => () => { rule.name = name; }), () => [rule.name, rule.cssText]);
  });
  run("a counter style's system", () => {
    const rule = ruleOf("@counter-style a { system: cyclic; symbols: a b }");
    return steps(["numeric", "cyclic", " cyclic", "cyclic ", "CYCLIC", "nonsense", "", "extends b"]
      .map((value) => () => { rule.system = value; }), () => rule.cssText);
  });
  run("a counter style's fixed system", () => {
    const rule = ruleOf("@counter-style a { system: fixed; symbols: a b }");
    return steps(["fixed 2", "fixed", "fixed -3", "fixed 1.5", "cyclic"]
      .map((value) => () => { rule.system = value; }), () => rule.cssText);
  });
  run("a counter style that extends", () => {
    const rule = ruleOf("@counter-style a { system: extends b }");
    return steps([
      () => { rule.system = "extends c"; },
      () => { rule.system = "extends"; },
      () => { rule.symbols = "a b"; },
      () => { rule.additiveSymbols = "1 a"; },
      () => { rule.suffix = "'x'"; },
    ], () => rule.cssText);
  });
  run("a counter style's symbols", () => ["", "cyclic", "numeric", "alphabetic", "additive", "symbolic"].map((system) => {
    const rule = ruleOf(system === "additive"
      ? "@counter-style a { system: additive; additive-symbols: 2 b, 1 a }"
      : `@counter-style a { ${system && `system: ${system};`} symbols: a b }`);
    return steps([
      () => { rule.symbols = "c"; },
      () => { rule.symbols = "c  d 'e'"; },
      () => { rule.symbols = "c, d"; },
      () => { rule.symbols = ""; },
      () => { rule.additiveSymbols = "3 c, 2 d"; },
      () => { rule.additiveSymbols = "2 c, 3 d"; },
    ], () => rule.cssText);
  }));
  run("a counter style's other descriptors", () => {
    const rule = ruleOf("@counter-style a { symbols: a }");
    return steps([
      () => { rule.negative = "'a' b"; },
      () => { rule.negative = "'a' b c"; },
      () => { rule.prefix = "  'p'"; },
      () => { rule.prefix = "p q"; },
      () => { rule.suffix = "s"; },
      () => { rule.range = "auto"; },
      () => { rule.range = "1 3, infinite 0"; },
      () => { rule.range = "3 1"; },
      () => { rule.pad = "3 '0'"; },
      () => { rule.pad = "'0' 4"; },
      () => { rule.speakAs = "bullets"; },
      () => { rule.speakAs = "my-style"; },
      () => { rule.speakAs = "spell-out"; },
      () => { rule.fallback = "lower-roman"; },
      () => { rule.fallback = "none"; },
      () => { rule.fallback = "X"; },
      () => { rule.suffix = ""; },
      () => { rule.suffix = "'a'; prefix: 'b'"; },
      () => { rule.suffix = "var(--x)"; },
      () => { rule.suffix = "initial"; },
    ], () => [valuesOf(rule), rule.cssText]);
  });

  // @font-feature-values.
  run("font feature values", () => [
    "@font-feature-values Font One, 'Font Two' { @styleset { a: 1 2; b: 3 } @swash { c: 1 } @ANNOTATION { d: 4 } }",
    "@font-feature-values a { @character-variant { x: 1; x: 2 } @stylistic { y: 3 } @ornaments { z: 0 } @swash {} }",
    "@font-feature-values a { font-display: swap; @nonsense { a: 1 } @styleset { b: x; c: -1; \\31: 2 } }",
    "@font-feature-values 'a, b', serif {}",
    "@font-feature-values a b c {}",
  ].map((text) => {
    const rule = ruleOf(text);
    return rule && [
      rule.fontFamily, rule.cssText,
      ["annotation", "ornaments", "stylistic", "swash", "characterVariant", "styleset"].map((name) => [
        rule[name].size, [...rule[name]],
      ]),
    ];
  }));
  run("a font feature values rule's families", () => {
    const rule = ruleOf("@font-feature-values a { @swash { b: 1 } }");
    return steps(["b", "Font One, Two", " c ,, d ", "'e'", "'f, g'", "", "serif", "1 x", "\th\n", " i"]
      .map((value) => () => { rule.fontFamily = value; }), () => [rule.fontFamily, rule.cssText]);
  });
  run("a font feature values map", () => {
    const rule = ruleOf("@font-feature-values a { @styleset { b: 1 2 } }");
    const map = rule.styleset;
    return [
      map === rule.styleset, String(map), own(map), map.constructor.name, attempt(() => new map.constructor()),
      map.size, map.get("b"), map.get("b") === map.get("b"), map.get("c"), map.has("b"), map.has("c"),
      Object.getPrototypeOf(map)[Symbol.iterator] === map.entries, map.set.length, map.delete.length,
      ...steps([
        () => map.set("c", 3),
        () => map.set("b", [4, 5]),
        () => map.set("d e", []),
        () => map.set("f", "6"),
        () => map.set("g", -1),
        () => map.set("h", [1.5, "2", null]),
        () => map.set("i"),
        () => map.set("i", {}),
        () => map.set(1, 1),
        () => map.delete("b"),
        () => map.delete("b"),
        () => map.delete(),
      ], () => [map.size, [...map.keys()], rule.cssText]),
      [...map.entries()], [...map.values()],
      ...steps([() => map.clear(), () => map.clear()], () => [map.size, rule.cssText]),
    ];
  });
  run("a font feature values map as it changes", () => {
    const rule = ruleOf("@font-feature-values a { @styleset { b: 1 } }");
    const map = rule.styleset;
    const seen = [];
    const entries = map.entries();
    map.set("c", 2);
    map.delete("b");
    seen.push([...entries], [...map]);
    map.forEach(function each(value, key, whole) {
      map.clear();
      seen.push([value, key, whole === map, this === seen]);
    }, seen);
    return [seen, map.size, rule.cssText];
  });

  run("the order of a font feature values map", () => {
    const names = Array.from({ length: 40 }, (_, i) => (i % 5 ? `n${i}` : `\u00e9${i}\u{1f600}`.slice(0, 1 + (i % 4) * 2)));
    const block = (list) => `@styleset { ${list.map((name, i) => `${CSS.escape(name)}: ${i}`).join("; ")} }`;
    const orders = [3, 4, 8, 17, 40].map((count) => [
      ruleOf(`@font-feature-values a { ${block(names.slice(0, count))} }`).cssText,
      ruleOf(`@font-feature-values a { ${block(names.slice(0, count).reverse())} }`).cssText,
      ruleOf(`@font-feature-values a { ${block(names.slice(2, count))} ${block(names.slice(0, 4))} }`).cssText,
    ]);
    // The table grows and shrinks, and fills places that a name has left.
    const map = ruleOf("@font-feature-values a { @styleset { a: 1; b: 2 } }").styleset;
    let state = 1;
    for (let i = 0; i < 300; i++) {
      state = (state * 48271) % 2147483647;
      const name = names[state % names.length];
      if (state % 7 < (i % 100 < 50 ? 5 : 2)) {
        map.set(name, i);
      } else {
        map.delete(name);
      }
      if (i % 20 === 0) {
        orders.push([...map.keys()].join(" "));
      }
    }
    map.clear();
    map.set("b", 1);
    map.set("a", 1);
    return [...orders, [...map.keys()]];
  });

  // @font-palette-values.
  run("font palette values", () => [
    "@font-palette-values --a { font-family: b, 'C d'; base-palette: 2; override-colors: 0 red, 3 #0F08 }",
    "@font-palette-values --a { base-palette: light }",
    "@font-palette-values --a { base-palette: -1; override-colors: red; nonsense: 1 }",
    "@font-palette-values a { base-palette: 1 }",
    "@font-palette-values --\\31 { font-family: serif; override-colors: 1 rgb(1 2 3 / 50%), 2 color(srgb 1 0 0) }",
  ].map((text) => {
    const rule = ruleOf(text);
    return rule && [rule.name, rule.fontFamily, rule.basePalette, rule.overrideColors, rule.cssText];
  }));

  // @function.
  run("a function", () => [
    "@function --a() { result: 1px }",
    "@function --a(--b) { result: var(--b) }",
    "@function --a( --b <length> : 1px , --c type(<length> | auto):auto, --d: { x, y } ) returns <color> { --e: 1; "
      + "result: red; color: red }",
    "@function --a(--b type(*), --c <length>+, --d type(<length>#) , --\\31) returns type(*) {}",
    "@function --a(--b auto) returns type(a | b) { @media (width > 1px) { result: 1 } --f: 2; @supports (top: 0) {} }",
    "@function --a() { result: 1; b { top: 1px } --c: 2 !important; result: ; }",
    "@function a() {}",
    "@function --a(--b, --b) {}",
    "@function --\\31() returns <NUMBER> { RESULT: 1 }", "@function --a () {}",
  ].map((text) => {
    const rule = ruleOf(text);
    return rule && [
      rule.name, rule.returnType, rule.getParameters().map((parameter) => [Object.keys(parameter), parameter]),
      rule.cssText, [...rule.cssRules].map((child) => [String(child), child.type, child.cssText]),
    ];
  }));
  run("a function's parameters", () => {
    const rule = ruleOf("@function --a(--b: 1) {}");
    const parameters = rule.getParameters();
    return [parameters === rule.getParameters(), Object.isFrozen(parameters), Array.isArray(parameters)];
  });
  run("a function's rules", () => {
    const rule = ruleOf("@function --a() { result: 1px }");
    return steps([
      () => rule.insertRule("--b: 1"),
      () => rule.insertRule("@media print { result: 2px }", 1),
      () => rule.insertRule("a { top: 1px }"),
      () => rule.insertRule("color: red"),
      () => rule.insertRule("@layer a {}"),
      () => rule.insertRule("@container (width > 1px) {}", 3),
      () => rule.cssRules[2].insertRule("result: 3px"),
      () => rule.deleteRule(0),
      () => rule.insertRule("result: 4px", 9),
    ], () => [rule.cssText, rule.cssRules.length]);
  });
  run("a function's descriptors", () => {
    const rule = ruleOf("@function --a() { --b: 1; result: 2 }");
    const block = rule.cssRules[0];
    const { style } = block;
    return [
      String(block), own(block), String(style), own(style), style === block.style, style.parentRule === block,
      style.length, [...style], style.result, style.getPropertyValue("result"), style.getPropertyValue("--b"),
      "color" in style, style.color, "result" in style, attempt(() => { block.style = "result: 3"; return block.cssText; }),
      ...steps([
        () => { style.result = "a b"; },
        () => { style.result = "4 !important"; },
        () => { style.result = ""; },
        () => style.setProperty("result", "var(--b)"),
        () => style.setProperty("result", "5", "important"),
        () => style.setProperty("color", "red"),
        () => style.setProperty("--c", "red"),
        () => style.setProperty("--c", "red", "nonsense"),
        () => { style.color = "red"; return Object.keys(style).length; },
        () => style.removeProperty("--b"),
        () => { style.cssText = "result: 6; color: red; --d: 7"; },
        () => { style.cssText = ""; },
      ], () => [style.cssText, rule.cssText]),
    ];
  });

  // @position-try.
  run("a position try rule", () => [
    "@position-try --a { top: 1px; margin: 2px; color: red; width: 3px !important; --b: 4 }",
    "@position-try --\\31 { }",
    "@position-try a {}",
    "@position-try --a { position-area: top left; inset: 0 }",
  ].map((text) => {
    const rule = ruleOf(text);
    return rule && [rule.name, rule.cssText, rule.style.cssText, [...rule.style]];
  }));
  run("a position try rule's descriptors", () => {
    const rule = ruleOf("@position-try --a { top: 1px; margin: 2px }");
    const { style } = rule;
    return [
      String(style), own(style), style === rule.style, style.parentRule === rule, style.margin, style.marginTop,
      style["margin-top"], style.top, style.left, "color" in style, "margin-left" in style, style.color,
      attempt(() => { rule.style = "left: 1px"; return rule.cssText; }),
      ...steps([
        () => { style.left = "2px"; },
        () => { style["margin-left"] = "3px"; },
        () => { style.marginLeft = "nonsense"; },
        () => { style.width = 5; },
        () => { style.width = "6px !important"; },
        () => { style.top = ""; },
        () => style.setProperty("right", "7px"),
        () => style.setProperty("right", "8px", "important"),
        () => style.setProperty("color", "red"),
        () => style.setProperty("--b", "red"),
        () => style.setProperty("inset", "9px"),
        () => { style.color = "red"; return Object.keys(style).length; },
        () => { style.insetBlock = "1px 2px"; },
        () => { style["min-inline-size"] = "3px"; },
        () => style.removeProperty("inset"),
        () => { style.cssText = "bottom: 1px; color: red; --b: 1; height: 2px"; },
        () => { style.margin = null; },
      ], () => [style.cssText, rule.cssText]),
    ];
  });

  // @scope.
  run("a scope", () => [
    "@scope { a { top: 1px } }",
    "@scope (.a) {}",
    "@scope (.a, #B>c) to (.d) { :scope { top: 1px } }",
    "@scope to (.a) {}",
    "@scope (.a) to (:scope > .b, & .c) { top: 1px }",
    "@scope () {}",
    "@scope (:nonsense, a) {}",
  ].map((text) => {
    const rule = ruleOf(text);
    return rule && [rule.start, rule.end, rule.cssText, rule.cssRules.length];
  }));
  run("a scope's rules", () => {
    const rule = ruleOf("@scope (.a) { b { top: 1px } }");
    return [...steps([
      () => rule.insertRule("c { top: 2px }", 1),
      () => rule.insertRule("top: 3px"),
      () => rule.insertRule("@scope (.d) {}"),
      () => rule.insertRule("@layer e {}"),
      () => rule.insertRule("@namespace x 'y'"),
      () => rule.deleteRule(0),
      () => { rule.start = "x"; },
    ], () => rule.cssText)];
  });

  // @view-transition.
  run("a view transition rule", () => [
    "@view-transition { navigation: auto; types: a b }",
    "@view-transition { navigation: none }",
    "@view-transition { navigation: nonsense; types: none }",
    "@view-transition { types: \\31 c }",
    "@view-transition {}",
    "@view-transition a {}",
  ].map((text) => {
    const rule = ruleOf(text);
    return rule && [
      rule.navigation, rule.types, rule.types === rule.types, Object.isFrozen(rule.types), rule.cssText,
    ];
  }));

  // The realm of `value`, between that of `theirs`, the window of a frame, and this one.
  const realmOf = (value, theirs) =>
    value instanceof theirs.Object ? "theirs" : value instanceof Object ? "ours" : typeof value;
  // What a method of one realm makes for an object of another.
  run("the realms of what they give", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const theirs = frame.contentWindow;
    const firstRule = (realm, text) => {
      const style = realm.document.createElement("style");
      style.textContent = text;
      realm.document.head.append(style);
      return style.sheet.cssRules[0];
    };
    const features = "@font-feature-values a { @styleset { b: 1 2 } }";
    return [[theirs, window], [window, theirs]].map(([objects, methods]) => {
      const realms = (...values) => values.map((value) => realmOf(value, theirs));
      const parameters = methods.CSSFunctionRule.prototype.getParameters.call(
        firstRule(objects, "@function --a(--b <length>: 1px, --c) { result: 1px }"));
      const { get } = Object.getOwnPropertyDescriptor(methods.CSSContainerRule.prototype, "conditions");
      const conditions = get.call(firstRule(objects, "@container a (width > 1px), b (height > 1px) { }"));
      const map = firstRule(objects, features).styleset;
      const methodsOfMap = Object.getPrototypeOf(firstRule(methods, features).styleset);
      const each = [];
      methodsOfMap.forEach.call(map, (indexes, name, self) => each.push(...realms(indexes), name, self === map));
      const entries = methodsOfMap.entries.call(map);
      const entry = entries.next();
      const value = firstRule(methods, features).styleset.values().next.call(map.values());
      return [
        realms(parameters, ...parameters), realms(conditions, ...conditions), each,
        realms(methodsOfMap.get.call(map, "b"), entries, entry, entry.value, entry.value[1], value, value.value),
      ];
    });
  });

  // What goes for each of them.
  run("a rule that is gone", () => {
    const sheet = sheetOf("@counter-style a { symbols: a } @font-feature-values b {} @position-try --c {} "
      + "@function --d() { result: 1 } @container e {} @scope (f) {}");
    const rules = [...sheet.cssRules];
    const block = rules[3].cssRules[0];
    rules.forEach(() => sheet.deleteRule(0));
    return [
      ...steps([
        () => { rules[1].fontFamily = "x"; },
        () => rules[1].swash.set("y", 1),
        () => { rules[2].style.top = "1px"; },
        () => { block.style.result = "2"; },
        () => rules[4].insertRule("g {}"),
        () => rules[5].insertRule("top: 1px"),
      ], () => rules.map((rule) => rule.cssText)),
      rules.map((rule) => [rule.parentRule, rule.parentStyleSheet]), block.parentRule === rules[3],
      block.parentStyleSheet,
    ];
  });
  run("where they may stand", () => {
    const sheet = sheetOf("a {} b { & c {} }");
    return steps([
      "@counter-style a { symbols: a }", "@font-feature-values a {}", "@font-palette-values --a {}",
      "@function --a() {}", "@position-try --a {}", "@view-transition {}", "@container (width > 1px) { top: 1px }",
      "@scope (a) { top: 1px }", "@starting-style { top: 1px }",
    ].flatMap((text) => [() => sheet.insertRule(text), () => sheet.cssRules[sheet.cssRules.length - 1].insertRule(text)]),
    () => [sheet.cssRules.length, sheet.cssRules[sheet.cssRules.length - 1].cssText]);
  });

  return JSON.stringify(cases);
})();
