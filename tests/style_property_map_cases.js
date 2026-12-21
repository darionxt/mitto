// The style maps of the CSS Typed OM, and the values that it makes of a declaration's, which
// tests/test_page_style_property_maps.py runs in the Page program and compares with what Chrome 157 gave for the same
// script, in tests/data/style_property_map_cases.json. Its value is the record as JSON: what each case gave, by name.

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
    if (Object.getPrototypeOf(value) === Object.prototype) {
      return Object.fromEntries(Object.entries(value).map(([name, member]) => [name, describe(member)]));
    }
    const name = Object.prototype.toString.call(value).slice(8, -1);
    return value instanceof CSSStyleValue ? `${name} ${value}` : name;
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
  };
  // What each of the functions gives.
  const each = (...functions) => functions.map((f) => describe(attempt(f)));

  const { px, em, percent, number, deg, s, fr } = CSS;
  const sum = (...values) => new CSSMathSum(...values);
  const keyword = (name) => new CSSKeywordValue(name);
  const unparsed = (...members) => new CSSUnparsedValue(members);
  const variable = (...values) => new CSSVariableReferenceValue(...values);
  const elementWith = (text) => {
    const element = document.createElement("div");
    if (text !== undefined) {
      element.setAttribute("style", text);
    }
    return element;
  };
  const mapOf = (text) => elementWith(text).attributeStyleMap;
  const style = document.head.appendChild(document.createElement("style"));
  const ruleOf = (text) => {
    // The same text again would leave the sheet as it is.
    style.textContent = "";
    style.textContent = `a { ${text} }`;
    return style.sheet.cssRules[0];
  };
  const entriesOf = (map) => [...map].map(([name, values]) => [name, values.map(describe)]);
  const dashed = (name) => name.replace(/[A-Z]/g, (letter) => `-${letter.toLowerCase()}`);

  run("the interfaces", () => [StylePropertyMapReadOnly, StylePropertyMap, CSSImageValue].map((type) => [
    type.name, type.length, Object.getPrototypeOf(type).name ?? "", Object.getOwnPropertyNames(type.prototype).sort(),
    attempt(() => type()), attempt(() => new type()),
  ]));
  run("where the maps are", () => [
    "attributeStyleMap" in Element.prototype,
    "attributeStyleMap" in HTMLElement.prototype,
    "attributeStyleMap" in SVGElement.prototype,
    "attributeStyleMap" in MathMLElement.prototype,
    "styleMap" in CSSStyleRule.prototype,
    "styleMap" in CSSRule.prototype,
    "styleMap" in CSSNestedDeclarations.prototype,
    "styleMap" in CSSFontFaceRule.prototype,
    Object.getOwnPropertyDescriptor(HTMLElement.prototype, "attributeStyleMap").set === undefined,
    Object.getOwnPropertyDescriptor(CSSStyleRule.prototype, "styleMap").set === undefined,
    StylePropertyMapReadOnly.prototype.entries === StylePropertyMapReadOnly.prototype[Symbol.iterator],
  ]);
  run("the same map on each read", () => {
    const element = elementWith("top: 1px");
    const rule = ruleOf("top: 1px");
    return [
      element.attributeStyleMap === element.attributeStyleMap, rule.styleMap === rule.styleMap,
      describe(element.attributeStyleMap), describe(rule.styleMap),
    ];
  });

  // Every property that CSSStyleDeclaration has, by its name in CSS.
  const PROPERTIES = [...new Set([...function* () {
    for (const name in elementWith().style) {
      if (typeof elementWith().style[name] === "string" && /^[a-z]/i.test(name) && name !== "cssText") {
        yield name === "cssFloat" ? "float" : dashed(name).replace(/^(webkit|epub)-/, "-$1-");
      }
    }
  }()])].filter((name) => CSS.supports(name, "inherit")).sort();
  const groupBy = (f) => {
    const groups = {};
    for (const property of PROPERTIES) {
      const result = attempt(() => f(property));
      if (result !== undefined) {
        (groups[result] ??= []).push(property);
      }
    }
    return Object.fromEntries(Object.entries(groups).map(([result, names]) => [result, names.join(" ")]));
  };

  // What each property gives for a text that it takes.
  const TEXTS = [
    "inherit", "auto", "none", "normal", "0", "1", "2.5", "1px", "-1px", "50%", "1em", "1s", "1deg", "0.5fr", "red",
    "currentcolor", "#12345678", "name", "'text'", "url(a.png)", "left", "center", "left top", "right 10px bottom 20%",
    "1px 2px", "1px 1px", "1 2", "a, b", "1s, 2s", "calc(1px + 1%)", "calc(1 + 2)", "max(1px, 2em)", "var(--a)",
    "auto auto", "all", "contents", "linear-gradient(red, blue)", "scale(2)", "repeat", "thin",
  ];
  for (const text of TEXTS) {
    const declaredIn = (property) => {
      const element = elementWith();
      element.style.setProperty(property, text);
      return element.style.length
        ? element.attributeStyleMap.getAll(property).map(describe).join(" | ") : undefined;
    };
    run(`what each property gives for ${text}`, () => groupBy(declaredIn));
    // Where that is not the same.
    run(`what each property parses ${text} to`, () => groupBy((property) => {
      let parsed;
      try {
        parsed = CSSStyleValue.parseAll(property, text).map(describe).join(" | ");
      } catch (e) {
        parsed = e.message.endsWith(`The value provided ('${text}') could not be parsed as a '${property}'.`)
          ? undefined : e.message;
      }
      return parsed === declaredIn(property) ? undefined : String(parsed);
    }));
  }

  // What each property takes, and what it then has where that is not the value's text.
  const image = elementWith("background-image: url(b.png)").attributeStyleMap.get("background-image");
  const VALUES = {
    "keyword auto": () => keyword("auto"),
    "keyword none": () => keyword("none"),
    "keyword normal": () => keyword("normal"),
    "keyword inherit": () => keyword("inherit"),
    "keyword revert-layer": () => keyword("revert-layer"),
    "keyword default": () => keyword("default"),
    "keyword currentcolor": () => keyword("currentcolor"),
    "keyword red": () => keyword("red"),
    "keyword all": () => keyword("all"),
    "keyword both": () => keyword("both"),
    "keyword left": () => keyword("left"),
    "keyword center": () => keyword("center"),
    "keyword thin": () => keyword("thin"),
    "keyword size": () => keyword("size"),
    "keyword NONE": () => keyword("NONE"),
    "keyword name": () => keyword("name"),
    "keyword width": () => keyword("width"),
    "0": () => number(0),
    "2": () => number(2),
    "-2": () => number(-2),
    "0.5": () => number(0.5),
    "1001": () => number(1001),
    "3px": () => px(3),
    "-3px": () => px(-3),
    "3em": () => em(3),
    "3%": () => percent(3),
    "-3%": () => percent(-3),
    "3s": () => s(3),
    "-3s": () => s(-3),
    "3deg": () => deg(3),
    "-3deg": () => deg(-3),
    "3fr": () => fr(3),
    "a length sum": () => sum(px(1), em(1)),
    "a percentage sum": () => sum(px(1), percent(1)),
    "a number sum": () => sum(1, 2),
    "an angle maximum": () => new CSSMathMax(deg(1), deg(2)),
    "a position": () => new CSSPositionValue(px(1), percent(2)),
    "a transform": () => new CSSTransformValue([new CSSTranslate(px(1), px(2))]),
    "an image": () => image,
    "an unparsed value": () => unparsed("1", variable("--a", unparsed("2"))),
    "an unparsed text": () => unparsed("1px"),
    "an empty unparsed value": () => unparsed(),
  };
  for (const [name, value] of Object.entries(VALUES)) {
    run(`what each property takes of ${name}`, () => groupBy((property) => {
      const element = elementWith();
      const given = value();
      try {
        element.attributeStyleMap.set(property, given);
      } catch (e) {
        return e.message === "Failed to execute 'set' on 'StylePropertyMap': Invalid type for property"
          ? undefined : e.message;
      }
      const text = element.style.getPropertyValue(property);
      return text === String(given) ? "itself" : text;
    }));
  }

  run("the sizes of maps", () => [
    mapOf().size, mapOf("").size, mapOf("top: 1px").size, mapOf("margin: 1px").size, mapOf("--a: 1; --b: 2").size,
    mapOf("margin: var(--a)").size, ruleOf("").styleMap.size, ruleOf("margin: 1px; --a: 1").styleMap.size,
  ]);
  run("reading names", () => {
    const map = mapOf("top: 1px; --a: 1; --A: 2; margin: 3px; padding: 1px 2px; -webkit-flex-grow: 2");
    return ["top", "TOP", "left", "--a", "--A", "--b", "margin", "margin-top", "padding", "border", "font", "all",
      "no-such", "", "--", "src", "size", "cssFloat", "float", "-webkit-flex-grow", "flex-grow", "zoom", " top",
    ].map((name) => [name, ...each(() => map.get(name), () => map.getAll(name), () => map.has(name))]);
  });
  run("reading no name", () => {
    const map = mapOf("top: 1px");
    return each(() => map.get(), () => map.getAll(), () => map.has(), () => map.set(), () => map.append(),
      () => map.delete(), () => map.set("top"), () => map.append("top"), () => map.append("transition-duration"));
  });
  run("the entries", () => [
    "z-index: 1; --b: 2; top: 3px; --a: ; color: red; transition-duration: 1s, 2s",
    "margin: 1px 2px", "margin: var(--a) 1px", "top: 1px; top: 2px; left: 1px !important",
    "background: red", "font: inherit", "all: unset",
  ].map((text) => [text, entriesOf(mapOf(text)), entriesOf(ruleOf(text).styleMap)]));
  run("iterating", () => {
    const map = mapOf("left: 1px; top: 2px");
    const iterator = map.entries();
    const first = iterator.next();
    map.set("right", px(3));
    map.delete("top");
    const rest = [...iterator];
    const called = [];
    map.forEach(function (values, name, of) {
      called.push([name, values, of === map, this === 1 || typeof this]);
    });
    return [
      first, rest, [...map.keys()], [...map.values()], called, String(map.keys()), String(map[Symbol.iterator]()),
    ];
  });
  run("what reading leaves on an element", () => {
    const reads = {
      none: () => {}, size: (map) => map.size, get: (map) => map.get("top"), has: (map) => map.has("top"),
      iterating: (map) => [...map], keys: (map) => map.keys(), clear: (map) => map.clear(),
      delete: (map) => map.delete("top"), set: (map) => map.set("top", px(1)),
    };
    return Object.entries(reads).map(([name, read]) => {
      const element = elementWith();
      read(element.attributeStyleMap);
      return [name, element.outerHTML];
    });
  });

  run("setting", () => {
    const map = mapOf();
    const set = (name, ...values) => () => {
      map.clear();
      map.set(name, ...values);
      return map.getAll(name);
    };
    return each(
      set("top", px(1)), set("TOP", "1px"), set("top", "1px", "2px"), set("top", px(1), px(2)), set("top", ""),
      set("top", " 1px "), set("top", "1px !important"), set("top", 1), set("top", 0), set("top", null),
      set("top", {}), set("top", { toString: () => "3px" }), set("top", number(0)), set("top", "var(--a)"),
      set("top", "calc(1px)"), set("width", px(-1)), set("width", sum(px(1), px(-3))), set("margin", "1px"),
      set("margin", "1px 2px"), set("margin", px(1)), set("margin", "var(--a)"), set("margin", unparsed("1px")),
      set("margin", keyword("inherit")), set("margin", "1px", "2px"), set("margin"), set("no-such", "1px"),
      set("src", "url(a)"), set("--", "1"), set("--a", "1"), set("--a", ""), set("--a", " "), set("--a", px(1)),
      set("--a", keyword("inherit")), set("--a", unparsed(" 1 ")), set("--a", unparsed("a", variable("--b"))),
      set("--a", unparsed(")")), set("--a", unparsed("!")), set("--a", "1", "2"), set("--a", "1 !important"),
      set("transition-duration", s(1), "2s", "3s, 4s"), set("transition-duration", s(1), px(1)),
      set("transition-duration", s(1), "inherit"), set("transition-duration", "inherit"),
      set("transition-duration", "var(--a)", s(1)), set("transition-duration", "var(--a)"),
      set("transition-duration"), set("transition-duration", "1s, 2s"), set("background-image", image, "none"),
      set("background-image", image, "linear-gradient(red, blue)"), set("color", "red"),
      set("color", keyword("red")), set("color", keyword("currentcolor")), set("all", "inherit"),
      set("all", keyword("inherit")),
    );
  });
  run("setting a value of another property", () => {
    const map = mapOf("color: red; background-color: blue; border-top: 1px solid red; display: block");
    const color = map.get("color");
    const border = map.get("border-top");
    return [
      ...each(
        () => map.set("background-color", color), () => map.set("color", color), () => map.set("border-top", border),
        () => map.set("border-left", border), () => map.set("display", map.get("display")),
        () => map.set("color", CSSStyleValue.parse("color", "green")),
        () => map.set("background-color", CSSStyleValue.parse("color", "green")),
        () => map.set("margin", CSSStyleValue.parse("margin", "1px 2px")),
        () => map.set("padding", CSSStyleValue.parse("margin", "1px 2px")),
      ),
      [...map].map(([name, values]) => `${name}: ${values.join(" | ")}`),
    ];
  });
  run("setting what comes out of reach", () => [
    ["width", px(-1)], ["width", percent(-1)], ["opacity", number(-1)], ["opacity", number(2)], ["z-index", number(1.5)],
    ["z-index", number(-1)], ["font-weight", number(0)], ["font-weight", number(1001)], ["orphans", number(0)],
    ["orphans", number(1.5)], ["widows", number(-1)], ["tab-size", number(-1)], ["tab-size", number(1.5)],
    ["tab-size", px(1.5)], ["tab-size", px(-1)], ["animation-duration", s(-1)], ["transition-duration", s(-1)],
    ["transition-delay", s(-1)], ["line-height", number(-1)], ["line-height", percent(-1)], ["font-size", px(-1)],
    ["letter-spacing", px(-1)], ["border-top-left-radius", px(-1)], ["border-top-width", px(-1)],
    ["grid-auto-rows", fr(-1)], ["column-gap", px(-1)], ["perspective", px(-1)], ["padding-top", px(-1)],
    ["margin-top", px(-1)], ["shape-margin", px(-1)], ["stroke-width", number(-1)], ["fill-opacity", number(-1)],
  ].map(([name, value]) => {
    const element = elementWith();
    const outcome = attempt(() => element.attributeStyleMap.set(name, value));
    const read = attempt(() => element.attributeStyleMap.get(name));
    return [name, String(value), outcome, element.style.cssText, read, read === undefined ? "" : read.constructor.name];
  }));

  run("appending", () => {
    const append = (text, name, ...values) => () => {
      const map = mapOf(text);
      map.append(name, ...values);
      return map.getAll(name);
    };
    return each(
      append("", "transition-duration", s(1)), append("transition-duration: 1s", "transition-duration", "2s, 3s", s(4)),
      append("transition-duration: 1s", "transition-duration"), append("", "no-such"),
      append("", "no-such", "1"), append("", "top", "1px"), append("", "--a", "1"), append("", "margin", "1px"),
      append("transition-duration: inherit", "transition-duration", s(1)),
      append("transition-duration: var(--a)", "transition-duration", s(1)),
      append("transition: var(--a)", "transition-duration", s(1)),
      append("transition-duration: 1s", "transition-duration", "inherit"),
      append("transition-duration: 1s", "transition-duration", "var(--a)"),
      append("transition-duration: 1s", "transition-duration", "1px"),
      append("background-image: none", "background-image", image),
      append("background-size: 1px", "background-size", "2px 3px", px(1)),
      append("background-position-x: 1px", "background-position-x", "right 2px"),
    );
  });
  // What a map sets for a background has spaces between its layers, which no background takes.
  run("setting layers", () => [
    ["background-size", "1px, 2px, 3px"], ["background-size", "1px 2px, auto"], ["background-image", "url(a), none"],
    ["background-attachment", "scroll, fixed"], ["background-clip", "border-box, text"],
    ["background-blend-mode", "multiply, screen"], ["background-position-x", "1px, 2px"],
    ["transition-duration", "1s, 2s"], ["grid-auto-rows", "1px 2px"],
  ].map(([name, text]) => {
    const element = document.createElement("p");
    element.attributeStyleMap.set(name, text);
    const copy = document.createElement("p");
    copy.style.cssText = element.style.cssText;
    const map = mapOf(`${name}: ${text}`);
    return [
      element.getAttribute("style"), element.attributeStyleMap.getAll(name).map(String), copy.style.cssText,
      map.getAll(name).map(String), attempt(() => map.append(name, text)), map.getAll(name).map(String),
    ];
  }));
  run("deleting", () => {
    const element = elementWith("top: 1px; margin: 2px; --a: 1; --A: 2");
    const map = element.attributeStyleMap;
    return ["top", "top", "margin-left", "margin", "--a", "--b", "no-such", ""].map((name) => [
      name, describe(attempt(() => map.delete(name))), element.getAttribute("style"),
    ]);
  });
  run("clearing", () => {
    const element = elementWith("top: 1px !important; --a: 1");
    const rule = ruleOf("top: 1px !important; --a: 1; & b { color: red }");
    return [
      element.attributeStyleMap.clear(), element.outerHTML, element.attributeStyleMap.size, rule.styleMap.clear(),
      rule.cssText, rule.styleMap.size,
    ];
  });
  run("the importance of what a map writes over", () => {
    const element = elementWith("top: 1px !important; transition-duration: 1s !important");
    element.attributeStyleMap.set("top", px(2));
    element.attributeStyleMap.append("transition-duration", s(2));
    return element.style.cssText;
  });
  run("a map and its style", () => {
    const element = elementWith("top: 1px");
    const { attributeStyleMap: map, style: declarations } = element;
    const seen = [];
    map.set("left", px(1));
    seen.push(declarations.cssText, element.getAttribute("style"));
    declarations.right = "2px";
    seen.push(entriesOf(map));
    element.setAttribute("style", "color: red");
    seen.push(entriesOf(map));
    element.removeAttribute("style");
    seen.push(entriesOf(map), map.size);
    const rule = ruleOf("top: 1px");
    rule.styleMap.set("left", px(1));
    seen.push(rule.cssText, rule.style.cssText);
    rule.style.right = "2px";
    rule.selectorText = "b";
    seen.push(entriesOf(rule.styleMap), style.sheet.cssRules[0].cssText);
    style.sheet.deleteRule(0);
    rule.styleMap.set("bottom", px(1));
    seen.push(rule.cssText);
    return seen;
  });
  run("the text of a sheet after a map's write", () => {
    const rule = ruleOf("top: 1px");
    rule.styleMap.set("left", px(1));
    return [style.textContent, rule.parentStyleSheet === style.sheet];
  });
  run("mutation records", () => {
    const observed = (text, change) => {
      const element = elementWith(text);
      const observer = new MutationObserver(() => {});
      observer.observe(element, { attributes: true, attributeOldValue: true });
      attempt(() => change(element.attributeStyleMap));
      return observer.takeRecords().map((record) => [record.attributeName, record.oldValue]);
    };
    return [
      observed("top: 1px", (map) => map.set("top", px(1))), observed("top: 1px", (map) => map.set("top", s(1))),
      observed("top: 1px", (map) => map.set("margin", "1px")), observed("margin: 1px", (map) => map.set("margin", "1px")),
      observed("top: 1px", (map) => map.set("margin", "1s")), observed("top: 1px", (map) => map.delete("top")),
      observed("top: 1px", (map) => map.delete("left")), observed("top: 1px", (map) => map.clear()),
      observed("", (map) => map.clear()), observed(undefined, (map) => map.clear()),
      observed(undefined, (map) => map.delete("top")), observed(undefined, (map) => map.set("top", "1px")),
      observed("", (map) => map.append("transition-duration", s(1))),
      observed("", (map) => map.append("transition-duration")),
      observed(undefined, (map) => [...map]),
    ];
  });
  // In no microtask yet, as no method of a map has [CEReactions].
  run("a custom element's callback", () => {
    const calls = [];
    customElements.define("map-cases", class extends HTMLElement {
      static observedAttributes = ["style"];
      attributeChangedCallback(...values) {
        calls.push(values.slice(0, 3));
      }
    });
    const element = document.createElement("map-cases");
    const map = element.attributeStyleMap;
    map.set("top", px(1));
    map.set("top", px(1));
    map.delete("left");
    map.clear();
    map.clear();
    attempt(() => map.set("top", s(1)));
    attempt(() => map.set("margin", "1s"));
    return calls;
  });

  // Text that a property parses, and what it gives then.
  run("parsing", () => [
    ["top", "1px"], ["TOP", "1px"], ["top", ""], ["top", "1s"], ["top", "1px !important"], ["top", " 1px "],
    ["no-such", "1px"], ["", "1px"], ["--", "1"], ["--a", "1"], ["--a", ""], ["--a", " "], ["--a", " 1  2 "],
    ["--a", "a!b"], ["--a", ")"], ["--a", "var(--b"], ["margin", "1px"], ["margin", " 1px  2px "], ["margin", "1s"],
    ["margin", "var(--a)"], ["all", "inherit"], ["font", "1px a"], ["font", "menu"], ["color", "RED"],
    ["color", "currentColor"], ["transition-duration", "1s, 2s"], ["transition-duration", "1s, var(--a)"],
    ["transform", "none"], ["background-position", "left top"], ["background-size", "1px, 2px 3px, auto"],
    ["src", "url(a)"], ["top", "attr(data-a px)"], ["top", "env(a)"], ["top", "env(a, 1px)"], ["top", "if(else: 1px)"],
  ].map(([property, text]) => [
    property, text, ...each(() => CSSStyleValue.parse(property, text), () => CSSStyleValue.parseAll(property, text)),
  ]));
  run("parsing by the classes", () => each(
    () => CSSNumericValue.parse("1px"), () => CSSUnitValue.parse("1px"), () => CSSKeywordValue.parse("top", "auto"),
    () => CSSUnitValue.parseAll("top", "1px"), () => CSSStyleValue.parse("top"), () => CSSStyleValue.parse(),
    () => CSSStyleValue.parseAll("top"),
  ));
  run("unparsed values", () => {
    const segments = (value) => value instanceof CSSUnparsedValue
      ? [...value].map((segment) => typeof segment === "string"
        ? segment : { variable: segment.variable, fallback: segment.fallback && segments(segment.fallback) })
      : describe(value);
    return [
      "var(--a)", "var( --a )", "var(--a,)", "var(--a, )", "var(--a,1px)", "var(--a, 1px 2px )", "var(--a, var(--b))",
      "calc(1px + var(--a) * 2)", "var(--a)var(--b)", "a /**/ b var(--c) /**/ d", "'a' var(--c) url(b)", "VAR(--a)",
      "foo(var(--a, {b}))", "env(a)", "x env(a) y var(--b)", "x env(--a) y", "x env(a, var(--b)) y", "[var(--a)] b",
      "attr(a)", "#abc U+1 1e3 +1 var(--a) -1.50px", "\\61 var(--\\62)", "1 , 2 var(--a)", "var(--a",
    ].map((text) => [
      text, ...each(() => segments(CSSStyleValue.parse("--x", text)), () => segments(mapOf(`--x: ${text}`).get("--x")),
        () => segments(mapOf(`width: ${text}`).get("width"))),
    ]);
  });
  run("what numbers come out as", () => [
    ["top", "1PX"], ["top", "1e3px"], ["top", "1.0px"], ["top", "-0px"], ["top", "0"], ["z-index", "5"],
    ["z-index", "calc(1 + 2)"], ["top", "calc(1px)"], ["top", "calc(1px + 1em)"], ["top", "calc(1px - 1em)"],
    ["top", "calc(2 * (1px + 1em))"], ["top", "calc((1px + 1em) / 2)"], ["top", "min(1px, 2em, 3%)"],
    ["top", "clamp(1px, 2em, 3%)"], ["top", "clamp(none, 2em, 3%)"], ["top", "calc(1px * sign(1em))"],
    ["top", "round(1px, 2em)"], ["top", "calc(infinity * 1px)"], ["top", "calc(NaN * 1px)"], ["top", "abs(1em)"],
    ["width", "calc-size(auto, size)"], ["width", "fit-content(1px)"], ["width", "anchor-size(width)"],
    ["top", "anchor(top)"], ["top", "calc(anchor(top) + 1px)"], ["opacity", "50%"], ["opacity", "calc(50%)"],
    ["grid-auto-rows", "1fr"], ["grid-auto-rows", "minmax(1px, 2fr)"], ["line-height", "1.5"], ["flex-basis", "1in"],
    ["rotate", "1turn"], ["transition-duration", "1ms"], ["font-size", "1cqw"], ["font-size", "medium"],
    ["letter-spacing", "normal"], ["word-spacing", "0"], ["width", "99999999999px"], ["width", "0.123456789px"],
  ].map(([property, text]) => {
    const value = attempt(() => mapOf(`${property}: ${text}`).get(property));
    return [property, text, value, value?.constructor?.name, value?.unit, value?.value];
  }));
  run("transforms", () => [
    "translate(1px)", "translate(1px, 2%)", "translateX(1px)", "translateY(1px)", "translateZ(1px)",
    "translate3d(1px, 2%, 3px)", "scale(2)", "scale(2, 3)", "scale(50%)", "scaleX(2)", "scaleY(2)", "scaleZ(2)",
    "scale3d(1, 2, 3)", "rotate(1deg)", "rotate(0)", "rotateX(1deg)", "rotateY(1turn)", "rotateZ(1rad)",
    "rotate3d(1, 2, 3, 4deg)", "skew(1deg)", "skew(1deg, 2deg)", "skewX(1deg)", "skewY(1deg)", "perspective(1px)",
    "perspective(none)", "translate(1px) rotate(2deg)", "translate(calc(1px + 1%), max(1px, 2em))", "none", "inherit",
    "rotate(var(--a))", "translate(1px, 0)", "scale(calc(1 + 1))",
  ].map((text) => {
    const value = attempt(() => mapOf(`transform: ${text}`).get("transform"));
    return [
      text, value, value?.length, value?.is2D,
      value instanceof CSSTransformValue
        ? [...value].map((component) => [component.constructor.name, component.is2D, String(component)]) : "",
      attempt(() => {
        const map = mapOf();
        map.set("transform", value);
        return String(map.get("transform"));
      }),
    ];
  }));
  run("positions", () => [
    "left", "left top", "top left", "center", "center bottom", "right 1px bottom 2%", "left 1px top 2%", "1px",
    "1px 2px", "right calc(1px + 1%) top 0", "right -1px bottom 1em", "0 100%", "inherit",
  ].map((text) => ["object-position", "perspective-origin", "offset-anchor", "background-position"].map((name) => {
    const value = attempt(() => mapOf(`${name}: ${text}`).get(name));
    return [name, text, value, value?.constructor?.name, value?.x, value?.y];
  })));
  run("images", () => {
    const map = mapOf("background-image: url(\"b.png\")");
    const value = map.get("background-image");
    return [
      value, value.constructor.name, value instanceof CSSStyleValue, String(value),
      ...["list-style-image", "border-image-source", "shape-outside", "cursor", "clip-path", "content", "filter", "fill"]
        .map((name) => {
          const other = mapOf(`${name}: url(a.png)`).get(name);
          return [name, other, other?.constructor?.name, attempt(() => map.set(name, value))];
        }),
      attempt(() => CSSStyleValue.parse("background-image", "url(c.png)")),
      attempt(() => CSSStyleValue.parseAll("background-image", "url(c.png), none, image-set('a' 1x)")),
    ];
  });
  run("registered properties", () => {
    CSS.registerProperty({ name: "--map-length", syntax: "<length>", inherits: false, initialValue: "0px" });
    CSS.registerProperty({ name: "--map-list", syntax: "<color>+", inherits: false, initialValue: "red" });
    const map = mapOf("--map-length: 1px; --map-list: red blue");
    return [
      ...each(
        () => map.get("--map-length"), () => map.getAll("--map-list"), () => map.set("--map-length", px(2)),
        () => map.set("--map-length", "2px"), () => map.set("--map-length", "a"), () => map.set("--map-length", unparsed("3s")),
        () => CSSStyleValue.parse("--map-length", "1px"), () => CSSStyleValue.parse("--map-length", "a"),
        () => map.append("--map-list", "green"),
      ),
      entriesOf(map),
    ];
  });
  run("the map of a document without a window", () => {
    const element = document.implementation.createHTMLDocument("").createElement("div");
    element.attributeStyleMap.set("top", px(1));
    return [element.outerHTML, entriesOf(element.attributeStyleMap)];
  });
  run("the maps of other elements", () => [
    ["http://www.w3.org/2000/svg", "g"], ["http://www.w3.org/1998/Math/MathML", "mi"], ["a", "b"],
  ].map(([namespace, name]) => {
    const element = document.createElementNS(namespace, name);
    element.attributeStyleMap?.set("top", px(1));
    return [name, describe(element.attributeStyleMap), element.getAttribute("style")];
  }));

  // The realm of `value`, between that of `theirs`, the window of a frame, and this one.
  const realmOf = (value, theirs) =>
    value instanceof theirs.Object ? "theirs" : value instanceof Object ? "ours" : typeof value;
  // What a method of one realm makes for an object of another.
  run("the realms of what they give", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const theirs = frame.contentWindow;
    const results = [[theirs, window], [window, theirs]].map(([objects, methods]) => {
      const realms = (...values) => values.map((value) => realmOf(value, theirs));
      const element = objects.document.createElement("a");
      element.setAttribute("style", "background-image: url(a), url(b); top: 1px");
      const map = element.attributeStyleMap;
      const { entries, forEach, get, getAll } = methods.StylePropertyMapReadOnly.prototype;
      const each = [];
      forEach.call(map, (values, name) => each.push(name, ...realms(values, ...values)));
      const all = getAll.call(map, "background-image");
      // Every other member that gives an array has the same rule.
      const { assignedNodes } = methods.HTMLSlotElement.prototype;
      const slot = objects.document.createElement("slot");
      const names = methods.Element.prototype.getAttributeNames.call(element);
      const iterator = entries.call(map);
      const entry = iterator.next();
      return [
        each, realms(get.call(map, "top"), all, ...all), realms(iterator, entry, entry.value, entry.value[1]),
        realms(names, assignedNodes.call(slot)),
      ];
    });
    frame.remove();
    return results;
  });

  return JSON.stringify(cases);
})();
