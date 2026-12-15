// The probe: what a page's scripts can reach, which is its Script Fingerprint.
// It runs unchanged in real Chrome, for a Baseline, and in a Page, for a Parity
// Check. Run through an indirect eval, `(0, eval)(source)`, it gives a promise
// of the record as JSON's text, which the Page program prints and a Page's
// evaluate() returns as it is. docs/runtime.md, "The probe", says what it
// records and what it leaves out.
//
// It runs in five steps:
//
// 1. The walk. From globalThis, breadth first, every object it reaches once,
//    found first at its path, such as `navigator.userAgentData`. For each, its
//    own properties in order with their attributes, its [[Prototype]], and for
//    a function its name, length and source text. For an object that is
//    neither a function nor a prototype, what each getter on it and on its
//    prototype chain gives on it. For a function, what its own getters give.
// 2. The checks. What each function, getter and setter of a prototype, and of
//    an object whose [[Prototype]] is an interface's or a class's prototype,
//    throws when it is called on a new plain object, and what each constructor
//    does without `new`. Not the members of a namespace, such as console, Math
//    or CSS, or the static members of an interface, which belong to no kind of
//    object, and which a check would call.
// 3. The values that the Persona and the Machine decide beyond what the getters
//    give: the high entropy values, matchMedia() for each media feature that
//    Blink names, Intl's resolved options, the time zone through Date over a
//    year, the permission states and the permissions policy's lists. A worker
//    has no matchMedia() and no permissions policy.
// 4. Style and text, in a window: getComputedStyle()'s properties in order and
//    the computed style of common elements with no page style, CSS.supports()
//    over Blink's lists of properties, keywords and units, the widths of runs
//    of text in the families that pages measure, and document.fonts.check() of
//    the names that pages try. A worker has no document.
// 5. What the probe itself made the page report, through a ReportingObserver.
//
// It runs in a window, top-level or a frame's, and in a dedicated worker, and
// the walk stays in its own realm, so that a frame's walk does not enter its
// parent's window.
//
// It calls no other function, so nothing that asks a person, opens something,
// or follows the machine beyond the values above, such as canvas, WebGL,
// audio or media capabilities, which M10 brings. Step 4 lays out nothing that
// follows the window's size and measures text at sizes in device pixels, so
// that its values follow neither the window nor the scale. It never waits for
// a promise that it finds, and gives each call that it waits for a time limit.
// It uses no regular expression, whose matches would change RegExp's legacy
// statics, which the walk reads.
//
// The record:
//
//   format    The version of this format: 2, which added step 4's values.
//   objects   One entry for each object, in the order found:
//     path      Where the walk found it first, such as `Navigator.prototype`.
//     kind      "function", "prototype" (reached as a function's `prototype`
//               or an object's [[Prototype]], or whose own `constructor` has it
//               as its `prototype`) or "instance".
//     tag       What Object.prototype.toString gives for it, without
//               "[object " and "]".
//     proto     Its [[Prototype]], a value as below.
//     function  For a function: its own `name` and `length`, and its source
//               text when that is not `function NAME() { [native code] }`.
//     own       Its own properties in order: [key, flags, value] for a data
//               property, whose flags say w(ritable), e(numerable) and
//               c(onfigurable), with "-" for each that it is not,
//               [key, flags, getter, setter] for an accessor, with e and c, and
//               [key, ["throws", message]] for one whose descriptor throws. A
//               symbol's key is "@@" and its description, without "Symbol.".
//     ownKeys   Only there, as ["throws", message], when listing its own keys
//               throws.
//     get       For an instance or a function: [key, value] for each getter
//               that it reads, ["skipped"] for one in SKIPPED_GETTERS.
//     calls     For a prototype or an instance: [name, outcome] for each own
//               function, getter ("get NAME") and setter ("set NAME") called on
//               a new plain object, unless it threw `TypeError: Illegal
//               invocation`, as almost all do.
//     new       For a constructor, a function whose own `prototype` is not
//               writable: the outcome of calling it without `new`, or
//               ["skipped"] for one in SKIPPED_CONSTRUCTORS.
//   capped    Only there, and true, when it reached MAX_OBJECTS objects, after
//             which it walked no new one.
//   values    The values of steps 3 and 4, each {"value": ...}, {"throws":
//             message}, {"rejects": message} or {"timeout": true}, and
//             {"value": ..., "promise": false} for a call that should give a
//             promise and gave something else. Step 4's keys start with
//             "getComputedStyle(): ", "CSS.supports(): ", "text: " or
//             "document.fonts.check(): ".
//   reports   [type, id] for each report that the page queued while the probe
//             ran, or {"throws": message} when the page has no
//             ReportingObserver.
//
// A value is JSON's own for a string, a finite number, true, false and null,
// and otherwise an array: ["undefined"], ["number", "NaN"], ["bigint", "1"],
// ["symbol", "Symbol(x)"], ["object", path], ["function", name, length]
// (with the source text when it is not the usual) for a function whose own
// properties are only its usual `length` and `name`, and ["function", length]
// for one among the own properties whose name is the one that its key gives
// it, such as "item", "get length" or "[Symbol.iterator]". ["node", nodeName]
// for a node of the DOM other than the document, which the walk does not
// enter, also one of another document, ["foreign", tag] for an object of
// another realm, such as the window of a frame's parent of the same origin,
// which the walk does not enter either, ["throws", message] for a getter that
// throws, and ["capped"]. An outcome is ["throws", message], ["returns",
// typeof], or for a promise ["fulfils"], ["rejects", message] or ["pending"],
// once the microtasks queued before have run.

