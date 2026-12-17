// Cases of forced colors mode, as tests/test_page_forced_colors.py runs them in a Page and Chrome ran them for the
// recording. The first one has the system colors, which every contrast theme has others of.
(() => {
  const cases = {};
  const root = document.createElement("div");
  document.body.append(root);
  const read = (element, names, pseudoElement = null) => {
    const style = getComputedStyle(element, pseudoElement);
    return names.split(" ").map((name) => style.getPropertyValue(name));
  };
  const elementOf = (html, selector = "#e") => {
    root.innerHTML = html;
    return root.querySelector(selector);
  };
  const run = (name, body) => {
    try {
      cases[name] = body();
    } catch (error) {
      cases[name] = `${error.name}: ${error.message}`;
    }
    root.replaceChildren();
  };
  const colors =
    "color background-color border-top-color border-left-color outline-color caret-color column-rule-color " +
    "text-decoration-color text-emphasis-color -webkit-text-fill-color -webkit-text-stroke-color";

  run("system colors", () => {
    const sample = elementOf("<p id=e style='forced-color-adjust: none'>");
    return Object.fromEntries(
      (
        "ActiveText ButtonBorder ButtonFace ButtonText Canvas CanvasText Field FieldText GrayText Highlight " +
        "HighlightText LinkText VisitedText"
      )
        .split(" ")
        .map((keyword) => {
          sample.style.color = keyword;
          return [keyword, getComputedStyle(sample).color];
        }),
    );
  });

  run("media", () => ["(forced-colors: active)", "(prefers-contrast: more)"].map((query) => matchMedia(query).matches));

  for (const style of [
    "",
    "color: red; background-color: rgb(0 0 255 / 50%); border: 1px solid lime; outline: 1px solid teal",
    "color: red; background-color: transparent; border-color: currentcolor; caret-color: blue",
    "color: LinkText; background-color: Highlight; border-color: GrayText; outline-color: CanvasText",
    "color: GrayText; border-color: red; outline-color: currentcolor; caret-color: auto",
    "color: Window; background-color: ButtonShadow; border-color: ThreeDFace",
    "forced-color-adjust: none; color: red; background-color: blue; border-color: lime; caret-color: teal",
    "forced-color-adjust: preserve-parent-color; color: red; background-color: blue; border-color: lime",
    "color: color-mix(in srgb, red, blue); background-color: color-mix(in srgb, currentcolor, transparent)",
    "text-decoration: underline red; column-rule: 1px solid red; text-emphasis: dot red",
    "-webkit-text-fill-color: red; -webkit-text-stroke: 1px red",
  ]) {
    run(`colors: ${style}`, () => read(elementOf(`<p id=e style="${style}">`), colors));
  }

  run("shorthands", () =>
    read(
      elementOf(`<p id=e style="border: 1px solid red; outline: 2px solid red">`),
      "border border-color border-top border-inline-color outline",
    ),
  );

  for (const style of [
    "text-shadow: 1px 1px red; box-shadow: 1px 1px red",
    "color-scheme: dark; scrollbar-color: red blue; accent-color: red",
    "accent-color: Highlight; color-scheme: light",
    "font-variant-emoji: emoji",
    "font-variant-emoji: unicode",
    "forced-color-adjust: none; text-shadow: 1px 1px red; color-scheme: dark; scrollbar-color: red blue; accent-color: red",
  ]) {
    run(`values: ${style}`, () =>
      read(
        elementOf(`<p id=e style="${style}">`),
        "text-shadow box-shadow color-scheme scrollbar-color accent-color font-variant-emoji forced-color-adjust",
      ),
    );
  }

  // An image of a URL keeps all of the images.
  run("background images", () =>
    ["", ", url(https://a.test/a.png)"].flatMap((more) =>
      read(
        elementOf(`<p id=e style="background-image: linear-gradient(red, blue), linear-gradient(red, lime)${more}">`),
        "background-image background-position",
      ),
    ),
  );

  run("a child of", () =>
    [
      "color: red",
      "color: LinkText",
      "forced-color-adjust: none; color: red",
      "forced-color-adjust: none; color: LinkText",
    ].flatMap((parent) =>
      ["", "color: currentcolor", "forced-color-adjust: auto", "forced-color-adjust: preserve-parent-color"].map(
        (child) => read(elementOf(`<div style="${parent}"><p id=e style="${child}">`), "color forced-color-adjust"),
      ),
    ),
  );

  for (const html of [
    "<a id=e href=x>a</a>", "<a id=e>a</a>", "<a href=x><b id=e>a</b></a>", "<mark id=e>a</mark>",
    "<button id=e>a</button>", "<button id=e disabled>a</button>", "<input id=e>", "<input id=e disabled>",
    "<input id=e type=submit>", "<input id=e type=color>", "<input id=e type=checkbox>", "<textarea id=e></textarea>",
    "<textarea id=e disabled></textarea>", "<select id=e><option>a</select>", "<select id=e disabled></select>",
    "<select id=e multiple></select>", "<select multiple><option id=e selected>a</select>",
    "<select multiple><option id=e disabled>a</select>", "<fieldset id=e></fieldset>", "<hr id=e>",
    "<details><summary id=e>a</summary></details>", "<table border=1><td id=e>a</table>", "<dialog id=e open></dialog>",
    "<meter id=e></meter>", "<progress id=e></progress>", "<legend id=e></legend>", "<font id=e color=red>a</font>",
    "<iframe id=e></iframe>",
  ]) {
    run(`element: ${html}`, () =>
      read(elementOf(html), "color background-color border-top-color outline-color forced-color-adjust"),
    );
  }

  run("pseudo-elements", () => [
    read(elementOf("<input id=e placeholder=a>"), "color background-color", "::placeholder"),
    read(elementOf("<input id=e type=file>"), "color background-color border-top-color", "::file-selector-button"),
    read(elementOf("<style>#e::before { color: red; content: 'a' }</style><p id=e>"), "color", "::before"),
    read(elementOf("<style>#e::selection { color: red }</style><p id=e>"), "color background-color", "::selection"),
  ]);

  run("SVG", () => {
    const svg = elementOf(
      `<div style="color: red"><svg id=e><a href=x id=a></a><foreignObject id=f><p id=p></p></foreignObject>` +
        `<g id=g color=blue><rect id=r fill=red stroke=currentcolor></rect></g></svg></div>`,
    );
    return ["e", "a", "f", "p", "g", "r"].map((id) =>
      read(root.querySelector(`#${id}`), "color background-color fill stroke forced-color-adjust"),
    );
  });

  run("MathML", () => read(elementOf(`<math id=e style="color: red">`), "color background-color forced-color-adjust"));

  return JSON.stringify(cases);
})();
