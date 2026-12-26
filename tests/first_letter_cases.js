// The first letters of blocks, which tests/test_page_layout.py runs in the Page program and compares with what Chrome
// 157 gave for the same script, in tests/data/first_letter_cases.json. Its value is the record as JSON: what each case
// gave, by name. No case has a value that a font decides: a text is told by how many times it is as wide as a "1", of
// which all of those that count consist.

(() => {
  const cases = {};
  const run = (name, f) => {
    const root = document.createElement("div");
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    try {
      cases[name] = f({ root, element });
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // A first letter has 100px before it, which all that a block here shows is narrower than.
  const TEXT = "display: inline-block; font-size: 20px; font-kerning: none; line-height: 30px";
  const SHEET = `p { margin: 0; ${TEXT} } p::first-letter { padding-left: 100px }`;
  const width = (e) => e.getBoundingClientRect().width;
  // The width of a "1", read before the cases, as a change of the document may bring another first letter.
  const ruler = document.createElement("div");
  ruler.style.cssText = TEXT;
  ruler.textContent = "1".repeat(50);
  document.body.append(ruler);
  const one = width(ruler) / 50;
  ruler.remove();
  // Whether a block has a first letter, and how many characters it shows.
  const read = (p) => {
    const has = width(p) >= 100;
    const count = (width(p) - (has ? 100 : 0)) / one;
    const near = Math.round(count);
    return `${has ? "a letter" : "none"}, ${Math.abs(count - near) < 0.1 ? near : count} wide`;
  };
  const rects = (node, start, end) => {
    const range = document.createRange();
    range.setStart(node, start);
    range.setEnd(node, end);
    return [...range.getClientRects()];
  };

  // The search for another letter ends at the box that a text leaves behind in an inline box, until the block has
  // another style.
  run("a letter that goes", ({ root, element }) => {
    const record = [];
    for (const what of ["the text", "the inline box"]) {
      root.innerHTML = `<style>${SHEET}</style><p id=p><span id=s>111</span>1</p>`;
      const p = element("p");
      record.push(what, read(p));
      (what === "the text" ? element("s").firstChild : element("s")).remove();
      record.push(read(p));
      p.style.color = "red";
      record.push(read(p));
    }
    return record;
  });

  // A block that comes right before the text parts the letter's box from the rest, so that the search ends there too.
  run("a block before the text", ({ root, element }) => {
    root.innerHTML = `<style>${SHEET}</style><p id=p>111</p>`;
    const p = element("p");
    const record = [read(p)];
    const block = document.createElement("div");
    block.textContent = "11";
    p.prepend(block);
    record.push(read(p));
    p.style.color = "red";
    record.push(read(p));
    return record;
  });

  // Where layout gives a text in a size container another font, the letter keeps its own until the block that it is of
  // has another update, unless there is another box to make as well. Each is how wide the letter and the next are.
  run("a letter in a size container", ({ root, element }) => {
    const read = () => {
      const text = element("s").firstChild;
      return [0, 1].map((i) => Math.round((rects(text, i, i + 1)[0].width / one) * 10) / 10);
    };
    return [false, true].map((comes) => {
      root.innerHTML = `<style>#p { ${TEXT}; width: 300px } #p::first-letter { padding-left: 10px }
        #c { container-type: inline-size; width: 100px } i { display: ${comes ? "none" : "inline"} }
        @container (min-width: 200px) { #s { font-size: 40px } i { display: inline } }</style>
        <div id=p><div id=c><span id=s>111</span><i>1</i></div></div>`;
      const record = [read()];
      element("c").style.width = "250px";
      record.push(read());
      element("p").style.color = "red";
      record.push(read());
      return record;
    });
  });

  // Generated text does not get back the letter that it has lost to a text before it. A node's text does.
  run("a text before another", ({ root, element }) => {
    const record = [];
    for (const markup of ["<p id=p class=generated></p>", "<p id=p>111</p>"]) {
      root.innerHTML = `<style>${SHEET} .generated::after { content: "111" }</style>${markup}`;
      const p = element("p");
      record.push(read(p));
      const span = document.createElement("span");
      span.textContent = "1";
      p.prepend(span);
      record.push(read(p));
      p.style.color = "red";
      record.push(read(p));
    }
    return record;
  });

  // A counter gives no first letter, whatever it shows, and does not end the search for one.
  run("counters", ({ root, element }) => {
    const record = {};
    for (const [content, text] of [
      ["counter(n)", ""],
      ["counter(n)", "11"],
      ["counter(n) '11'", ""],
      ["'11' counter(n)", ""],
    ]) {
      root.innerHTML = `<style>${SHEET} #p::before { content: ${content} }</style>
        <div id=d style="counter-reset: n 1"><p id=p>${text}</p></div>`;
      const p = element("p");
      const values = [read(p)];
      p.style.color = "red";
      values.push(read(p));
      element("d").style.counterReset = "n 1111";
      values.push(read(p));
      record[`${content} ${text}`] = values;
    }
    return record;
  });

  // A text that had the letter gives its rects twice.
  run("the rects of a range", ({ root, element }) => {
    root.innerHTML = `<style>${SHEET}</style><p id=p>111</p>`;
    const p = element("p");
    const text = p.firstChild;
    const parts = [
      [0, 3],
      [0, 1],
      [0, 2],
      [1, 2],
      [0, 0],
      [1, 1],
      [3, 3],
    ];
    const record = [parts.map(([start, end]) => rects(text, start, end).length)];
    const other = document.createElement("b");
    other.textContent = "1";
    p.prepend(other);
    const [first, second, ...rest] = rects(text, 0, 3);
    record.push(rest.length, first.left === second.left && first.width === second.width);
    return record;
  });

  run("a hit on a letter", ({ root, element }) => {
    root.innerHTML = `<style>${SHEET} #q::before { content: "11" }</style>
      <p id=p><span id=s>111</span></p><p id=q></p>`;
    return ["p", "q"].map((id) => {
      const box = element(id).getBoundingClientRect();
      return document.elementFromPoint(box.left + 101, box.top + 15).id;
    });
  });

  run("innerText", ({ root, element }) => {
    root.innerHTML = `<style>${SHEET} #q::first-letter { float: left }</style>
      <p id=p>1<span>11</span></p><p id=q>1<span>11</span></p>`;
    return ["p", "q"].map((id) => element(id).innerText);
  });

  // The letter inherits from the box around its text, and one without a box from the block. Chrome gives a text that
  // has come its letter with the next layout, and not for a read of the style.
  run("the style of a letter", ({ root, element }) => {
    root.innerHTML = `<style>
        #p { font-size: 16px; width: 200px } #s { font-size: 32px }
        #p::first-letter { font-size: 2em; padding-left: 10%; float: left }
      </style><p id=p><span id=s>11</span></p>`;
    const p = element("p");
    const s = element("s");
    const values = (e) => {
      const style = getComputedStyle(e, "::first-letter");
      return [style.fontSize, style.paddingLeft, style.display];
    };
    const record = { "of the block": values(p), "of the inline box": values(s) };
    s.style.fontSize = "8px";
    record["in another size"] = values(p);
    s.textContent = "";
    record["without a text"] = values(p);
    s.textContent = "11";
    p.getBoundingClientRect();
    record["with a text again"] = values(p);
    p.style.display = "none";
    record["without a box"] = values(p);
    p.style.display = "inline";
    record["in an inline box"] = values(p);
    return record;
  });

  // The left and the right half of the letter and of what comes after it, but not of generated text, where a Page gives
  // the start of the element and Chrome that of the text in it.
  run("carets", ({ root, element }) => {
    const record = {};
    for (const letter of ["color: red", "float: left"]) {
      root.innerHTML = `<style>
          p { margin: 0; ${TEXT} } p::first-letter { ${letter} } #q::before { content: "11" }
        </style><p id=p>11</p><br><p id=q>11</p>`;
      const values = [];
      for (const [id, counts] of [
        ["p", [0.25, 0.75, 1.25, 1.75]],
        ["q", [0.25, 0.75]],
      ]) {
        const box = element(id).getBoundingClientRect();
        const text = element(id).firstChild;
        for (const count of counts) {
          const caret = document.caretPositionFromPoint(box.left + count * one, box.top + 15);
          if (!caret) {
            values.push(null);
            continue;
          }
          const node = caret.offsetNode === text ? "the text" : caret.offsetNode.id || caret.offsetNode.nodeName;
          const rect = caret.getClientRect();
          const place = rect && Math.round((rect.left - box.left) / one);
          values.push([node, caret.offset, place]);
        }
      }
      record[letter] = values;
    }
    return record;
  });

  // The quotes that take the place of others, one of which is what the others have after their letter.
  run("other quotes", ({ root, element }) => {
    const record = {};
    for (const [before, after] of [
      ["11", "1"],
      ["111", "1"],
      ["1", "11"],
    ]) {
      const values = [];
      for (const id of ["p", "s"]) {
        root.innerHTML = `<style>${SHEET} #s::before { content: open-quote }</style><p id=p><span id=s></span></p>`;
        element(id).style.quotes = `"${before}" "1"`;
        values.push(read(element("p")));
        element(id).style.quotes = `"${after}" "1"`;
        values.push(read(element("p")));
      }
      record[`${before} to ${after}`] = values;
    }
    return record;
  });

  // A tab in a letter goes by the font of the block, which has no width here.
  run("a tab in a letter", ({ root, element }) => {
    const values = [];
    for (const letter of ["float: left", "color: red"]) {
      for (const size of [0, 20]) {
        root.innerHTML = `<style>
            p { white-space: pre; font-size: ${size}px } p::first-letter { ${letter}; ${TEXT} }
          </style><p id=p>\t1</p>`;
        const parts = rects(element("p").firstChild, 0, 2);
        const left = Math.min(...parts.map((rect) => rect.left));
        values.push(Math.max(...parts.map((rect) => rect.right)) - left > 1.5 * one);
      }
    }
    return values;
  });

  // The ranges of the text that are highlighted at each of its characters. The rest of the text takes a range's offsets
  // for its own, and only a letter that shows has a highlight.
  run("highlights from points", ({ root, element }) => {
    const record = {};
    for (const [block, letter] of [
      ["color: red", "color: red"],
      ["color: red", "visibility: hidden"],
      ["visibility: hidden", "visibility: visible"],
    ]) {
      root.innerHTML = `<style>p { margin: 0; ${TEXT}; ${block} } p::first-letter { ${letter} }</style><p id=p>111</p>`;
      const text = element("p").firstChild;
      const names = new Map();
      for (const [start, end] of [
        [0, 1],
        [1, 2],
        [1, 3],
        [0, 3],
      ]) {
        const range = document.createRange();
        range.setStart(text, start);
        range.setEnd(text, end);
        const highlight = new Highlight(range);
        names.set(highlight, `${start}-${end}`);
        CSS.highlights.set(`from-${start}-to-${end}`, highlight);
      }
      const box = element("p").getBoundingClientRect();
      record[`${block}; the letter ${letter}`] = [0.5, 1.5, 2.5].map((count) =>
        CSS.highlights
          .highlightsFromPoint(box.left + count * one, box.top + 15)
          .map((hit) => names.get(hit.highlight))
          .sort()
          .join(" "),
      );
      CSS.highlights.clear();
    }
    return record;
  });

  return JSON.stringify(cases);
})();
