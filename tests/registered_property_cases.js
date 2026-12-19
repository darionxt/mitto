// CSS.registerProperty(), which tests/test_page_registered_properties.py runs in the Page program and compares with
// what Chrome 157 gave for the same script, in tests/data/registered_property_cases.json. Its value is the cases as
// JSON, each by its name: what it returned, or the error that it threw.

(() => {
  const cases = {};
  const run = (name, f) => {
    try {
      const value = f();
      cases[name] = value === undefined ? "<undefined>" : value;
    } catch (e) {
      cases[name] = `threw ${e.constructor === DOMException ? "DOMException " : ""}${e.name}: ${e.message}`;
    }
  };
  let count = 0;
  const unused = () => `--unused-${++count}`;
  const register = (definition) => run(JSON.stringify(definition), () => CSS.registerProperty(definition));
  // A definition with a name that no case has had.
  const value = (syntax, initialValue) =>
    run(`${JSON.stringify(syntax)} of ${JSON.stringify(initialValue)}`, () =>
      CSS.registerProperty({ name: unused(), syntax, inherits: false, initialValue }));

  // The member, and what it takes.
  run("the member", () => {
    const { value, writable, enumerable, configurable } = Object.getOwnPropertyDescriptor(CSS, "registerProperty");
    return [value.name, value.length, writable, enumerable, configurable];
  });
  run("no argument", () => CSS.registerProperty());
  run("undefined", () => CSS.registerProperty(undefined));
  run("null", () => CSS.registerProperty(null));
  run("a number", () => CSS.registerProperty(1));
  run("without CSS", () => (0, CSS.registerProperty)({ name: unused(), inherits: false }));
  run("the order of the members", () => {
    const order = [];
    CSS.registerProperty({
      get syntax() { order.push("syntax"); return "*"; },
      get name() { order.push("name"); return "--order"; },
      get initialValue() { order.push("initialValue"); return undefined; },
      get inherits() { order.push("inherits"); return 0; },
    });
    return order;
  });
  register({});
  register({ name: "--no-inherits" });
  register({ inherits: true });
  register({ name: "--no-inherits", syntax: "no such <syntax>" });
  run("a name that does not convert", () => CSS.registerProperty({ name: Symbol(), inherits: false }));

  // Names.
  for (const name of ["", "-", "--", "a", "color", "-a", "--a", "--a b", "---", "--\\61", " --b", "--日", "--\0", "--A"]) {
    register({ name, inherits: false });
  }
  // A name is registered once, whatever else the definition says, and a registration that threw leaves it free.
  register({ name: "--a", inherits: true });
  register({ name: "--a", syntax: "<no-such>", inherits: false });
  register({ name: "--again", syntax: "<no-such>", inherits: false });
  register({ name: "--again", syntax: "<length>", inherits: false });
  register({ name: "--again", syntax: "<length>", inherits: false, initialValue: "red" });
  register({ name: "--again", syntax: "<length>", inherits: false, initialValue: "1px" });
  run("the same definition again", () =>
    CSS.registerProperty({ name: "--again", syntax: "<length>", inherits: false, initialValue: "1px" }));
  // The first thing wrong is the one that it tells of.
  register({ name: "again", syntax: "<no-such>", inherits: false, initialValue: "1em" });

  // Syntaxes, without and with an initial value.
  for (const syntax of [
    "*", " * ", "**", "", " ", "<length>", "< length>", "<length >", "<Length>", "<no-such>", "<length>|", "|<length>",
    "<length> | <color>", "<length> <color>", "<length>+", "<length>#", "<length>?", "<length> +", "<length>++",
    "a", "a | b", "a b", "inherit", "default", "initial | a", "a+", "*|a", "<transform-list>+", "\\61",
  ]) {
    register({ name: unused(), syntax, inherits: false });
    value(syntax, "a");
  }
  for (const [syntax, ...texts] of [
    ["*", "", " ", "a b {c}", "inherit", "initial", "revert-layer", "var(--x)", "env(x)", "1em", ")", "a;b", "!important",
      "a!", "url(a", "/**/", "x var(--y, )"],
    ["<length>", "", "1px", " 1px ", "0", "1", "1em", "1rem", "1vw", "1cqw", "1ex", "calc(1px + 2in)", "calc(1em)",
      "calc(1px + 1vh)", "1%", "1px 2px", "inherit", "var(--x)", "-5cm", "min(1px, 2px)", "calc(1px * sibling-index())"],
    ["<percentage>", "1%", "0", "calc(1% + 2%)", "1px"],
    ["<length-percentage>", "1px", "1%", "calc(1px + 1%)", "calc(1em + 1%)"],
    ["<number>", "1", "1.5", "1e3", "calc(1 / 2)", "sign(1em)", "sign(1px)", "1px"],
    ["<integer>", "1", "1.5", "calc(1.5)", "+3", "1.0"],
    ["<angle>", "1deg", "0", "1turn", "calc(1rad + 1deg)"],
    ["<time>", "1s", "0", "10ms", "-1s"],
    ["<resolution>", "1dppx", "96dpi", "1x", "0"],
    ["<color>", "red", "RED", "currentcolor", "#123", "rgb(1 2 3)", "canvas", "ButtonText", "transparent",
      "color-mix(in srgb, red, blue)", "color-mix(in srgb, currentcolor, blue)", "light-dark(red, blue)",
      "rgb(from red r g b)", "rgb(from currentcolor r g b)", "lab(1 calc(1em / 1px) 2)", "notacolor"],
    ["<custom-ident>", "a", "A", "inherit", "default", "1", "a b", "--a"],
    ["<string>", "'a'", "\"a\"", "a", "''"],
    ["<url>", "url(a)", "url('a')", "a", "src('a')"],
    ["<image>", "red", "none", "url(a)", "url('a')", "linear-gradient(red, blue)", "linear-gradient(red 1em, blue)",
      "conic-gradient(red, currentcolor)", "image-set(url(a) 1x)", "cross-fade(url(a), url(b))", "url(a) url(b)"],
    ["<transform-function>", "red", "none", "scale(2)", "translate(1px)", "translate(1em)", "scale(2) rotate(1deg)"],
    ["<transform-list>", "red", "none", "scale(2)", "scale(2) rotate(1deg)", "scale(2), rotate(1deg)"],
    ["<transform-function>#", "scale(2), rotate(1deg)", "scale(2) rotate(1deg)"],
    ["a | B", "a", "b", "B", "A"],
    ["<length>+", "1px 2px", "1px, 2px", "1px 2em", "1px"],
    ["<length>#", "1px 2px", "1px, 2px", "1px,", "1px, 1em"],
    ["<length> | <color>+", "1px", "red", "red blue", "1px 2px"],
  ]) {
    for (const text of texts) {
      value(syntax, text);
    }
  }
  // A value that does not parse leaves the name free.
  for (const [syntax, text] of [["<image>", "url(a)"], ["<transform-list>", "scale(2)"], ["<color>", "red"]]) {
    const name = unused();
    register({ name, syntax, inherits: false, initialValue: "1px" });
    register({ name, syntax, inherits: false, initialValue: text });
  }
  run("an initial value that is null", () =>
    CSS.registerProperty({ name: unused(), syntax: "<custom-ident>", inherits: false, initialValue: null }));
  run("an initial value that is undefined", () =>
    CSS.registerProperty({ name: unused(), syntax: "<custom-ident>", inherits: false, initialValue: undefined }));

  // An @property rule does not take a name from it.
  run("after an @property rule", () => {
    const style = document.createElement("style");
    style.textContent = "@property --declared { syntax: '*'; inherits: false }";
    document.head.append(style);
    return [CSS.registerProperty({ name: "--declared", inherits: true }) === undefined, style.sheet.cssRules.length];
  });
  // A declaration's text is not held to the registration.
  run("what a declaration takes", () => {
    const style = document.createElement("p").style;
    style.setProperty("--again", "red");
    return [style.cssText, CSS.supports("--again", "red"), CSS.supports("--again: red")];
  });
  return JSON.stringify(cases);
})();
