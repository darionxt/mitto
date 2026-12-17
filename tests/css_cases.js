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

  // Backgrounds, masks, shapes, images, transforms, filters, generated content and SVG.
  for (const [property, values] of [
    ["background-image", [
      "linear-gradient(red, blue)", "linear-gradient(to bottom, red, blue)", "linear-gradient(red)",
      "linear-gradient(in oklab, red, blue)", "linear-gradient(in lab 90deg, red, blue)",
      "radial-gradient(circle, red, blue)", "radial-gradient(10px 20%, red, blue)", "radial-gradient(0px, red, blue)",
      "conic-gradient(from 45deg at 10% top, red 10deg 20deg, 30%, blue)", "linear-gradient()",
      "linear-gradient(to left left, red, blue)", "linear-gradient(red, 10%)",
      "linear-gradient(in srgb longer hue, red, blue)", "radial-gradient(circle 10px 20px, red, blue)",
      "radial-gradient(at, red, blue)", "conic-gradient(red 10px, blue)", "-webkit-linear-gradient(red, blue)",
      "-webkit-linear-gradient(top, red, blue)", "-webkit-linear-gradient(45deg, red 10%, blue)",
      "-webkit-repeating-linear-gradient(left, red, blue 10px)", "-webkit-radial-gradient(center, red, blue)",
      "-webkit-radial-gradient(10px 20px, circle cover, red, blue)",
      "-webkit-radial-gradient(center, 10px 20%, red, blue)",
      "-webkit-gradient(linear, left top, right bottom, from(red), to(blue))",
      "-webkit-gradient(linear, center center, 0 10)", "-webkit-linear-gradient(to top, red, blue)",
      "-webkit-linear-gradient(red 10%, 20%, blue)", "-webkit-linear-gradient(left left, red, blue)",
      "-webkit-radial-gradient(center, 10px, red, blue)", "-webkit-gradient(linear, 0 0, from(red))",
      "-webkit-gradient(conic, 0 0, 1 1)", "-webkit-conic-gradient(red, blue)", "url(a.png)", "url( 'a b.png' ), none",
      "url('a.png' referrer-policy(no-referrer) integrity('x'))", "image(rgb(0 0 0 / 50%))",
      "-webkit-cross-fade(url(a.png), url(b.png), 2)", "-webkit-cross-fade(url(a.png), linear-gradient(red, blue), -1)",
      "image-set('a.png' type('image/png') 2x, url(b.png))", "-webkit-image-set(url(a.png) 1x, 'b.png' 1.5dppx)",
      "light-dark(linear-gradient(red, blue), image-set('a.png' 1x))", "src('a.png')", "image('a.png')",
      "cross-fade(url(a.png), url(b.png), 50%)", "-webkit-cross-fade(url(a.png), url(b.png), 10px)",
      "image-set('a.png' 1x 2x)", "image-set('a.png' 1x,)", "element(#a)", "paint(a)", "paint(a, b)",
    ]],
    ["background-attachment", ["fixed, local , scroll", "fixed local"]],
    ["background-blend-mode", ["multiply, luminosity", "plus-lighter"]],
    ["background-clip", [
      "text", "border-area", "border-area text", "text border-area, padding-box", "text padding-box", "content",
      "text text",
    ]],
    ["-webkit-background-clip", ["text", "content", "border"]],
    ["-webkit-background-origin", ["padding"]],
    ["background-origin", ["content-box, border-box", "text", "border"]],
    ["background-position", [
      "left", "top", "10px", "bottom 10px right 20%, 1px 2px", "top center", "right 10px center", "left 10px top",
      "left right", "10px left", "left 10px 20px",
    ]],
    ["background-position-x", ["right 10px, center, 5%", "top", "x-start", "10px left"]],
    ["background-position-y", ["bottom calc(1px + 2px)"]],
    ["background-repeat", [
      "repeat no-repeat, no-repeat repeat, round space, space space", "repeat-x repeat", "round, ",
    ]],
    ["background-size", [
      "cover, contain, auto", "auto auto", "10px", "10px auto", "auto 10px, 10% 20%", "-1px", "1px 2px 3px",
      "cover auto",
    ]],
    ["-webkit-background-size", ["10px", "10px auto, auto"]],
    ["background", [
      "none", "red", "url(a.png) 10px 20px / cover repeat-x fixed padding-box content-box, red", "red, blue",
      "url(a.png) url(b.png)", "/ cover", "red blue", "fixed scroll", "none, red", "url(a.png) !important", "var(--a)",
    ]],
    ["mask-image", ["url(#a), none"]],
    ["-webkit-mask-image", ["linear-gradient(red, blue)"]],
    ["mask-clip", ["no-clip, fill-box", "stroke-box, view-box, content-box", "text", "border", "none"]],
    ["-webkit-mask-clip", ["padding", "text"]],
    ["-webkit-mask-origin", ["content, border-box"]],
    ["mask-origin", ["fill-box", "no-clip", "content"]],
    ["mask-composite", ["subtract, intersect, exclude, add", "source-over"]],
    ["-webkit-mask-composite", [
      "source-over", "xor, source-in, source-out", "copy, plus-lighter, destination-atop", "subtract",
    ]],
    ["mask-mode", ["alpha, luminance, match-source", "auto", "alpha luminance"]],
    ["mask-position", ["left 10px bottom 20px, center"]],
    ["-webkit-mask-position-x", ["10px, right"]],
    ["-webkit-mask-position-y", ["center"]],
    ["mask-repeat", ["space, repeat-y"]],
    ["-webkit-mask-repeat", ["no-repeat"]],
    ["mask-size", ["contain, 10px"]],
    ["mask-type", ["alpha"]],
    ["mask", [
      "url(a.png) center / cover no-repeat view-box no-clip exclude luminance", "red", "add subtract",
      "url(a.png) url(b.png)", "text", "none, none",
    ]],
    ["-webkit-mask", ["text url(a.png)"]],
    ["border-image-source", ["none", "linear-gradient(red, blue)"]],
    ["border-image-slice", [
      "1", "fill 10% 2", "1 2 1 2", "1 2 3 2 fill", "10px", "-1", "fill", "fill 1 fill", "1 2 3 4 5",
    ]],
    ["border-image-width", ["auto 1px 2 10%", "1 1 1 1", "-1px"]],
    ["border-image-outset", ["1px 2", "10%", "auto"]],
    ["border-image-repeat", ["stretch stretch", "round space", "repeat-x", "round round round"]],
    ["border-image", [
      "none", "url(a.png) 10 fill / 1px / 2 round", "round 10 / / 2 url(a.png)", "10 / url(a.png)", "/ 1px",
      "url(a.png) 10 / / ", "url(a.png) url(b.png)",
    ]],
    ["-webkit-border-image", ["url(a.png) 10 / 5px stretch", "url(a.png) 10 fill"]],
    ["-webkit-mask-box-image", ["url(a.png) 10 / 5px / 1px round"]],
    ["-webkit-mask-box-image-slice", ["10", "10 fill"]],
    ["-webkit-mask-box-image-width", ["auto"]],
    ["-webkit-mask-box-image-outset", ["1px"]],
    ["-webkit-mask-box-image-repeat", ["space repeat"]],
    ["-webkit-mask-box-image-source", ["url(a.png)"]],
    ["-webkit-box-reflect", [
      "below", "left 10px", "above 10% linear-gradient(red, blue)", "right 0 url(a.png) 10 fill / 5px / 1px round",
      "none", "middle", "10px below", "below none 10",
    ]],
    ["clip-path", [
      "none", "margin-box", "circle() view-box", "inset(1px round 1px 2px / 3px)", "circle(closest-side)", "ellipse()",
      "polygon(1px 2px, 3% 4%)", "polygon(evenodd round 5px, 1px 2px)", "rect(1px 2px auto auto)", "none border-box",
      "circle(10px, 20px)", "polygon()", "polygon(1px 2px 3px 4px)", "path()", "path(M0 0)", "xywh(auto 2px 3px 4px)",
      "shape(from 1px 2px, line to 3px 4px, close)", "shape(evenodd from center, move by 1px 2px)",
      "shape(from 0 0, hline to right, vline to center)", "shape(from 0 0, hline to x-end, vline to y-start)",
      "shape(from 0 0, curve to 1px 2px with 3px 4px)",
      "shape(from 0 0, curve by 1px 2px with 3px 4px / 5px 6px from end)", "shape(from 0 0, smooth to 1px 2px)",
      "shape(from 0 0, smooth by 1px 2px with 3px 4px from origin)",
      "shape(from 0 0, arc by 1px 2px of 3px 4% large rotate 45deg cw)", "shape()", "shape(from 0 0,)",
      "shape(from 0 0, close close)", "shape(from 0 0, line by left top)", "shape(from 0 0, vline to left)",
      "shape(from 0 0, smooth to 1px 2px with 1px 2px / 3px 4px)", "shape(from 0 0, arc to 1px 2px of 3px cw ccw)",
      "shape(from 0 0, line)", "shape(from 0 0, [a])", "shape(from 0 0, arc to 1px 2px of 3px (a))",
      "shape(from 0 0, curve to 1px 2px with 3px 4px from)",
    ]],
    ["shape-outside", [
      "none", "url(a.png)", "margin-box", "circle() margin-box", "content-box inset(1px)", "path(\"M0 0L1 1\")",
      "shape(from 0 0, close)", "rect(1px 2px 3px 4px)", "linear-gradient(red, blue)", "fill-box", "circle() view-box",
      "none margin-box",
    ]],
    ["shape-margin", ["10%", "-1px", "auto"]],
    ["shape-image-threshold", ["0.5", "50%", "2", "red"]],
    ["border-shape", [
      "none", "circle()", "circle() padding-box", "inset(1px) border-box circle(1px) half-border-box", "border-box",
      "circle() circle() circle()", "none circle()",
    ]],
    ["object-view-box", [
      "none", "inset(10px)", "rect(1px 2px 3px 4px)", "xywh(1px 2px 3px 4px)", "circle()", "inset(10px) border-box",
    ]],
    ["object-position", ["left 10px bottom 20%", "10px", "left 10px top"]],
    ["offset-path", [
      "none", "url(#a)", "url(#a) border-box", "path(\"M0 0 H 1\")", "circle(10px) padding-box", "border-box circle()",
      "ray(45deg)", "ray(closest-side 45deg)", "ray(45deg sides contain at left top)", "ray()", "ray(0)",
      "ray(45deg 45deg)", "ray(45deg at)", "ray(45deg cover)", "none border-box", "margin-box",
    ]],
    ["offset-distance", ["10%", "auto"]],
    ["offset-rotate", ["auto", "45deg auto", "reverse 1turn", "90deg", "auto 0deg", "auto auto", "0", "auto reverse"]],
    ["offset-anchor", ["auto", "left 10px top 20px", "none", "normal"]],
    ["offset-position", ["normal", "auto", "bottom", "none"]],
    ["offset", [
      "none", "path(\"M0 0\") 10px auto 45deg", "10px 20px ray(45deg) / center", "10px", "auto",
      "normal url(#a) reverse 50%", "/ center", "none 10px 20px 30px", "path(\"M0 0\") 10px 20px", "inherit none",
    ]],
    ["transform", [
      "none", "translate(10px, 0)", "translateX(1em) translateY(2%) translateZ(3px)",
      "rotate(45deg) rotateX(1turn) rotateY(1rad) rotateZ(100grad)", "scale(2, 3)", "scaleX(2) scaleY(10%) scaleZ(0.5)",
      "skew(10deg)", "matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)", "perspective(none)", "translate()",
      "translate(1px 2px)", "translateZ(10%)", "rotate3d(1, 0, 45deg)", "matrix(1, 2, 3, 4, 5)", "perspective(100)",
      "perspective(10%)", "inherit", "rotate() translateX(1px)", "rotate()", "translateX() rotate(0)", "scale()",
    ]],
    ["-webkit-transform", ["rotate(10deg)"]],
    ["transform-origin", [
      "left", "top", "10px 20%", "bottom right 10px", "10px", "10px 20px 30%", "left 10px top 20px", "left left",
      "top 10px",
    ]],
    ["-webkit-transform-origin-x", ["left"]],
    ["-webkit-transform-origin-y", ["10%"]],
    ["-webkit-transform-origin-z", ["1px"]],
    ["perspective", ["none", "100px", "0", "-1px", "10%", "100"]],
    ["-webkit-perspective", ["100"]],
    ["perspective-origin", ["top left"]],
    ["-webkit-perspective-origin-x", ["right"]],
    ["-webkit-perspective-origin-y", ["center"]],
    ["rotate", [
      "none", "45deg", "z 45deg", "45deg x", "0 1 0 45deg", "1 2 3 45deg", "0 0 1 45deg", "0 0 -1 45deg", "0", "x",
      "1 0 45deg", "x 1 0 0 45deg",
    ]],
    ["scale", ["none", "2", "2 2", "50%", "1 2 1", "1 2 3", "2 2 2", "1 2 3 4", "1px"]],
    ["translate", [
      "none", "10px", "10px 0", "10px 0 0", "10px 0% 0", "10% 20% 30px", "0 0 1px", "10", "1px 2px 10%", "1px, 2px",
    ]],
    ["filter", [
      "none", "blur()", "blur(5px) brightness(2) contrast(50%)", "grayscale(2)",
      "sepia(200%) saturate(200%) invert(-0) opacity(0.5)", "hue-rotate(90deg) hue-rotate()",
      "drop-shadow(red 1px 2px 3px)", "drop-shadow(1px 2px 3px red)", "url(a.svg#b) blur(1px)", "blur(10%)", "blur(5)",
      "brightness(1 2)", "drop-shadow()", "drop-shadow(1px 2px 3px 4px)", "drop-shadow(1px 2px, 3px 4px)",
      "blur(1px), blur(2px)",
    ]],
    ["-webkit-filter", ["opacity()"]],
    ["backdrop-filter", ["blur(2px)", "url(#a)"]],
    ["content", [
      "none", "'a' \"b\"", "url(a.png) / 'alt'", "'a' / 'b' counter(c)", "counter(a, decimal)", "counter(a, none)",
      "counters(a, '.')", "counter(a, symbols(cyclic '*' '-'))", "linear-gradient(red, blue)", "none 'a'", "'a' normal",
      "/ 'a'", "none / 'a'", "counter()", "counter(a decimal)", "counters(a, b)",
    ]],
    ["cursor", [
      "auto", "pointer", "url(a.png), auto", "url(a.png) 1 2, url(b.png), move", "url(a.png) 1.5 -2, grab",
      "-webkit-grab", "-webkit-zoom-in", "image-set('a.png' 1x) 1 1, text", "url(a.png)", "url(a.png) 1, auto",
      "auto, url(a.png)", "linear-gradient(red, blue), auto", "url(a.png) 1px 2px, auto", "none none", "hand",
    ]],
    ["list-style-image", ["url(a.png)", "none", "linear-gradient(red, blue)"]],
    ["list-style", [
      "none", "none none", "inside url(a.png) square", "none square", "inside outside", "none none none",
      "none url(a.png) square none",
    ]],
    ["image-orientation", ["none", "from-image", "90deg", "flip"]],
    ["fill", [
      "none", "red", "url(#a)", "url(#a) none", "url(#a) blue", "context-stroke", "light-dark(red, blue)", "auto",
      "none red", "url(#a) context-fill", "red url(#a)", "url(#a) url(#b)",
    ]],
    ["stroke", ["currentcolor", "url(a.svg#b) rgb(1 2 3)"]],
    ["stroke-width", ["2", "2px", "10%", "-1", "auto"]],
    ["stroke-dashoffset", ["-1", "1em"]],
    ["stroke-dasharray", ["none", "1", "1 2px, 3%", "1,,2", "-1", "none 1"]],
    ["stroke-miterlimit", ["1", "0.5", "-1", "1px"]],
    ["paint-order", [
      "normal", "fill", "stroke", "markers stroke", "fill stroke markers", "stroke markers fill", "fill fill",
      "normal fill", "fill, stroke",
    ]],
    ["marker", ["none", "url(#a)", "url(#a) none"]],
    ["marker-start", ["url(#a)", "linear-gradient(red, blue)"]],
    ["marker-mid", ["none"]],
    ["marker-end", ["url(a.svg#b)"]],
    ["cx", ["1", "auto"]],
    ["cy", ["1px"]],
    ["r", ["10%", "2", "-1"]],
    ["rx", ["auto", "-1px"]],
    ["ry", ["1em"]],
    ["x", ["-1"]],
    ["y", ["calc(1px + 10%)"]],
    ["d", [
      "none", "path(\"M0,0 1,1\")", "path(\"\")", "path(\"m1 2 3 4Z M 5-6\")", "path(evenodd, \"M0 0\")",
      "path(\"M0 0 x\")", "\"M0 0\"", "url(#a)",
    ]],
  ]) {
    for (const value of values) {
      declaration(property, value);
    }
  }

  // Alignment, anchors, animations, timelines, grids, gaps, flexible boxes, containers, scrolling and pages.
  for (const [property, values] of [
    ["align-content", [
      "normal", "center", "safe center", "space-between", "last baseline", "baseline", "unsafe flex-end", "auto",
      "left", "center safe", "safe baseline", "baseline first",
    ]],
    ["justify-content", ["left", "safe right", "stretch", "baseline", "first baseline", "self-start"]],
    ["align-items", [
      "normal", "self-start", "last baseline", "safe self-end", "auto", "left", "legacy", "space-between",
    ]],
    ["align-self", ["auto", "anchor-center", "unsafe anchor-center", "normal auto"]],
    ["justify-self", ["left", "auto", "legacy"]],
    ["justify-items", [
      "legacy", "legacy left", "center legacy", "right", "auto", "legacy safe left", "legacy start", "legacy legacy",
    ]],
    ["place-content", [
      "center", "first baseline", "first baseline left", "start end", "center center center", "start / end",
      "baseline safe", "baseline unsafe", "center safe", "baseline safe left",
    ]],
    ["place-items", ["center", "center legacy", "baseline legacy left", "auto"]],
    ["place-self", ["auto", "auto left"]],
    ["anchor-name", ["none", "--a", "--a, --B", "a", "none, --a", "--a --b"]],
    ["anchor-scope", ["none", "all", "--a, --b", "all, --a", "inherit, --a"]],
    ["position-anchor", ["auto", "--a", "none", "normal", "a", "--a --b"]],
    ["position-area", [
      "none", "top left", "center center", "span-all top", "start end", "self-start span-self-end", "span-left center",
      "top bottom", "left right", "start top", "block-start start", "top left center",
    ]],
    ["position-try-fallbacks", [
      "none", "--a", "flip-block", "flip-block flip-inline --a, top left", "flip-start flip-block flip-inline",
      "--a flip-x", "span-all top, center", "none, --a", "--a --b", "flip-block flip-block", "top --a", "top bottom",
    ]],
    ["position-try-order", ["most-width", "normal"]],
    ["position-try", [
      "none", "most-height none", "normal flip-block", "most-block-size --a, flip-inline", "none most-height",
      "most-height",
    ]],
    ["position-visibility", [
      "always", "anchors-visible", "no-overflow", "anchors-visible no-overflow", "anchors-valid", "always no-overflow",
      "no-overflow no-overflow",
    ]],
    ["animation-timing-function", [
      "ease, linear, ease-in, ease-out, ease-in-out", "cubic-bezier(calc(0.5), 0, 0.5, 1)", "steps(4, jump-end)",
      "steps(1, jump-both)", "linear(0, 1)", "linear(10% 0, 1)", "linear(0)", "cubic-bezier(2, 0, 0, 1)",
      "cubic-bezier(0, 0, 1, 1,)", "steps(-1)", "linear(0,)", "ease ease",
    ]],
    ["animation-name", ["none", "a, 'b c', none", "'none'", "Foo", "1a", "a b", "inherit, a", "default"]],
    ["animation-duration", ["auto", "1s, 0.5s, 200ms", "calc(1s + 100ms)", "0s", "-1s", "0", "1", "1px"]],
    ["animation-delay", ["-1s", "auto"]],
    ["animation-direction", ["reverse, alternate-reverse", "none"]],
    ["animation-fill-mode", ["both, none"]],
    ["animation-iteration-count", ["infinite, 0.5", "calc(1 + 1)", "-1", "auto", "10%"]],
    ["animation-play-state", ["paused, running", "running paused"]],
    ["animation-composition", ["add, accumulate, replace", "none"]],
    ["-webkit-animation-name", ["a"]],
    ["-webkit-animation", ["a 1s"]],
    ["animation-timeline", [
      "auto", "none, --a", "scroll()", "scroll(root x)", "scroll(self inline)", "view(block auto)", "view(1px 1px y)",
      "a", "scroll(a)", "scroll(x y)", "view(1px 2px 3px)", "view(nearest)",
    ]],
    ["animation-range-start", [
      "normal", "cover", "entry 10%, 20px", "cover 0%", "contain 1%", "auto", "10% cover", "cover 1s", "cover cover",
    ]],
    ["animation-range-end", ["cover 100%", "exit 50%", "scroll"]],
    ["animation-range", [
      "normal", "cover", "cover 10%", "cover contain", "10% 90%", "cover 0% cover 100%", "10px", "a", "cover 1% 2% 3%",
    ]],
    ["animation-trigger", [
      "none", "--a play", "--a play pause", "--a play-forwards play-backwards, none", "--a", "play",
      "--a play pause reset", "--a none none none", "--a play --b", "--a play pause --b, none", "--a play --b play",
      "--a play --b --c",
    ]],
    ["timeline-scope", ["none", "--a, --b", "all", "a"]],
    ["animation", [
      "none", "a", "1s 2s a", "2s ease-in 1s infinite alternate both paused a", "ease ease 1s", "none none",
      "1 normal running", "1s 2s 3s", "a b", "a,", "inherit 1s", "1px", "inherit", "var(--a)",
    ]],
    ["transition", [
      "none", "all", "opacity 1s", "1s linear allow-discrete --x", "foo 1s", "1s", "normal", "none, opacity",
      "opacity width", "1s 2s 3s", "inherit 1s", "auto",
    ]],
    ["-webkit-transition", ["grid-gap 1s"]],
    ["transition-property", [
      "none", "opacity, all, foo", "Margin, -webkit-transform, word-wrap", "--X", "none, opacity", "opacity width",
      "default",
    ]],
    ["transition-duration", ["1s, 2ms", "auto", "-1s"]],
    ["transition-delay", ["-1s"]],
    ["transition-behavior", ["normal, allow-discrete", "discrete"]],
    ["transition-timing-function", ["steps(3), ease"]],
    ["scroll-timeline-name", ["none", "--a, none", "a"]],
    ["scroll-timeline-axis", ["block, x", "none"]],
    ["scroll-timeline", ["--a", "none", "--a inline, --b", "none y", "x", "x --a", "--a x y"]],
    ["view-timeline-name", ["--a"]],
    ["view-timeline-axis", ["y"]],
    ["view-timeline-inset", ["auto", "1px", "auto 10%, 1px 1px", "1px 2px 3px", "none"]],
    ["view-timeline", [
      "--a", "--a x 1px", "--a 1px 2px y", "--a auto, none block", "1px --a", "--a 1px x 1px", "--a x y",
    ]],
    ["timeline-trigger-name", ["--a", "none", "a", "none, --a"]],
    ["timeline-trigger-source", ["auto", "--a, scroll(x)"]],
    ["timeline-trigger-activation-range-start", ["cover 10%", "auto"]],
    ["timeline-trigger-activation-range-end", ["normal"]],
    ["timeline-trigger-activation-range", ["entry 10% exit"]],
    ["timeline-trigger-active-range-start", ["auto"]],
    ["timeline-trigger-active-range-end", ["exit 5%"]],
    ["timeline-trigger-active-range", ["auto", "cover auto", "normal", "contain 10%", "none"]],
    ["timeline-trigger", [
      "none", "--a", "--a view()", "--a --b entry 10% / exit",
      "--a scroll() cover, --b view(x) entry exit 50% / normal", "view()", "--a / ", "none, --a", "--a / cover / exit",
    ]],
    ["grid-template-columns", [
      "none", "10% min-content max-content", "fit-content(10px)", "[] 10px",
      "repeat(auto-fit, [a] minmax(10px, 1fr) [b])", "repeat(0, 1fr)", "subgrid [a] repeat(auto-fill, [b])", "[a]",
      "fit-content(1fr)", "[a 10px", "1fr repeat(auto-fill, min-content)", "subgrid repeat(2, 10px)",
    ]],
    ["grid-template-areas", [
      "none", "'a'", "'a b' 'a b'", "'a . b'", "' a   ... b '", "'a a' '. b'", "''", "'a' 'a b'", "'a b a'", "'a!'",
      "a",
    ]],
    ["grid-auto-flow", ["row", "column", "dense", "row dense", "dense column", "row column", "dense dense", "auto"]],
    ["grid-auto-rows", ["auto", "1fr 10px", "none", "[a] 1px", "repeat(2, 1px)"]],
    ["grid-auto-columns", ["minmax(1px, 2fr) fit-content(1px)"]],
    ["grid-row-start", [
      "auto", "2", "a", "a 2", "span a", "span a 2", "calc(1 + 1)", "0", "span", "span -1", "1 2", "auto 1",
    ]],
    ["grid-row", ["1", "a", "a / a", "1 / auto", "a / b", "span 2 / 3", "1 2", "1 / 2 / 3", "/ 1"]],
    ["grid-column", ["auto / 2", "1 / 1"]],
    ["grid-area", [
      "a", "1", "1 / 2", "a / b", "a / b / a / b", "1 / 2 / auto / auto", "auto / auto / 1", "1 / 2 / 3 / 4 / 5", "a /",
      "inherit / 1",
    ]],
    ["grid-template", [
      "none", "none / none", "none / 1fr", "repeat(2, 1fr) / auto", "subgrid / subgrid [a]", "'a b' 10px 'c d'",
      "[x] 'a' [y] [z] 'b' / 1fr 2fr", "10px", "'a' / repeat(2, 1fr)", "'a' 'a b'", "10px 'a'", "10px / 1fr / 1fr",
    ]],
    ["grid", [
      "none", "'a' 10px / 1fr", "auto-flow / 10px", "auto-flow dense / 10px", "10px / auto-flow",
      "10px / auto-flow dense 1fr 2fr", "auto-flow / none", "auto-flow", "auto-flow / auto-flow",
      "10px auto-flow / 10px", "auto-flow row / 10px", "'a' / auto-flow",
    ]],
    ["gap", [
      "normal", "10px", "10px 10%", "1px 1px", "normal 1em", "-1px", "auto", "1px 2px 3px", "1px / 2px", "inherit",
      "1px !important", "var(--a)",
    ]],
    ["row-gap", ["10%", "none"]],
    ["column-gap", ["normal", "0"]],
    ["grid-gap", ["1px 2px"]],
    ["grid-row-gap", ["5px"]],
    ["columns", [
      "auto", "2", "10em", "2 10em", "auto 3", "auto auto", "10em / 5em", "0", "2 3", "1em 2em", "auto auto auto",
      "2 / ",
    ]],
    ["column-count", ["auto", "3", "calc(1 + 1)", "0", "-1", "1.5"]],
    ["column-width", ["10px", "0", "-1px", "10%"]],
    ["column-height", ["10px", "auto", "10%"]],
    ["column-rule", [
      "1px solid red", "solid", "red", "medium none currentcolor", "repeat(2, 1px solid red)",
      "repeat(auto, 1px solid red, blue), thick", "1px, repeat(auto, red), 2px", "1px 2px", "solid solid",
      "repeat(0, red)", "repeat(2, repeat(2, red))", "repeat(auto)",
    ]],
    ["-webkit-column-rule", ["1px solid"]],
    ["row-rule", ["1px dotted", "repeat(calc(1 + 1), red)"]],
    ["rule", ["1px solid red", "repeat(auto, 1px), 2px"]],
    ["column-rule-width", [
      "thin", "1px, 2px", "repeat(2, 1px, thick), 3px", "repeat(auto, 1px)", "-1px", "10%", "auto",
      "repeat(auto, 1px), repeat(auto, 2px)", "repeat(-1, 1px)",
    ]],
    ["row-rule-width", ["medium"]],
    ["rule-width", ["1px, thin"]],
    ["column-rule-style", ["solid, dashed", "repeat(3, solid)", "auto"]],
    ["row-rule-style", ["none"]],
    ["rule-style", ["ridge"]],
    ["column-rule-color", ["red, blue", "repeat(auto, red, blue)", "red,", "red blue", "repeat(auto, red,)"]],
    ["-webkit-column-rule-color", ["red"]],
    ["row-rule-color", ["currentcolor"]],
    ["rule-color", ["light-dark(red, blue)"]],
    ["column-rule-inset-cap-start", ["1px", "auto"]],
    ["column-rule-inset-cap-end", ["10%"]],
    ["column-rule-inset-junction-start", ["overlap-join"]],
    ["row-rule-inset-junction-end", ["-1px"]],
    ["column-rule-inset-cap", ["1px", "1px 1px", "1em 1em", "1px overlap-join", "1px 2px 3px"]],
    ["row-rule-inset-junction", ["overlap-join"]],
    ["column-rule-inset-start", ["1px", "1px 2px"]],
    ["row-rule-inset-end", ["1em"]],
    ["column-rule-inset", ["1px", "1px 2px / 3px 4px", "1px / 2px", "1px 2px 3px", "1px / "]],
    ["row-rule-inset", ["1px 2px"]],
    ["rule-inset", ["1px", "1px / 2px 3px", "/ 1px"]],
    ["rule-inset-cap", ["1px 2px"]],
    ["rule-inset-junction", ["0"]],
    ["rule-inset-start", ["overlap-join"]],
    ["rule-inset-end", ["5%"]],
    ["rule-break", ["none", "intersection", "auto"]],
    ["rule-visibility-items", ["around", "none"]],
    ["column-rule-visibility-items", ["between"]],
    ["flex", [
      "none", "initial", "0", "1 2 3px", "1px", "auto 1", "1 min-content", "-1", "1 2 3", "1px 2px", "1 1px 2",
      "1 2 3px 4",
    ]],
    ["flex-basis", ["content", "auto", "10%", "fit-content", "none", "-1px"]],
    ["flex-grow", ["1.5", "-1", "auto", "1px"]],
    ["flex-shrink", ["0", "calc(1 + 1)"]],
    ["flex-flow", ["row", "wrap", "column wrap-reverse", "nowrap row", "nowrap", "row column", "none", "wrap wrap"]],
    ["flex-wrap", ["wrap", "nowrap", "none"]],
    ["-webkit-flex", ["1 2"]],
    ["-webkit-box-flex", ["2"]],
    ["container", [
      "none", "a", "a / size", "a b / inline-size", "a / normal", "none / size", "a / inline-size scroll-state",
      "/ size", "a / ", "a / size inline-size", "size / a / b", "none a",
    ]],
    ["container-name", ["none", "a B", "none a", "and", "a, b", "not"]],
    ["container-type", [
      "normal", "size", "scroll-state", "scroll-state inline-size", "anchored", "none", "size inline-size", "size size",
      "normal scroll-state",
    ]],
    ["contain", [
      "none", "strict", "content", "size layout", "paint style layout size", "inline-size", "none size", "size size",
      "strict layout", "size inline-size", "all",
    ]],
    ["scroll-snap-align", ["none", "start", "start end", "center center", "auto", "start end center", "none,none"]],
    ["scroll-snap-type", [
      "none", "x", "y proximity", "both mandatory", "inline", "mandatory", "none mandatory", "x y",
    ]],
    ["scrollbar-gutter", [
      "auto", "stable", "stable both-edges", "both-edges stable", "both-edges", "auto both-edges", "stable stable",
    ]],
    ["scroll-marker-group", ["none", "before", "after tabs", "links before", "links", "none tabs", "before after"]],
    ["touch-action", [
      "auto", "none", "manipulation", "pan-x pan-y", "pan-y pan-x pinch-zoom", "pinch-zoom pan-left", "pan-up",
      "pan-x pan-x", "pan-x pan-left", "none pan-x", "auto none", "pan-x,pan-y",
    ]],
    ["will-change", [
      "auto", "transform, opacity", "scroll-position, contents", "foo, --x", "Transform", "-webkit-transform",
      "auto, transform", "none", "all", "default", "transform opacity",
    ]],
    ["page-break-after", ["always", "left", "page", "avoid left"]],
    ["page-break-before", ["avoid"]],
    ["page-break-inside", ["avoid", "auto", "always"]],
    ["-webkit-column-break-after", ["always", "left"]],
    ["-webkit-column-break-before", ["avoid"]],
    ["-webkit-column-break-inside", ["avoid", "always"]],
    ["page", ["auto", "a", "Foo", "a b", "'a'", "default"]],
    ["size", [
      "auto", "a4", "A5 landscape", "portrait", "landscape letter", "10px", "10px 10px", "-1px", "10%", "a4 a5",
      "portrait landscape", "1px 2px 3px",
    ]],
    ["interest-delay", ["normal", "1s", "1s 2s", "1s normal", "-1s", "1", "1s 2s 3s"]],
    ["interest-delay-start", ["0s", "auto"]],
    ["interest-delay-end", ["calc(1s + 1ms)"]],
    ["view-transition-name", ["none", "a", "match-element", "auto", "a b", "default"]],
    ["view-transition-class", ["none", "a b", "none a", "a none"]],
    ["view-transition-group", ["normal", "contain", "nearest", "a", "a b"]],
  ]) {
    for (const value of values) {
      declaration(property, value);
    }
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
