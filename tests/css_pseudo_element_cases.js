// Element.pseudo() and CSSPseudoElement, which tests/test_page_css_pseudo_element.py runs in the Page program and
// compares with what Chrome 157 gave for the same script, in tests/data/css_pseudo_element_cases.json. Its value is the
// record as JSON: what each case gave, by name.

(() => {
  const cases = {};
  const attempt = (f) => {
    try {
      return f();
    } catch (e) {
      return `threw ${e.name}: ${e.message}`;
    }
  };
  // What a pseudo-element's object is on, from itself up to the element.
  const chainOf = (value) => {
    if (!(value instanceof CSSPseudoElement)) {
      return value === undefined ? "<undefined>" : value;
    }
    const types = [];
    let at = value;
    for (; at instanceof CSSPseudoElement; at = at.parent) {
      types.push(at.type);
    }
    return `${types.join(" of ")} of ${at === value.element ? at.nodeName : "another element than its own"}`;
  };
  const run = (name, f) => {
    cases[name] = attempt(f);
  };
  // What `on.pseudo()` gives for each of the texts. One that gives the object of a text before it names that text.
  const each = (on, texts) => {
    const seen = new Map();
    return Object.fromEntries(texts.map((text) => [text, attempt(() => {
      const value = on.pseudo(text);
      if (seen.has(value)) {
        return `as ${JSON.stringify(seen.get(value))}`;
      }
      if (value) {
        seen.set(value, text);
      }
      return chainOf(value);
    })]));
  };
  const elementOf = (name = "div") => document.body.appendChild(document.createElement(name));
  const OLD = "::view-transition-old(a)";

  run("the interface", () => {
    const before = elementOf().pseudo("::before");
    return [
      String(before),
      Object.getPrototypeOf(before) === CSSPseudoElement.prototype,
      before instanceof EventTarget,
      ["selectorText", "getBoxQuads", "convertPointFromNode", "focus"].filter((name) => name in before),
      attempt(() => new CSSPseudoElement()),
      attempt(() => Object.getOwnPropertyDescriptor(CSSPseudoElement.prototype, "type").get.call({})),
      attempt(() => CSSPseudoElement.prototype.pseudo.call(document.body, "::before")),
      attempt(() => Element.prototype.pseudo.call(before, "::before")),
      attempt(() => {
        "use strict";
        before.type = "::after";
      }),
    ];
  });

  run("the argument", () => {
    const div = elementOf();
    const before = div.pseudo("::before");
    return [div, before].map((on) => [
      attempt(() => on.pseudo()),
      attempt(() => on.pseudo(Symbol())),
      attempt(() => on.pseudo({ toString: () => { throw new RangeError("its own"); } })),
      chainOf(on.pseudo({ toString: () => "::after" })),
      ...[undefined, null, 1, ["::marker"]].map((value) => chainOf(on.pseudo(value))),
    ]);
  });

  run("pseudo-elements", () => each(elementOf(), [
    "::before", "::after", "::marker", "::backdrop", "::scroll-marker", "::view-transition", "::first-line",
    "::first-letter", "::selection", "::target-text", "::search-text", "::spelling-error", "::grammar-error",
    "::highlight(a)", "::placeholder", "::file-selector-button", "::details-content", "::checkmark", "::picker-icon",
    "::expand-icon", "::interest-button", "::picker(select)", "::column", "::scroll-marker-group", "::scroll-button(*)",
    "::scroll-button(up)", "::scroll-button(block-start)", "::scroll-button", "::overscroll-backdrop", "::skeleton",
    "::cue", "::cue(a)", "::part(a)", "::slotted(a)", "::-webkit-scrollbar", "::-webkit-slider-thumb",
    "::-webkit-no-such", "::-internal-no-such", "::no-such",
  ]));

  run("how the text is read", () => each(elementOf(), [
    "::before", ":before", "before", ":::before", ": :before", ":: before", "::BEFORE", "::b\\65 fore", " ::before",
    "::before ", "\t\n::before\r\f", "\u00a0::before", "/**/::before/**/", "::before/*", "::before()", "::before(a)",
    "::before\0", "\\::before", ":after", ":marker", ":backdrop", ":scroll-marker", ":view-transition", "*::before",
    "*|*::before", "|*::before", "a|*::before", "div::before", "*|div::before", "#a::before", ".a::before",
    "[a]::before", ":hover::before", "::before:hover", ":is(*)::before", ":is(::before)", ":not(::before)",
    "&::before", "& ::before", "* ::before", "::before *", "> ::before", ":host::before", ":root::before",
    "::before, ::before", "::before,", ",::before", "::before::before", "::before::marker", "::marker::before",
    "::before {", "::before)", "::before;", "::before !important", "", " ", "*", "div", ":hover", "::",
  ]));

  // Texts of one kind, so that the names tell which are the same.
  run("the names of a view transition", () => each(elementOf(), [
    "", "()", "( )", "(*)", "(\\*)", "( * )", "(a)", "( a )", "(/**/a/**/)", "(\\61)", "(A)", "(b)", "(a b)", "(a, b)",
    "(a.b)", "(.b)", "(*.b)", "(a.b.c)", "(\"a\")", "(1)", "(\\31)", "(-)", "(--a)", "(-a)", "(\u00e9)", "(none)",
    "(auto)", "(root)", "(match-element)", "(inherit)", "(default)", "(a", "(a))",
  ].map((name) => `::view-transition-group${name}`)));

  run("the parts of a view transition", () => each(elementOf(), [
    "::view-transition-new(a)", "::view-transition-old(a)", "::view-transition-image-pair(a)",
    "::view-transition-group(a)", "::view-transition", "::view-transition-old(b)", "::view-transition-old(*)",
    "::view-transition-old(a.b)", "::view-transition-old", "::view-transition-image-pair",
    "::view-transition-image-pair(*)", "::view-transition(a)", "::view-transition()",
    "::view-transition-group-children(a)", "::VIEW-TRANSITION-OLD(a)", ":view-transition-old(a)",
    "::view-transition::view-transition-group(a)", "::view-transition-old(a)::before",
  ]));

  run("what is on a pseudo-element", () => {
    const div = elementOf();
    return Object.fromEntries([
      "::before", "::marker", "::backdrop", "::scroll-marker", "::view-transition", "::view-transition-group(a)",
      "::view-transition-image-pair(a)", "::view-transition-old(a)", "::view-transition-new(a)",
    ].map((type) => [type, each(div.pseudo(type), [
      "::before", "::after", "::marker", "::backdrop", "::scroll-marker", "::scroll-button(up)", "::first-letter",
      "::before::marker", "", "::view-transition", "::view-transition-group(a)", "::view-transition-group(b)",
      "::view-transition-image-pair(a)", "::view-transition-image-pair(b)", "::view-transition-old(a)",
      "::view-transition-new(a)", "::view-transition-old(b)",
    ])]));
  });

  run("the same object", () => {
    const div = elementOf();
    const other = elementOf();
    const before = div.pseudo("::before");
    before.own = 1;
    const marker = before.pseudo("::marker");
    const old = div.pseudo(OLD);
    const pair = div.pseudo("::view-transition").pseudo("::view-transition-group(a)")
      .pseudo("::view-transition-image-pair(a)");
    const copy = div.cloneNode();
    return [
      div.pseudo(":before") === before,
      div.pseudo("::before").own,
      before.element === div,
      before.parent === div,
      before.pseudo("::marker") === marker,
      marker.parent === before,
      marker.element === div,
      div.pseudo("::marker") === marker,
      before.pseudo("::before") === before,
      old.parent === pair,
      pair.pseudo(OLD) === old,
      old.element === div,
      other.pseudo("::before") === before,
      other.pseudo(OLD) === old,
      copy.pseudo("::before") === before,
    ];
  });

  // It needs no box, no style and no document that a window shows.
  run("the elements that have one", () => {
    const host = elementOf();
    const shadow = host.attachShadow({ mode: "open" });
    shadow.innerHTML = "<slot></slot><p></p>";
    const template = document.createElement("template");
    template.innerHTML = "<p></p>";
    const hidden = elementOf();
    hidden.style.display = "none";
    const elements = {
      "the root": document.documentElement,
      "the head": document.head,
      "in display: none": hidden,
      "in no tree": document.createElement("p"),
      "a slot": shadow.firstChild,
      "in a shadow tree": shadow.lastChild,
      "in a template": template.content.firstChild,
      "an image": document.createElement("img"),
      "an input": document.createElement("input"),
      "an SVG element": document.createElementNS("http://www.w3.org/2000/svg", "circle"),
      "a MathML element": document.createElementNS("http://www.w3.org/1998/Math/MathML", "mi"),
      "of no namespace": document.createElementNS(null, "Any"),
      "in a document without a window": document.implementation.createHTMLDocument("").body,
      "in an XML document": new DOMParser().parseFromString("<Any/>", "text/xml").documentElement,
    };
    return Object.fromEntries(Object.entries(elements).map(([name, element]) => [
      name,
      ["::before", "::marker", "::backdrop", "::BEFORE", OLD].map((type) => chainOf(element.pseudo(type))),
    ]));
  });

  run("an element that moves", () => {
    const div = elementOf();
    const before = div.pseudo("::before");
    const old = div.pseudo(OLD);
    const isSame = () => [
      div.pseudo("::before") === before, before.element === div, before.parent === div, div.pseudo(OLD) === old,
      chainOf(old),
    ];
    const record = [isSame()];
    div.remove();
    record.push(isSame());
    document.implementation.createHTMLDocument("").body.append(div);
    record.push(isSame());
    document.body.append(div);
    record.push(isSame());
    return record;
  });

  return JSON.stringify(cases);
})();
