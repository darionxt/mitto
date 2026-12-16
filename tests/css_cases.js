// CSS.supports(), CSS.escape() and some of matchMedia(), which tests/test_page_css.py runs in the Page program and
// compares with what Chrome 157 gave for the same script, in tests/data/css_cases.json. The test puts `names` and
// `keywords` before the script: the names of properties and the value keywords of the recording. Its value is the
// record as JSON:
// - names: the names that take a CSS-wide keyword, which are those that a declaration can have.
// - references: the names that take a value with var().
// - values: the keywords that each property of `keywords` takes, of all the keywords.
// - cases: the value or error of each other case, by name.

(() => {
  const cases = {};
  const run = (name, f) => {
    try {
      const value = f();
      cases[name] = typeof value + ":" + String(value);
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
  };
  const declaration = (property, value) =>
    run(`supports(${JSON.stringify(property)}, ${JSON.stringify(value)})`, () => CSS.supports(property, value));
  const condition = (text) => run(`supports(${JSON.stringify(text)})`, () => CSS.supports(text));
  const escape = (text) => run(`escape(${JSON.stringify(text)})`, () => CSS.escape(text));

  // The members, and what they take.
  run("the members", () =>
    ["supports", "escape"].map((name) => {
      const { value, writable, enumerable, configurable } = Object.getOwnPropertyDescriptor(CSS, name);
      return [name, value.name, value.length, writable, enumerable, configurable];
    }));
  run("supports()", () => CSS.supports());
  run("supports(undefined)", () => CSS.supports(undefined));
  run("supports(null, null)", () => CSS.supports(null, null));
  run("supports(Symbol(), '')", () => CSS.supports(Symbol(), ""));
  run("supports('float', undefined)", () => CSS.supports("float", undefined));
  run("supports(object, object)", () => CSS.supports({ toString: () => "float" }, { toString: () => "left" }));
  run("supports(float, left, more)", () => CSS.supports("float", "left", "more"));
  run("supports without CSS", () => (0, CSS.supports)("float", "left"));
  run("escape()", () => CSS.escape());
  run("escape(null)", () => CSS.escape(null));
  run("escape(Symbol())", () => CSS.escape(Symbol()));

  // A property and its value.
  for (const [property, value] of [
    ["float", "left"], ["FLOAT", "LEFT"], ["float", " left "], ["float", "/**/left/**/"], ["float", "lef\\74"],
    ["fl\\6f at", "left"], [" float", "left"], ["float ", "left"], ["", "left"], ["float", ""], ["float", " "],
    ["float", "left right"], ["float", "left;"], ["float", "left !important"], ["float", "left}"], ["float", "(left)"],
    ["float", "'left'"], ["float", "left\0"], ["flo", "left"], ["cssFloat", "left"], ["css-float", "left"],
    ["float", "initial"], ["float", "INHERIT"], ["float", "unset"], ["float", "revert"], ["float", "revert-layer"],
    ["float", "revert-rule"], ["float", "default"], ["float", "inherit inherit"], ["float", "inherit !important"],
    ["float", "var(--a)"], ["float", "var(--a) !important"], ["float", "var(--a,)"], ["float", "var(--a, left)"],
    ["float", "var(a)"], ["float", "var()"], ["float", "var(--)"], ["float", "var(--a b)"], ["float", "var(--a, !)"],
    ["float", "var(--a, ;)"], ["float", "var(--a, ])"], ["float", "var(--a, {)"], ["float", "VAR(--a)"],
    ["float", "var( --a )"], ["float", "var(--a"], ["float", "x var(--a) y"], ["float", "[var(--a)]"],
    ["float", "{var(--a)}"], ["float", "{var(--a)} x"], ["float", "f(var(--a))"], ["float", "env(a)"],
    ["float", "env(a 1)"], ["float", "env(a -1)"], ["float", "env(a 1.5)"], ["float", "env(a 1 2, x)"],
    ["float", "env(--a)"], ["float", "env()"], ["float", "env(1)"], ["float", "attr(a)"], ["float", "attr(a px)"],
    ["float", "attr(a type(<length>))"], ["float", "attr(a type(*))"], ["float", "attr(a type(<length>+), 1)"],
    ["float", "attr(a type(<nothing>))"], ["float", "attr(a raw-string)"], ["float", "attr(a number)"],
    ["float", "attr(a number )"], ["float", "attr(a %)"], ["float", "attr(a % )"], ["float", "attr(a raw-string , b)"],
    ["float", "attr(a raw-string, b)"], ["float", "attr(a px )"], ["float", "attr(a type(<length>) )"],
    ["float", "attr(a, left)"], ["float", "attr()"], ["float", "attr(1)"], ["float", "attr(a b c)"],
    ["float", "attr(a|b)"], ["float", "attr(|b)"], ["float", "random-item(auto, left, right)"],
    ["float", "--f()"], ["float", "--f(1, 2)"], ["float", "--f"], ["float", "inherit(--a)"],
    ["display", "inherit"], ["color", "var(--a)"], ["margin", "initial"], ["margin", "var(--a) 1px"],
    ["--a", ""], ["--a", " "], ["--a", "x"], ["--a", "!"], ["--a", "!important"], ["--a", "x !important"],
    ["--a", ";"], ["--a", "a;b"], ["--a", "{a;b}"], ["--a", "}"], ["--a", ")"], ["--a", "("], ["--a", "'"],
    ["--a", "'\n'"], ["--a", "url(a b)"], ["--a", "url('a'"], ["--a", "inherit"], ["--a", "var(--a)"],
    ["--a", "var(a)"], ["--a", "/**/"], ["--", "x"], ["--1", "x"], ["--A", "x"], ["-a", "x"], ["--\\61", "x"],
    ["-webkit-user-select", "none"], ["-WebKit-User-Select", "none"], ["word-wrap", "anywhere"],
    ["-internal-visited-color", "red"], ["-internal-empty-line-height", "inherit"], ["variable", "inherit"],
    ["src", "inherit"], ["font-display", "swap"], ["syntax", "inherit"], ["page-orientation", "upright"],
    ["all", "initial"], ["all", "left"], ["ALL", "revert"],
  ]) {
    declaration(property, value);
  }

  // A condition.
  for (const text of [
    "", " ", "(", ")", "()", "float", "float: left", "float:left", " float : left ", "float: left;", "float: no",
    "float: left !important", "(float: left)", "((float: left))", "(((((float: left)))))", "(float: left", "float: left)",
    "(float:left)(float:left)", "not (float: left)", "not (float: no)", "not(float: no)", "NOT (float: no)",
    "not float: no", "not not (float: left)", "not (not (float: left))", "(not (float: no))",
    "(float: left) and (clear: both)", "(float: left) and (clear: no)", "(float: left) AND (clear: both)",
    "(float: left) and(clear: both)", "(float: left)and (clear: both)", "(float: no) or (clear: both)",
    "(float: no) or (clear: no)", "(float: left) and (clear: both) or (clear: no)",
    "((float: left) and (clear: no)) or (clear: both)", "(float: left) or (clear: both) and (clear: no)",
    "(float: left) and not (clear: no)", "(float: left) and (not (clear: no))", "(float: left) and",
    "(float: left) nor (clear: both)", "(float: left),(clear: both)", "/* */(float: left)/* */",
    "(float: left) and (unknown)", "(float: left) or (unknown)", "(unknown) or (float: left)", "not (unknown)",
    "unknown(float)", "not unknown(float)", "unknown(float) or (float: left)", "unknown(]) or (float: left)",
    "(]) or (float: left)", "(!) or (float: left)", "(;) or (float: left)", "[float: left]", "{float: left}",
    "--a: x", "(--a: x)", "(--a:)", "--a:", "(--a)", "float: var(--a)", "(float: var(a))", "float: inherit",
    "selector(a)", "selector(a b)", "selector(a, b)", "selector(a > b)", "selector(> a)", "selector(a >)",
    "selector()", "selector( a )", "SELECTOR(a)", "selector (a)", "not selector(a)", "selector(a) and selector(b)",
    "selector(::before)", "selector(::BEFORE)", "selector(::unknown)", "selector(::-webkit-unknown)",
    "selector(::-webkit-scrollbar)", "selector(::-webkit-slider-thumb)", "selector(:hover)", "selector(:unknown)",
    "selector(:is(a))", "selector(:is(:unknown))", "selector(:is(a, :unknown))", "selector(:where(:unknown))",
    "selector(:not(:unknown))", "selector(:has(a))", "selector(:has(:unknown))", "selector(:has(:has(a)))",
    "selector(:is(::before))", "selector(:nth-child(2n + 1 of a))", "selector(:nth-child(x))", "selector([a=b i])",
    "selector([a=b x])", "selector(x|a)", "selector(*|a)", "selector(|a)", "selector(&)", "selector(:host(a))",
    "selector(::slotted(a))", "selector(::part(a))", "selector(:popover-open)", "selector(:-moz-any(a))",
    "selector(:-webkit-any(a))", "selector(:-webkit-autofill)", "selector(:-internal-autofill-previewed)",
    "selector(::-webkit-asdf)", "selector(:nth-child(1 of ::-webkit-asdf))",
    "selector(::highlight(a))", "selector(::highlight())", "selector(:state(a))", "selector(:--a)", "selector(a||b)",
    "selector(.a#b)", "selector(.1)", "selector(#1)", "selector(a)b",
    "font-format(woff2)", "font-format(WOFF2)", "font-format(woff)", "font-format(opentype)", "font-format(truetype)",
    "font-format(collection)", "font-format(embedded-opentype)", "font-format(svg)", "font-format('woff2')",
    "font-format(unknown)", "font-format(woff2, woff)", "font-format()", "font-format( woff2 )",
    "font-tech(color-COLRv1)", "font-tech(color-COLRv0)", "font-tech(color-svg)", "font-tech(color-sbix)",
    "font-tech(color-CBDT)", "font-tech(variations)", "font-tech(palettes)", "font-tech(incremental)",
    "font-tech(features-opentype)", "font-tech(features-aat)", "font-tech(features-graphite)", "font-tech(unknown)",
    "font-tech(avar2)", "font-tech('variations')",
    "at-rule(@media)", "at-rule(@MEDIA)", "at-rule( @media )", "at-rule(media)", "at-rule(@unknown)",
    "at-rule(@charset)", "not at-rule(@charset)", "not at-rule(@unknown)", "at-rule(@charset)(float: left)",
    "at-rule(@charset) or (float: left)", "at-rule(@import)", "at-rule(@namespace)", "at-rule(@supports)", "at-rule(@layer)",
    "at-rule(@scope)", "at-rule(@container)", "at-rule(@starting-style)", "at-rule(@property)", "at-rule(@page)",
    "at-rule(@font-face)", "at-rule(@font-palette-values)", "at-rule(@font-feature-values)", "at-rule(@keyframes)",
    "at-rule(@-webkit-keyframes)", "at-rule(@counter-style)", "at-rule(@view-transition)", "at-rule(@position-try)",
    "at-rule(@function)", "at-rule(@mixin)", "at-rule(@apply)", "at-rule(@contents)", "at-rule(@result)",
    "at-rule(@annotation)", "at-rule(@swash)", "at-rule(@top-left)", "at-rule(@custom-media)",
    "at-rule(@media; width)", "at-rule()", "at-rule(@media) and (float: left)",
    "(--x: [inherit(--y)])", "(--x: [inherit(--y)]) or (float: left)", "(--x: [var(--y z)]) or (float: left)",
    "named-feature(unknown)", "named-feature(align-content-on-display-block)", "named-feature()",
    "blink-feature(CSSFunctions)",
  ]) {
    condition(text);
  }

  // Going back leaves behind the blocks that nothing had closed, which then pair with an end that closes nothing.
  for (const text of [
    "(--x: {a (inherit(--y))}) or (float: left)", "(float: [inherit(--y)]) or (float: left)",
    "(float: [inherit(--y)()]) or (float: left)",
  ]) {
    condition(text);
  }
  for (const text of [
    "not (},]{[{width < 1px)", "(min-,   }}{{width: 1px)", "not (width} ][< 1{]px)", "(](aspect-ratio: 1 / 2), ][(grid)",
    "(wi}][{dth: 1px", "screen and (](min-width: 1px), pri{[nt",
  ]) {
    run(`matchMedia(${JSON.stringify(text)}).media`, () => matchMedia(text).media);
  }

  // Strings that are no identifier as they are.
  for (const text of [
    "", "a", "abc", "0", "01a", "1", "a1", "-", "--", "-a", "-1", "--1", "-0a", "a-", "\0", "a\0b", "\x01\x02\x1e\x1f",
    "\x7f", "\x80", "\xa0", "\xe9", "\u{1f600}", "\ud83d", "\ude00a", "a b", "a.b", "#a", "a\\b", "a\nb", "a\tb", "\"'",
    "[]{}()", "_a", "日本", "A", "!@$%^&*+=|~`<>?/,;:",
  ]) {
    escape(text);
  }

  const takes = (value) => names.filter((name) => CSS.supports(name, value));
  const values = {};
  for (const property of keywords.properties) {
    values[property] = keywords.values.filter((value) => CSS.supports(property, value));
  }
  return JSON.stringify({ names: takes("inherit"), references: takes("var(--a)"), values, cases });
})();
