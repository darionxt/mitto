// The first letters of blocks, which tests/test_page_layout.py runs in the Page program and compares with what Chrome 157
// gave for the same script, in tests/data/first_letter_cases.json. Its value is the record as JSON: what each case gave,
// by name. No case has a value that a font decides: a text is told by how many times it is as wide as a "1", of which all
// of those that count consist.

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

  return JSON.stringify(cases);
})();
