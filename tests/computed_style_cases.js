// The values that script reads through getComputedStyle(), which tests/test_page_computed_style.py runs in the Page
// program and compares with what Chrome 157 gave for the same script, in tests/data/computed_style_cases.json. Its value
// is the record as JSON: what each case gave, by name. No case shows a value that layout, the window or the system's
// fonts and colors decide.

(() => {
  const cases = {};
  const attempt = (f) => {
    try {
      return f();
    } catch (e) {
      return `threw ${e.name}: ${e.message}`;
    }
  };
  const run = (name, f) => {
    cases[name] = attempt(f);
    document.head.textContent = "";
    document.body.textContent = "";
    for (const { name: attribute } of [...document.body.attributes]) {
      document.body.removeAttribute(attribute);
    }
  };
  const sheetOf = (text) => {
    const style = document.createElement("style");
    style.textContent = text;
    document.head.append(style);
    return style.sheet;
  };
  // The element of the markup with the id e, or its first.
  const elementOf = (markup) => {
    document.body.innerHTML = markup;
    return document.getElementById("e") ?? document.body.firstElementChild;
  };
  const valuesOf = (style, names) => Object.fromEntries(names.map((name) => [name, style.getPropertyValue(name)]));
  const read = (element, names, pseudo) => valuesOf(getComputedStyle(element, pseudo), names.split(" "));
  const customNames = (style) => [...style].filter((name) => name.startsWith("--"));

  run("the ways to read a value", () => {
    const style = getComputedStyle(elementOf(`<p style="color: lime; float: left; font: 20px/2 serif; --x: 1px">`));
    return [
      style.color, style["color"], style.getPropertyValue("color"), style.getPropertyValue("COLOR"), style.cssFloat,
      style.float, style.fontSize, style["font-size"], style.lineHeight, style.webkitFontSmoothing,
      style.WebkitFontSmoothing, style.getPropertyValue("--x"), style.getPropertyValue("--X"), style["--x"],
      style.getPropertyValue("none-such"), style.noneSuch, style.getPropertyPriority("color"), style.cssText,
    ];
  });

  run("values as they are computed", () =>
    read(
      elementOf(`<div style="display: none; color: red; font: italic 700 10px/1.5 Ahem, 'a b', serif">
        <p id=e style="margin: 1em 2% calc(1em + 3px) 0; padding: .5em 1ex; width: calc(50% - 1em); height: 1cm;
          border: medium dotted; border-radius: 1em 2px / 3px; outline: 1.5px solid hsl(120 100% 50%); opacity: 150%;
          letter-spacing: .1em; word-spacing: normal; text-indent: 1em hanging; text-shadow: 1px 2px red, 0 0 1em;
          background-color: color-mix(in srgb, currentcolor, blue); transition: none; z-index: 2; position: absolute;
          tab-size: 4; text-decoration: underline wavy; visibility: collapse; white-space: pre-line; quotes: none;
          overflow: visible hidden; direction: rtl; writing-mode: tb-rl; box-sizing: border-box; min-width: 0">`),
      `color font font-family font-size font-style font-weight line-height margin margin-top margin-bottom margin-left
        margin-block-start margin-inline padding-top padding-bottom width height border border-top-width border-top-color
        border-radius border-top-left-radius outline outline-width opacity letter-spacing word-spacing text-indent
        text-shadow background-color z-index position tab-size text-decoration text-decoration-line
        -webkit-text-decorations-in-effect visibility white-space white-space-collapse quotes overflow overflow-x
        direction writing-mode box-sizing min-width inline-size min-inline-size max-width aspect-ratio`.replace(
        /\s+/g,
        " ",
      ),
    ));

  run("colors", () =>
    [
      "red", "#12345678", "rgb(1 2 3 / 40%)", "hsl(90deg 50% 50%)", "hwb(90 10% 20%)", "lab(50% 20 -30)", "oklch(70% .1 200)",
      "color(display-p3 1 .5 0)", "color-mix(in oklab, red, blue 30%)", "rgb(from red r 128 b)", "transparent",
      "light-dark(red, blue)", "currentcolor", "inherit", "initial",
    ].map((color) => [
      color,
      getComputedStyle(elementOf(`<b style="color: green"><i id=e style="color: ${color}">`)).color,
      getComputedStyle(elementOf(`<b style="color: green"><i id=e style="border-top-color: ${color}">`)).borderTopColor,
    ]));

  run("the order of the cascade", () => {
    sheetOf(`
      @layer late, early;
      @layer early { #e { color: red; width: 1px !important; z-index: 1 } }
      @layer late { #e { color: lime; width: 2px !important; z-index: 2 } }
      p { margin-top: 1px !important; opacity: .1 }
      #e.a { margin-top: 2px; opacity: .2 }
      :is(#none, p) { opacity: .3 }
      :where(#e) { opacity: .4; order: 4 }
      p { order: 5; float: left; float: none-such; clear: both; clear: revert-layer }
      .a { & { tab-size: 3 } tab-size: 2 }
      @media not all { #e { tab-size: 9 } }
      @supports (color: none-such) { #e { tab-size: 9 } }`);
    const p = elementOf(`<p id=e class=a style="margin-top: 3px; order: 6; display: none">`);
    return [
      read(p, "color width z-index margin-top opacity order float clear tab-size display"),
      ["revert", "revert-layer", "unset", "initial", "inherit"].map((keyword) => {
        p.style.cssText = `display: none; margin-left: ${keyword}; color: ${keyword}; opacity: ${keyword}`;
        return [keyword, read(p, "margin-left color opacity display")];
      }),
    ];
  });

  run("the CSS-wide keywords of a font's style and of an indent", () =>
    ["initial", "unset", "revert", "inherit", "var(--none, initial)"].map((keyword) => [
      keyword,
      ["p", "em"].map((tag) =>
        ["font-style", "font", "all"].map((property) => {
          const markup = `<div style="font-style: italic"><${tag} id=e style="${property}: ${keyword}">`;
          return getComputedStyle(elementOf(markup)).fontStyle;
        })),
      ["10px hanging", "10px each-line"].map((indent) => {
        const markup = `<div style="text-indent: ${indent}"><p id=e style="text-indent: ${keyword}">`;
        return getComputedStyle(elementOf(markup)).textIndent;
      }),
    ]));

  run("custom properties", () => {
    sheetOf(`
      body { --inherited: from body; --again: 1 }
      #e { --a: 1px; --b: var(--a) 2px; --loop: var(--pool); --pool: var(--loop); --fallback: var(--none, { x: y });
        --empty:; --invalid: var(--none); --again: 2; --Upper: U; --space:   a   b  ; --json: [1, "2", {}];
        margin: var(--b); padding-top: var(--none, 3px); padding-left: var(--none); color: var(--json); --initial: initial }`);
    const p = elementOf("<p id=e style='display: none; padding-left: 5px; --inline: 1'><b>");
    const style = getComputedStyle(p);
    const names = customNames(style);
    return [
      names, valuesOf(style, [...names, "--none", "--initial", "--upper"]),
      read(p, "margin padding-top padding-left color"), style.length - getComputedStyle(document.documentElement).length,
      style.item(style.length - 1), style[style.length - 2], style[style.length] === undefined,
      customNames(getComputedStyle(p.firstChild)), customNames(getComputedStyle(document.body)),
      customNames(getComputedStyle(p, "::before")),
    ];
  });

  run("the order of custom properties", () =>
    [
      ["--color"],
      ["--color", "--radius", "--b-token", "--lg-primary-radius", "--color-b-a-b"],
      ["--b-lg", "--b", "--lg", "--radius-x", "--font"],
      ["--lg-b-🙂-sm", "--a-radius", "--sm-中文-shadow-elevation-medium-dark-mode", "--é-token"],
      ["--color-é-spacing", "--token-é-token", "--lg-spacing"],
      [
        "--brand-secondary-hover-brand-secondary-hover",
        "--spacing-radius-token-shadow-elevation-medium-dark-mode-brand-secondary-hover", "--中文",
      ],
    ].map((names) => {
      const p = elementOf("<p>");
      for (const name of names) {
        p.style.setProperty(name, "1");
      }
      return customNames(getComputedStyle(p));
    }));

  run("a style follows each change", () => {
    const sheet = sheetOf("#e { opacity: .5 } .a { z-index: 1 } [title] { z-index: 2 } p + #e { tab-size: 3 }");
    const p = elementOf("<div><p id=e>");
    const style = getComputedStyle(p);
    const steps = [];
    const step = (change) => {
      const given = attempt(change);
      steps.push([String(change), given === undefined, valuesOf(style, ["opacity", "z-index", "tab-size", "color"])]);
    };
    step(() => {});
    step(() => void (p.className = "a"));
    step(() => void (p.title = "t"));
    step(() => void (p.style.color = "red"));
    step(() => void p.style.setProperty("z-index", "7", "important"));
    step(() => void p.style.removeProperty("z-index"));
    step(() => void (p.style.cssText = "color: blue"));
    step(() => p.removeAttribute("style"));
    step(() => void sheet.insertRule("#e { color: lime; opacity: 1 }", sheet.cssRules.length));
    step(() => void (sheet.cssRules[0].selectorText = "#e#e"));
    step(() => sheet.deleteRule(0));
    step(() => void (sheet.disabled = true));
    step(() => void (sheet.disabled = false));
    step(() => p.before(document.createElement("p")));
    step(() => p.parentNode.setAttribute("style", "color: teal; display: none"));
    step(() => void (document.head.firstChild.textContent = "#e { tab-size: 5 }"));
    step(() => document.head.firstChild.remove());
    step(() => p.remove());
    step(() => document.body.append(p));
    return steps;
  });

  run("elements without a style", () => {
    const names = "color display opacity";
    const detached = document.createElement("p");
    const other = document.implementation.createHTMLDocument("");
    other.body.innerHTML = "<p style='color: red'>";
    const template = elementOf("<template><p style='color: red'></template>");
    const host = elementOf("<div><p>");
    const unslotted = host.firstChild;
    host.attachShadow({ mode: "open" });
    return [
      read(detached, names), read(other.body.firstChild, names), read(template.content.firstChild, names),
      read(unslotted, names), getComputedStyle(unslotted).length > 0, read(elementOf("<p style='display: none'>"), names),
      read(elementOf("<p style='display: none'><b id=e style='display: grid'>"), names),
      read(elementOf("<progress><b id=e>"), names),
    ];
  });

  run("shadow trees", () => {
    sheetOf(`div { color: red } p { opacity: .5 } ::part(x) { z-index: 1 } #b::part(y) { z-index: 2 }
      div::part(y) { z-index: 3 } div { tab-size: 9 }`);
    const host = elementOf("<div id=b><p slot=s></p><i>");
    const root = host.attachShadow({ mode: "open" });
    root.innerHTML = `<style>:host { color: lime; tab-size: 1; display: flex } :host(#b) { order: 5 }
        ::slotted(p) { opacity: .1; order: 6 } p { opacity: 1 } :host-context(body) b { order: 7 }</style>
      <slot name=s style="color: blue"></slot><b part="x y">1</b><slot>`;
    const names = "color opacity z-index tab-size order display";
    return [
      read(host, names), read(host.firstChild, names), read(host.lastChild, names), read(root.querySelector("slot"), names),
      read(root.querySelector("b"), names), read(root.querySelector("style"), names),
    ];
  });

  run("pseudo-elements", () => {
    sheetOf(`p { color: red } p::before { color: lime; display: flex; --x: 1 } p::after { content: "a"; opacity: .5 }
      ::selection { color: blue } p::selection { background-color: teal } li::marker { color: lime }
      ::highlight(a) { color: teal } dialog::backdrop { opacity: .3 } input::placeholder { color: olive }
      input::file-selector-button { color: navy } ::view-transition { z-index: 4 }`);
    const p = elementOf("<p id=e><b></b></p><li><dialog></dialog><input placeholder=a><input type=file>");
    const names = "color opacity display background-color z-index --x";
    return [
      ...["", null, undefined, "before", ":before", "::before", "::BEFORE", "::after", ":after", "::selection", ":selection",
        "::highlight(a)", "::highlight(b)", "::marker", "::first-line", "::first-letter", "::none-such", "::before::marker",
        "::-webkit-scrollbar", "::part(a)", "::slotted(b)", " ::before", "::before ", "::highlight()", "::view-transition",
      ].map((pseudo) => [pseudo ?? String(pseudo), read(p, names, pseudo)]),
      read(p.firstChild, names, "::selection"), read(document.querySelector("li"), names, "::marker"),
      read(document.querySelector("dialog"), names, "::backdrop"),
      read(document.querySelector("input"), "color", "::placeholder"),
      read(document.querySelector("[type=file]"), "color display", "::file-selector-button"),
    ];
  });

  run("scroll markers", () => {
    const marker = "#s::scroll-marker, #m::scroll-marker, #p::scroll-marker { content: 'a'; color: red }";
    return [
      marker,
      `${marker} #s { scroll-marker-group: after }`,
      ...["auto", "hidden", "scroll", "clip"].map(
        (overflow) => `${marker} #s { scroll-marker-group: after; overflow: ${overflow} }`,
      ),
      `${marker} #s { scroll-marker-group: before; overflow: auto }`,
      "#s { scroll-marker-group: after; overflow: auto }",
      `${marker} #s { scroll-marker-group: after; overflow: auto; display: none }`,
      `${marker} #s { scroll-marker-group: after; overflow: auto } #m { display: none }`,
      `${marker} #m { scroll-marker-group: after; overflow: auto }`,
      `${marker} html { scroll-marker-group: after }`,
      `${marker} body { scroll-marker-group: after }`,
      "#m::scroll-marker { color: red } #s { scroll-marker-group: after; overflow: auto }",
      `${marker} #m::scroll-marker { content: none } #s { scroll-marker-group: after; overflow: auto }`,
    ].map((rules) => {
      document.head.textContent = "";
      sheetOf(rules);
      const s = elementOf("<div id=s><div id=m><p id=p></p></div></div>");
      const markers = ["s", "m", "p"].map((id) => {
        const style = getComputedStyle(document.getElementById(id), "::scroll-marker");
        return [style.length > 0, valuesOf(style, ["display", "content", "color", "position"])];
      });
      return [...markers, read(s, "display", "::scroll-marker-group")];
    });
  });

  run("attributes that stand for declarations", () =>
    [
      [`<table id=e border=2 cellspacing=3 width=50% bgcolor=red align=center style="display: none">`,
        "border-top-width border-top-style border-spacing width background-color margin-left"],
      [`<table cellpadding=4 rules=all border=1 style="display: none"><td id=e nowrap valign=top height=5>`,
        "padding-top border-top-style white-space vertical-align height"],
      [`<p style="display: none; font: 10px serif"><font id=e size=+1 color=#abc face=Ahem>`, "font-size color font-family"],
      [`<img id=e hspace=3 vspace=4 border=5 width=6 height=7 style="display: none">`,
        "margin-left margin-top border-top-width width height aspect-ratio"],
      [`<ol id=e type=a style="display: none"><li value=3>`, "list-style-type"],
      [`<p id=e align=right dir=rtl lang=ar hidden>`, "text-align direction unicode-bidi display"],
      [`<textarea id=e wrap=off style="display: none">`, "white-space white-space-collapse text-wrap-mode"],
      [`<svg style="display: none"><text id=e font-size=20 fill-opacity=.5 letter-spacing=2 text-anchor=end>`,
        "font-size fill-opacity letter-spacing text-anchor"],
      [`<pre id=e width=40 style="display: none">`, "white-space"],
      [`<hr id=e noshade size=1 color=red style="display: none">`, "border-top-color border-top-width height"],
    ].map(([markup, names]) => [markup, read(elementOf(markup), names)]));

  run("the attributes of the body", () => {
    document.body.setAttribute("text", "#010203");
    document.body.setAttribute("link", "#040506");
    document.body.setAttribute("bgcolor", "#070809");
    document.body.setAttribute("marginwidth", "11");
    const link = elementOf("<a href=x>");
    return [
      read(document.body, "color background-color margin-left"), read(link, "color text-decoration-line"),
      read(elementOf("<table><td id=e>"), "color"),
    ];
  });

  run("form controls", () => {
    sheetOf("* { font-family: serif; font-size: 10px } .x { display: inline; line-height: 3px; border: 2px solid red }");
    return [
      "<button id=e class=x>", "<input id=e class=x>", "<input id=e type=checkbox class=x>", "<input id=e type=radio class=x>",
      "<input id=e type=submit class=x>", "<input id=e type=submit style='line-height: 3px'>", "<select id=e class=x>",
      "<select id=e size=2 class=x>", "<textarea id=e class=x>", "<meter id=e class=x>", "<input id=e type=file class=x>",
      "<input id=e type=checkbox class=x style='appearance: none'>",
    ].map((markup) => [
      markup, read(elementOf(markup), "display line-height border-top-width border-top-left-radius appearance box-sizing"),
    ]);
  });

  run("what the place of an element decides", () =>
    [
      [`<p style="display: flex"><b id=e style="display: inline; z-index: 3">`, "display z-index"],
      [`<p style="display: grid"><b id=e style="float: left">`, "display float"],
      [`<b id=e style="float: left; display: inline-flex">`, "display float"],
      [`<b id=e style="position: fixed; float: left">`, "display float position"],
      [`<b id=e style="display: contents; position: absolute">`, "display position"],
      [`<img id=e style="display: contents">`, "display"],
      [`<p id=e style="overflow: visible scroll">`, "overflow overflow-x overflow-y"],
      [`<p id=e style="overflow: clip auto">`, "overflow"],
      [`<p style="writing-mode: vertical-rl"><b id=e style="display: inline-block; writing-mode: horizontal-tb">`,
        "display writing-mode"],
      [`<ruby id=e style="display: block ruby"><rt>`, "display"],
      [`<p style="text-decoration: underline"><b id=e style="display: inline-block">`, "-webkit-text-decorations-in-effect"],
      [`<p style="text-decoration: underline"><b id=e>`, "-webkit-text-decorations-in-effect text-decoration-line"],
      [`<p style="zoom: 2"><b id=e style="border: 3px solid; font-size: 10px; zoom: 1.5">`,
        "zoom font-size border-top-width"],
      [`<dialog id=e open>`, "display position overlay"],
    ].map(([markup, names]) => [markup, read(elementOf(markup), names)]));

  run("the top layer", () => {
    const dialog = elementOf("<dialog style='display: inline; position: static'><p popover id=p>");
    const popover = dialog.firstChild;
    const names = "display position overlay z-index";
    const steps = [read(dialog, names), read(popover, names)];
    dialog.showModal();
    popover.showPopover();
    steps.push(read(dialog, names), read(popover, names), read(dialog, "display position overlay", "::backdrop"));
    popover.hidePopover();
    dialog.close();
    return [...steps, read(dialog, names), read(popover, names)];
  });

  run("color schemes", () => {
    const names = "color color-scheme background-color";
    return ["", "light", "dark", "only dark", "none-such dark", "normal"].map((scheme) => {
      const style = `color-scheme: ${scheme}; background-color: light-dark(red, blue); color: initial; display: none`;
      return [scheme, read(elementOf(`<p id=e style="${style}">`), names)];
    });
  });

  run("a frame's elements", () => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const { contentDocument: inner, contentWindow: window } = frame;
    inner.body.innerHTML = "<style>p { color: red } @media all { p { opacity: .5 } }</style><p style='zoom: 2'>";
    const p = inner.querySelector("p");
    const ours = getComputedStyle(p);
    const its = window.getComputedStyle(p);
    const names = ["color", "opacity", "zoom", "display"];
    const given = [valuesOf(ours, names), valuesOf(its, names)];
    inner.querySelector("style").remove();
    given.push(valuesOf(ours, names), read(inner.documentElement, "display color margin-top"));
    frame.remove();
    return [...given, valuesOf(ours, names), ours.length, its.length];
  });

  return JSON.stringify(cases);
})();
