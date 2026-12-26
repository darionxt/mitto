// The rects that a ruby, its annotations and their characters give scripts, which tests/test_page_geometry.py runs in
// the Page program and compares with what Chrome 157 gave, in tests/data/ruby_rect_cases.json. Its value is the record
// as JSON: what each case gave, by name. The sizes go by the font. Chrome had a web font named Check, of which every
// character is as wide, and every line as high, as Consolas has them: 1126, 1884 and 514 of 2048 units.

(() => {
  const cases = {};
  const number = (value) => String(Number(value.toFixed(4)));
  // As "left,top widthxheight" from the corner of `from`. More than one rect shows as such.
  const show = (rects, from) =>
    [...rects]
      .map(({ left, top, width, height }) => {
        const place = `${number(left - from.left)},${number(top - from.top)}`;
        return `${place} ${number(width)}x${number(height)}`;
      })
      .join(" + ");
  const textOf = (root, data) => {
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
    while (walker.nextNode()) {
      if (walker.currentNode.data === data) {
        return walker.currentNode;
      }
    }
    throw new Error(`no text ${data}`);
  };
  const rectsOf = (text, start, end) => {
    const range = document.createRange();
    range.setStart(text, start);
    range.setEnd(text, end);
    return range.getClientRects();
  };

  // Each text's rects, then those of its characters, then those of the ruby elements. They are from the block's corner,
  // or in vertical text from that of the first text.
  const places = (name, style, markup, texts, fromText = false) => {
    const root = document.createElement("div");
    document.body.append(root);
    try {
      root.innerHTML = `<style>rt { font-size: 100%; line-height: inherit }</style>
        <div style="position: absolute; top: 40px; left: 40px; font: 16px Check, Consolas; ${style}">${markup}</div>`;
      const block = root.lastChild;
      const from = fromText ? rectsOf(textOf(block, texts[0]), 0, texts[0].length)[0] : block.getBoundingClientRect();
      const record = {};
      if (!fromText) {
        record.block = show([from], from);
      }
      for (const data of texts) {
        const text = textOf(block, data);
        record[data] = show(rectsOf(text, 0, data.length), from);
        record[`${data} by character`] = [...data].map((_, i) => show(rectsOf(text, i, i + 1), from)).join(" | ");
      }
      block.querySelectorAll("ruby, rt").forEach((element, i) => {
        record[`${element.localName} ${i}`] = show(element.getClientRects(), from);
      });
      cases[name] = record;
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };

  const CENTER = 'style="ruby-align: center"';
  const START = 'style="ruby-align: start"';
  places(
    "narrow",
    "",
    `<ruby ${CENTER}>abcd<rt>ef</rt></ruby><ruby ${START}>ghij<rt>kl</rt></ruby>`,
    ["abcd", "ef", "ghij", "kl"],
  );
  places(
    "wide",
    "",
    `<ruby ${CENTER}>ab<rt>cdef</rt></ruby><ruby ${START}>gh<rt>ijkl</rt></ruby>`,
    ["ab", "cdef", "gh", "ijkl"],
  );
  places("overhang", "", `abc<ruby ${CENTER}>de<rt>fghijk</rt></ruby>lmn`, ["abc", "de", "fghijk", "lmn"]);
  for (const mode of ["vertical-rl", "vertical-lr"]) {
    const style = `text-orientation: sideways; writing-mode: ${mode}`;
    places(mode, style, `<ruby ${CENTER}>abcd<rt>ef</rt></ruby>`, ["abcd", "ef"], true);
  }
  return JSON.stringify(cases);
})();
