// The text beside the markers of list items, which tests/test_page_layout.py runs in the Page program and compares with
// what Chrome 157 gave for the same script, in tests/data/list_cases.json. Its value is the record as JSON: what each
// case gave, by name. No case has a value that a font decides: every line has a `line-height`, a text is read where it
// starts, and the room of a marker is told by its text and not by a number.

(() => {
  const cases = {};
  const run = (name, f) => {
    const root = document.createElement("div");
    root.style.cssText = "width: 500px; display: flow-root; font-size: 20px; line-height: 30px";
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    try {
      cases[name] = f({ root, element });
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // Each item is number 1. The first `s` is as wide as the marker of such an item, and the second as one at the end of a
  // line, where its space takes no room.
  const SHEET = `<style>
    ol, ul { margin: 0; padding: 0 40px; width: 300px }
    p { margin: 0 }
    i { display: inline-block; vertical-align: top; width: 10px; height: 10px }
    s { text-decoration: none; white-space: pre; font-variant-numeric: tabular-nums }
  </style><div><s>1. </s><br><s>1.</s></div>`;
  const near = (v) => Math.round(v * 10) / 10 || 0;
  // A length, or how much longer than the marker it is. Those that hold no marker are shorter than one.
  const apart = (root, v) => {
    const [marker, bare] = [...root.querySelectorAll("s")].map((s) => s.getBoundingClientRect().width);
    if (v > marker - 0.1) {
      return `marker + ${near(v - marker)}`;
    }
    return Math.abs(v - bare) < 0.1 ? "marker without its space" : `${near(v)}`;
  };
  // Where an item is and how high, then how far from the item's start edge each text and block in it starts, and how far
  // down each box in it is.
  const read = (root, item) => {
    const box = item.getBoundingClientRect();
    const rtl = getComputedStyle(item).direction === "rtl";
    const start = (r) => apart(root, rtl ? box.right - r.right : r.left - box.left);
    const record = [`${near(box.top - item.parentNode.getBoundingClientRect().top)} ${near(box.height)}`];
    const walker = document.createTreeWalker(item);
    while (walker.nextNode()) {
      const node = walker.currentNode;
      const range = document.createRange();
      range.selectNodeContents(node);
      const [r] = (node.nodeType === Node.TEXT_NODE ? range : node).getClientRects();
      if (r && node.nodeType === Node.TEXT_NODE) {
        record.push(`${node.data} ${start(r)}`);
      } else if (r && node.localName === "p") {
        record.push(`p ${start(r)}, ${near(r.top - box.top)} down`);
      } else if (r && node.localName === "i") {
        record.push(`i ${near(r.top - box.top)} down`);
      }
    }
    return record.join("; ");
  };
  const all = (root) => [...root.querySelectorAll("li")].map((item) => read(root, item));

  const ITEMS = [
    "<li value=1>text<i></i></li>",
    "<li value=1 style='text-indent: 8px'>text<i></i></li>",
    "<li value=1><b>text</b><i></i></li>",
    "<li value=1>text<br>more<i></i></li>",
    "<li value=1><p>block<i></i></p></li>",
    "<li value=1 style='text-indent: 8px'><p>block<i></i></p></li>",
    "<li value=1>text<i></i><p>block</p>after<i></i></li>",
    "<li value=1 style='text-indent: 8px'>text<i></i><p>block</p>after<i></i></li>",
    "<li value=1></li>",
  ].join("");
  for (const direction of ["ltr", "rtl"]) {
    for (const position of ["outside", "inside"]) {
      run(`${position} markers, ${direction}`, ({ root }) => {
        root.innerHTML = `${SHEET}<ol dir=${direction} style="list-style-position: ${position}">${ITEMS}</ol>`;
        return all(root);
      });
    }
  }

  // An outside marker is on no line, whatever it shows.
  run("other outside markers", ({ root }) => {
    root.innerHTML = `${SHEET}<ul>${["disc", "square", "upper-roman", "'- '", "none"]
      .map((type) => `<li style="list-style-type: ${type}">text<i></i></li>`)
      .join("")}</ul>`;
    return all(root);
  });

  // The widths that content gives an item.
  run("the room of a marker", ({ root }) => {
    const widths = (style, content) => {
      root.innerHTML = `${SHEET}<ol><li value=1 style="${style}">${content}</li></ol>`;
      return apart(root, root.querySelector("li").getBoundingClientRect().width);
    };
    const record = [];
    for (const position of ["outside", "inside"]) {
      for (const width of ["min-content", "max-content"]) {
        for (const content of ["<i></i>", "<p style='width: 10px'></p>"]) {
          record.push(widths(`list-style-position: ${position}; width: ${width}`, content));
        }
      }
    }
    return record;
  });

  run("a change of a marker", ({ root, element }) => {
    root.innerHTML = `${SHEET}<ol><li id=item value=1>text<i></i></li><li id=next value=1>text<i></i></li></ol>`;
    const item = element("item");
    const record = [all(root)];
    const change = (f) => {
      f();
      record.push(all(root));
    };
    change(() => (item.style.listStylePosition = "inside"));
    change(() => (item.style.listStyleType = "none"));
    change(() => (item.style.listStylePosition = ""));
    change(() => (item.style.listStyleType = ""));
    const block = document.createElement("p");
    block.textContent = "block";
    change(() => item.prepend(block));
    change(() => (item.style.listStylePosition = "inside"));
    change(() => (block.style.display = "none"));
    change(() => (item.style.listStylePosition = ""));
    change(() => (item.style.display = "block"));
    change(() => (item.style.display = ""));
    change(() => (item.firstChild.nextSibling.data = "other"));
    return record;
  });

  return JSON.stringify(cases);
})();
