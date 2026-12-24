// Element.computedStyleMap(), which tests/test_page_computed_style_map.py runs in the Page program and compares with
// what Chrome 157 gave for the same script, in tests/data/computed_style_map_cases.json. Its value is the record as
// JSON: what each case gave, by name.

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

  const { px } = CSS;
  // No font, line or color of the machine's.
  const sheet = document.head.appendChild(document.createElement("style"));
  sheet.textContent = "#at { font: 10px / 14px a; color: rgb(1, 2, 3); background-color: white }";
  const at = document.body.appendChild(document.createElement("div"));
  at.id = "at";
  // An element in the document with `text` as its style.
  const elementWith = (text = "", name = "div", parent = at) => {
    const element = document.createElement(name);
    element.setAttribute("style", text);
    parent.replaceChildren(element);
    return element;
  };
  const mapOf = (text, name) => elementWith(text, name).computedStyleMap();
  const namesOf = (map) => [...map.keys()];
  const typeOf = (value) => value === undefined ? "<undefined>" : `${value.constructor.name} ${value}`;
  const valuesOf = (map, name) => map.getAll(name).map(typeOf).join(" | ");
  const contentsOf = (map) => [...map].map(([name, values]) => [name, values.map(typeOf).join(" | ")]);
  const group = (entries) => {
    const groups = {};
    for (const [name, value] of entries) {
      (groups[value] ??= []).push(name);
    }
    return Object.fromEntries(Object.entries(groups).map(([value, names]) => [value, names.join(" ")]));
  };

  run("the member", () => {
    const { writable, enumerable, configurable, value } = Object.getOwnPropertyDescriptor(
      Element.prototype, "computedStyleMap",
    );
    const map = at.computedStyleMap();
    return [
      writable, enumerable, configurable, value.name, value.length, Object.prototype.toString.call(map),
      map instanceof StylePropertyMap, map instanceof StylePropertyMapReadOnly, "set" in map, "clear" in map,
      ...each(
        () => value.call(document), () => at.computedStyleMap("::before") === map, () => new StylePropertyMapReadOnly(),
      ),
    ];
  });
  run("the map of an element", () => {
    const element = elementWith("top: 1px");
    const map = element.computedStyleMap();
    const result = [
      map === element.computedStyleMap(), map === at.computedStyleMap(), map === element.cloneNode().computedStyleMap(),
    ];
    element.remove();
    result.push(map === element.computedStyleMap(), map.size);
    at.append(element);
    result.push(map === element.computedStyleMap(), map.size > 0);
    return result;
  });
  // A map goes with its element out of a document with a page alone, and the documents keep the others.
  run("the maps of an element that changes its document", () => {
    const other = document.implementation.createHTMLDocument("");
    const template = document.createElement("template");
    // Which of the maps before it each one is.
    const through = (element, ...moves) => {
      const maps = [element.computedStyleMap()];
      for (const move of moves) {
        move(element);
        maps.push(element.computedStyleMap());
      }
      element.remove();
      return maps.map((map) => maps.indexOf(map));
    };
    const away = (element) => other.body.append(element);
    const back = (element) => document.body.append(element);
    const adopt = (element) => other.adoptNode(element);
    const inTemplate = (element) => template.content.append(element);
    const create = (owner) => owner.createElement("div");
    return {
      "away": through(create(document), back, away, away),
      "and back": through(create(document), back, away, back, away),
      "unread": through(create(document), (element) => [back, away, back].forEach((move) => move(element))),
      "from another document": through(create(other), away, back, away, back, away),
      "adopted": through(create(document), back, adopt, back),
      "a template's": through(create(document), back, inTemplate, back),
    };
  });

  run("the names", () => namesOf(mapOf("--b: 1; --a: 2; --A: 3; --\\e9: 4; ---: 5; --_: 6")).join(" "));
  run("the names that getComputedStyle() has too", () => {
    const element = elementWith();
    const names = new Set(namesOf(element.computedStyleMap()));
    const computed = getComputedStyle(element);
    const others = Array.from(computed).filter((name) => !names.delete(name));
    return [others.join(" "), [...names].join(" ")];
  });
  run("what each property gives", () => group(contentsOf(mapOf())));
  run("the sizes", () => {
    const size = mapOf().size;
    return [
      mapOf("--a: 1").size - size, mapOf("--a: 1; --b: 2").size - size, mapOf("display: none").size - size,
      mapOf("--a: ").size - size, mapOf("--a: initial").size - size, mapOf("--a: var(--b)").size - size,
      size === namesOf(mapOf()).length, size === getComputedStyle(elementWith()).length,
    ];
  });

  // What each text changes of what a property gives.
  const plain = new Map(contentsOf(mapOf()));
  const TEXTS = [
    "inherit", "auto", "none", "normal", "0", "1", "2.5", "3px", "-3px", "50%", "2em", "2lh", "1in", "1s", "20ms",
    "1rad", "0.5fr", "red", "currentcolor", "#12345678", "name", "'text'", "left", "center", "left top",
    "right 10px bottom 20%", "1px 2px", "a, b", "1s, 2s", "calc(1px + 1%)", "calc(2em + 1px)", "calc(1 + 2)",
    "max(1px, 2em)", "min(1px, 2%)", "all", "contents", "linear-gradient(red, currentcolor)", "scale(2)", "thin",
    "bold", "url(data:,a)",
  ];
  const properties = namesOf(mapOf());
  for (const text of TEXTS) {
    run(`what each property gives for ${text}`, () => group(properties.map((name) => {
      const element = elementWith();
      element.style.setProperty(name, text);
      const value = element.style.length ? valuesOf(element.computedStyleMap(), name) : undefined;
      return [name, value === plain.get(name) ? undefined : value];
    }).filter(([, value]) => value !== undefined)));
  }

  run("reading names", () => {
    const map = mapOf(
      "top: 1px; --a: 1; --A: 2; margin: 3px; padding: 1px 2px; -webkit-flex-grow: 2; border: 1px solid red",
    );
    return [
      "top", "TOP", "left", "--a", "--A", "--b", "margin", "margin-top", "padding", "border", "border-top", "font",
      "all", "no-such", "", "--", "src", "size", "cssFloat", "float", "-webkit-flex-grow", "flex-grow", "zoom", " top",
      "background", "flex", "inset", "transition", "animation", "grid", "grid-area", "border-radius", "border-image",
      "list-style", "overflow", "place-items", "text-decoration", "font-variant", "container", "mask", "columns",
    ].map((name) => [name, ...each(() => typeOf(map.get(name)), () => valuesOf(map, name), () => map.has(name))]);
  });
  run("reading no name", () => {
    const map = mapOf();
    return each(() => map.get(), () => map.getAll(), () => map.has());
  });
  run("iterating", () => {
    const element = elementWith("--a: 1; --b: 2");
    const map = element.computedStyleMap();
    const iterator = map.entries();
    const first = iterator.next();
    element.style.setProperty("--c", "3");
    const rest = [...iterator].slice(-2);
    element.style.setProperty("--c", "4");
    const late = [...map].slice(-1);
    const called = [];
    map.forEach(function (values, name, of) {
      if (name.startsWith("--")) {
        called.push([name, values, of === map, typeof this]);
      }
    });
    const live = map.keys();
    element.remove();
    return [first, rest, late, called, [...live].length > 100, [...map].length, String(map.values())];
  });

  run("where an element has a style", () => {
    const of = (element) => {
      const map = element.computedStyleMap();
      return [
        map.size > 0, ["top", "margin", "--a"].map((name) => typeOf(map.get(name))), map.has("--a"),
        [...map].length > 0,
      ];
    };
    const text = "top: 1px; --a: 1";
    const child = () => {
      const element = document.createElement("div");
      element.setAttribute("style", text);
      return element;
    };
    const within = (name, parent) => [name, of(parent.appendChild(child()))];
    const template = document.createElement("template");
    const other = document.implementation.createHTMLDocument("");
    at.replaceChildren();
    const place = (parentText) => {
      const parent = at.appendChild(document.createElement("div"));
      parent.setAttribute("style", parentText);
      return parent;
    };
    const host = place("");
    const root = host.attachShadow({ mode: "open" });
    const removed = at.appendChild(child());
    removed.computedStyleMap().get("top");
    removed.remove();
    const contents = place(`display: contents; ${text}`);
    return [
      ["detached", of(child())], within("in a detached element", document.createElement("div")),
      within("in a template", template.content), within("in a document without a window", other.body),
      within("in a shadow tree", root), within("in no slot", host),
      within("in a hidden element", place("display: none")),
      ["without a box", of(contents)], ["removed", of(removed)],
      within("in a closed details", at.appendChild(document.createElement("details"))),
      within("in an option", at.appendChild(document.createElement("option"))),
    ];
  });
  run("elements of other namespaces", () => [
    ["http://www.w3.org/2000/svg", "rect"], ["http://www.w3.org/1998/Math/MathML", "mi"], ["a", "b"], [null, "b"],
  ].map(([namespace, name]) => {
    const element = document.createElementNS(namespace, name);
    element.setAttribute("style", "top: 1px");
    element.setAttribute("fill", "red");
    at.replaceChildren(element);
    const map = element.computedStyleMap();
    return [
      namespace, map.size > 0, ...["top", "display", "fill", "font-style"].map((property) => valuesOf(map, property)),
    ];
  }));

  run("what changes a map", () => {
    const element = elementWith("top: 1px");
    element.className = "a";
    const map = element.computedStyleMap();
    const seen = [];
    const see = () => seen.push(["top", "left", "color", "--a"].map((name) => valuesOf(map, name)));
    see();
    element.style.top = "2px";
    see();
    element.attributeStyleMap.set("left", px(3));
    see();
    element.removeAttribute("style");
    see();
    const rule = sheet.sheet.cssRules[sheet.sheet.insertRule(".a { top: 4px; --a: b }")];
    see();
    rule.styleMap.set("top", px(5));
    see();
    rule.selectorText = ".b";
    see();
    element.className = "b";
    see();
    at.style.color = "red";
    see();
    at.style.color = "";
    sheet.sheet.deleteRule(0);
    see();
    return seen;
  });
  run("widths of sides without a style", () => {
    const text = "border: 3px none; outline: 4px none; column-rule: 5px none";
    const element = elementWith(text);
    const computed = getComputedStyle(element);
    return [
      "border-top-width", "border-left-width", "border-width", "border-top", "border", "outline-width", "outline",
      "column-rule-width", "column-rule", "row-rule-width",
    ].map((name) => [name, valuesOf(element.computedStyleMap(), name), computed.getPropertyValue(name)]);
  });
  run("what depends on a box", () => {
    const element = elementWith(
      "display: block; position: relative; width: 50%; height: auto; margin: 10%; padding: calc(1px + 1%); top: 5%; "
      + "line-height: 1.5; transform: translate(10%, 2em) rotate(10deg); transform-origin: 10% 2px; "
      + "perspective-origin: 0 0; grid-template-columns: 1fr 2fr; min-width: auto; max-height: 2em; "
      + "border-radius: 10% / 2px; font-size: 2em",
    );
    const computed = getComputedStyle(element);
    return [
      "width", "height", "margin-top", "margin", "padding-left", "padding", "top", "bottom", "line-height", "transform",
      "transform-origin", "perspective-origin", "grid-template-columns", "min-width", "max-height", "font-size",
      "border-top-left-radius", "inline-size", "block-size",
    ].map((name) => [name, valuesOf(element.computedStyleMap(), name), computed.getPropertyValue(name)]);
  });
  run("transforms", () => [
    "none", "matrix(1, 2, 3, 4, 5, 6)", "translate(1em, 10%)", "translate3d(0, 0, 1em)", "rotate(1turn)",
    "rotate3d(1, 2, 3, 1rad)", "scale(2) skew(1deg, 2deg)", "perspective(1em)", "perspective(none)",
    "scale(2) matrix(1, 0, 0, 1, 0, 0)", "translate(calc(1em + 10%))", "translateX(1px) translateY(2px)",
  ].map((text) => {
    const value = attempt(() => mapOf(`transform: ${text}`).get("transform"));
    return [text, typeOf(value), value instanceof CSSTransformValue ? [...value].map(typeOf) : value];
  }));
  run("other values", () => [
    ["translate", "1em 10%"], ["rotate", "1turn"], ["rotate", "x 1rad"], ["scale", "2 3"], ["translate", "none"],
    ["opacity", "50%"], ["opacity", "2"], ["z-index", "calc(1.5)"], ["line-height", "150%"], ["line-height", "2"],
    ["font-weight", "bolder"], ["font-size", "larger"], ["font-size", "smaller"], ["font-family", "a, 'b c'"],
    ["object-position", "1em 2%"], ["background-position", "1em 2%, left"], ["background-image", "url(data:,a), none"],
    ["background-size", "1em, auto 2px, cover"], ["transition-duration", "20ms, calc(1s + 1ms)"],
    ["transition-timing-function", "ease, steps(2)"], ["animation-name", "a, none, 'b'"], ["content", "'a' counter(b)"],
    ["box-shadow", "1em 1px red"], ["filter", "blur(1em)"], ["clip-path", "inset(1em)"], ["clip-path", "border-box"],
    ["will-change", "top, left"], ["contain", "size layout"], ["contain", "strict"], ["display", "inline flex"],
    ["float", "left"], ["position", "absolute"], ["vertical-align", "1em"], ["border-top-left-radius", "1em 2%"],
    ["grid-template-areas", "'a b'"], ["grid-auto-flow", "row dense"], ["grid-row-start", "span 2"],
    ["offset-rotate", "auto 1rad"],
    ["caret-color", "auto"], ["accent-color", "red"], ["color", "color-mix(in srgb, red, blue)"],
    ["color", "#12345678"],
    ["color-scheme", "dark light"], ["text-indent", "1em hanging"], ["tab-size", "2em"], ["aspect-ratio", "auto 1 / 2"],
    ["container-name", "a b"], ["anchor-name", "--a"], ["counter-reset", "a 2"], ["quotes", "'a' 'b'"],
    ["text-decoration-line", "underline overline"], ["font-variant-ligatures", "none"],
    ["font-variant-numeric", "ordinal"],
    ["width", "min(1em, 10%)"], ["width", "fit-content(1em)"], ["width", "calc-size(auto, size + 1em)"],
    ["width", "calc(1em + 1px)"], ["width", "calc(10% + 0px)"], ["margin-left", "calc(-1 * 2%)"],
  ].map(([name, text]) => [name, text, valuesOf(mapOf(`${name}: ${text}`), name)]));
  run("custom properties", () => [
    "1px", " 1px ", "", " ", "1em", "a  b", "var(--no)", "var(--no, 2)", "var(--other)", "x var(--other) y", "{a: b}",
    "url(a)", "initial", "inherit", "'a'", "calc(1px + 1em)", "#ABC", "unset", "var(--a)",
  ].map((text) => {
    const map = mapOf(`--other: b c; --a: ${text}`);
    const value = map.get("--a");
    return [
      text, typeOf(value), valuesOf(map, "--a"), map.has("--a"),
      value instanceof CSSUnparsedValue ? [...value].map(describe) : value,
    ];
  }));
  run("registered properties", () => {
    const register = (name, syntax, initialValue, inherits = false) => attempt(
      () => CSS.registerProperty({ name, syntax, initialValue, inherits }),
    );
    const registered = [
      register("--length", "<length>", "1px"), register("--lengths", "<length>+", "1px 2px"),
      register("--list", "<length>#", "1px, 2px"), register("--number", "<number>", "1"),
      register("--color", "<color>", "red"), register("--ident", "<custom-ident>", "a"),
      register("--either", "auto | <percentage>", "auto"), register("--any", "*"), register("--some", "*", "a b"),
      register("--transform", "<transform-list>", "scale(2)"), register("--image", "<image>", "url(data:,a)"),
      register("--mixed", "<length-percentage>", "1%"), register("--string", "<string>", "'a'"),
      register("--inherited", "<length>", "3px", true),
    ];
    const names = [
      "--length", "--lengths", "--list", "--number", "--color", "--ident", "--either", "--any", "--some", "--transform",
      "--image", "--mixed", "--string", "--inherited",
    ];
    const read = (text) => {
      const map = mapOf(text);
      return names.map((name) => [name, valuesOf(map, name), map.has(name)]);
    };
    at.style.setProperty("--inherited", "2em");
    const unset = read("");
    const text = "--length: 2em; --lengths: 1em calc(1px + 1em); --list: 3px, 1em; --number: calc(1 + 2); "
      + "--color: currentcolor; --ident: b; --either: 10%; --any: 1em; --some: ; "
      + "--transform: translate(1em) rotate(1turn); --image: none; --mixed: calc(1em + 1%); --string: 'b'; "
      + "--inherited: 4em";
    const size = mapOf().size;
    const result = {
      registered, unset, set: read(text),
      invalid: read("--length: a; --color: 1px; --number: var(--no); --inherited: 1s"), sizes: [size - plain.size],
    };
    const all = mapOf(`${text}; --other: 1em`);
    result.sizes.push(all.size - size);
    result.names = namesOf(all).filter((name) => name.startsWith("--")).join(" ");
    result.entries = [...all].slice(-3).map(([name, values]) => [name, values.map(typeOf)]);
    at.style.removeProperty("--inherited");
    return result;
  });

  at.remove();
  sheet.remove();
  return JSON.stringify(cases);
})()
