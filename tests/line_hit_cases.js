// What a point beside the text of a line hits, and the caret there, which tests/test_page_line_hits.py runs in a Page
// at three scales of the display and compares with what Chrome 157 gave for the same script, in
// tests/data/line_hit_cases.json. Its value is a function of a font, in base 64, which gives the record as JSON: what
// each case gave, by name. At 20px, an A of the font is 20 pixels wide and a B is 10, both reach from 16 pixels above
// the baseline to 4 below it, and the lines are 40 pixels high, so 10 pixels above a text and 10 below it are its
// line's alone. The letters of the buttons end within a pixel of the display. No other point lies close to an edge.

(font) => {
  const face = new FontFace("Test", Uint8Array.from(atob(font), (c) => c.charCodeAt(0)).buffer);
  document.fonts.add(face);

  const cases = {};
  const nameOf = (node) => (node === null ? "null" : (node.data ?? (node.id || node.localName)));
  const element = (x, y) => nameOf(document.elementFromPoint(x, y));
  const caret = (x, y) => {
    const position = document.caretPositionFromPoint(x, y);
    return position === null ? "null" : `${nameOf(position.offsetNode)}/${position.offset}`;
  };
  // The topmost element at each of the points, and the caret there.
  const at = (...points) => points.map(([x, y]) => `${element(x, y)} ${caret(x, y)}`);
  // The points near the four corners of a box, and between them at the left and the right, a line after the other.
  const around = (e) => {
    const { left, top, right, bottom } = e.getBoundingClientRect();
    return [top + 3, (top + bottom) / 2, bottom - 3].flatMap((y) => [
      [left + 3, y],
      [right - 3, y],
    ]);
  };
  // A case of markup at 0,0, 300 pixels wide: what `run` gives.
  const run = (title, markup, f) => {
    const root = document.createElement("div");
    root.id = "root";
    root.style.cssText = "position: absolute; left: 0; top: 0; width: 300px; font: 20px/40px Test";
    root.innerHTML = markup;
    document.body.append(root);
    try {
      cases[title] = f((id) => root.querySelector(`#${id}`));
    } catch (e) {
      cases[title] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // What the points around each element with an ID give, but for "around", which is around one.
  const boxes = (title, markup) =>
    run(title, markup, () =>
      Object.fromEntries(
        [...document.querySelectorAll("#root [id]:not(#around)")].map((e) => [e.id, at(...around(e))]),
      ),
    );

  boxes("an inline block", `<div id=around><a id=link style="display: inline-block">ABBA</a></div>`);
  // Only what is hit, as the caret above or below all lines of the inner block hangs on the platform.
  run(
    "an inline block in another",
    `<div id=around><div id=outer style="display: inline-block; line-height: 80px"
       ><a id=inner style="display: inline-block; line-height: 40px">ABBA</a></div></div>`,
    () => [3, 23, 40, 57, 77].map((y) => element(30, y)),
  );
  boxes(
    "beside a text in an inline block",
    `<div id=around><a id=indented style="display: inline-block; text-indent: 30px">ABBA</a></div>
     <div id=around><a id=centered style="display: inline-block; width: 200px; text-align: center">ABBA</a></div>`,
  );
  boxes(
    "other boxes around lines",
    `<div id=block>ABBA</div>
     <div id=flex style="display: flex; width: 100px">ABBA</div>
     <div id=around><a id=inline_flex style="display: inline-flex">ABBA</a></div>
     <div id=around style="display: table"><div id=cell style="display: table-cell">ABBA</div></div>
     <div id=float style="float: left">ABBA</div>
     <div id=placed style="position: absolute; left: 200px; top: 0">ABBA</div>
     <div id=clipped style="overflow: hidden; clear: left; width: 100px">ABBA</div>`,
  );
  run(
    "all elements above the text of an inline block",
    `<div id=around><a id=link style="display: inline-block">ABBA</a></div>`,
    () => document.elementsFromPoint(30, 3).map(nameOf).join(" "),
  );
  run(
    "a box of generated content",
    `<style>#link::before { content: "AB"; display: inline-block }</style><div id=around><a id=link>ABBA</a></div>`,
    () => [3, 20, 37].map((y) => element(10, y)),
  );
  // Lines that begin 60 pixels from the top, so a place measured from the box around would be in another line.
  run(
    "a paragraph",
    `<div style="height: 60px"></div><p id=paragraph style="margin: 0">AAAA<br>BBBBBBBB<br>AAAA</p>`,
    () => ({
      first: at([73, 63], [73, 80], [73, 97]),
      second: at([73, 103], [73, 120], [73, 137]),
      "between the first two": at([73, 98], [73, 102]),
      "behind the first": at([200, 63], [200, 80], [200, 97]),
    }),
  );
  run(
    "an inline box in a line",
    `<p id=paragraph style="margin: 0">A<span id=span>AA</span><span id=padded style="padding: 0 10px">BB</span></p>`,
    () => ({ span: at([33, 3], [33, 20], [33, 37]), padding: at([65, 3], [65, 20], [65, 37]) }),
  );
  run(
    "lines that a box scrolled",
    `<div style="height: 60px"></div>
     <div id=scroller style="overflow: hidden; width: 200px; height: 60px">AAAA<br>BBBBBBBB<br>AAAA</div>`,
    (byId) => {
      byId("scroller").scrollTop = 40;
      return at([73, 63], [73, 80], [73, 97], [73, 103]);
    },
  );
  // Every place on two lines through a button, a quarter of the display's pixel from the last: what they hit, and the
  // carets, each once until it changes.
  const button = (letter) =>
    `<button id=${letter} style="appearance: none; border: 2px solid; margin: 0 10px 0 0; padding: 0 6px; font: inherit;
       color: black">${letter}</button>`;
  run("across a button", [..."CDEFG"].map(button).join(""), (byId) => {
    const step = 0.25 / devicePixelRatio;
    const changes = (list) => list.filter((entry, index) => entry !== list[index - 1]).join(" ");
    const across = (letter) => {
      const { left, top, right, bottom } = byId(letter).getBoundingClientRect();
      const points = [];
      for (let x = left + 3; x < right - 3; x += step) points.push([x, (top + bottom) / 2]);
      const column = [];
      for (let y = top + 3; y < bottom - 3; y += step) column.push([left + 8 + 3, y]);
      return [points, column].flatMap((line) => [element, caret].map((f) => changes(line.map(([x, y]) => f(x, y)))));
    };
    return Object.fromEntries([..."CDEFG"].map((letter) => [letter, across(letter)]));
  });
  return JSON.stringify(cases);
};
