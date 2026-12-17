// CSS.supports(), CSS.escape() and some of matchMedia() and of SVG's lengths, which tests/test_page_css.py runs in the Page program and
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

  // Sizes, boxes and colors, and the math functions in them.
  // None has random() in min(), round() or the like, for which Chrome 157 gives
  // no value to record.
  for (const [property, values] of [
    ["width", [
      "1px", "+1.5E1Px", "1", "0", "-1px", "1%", "-0%", "1q", "1deg", "1px 1px", "1px!important", "calc(1px)",
      "calc(-1px)", "calc(1)", "calc(0)", "calc()", "calc(1px", "calc(1px+1px)", "calc(1px + 1px)", "calc(1px +1px)",
      "calc(1px * 2)", "calc(1px * 1px)", "calc(1px / 2)", "calc(1px / 0)", "calc(2 / 1px)", "calc(1px * 1px / 1px)",
      "calc(1px + 1)", "calc(1px + 1%)", "calc(1px + 1deg)", "calc((1px))", "calc([1px])", "calc(1px * e)",
      "calc(1px * infinity)", "calc(NaN * 1px)", "calc(1px * -INFINITY)", "-webkit-calc(1px)", "-moz-calc(1px)",
      "calc (1px)", "min(1px, 2%)", "min()", "max(1px)", "max(1px,)", "clamp(1px, 2px, 3px)", "clamp(none, 2px, none)",
      "clamp(1px, none, 3px)", "clamp(1px, 2px)", "round(1px, 2px)", "round(up, 1px, 2px)", "round(1px)", "round(1)",
      "round(line-width, 1px, 2px)", "mod(5px, 2px)", "rem(5px, 2)", "abs(-1px)", "sign(-1px)",
      "calc(1px * sign(-1px))", "hypot(3px, 4px)", "calc(1px * sin(1))", "calc(1px * sin(1deg))",
      "calc(1px * sin(1px))", "calc(1px * atan2(1, 2))", "calc(1px * pow(2, 3))", "calc(1px * pow(2px, 3))",
      "calc(1px * sqrt(4))", "calc(1px * log(8, 2))", "calc(1px * exp(1))", "progress(1, 2, 3)",
      "calc(1px * progress(1px, 2px, 3px))", "calc(1px * progress(1px, 2px, 3))", "calc(1px * sibling-index())",
      "calc(1px * sibling-count(x))", "random(1px, 2px)", "random(--a, 1px, 2px)", "random(element-shared, 1px, 2px)",
      "random(fixed 0.5, 1px, 2px)", "random(fixed 1, 1px, 2px)", "random(1px, 2)",
      "auto", "none", "stretch", "fit-content", "fit-content(1px)", "min-content", "-webkit-fill-available",
      "intrinsic", "content", "calc-size(auto, size)", "calc-size(auto, size * 2)", "calc-size(auto, size, 3)",
      "calc-size(any, 1px)", "calc-size(any, size)", "calc-size(1px, size + 1%)",
      "calc-size(calc-size(auto, size), size)", "calc-size(auto, 1)", "anchor-size(width)",
      "anchor-size(--a width, 1px)", "anchor-size(--a block)", "anchor(top)", "calc(1px * (1 + 1))",
      "0.00000001", "0.0000001", "0.00000001px",
    ]],
    ["max-width", ["none", "auto", "1px"]],
    ["min-width", ["none", "auto", "-1px"]],
    ["top", [
      "anchor(top)", "anchor(--a bottom, 1px)", "anchor(50%)", "anchor(left)", "anchor-size(width)", "-1px", "auto",
    ]],
    ["margin", ["1px 2px 3px 4px", "1px 2px 3px 4px 5px", "auto -1px", "1px, 2px", "inherit 1px", "1px !important"]],
    ["margin-trim", [
      "none", "block", "block inline", "block-start inline-end", "block !important", "block block", "auto",
    ]],
    ["padding", ["1px 2%", "-1px", "auto", "calc(-1px)"]],
    ["inset", ["1px", "1px auto 2%", "anchor(top)"]],
    ["border", [
      "1px solid red", "red 1px solid", "solid", "thin", "1px 1px", "solid, red", "1px solid red !important",
      "1px/solid", "none", "1px solid red x", "calc(1px) solid", "1% solid", "initial solid", "currentcolor",
    ]],
    ["border-radius", [
      "1px", "1px 2px / 3px", "1px / ", "1px 2px 3px 4px / 1% 2% 3% 4%", "1px 2px 3px 4px 5px", "-1px",
    ]],
    ["border-top-left-radius", ["1px 2px", "1px / 2px", "1px 2px 3px"]],
    ["-webkit-border-radius", ["1px 2px", "1px / 2px"]],
    ["border-spacing", ["1px 2px", "1%", "1px 2px 3px"]],
    ["corner-shape", [
      "round", "superellipse(2)", "superellipse(infinity)", "superellipse(-infinity)", "superellipse()",
      "round bevel notch scoop",
    ]],
    ["overflow", ["hidden", "hidden scroll", "hidden scroll auto", "overlay", "clip visible"]],
    ["overflow-clip-margin", [
      "1px", "0", "calc(1px)", "-1px", "content-box", "content-box 1px", "1px border-box", "1px 1px",
    ]],
    ["display", [
      "block flow", "flow block", "inline flow-root", "list-item block", "flow list-item block", "ruby inline",
      "run-in", "math", "block math", "block block", "table-cell flow", "-webkit-box", "-ms-flexbox", "grid-lanes",
      "inline flow-root list-item",
    ]],
    ["aspect-ratio", [
      "1", "1 / 2", "1/2 auto", "auto 1/2", "auto", "auto auto", "1 /", "-1", "0/0", "calc(1 + 1) / 2",
    ]],
    ["opacity", [
      "1", "50%", "-1", "calc(1 + 50%)", "calc(50%)", "1px", "sign(1px)", "sign(1 / (2 / 1px))", "sign(1px * 1px / 1px)",
      "sign(1px * 1px)", "abs(1 / (2 / 1px))",
    ]],
    ["color", [
      "red", "RED", "#123", "#1234", "#12345", "#123456", "#12345678", "#ggg", "123", "rgb(1,2,3)", "rgb(1 2 3)",
      "rgb(1, 2 3)", "rgb(1,2,3,.5)", "rgb(1 2 3 / 50%)", "rgb(1 2 3, .5)", "rgb(1%,2%,3%)", "rgb(1%,2,3)",
      "rgb(1% 2 3)", "rgb(none 2 3)", "rgb(none,2,3)", "rgb(1 2)", "rgb(1 2 3 4)", "rgb()", "rgba(1 2 3)",
      "hsl(1 2% 3%)", "hsl(1deg, 2%, 3%)", "hsl(1, 2, 3)", "hsl(1 2 3)", "hsl(1px 2 3)", "hwb(1 2% 3%)",
      "hwb(1, 2%, 3%)", "lab(1 2 3)", "lab(1%, 2, 3)", "lch(1 2 3deg)", "oklab(none none none)", "oklch(1 2 3 / none)",
      "color(srgb 1 1 1)", "color(srgb 1 1)", "color(srgb 1, 1, 1)", "color(SRGB-linear 1 1 1)",
      "color(display-p3 1 1 1 / 1)", "color(rec2100-pq 1 1 1)", "color(xyz 1 1 1)", "color(--a 1 1 1)",
      "color(unknown 1 1 1)", "color(srgb calc(infinity * 1%) 0 0)", "rgb(calc(1 + 1) 2 3)", "rgb(calc(1px) 2 3)",
      "rgb(from red r g b)", "rgb(from red r g b / alpha)", "rgb(from red r, g, b)", "rgb(from red h g b)",
      "rgb(from red calc(r + 1) g b)", "rgb(from red calc(r + 1px) g b)", "rgb(from currentcolor r g b)",
      "hsl(from red h s l)", "lch(from red l c h)", "color(from red srgb r g b)", "color(from red xyz x y z)",
      "color(from red xyz r g b)", "color-mix(in srgb, red, blue)", "color-mix(in srgb, red 10%, blue)",
      "color-mix(in srgb, 10% red, blue 20%)", "color-mix(in srgb, red 0%, blue 0%)",
      "color-mix(in srgb, red 101%, blue)", "color-mix(in srgb, red -1%, blue)", "color-mix(red, blue)",
      "color-mix(in hsl shorter hue, red, blue)", "color-mix(in hsl unknown hue, red, blue)",
      "color-mix(in srgb shorter hue, red, blue)", "color-mix(in srgb, red)", "color-mix(in srgb, red, blue, green)",
      "color-mix(in srgb, red calc(10%), blue)", "color-mix(in srgb, color-mix(in srgb, red, blue), red)",
      "contrast-color(red)", "light-dark(red, blue)", "light-dark(red)", "light-dark(red, url(a))",
      "alpha(from red / 0.5)", "alpha(from red)", "alpha(red / 1)", "currentColor", "transparent", "Canvas",
      "ActiveText", "-webkit-link", "-webkit-text", "-internal-light-dark(red, blue)", "auto", "invert",
      "device-cmyk(1 1 1 1)", "attr(a type(<color>))",
    ]],
    ["accent-color", ["auto", "red"]],
    ["caret-color", ["auto", "red"]],
    ["outline-color", ["auto", "invert", "red"]],
    ["background-color", ["red", "auto", "#12"]],
    ["z-index", ["1", "1.5", "auto", "calc(1.5)", "calc(1px)", "-1", "1e3", "sibling-index()"]],
  ]) {
    for (const value of values) {
      declaration(property, value);
    }
  }

  // Fonts, text, lists and color schemes.
  for (const [property, values] of [
    ["font", [
      "12px serif", "italic small-caps bold condensed 12px/30px Georgia, serif", "12px/1.5 'Fira Sans', sans-serif",
      "caption", "menu", "status-bar", "oblique 10deg 12px a", "normal normal normal normal 12px a", "12px", "serif",
      "12px/ serif", "bold bold 12px a", "all-small-caps 12px a", "50% 12px a", "12px a, inherit", "caption 12px",
      "inherit", "12px a !important",
    ]],
    ["font-family", [
      "serif", "a b", "'a b'", "'a', \"b c\", system-ui", "-webkit-body", "-webkit-standard", "BlinkMacSystemFont",
      "inherit a", "a inherit", "default", "a,", "1a", "a, initial", "'serif'", "math", "ui-serif", "serif a",
    ]],
    ["font-size", [
      "12px", "0", "medium", "larger", "math", "-webkit-xxx-large", "calc(1em + 10%)", "-1px", "12", "auto",
    ]],
    ["font-size-adjust", ["none", "0.5", "from-font", "ex-height 0.5", "cap-height from-font", "-1", "ex-height"]],
    ["font-weight", ["400", "1", "1000", "bold", "lighter", "calc(100 * 4)", "0", "1001", "400 700", "var(--a)"]],
    ["line-height", ["normal", "1.5", "150%", "0", "-1", "auto"]],
    ["font-style", [
      "normal", "italic", "oblique", "oblique 14deg", "oblique 10deg", "oblique 0deg", "oblique calc(10deg + 4deg)",
      "oblique -90deg", "oblique 91deg", "italic 10deg", "oblique 10deg 20deg",
    ]],
    ["font-stretch", ["50%", "condensed", "ultra-expanded", "-1%", "50% 100%", "1"]],
    ["font-feature-settings", [
      "normal", "'liga'", "'liga' 1", "'liga' off, 'dlig' 2", "'lig'", "liga", "'liga' -1", "'liga' 1.5", "'lig\\e9 '",
      "'liga' calc(1 + 1)",
    ]],
    ["font-variation-settings", ["normal", "'wght' 400", "'wght' 400.5, 'wdth' -1", "'wght'", "'wgh' 1", "'wght' on"]],
    ["font-language-override", ["normal", "'TRK'", "TRK", "'ENGLISH'", "'TR\\a '", "'TR\\c '", "'\\d '", "' '"]],
    ["font-palette", [
      "normal", "light", "--a", "palette-mix(in lch, normal, dark)", "palette-mix(in lch shorter hue, --a 30%, --b)",
      "palette-mix(in srgb, --a 0%, --b 0%)", "a", "palette-mix(normal, dark)",
    ]],
    ["font-variant", [
      "normal", "none", "small-caps", "common-ligatures small-caps oldstyle-nums jis78 sub",
      "small-caps all-small-caps", "normal small-caps", "none small-caps", "emoji", "historical-forms text",
    ]],
    ["font-variant-ligatures", [
      "normal", "none", "no-contextual common-ligatures", "common-ligatures no-common-ligatures", "none contextual",
    ]],
    ["font-variant-numeric", [
      "ordinal slashed-zero lining-nums", "tabular-nums diagonal-fractions", "lining-nums oldstyle-nums",
    ]],
    ["font-variant-east-asian", ["ruby jis04 full-width", "jis78 jis83"]],
    ["font-variant-caps", ["titling-caps", "small"]],
    ["font-variant-alternates", [
      "normal", "historical-forms", "swash(a) historical-forms stylistic(b)", "styleset(a, b) annotation(c)",
      "swash(a, b)", "styleset(a) styleset(b)", "swash(inherit)",
    ]],
    ["font-synthesis", ["none", "weight", "small-caps style weight", "weight weight", "none weight"]],
    ["text-decoration", [
      "underline", "underline overline wavy red 2px", "none", "red", "blink dotted", "spelling-error",
      "underline underline", "underline none", "underline solid wavy", "2px 3px", "underline !important",
    ]],
    ["text-decoration-line", ["line-through underline", "grammar-error", "grammar-error underline"]],
    ["text-decoration-thickness", ["from-font", "10%", "-1px", "thin"]],
    ["text-decoration-inset", ["auto", "1px", "1px -2px", "10%", "1px 1px"]],
    ["text-underline-offset", ["auto", "-1px", "10%"]],
    ["text-underline-position", ["auto", "under left", "right from-font", "left right", "auto under"]],
    ["text-emphasis", ["none", "filled", "open dot red", "blue 'x'", "dot sesame"]],
    ["text-emphasis-style", ["filled circle", "triangle open", "'ab'", "none open"]],
    ["text-emphasis-position", ["over", "under left", "right over", "left", "auto", "over under"]],
    ["text-shadow", [
      "none", "1px 2px", "red 1px 2px 3px", "1px 2px 3px red, 4px 5px", "1px 2px 3px 4px", "1px 2px -3px",
      "inset 1px 2px", "1px", "none, 1px 2px",
    ]],
    ["box-shadow", [
      "none", "1px 2px 3px 4px red inset", "inset 1px 2px", "red 1px 2px, inset 1px 2px 3px -4px", "1px 2px -3px",
      "inset 1px 2px inset", "1px 2px red 3px",
    ]],
    ["letter-spacing", ["normal", "-1px", "10%", "1"]],
    ["word-spacing", ["0", "10%", "auto"]],
    ["text-indent", ["1em", "10% hanging each-line", "each-line", "hanging 1px", "1px hanging hanging"]],
    ["initial-letter", ["normal", "2", "2 1", "2.5 drop", "0.5", "raise", "2 0"]],
    ["hyphenate-limit-chars", ["auto", "5", "10 auto 4", "0", "1 2 3 4"]],
    ["hyphenate-character", ["auto", "'-'", "-"]],
    ["text-size-adjust", ["auto", "50%", "none", "-1%", "1px"]],
    ["white-space", [
      "normal", "pre", "pre-wrap", "break-spaces", "-webkit-nowrap", "preserve nowrap", "collapse", "nowrap collapse",
      "wrap wrap", "pre nowrap",
    ]],
    ["text-wrap", ["wrap", "balance", "nowrap pretty", "stable", "wrap nowrap", "wrap balance"]],
    ["vertical-align", ["baseline", "top", "10%", "-1px", "top 1px", "middle", "super"]],
    ["text-overflow", ["clip", "ellipsis", "clip ellipsis", "'x'"]],
    ["text-transform", [
      "none", "uppercase", "full-width capitalize", "uppercase lowercase", "math-auto",
      "full-size-kana full-width uppercase",
    ]],
    ["text-box", ["normal", "trim-both cap alphabetic", "trim-start", "cap alphabetic", "trim-both trim-start"]],
    ["text-box-edge", ["auto", "text", "cap", "ex text", "alphabetic"]],
    ["ruby-position", ["over", "under", "inter-character", "alternate", "alternate over"]],
    ["baseline-shift", ["sub", "10%", "1px"]],
    ["list-style-type", [
      "disc", "none", "'x'", "lower-roman", "a", "--a", "symbols(cyclic 'a' 'b')", "symbols('a')",
      "symbols(alphabetic 'a')", "symbols(cyclic)", "inherit a",
    ]],
    ["counter-reset", ["none", "a", "a 1 b -2", "reversed(a)", "reversed(a) 3", "a 1.5", "none a", "a calc(1 + 1)"]],
    ["counter-increment", ["a", "a 2 b", "reversed(a)"]],
    ["counter-set", ["a 3", "3"]],
    ["quotes", ["auto", "none", "'a' 'b'", "'a' 'b' 'c' 'd'", "'a'", "'a' 'b' 'c'", "match-parent"]],
    ["color-scheme", [
      "normal", "light", "dark light", "only light", "light only", "only", "a", "normal light", "light a dark",
      "dark dark", "none", "default",
    ]],
    ["dynamic-range-limit", [
      "standard", "no-limit", "high", "dynamic-range-limit-mix(standard 10%, no-limit 80%)",
      "dynamic-range-limit-mix(standard, no-limit 80%)", "dynamic-range-limit-mix(standard 10%)",
      "dynamic-range-limit-mix(standard 0%, no-limit 0%)", "dynamic-range-limit-mix(standard 100.000001%)",
      "dynamic-range-limit-mix(standard 100.1%)", "dynamic-range-limit-mix(standard 1e-46%)",
      "dynamic-range-limit-mix(dynamic-range-limit-mix(standard 10%, constrained 20%) 30%, no-limit 80%)",
    ]],
    ["math-depth", ["auto-add", "add(1)", "-1", "add(1.5)", "1.5"]],
    ["-webkit-line-clamp", ["none", "2", "0"]],
    ["-webkit-text-stroke", ["1px red", "thin", "-1px"]],
    ["-internal-font-size-delta", ["1px"]],
    ["-webkit-locale", ["auto"]],
    ["-internal-empty-line-height", ["fabricated"]],
  ]) {
    for (const value of values) {
      declaration(property, value);
    }
  }

  // if(), which any property takes while its conditions parse.
  for (const value of [
    "if(style(--a): 1px; else: 2px)", "if(else: 1px)", "if()", "if(style(--a))", "if(style(--a) 1px)", "if(a: 1px)",
    "if(style(--a: b): 1px)", "if(style(color: red): 1px)", "if(style(--a > 1px): 1px)", "if(style(1px < --a <= 2px): 1px)",
    "if(style((--a) and (not (--b))): 1px)", "if(style((--a) or (--b) and (--c)): 1px)", "if(not style(--a): 1px)",
    "if(media(print): 1px)", "if(media(width > 1px): 1px)", "if(media(nope: 1): 1px)", "if(supports(float: left): 1px)",
    "if(supports(nope: 1): 1px)", "if(supports(selector(a)): 1px)", "if(nope(a): 1px)", "if((style(--a)): 1px)",
    "if(style(--a) and media(print): 1px)", "if(style(--a) and media(print) or style(--b): 1px)",
    "if(style(--a): if(media(print): 1px); else: if(style(--b): 2px))", "if(style(--a): 1px;;)", "if(style(--a): 1px; else)",
    "if(style(--a):)", "if(style(--a): !important)", "calc(1px + if(style(--a): 1px))", "if(style(--a b): 1px)",
    "if (style(--a): 1px)", "1px if(style(--a): 1px)",
  ]) {
    declaration("width", value);
    declaration("--x", value);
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
    "(width: 0.00000001)", "(width: 0.00000001px)",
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
    // A math function in a feature's value.
    "(min-width: calc(1px + 1em))", "(min-width: calc(1px * 2))", "(min-width: round(up, 1px, 2px))",
    "(min-width: calc(1%))", "(min-width: calc(1px + 1%))", "(min-width: hypot(3px, 4px))",
    "(aspect-ratio: calc(1 + 1) / 2)", "(min-resolution: calc(1dppx * 2))", "(min-width: calc(1px * sign(1em)))",
    "(min-width: calc(1px * sibling-index()))", "(min-width: random(1px, 2px))",
  ]) {
    run(`matchMedia(${JSON.stringify(text)}).media`, () => matchMedia(text).media);
  }

  // A math function as the length of an SVG element, the second of three.
  // None has a random() that is not fixed but for its text, as Chrome takes a
  // new value for each document.
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  const [, rect] = [0, 1, 2].map(() =>
    svg.appendChild(document.createElementNS("http://www.w3.org/2000/svg", "rect")));
  for (const text of [
    "calc(1px + 2)", "calc(1px * 2)", "calc(10px * sibling-index())", "calc(10px * sibling-count())",
    "calc(1px * sign(1 / (2 / 1px)))", "random(fixed 0.5, 1px, 2px)", "calc(1px * progress(1, 0, 2))",
    "random(fixed calc(sibling-index() / 4), 0px, 100px)", "random(fixed 0.5, 1px * sibling-index(), 5px)",
    "calc(1px + random(fixed calc(sibling-count() / 4), 0px, 100px))",
  ]) {
    run(`rect.width of ${JSON.stringify(text)}`, () => {
      rect.setAttribute("width", text);
      return `${rect.width.baseVal.valueAsString}, ${rect.width.baseVal.value}`;
    });
  }
  for (const text of ["random(1px, 2px)", "random(property-scoped, 1px, 2px)", "random(--a, 1px, 2px)"]) {
    run(`rect.width of ${JSON.stringify(text)}`, () => {
      rect.setAttribute("width", text);
      return rect.width.baseVal.valueAsString;
    });
  }
  run("an SVGLength of sibling-index()", () => {
    const length = svg.createSVGLength();
    length.valueAsString = "calc(10px * sibling-index())";
    return `${length.valueAsString}, ${length.value}`;
  });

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
