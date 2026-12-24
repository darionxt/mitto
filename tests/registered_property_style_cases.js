// What registered custom properties change in the styles of a page, which tests/test_page_registered_properties.py
// runs in the Page program and compares with what Chrome 157 gave for the same script, in
// tests/data/registered_property_style_cases.json. Its value is the cases as JSON, each by its name. No case shows a
// value that the window or the system's fonts decide.

(() => {
  const cases = {};
  const root = document.documentElement;
  const sheets = [];
  const sheetOf = (text, parent = document.head) => {
    const style = document.createElement("style");
    style.textContent = text;
    parent.append(style);
    sheets.push(style);
    return style;
  };
  const rule = (name, syntax, initial, inherits = false) => {
    const value = initial === undefined ? "" : `initial-value: ${initial}`;
    return `@property ${name} { syntax: "${syntax}"; inherits: ${inherits}; ${value} }\n`;
  };
  // Each case has a document without sheets, registrations by @property and attributes.
  const run = (name, f) => {
    try {
      cases[name] = f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    for (const style of sheets.splice(0)) {
      style.remove();
    }
    document.body.textContent = "";
    root.removeAttribute("style");
    document.body.removeAttribute("style");
  };
  const elementOf = (style, parent = document.body, name = "p") => {
    const element = document.createElement(name);
    element.style.cssText = style;
    return parent.appendChild(element);
  };
  const valuesOf = (element, names, pseudo) => {
    const style = getComputedStyle(element, pseudo);
    return names.split(" ").map((name) => style.getPropertyValue(name));
  };
  const namesOf = (style) => [...style].filter((name) => name.startsWith("--"));

  // The initial value, and then the computed one of each text, as getComputedStyle() and then var() has them.
  run("values", () =>
    [
      ["*", " a  b ", "1em", "", "calc(1px + 1px)", "red"],
      ["<length>", "1in", "2em", "0", "calc(1em + 1px)", "calc(-1 * 1pt)", "min(1em, 2px)", "1%", "1", "2rem", "2lh"],
      ["<percentage>", "1%", "calc(1% + 2%)", "1px", "250%"],
      ["<length-percentage>", "0%", "2em", "calc(1em + 1%)", "calc(0px + 1%)", "max(1em, 1%)"],
      ["<number>", "0", "calc(1 / 3)", "1e3", "-0.50", "1px"],
      ["<integer>", "0", "calc(1.5)", "calc(2.4 + 0.2)", "+3", "1.5"],
      ["<angle>", "0deg", "1turn", "calc(1rad)", "100grad", "0"],
      ["<time>", "0s", "100ms", "calc(1s + 1ms)"],
      ["<resolution>", "1x", "96dpi", "calc(1x + 1dppx)"],
      ["<color>", "red", "currentcolor", "RED", "#1234", "hsl(120 100% 50%)", "color-mix(in srgb, currentcolor, blue)",
        "color(srgb 1 0 0)", "light-dark(red, blue)", "transparent", "oklch(from currentcolor l c h)", "none"],
      ["<custom-ident>", "a", "B", "a b", "inherit"],
      ["<string>", "'a'", "\"b\"", "'\\62'"],
      ["<url>", "url(data:,a)", "url('data:,b')", "url(\"https://a.test/x y\")", "a"],
      ["<image>", "url(data:,a)", "linear-gradient(red, 1em, currentcolor)", "none", "image-set('data:,a' 1x)"],
      ["<transform-function>", "scale(1)", "translate(1em, 2%)", "rotate(1turn)", "none"],
      ["<transform-list>", "scale(1)", "translateX(1em) rotate(calc(1deg + 1deg))"],
      ["<length>+", "0px", "1em 2px", "1px"],
      ["<length>#", "0px", "1em, 2px", "1em 2px"],
      ["auto | <length>", "auto", "1em", "AUTO", "auto"],
    ].map(([syntax, initial, ...texts], index) => {
      const name = `--v${index}`;
      sheetOf(rule(name, syntax, initial));
      const read = (text) =>
        valuesOf(elementOf(`font-size: 10px; line-height: 3; color: lime; --t: var(${name}); ${text}`), `${name} --t`);
      return [syntax, read(""), ...texts.map((text) => [text, ...read(`${name}: ${text}`)])];
    }));

  run("an initial value and the color scheme", () => {
    sheetOf(rule("--c", "<color>", "light-dark(red, blue)") + rule("--s", "<color>", "canvas"));
    return ["light", "dark"].map((scheme) => [
      valuesOf(elementOf(`color-scheme: ${scheme}`), "--c --s"),
      valuesOf(elementOf(`color-scheme: ${scheme}; --c: light-dark(red, blue)`), "--c"),
    ]);
  });

  run("invalid values and keywords", () => {
    sheetOf(rule("--own", "<length>", "1px") + rule("--inherited", "<length>", "2px", true) + rule("--any", "*")
      + rule("--some", "*", "a") + rule("--tokens", "*", "b", true));
    const names = "--own --inherited --any --some --tokens --none";
    const parent = elementOf(names.split(" ").map((name) => `${name}: 5px`).join("; "), document.body, "div");
    const all = (text) => text && names.split(" ").map((name) => `${name}: ${text}`).join("; ");
    return [
      "", "red", "1px 2px", "var(--no)", "var(--no, 3px)", "var(--no, red)", "initial", "inherit", "unset", "revert",
      "revert-layer", "var(--no, initial)", "var(--no, inherit)", "var(--no, unset)", "var(--no, revert)",
    ].map((text) => [text, ...valuesOf(elementOf(all(text), parent), names)]);
  });

  run("inheritance", () => {
    sheetOf(rule("--own", "<length>", "1px") + rule("--inherited", "<length>", "2px", true)
      + rule("--color", "<color>", "red", true));
    const parent = elementOf("font-size: 10px; color: lime; --own: 2em; --inherited: 2em; --tokens: 2em; "
      + "--color: currentcolor", document.body, "div");
    const child = elementOf("font-size: 20px; color: blue; width: var(--inherited); height: var(--tokens)", parent);
    const explicit = elementOf("font-size: 20px; --own: inherit", child);
    const names = "--own --inherited --tokens --color";
    const result = [
      valuesOf(child, `${names} width height`), valuesOf(explicit, names), valuesOf(child, names, "::before"),
    ];
    parent.style.setProperty("--own", "3em");
    return [...result, valuesOf(explicit, names)];
  });

  // A length by the font or the line of an element whose font-size or line-height goes by it.
  run("circles with the font and the line", () => {
    sheetOf(rule("--x", "<length>", "3px") + rule("--n", "<number>", "3") + rule("--any", "*", "4px")
      + rule("--i", "<length>", "5px", true));
    const parent = elementOf("font-size: 20px; line-height: 30px; --i: 6px", document.body, "div");
    const names = "font-size line-height --x --any --i --tokens --t";
    const styles = [
      "font-size: var(--x); --x: 2em", "font-size: var(--x, 7px); --x: 2em", "font-size: var(--x); --x: 2rem",
      "font-size: var(--x); --x: 2lh", "font-size: var(--x); --x: 2rlh", "font-size: var(--x); --x: calc(1em + 1px)",
      "font-size: var(--x); --x: 25px", "font-size: var(--i); --i: 2em", "font-size: var(--any); --any: 2em",
      "font-size: var(--any); --any: 2lh", "font-size: var(--tokens); --tokens: 2em",
      "font-size: var(--tokens); --tokens: 2lh", "font-size: var(--tokens); --tokens: var(--x); --x: 2em",
      "line-height: var(--x); --x: 2em", "line-height: var(--x); --x: 2lh", "line-height: var(--x); --x: 2rlh",
      "line-height: var(--x); --x: 2rem", "line-height: var(--any); --any: 2lh", "line-height: var(--any); --any: 2em",
      "line-height: var(--tokens); --tokens: 2lh", "line-height: calc(1px * var(--n)); --n: calc(1em / 1px)",
      "font-size: 1em; --x: 2em", "font: var(--x) serif; --x: 2em", "font: 10px/var(--x) serif; --x: 2lh",
      "--x: 2em; font-size: calc(1px + var(--no, var(--x)))", "zoom: var(--n); --n: 2; --x: 2em",
    ];
    // The line of the root element's parent, or its own, is that of the system's font.
    const goesByTheFont = /rlh|font-size: var\(--any\); --any: 2lh|--tokens: 2lh|serif; --x: 2lh/;
    return styles.map((style) => {
      const element = elementOf(`--t: var(--x, 8px); ${style}`, parent);
      root.style.cssText = "font-size: 20px; line-height: 30px";
      const values = [valuesOf(element, names)];
      // Only one that is generated is an element of its own.
      for (const content of ['content: ""; ', ""]) {
        const sheet = sheetOf(`html::before { ${content}--t: var(--x, 8px); ${style} }`);
        values.push(valuesOf(root, names, "::before"));
        sheet.remove();
      }
      // The root element's own rem goes by its font too.
      root.style.cssText = `--t: var(--x, 8px); ${style}`;
      return [style, ...values, goesByTheFont.test(style) ? null : valuesOf(root, names)];
    });
  });

  run("the root element's own in its pseudo-element", () => ['content: ""; ', ""].map((content) => {
    const sheet = sheetOf(`html::before { ${content}text-align: -webkit-match-parent }`);
    const { textAlign } = getComputedStyle(root, "::before");
    sheet.remove();
    return textAlign;
  }));

  run("the root element's first letter", () => {
    sheetOf(rule("--x", "<length>", "3px"));
    const text = document.createTextNode("Text");
    document.body.prepend(text);
    const sheet = sheetOf("html::first-letter { --x: 2rem; font-size: var(--x) }");
    const values = valuesOf(root, "--x font-size", "::first-letter");
    sheet.remove();
    text.remove();
    return values;
  });

  run("rem in the root element's pseudo-elements", () => {
    sheetOf(rule("--x", "<length>", "3px") + rule("--y", "<length>", "3px"));
    root.style.cssText = "font-size: 20px; line-height: 30px";
    return ["::before", "::after", "::first-letter", "::first-line", "::selection"].map((pseudo) =>
      ['content: ""; ', ""].map((content) => {
        const sheet = sheetOf(`html${pseudo} { ${content}font-size: 2rem; line-height: 40px; --x: 2rem; --y: 1rlh }`);
        const values = valuesOf(root, "font-size --x --y", pseudo);
        sheet.remove();
        return values;
      }));
  });

  run("circles of custom properties", () => {
    sheetOf(rule("--a", "<length>", "1px") + rule("--b", "<length>", "2px") + rule("--any", "*", "a"));
    return [
      "--a: var(--b); --b: var(--a)", "--a: var(--b, 5px); --b: var(--a, 5px)", "--a: var(--c); --c: var(--a)",
      "--a: var(--a)", "--any: var(--any, b)", "--any: var(--c); --c: var(--any)", "--a: var(--c, var(--a)); --c: 9px",
    ].map((style) => {
      const element = elementOf(`${style}; --t: var(--a, 7px) var(--any, x)`);
      return [style, ...valuesOf(element, "--a --b --c --any --t")];
    });
  });

  run("in other properties", () => {
    sheetOf(rule("--x", "<length>", "1px") + rule("--c", "<color>", "red") + rule("--n", "<number>", "2"));
    return [
      "", "--x: 2em; --c: currentcolor; --n: calc(1 + 2)", "--x: red; --c: 1px; --n: var(--no)",
      "--x: attr(data-x px); --n: attr(data-x type(<number>))",
    ].map((style) => {
      const element = elementOf(`font-size: 10px; color: blue; width: calc(var(--x) * var(--n)); margin: 0 var(--x);
        border: var(--x) solid var(--c); opacity: calc(var(--n) / 10); ${style}`);
      element.dataset.x = "7";
      return [style, ...valuesOf(element, "margin-left border-top-color border-left-width opacity --x --c --n")];
    });
  });

  // Which registration counts, by the initial value.
  run("rules", () => {
    const one = rule("--x", "*", "1");
    const two = rule("--x", "*", "2");
    const invalid = "@property --x { syntax: '<length>'; inherits: false; initial-value: 1em }";
    const incomplete = "@property --x { syntax: '*' }";
    return [
      one, one + two, `${one} @layer a { ${two} }`, `@layer a { ${two} } ${one}`,
      `@layer a, b; @layer b { ${one} } @layer a { ${two} }`, `@layer a { ${one} } @layer a { ${two} }`,
      `@layer a { ${one} @layer b { ${two} } }`, one + invalid, one + incomplete, `@layer a { ${one} } ${invalid}`,
      `@media not all { ${one} }`, `@media all { ${one} }`, `@supports (color: red) { ${one} }`,
      `@container (width > 0px) { ${one} }`, `p { ${one} }`, `@scope (p) { ${one} }`, `@starting-style { ${one} }`,
    ].map((text) => {
      const style = sheetOf(text);
      const values = valuesOf(elementOf(""), "--x");
      style.remove();
      return [text, ...values];
    });
  });

  run("sheets that come and go", () => {
    const p = elementOf("--x: 1in");
    const child = elementOf("", p);
    const read = () => [...valuesOf(p, "--x"), ...valuesOf(child, "--x")];
    const values = [read()];
    const first = sheetOf(rule("--x", "<length>", "2px"));
    values.push(read());
    const second = sheetOf(rule("--x", "*", "a"));
    values.push(read());
    second.disabled = true;
    second.sheet.disabled = true;
    values.push(read());
    first.sheet.deleteRule(0);
    values.push(read());
    first.sheet.insertRule(rule("--x", "<length>", "3px", true));
    values.push(read());
    first.media = "not all";
    values.push(read());
    first.media = "";
    first.remove();
    values.push(read());
    const adopted = new CSSStyleSheet();
    adopted.replaceSync(rule("--x", "<length>", "4px"));
    document.adoptedStyleSheets = [adopted];
    values.push(read());
    adopted.replaceSync(rule("--x", "<length>", "5px"));
    values.push(read());
    document.adoptedStyleSheets = [];
    values.push(read());
    return values;
  });

  // Chrome registers nothing for a rule of a shadow tree, whose own elements have the document's registrations.
  run("shadow trees", () => {
    sheetOf(rule("--document", "<length>", "1px"));
    const host = elementOf("--document: 1in; --shadow: 1in; --adopted: 1in", document.body, "div");
    const shadow = host.attachShadow({ mode: "open" });
    sheetOf(rule("--shadow", "<length>", "2px") + rule("--document", "<length>", "3px"), shadow);
    const adopted = new CSSStyleSheet();
    adopted.replaceSync(rule("--adopted", "<length>", "4px"));
    shadow.adoptedStyleSheets = [adopted];
    const inner = elementOf("", shadow);
    const names = "--document --shadow --adopted";
    return [valuesOf(host, names), valuesOf(inner, names), valuesOf(document.body, names)];
  });

  run("CSS.registerProperty()", () => {
    sheetOf(rule("--registered", "*", "a", true));
    const p = elementOf("--registered: 1in; --later: 1in");
    const child = elementOf("", p);
    const names = "--registered --later";
    const values = [valuesOf(p, names), valuesOf(child, names)];
    // A style object shows the change too.
    const style = getComputedStyle(child);
    CSS.registerProperty({ name: "--registered", syntax: "<length>", inherits: false, initialValue: "2px" });
    values.push(valuesOf(p, names), valuesOf(child, names), style.getPropertyValue("--registered"));
    CSS.registerProperty({ name: "--later", syntax: "<length>", inherits: false, initialValue: "3px" });
    values.push(valuesOf(p, names), valuesOf(child, names));
    // It wins over a rule that comes later.
    sheetOf(rule("--registered", "*", "b"));
    values.push(valuesOf(child, names));
    return values;
  });

  run("style() conditions", () => {
    sheetOf(rule("--x", "<length>", "1px") + rule("--i", "<length>", "2px", true) + rule("--any", "*", "a b")
      + rule("--none", "*") + rule("--c", "<color>", "red"));
    const parent = elementOf("--x: 3px; --i: 3px; --any: c; --none: d; --t: 3px", document.body, "div");
    const styles = ["", "--x: 1in; --i: 1in; --any: 1in; --none: 1in; --c: #f00; --t: 1in; font-size: 96px"];
    return [
      "--x", "--x: 1px", "--x: 96px", "--x: 1in", "--x: 1em", "--x: calc(48px * 2)", "--x: initial", "--x: inherit",
      "--x: unset", "--x: revert", "--x: red", "--x: var(--i)", "--x: var(--no)", "--x: var(--x)", "--x > 50px",
      "--i", "--i: 3px", "--i: initial", "--i: inherit", "--i: unset", "--i: 1in",
      "--any", "--any: a b", "--any: a  b", "--any: 96px", "--any: 1in", "--any: initial", "--any: inherit",
      "--any: unset", "--any: var(--no)",
      "--none", "--none: initial", "--none: d", "--none: inherit", "--none: unset",
      "--c", "--c: red", "--c: rgb(255 0 0)", "--c: currentcolor", "--c: initial",
      "--t: 1in", "--t: 96px", "--t: initial", "--t: inherit", "--t",
    ].map((condition) => {
      const sheet = sheetOf(`@container style(${condition}) { span { --answer: yes } }`);
      const answers = styles.map((style) => {
        const container = elementOf(style, parent, "div");
        const [queried] = valuesOf(elementOf("", container, "span"), "--answer");
        container.style.setProperty("--if", `if(style(${condition}): yes; else: no)`);
        return `${queried || "no"} ${valuesOf(container, "--if")}`;
      });
      sheet.remove();
      return [condition, ...answers];
    });
  });

  run("functions", () => {
    sheetOf(rule("--x", "<length>", "1px")
      + `@function --own() { result: var(--x) }
         @function --local() { --x: 2em; result: var(--x) }
         @function --argument(--x) { result: var(--x) }
         @function --typed(--y <length>) returns <length> { result: calc(var(--x) + var(--y)) }
         @function --keyword() { --x: inherit; result: var(--x) }`);
    return ["", "--x: 3em"].map((style) =>
      ["--own()", "--local()", "--argument(4em)", "--typed(1em)", "--keyword()"].map((call) =>
        valuesOf(elementOf(`font-size: 10px; ${style}; --t: ${call}`), "--t")[0]));
  });

  run("pseudo-elements", () => {
    sheetOf(rule("--own", "<length>", "1px") + rule("--inherited", "<length>", "2px", true)
      + `p { --own: 3px; --inherited: 3px; font-size: 10px }
         p::before { content: ""; font-size: 20px; width: var(--own) }
         p::after { content: ""; --own: inherit; --inherited: 1em; font-size: 20px }
         p::selection { color: red; --own: 4px }
         p.none::selection { --own: red }`);
    const p = elementOf("");
    const none = elementOf("");
    none.className = "none";
    return ["::before", "::after", "::selection", "::marker"].map((pseudo) => [
      pseudo, ...valuesOf(p, "--own --inherited", pseudo), ...valuesOf(none, "--own --inherited", pseudo),
    ]);
  });

  run("names", () => {
    sheetOf(rule("--a", "<length>", "1px") + rule("--b", "*") + rule("--c", "*", "c", true));
    const p = elementOf("--d: d; --b: initial; --a: 2px");
    const style = getComputedStyle(p);
    const mapNames = [...p.computedStyleMap()].map(([name]) => name).filter((name) => name.startsWith("--"));
    // Chrome gives names whose hashes meet, as those of three here do, in the order of their addresses.
    return [
      namesOf(style).sort(), mapNames, namesOf(getComputedStyle(document.body)).sort(),
      p.computedStyleMap().get("--a").toString(), p.computedStyleMap().get("--c").constructor.name,
    ];
  });

  run("a url() in computedStyleMap(), by the syntax that takes it", () =>
    ["<url>", "<image>", "<url> | <image>", "<image> | <url>", "<image>+", "<url>#"].map((syntax, index) => {
      const name = `--u${index}`;
      const pair = "light-dark(url(data:,b), url(data:,c))";
      sheetOf(rule(name, syntax, "url(data:,a)"));
      return [syntax, ...["", `${name}: url(data:,b)`, `color-scheme: light; ${name}: ${pair}`,
        `color-scheme: dark; ${name}: ${pair}`].map((text) =>
        elementOf(text).computedStyleMap().getAll(name).map((value) => `${value.constructor.name} ${value}`))];
    }));

  run("siblings in a value from another tree", () => {
    sheetOf(rule("--own", "<number>", "0") + rule("--own-list", "<number>+", "0")
      + "div::part(part) { --own: sibling-index(); --own-list: 1 sibling-index(); --plain: sibling-index() }");
    const host = elementOf("", document.body, "div");
    host.attachShadow({ mode: "open" }).innerHTML = "<i></i><i></i><i part=part></i>";
    return valuesOf(host.shadowRoot.lastChild, "--own --own-list --plain");
  });

  // Without ex, ch, ic, cap and their root units, for which Chrome crashes.
  run("initial values by the font in a function that hides it", () =>
    ["em", "rem", "lh", "rlh"].flatMap((unit) => [
      `lab(1 calc(1${unit} / 1px) 2)`,
      `light-dark(lab(1 calc(1${unit} / 1px) 2), red)`,
      `contrast-color(lab(1 calc(1${unit} / 1px) 2))`,
    ]).map((initial, index) => {
      sheetOf(rule(`--f${index}`, "<color>", initial));
      return [initial, ...valuesOf(elementOf("font-size: 10px"), `--f${index}`)];
    }));

  run("elements without a box or a document", () => {
    sheetOf(rule("--x", "<length>", "1px"));
    const hidden = elementOf("display: none; --x: 1in");
    const inner = elementOf("", hidden);
    const detached = document.createElement("p");
    detached.style.setProperty("--x", "1in");
    return [hidden, inner, detached].map((element) => valuesOf(element, "--x")[0]);
  });

  return JSON.stringify(cases);
})();
