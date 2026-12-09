// Color inputs and the CSS colors that they take, which tests/test_page_input_colors.py runs in the Page program and
// compares with what Chrome 157 gave for the same script on the same markup, in tests/data/input_color_cases.json: a
// color input's value for each kind of CSS color, hex colors with and without the hash, named colors, system colors,
// rgb(), hsl(), hwb(), lab(), lch(), oklab(), oklch() and color() in each color space, with none, calc() and
// whitespace, the colors that are not absolute when parsed, and the value attribute. Its value is the record as JSON,
// each case's value or error by name.

(() => {
  const cases = {};
  const $ = (id) => document.getElementById(id);
  const sanitized = (value) => {
    const input = document.createElement("input");
    input.type = "color";
    input.value = value;
    return input.value;
  };
  const values = [
    // Hex colors, with and without the hash, which the quirks of ParseColor() take.
    "#000", "#fff", "#FFF", "#abc", "#abcd", "#aabbcc", "#AABBCC", "#aabbccdd", "#aabbcc80", "#12345", "#1234567",
    "#ggg", "abc", "aabbcc", "ABC", "fff", "ffffff", "fffffff", "#ffffff ", " #ffffff", "\t#ffffff\n", "#ffffff;",
    "#ffffff\u0000", "", " ", "#FFFFF\u{1F4A9}", "123456", "#ffffff /* x */",
    // Named colors and other keywords.
    "red", "RED", "Red", "rebeccapurple", "grey", "gray", "lightgoldenrodyellow", " red", "red ", "transparent",
    "currentcolor", "currentColor", "inherit", "initial", "unset", "none", "foo", "red red", "-webkit-link",
    // System colors whose values do not come from the platform.
    "Canvas", "CanvasText", "LinkText", "VisitedText", "ActiveText", "ButtonFace", "ButtonText", "ButtonBorder",
    "Field", "FieldText", "GrayText", "Mark", "MarkText", "ActiveBorder", "ActiveCaption", "AppWorkspace", "Background",
    "ButtonHighlight", "ButtonShadow", "CaptionText", "InactiveBorder", "InactiveCaption", "InactiveCaptionText",
    "InfoBackground", "InfoText", "Menu", "MenuText", "Scrollbar", "ThreeDDarkShadow", "ThreeDFace", "ThreeDHighlight",
    "ThreeDLightShadow", "ThreeDShadow", "Window", "WindowFrame", "WindowText", "canvastext",
    // rgb() and rgba().
    "rgb(1,1,1)", "rgb(1, 2, 3)", "rgba(1,2,3,0.5)", "rgb(1,1,1,1)", "rgb(1 2 3)", "rgb(1 2 3 / 50%)",
    "rgb(100%, 0%, 0%)", "rgb(50%,50%,50%)", "rgb(1.5, 2.5, 3.5)", "rgb(255.5 0 0)", "rgb(-1, 300, 0)",
    "rgb(1, 2%, 3)", "rgb(none 0 0)", "rgb(1,2,3,)", "RGB(1,2,3)", "rgb( 1 , 2 , 3 )", "rgb(1e2, 0, 0)",
    "rgb(calc(255), 0, 0)", "rgb(calc(100 + 55) 0 0)", "rgb(from red r g b)", "rgb(0.4 0.5 0.6)",
    "rgb(12.5% 37.5% 62.5%)", "rgba(10 20 30)", "rgb(1, 2 3)", "rgb(1 2, 3)",
    // hsl(), hsla() and hwb().
    "hsl(120, 100%, 50%)", "hsl(120 100% 50%)", "hsl(120deg 100% 25%)", "hsl(0.5turn 100% 50%)",
    "hsl(3.14rad 100% 50%)", "hsl(200grad 100% 50%)", "hsla(120, 100%, 50%, 0.3)", "hsl(150deg 100 53.5)",
    "hsl(-120 100% 50%)", "hsl(480 100% 50%)", "hsl(120, 100, 50)", "hsl(none 100% 50%)", "hsl(calc(60 * 2) 100% 50%)",
    "hsl(120 150% 50%)", "hsl(37 64% 33%)", "hsl(211.5 41.3% 77.7%)", "hwb(120 0% 0%)", "hwb(0 50% 50%)",
    "hwb(240 20% 30%)", "hwb(120 70% 50%)", "hwb(17 13 71)", "hwb(120, 0%, 0%)",
    // lab(), lch(), oklab() and oklch().
    "lab(50 40 59.5)", "lab(50% 40% 30%)", "lch(50 30 120)", "oklab(0.6 0.1 -0.1)", "oklch(0.7 0.15 30)",
    "oklch(70% 0.1 200)", "lab(100 0 0)", "lch(200 0 0)", "oklab(1 0 0)", "lab(calc(50) 0 0)", "lab(29.69% 44.89% -29.04%)",
    "lch(52.2 72.2 50 / 0.5)", "oklch(0.628 0.258 29.23)", "oklab(0.5 0.4 0.4)", "lch(75 0 0)", "lab(-10 0 0)",
    // color() in each color space.
    "color(srgb 1 0 0)", "color(srgb 0.5 0.5 0.5)", "color(srgb-linear 0.5 0.5 0.5)", "color(display-p3 1 0 0)",
    "color(display-p3 .5 0 0)", "color(a98-rgb 1 0 0)", "color(prophoto-rgb 1 0 0)", "color(rec2020 1 0 0)",
    "color(xyz 0.5 0.5 0.5)", "color(xyz-d50 0.5 0.5 0.5)", "color(xyz-d65 0.2 0.3 0.4)", "color(srgb 50% 50% 50%)",
    "color(display-p3 3 none .2 / .6)", "color(rec2100-linear 1 0 0)", "color(display-p3-linear 1 0 0)",
    "color(foo 1 0 0)", "color(prophoto-rgb 0.3 0.6 0.9)", "color(a98-rgb 0.2 0.4 0.8)", "color(rec2020 0.1 0.9 0.3)",
    "color(srgb-linear 0.01 0.2 0.9)", "color(xyz-d50 0.1 0.2 0.3 / 0.4)", "COLOR(SRGB 0 1 0)",
    // Colors that are not absolute when parsed, and others.
    "color-mix(in srgb, red, blue)", "light-dark(red, blue)", "contrast-color(red)", "alpha(from red / 0.5)",
    "var(--x)", "rgb(var(--x) 0 0)", "url(x)",
    // Values at the edges: infinite and NaN channels, huge ones and huge angles, by the fast path and by the parser.
    "hsl(calc(infinity) 100% 50%)", "hsl(calc(-infinity) 100% 50%)", "hsl(calc(NaN) 100% 50%)",
    "rgb(calc(infinity) 0 0)", "rgb(calc(NaN) 255 0)", "rgb(calc(-infinity) 255 0)", "oklab(0.5 1e30 0)",
    "lab(50 1e30 0)", "color(srgb 1e30 0 0)", "hsl(1000000000000000000000000grad 100% 50%)",
    "HSL(1000000000000000000000000grad 100% 50%)", "hsl(3rad 100% 50%)", "HSL(3rad 100% 50%)",
    "hsl(123.4567891 50% 50%)", "HSL(123.4567891 50% 50%)", "rgb(10.5000001, 20, 30)", "rgba(10,20,30,.25)",
    "rgb(1.,2,3)", "rgb(1.5 2.5 3.5 / 0.123456789)", "rgb(-webkit-calc(255) 0 0)",
  ];
  for (const value of values) {
    try {
      cases[JSON.stringify(value)] = sanitized(value);
    } catch (e) {
      cases[JSON.stringify(value)] = "threw " + e.name + ": " + e.message;
    }
  }
  cases["attributes in markup"] = ["c1", "c2", "c3", "c4"].map((id) => $(id).value).join(" ");
  cases["value attribute set later"] = (() => {
    const input = document.createElement("input");
    input.type = "color";
    input.setAttribute("value", "Lime");
    const before = input.value;
    input.setAttribute("value", "nope");
    return [before, input.value, input.getAttribute("value")].join(" ");
  })();
  cases["type set after value"] = (() => {
    const input = document.createElement("input");
    input.value = "rgb(0 0 255)";
    input.type = "color";
    return input.value;
  })();
  return JSON.stringify(cases);
})();