(async () => {
  "use strict";

  // Taken before anything else runs, so that what the walk reads cannot change
  // what the probe itself calls.
  const getOwnPropertyDescriptor = Object.getOwnPropertyDescriptor;
  const getPrototypeOf = Object.getPrototypeOf;
  const objectIs = Object.is;
  const isArray = Array.isArray;
  const apply = Reflect.apply;
  const ownKeys = Reflect.ownKeys;
  const functionToString = Function.prototype.toString;
  const objectToString = Object.prototype.toString;
  const isPrototypeOf = Object.prototype.isPrototypeOf;
  const errorToString = Error.prototype.toString;
  const then = Promise.prototype.then;
  const ObjectPrototype = Object.prototype;
  const FunctionPrototype = Function.prototype;
  const PromisePrototype = Promise.prototype;
  const toStringTag = Symbol.toStringTag;
  const SafeMap = Map;
  const mapGet = Map.prototype.get;
  const mapSet = Map.prototype.set;
  const mapHas = Map.prototype.has;
  const stringify = JSON.stringify;

  const FORMAT = 2;
  const MAX_OBJECTS = 20000;
  const MAX_STRING = 4096;
  const TIME_LIMIT_MS = 5000;
  const MICROTASK_TURNS = 16;
  const USUAL_CHECK = "TypeError: Illegal invocation";

  // Getters that the walk does not call, by the name of the constructor whose
  // prototype holds each, or of the instance that holds it, with why. #207
  // read every other getter of Chrome 155, 156 and 157 and found none that
  // threw, took more than a millisecond, waited or changed what a page sees.
  const SKIPPED_GETTERS = new SafeMap([
    // Reading it queues a deprecation report, which a page's ReportingObserver
    // can take, in Chrome 156 and 157 (#207).
    ["Window.fence", true],
    // The same, in Chrome 156 and 157 (#207).
    ["Navigator.webkitPersistentStorage", true],
    // The same, in Chrome 155 and 156 without the variations seed (#207).
    ["Navigator.deprecatedRunAdAuctionEnforcesKAnonymity", true],
  ]);

  // Constructors that the checks do not call without `new`, by path, with why.
  const SKIPPED_CONSTRUCTORS = new SafeMap([
    // V8 makes a break iterator without `new` too, and Chrome then queues a
    // deprecation report, IntlV8BreakIterator, which a page's ReportingObserver
    // can take.
    ["Intl.v8BreakIterator", true],
  ]);

  // The hints of navigator.userAgentData.getHighEntropyValues(), in Chrome's
  // order of UserAgentDataValues.
  const HIGH_ENTROPY_HINTS = [
    "architecture",
    "bitness",
    "brands",
    "formFactors",
    "fullVersionList",
    "mobile",
    "model",
    "platform",
    "platformVersion",
    "uaFullVersion",
    "wow64",
  ];

  // Every name in Blink's media_feature_names.json5 of Chrome 157, in its
  // order. matchMedia() shows which of them a page's media queries take.
  const MEDIA_FEATURES = [
    "any-hover", "any-pointer", "block-size", "color", "color-index", "color-gamut", "forced-colors", "grid",
    "monochrome", "height", "hover", "width", "orientation", "aspect-ratio", "device-aspect-ratio", "dynamic-range",
    "video-dynamic-range", "-webkit-device-pixel-ratio", "device-height", "device-width", "display-mode",
    "display-state", "fallback", "inline-size", "max-color", "max-color-index", "max-aspect-ratio", "max-block-size",
    "min-block-size", "max-device-aspect-ratio", "-webkit-max-device-pixel-ratio", "max-device-height",
    "max-device-width", "max-height", "max-inline-size", "max-monochrome", "max-width", "max-resolution",
    "min-color", "min-color-index", "min-aspect-ratio", "min-device-aspect-ratio", "-webkit-min-device-pixel-ratio",
    "min-device-height", "min-device-width", "min-height", "min-inline-size", "min-monochrome", "min-width",
    "min-resolution", "navigation-controls", "origin-trial-test", "pointer", "prefers-color-scheme",
    "prefers-contrast", "prefers-reduced-motion", "prefers-reduced-data", "prefers-reduced-transparency",
    "resolution", "-webkit-transform-3d", "scan", "overflow-inline", "overflow-block", "update", "device-posture",
    "horizontal-viewport-segments", "vertical-viewport-segments", "snapped", "stuck", "inverted-colors", "scripting",
    "resizable", "scrollable", "scrolled",
  ];

  // The keywords that FeatureWithValidIdent() in Blink's media_query_exp.cc
  // takes for each media feature, in its order.
  const MEDIA_KEYWORDS = [
    ["display-mode", ["fullscreen", "unframed", "standalone", "minimal-ui", "window-controls-overlay", "browser",
      "tabbed", "picture-in-picture"]],
    ["display-state", ["fullscreen", "normal", "minimized", "maximized"]],
    ["resizable", ["true", "false"]],
    ["orientation", ["portrait", "landscape"]],
    ["pointer", ["none", "coarse", "fine"]],
    ["any-pointer", ["none", "coarse", "fine"]],
    ["hover", ["none", "hover"]],
    ["any-hover", ["none", "hover"]],
    ["scan", ["interlace", "progressive"]],
    ["color-gamut", ["srgb", "p3", "rec2020"]],
    ["inverted-colors", ["inverted", "none"]],
    ["prefers-color-scheme", ["dark", "light"]],
    ["prefers-contrast", ["no-preference", "more", "less", "custom"]],
    ["prefers-reduced-motion", ["no-preference", "reduce"]],
    ["dynamic-range", ["standard", "high"]],
    ["video-dynamic-range", ["standard", "high"]],
    ["prefers-reduced-data", ["no-preference", "reduce"]],
    ["prefers-reduced-transparency", ["no-preference", "reduce"]],
    ["forced-colors", ["none", "active"]],
    ["navigation-controls", ["none", "back-button"]],
    ["device-posture", ["continuous", "folded"]],
    ["overflow-inline", ["none", "scroll"]],
    ["overflow-block", ["none", "scroll", "paged"]],
    ["update", ["none", "fast", "slow"]],
    ["scripting", ["enabled", "initial-only", "none"]],
  ];

  // The media features that take an integer, and the largest that the probe
  // tries for each.
  const MEDIA_INTEGERS = [
    ["color", 16],
    ["color-index", 16],
    ["monochrome", 16],
    ["grid", 1],
    ["horizontal-viewport-segments", 4],
    ["vertical-viewport-segments", 4],
  ];

  // The names that navigator.permissions.query() is asked about, those of
  // Blink's PermissionName that a page can ask about, in order.
  const PERMISSIONS = [
    "accelerometer", "background-fetch", "background-sync", "camera", "captured-surface-control", "clipboard-read",
    "clipboard-write", "display-capture", "fullscreen", "geolocation", "gyroscope", "idle-detection",
    "keyboard-lock", "local-fonts", "local-network-access", "magnetometer", "microphone", "midi", "notifications",
    "payment-handler", "persistent-storage", "pointer-lock", "screen-wake-lock", "speaker-selection",
    "storage-access", "system-wake-lock", "top-level-storage-access", "web-app-installation", "window-management",
  ];

  // The instants that the time zone is read at: noon UTC on the first of each
  // month of 2026, and two days in it for Date's strings.
  const YEAR = 2026;
  const WINTER_DAY = Date.UTC(YEAR, 0, 15, 12);
  const SUMMER_DAY = Date.UTC(YEAR, 6, 15, 12);

  // Step 4's elements, each [label, markup, selector]: the elements that
  // Blink's html.css styles which pages use most, each in markup that gives it
  // the parent it needs, and the selector of the one whose style counts. An
  // iframe would start a frame, and an object or embed a request, so neither
  // is here.
  const ELEMENTS = [
    ["div", "<div></div>", "div"],
    ["span", "<span></span>", "span"],
    ["p", "<p></p>", "p"],
    ["a href", "<a href=\"#\"></a>", "a"],
    ["h1", "<h1></h1>", "h1"],
    ["h2", "<h2></h2>", "h2"],
    ["h3", "<h3></h3>", "h3"],
    ["h4", "<h4></h4>", "h4"],
    ["h5", "<h5></h5>", "h5"],
    ["h6", "<h6></h6>", "h6"],
    ["ul", "<ul></ul>", "ul"],
    ["ol", "<ol></ol>", "ol"],
    ["li", "<ul><li></li></ul>", "li"],
    ["dl", "<dl></dl>", "dl"],
    ["dt", "<dl><dt></dt></dl>", "dt"],
    ["dd", "<dl><dd></dd></dl>", "dd"],
    ["blockquote", "<blockquote></blockquote>", "blockquote"],
    ["pre", "<pre></pre>", "pre"],
    ["code", "<code></code>", "code"],
    ["b", "<b></b>", "b"],
    ["strong", "<strong></strong>", "strong"],
    ["i", "<i></i>", "i"],
    ["em", "<em></em>", "em"],
    ["small", "<small></small>", "small"],
    ["sub", "<sub></sub>", "sub"],
    ["sup", "<sup></sup>", "sup"],
    ["mark", "<mark></mark>", "mark"],
    ["hr", "<hr>", "hr"],
    ["img", "<img>", "img"],
    ["table", "<table></table>", "table"],
    ["caption", "<table><caption></caption></table>", "caption"],
    ["tbody", "<table><tbody></tbody></table>", "tbody"],
    ["tr", "<table><tr></tr></table>", "tr"],
    ["th", "<table><tr><th></th></tr></table>", "th"],
    ["td", "<table><tr><td></td></tr></table>", "td"],
    ["form", "<form></form>", "form"],
    ["label", "<label></label>", "label"],
    ["fieldset", "<fieldset></fieldset>", "fieldset"],
    ["legend", "<fieldset><legend></legend></fieldset>", "legend"],
    ["details", "<details></details>", "details"],
    ["summary", "<details><summary></summary></details>", "summary"],
    ["dialog", "<dialog></dialog>", "dialog"],
    ["svg", "<svg></svg>", "svg"],
    ["canvas", "<canvas></canvas>", "canvas"],
    ["video", "<video></video>", "video"],
    ["audio", "<audio></audio>", "audio"],
    ["address", "<address></address>", "address"],
    ["nav", "<nav></nav>", "nav"],
    ["input", "<input>", "input"],
    ["input type=checkbox", "<input type=\"checkbox\">", "input"],
    ["input type=radio", "<input type=\"radio\">", "input"],
    ["input type=range", "<input type=\"range\">", "input"],
    ["input type=color", "<input type=\"color\">", "input"],
    ["input type=button", "<input type=\"button\">", "input"],
    ["input type=date", "<input type=\"date\">", "input"],
    ["input type=file", "<input type=\"file\">", "input"],
    ["button", "<button></button>", "button"],
    ["select", "<select></select>", "select"],
    ["option", "<select><option></option></select>", "option"],
    ["textarea", "<textarea></textarea>", "textarea"],
  ];

  // The sizes in device pixels that step 4 measures text at, and what it adds
  // to each before it divides by devicePixelRatio for the CSS size: Blink takes
  // floor(size × scale × 100) / 100 for the size of the font in device pixels
  // (FontDescription::EffectiveFontSize()), in single precision, so a little
  // more keeps the floor at the size itself at every scale. So text measures
  // the same in device pixels at every scale, also in a font whose bitmaps
  // give it whole pixels at some sizes.
  const TEXT_SIZES = [16, 72];
  const TEXT_SIZE_MARGIN = 0.004;

  // The runs whose widths step 4 measures: the same letter over and over and
  // narrow ones, letters and digits, pairs that fonts kern, ligatures, Latin
  // letters with marks, Greek and Cyrillic, and emoji sequences.
  const TEXTS = [
    "mmmmmmmmmmlli",
    "The quick brown fox jumps over the lazy dog 0123456789",
    "AVAWAY To Ty Yo LT P. F, r.",
    "office affluent fi fl ffi",
    "Wi Ŵ ñ é ß Ж я Ω λ",
    "\u{1f600}\u{1f44d}\u{1f3fd}\u{1f468}‍\u{1f469}‍\u{1f467}❤️\u{1f1fa}\u{1f1f8}",
  ];

  // The generic families whose runs step 4 measures, and null for none, the
  // page's default. Not system-ui, whose font is Windows' menu font, which
  // follows Windows' display language, nor fangsong, whose font only a
  // language's fonts feature of Windows brings: a recording machine's own
  // would show there, and not the Persona's.
  const GENERIC_FAMILIES = [
    null, "serif", "sans-serif", "monospace", "cursive", "fantasy", "math", "emoji", "ui-serif", "ui-sans-serif",
    "ui-monospace", "ui-rounded",
  ];

  // The families of Windows 11's fonts that every installation has, by
  // Microsoft's list of them, and the names of their other faces that pages
  // try. Step 4 measures runs in each and asks document.fonts.check() of each.
  const WINDOWS_FAMILIES = [
    "Arial", "Arial Black", "Bahnschrift", "Calibri", "Calibri Light", "Cambria", "Cambria Math", "Candara",
    "Cascadia Code", "Cascadia Mono", "Comic Sans MS", "Consolas", "Constantia", "Corbel", "Courier New", "Ebrima",
    "Franklin Gothic Medium", "Gabriola", "Gadugi", "Georgia", "HoloLens MDL2 Assets", "Impact", "Ink Free",
    "Javanese Text", "Leelawadee UI", "Lucida Console", "Lucida Sans Unicode", "Malgun Gothic", "Marlett",
    "Microsoft Himalaya", "Microsoft JhengHei", "Microsoft New Tai Lue", "Microsoft PhagsPa", "Microsoft Sans Serif",
    "Microsoft Tai Le", "Microsoft YaHei", "Microsoft YaHei UI", "Microsoft Yi Baiti", "MingLiU-ExtB",
    "Mongolian Baiti", "MS Gothic", "MS PGothic", "MS UI Gothic", "MV Boli", "Myanmar Text", "Nirmala UI", "NSimSun",
    "Palatino Linotype", "Segoe Fluent Icons", "Segoe MDL2 Assets", "Segoe Print", "Segoe Script", "Segoe UI",
    "Segoe UI Black", "Segoe UI Emoji", "Segoe UI Historic", "Segoe UI Light", "Segoe UI Semibold",
    "Segoe UI Semilight", "Segoe UI Symbol", "Segoe UI Variable", "Segoe UI Variable Display",
    "Segoe UI Variable Small", "Segoe UI Variable Text", "SimSun", "Sitka", "Sitka Text", "Sylfaen", "Symbol",
    "Tahoma", "Times New Roman", "Trebuchet MS", "Verdana", "Webdings", "Wingdings", "Yu Gothic", "Yu Gothic UI",
  ];

  // Names that pages try which Windows 11 has not, or has under another name,
  // and one that no machine has. Step 4 measures runs in each and asks
  // document.fonts.check() of each.
  const OTHER_FAMILIES = [
    "Helvetica", "Helvetica Neue", "Times", "Courier", "Roboto", "Open Sans", "Noto Sans", "Ubuntu", "DejaVu Sans",
    "Liberation Sans", "Menlo", "Monaco", "SF Pro Text", "-apple-system", "BlinkMacSystemFont", "Apple Color Emoji",
    "Aptos", "Century Gothic", "Garamond", "Book Antiqua", "Arial Narrow", "Arial Nova", "mitto-no-such-font",
  ];

  // The families of fonts that only a language's fonts feature or the
  // optional Pan-European fonts bring to Windows 11, which step 4 asks
  // document.fonts.check() of too. Not those of the Simplified Chinese
  // feature, whose answers follow the interface language, so that it
  // changes no Baseline.
  const FEATURE_FAMILIES = [
    "Aharoni", "Angsana New", "Aparajita", "Arabic Typesetting", "Batang", "BIZ UDGothic", "BIZ UDMincho", "David",
    "DFKai-SB", "DokChampa", "Dotum", "Estrangelo Edessa", "Euphemia", "Gautami", "Georgia Pro", "Gill Sans Nova",
    "Gulim", "Gungsuh", "Iskoola Pota", "Kalinga", "Kartika", "Khmer UI", "Kokila", "Lao UI", "Latha", "Leelawadee",
    "Mangal", "Meiryo", "MingLiU", "Miriam", "MS Mincho", "Neue Haas Grotesk Text Pro", "Nyala",
    "Plantagenet Cherokee", "PMingLiU", "Raavi", "Rockwell Nova", "Shonar Bangla", "Shruti", "Simplified Arabic",
    "Traditional Arabic", "Tunga", "Vani", "Verdana Pro", "Vrinda", "Yu Mincho",
  ];

  // The source of the FontFace that step 4 adds for document.fonts.check(),
  // which it never loads, so that no request goes.
  const UNLOADED_FONT_SOURCE = "url(\"data:font/woff2;base64,AAAA\")";

  // Every name of Blink's css_properties.json5 of Chrome 157 that is a
  // property, aliases among them, in its order, but those that Blink keeps to
  // itself, -internal- and -alternative- ones. CSS.supports() with "inherit"
  // shows which of them a page's style takes.
  const CSS_PROPERTIES = [
    "animation-composition", "animation-delay", "animation-direction", "animation-duration", "animation-fill-mode",
    "animation-iteration-count", "animation-name", "animation-play-state", "animation-range-start",
    "animation-range-end", "animation-timeline", "animation-timing-function", "animation-trigger",
    "timeline-trigger-name", "timeline-trigger-activation-range-start", "timeline-trigger-activation-range-end",
    "timeline-trigger-active-range-start", "timeline-trigger-active-range-end", "timeline-trigger-source",
    "transition-delay", "transition-duration", "transition-property", "transition-behavior",
    "transition-timing-function", "trigger-scope", "color", "direction", "font-family", "font-kerning",
    "font-optical-sizing", "font-palette", "font-size", "font-size-adjust", "font-stretch", "font-style",
    "font-variant-ligatures", "font-variant-caps", "font-variant-east-asian", "font-variant-numeric",
    "font-variant-alternates", "font-weight", "font-synthesis-weight", "font-synthesis-style",
    "font-synthesis-small-caps", "font-feature-settings", "font-variation-settings", "font-language-override",
    "font-variant-emoji", "font-variant-position", "-webkit-font-smoothing", "forced-color-adjust", "field-sizing",
    "-webkit-locale", "math-depth", "text-orientation", "-webkit-text-orientation", "writing-mode",
    "-webkit-writing-mode", "text-rendering", "zoom", "accent-color", "align-content", "align-items",
    "alignment-baseline", "align-self", "anchor-name", "anchor-scope", "aspect-ratio", "backdrop-filter",
    "backface-visibility", "background-attachment", "background-blend-mode", "background-clip", "background-color",
    "background-image", "background-origin", "background-position-x", "background-position-y", "background-repeat",
    "background-size", "baseline-shift", "baseline-source", "border-bottom-color", "border-bottom-left-radius",
    "border-bottom-right-radius", "border-bottom-style", "border-bottom-width", "border-collapse",
    "border-image-outset", "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
    "border-left-color", "border-left-style", "border-left-width", "border-right-color", "border-right-style",
    "border-right-width", "border-top-color", "border-top-left-radius", "border-top-right-radius", "border-top-style",
    "border-top-width", "border-shape", "bottom", "box-decoration-break", "box-shadow", "box-sizing", "break-after",
    "break-before", "break-inside", "buffered-rendering", "caption-side", "caret-animation", "caret-color",
    "caret-shape", "clear", "clip", "clip-path", "clip-rule", "color-interpolation", "color-interpolation-filters",
    "color-rendering", "color-scheme", "column-fill", "contain", "contain-intrinsic-width", "contain-intrinsic-height",
    "container-name", "container-type", "content", "corner-bottom-left-shape", "corner-bottom-right-shape",
    "corner-top-left-shape", "corner-top-right-shape", "counter-increment", "counter-reset", "counter-set", "cursor",
    "cx", "cy", "d", "display", "dominant-baseline", "empty-cells", "fill", "fill-opacity", "fill-rule", "filter",
    "flex-basis", "flex-direction", "flex-grow", "flex-shrink", "flex-wrap", "flex-line-count", "float", "flood-color",
    "flood-opacity", "flow-tolerance", "frame-sizing", "grid-auto-columns", "grid-auto-flow", "grid-auto-rows",
    "grid-column-end", "grid-column-start", "grid-lanes-direction", "grid-lanes-pack", "grid-row-end",
    "grid-row-start", "grid-template-areas", "grid-template-columns", "hanging-punctuation", "grid-template-rows",
    "height", "hyphenate-limit-chars", "interest-delay", "interest-delay-start", "interest-delay-end", "hyphens",
    "image-animation", "image-rendering", "image-orientation", "dynamic-range-limit", "initial-letter",
    "interactivity", "interpolate-size", "isolation", "justify-content", "justify-items", "justify-self", "left",
    "letter-spacing", "lighting-color", "line-height", "link-parameters", "list-style-image", "list-style-position",
    "list-style-type", "margin-bottom", "margin-left", "margin-right", "margin-top", "margin-trim", "marker-end",
    "marker-mid", "marker-start", "mask-type", "math-shift", "math-style", "max-content-sizing", "max-height",
    "max-width", "min-height", "min-width", "mix-blend-mode", "object-fit", "object-position", "object-view-box",
    "offset-anchor", "offset-distance", "offset-path", "offset-position", "offset-rotate", "opacity", "order",
    "origin-trial-test-property", "orphans", "outline-color", "outline-offset", "outline-style", "outline-width",
    "overflow-anchor", "overflow-wrap", "overflow-inline", "overflow-block", "overflow-clip-margin", "overflow-x",
    "overflow-y", "overscroll-container-type", "overscroll-behavior-inline", "overscroll-behavior-block",
    "overscroll-behavior-x", "overscroll-behavior-y", "padding-bottom", "padding-left", "padding-right", "padding-top",
    "page", "page-margin-safety", "page-orientation", "paint-order", "path-length", "perspective",
    "perspective-origin", "pointer-events", "position", "position-anchor", "position-try-fallbacks",
    "position-try-order", "position-visibility", "print-color-adjust", "quotes", "content-visibility", "reading-flow",
    "reading-order", "resize", "right", "r", "rx", "ry", "scroll-axis-lock", "scroll-target-group",
    "scroll-marker-group", "scrollbar-color", "scrollbar-gutter", "scrollbar-width", "scroll-behavior",
    "scroll-initial-target", "scroll-margin-block-end", "scroll-margin-block-start", "scroll-margin-bottom",
    "scroll-margin-inline-end", "scroll-margin-inline-start", "scroll-margin-left", "scroll-margin-right",
    "scroll-margin-top", "scroll-padding-block-end", "scroll-padding-block-start", "scroll-padding-bottom",
    "scroll-padding-inline-end", "scroll-padding-inline-start", "scroll-padding-left", "scroll-padding-right",
    "scroll-padding-top", "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type", "scroll-timeline-axis",
    "scroll-timeline-name", "shape-image-threshold", "shape-margin", "shape-outside", "shape-rendering", "size",
    "speak", "stop-color", "stop-opacity", "stroke", "stroke-dasharray", "stroke-dashoffset", "stroke-linecap",
    "stroke-linejoin", "stroke-miterlimit", "stroke-opacity", "stroke-width", "table-layout", "tab-size", "text-align",
    "text-align-last", "text-anchor", "text-autospace", "text-box", "text-box-edge", "text-box-trim",
    "text-combine-upright", "text-decoration-color", "text-decoration-line", "text-decoration-inset",
    "text-decoration-skip-ink", "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness",
    "text-indent", "text-justify", "text-overflow", "text-shadow", "text-size-adjust", "text-spacing",
    "text-spacing-trim", "text-transform", "text-underline-offset", "text-underline-position", "timeline-scope", "top",
    "overlay", "touch-action", "transform", "transform-box", "transform-origin", "transform-style", "translate",
    "rotate", "scale", "unicode-bidi", "vector-effect", "vertical-align", "view-timeline-axis", "view-timeline-inset",
    "view-timeline-name", "view-transition-class", "view-transition-group", "view-transition-name",
    "view-transition-scope", "visibility", "x", "y", "appearance", "-webkit-appearance", "app-region",
    "-webkit-app-region", "window-drag", "-webkit-border-horizontal-spacing", "-webkit-border-image",
    "-webkit-border-vertical-spacing", "-webkit-box-align", "-webkit-box-decoration-break", "-webkit-box-direction",
    "-webkit-box-flex", "-webkit-box-ordinal-group", "-webkit-box-orient", "-webkit-box-pack", "-webkit-box-reflect",
    "column-count", "column-gap", "row-gap", "rule-overlap", "column-rule-break", "row-rule-break",
    "column-rule-inset-cap-end", "row-rule-inset-cap-end", "column-rule-inset-cap-start", "row-rule-inset-cap-start",
    "column-rule-inset-junction-end", "row-rule-inset-junction-end", "column-rule-inset-junction-start",
    "row-rule-inset-junction-start", "column-rule-color", "row-rule-color", "column-rule-style", "row-rule-style",
    "column-rule-visibility-items", "row-rule-visibility-items", "column-rule-width", "row-rule-width", "column-span",
    "column-width", "column-height", "column-wrap", "hyphenate-character", "-webkit-line-break", "line-break",
    "continue", "max-lines", "block-ellipsis", "line-clamp", "-webkit-line-clamp", "-webkit-mask-box-image-outset",
    "-webkit-mask-box-image-repeat", "-webkit-mask-box-image-slice", "-webkit-mask-box-image-source",
    "-webkit-mask-box-image-width", "mask-mode", "mask-clip", "-webkit-mask-clip", "mask-composite",
    "-webkit-mask-composite", "mask-image", "-webkit-mask-image", "mask-origin", "-webkit-mask-origin",
    "-webkit-mask-position-x", "-webkit-mask-position-y", "mask-repeat", "-webkit-mask-repeat", "mask-size",
    "-webkit-mask-size", "-webkit-perspective-origin-x", "-webkit-perspective-origin-y", "-webkit-rtl-ordering",
    "ruby-align", "ruby-overhang", "-webkit-ruby-position", "ruby-position", "-webkit-tap-highlight-color",
    "-webkit-text-combine", "text-emphasis-color", "text-emphasis-position", "text-emphasis-style",
    "-webkit-text-fill-color", "text-fit", "-webkit-text-security", "-webkit-text-stroke-color",
    "-webkit-text-stroke-width", "-webkit-transform-origin-x", "-webkit-transform-origin-y",
    "-webkit-transform-origin-z", "-webkit-user-drag", "-webkit-user-modify", "user-select", "white-space",
    "white-space-collapse", "text-wrap", "text-wrap-mode", "text-wrap-style", "widows", "width", "will-change",
    "word-break", "word-spacing", "z-index", "inline-size", "block-size", "min-inline-size", "min-block-size",
    "max-inline-size", "max-block-size", "margin-inline-start", "margin-inline-end", "margin-block-start",
    "margin-block-end", "padding-inline-start", "padding-inline-end", "padding-block-start", "padding-block-end",
    "border-inline-start-width", "border-inline-start-style", "border-inline-start-color", "border-inline-end-width",
    "border-inline-end-style", "border-inline-end-color", "border-block-start-width", "border-block-start-style",
    "border-block-start-color", "border-block-end-width", "border-block-end-style", "border-block-end-color",
    "inset-inline-start", "inset-inline-end", "inset-block-start", "inset-block-end", "border-start-start-radius",
    "border-start-end-radius", "border-end-start-radius", "border-end-end-radius", "corner-start-start-shape",
    "corner-start-end-shape", "corner-end-start-shape", "corner-end-end-shape", "-webkit-border-end-color",
    "-webkit-border-end-style", "-webkit-border-end-width", "-webkit-border-start-color", "-webkit-border-start-style",
    "-webkit-border-start-width", "-webkit-border-before-color", "-webkit-border-before-style",
    "-webkit-border-before-width", "-webkit-border-after-color", "-webkit-border-after-style",
    "-webkit-border-after-width", "-webkit-margin-end", "-webkit-margin-start", "-webkit-margin-before",
    "-webkit-margin-after", "-webkit-padding-end", "-webkit-padding-start", "-webkit-padding-before",
    "-webkit-padding-after", "-webkit-logical-width", "-webkit-logical-height", "-webkit-min-logical-width",
    "-webkit-min-logical-height", "-webkit-max-logical-width", "-webkit-max-logical-height",
    "-webkit-print-color-adjust", "all", "-webkit-text-decorations-in-effect", "position-area", "animation",
    "animation-range", "background", "background-position", "border", "border-block", "border-block-color",
    "border-block-end", "border-block-start", "border-block-style", "border-block-width", "border-bottom",
    "border-color", "border-image", "border-inline", "border-inline-color", "border-inline-end", "border-inline-start",
    "border-inline-style", "border-inline-width", "border-left", "border-radius", "border-right", "border-spacing",
    "border-style", "border-top", "border-width", "column-rule-inset-cap", "column-rule-inset-end",
    "column-rule-inset-start", "column-rule-inset-junction", "contain-intrinsic-inline-size",
    "contain-intrinsic-block-size", "contain-intrinsic-size", "container", "corner-top-shape", "corner-right-shape",
    "corner-bottom-shape", "corner-left-shape", "corner-block-start-shape", "corner-block-end-shape",
    "corner-inline-start-shape", "corner-inline-end-shape", "corner-shape", "corner-top-left", "corner-top-right",
    "corner-bottom-left", "corner-bottom-right", "corner-start-start", "corner-start-end", "corner-end-start",
    "corner-end-end", "corner-top", "corner-right", "corner-bottom", "corner-left", "corner-block-start",
    "corner-block-end", "corner-inline-start", "corner-inline-end", "corner", "flex", "flex-flow", "font",
    "font-variant", "font-synthesis", "grid", "place-content", "place-items", "place-self", "gap", "grid-area",
    "grid-column", "grid-lanes", "grid-row", "grid-template", "inset", "inset-block", "inset-inline", "list-style",
    "margin", "margin-block", "margin-inline", "marker", "offset", "outline", "overflow", "overscroll-behavior",
    "padding", "padding-block", "padding-inline", "page-break-after", "page-break-before", "page-break-inside",
    "position-try", "row-rule-inset-cap", "row-rule-inset-end", "row-rule-inset-start", "row-rule-inset-junction",
    "rule", "rule-break", "rule-color", "rule-inset-cap", "rule-inset-junction", "rule-inset-end", "rule-inset-start",
    "column-rule-inset", "row-rule-inset", "rule-inset", "rule-width", "rule-style", "rule-visibility-items",
    "scroll-margin", "scroll-margin-block", "scroll-margin-inline", "scroll-padding", "scroll-padding-block",
    "scroll-padding-inline", "scroll-timeline", "text-decoration", "transition", "view-timeline",
    "-webkit-border-after", "-webkit-border-before", "-webkit-border-end", "-webkit-border-start",
    "-webkit-column-break-after", "-webkit-column-break-before", "-webkit-column-break-inside", "column-rule",
    "row-rule", "columns", "mask", "-webkit-mask", "-webkit-mask-box-image", "mask-position", "-webkit-mask-position",
    "text-emphasis", "timeline-trigger", "timeline-trigger-activation-range", "timeline-trigger-active-range",
    "-webkit-text-stroke", "-epub-caption-side", "-epub-text-combine", "-epub-text-emphasis",
    "-epub-text-emphasis-color", "-epub-text-emphasis-style", "-epub-text-orientation", "-epub-text-transform",
    "-epub-word-break", "-epub-writing-mode", "-webkit-align-content", "-webkit-align-items", "-webkit-align-self",
    "-webkit-animation", "-webkit-animation-delay", "-webkit-animation-direction", "-webkit-animation-duration",
    "-webkit-animation-fill-mode", "-webkit-animation-iteration-count", "-webkit-animation-name",
    "-webkit-animation-play-state", "-webkit-animation-timing-function", "-webkit-backface-visibility",
    "-webkit-background-clip", "-webkit-background-origin", "-webkit-background-size",
    "-webkit-border-bottom-left-radius", "-webkit-border-bottom-right-radius", "-webkit-border-radius",
    "-webkit-border-top-left-radius", "-webkit-border-top-right-radius", "-webkit-box-shadow", "-webkit-box-sizing",
    "-webkit-clip-path", "-webkit-column-count", "-webkit-column-gap", "-webkit-column-rule",
    "-webkit-column-rule-color", "-webkit-column-rule-style", "-webkit-column-rule-width", "-webkit-column-span",
    "-webkit-column-width", "-webkit-columns", "-webkit-filter", "-webkit-flex", "-webkit-flex-basis",
    "-webkit-flex-direction", "-webkit-flex-flow", "-webkit-flex-grow", "-webkit-flex-shrink", "-webkit-flex-wrap",
    "-webkit-font-feature-settings", "-webkit-hyphenate-character", "-webkit-justify-content", "-webkit-opacity",
    "-webkit-order", "-webkit-perspective", "-webkit-perspective-origin", "-webkit-shape-image-threshold",
    "-webkit-shape-margin", "-webkit-shape-outside", "-webkit-text-emphasis", "-webkit-text-emphasis-color",
    "-webkit-text-emphasis-position", "-webkit-text-emphasis-style", "-webkit-text-size-adjust", "-webkit-transform",
    "-webkit-transform-origin", "-webkit-transform-style", "-webkit-transition", "-webkit-transition-delay",
    "-webkit-transition-duration", "-webkit-transition-property", "-webkit-transition-timing-function",
    "-webkit-user-select", "word-wrap", "grid-column-gap", "grid-row-gap", "grid-gap",
  ];

  // The keywords that css_properties.json5 of Chrome 157 lists for each of its
  // properties but aliases, in its order. CSS.supports() shows which of them a
  // page's style takes for that property.
  const CSS_KEYWORDS = [
    ["animation-composition", ["replace", "add", "accumulate"]],
    ["animation-direction", ["normal", "reverse", "alternate", "alternate-reverse"]],
    ["animation-duration", ["auto"]],
    ["animation-fill-mode", ["none", "forwards", "backwards", "both"]],
    ["animation-iteration-count", ["infinite"]],
    ["animation-name", ["none"]],
    ["animation-play-state", ["running", "paused"]],
    ["animation-timeline", ["none", "auto"]],
    ["animation-timing-function", [
      "linear", "ease", "ease-in", "ease-out", "ease-in-out", "jump-both", "jump-end", "jump-none", "jump-start",
      "step-start", "step-end",
    ]],
    ["animation-trigger", ["none"]],
    ["timeline-trigger-name", ["none"]],
    ["timeline-trigger-active-range-start", ["auto", "normal"]],
    ["timeline-trigger-active-range-end", ["auto", "normal"]],
    ["timeline-trigger-source", ["none", "auto"]],
    ["transition-property", ["none"]],
    ["transition-behavior", ["normal", "allow-discrete"]],
    ["transition-timing-function", [
      "linear", "ease", "ease-in", "ease-out", "ease-in-out", "jump-both", "jump-end", "jump-none", "jump-start",
      "step-start", "step-end",
    ]],
    ["trigger-scope", ["none", "all"]],
    ["color", ["currentcolor"]],
    ["direction", ["ltr", "rtl"]],
    ["font-kerning", ["auto", "normal", "none"]],
    ["font-optical-sizing", ["auto", "none"]],
    ["font-palette", ["normal", "light", "dark"]],
    ["font-size", [
      "xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "xxx-large", "larger", "smaller",
      "-webkit-xxx-large",
    ]],
    ["font-size-adjust", ["none", "ex-height", "cap-height", "ch-width", "ic-width", "ic-height", "from-font"]],
    ["font-stretch", [
      "normal", "ultra-condensed", "extra-condensed", "condensed", "semi-condensed", "semi-expanded", "expanded",
      "extra-expanded", "ultra-expanded",
    ]],
    ["font-style", ["normal", "italic", "oblique"]],
    ["font-variant-ligatures", [
      "normal", "none", "common-ligatures", "no-common-ligatures", "discretionary-ligatures",
      "no-discretionary-ligatures", "historical-ligatures", "no-historical-ligatures", "contextual", "no-contextual",
    ]],
    ["font-variant-caps", [
      "normal", "small-caps", "all-small-caps", "petite-caps", "all-petite-caps", "unicase", "titling-caps",
    ]],
    ["font-variant-east-asian", [
      "normal", "jis78", "jis83", "jis90", "jis04", "simplified", "traditional", "full-width", "proportional-width",
      "ruby",
    ]],
    ["font-variant-numeric", [
      "normal", "lining-nums", "oldstyle-nums", "proportional-nums", "tabular-nums", "diagonal-fractions",
      "stacked-fractions", "ordinal", "slashed-zero",
    ]],
    ["font-variant-alternates", ["normal"]],
    ["font-weight", ["normal", "bold", "bolder", "lighter"]],
    ["font-synthesis-weight", ["auto", "none"]],
    ["font-synthesis-style", ["auto", "none"]],
    ["font-synthesis-small-caps", ["auto", "none"]],
    ["font-feature-settings", ["normal"]],
    ["font-variation-settings", ["normal"]],
    ["font-language-override", ["normal"]],
    ["font-variant-emoji", ["normal", "text", "emoji", "unicode"]],
    ["font-variant-position", ["normal", "sub", "super"]],
    ["-webkit-font-smoothing", ["auto", "none", "antialiased", "subpixel-antialiased"]],
    ["forced-color-adjust", ["auto", "none", "preserve-parent-color"]],
    ["field-sizing", ["fixed", "content"]],
    ["-webkit-locale", ["auto"]],
    ["text-orientation", ["sideways", "mixed", "upright", "sideways-right"]],
    ["-webkit-text-orientation", ["sideways", "upright", "sideways-right", "vertical-right"]],
    ["writing-mode", ["horizontal-tb", "vertical-rl", "vertical-lr", "sideways-rl", "sideways-lr"]],
    ["text-rendering", ["auto", "optimizespeed", "optimizelegibility", "geometricprecision"]],
    ["accent-color", ["auto", "currentcolor"]],
    ["alignment-baseline", [
      "auto", "baseline", "alphabetic", "ideographic", "middle", "central", "mathematical", "before-edge",
      "text-before-edge", "after-edge", "text-after-edge", "hanging",
    ]],
    ["align-self", [
      "auto", "normal", "stretch", "baseline", "center", "start", "end", "flow-start", "flow-end", "self-start",
      "self-end", "flex-start", "flex-end", "anchor-center",
    ]],
    ["anchor-name", ["none"]],
    ["anchor-scope", ["none", "all"]],
    ["aspect-ratio", ["auto"]],
    ["backdrop-filter", ["none"]],
    ["backface-visibility", ["visible", "hidden"]],
    ["background-attachment", ["scroll", "fixed", "local"]],
    ["background-blend-mode", [
      "normal", "multiply", "screen", "overlay", "darken", "lighten", "color-dodge", "color-burn", "hard-light",
      "soft-light", "difference", "exclusion", "hue", "saturation", "color", "luminosity",
    ]],
    ["background-clip", ["border-box", "padding-box", "content-box", "text", "border-area"]],
    ["background-color", ["currentcolor"]],
    ["background-image", ["none"]],
    ["background-origin", ["border-box", "padding-box", "content-box"]],
    ["background-size", ["auto", "cover", "contain"]],
    ["baseline-shift", ["baseline", "sub", "super"]],
    ["baseline-source", ["auto", "first", "last"]],
    ["border-bottom-color", ["currentcolor"]],
    ["border-bottom-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["border-bottom-width", ["thin", "medium", "thick"]],
    ["border-collapse", ["separate", "collapse"]],
    ["border-image-repeat", ["stretch", "repeat", "round", "space"]],
    ["border-image-source", ["none"]],
    ["border-image-width", ["auto"]],
    ["border-left-color", ["currentcolor"]],
    ["border-left-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["border-left-width", ["thin", "medium", "thick"]],
    ["border-right-color", ["currentcolor"]],
    ["border-right-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["border-right-width", ["thin", "medium", "thick"]],
    ["border-top-color", ["currentcolor"]],
    ["border-top-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["border-top-width", ["thin", "medium", "thick"]],
    ["border-shape", ["none"]],
    ["bottom", ["auto"]],
    ["box-decoration-break", ["slice", "clone"]],
    ["box-shadow", ["none"]],
    ["box-sizing", ["content-box", "border-box"]],
    ["break-after", [
      "auto", "avoid", "avoid-column", "avoid-page", "column", "left", "page", "recto", "right", "verso",
    ]],
    ["break-before", [
      "auto", "avoid", "avoid-column", "avoid-page", "column", "left", "page", "recto", "right", "verso",
    ]],
    ["break-inside", ["auto", "avoid", "avoid-column", "avoid-page"]],
    ["buffered-rendering", ["auto", "dynamic", "static"]],
    ["caption-side", ["top", "bottom"]],
    ["caret-animation", ["auto", "manual"]],
    ["caret-color", ["auto", "currentcolor"]],
    ["caret-shape", ["auto", "bar", "block", "underscore"]],
    ["clear", ["none", "left", "right", "both", "inline-start", "inline-end"]],
    ["clip", ["auto"]],
    ["clip-path", [
      "border-box", "padding-box", "content-box", "margin-box", "fill-box", "stroke-box", "view-box", "none",
    ]],
    ["clip-rule", ["nonzero", "evenodd"]],
    ["color-interpolation", ["auto", "srgb", "linearrgb"]],
    ["color-interpolation-filters", ["auto", "srgb", "linearrgb"]],
    ["color-rendering", ["auto", "optimizespeed", "optimizequality"]],
    ["color-scheme", ["normal", "light", "dark"]],
    ["column-fill", ["balance", "auto"]],
    ["contain", ["none", "strict", "content", "size", "layout", "style", "paint", "inline-size"]],
    ["contain-intrinsic-width", ["none"]],
    ["contain-intrinsic-height", ["none"]],
    ["container-name", ["none"]],
    ["container-type", ["normal", "inline-size", "size", "scroll-state", "anchored"]],
    ["content", ["none", "normal", "close-quote", "no-close-quote", "no-open-quote", "open-quote"]],
    ["corner-bottom-left-shape", ["notch", "scoop", "bevel", "round", "squircle", "square"]],
    ["corner-bottom-right-shape", ["notch", "scoop", "bevel", "round", "squircle", "square"]],
    ["corner-top-left-shape", ["notch", "scoop", "bevel", "round", "squircle", "square"]],
    ["corner-top-right-shape", ["notch", "scoop", "bevel", "round", "squircle", "square"]],
    ["counter-increment", ["none"]],
    ["counter-reset", ["none"]],
    ["counter-set", ["none"]],
    ["cursor", [
      "auto", "default", "none", "context-menu", "help", "pointer", "progress", "wait", "cell", "crosshair", "text",
      "vertical-text", "alias", "copy", "move", "no-drop", "not-allowed", "e-resize", "n-resize", "ne-resize",
      "nw-resize", "s-resize", "se-resize", "sw-resize", "w-resize", "ew-resize", "ns-resize", "nesw-resize",
      "nwse-resize", "col-resize", "row-resize", "all-scroll", "zoom-in", "zoom-out", "grab", "grabbing",
    ]],
    ["d", ["none"]],
    ["display", [
      "inline", "block", "list-item", "inline-block", "table", "inline-table", "table-row-group", "table-header-group",
      "table-footer-group", "table-row", "table-column-group", "table-column", "table-cell", "table-caption",
      "-webkit-box", "-webkit-inline-box", "flex", "inline-flex", "grid", "inline-grid", "contents", "flow-root",
      "none", "flow", "math", "ruby", "ruby-text", "grid-lanes", "inline-grid-lanes",
    ]],
    ["dominant-baseline", [
      "auto", "alphabetic", "ideographic", "middle", "central", "mathematical", "hanging", "use-script", "no-change",
      "reset-size", "text-after-edge", "text-before-edge",
    ]],
    ["empty-cells", ["show", "hide"]],
    ["fill", ["none"]],
    ["fill-rule", ["nonzero", "evenodd"]],
    ["filter", ["none"]],
    ["flex-basis", ["auto", "fit-content", "min-content", "max-content", "content"]],
    ["flex-direction", ["row", "row-reverse", "column", "column-reverse"]],
    ["flex-wrap", ["nowrap", "wrap", "wrap-reverse", "balance"]],
    ["float", ["none", "left", "right", "inline-start", "inline-end"]],
    ["flood-color", ["currentcolor"]],
    ["flow-tolerance", ["normal", "infinite"]],
    ["frame-sizing", ["auto", "content-width", "content-height", "content-block-size", "content-inline-size"]],
    ["grid-auto-columns", ["auto", "min-content", "max-content"]],
    ["grid-auto-flow", ["row", "column"]],
    ["grid-auto-rows", ["auto", "min-content", "max-content"]],
    ["grid-column-end", ["auto"]],
    ["grid-column-start", ["auto"]],
    ["grid-lanes-direction", ["normal", "row", "column", "fill-reverse", "track-reverse"]],
    ["grid-lanes-pack", ["normal", "dense"]],
    ["grid-row-end", ["auto"]],
    ["grid-row-start", ["auto"]],
    ["grid-template-areas", ["none"]],
    ["grid-template-columns", ["auto", "none", "min-content", "max-content"]],
    ["hanging-punctuation", ["none", "first", "last", "allow-end"]],
    ["grid-template-rows", ["auto", "none", "min-content", "max-content"]],
    ["height", ["auto", "fit-content", "min-content", "max-content"]],
    ["hyphenate-limit-chars", ["auto"]],
    ["hyphens", ["none", "manual", "auto"]],
    ["image-animation", ["normal", "running", "paused", "stopped"]],
    ["image-rendering", ["auto", "-webkit-optimize-contrast", "pixelated", "crisp-edges"]],
    ["image-orientation", ["none", "from-image"]],
    ["dynamic-range-limit", ["standard", "no-limit", "constrained"]],
    ["initial-letter", ["drop", "normal", "raise"]],
    ["interactivity", ["auto", "inert"]],
    ["interpolate-size", ["numeric-only", "allow-keywords"]],
    ["isolation", ["auto", "isolate"]],
    ["justify-self", [
      "auto", "normal", "stretch", "baseline", "center", "start", "end", "flow-start", "flow-end", "self-start",
      "self-end", "flex-start", "flex-end", "left", "right", "anchor-center",
    ]],
    ["left", ["auto"]],
    ["letter-spacing", ["normal"]],
    ["lighting-color", ["currentcolor"]],
    ["line-height", ["normal"]],
    ["link-parameters", ["none"]],
    ["list-style-image", ["none"]],
    ["list-style-position", ["outside", "inside"]],
    ["list-style-type", ["disc", "circle", "square", "disclosure-open", "disclosure-closed", "decimal", "none"]],
    ["margin-bottom", ["auto"]],
    ["margin-left", ["auto"]],
    ["margin-right", ["auto"]],
    ["margin-top", ["auto"]],
    ["marker-end", ["none"]],
    ["marker-mid", ["none"]],
    ["marker-start", ["none"]],
    ["mask-type", ["luminance", "alpha"]],
    ["math-shift", ["normal", "compact"]],
    ["math-style", ["normal", "compact"]],
    ["max-content-sizing", ["auto", "shrink-to-fit"]],
    ["max-height", ["none"]],
    ["max-width", ["none"]],
    ["min-height", ["auto", "min-content", "max-content", "fit-content", "stretch"]],
    ["min-width", ["auto", "min-content", "max-content", "fit-content", "stretch"]],
    ["mix-blend-mode", [
      "normal", "multiply", "screen", "overlay", "darken", "lighten", "color-dodge", "color-burn", "hard-light",
      "soft-light", "difference", "exclusion", "hue", "saturation", "color", "luminosity", "plus-lighter",
    ]],
    ["object-fit", ["fill", "contain", "cover", "none", "scale-down"]],
    ["object-view-box", ["none"]],
    ["offset-anchor", ["auto"]],
    ["offset-path", ["none"]],
    ["offset-position", ["auto", "normal"]],
    ["offset-rotate", ["auto", "reverse"]],
    ["origin-trial-test-property", ["normal", "none"]],
    ["outline-color", ["currentcolor"]],
    ["outline-style", ["none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double"]],
    ["outline-width", ["thin", "medium", "thick"]],
    ["overflow-anchor", ["visible", "none", "auto"]],
    ["overflow-wrap", ["normal", "break-word", "anywhere"]],
    ["overflow-clip-margin", ["border-box", "content-box", "padding-box"]],
    ["overflow-x", ["visible", "hidden", "scroll", "auto", "overlay", "clip"]],
    ["overflow-y", ["visible", "hidden", "scroll", "auto", "overlay", "clip"]],
    ["overscroll-container-type", ["none", "auto", "push", "overlay"]],
    ["overscroll-behavior-x", ["auto", "chain", "contain", "none"]],
    ["overscroll-behavior-y", ["auto", "chain", "contain", "none"]],
    ["page", ["auto"]],
    ["page-margin-safety", ["none", "clamp", "add"]],
    ["paint-order", ["normal", "fill", "stroke", "markers"]],
    ["path-length", ["none"]],
    ["perspective", ["none"]],
    ["pointer-events", [
      "none", "auto", "stroke", "fill", "painted", "visible", "visiblestroke", "visiblefill", "visiblepainted",
      "bounding-box", "all",
    ]],
    ["position", ["static", "relative", "absolute", "fixed", "sticky"]],
    ["position-anchor", ["auto", "none", "normal"]],
    ["position-try-fallbacks", ["none", "flip-block", "flip-inline", "flip-start", "flip-x", "flip-y"]],
    ["position-try-order", ["normal", "most-width", "most-height", "most-block-size", "most-inline-size"]],
    ["position-visibility", ["always", "anchor-valid", "anchor-visible", "anchors-visible", "no-overflow"]],
    ["print-color-adjust", ["economy", "exact"]],
    ["quotes", ["auto", "none"]],
    ["content-visibility", ["visible", "auto", "hidden"]],
    ["reading-flow", ["normal", "flex-visual", "flex-flow", "grid-rows", "grid-columns", "grid-order", "source-order"]],
    ["resize", ["none", "both", "horizontal", "vertical", "block", "inline"]],
    ["right", ["auto"]],
    ["rx", ["auto"]],
    ["ry", ["auto"]],
    ["scroll-axis-lock", ["auto", "none"]],
    ["scroll-target-group", ["none", "auto"]],
    ["scroll-marker-group", ["none", "after", "before"]],
    ["scrollbar-color", ["auto"]],
    ["scrollbar-gutter", ["auto", "stable", "both-edges"]],
    ["scrollbar-width", ["auto", "thin", "none"]],
    ["scroll-behavior", ["auto", "smooth"]],
    ["scroll-initial-target", ["none", "nearest"]],
    ["scroll-padding-block-end", ["auto"]],
    ["scroll-padding-block-start", ["auto"]],
    ["scroll-padding-bottom", ["auto"]],
    ["scroll-padding-inline-end", ["auto"]],
    ["scroll-padding-inline-start", ["auto"]],
    ["scroll-padding-left", ["auto"]],
    ["scroll-padding-right", ["auto"]],
    ["scroll-padding-top", ["auto"]],
    ["scroll-snap-align", ["none", "start", "end", "center"]],
    ["scroll-snap-stop", ["normal", "always", "before"]],
    ["scroll-snap-type", ["none", "x", "y", "block", "inline", "both", "mandatory", "proximity", "pair"]],
    ["scroll-timeline-name", ["none"]],
    ["shape-outside", ["none"]],
    ["shape-rendering", ["auto", "optimizespeed", "crispedges", "geometricprecision"]],
    ["size", ["auto", "portrait", "landscape"]],
    ["speak", ["none", "normal", "spell-out", "digits", "literal-punctuation", "no-punctuation"]],
    ["stop-color", ["currentcolor"]],
    ["stroke", ["none", "context-stroke"]],
    ["stroke-dasharray", ["none"]],
    ["stroke-linecap", ["butt", "round", "square"]],
    ["stroke-linejoin", ["miter", "bevel", "round"]],
    ["table-layout", ["auto", "fixed"]],
    ["text-align", [
      "left", "right", "center", "justify", "-webkit-left", "-webkit-right", "-webkit-center", "start", "end",
      "match-parent",
    ]],
    ["text-align-last", ["auto", "start", "end", "left", "right", "center", "justify", "match-parent"]],
    ["text-anchor", ["start", "middle", "end"]],
    ["text-autospace", ["no-autospace", "normal"]],
    ["text-box-edge", ["auto", "text", "cap", "ex"]],
    ["text-box-trim", ["none", "trim-start", "trim-end", "trim-both"]],
    ["text-combine-upright", ["none", "all"]],
    ["text-decoration-color", ["currentcolor"]],
    ["text-decoration-line", [
      "none", "underline", "overline", "line-through", "blink", "spelling-error", "grammar-error",
    ]],
    ["text-decoration-inset", ["auto"]],
    ["text-decoration-skip-ink", ["none", "auto", "all"]],
    ["text-decoration-skip-spaces", ["none", "start", "end", "all"]],
    ["text-decoration-style", ["solid", "double", "dotted", "dashed", "wavy"]],
    ["text-decoration-thickness", ["auto", "from-font"]],
    ["text-justify", ["auto", "none", "inter-word", "inter-character"]],
    ["text-overflow", ["clip", "ellipsis"]],
    ["text-shadow", ["none"]],
    ["text-size-adjust", ["none", "auto"]],
    ["text-spacing-trim", ["normal", "space-all", "space-first", "trim-start"]],
    ["text-transform", ["none", "capitalize", "uppercase", "lowercase", "full-width", "full-size-kana", "math-auto"]],
    ["text-underline-offset", ["auto"]],
    ["text-underline-position", ["auto", "from-font", "under", "left", "right"]],
    ["timeline-scope", ["none", "all"]],
    ["top", ["auto"]],
    ["overlay", ["none", "auto"]],
    ["touch-action", [
      "auto", "none", "pan-x", "pan-left", "pan-right", "pan-y", "pan-up", "pan-down", "pinch-zoom", "manipulation",
    ]],
    ["transform", ["none"]],
    ["transform-box", ["content-box", "border-box", "fill-box", "stroke-box", "view-box"]],
    ["transform-style", ["flat", "preserve-3d"]],
    ["translate", ["none"]],
    ["rotate", ["none"]],
    ["scale", ["none"]],
    ["unicode-bidi", ["normal", "embed", "bidi-override", "isolate", "plaintext", "isolate-override"]],
    ["vector-effect", ["none", "non-scaling-stroke"]],
    ["vertical-align", ["baseline", "sub", "super", "text-top", "text-bottom", "middle"]],
    ["view-timeline-inset", ["auto"]],
    ["view-timeline-name", ["none"]],
    ["view-transition-class", ["none"]],
    ["view-transition-group", ["normal", "contain", "nearest"]],
    ["view-transition-name", ["none", "auto"]],
    ["view-transition-scope", ["none", "all"]],
    ["visibility", ["visible", "hidden", "collapse"]],
    ["appearance", [
      "auto", "none", "checkbox", "radio", "button", "listbox", "menulist", "menulist-button", "meter", "progress-bar",
      "searchfield", "textfield", "textarea", "base-select",
    ]],
    ["window-drag", ["none", "move", "no-drag"]],
    ["-webkit-box-align", ["stretch", "start", "center", "end", "baseline"]],
    ["-webkit-box-decoration-break", ["slice", "clone"]],
    ["-webkit-box-direction", ["normal", "reverse"]],
    ["-webkit-box-orient", ["horizontal", "vertical"]],
    ["-webkit-box-pack", ["start", "center", "end", "justify"]],
    ["column-count", ["auto"]],
    ["column-gap", ["normal"]],
    ["row-gap", ["normal"]],
    ["rule-overlap", ["row-over-column", "column-over-row"]],
    ["column-rule-break", ["none", "normal", "intersection"]],
    ["row-rule-break", ["none", "normal", "intersection"]],
    ["column-rule-inset-cap-end", ["overlap-join"]],
    ["row-rule-inset-cap-end", ["overlap-join"]],
    ["column-rule-inset-cap-start", ["overlap-join"]],
    ["row-rule-inset-cap-start", ["overlap-join"]],
    ["column-rule-inset-junction-end", ["overlap-join"]],
    ["row-rule-inset-junction-end", ["overlap-join"]],
    ["column-rule-inset-junction-start", ["overlap-join"]],
    ["row-rule-inset-junction-start", ["overlap-join"]],
    ["column-rule-color", ["currentcolor"]],
    ["row-rule-color", ["currentcolor"]],
    ["column-rule-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["row-rule-style", ["none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double"]],
    ["column-rule-visibility-items", ["all", "normal", "around", "between"]],
    ["row-rule-visibility-items", ["all", "normal", "around", "between"]],
    ["column-rule-width", ["thin", "medium", "thick"]],
    ["row-rule-width", ["thin", "medium", "thick"]],
    ["column-span", ["none", "all"]],
    ["column-width", ["auto"]],
    ["column-height", ["auto"]],
    ["column-wrap", ["auto", "nowrap", "wrap"]],
    ["hyphenate-character", ["auto"]],
    ["-webkit-line-break", ["auto", "loose", "normal", "strict", "after-white-space"]],
    ["line-break", ["auto", "loose", "normal", "strict", "anywhere", "after-white-space"]],
    ["continue", ["normal", "collapse", "-webkit-legacy"]],
    ["max-lines", ["auto"]],
    ["block-ellipsis", ["ellipsis", "no-ellipsis"]],
    ["line-clamp", ["none", "auto", "ellipsis", "no-ellipsis", "-webkit-legacy"]],
    ["-webkit-line-clamp", ["none"]],
    ["-webkit-mask-box-image-repeat", ["repeat", "stretch", "space", "round"]],
    ["-webkit-mask-box-image-source", ["none"]],
    ["-webkit-mask-box-image-width", ["auto"]],
    ["mask-mode", ["alpha", "luminance", "match-source"]],
    ["mask-composite", ["add", "subtract", "intersect", "exclude"]],
    ["mask-image", ["none"]],
    ["mask-size", ["auto", "contain", "cover"]],
    ["-webkit-rtl-ordering", ["logical", "visual"]],
    ["ruby-align", ["space-around", "start", "center", "space-between"]],
    ["ruby-overhang", ["auto", "none", "spaces"]],
    ["-webkit-ruby-position", ["before", "after"]],
    ["ruby-position", ["over", "under"]],
    ["-webkit-text-combine", ["none", "horizontal"]],
    ["text-emphasis-color", ["currentcolor"]],
    ["text-fit", ["none", "shrink", "grow"]],
    ["-webkit-text-security", ["none", "disc", "circle", "square"]],
    ["-webkit-user-drag", ["auto", "none", "element"]],
    ["-webkit-user-modify", ["read-only", "read-write", "read-write-plaintext-only"]],
    ["user-select", ["auto", "none", "text", "all", "contain"]],
    ["white-space-collapse", ["collapse", "preserve", "preserve-breaks", "break-spaces"]],
    ["text-wrap-mode", ["wrap", "nowrap"]],
    ["text-wrap-style", ["auto", "balance", "pretty", "stable"]],
    ["width", ["auto", "fit-content", "min-content", "max-content"]],
    ["will-change", ["auto"]],
    ["word-break", ["normal", "break-all", "keep-all", "break-word", "auto-phrase"]],
    ["word-spacing", ["normal"]],
    ["z-index", ["auto"]],
    ["inline-size", ["auto"]],
    ["block-size", ["auto"]],
    ["min-inline-size", ["auto", "min-content", "max-content", "fit-content", "stretch"]],
    ["min-block-size", ["auto", "min-content", "max-content", "fit-content", "stretch"]],
    ["max-inline-size", ["none"]],
    ["max-block-size", ["none"]],
    ["margin-inline-start", ["auto"]],
    ["margin-inline-end", ["auto"]],
    ["margin-block-start", ["auto"]],
    ["margin-block-end", ["auto"]],
    ["border-inline-start-width", ["medium", "thick", "thin"]],
    ["border-inline-start-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["border-inline-start-color", ["currentcolor"]],
    ["border-inline-end-width", ["medium", "thick", "thin"]],
    ["border-inline-end-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["border-inline-end-color", ["currentcolor"]],
    ["border-block-start-width", ["medium", "thick", "thin"]],
    ["border-block-start-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["border-block-start-color", ["currentcolor"]],
    ["border-block-end-width", ["medium", "thick", "thin"]],
    ["border-block-end-style", [
      "none", "hidden", "inset", "groove", "outset", "ridge", "dotted", "dashed", "solid", "double",
    ]],
    ["border-block-end-color", ["currentcolor"]],
    ["inset-inline-start", ["auto"]],
    ["inset-inline-end", ["auto"]],
    ["inset-block-start", ["auto"]],
    ["inset-block-end", ["auto"]],
    ["-webkit-text-decorations-in-effect", [
      "none", "blink", "line-through", "overline", "underline", "spelling-error", "grammar-error",
    ]],
    ["position-area", [
      "none", "top", "bottom", "center", "left", "right", "x-start", "x-end", "y-start", "y-end", "start", "end",
      "self-start", "self-end", "span-all", "span-left", "span-right", "span-x-start", "span-x-end", "self-x-start",
      "self-x-end", "span-self-x-start", "span-self-x-end", "span-top", "span-bottom", "span-y-start", "span-y-end",
      "self-y-start", "self-y-end", "span-self-y-start", "span-self-y-end", "block-start", "block-end",
      "span-block-start", "span-block-end", "inline-start", "inline-end", "span-inline-start", "span-inline-end",
      "self-block-start", "self-block-end", "span-self-block-start", "span-self-block-end", "self-inline-start",
      "self-inline-end", "span-self-inline-start", "span-self-inline-end", "span-start", "span-end", "span-self-start",
      "span-self-end",
    ]],
    ["border-image", ["none", "repeat", "stretch", "space", "round"]],
    ["border-style", ["none"]],
    ["contain-intrinsic-inline-size", ["none"]],
    ["contain-intrinsic-block-size", ["none"]],
    ["corner-top-left", ["normal"]],
    ["corner-top-right", ["normal"]],
    ["corner-bottom-left", ["normal"]],
    ["corner-bottom-right", ["normal"]],
    ["corner-start-start", ["normal"]],
    ["corner-start-end", ["normal"]],
    ["corner-end-start", ["normal"]],
    ["corner-end-end", ["normal"]],
    ["corner-top", ["normal"]],
    ["corner-right", ["normal"]],
    ["corner-bottom", ["normal"]],
    ["corner-left", ["normal"]],
    ["corner-block-start", ["normal"]],
    ["corner-block-end", ["normal"]],
    ["corner-inline-start", ["normal"]],
    ["corner-inline-end", ["normal"]],
    ["corner", ["normal"]],
    ["outline", [
      "auto", "none", "inset", "groove", "ridge", "outset", "dotted", "dashed", "solid", "double", "medium", "thick",
      "thin",
    ]],
    ["overscroll-behavior", ["auto", "none", "contain"]],
    ["page-break-before", ["auto", "left", "right", "always", "avoid"]],
  ];

  // A declaration with each unit of Blink's css_primitive_value_units.json5 of
  // Chrome 157, in its order, in a property that takes a value of its kind. No
  // property takes a frequency, and Blink keeps __qem to itself.
  const CSS_UNITS = [
    ["width", "1em"], ["width", "1ex"], ["width", "1px"], ["width", "1cm"], ["width", "1mm"], ["width", "1q"],
    ["width", "1in"], ["width", "1pt"], ["width", "1pc"], ["rotate", "1deg"], ["rotate", "1rad"], ["rotate", "1grad"],
    ["transition-duration", "1ms"], ["transition-duration", "1s"], ["background-image", "image-set(\"data:,\" 1dpi)"],
    ["background-image", "image-set(\"data:,\" 1dpcm)"], ["background-image", "image-set(\"data:,\" 1dppx)"],
    ["background-image", "image-set(\"data:,\" 1x)"], ["width", "1vw"], ["width", "1vh"], ["width", "1vi"],
    ["width", "1vb"], ["width", "1vmin"], ["width", "1vmax"], ["width", "1svw"], ["width", "1svh"], ["width", "1svi"],
    ["width", "1svb"], ["width", "1svmin"], ["width", "1svmax"], ["width", "1lvw"], ["width", "1lvh"],
    ["width", "1lvi"], ["width", "1lvb"], ["width", "1lvmin"], ["width", "1lvmax"], ["width", "1dvw"],
    ["width", "1dvh"], ["width", "1dvi"], ["width", "1dvb"], ["width", "1dvmin"], ["width", "1dvmax"],
    ["width", "1cqw"], ["width", "1cqh"], ["width", "1cqi"], ["width", "1cqb"], ["width", "1cqmin"],
    ["width", "1cqmax"], ["width", "1rem"], ["width", "1rex"], ["width", "1rch"], ["width", "1ric"],
    ["grid-template-columns", "1fr"], ["rotate", "1turn"], ["width", "1ch"], ["width", "1ic"], ["width", "1lh"],
    ["width", "1rlh"], ["width", "1cap"], ["width", "1rcap"],
  ];

  // The properties of css_properties.json5 of Chrome 157 whose value that
  // getComputedStyle() gives layout decides, layout_dependent there.
  const LAYOUT_DEPENDENT = [
    "bottom", "grid-template-columns", "grid-template-rows", "height", "left", "margin-bottom", "margin-left",
    "margin-right", "margin-top", "padding-bottom", "padding-left", "padding-right", "padding-top",
    "perspective-origin", "right", "top", "transform", "transform-origin", "translate", "width", "inline-size",
    "block-size", "margin-inline-start", "margin-inline-end", "margin-block-start", "margin-block-end",
    "padding-inline-start", "padding-inline-end", "padding-block-start", "padding-block-end", "inset-inline-start",
    "inset-inline-end", "inset-block-start", "inset-block-end", "grid", "grid-lanes", "grid-template", "inset",
    "inset-block", "inset-inline", "margin", "margin-block", "margin-inline", "padding",
  ];

  const setTimer = typeof setTimeout === "function" ? setTimeout : null;
  const clearTimer = typeof clearTimeout === "function" ? clearTimeout : null;

  // Arrays of the probe's own, filled without Array.prototype.push.
  const append = (list, item) => {
    list[list.length] = item;
  };

  const describeError = (error) => {
    try {
      if (error !== null && (typeof error === "object" || typeof error === "function")) {
        return apply(errorToString, error, []);
      }
      return `${error}`;
    } catch {
      return "unprintable";
    }
  };

  const isPromise = (value) => {
    try {
      return value !== null && typeof value === "object" && apply(isPrototypeOf, PromisePrototype, [value]);
    } catch {
      return false;
    }
  };

  // Keeps a promise that the page gives from being reported as rejected with
  // no handler, which a page could tell.
  const ignore = () => {};
  const handle = (promise) => {
    try {
      apply(then, promise, [ignore, ignore]);
    } catch {}
  };

  const tagOf = (object) => {
    try {
      const tag = apply(objectToString, object, []);
      return tag.slice(8, tag.length - 1);
    } catch (error) {
      return ["throws", describeError(error)];
    }
  };

  const isIdentifierStart = (code) =>
    (code >= 65 && code <= 90) || (code >= 97 && code <= 122) || code === 36 || code === 95;
  const isIdentifier = (key) => {
    if (key.length === 0 || !isIdentifierStart(key.charCodeAt(0))) {
      return false;
    }
    for (let index = 1; index < key.length; index++) {
      const code = key.charCodeAt(index);
      if (!isIdentifierStart(code) && !(code >= 48 && code <= 57)) {
        return false;
      }
    }
    return true;
  };

  const symbolName = (symbol) => {
    const description = symbol.description;
    if (typeof description !== "string") {
      return "@@";
    }
    return description.startsWith("Symbol.") ? `@@${description.slice(7)}` : `@@${description}`;
  };
  const keyName = (key) => (typeof key === "symbol" ? symbolName(key) : key);

  const ROOT = "globalThis";
  const childPath = (path, key) => {
    if (typeof key === "symbol") {
      return `${path}[${symbolName(key)}]`;
    }
    if (isIdentifier(key)) {
      return path === ROOT ? key : `${path}.${key}`;
    }
    return `${path}[${stringify(key)}]`;
  };

  const flagsOf = (descriptor) =>
    ("value" in descriptor ? (descriptor.writable ? "w" : "-") : "") +
    (descriptor.enumerable ? "e" : "-") +
    (descriptor.configurable ? "c" : "-");

  const sourceIfUnusual = (fn, name) => {
    let text;
    try {
      text = apply(functionToString, fn, []);
    } catch (error) {
      return ["throws", describeError(error)];
    }
    return text === `function ${name}() { [native code] }` ? null : text.slice(0, MAX_STRING);
  };

  // The name that a function gets from the key it is defined under: the key
  // for a method, "[Symbol.iterator]" for @@iterator, and with `prefix`, "get "
  // or "set ", for an accessor's.
  const nameFromKey = (key, prefix) => {
    if (typeof key !== "symbol") {
      return `${prefix}${key}`;
    }
    const description = key.description;
    return typeof description === "string" ? `${prefix}[${description}]` : prefix.slice(0, -1);
  };

  // A function whose own properties are only `length` and `name`, with their
  // usual attributes, and whose [[Prototype]] is Function.prototype, as almost
  // every method and accessor is, is written where it is found, without its
  // name when that is `expectedName`.
  const plainFunction = (fn, expectedName) => {
    try {
      if (getPrototypeOf(fn) !== FunctionPrototype) {
        return null;
      }
      const keys = ownKeys(fn);
      if (keys.length !== 2 || keys[0] !== "length" || keys[1] !== "name") {
        return null;
      }
      const length = getOwnPropertyDescriptor(fn, "length");
      const name = getOwnPropertyDescriptor(fn, "name");
      for (const descriptor of [length, name]) {
        if (!("value" in descriptor) || descriptor.writable || descriptor.enumerable || !descriptor.configurable) {
          return null;
        }
      }
      const encoded =
        name.value === expectedName ? ["function", length.value] : ["function", name.value, length.value];
      const source = sourceIfUnusual(fn, name.value);
      if (source !== null) {
        append(encoded, source);
      }
      return encoded;
    } catch {
      return null;
    }
  };

  // An object whose own `constructor` has it as its `prototype`.
  const hasOwnConstructor = (object) => {
    try {
      const descriptor = getOwnPropertyDescriptor(object, "constructor");
      if (!descriptor || !("value" in descriptor) || typeof descriptor.value !== "function") {
        return false;
      }
      const prototype = getOwnPropertyDescriptor(descriptor.value, "prototype");
      return !!prototype && prototype.value === object;
    } catch {
      return false;
    }
  };

  // A function whose own `prototype` is not writable: the interface objects
  // and the classes and constructors of the language.
  const isConstructor = (fn) => {
    try {
      const descriptor = getOwnPropertyDescriptor(fn, "prototype");
      return !!descriptor && "value" in descriptor && !descriptor.writable;
    } catch {
      return false;
    }
  };

  // A window has a document, and a worker has none.
  let theDocument = null;
  try {
    theDocument = typeof document === "object" ? document : null;
  } catch {}
  const inAWindow = theDocument !== null;
  let nodeName = null;
  let NodePrototype = null;
  try {
    if (typeof Node === "function") {
      NodePrototype = Node.prototype;
      nodeName = getOwnPropertyDescriptor(NodePrototype, "nodeName").get;
    }
  } catch {}

  const reports = [];
  let observer = null;
  try {
    observer = new ReportingObserver((list) => {
      for (const report of list) {
        append(reports, report);
      }
    }, { buffered: true });
    observer.observe();
  } catch (error) {
    observer = { error: describeError(error) };
  }

  // Step 1: the walk.

  // Whether an object belongs to another realm, such as the window of a
  // frame's parent and all that it holds: the last object on its prototype
  // chain is another realm's Object.prototype. An object with no prototype is
  // taken as this realm's, and so is a window of another origin, which gives
  // none, so that the walk reads the few members that it shows.
  const ofAnotherRealm = (object) => {
    let last = object;
    try {
      for (let next = getPrototypeOf(object); next !== null; next = getPrototypeOf(next)) {
        last = next;
      }
    } catch {
      return false;
    }
    return last !== ObjectPrototype && last !== object;
  };

  const found = new SafeMap();
  const objects = [];
  const queue = [];
  let head = 0;
  let capped = false;

  const reach = (object, path, asPrototype) => {
    const known = apply(mapGet, found, [object]);
    if (known !== undefined) {
      return known.path;
    }
    if (objects.length >= MAX_OBJECTS) {
      capped = true;
      return null;
    }
    let kind = "instance";
    if (typeof object === "function") {
      kind = hasOwnConstructor(object) ? "prototype" : "function";
    } else if (asPrototype || hasOwnConstructor(object)) {
      kind = "prototype";
    }
    const entry = { path, kind };
    apply(mapSet, found, [object, entry]);
    append(objects, entry);
    append(queue, object);
    return path;
  };

  const encode = (value, path, asPrototype, expectedName) => {
    switch (typeof value) {
      case "undefined":
        // document.all is an object whose typeof is "undefined".
        if (value === undefined) {
          return ["undefined"];
        }
        break;
      case "boolean":
        return value;
      case "number":
        return Number.isFinite(value) && !objectIs(value, -0) ? value : ["number", objectIs(value, -0) ? "-0" : `${value}`];
      case "string":
        return value.length > MAX_STRING ? `${value.slice(0, MAX_STRING)}...(${value.length})` : value;
      case "bigint":
        return ["bigint", `${value}`];
      case "symbol":
        return ["symbol", value.toString()];
      default:
        break;
    }
    if (value === null) {
      return null;
    }
    if (apply(mapGet, found, [value]) === undefined && ofAnotherRealm(value)) {
      // A node of another document, such as a frame's element in its
      // parent, which this realm's getter reads, or the window of another
      // frame of the same origin, which the walk does not enter.
      if (nodeName !== null) {
        try {
          return ["node", apply(nodeName, value, [])];
        } catch {}
      }
      return ["foreign", tagOf(value)];
    }
    if (typeof value === "function") {
      const plain = plainFunction(value, expectedName);
      if (plain !== null) {
        return plain;
      }
    } else if (NodePrototype !== null && value !== theDocument && !asPrototype && !hasOwnConstructor(value)) {
      // A node, but not the prototype of one of the DOM's interfaces, such as
      // Element.prototype, which has Node.prototype on its chain too, and
      // whose nodeName getter throws, so it is walked as an object.
      let isNode = false;
      try {
        isNode = apply(isPrototypeOf, NodePrototype, [value]);
      } catch {}
      if (isNode) {
        try {
          return ["node", apply(nodeName, value, [])];
        } catch {}
      }
    }
    const reached = reach(value, path, asPrototype);
    return reached === null ? ["capped"] : ["object", reached];
  };

  // The name of the constructor whose prototype holds a getter, or of the
  // object itself, for SKIPPED_GETTERS.
  const holderName = (holder, depth, entry) => {
    try {
      const descriptor = getOwnPropertyDescriptor(holder, "constructor");
      if (descriptor && "value" in descriptor && typeof descriptor.value === "function") {
        return `${descriptor.value.name}`;
      }
    } catch {}
    return depth === 0 && typeof entry.tag === "string" ? entry.tag : `${tagOf(holder)}`;
  };

  // What each getter on the object, and with `chain` on its prototype chain up
  // to Object.prototype, gives on the object.
  const readGetters = (object, entry, chain) => {
    const seen = new SafeMap();
    const read = [];
    let holder = object;
    for (let depth = 0; holder !== null && holder !== undefined && holder !== ObjectPrototype; depth++) {
      let keys;
      try {
        keys = ownKeys(holder);
      } catch {
        break;
      }
      const name = holderName(holder, depth, entry);
      for (const key of keys) {
        if (apply(mapHas, seen, [key])) {
          continue;
        }
        apply(mapSet, seen, [key, true]);
        let descriptor;
        try {
          descriptor = getOwnPropertyDescriptor(holder, key);
        } catch {
          continue;
        }
        if (!descriptor || !descriptor.get) {
          continue;
        }
        if (apply(mapHas, SKIPPED_GETTERS, [`${name}.${keyName(key)}`])) {
          append(read, [keyName(key), ["skipped"]]);
          continue;
        }
        let value;
        try {
          value = apply(descriptor.get, object, []);
        } catch (error) {
          append(read, [keyName(key), ["throws", describeError(error)]]);
          continue;
        }
        if (isPromise(value)) {
          handle(value);
        }
        append(read, [keyName(key), encode(value, childPath(entry.path, key), false)]);
      }
      if (!chain) {
        break;
      }
      try {
        holder = getPrototypeOf(holder);
      } catch {
        break;
      }
    }
    if (read.length > 0) {
      entry.get = read;
    }
  };

  // [[Prototype]]s wait until the objects that the walk has reached through
  // properties are visited, so that an object's path is a property's where it
  // has one, such as `Function.prototype` rather than `Object.[[Prototype]]`.
  const prototypes = [];

  const visit = (object, entry) => {
    entry.tag = tagOf(object);
    try {
      const proto = getPrototypeOf(object);
      entry.proto = null;
      if (proto !== null) {
        append(prototypes, [entry, proto]);
      }
    } catch (error) {
      entry.proto = ["throws", describeError(error)];
    }
    if (typeof object === "function") {
      let name = null;
      let length = null;
      try {
        const nameDescriptor = getOwnPropertyDescriptor(object, "name");
        if (nameDescriptor && "value" in nameDescriptor) {
          name = nameDescriptor.value;
        }
        const lengthDescriptor = getOwnPropertyDescriptor(object, "length");
        if (lengthDescriptor && "value" in lengthDescriptor) {
          length = lengthDescriptor.value;
        }
      } catch {}
      entry.function = [encode(name, entry.path, false), encode(length, entry.path, false)];
      const source = sourceIfUnusual(object, name);
      if (source !== null) {
        append(entry.function, source);
      }
    }
    const own = [];
    let keys = [];
    try {
      keys = ownKeys(object);
    } catch (error) {
      entry.ownKeys = ["throws", describeError(error)];
    }
    for (const key of keys) {
      const name = keyName(key);
      let descriptor;
      try {
        descriptor = getOwnPropertyDescriptor(object, key);
      } catch (error) {
        append(own, [name, ["throws", describeError(error)]]);
        continue;
      }
      if (!descriptor) {
        continue;
      }
      const path = childPath(entry.path, key);
      if ("value" in descriptor) {
        const asPrototype = key === "prototype" && typeof object === "function";
        append(own, [name, flagsOf(descriptor), encode(descriptor.value, path, asPrototype, nameFromKey(key, ""))]);
      } else {
        append(own, [
          name,
          flagsOf(descriptor),
          descriptor.get ? encode(descriptor.get, `get ${path}`, false, nameFromKey(key, "get ")) : null,
          descriptor.set ? encode(descriptor.set, `set ${path}`, false, nameFromKey(key, "set ")) : null,
        ]);
      }
    }
    entry.own = own;
    if (entry.kind === "instance") {
      readGetters(object, entry, true);
    } else if (entry.kind === "function") {
      readGetters(object, entry, false);
    }
  };

  reach(globalThis, ROOT, false);
  let prototypesHead = 0;
  for (;;) {
    if (head < queue.length) {
      visit(queue[head], objects[head]);
      head++;
    } else if (prototypesHead < prototypes.length) {
      const [entry, proto] = prototypes[prototypesHead];
      prototypesHead++;
      entry.proto = encode(proto, `${entry.path}.[[Prototype]]`, true);
    } else {
      break;
    }
  }

  // Step 2: the checks.

  const outcome = (call) => {
    let value;
    try {
      value = call();
    } catch (error) {
      return ["throws", describeError(error)];
    }
    if (isPromise(value)) {
      const result = ["pending"];
      try {
        apply(then, value, [
          () => {
            result[0] = "fulfils";
          },
          (error) => {
            result[0] = "rejects";
            result[1] = describeError(error);
          },
        ]);
      } catch (error) {
        result[0] = "throws";
        result[1] = describeError(error);
      }
      return result;
    }
    return ["returns", typeof value];
  };

  const isUsual = (result) => result[0] === "throws" && result[1] === USUAL_CHECK;

  // A prototype whose members belong to a kind of object: a constructor's, or
  // one with a @@toStringTag of its own, as every interface's prototype has,
  // also one with no interface object, such as StyleMedia's. Not console's
  // [[Prototype]], an empty object, so that console's own methods, which write
  // whatever their receiver, are not called.
  const ofAKind = (object) => {
    const entry = apply(mapGet, found, [object]);
    if (entry === undefined || entry.kind !== "prototype") {
      return false;
    }
    if (entry.ofAKind === true || hasOwnConstructor(object)) {
      return true;
    }
    try {
      const tag = getOwnPropertyDescriptor(object, toStringTag);
      return !!tag && typeof tag.value === "string";
    } catch {
      return false;
    }
  };

  for (let index = 0; index < queue.length; index++) {
    const object = queue[index];
    const entry = objects[index];
    if (entry.kind === "function") {
      if (isConstructor(object)) {
        entry.new = apply(mapHas, SKIPPED_CONSTRUCTORS, [entry.path]) ? ["skipped"] : outcome(() => object());
        const prototype = getOwnPropertyDescriptor(object, "prototype").value;
        const prototypeEntry = apply(mapGet, found, [prototype]);
        if (prototypeEntry !== undefined) {
          prototypeEntry.ofAKind = true;
        }
      }
    }
  }

  for (let index = 0; index < queue.length; index++) {
    const object = queue[index];
    const entry = objects[index];
    let checked = entry.kind === "prototype" && ofAKind(object);
    if (entry.kind === "instance") {
      try {
        const proto = getPrototypeOf(object);
        checked = proto !== null && proto !== ObjectPrototype && ofAKind(proto);
      } catch {}
    }
    if (!checked) {
      continue;
    }
    const calls = [];
    let keys = [];
    try {
      keys = ownKeys(object);
    } catch {}
    for (const key of keys) {
      let descriptor;
      try {
        descriptor = getOwnPropertyDescriptor(object, key);
      } catch {
        continue;
      }
      if (!descriptor) {
        continue;
      }
      const name = keyName(key);
      if ("value" in descriptor) {
        const fn = descriptor.value;
        if (typeof fn !== "function" || key === "constructor" || isConstructor(fn)) {
          continue;
        }
        const result = outcome(() => apply(fn, {}, []));
        if (!isUsual(result)) {
          append(calls, [name, result]);
        }
        continue;
      }
      if (descriptor.get) {
        const result = outcome(() => apply(descriptor.get, {}, []));
        if (!isUsual(result)) {
          append(calls, [`get ${name}`, result]);
        }
      }
      if (descriptor.set) {
        const result = outcome(() => apply(descriptor.set, {}, [undefined]));
        if (!isUsual(result)) {
          append(calls, [`set ${name}`, result]);
        }
      }
    }
    if (calls.length > 0) {
      entry.calls = calls;
    }
  }
  for (const entry of objects) {
    delete entry.ofAKind;
  }

  // The promises of the checks settle in the microtasks that their handlers
  // queued, which run before these turns end.
  for (let turn = 0; turn < MICROTASK_TURNS; turn++) {
    await undefined;
  }

  // Step 3: the values that the Persona and the Machine decide.

  const plain = (value, depth) => {
    if (value === undefined) {
      return ["undefined"];
    }
    if (value === null || typeof value === "boolean") {
      return value;
    }
    if (typeof value === "number") {
      return Number.isFinite(value) && !objectIs(value, -0) ? value : ["number", objectIs(value, -0) ? "-0" : `${value}`];
    }
    if (typeof value === "string") {
      return value.length > MAX_STRING ? `${value.slice(0, MAX_STRING)}...(${value.length})` : value;
    }
    if (typeof value === "bigint" || typeof value === "symbol") {
      return [typeof value, value.toString()];
    }
    if (typeof value === "function") {
      return ["function", `${value.name}`];
    }
    if (depth > 8) {
      return ["deep"];
    }
    if (isArray(value)) {
      const items = [];
      for (let index = 0; index < value.length; index++) {
        append(items, plain(value[index], depth + 1));
      }
      return items;
    }
    const result = {};
    for (const key of ownKeys(value)) {
      const descriptor = getOwnPropertyDescriptor(value, key);
      if (typeof key === "string" && descriptor.enumerable && "value" in descriptor) {
        result[key] = plain(descriptor.value, depth + 1);
      }
    }
    return result;
  };

  const check = (compute) => {
    try {
      return { value: plain(compute(), 0) };
    } catch (error) {
      return { throws: describeError(error) };
    }
  };

  // What a promise that a call gives settles with, within the time limit, and
  // what `pick` takes from its value.
  const settle = async (call, pick = (value) => value) => {
    let promise;
    try {
      promise = call();
    } catch (error) {
      return { throws: describeError(error) };
    }
    if (!isPromise(promise)) {
      return { value: plain(promise, 0), promise: false };
    }
    let timer = null;
    const result = await new Promise((resolve) => {
      apply(then, promise, [
        (value) => {
          try {
            resolve({ value: plain(pick(value), 0) });
          } catch (error) {
            resolve({ throws: describeError(error) });
          }
        },
        (error) => resolve({ rejects: describeError(error) }),
      ]);
      if (setTimer !== null) {
        timer = apply(setTimer, globalThis, [() => resolve({ timeout: true }), TIME_LIMIT_MS]);
      }
    });
    if (timer !== null && clearTimer !== null) {
      apply(clearTimer, globalThis, [timer]);
    }
    return result;
  };

  const matches = (query) => matchMedia(query).matches;
  const values = {};

  values["navigator.userAgentData.getHighEntropyValues()"] = await settle(() =>
    navigator.userAgentData.getHighEntropyValues(HIGH_ENTROPY_HINTS),
  );

  // matchMedia() and the permissions policy are a window's: a worker has
  // neither.
  if (inAWindow) {
    values["matchMedia(): the media text of each feature"] = check(() => {
      const result = {};
      for (const feature of MEDIA_FEATURES) {
        result[feature] = matchMedia(`(${feature})`).media;
      }
      return result;
    });
    values["matchMedia(): the keywords that match"] = check(() => {
      const result = {};
      for (const [feature, keywords] of MEDIA_KEYWORDS) {
        const matching = [];
        for (const keyword of keywords) {
          if (matches(`(${feature}: ${keyword})`)) {
            append(matching, keyword);
          }
        }
        result[feature] = matching;
      }
      return result;
    });
    values["matchMedia(): the integers that match"] = check(() => {
      const result = {};
      for (const [feature, largest] of MEDIA_INTEGERS) {
        const matching = [];
        for (let value = 0; value <= largest; value++) {
          if (matches(`(${feature}: ${value})`)) {
            append(matching, value);
          }
        }
        result[feature] = matching;
      }
      return result;
    });
    values["matchMedia(): what agrees with the window and the screen"] = check(() => ({
      "width = innerWidth": matches(`(width: ${innerWidth}px)`),
      "height = innerHeight": matches(`(height: ${innerHeight}px)`),
      "aspect-ratio = innerWidth / innerHeight": matches(`(aspect-ratio: ${innerWidth} / ${innerHeight})`),
      "device-width = screen.width": matches(`(device-width: ${screen.width}px)`),
      "device-height = screen.height": matches(`(device-height: ${screen.height}px)`),
      "device-aspect-ratio = screen.width / screen.height": matches(
        `(device-aspect-ratio: ${screen.width} / ${screen.height})`,
      ),
      "resolution = devicePixelRatio": matches(`(resolution: ${devicePixelRatio}dppx)`),
      "-webkit-device-pixel-ratio = devicePixelRatio": matches(`(-webkit-device-pixel-ratio: ${devicePixelRatio})`),
    }));
  }

  const resolved = (make) => check(() => make().resolvedOptions());
  values["new Intl.DateTimeFormat().resolvedOptions()"] = resolved(() => new Intl.DateTimeFormat());
  values["new Intl.DateTimeFormat(undefined, {hour: \"numeric\"}).resolvedOptions()"] = resolved(
    () => new Intl.DateTimeFormat(undefined, { hour: "numeric" }),
  );
  values["new Intl.NumberFormat().resolvedOptions()"] = resolved(() => new Intl.NumberFormat());
  values["new Intl.Collator().resolvedOptions()"] = resolved(() => new Intl.Collator());
  values["new Intl.PluralRules().resolvedOptions()"] = resolved(() => new Intl.PluralRules());
  values["new Intl.RelativeTimeFormat().resolvedOptions()"] = resolved(() => new Intl.RelativeTimeFormat());
  values["new Intl.ListFormat().resolvedOptions()"] = resolved(() => new Intl.ListFormat());
  values["new Intl.Segmenter().resolvedOptions()"] = resolved(() => new Intl.Segmenter());
  values["new Intl.DisplayNames(undefined, {type: \"region\"}).resolvedOptions()"] = resolved(
    () => new Intl.DisplayNames(undefined, { type: "region" }),
  );
  values["new Intl.DurationFormat().resolvedOptions()"] = resolved(() => new Intl.DurationFormat());
  values["Intl.supportedValuesOf(): how many of each"] = check(() => {
    const result = {};
    for (const key of ["calendar", "collation", "currency", "numberingSystem", "timeZone", "unit"]) {
      result[key] = Intl.supportedValuesOf(key).length;
    }
    return result;
  });

  values["Date: getTimezoneOffset() at noon UTC on the first of each month"] = check(() => {
    const offsets = [];
    for (let month = 0; month < 12; month++) {
      append(offsets, new Date(Date.UTC(YEAR, month, 1, 12)).getTimezoneOffset());
    }
    return offsets;
  });
  values["Date: the strings of a winter day and a summer day"] = check(() => {
    const result = {};
    for (const [name, time] of [["winter", WINTER_DAY], ["summer", SUMMER_DAY]]) {
      const date = new Date(time);
      result[name] = {
        toString: date.toString(),
        toTimeString: date.toTimeString(),
        toLocaleString: date.toLocaleString(),
        toLocaleDateString: date.toLocaleDateString(),
        toLocaleTimeString: date.toLocaleTimeString(),
        "timeZoneName long": new Intl.DateTimeFormat(undefined, { timeZoneName: "long" }).format(date),
      };
    }
    return result;
  });
  values["Number: toLocaleString() of 1234567.891"] = check(() => (1234567.891).toLocaleString());

  let permissions = null;
  try {
    permissions = navigator.permissions;
  } catch (error) {
    values["navigator.permissions.query(): the state of each"] = { throws: describeError(error) };
  }
  if (permissions !== null) {
    const states = {};
    for (const name of PERMISSIONS) {
      states[name] = await settle(
        () => permissions.query({ name }),
        (status) => status.state,
      );
    }
    values["navigator.permissions.query(): the state of each"] = { value: states };
  }
  if (inAWindow) {
    values["document.featurePolicy.allowedFeatures()"] = check(() => document.featurePolicy.allowedFeatures());
    values["document.featurePolicy.features()"] = check(() => document.featurePolicy.features());
  }

  // Step 4: style and text, which a window has and a worker has not. Each part
  // works in elements of its own, which it takes away again: the elements
  // whose style it reads are in a subtree that is not rendered, so that their
  // values are computed and not laid out, and its runs of text are each on a
  // line of their own, so that no value follows the window's size. It measures
  // the runs at sizes in device pixels and gives their widths in device pixels,
  // so that no width follows the scale.

  if (inAWindow) {
    const STYLE = "getComputedStyle(): ";
    const SUPPORTS = "CSS.supports(): ";
    const TEXT = "text: ";
    const host = theDocument.body !== null ? theDocument.body : theDocument.documentElement;

    const asSet = (names) => {
      const set = new SafeMap();
      for (const name of names) {
        apply(mapSet, set, [name, true]);
      }
      return set;
    };

    let properties = [];
    values[`${STYLE}the properties in order`] = check(() => {
      const style = getComputedStyle(theDocument.documentElement);
      const names = [];
      for (let index = 0; index < style.length; index++) {
        append(names, style.item(index));
      }
      properties = names;
      return names;
    });

    // What getComputedStyle() gives of each property of its list on an
    // element, but those of `left_out`.
    const computed = (element, leftOut) => {
      const style = getComputedStyle(element);
      const result = {};
      for (const name of properties) {
        if (leftOut === null || !apply(mapHas, leftOut, [name])) {
          result[name] = style.getPropertyValue(name);
        }
      }
      return result;
    };
    const differing = (style, from) => {
      const result = {};
      for (const name of ownKeys(style)) {
        if (style[name] !== from[name]) {
          result[name] = style[name];
        }
      }
      return result;
    };

    // The document's own root and body are laid out, so what layout decides of
    // them is left out.
    const layoutDependent = asSet(LAYOUT_DEPENDENT);
    let root = null;
    values[`${STYLE}the root, but what layout decides`] = check(() => {
      root = computed(theDocument.documentElement, layoutDependent);
      return root;
    });
    values[`${STYLE}the body, where it differs from the root, but what layout decides`] = check(() =>
      differing(computed(theDocument.body, layoutDependent), root),
    );

    const notRendered = theDocument.createElement("div");
    try {
      notRendered.setAttribute("style", "display: none");
      host.appendChild(notRendered);
      let base = null;
      for (let index = 0; index < ELEMENTS.length; index++) {
        const [label, markup, selector] = ELEMENTS[index];
        const key =
          index === 0
            ? `${STYLE}<${label}>, where nothing is rendered`
            : `${STYLE}<${label}>, where it differs from <${ELEMENTS[0][0]}>`;
        values[key] = check(() => {
          const wrapper = theDocument.createElement("div");
          wrapper.innerHTML = markup;
          notRendered.appendChild(wrapper);
          const style = computed(wrapper.querySelector(selector), null);
          if (index === 0) {
            base = style;
            return style;
          }
          return differing(style, base);
        });
      }
    } finally {
      notRendered.remove();
    }

    values[`${SUPPORTS}the properties of Blink's list that it does not take with "inherit"`] = check(() => {
      const result = [];
      for (const name of CSS_PROPERTIES) {
        if (!CSS.supports(name, "inherit")) {
          append(result, name);
        }
      }
      return result;
    });
    values[`${SUPPORTS}the keywords of Blink's list that it does not take for their property`] = check(() => {
      const result = {};
      for (const [name, keywords] of CSS_KEYWORDS) {
        const refused = [];
        for (const keyword of keywords) {
          if (!CSS.supports(name, keyword)) {
            append(refused, keyword);
          }
        }
        if (refused.length > 0) {
          result[name] = refused;
        }
      }
      return result;
    });
    values[`${SUPPORTS}the declarations with Blink's units that it does not take`] = check(() => {
      const result = [];
      for (const [name, value] of CSS_UNITS) {
        if (!CSS.supports(name, value)) {
          append(result, `${name}: ${value}`);
        }
      }
      return result;
    });

    // The family as CSS writes it: a generic family as it is, any other name
    // in quotes.
    const generic = asSet(GENERIC_FAMILIES);
    const cssFamily = (family) => (apply(mapHas, generic, [family]) ? family : `"${family}"`);
    const keyOfFamily = (family) => (family === null ? "the default family" : cssFamily(family));

    values[`${TEXT}the runs, at ${TEXT_SIZES[0]} and ${TEXT_SIZES[1]} device pixels`] = check(() => TEXTS);
    const families = [...GENERIC_FAMILIES, ...WINDOWS_FAMILIES, ...OTHER_FAMILIES];
    const runs = theDocument.createElement("div");
    try {
      runs.setAttribute("lang", "en");
      runs.setAttribute("style", "position: absolute; left: 0; top: 0; visibility: hidden; white-space: pre");
      host.appendChild(runs);
      const ratio = devicePixelRatio;
      // Each family's runs, at each size in turn.
      const spans = [];
      for (const family of families) {
        const own = [];
        for (const size of TEXT_SIZES) {
          for (const text of TEXTS) {
            const line = theDocument.createElement("div");
            const span = theDocument.createElement("span");
            const font = `font-size: ${(size + TEXT_SIZE_MARGIN) / ratio}px`;
            span.setAttribute("style", family === null ? font : `font-family: ${cssFamily(family)}; ${font}`);
            span.textContent = text;
            line.appendChild(span);
            runs.appendChild(line);
            append(own, span);
          }
        }
        append(spans, own);
      }
      // Read once all the runs are in, so that they are laid out once.
      for (let index = 0; index < families.length; index++) {
        values[`${TEXT}the widths in device pixels in ${keyOfFamily(families[index])}`] = check(() => {
          const widths = {};
          let run = 0;
          for (const size of TEXT_SIZES) {
            const sized = [];
            for (let count = 0; count < TEXTS.length; count++) {
              const width = spans[index][run].getBoundingClientRect().width * ratio;
              run++;
              append(sized, Math.round(width * 64) / 64);
            }
            widths[`${size}`] = sized;
          }
          return widths;
        });
      }
    } finally {
      runs.remove();
    }

    // Chrome says true for any name of a font until the page adds a FontFace of
    // that name that has not loaded; from then on it says whether the machine
    // has a font of that name.
    values["document.fonts.check(): of each name, alone and with an unloaded FontFace of that name"] = check(() => {
      const fonts = theDocument.fonts;
      const result = {};
      for (const name of [...WINDOWS_FAMILIES, ...OTHER_FAMILIES, ...FEATURE_FAMILIES]) {
        const font = `16px "${name}"`;
        const alone = fonts.check(font);
        const face = new FontFace(name, UNLOADED_FONT_SOURCE);
        fonts.add(face);
        try {
          result[name] = [alone, fonts.check(font)];
        } finally {
          fonts.delete(face);
        }
      }
      return result;
    });
  }

  // Step 5: what the page reported.

  let reported;
  if (observer.error !== undefined) {
    reported = { throws: observer.error };
  } else {
    try {
      for (const report of observer.takeRecords()) {
        append(reports, report);
      }
      observer.disconnect();
    } catch {}
    reported = [];
    for (const report of reports) {
      let id = null;
      try {
        id = report.body ? report.body.id : null;
      } catch {}
      append(reported, [report.type, id === undefined ? null : id]);
    }
  }

  const record = { format: FORMAT, objects };
  if (capped) {
    record.capped = true;
  }
  record.values = values;
  record.reports = reported;
  return stringify(record);
})();
