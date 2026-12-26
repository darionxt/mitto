// Columns, which tests/test_page_columns.py runs in the Page program and compares with what Chrome 157 gave for the
// same script, in tests/data/column_cases.json. Its value is the record as JSON: what each case gave, by name. No case
// has text but for list markers, only lines that a `br` makes, or a scrollbar. Where the rects of an inline box are
// read, its font has no size, as each platform has another one.

(() => {
  const cases = {};
  const run = (name, f) => {
    const root = document.createElement("div");
    root.style.cssText = "width: 600px; display: flow-root; position: relative; line-height: 20px";
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    const from = () => root.getBoundingClientRect();
    const text = ({ left, top }, rect) => `${rect.width}x${rect.height}@${rect.left - left},${rect.top - top}`;
    // Where each part of an element is in the root, and then the rect around them if there are more than one.
    const rects = (e) => {
      const parts = [...e.getClientRects()].map((rect) => text(from(), rect));
      return parts.join(" ") + (parts.length === 1 ? "" : ` = ${text(from(), e.getBoundingClientRect())}`);
    };
    // What `f` gives for each element that has an ID, in their order.
    const each = (f) => Object.fromEntries([...root.querySelectorAll("[id]")].map((e) => [e.id, f(e)]));
    // The elements at points of the root, the topmost first.
    const at = (...points) => {
      const name = (e) => e.id || e.localName;
      const { left, top } = from();
      return points.map(([x, y]) => document.elementsFromPoint(left + x, top + y).map(name).join(",")).join(" | ");
    };
    try {
      cases[name] = f({ root, element, rects, each, at });
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // A case of markup alone.
  const places = (name, markup, also = () => "") =>
    run(name, ({ root, rects, each }) => {
      root.innerHTML = markup;
      return each((e) => `${rects(e)}${also(e)}`);
    });
  const offsets = (e) =>
    ` ${e.offsetWidth}x${e.offsetHeight}@${e.offsetLeft},${e.offsetTop} ${e.offsetParent?.id ?? ""}`;
  const client = (e) => ` ${e.clientWidth}x${e.clientHeight} ${e.scrollWidth}x${e.scrollHeight}`;
  // Three columns of 100 pixels with gaps of 10, which are filled one after the other if a height is given.
  const columns = (content, style = "height: 100px") =>
    `<div id=columns style="columns: 3; column-gap: 10px; column-fill: auto; width: 320px; ${style}">${content}</div>`;
  const balanced = (content, style = "") => columns(content, `column-fill: balance; ${style}`);
  const box = (id, style, content = "") => `<div id=${id} style="${style}">${content}</div>`;
  const lines = (count) => "<br>".repeat(count);

  places(
    "blocks over columns",
    columns(
      box("first", "height: 60px") +
        box("broken", "height: 150px; border: 3px solid; padding: 5px", box("inner", "height: 120px")) +
        box("last", "height: 20px"),
    ),
    (e) => offsets(e) + client(e),
  );
  places(
    "more content than columns",
    columns(box("tall", "height: 450px") + box("next", "height: 10px; width: 50%")),
    (e) => offsets(e) + client(e),
  );
  run("columns in a scrolled box", ({ root, element, rects, each, at }) => {
    root.innerHTML = box("scroller", "height: 60px; overflow: hidden", columns(
      box("a", "height: 130px; position: relative",
        box("positioned", "position: absolute; top: 125px; left: 5px; width: 20px; height: 10px")) +
        box("b", "height: 120px"),
    ));
    element("scroller").scrollTop = 20;
    return [
      each((e) => rects(e) + offsets(e)),
      at([50, 10], [50, 59], [120, 8], [160, 8], [160, 15], [270, 25], [270, 35], [105, 10]),
    ];
  });
  run("scrolled columns", ({ root, element, rects, each, at }) => {
    root.innerHTML = columns(
      box("a", "height: 260px") + box("b", "height: 190px; position: relative"), "height: 100px; overflow: hidden");
    element("columns").scrollLeft = 115;
    return [
      each((e) => rects(e) + offsets(e) + client(e)),
      at([50, 50], [100, 50], [150, 50], [150, 70], [310, 10], [318, 10]),
    ];
  });
  places("margins at breaks", columns(
    box("a", "height: 90px; margin-bottom: 30px") + box("b", "height: 50px; margin-top: 20px") +
      box("c", "height: 40px; margin: 20px 0") + box("d", "height: 10px"),
  ));
  places("cloned decorations", columns(
    box("a", "height: 40px") +
      box("b", "box-decoration-break: clone; border: 4px solid; padding: 6px", box("inner", "height: 130px")),
  ));

  places("balanced columns", balanced(
    box("a", "height: 40px") + box("b", "height: 70px") + box("c", "height: 100px") + box("d", "height: 30px"),
  ), offsets);
  places("balanced columns of boxes that stay whole", balanced(
    ["a", "b", "c", "d", "e"].map((id) => box(id, "break-inside: avoid; height: 35px; margin-bottom: 5px")).join(""),
  ));
  places("balanced columns in a limited height", balanced(box("a", "height: 700px"), "max-height: 150px"));
  places("forced breaks", balanced(
    box("a", "height: 20px") + box("b", "height: 30px; break-before: column") +
      box("c", "height: 10px; break-after: column") + box("d", "height: 50px") + box("e", "height: 15px"),
  ));
  places("forced breaks beside boxes that stay whole", balanced(
    box("a", "height: 10px; break-after: column") + box("b", "contain: size; height: 20px") +
      box("c", "contain: size; height: 30px; break-before: column") +
      box("d", "overflow: hidden; height: 40px; break-before: column") + box("e", "height: 15px; break-before: column"),
  ));
  places("a forced break in a box that stays whole", columns(
    box("a", "height: 10px") + box("b", "contain: size; height: 20px", box("in", "height: 5px; break-before: column")) +
      box("c", "height: 30px"),
  ));
  places("avoided breaks", columns(
    box("a", "height: 50px") + box("b", "height: 30px; break-after: avoid") + box("c", "height: 40px") +
      box("d", "height: 50px") + box("e", "height: 20px; break-before: avoid"),
  ));

  places("lines", columns(
    box("a", "", lines(3)) + box("b", "orphans: 3; widows: 1", lines(4)) + box("c", "orphans: 1; widows: 3", lines(5)),
    "height: 90px",
  ));
  places("inline boxes over columns", columns(
    `${lines(3)}<span id=span style="padding: 0 7px; border: 1px solid"
      ><b id=before style="display: inline-block; width: 30px; height: 20px; vertical-align: top"></b><br
      ><b id=wide style="display: inline-block; width: 70px; height: 50px; vertical-align: top"></b><br
      ><b id=after style="display: inline-block; width: 20px; height: 10px; vertical-align: top"></b></span>`,
    "height: 90px; font-size: 0",
  ), offsets);

  places("spanners", balanced(
    box("a", "height: 90px") + box("across", "column-span: all; height: 25px; margin: 10px 0") +
      box("b", "height: 60px") + box("last", "column-span: all; height: 5px"),
  ), offsets);
  places("a spanner in a block", balanced(
    box("outer", "border: 2px solid; padding: 3px; margin: 4px",
      box("a", "height: 50px") + box("across", "column-span: all; height: 25px; width: 200px; margin: 0 auto") +
        box("b", "height: 80px")),
  ), offsets);
  places("spanners in columns of a height", columns(
    box("a", "height: 180px") + box("across", "column-span: all; height: 30px") + box("b", "height: 200px"),
    "height: 150px",
  ));
  places("boxes that are no spanners", balanced(
    box("float", "float: left; width: 50px; height: 40px", box("floated", "column-span: all; height: 10px")) +
      box("root", "display: flow-root; height: 60px", box("held", "column-span: all; height: 10px")),
  ));

  places("floats over columns", columns(
    box("a", "height: 60px") + box("float", "float: left; width: 30px; height: 90px") +
      box("whole", "float: right; width: 20px; height: 70px; break-inside: avoid") +
      box("beside", "height: 100px; display: flow-root") + box("below", "clear: both; height: 10px"),
  ));
  places("the shape of a broken float", columns(
    `<div style="height: 50px"></div>
     <div id=float style="float: left; width: 60px; height: 100px; shape-outside: polygon(0 0, 100% 0, 0 100%)"></div>
     ${["a", "b", "c", "d", "e"].map((id) => `<b id=${id} style="display: inline-block; width: 30px; height: 20px;
       vertical-align: top"></b><br>`).join("")}`,
  ));

  const child = (id, style) => box(id, `position: absolute; ${style}`);
  places("positioned boxes over columns", columns(
    box("a", "height: 60px") +
      box("relative", "position: relative; height: 80px",
        child("top", "top: 0; width: 20px; height: 100px") +
          child("bottom", "bottom: 0; right: 0; width: 30px; height: 30px") +
          child("size", "inset: 10px 40px 20px 30px") + child("static", "width: 10px; height: 10px")),
  ), offsets);
  places("positioned boxes that make columns", columns(
    box("relative", "position: relative; height: 30px",
      child("far", "top: 520px; width: 20px; height: 150px") +
        child("before", "top: -15px; left: 5px; width: 5px; height: 30px")),
  ), client);
  places("positioned boxes of other boxes", columns(
    box("a", "height: 130px") + child("of_root", "width: 20px; height: 150px") +
      child("of_root_top", "top: 5px; left: 7px; width: 10px; height: 10px") +
      box("transformed", "transform: translate(3px, 4px); height: 20px",
        box("fixed", "position: fixed; top: 10px; left: 2px; width: 15px; height: 90px")),
  ), offsets);
  places("positioned boxes in balanced columns", balanced(
    box("relative", "position: relative; height: 90px",
      child("tall", "top: 0; width: 20px; height: 180px") +
        child("late", "top: 60px; left: 30px; width: 9px; height: 10px")),
  ), offsets);
  places("positioned boxes and spanners", balanced(
    box("relative", "position: relative",
      box("a", "height: 60px") + child("over", "top: 10px; width: 20px; height: 100px") +
        box("across", "column-span: all; height: 20px", child("in_spanner", "bottom: 0; width: 10px; height: 10px")) +
        box("b", "height: 90px")),
  ), offsets);
  places("a positioned box of an inline box", columns(
    `${lines(4)}<span id=span style="position: relative">${lines(2)}<b id=in_span
      style="position: absolute; top: 5px; left: 3px; width: 10px; height: 40px"></b></span>`,
    "height: 90px; font-size: 0",
  ));
  places("anchors in columns", columns(
    box("a", "height: 80px") + box("anchor", "anchor-name: --a; height: 50px; width: 40px") +
      box("relative", "position: relative; height: 40px",
        child("below", "position-anchor: --a; top: anchor(bottom); left: anchor(right); width: 10px; height: 10px")),
  ));

  places("columns in columns", columns(
    box("a", "height: 40px") +
      box("inner", "columns: 2; column-gap: 10px",
        box("b", "height: 90px") + box("across", "column-span: all; height: 10px") + box("c", "height: 140px")) +
      box("d", "height: 30px"),
  ), offsets);
  places("positioned boxes in columns in columns", columns(
    box("a", "height: 40px") +
      box("inner", "columns: 2; column-gap: 10px; column-fill: auto; height: 90px",
        box("relative", "position: relative; height: 150px", child("p", "top: 20px; width: 9px; height: 120px"))),
  ), offsets);
  places("rows of columns", columns(
    box("a", "height: 330px") + box("b", "height: 20px"),
    "height: auto; column-height: 50px; column-wrap: wrap; row-gap: 5px",
  ), client);

  places(
    "columns from the right",
    columns(box("a", "height: 130px; width: 40px"), "height: 60px; direction: rtl"),
    offsets,
  );
  places("columns of vertical lines", `
    <div id=columns style="columns: 2; column-gap: 10px; column-fill: auto; writing-mode: vertical-rl; width: 100px;
      height: 130px">${box("a", "block-size: 150px; inline-size: 20px") + box("b", "block-size: 10px")}</div>`,
    offsets,
  );

  run("elements at a point", ({ root, at }) => {
    const content = (style) => {
      root.innerHTML = columns(
        box("a", "height: 60px") +
          box("broken", `height: 150px; ${style}`,
            box("inner", "height: 70px; width: 50px") + box("end", "height: 10px")) +
          box("across", "column-span: all; height: 20px") + box("b", "height: 10px"),
        "height: 120px",
      );
      return at([10, 30], [10, 80], [70, 80], [105, 80], [120, 5], [120, 15], [120, 60], [230, 5], [10, 110]);
    };
    return {
      plain: content(""),
      relative: content("position: relative"),
      layered: content("position: relative; z-index: 1"),
      moved: content("transform: translate(5px, 10px)"),
      clipped: content("overflow: clip"),
      transparent: content("pointer-events: none"),
    };
  });

  run("columns that stay whole in a broken box", ({ root, rects, each, at }) => {
    const content = (style) => {
      root.innerHTML = columns(
        box("broken", `height: 150px; ${style}`,
          box("a", "height: 110px") +
            box("whole", "columns: 2; column-gap: 0; column-fill: auto; height: 20px; overflow: hidden",
              box("layer", "position: relative; height: 30px"))),
      );
      return [each(rects), at([10, 30], [120, 5], [120, 15], [170, 15], [170, 25], [120, 35], [120, 60])];
    };
    return {
      relative: content("position: relative"),
      moved: content("transform: translate(5px, 0)"),
      clipped: content("overflow: clip"),
    };
  });

  // The parts of a box with a transform are hit from the first to the last, though the last is painted on top.
  run("parts that overlap", ({ root, at }) => {
    const content = (style, width) => {
      root.innerHTML = columns(
        box("wide", style, box("a", `height: 100px; width: ${width}`) + box("b", `height: 100px; width: ${width}`)),
        "columns: 2; column-gap: 0; width: 200px; height: 100px",
      );
      const { left, top } = root.getBoundingClientRect();
      const first = [50, 150, 250].map((x) => document.elementFromPoint(left + x, top + 50).id);
      return [first.join(" "), at([50, 50], [150, 50], [250, 50])];
    };
    return {
      scaled: content("transform: scaleX(2); transform-origin: 0 0", "100px"),
      relative: content("position: relative", "200px"),
    };
  });

  run("sizes in a style", ({ root, each }) => {
    root.innerHTML = columns(
      box("a", "height: 60px") + box("b", "height: 90px; padding: 10%; margin-left: 5%") +
        box("c", "position: relative; height: 50%; top: 10%",
          child("d", "inset: 10px auto auto 20%; width: 50%; height: 100%")) +
        box("e", "column-span: all; width: 50%; margin: 0 auto; height: 10px"),
    );
    const names = "width height padding-top margin-left top left bottom column-count column-width".split(" ");
    return each((e) => names.map((name) => getComputedStyle(e).getPropertyValue(name)).join(" "));
  });

  // A marker is left of its item, whose left edge is 10 pixels from that of its column. It has the item's line height.
  const list = (content) => `<ul id=list style="margin: 0; padding: 0 0 0 10px; list-style: 'WWWW'">${content}</ul>`;
  const item = (content, style = "") => `<li id=item style="${style}">${content}</li>`;
  const markers = (name, content, ...points) =>
    run(name, ({ root, rects, each, at }) => {
      root.innerHTML = columns(content);
      return { ...each(rects), at: at(...points) };
    });
  markers("a list item without lines over columns", list(item(box("a", "height: 110px"))), [7, 10], [117, 10], [117, 30]);
  markers("a list item whose line is in the next column", list(item(`${box("a", "height: 110px")}<br>`)),
    [7, 10], [117, 5], [117, 25]);
  markers("a list item over columns that begins with a line", list(item(lines(7))), [7, 10], [7, 30], [117, 10]);
  markers("a list item pushed to the next column",
    box("a", "height: 90px") + list(item(lines(2), "break-inside: avoid")), [7, 95], [117, 10], [117, 30]);
  markers("a list item with columns", list(item(lines(4), "columns: 2; column-gap: 10px")), [7, 10], [7, 30]);
  markers("a list item with columns that begins with a spanner",
    list(item(`${box("a", "column-span: all; padding-top: 15px", "<br>")}${lines(2)}`, "columns: 2")), [7, 10], [7, 25]);
  markers("a list item with columns and no line", list(item(box("a", "height: 10px"), "columns: 1")), [7, 5], [7, 15]);

  // Tables. Their cells are 10 pixels wide or more, and have no padding.
  const filler = (height) => `<div style="width: 10px; height: ${height}px"></div>`;
  const cell = (id, height, content = filler(height), style = "", attributes = "") =>
    `<td id=${id} style="padding: 0; ${style}" ${attributes}>${content}`;
  const row = (id, ...cells) => `<tr id=${id}>${cells.join("")}</tr>`;
  const table = (content, style = "", spacing = 4) =>
    `<table id=table style="border-spacing: ${spacing}px; ${style}">${content}</table>`;
  places("a table over columns", columns(
    box("before", "height: 30px") + table(
      `<tbody id=one>${row("r1", cell("c1", 40), cell("c2", 20))}${row("r2", cell("c3", 60), cell("c4", 10))}</tbody>
       <tbody id=two>${row("r3", cell("c5", 25), cell("c6", 25))}${row("r4", cell("c7", 15))}</tbody>`,
      "border: 3px solid; padding: 5px") + box("after", "height: 10px"),
  ), offsets);
  places("cells that go on in other columns", columns(
    table(row("r1", cell("c1", 250), cell("c2", 30), cell("c3", 130)) + row("r2", cell("c4", 20)),
      "border: 2px solid"),
  ), offsets);
  places("a table with collapsed borders over columns", columns(
    table(row("r1", cell("c1", 60, undefined, "border: 4px solid"), cell("c2", 60, undefined, "border: 10px solid")) +
      row("r2", cell("c3", 60, undefined, "border: 6px solid"), cell("c4", 20)) +
      row("r3", cell("c5", 60), cell("c6", 60)),
    "border-collapse: collapse; border: 8px solid"),
  ), offsets);
  places("cells of several rows over columns", columns(
    table(
      row("r1", cell("c1", 180, undefined, "", "rowspan=3"), cell("c2", 50)) + row("r2", cell("c3", 50)) +
        row("r3", cell("c4", 50)) + row("r4", cell("c5", 30), cell("c6", 30)),
    ),
  ), offsets);
  places("captions over columns", columns(
    box("before", "height: 40px") + table(
      `<caption id=top style="margin-bottom: 5px">${box("t", "height: 80px")}</caption>
       <caption id=bottom style="caption-side: bottom; margin-top: 7px">${box("b", "height: 90px")}</caption>
       ${row("r1", cell("c1", 30))}${row("r2", cell("c2", 30))}`,
      "border: 1px solid"),
  ), offsets);
  places("the columns of a table over columns", columns(
    box("before", "height: 50px") + table(
      `<colgroup id=group><col id=first style="width: 20px"><col id=second style="width: 30px"></colgroup>
       <col id=third><col id=missing>
       <tbody>${row("r1", cell("c1", 60), cell("c2", 10), cell("c3", 10))}${row("r2", cell("c4", 80))}</tbody>
       <tbody>${row("r3", cell("c5", 30))}</tbody>`,
      "border: 2px solid; padding: 3px"),
  ), (e) => (e.offsetParent ? offsets(e) : ""));
  places("rows that grow at breaks", columns(
    table(
      row("r1", cell("c1", 50)) +
        row("r2", cell("c2", 0, box("whole", "height: 60px; break-inside: avoid")), cell("c3", 70)) +
        row("r3",
          cell("c4", 0, box("a", "height: 40px") + box("b", "height: 30px; break-before: column")), cell("c5", 5)),
    ),
  ), offsets);
  places("breaks that a table forces or avoids", columns(
    table(
      `<tbody id=one>${row("r1", cell("c1", 20))}${row("r2", cell("c2", 20, undefined, "break-after: column"))}</tbody>
       <tbody id=two style="break-inside: avoid">${row("r3", cell("c3", 45))}${row("r4", cell("c4", 45))}</tbody>
       <tbody id=three style="break-before: avoid">${row("r5", cell("c5", 10))}</tbody>`,
    ),
  ), offsets);
  places("rows that stay whole", columns(
    table([1, 2, 3, 4, 5].map((i) =>
      `<tr id=r${i} style="break-inside: avoid">${cell(`c${i}`, 35)}${cell(`d${i}`, 10)}</tr>`).join("")),
  ), offsets);
  places("a table in balanced columns", balanced(
    table([1, 2, 3, 4, 5, 6].map((i) => row(`r${i}`, cell(`c${i}`, 10 * i))).join(""), "border: 1px solid"),
  ), offsets);
  places("tables with a height over columns", columns(
    table(row("r1", cell("c1", 10)) + `<tr id=r2 style="height: 50%">${cell("c2", 10)}</tr>`, "height: 170px"),
  ), offsets);
  places("a table in a cell over columns", columns(
    table(row("r1", cell("c1", 30), cell("c2", 0, `<table id=inner style="border-spacing: 2px; border: 1px solid">
      ${row("i1", cell("j1", 70))}${row("i2", cell("j2", 70))}</table>`)) + row("r2", cell("c3", 20))),
  ), offsets);
  places("aligned cells over columns", columns(
    table(["baseline", "top", "middle", "bottom"].map((align) =>
      cell(align, 0, box(`${align}-box`, "width: 10px; height: 30px"), `vertical-align: ${align}`)).join("") +
      cell("tall", 160)),
  ));
  places("percentages in cells over columns", columns(
    table(row("r1", cell("c1", 140), cell("c2", 0, box("half", "height: 50%; width: 10px"), "height: 100%"))),
  ), offsets);
  places("boxes out of flow in a broken table", columns(
    table(
      row("r1", cell("c1", 0, box("float", "float: left; width: 10px; height: 130px") + box("a", "height: 20px"))) +
        `<tr id=r2 style="position: relative">${cell("c2", 0, box("b", "height: 90px") +
          child("bottom", "bottom: 0; width: 8px; height: 20px") + child("static", "width: 6px; height: 6px"))}</tr>`,
      "position: relative"),
  ), offsets);
  places("collapsed rows and columns over columns", columns(
    table(
      `<col id=gone style="visibility: collapse"><col id=kept>` + row("r1", cell("c1", 60), cell("c2", 60)) +
        `<tr id=r2 style="visibility: collapse">${cell("c3", 60)}${cell("c4", 60)}</tr>` +
        row("r3", cell("c5", 60), cell("c6", 60)),
    ),
  ), (e) => (e.offsetParent ? offsets(e) : ""));
  places("cloned decorations of a table", columns(
    table(
      row("r1", cell("c1", 80)) + row("r2", cell("c2", 60, undefined, "border: 2px solid; box-decoration-break: clone")),
      "border: 5px solid; padding: 3px; box-decoration-break: clone",
    ),
  ), offsets);
  places("a table from right to left over columns", columns(
    table(
      `<col id=first style="width: 20px"><col id=second>` + row("r1", cell("c1", 70), cell("c2", 30)) +
        row("r2", cell("c3", 70)),
    ),
    "height: 100px; direction: rtl",
  ), (e) => (e.offsetParent ? offsets(e) : ""));
  places("vertical tables over columns", ["vertical-lr", "vertical-rl"].map((mode, i) =>
    `<div style="writing-mode: ${mode}; columns: 3; column-gap: 10px; column-fill: auto; width: 100px; height: 320px">
      <table id=table${i} style="border-spacing: 4px; border: 2px solid"><col id=col${i}>
        ${row(`r${i}`, cell(`c${i}`, 0, box(`a${i}`, "width: 90px; height: 10px")))}
        ${row(`s${i}`, cell(`d${i}`, 0, box(`b${i}`, "width: 60px; height: 20px")))}</table></div>`).join(""),
    (e) => (e.offsetParent ? offsets(e) : ""));
  run("hits in a table over columns", ({ root, at }) => {
    root.innerHTML = columns(
      table(row("r1", cell("c1", 60), cell("c2", 20)) + row("r2", cell("c3", 90), cell("c4", 90)), "", 5),
    );
    return at([10, 10], [25, 50], [10, 70], [10, 90], [120, 10], [135, 40], [120, 68], [10, 2]);
  });
  const repeated = (tag, id, height) =>
    `<${tag} id=${id} style="break-inside: avoid">${row(`${id}-row`, cell(`${id}-cell`, height))}</${tag}>`;
  const sections = (style = "", content = [1, 2, 3, 4].map((i) => row(`r${i}`, cell(`c${i}`, 50))).join("")) =>
    table(`${repeated("thead", "head", 15)}${repeated("tfoot", "foot", 10)}<tbody id=body>${content}</tbody>`, style);
  places("a repeated header and footer", columns(sections("border: 2px solid"), "height: 100px; columns: 4"), offsets);
  places("a header that is too tall to repeat", columns(
    table(`${repeated("thead", "head", 30)}<tbody>${row("r1", cell("c1", 180))}</tbody>`)), offsets);
  places("a header that may break", columns(
    table(`<thead id=head>${row("h", cell("d", 15))}</thead><tbody>${row("r1", cell("c1", 180))}</tbody>`)), offsets);
  run("hits in a repeated header and footer", ({ root, at }) => {
    root.innerHTML = columns(sections(), "height: 100px; columns: 4");
    return at([6, 6], [17, 6], [80, 6], [88, 6], [99, 6], [171, 6], [253, 6], [6, 30], [88, 30], [6, 92], [88, 92],
      [171, 92], [253, 42], [253, 92]);
  });
  // The first column and the second, in the box that is moved by 30 pixels and right of it.
  run("moved boxes in a repeated header", ({ root, at, rects, element }) =>
    ["left: 30px; position: relative", "left: 30px; position: relative; z-index: 1", "transform: translateX(30px)",
      "left: 30px; position: absolute", "margin-left: 30px; contain: strict"].flatMap((style) =>
      ["", "transform: translate(0)", "opacity: 0.5", "overflow: clip"].map((around) => {
        root.innerHTML = columns(box("around", around, table(
          `<thead id=head style="break-inside: avoid">${row("h",
            cell("d", 0, box("moved", `width: 20px; height: 20px; ${style}`, filler(5)),
              "position: relative; width: 60px; height: 20px"))}</thead>
           ${row("r1", cell("c1", 60))}${row("r2", cell("c2", 60))}`,
        )));
        return `${rects(element("moved"))}; ${at([36, 6], [36, 20], [59, 6], [146, 6], [146, 20], [169, 6])}`;
      })));
  run("whole boxes in a repeated header", ({ root, at, rects, element }) =>
    ["<svg id=whole></svg>", "<canvas id=whole></canvas>", "<video id=whole></video>", "<input id=whole>",
      "<button id=whole></button>", "<fieldset id=whole></fieldset>", ...["contain: size", "overflow: clip",
        "overflow: hidden", "display: flex", "display: grid", "writing-mode: vertical-rl", "columns: 2"].map((style) =>
        `<div id=whole style="${style}"></div>`)].map((content) => {
      root.innerHTML =
        `<style>#whole { display: block; box-sizing: border-box; margin: 0; width: 50px; height: 20px }</style>` +
        columns(table(`<thead id=head style="break-inside: avoid">${row("h", cell("d", 0, content))}</thead>
          ${row("r1", cell("c1", 150))}`));
      return `${rects(element("whole"))}; ${at([10, 10], [120, 10])}`;
    }));
  run("a header that repeats less and less", ({ root, element, rects }) => {
    root.innerHTML = columns(sections(), "height: 100px; columns: 4");
    const record = [];
    for (const id of ["r4", "r3", "r2"]) {
      record.push(["table", "head", "head-cell", "foot"].map((name) => rects(element(name))).join("; "));
      element(id).remove();
    }
    record.push(["table", "head", "head-cell", "foot"].map((name) => rects(element(name))).join("; "));
    return record;
  });

  // A table that goes on in inner columns, which are balanced again there. The first try has made more copies of the
  // header and the footer than the table has parts in the end, and Chrome keeps them.
  run("copies of a header that a first try made", ({ root, element, rects }) => {
    const content = (style, inside, ...heights) => {
      const rows = heights.map((h, i) => `<tr style="break-inside: ${inside}">${cell(`c${i}`, h)}</tr>`).join("");
      root.innerHTML = columns(
        box("inner", `column-gap: 0; ${style}`, table(
          `<thead id=head style="break-inside: avoid">${row("h", cell("d", 5))}</thead>
           <tfoot id=foot style="break-inside: avoid">${row("f", cell("e", 5))}</tfoot><tbody>${rows}</tbody>`, "", 0)),
        "columns: 2; column-gap: 0; width: 600px; height: 100px",
      );
      return ["table", "head", "d", "foot"].map((id) => rects(element(id)));
    };
    return {
      whole: content("columns: 2", "avoid", ...Array(9).fill(20)),
      broken: content("columns: 2; height: 150px", "auto", 35, 15, 35, 15, 35, 15, 35, 15, 35),
      many: content("columns: 3; height: 130px", "auto", 20, 45, 10, 30, 20, 45, 10, 30, 20, 45, 10),
    };
  });
  // The first part of the nested table holds its caption alone, but only the first copy knows that.
  places("a column of a table in a repeated header", columns(
    table(
      `<thead id=head style="break-inside: avoid">${row("h", cell("d", 0,
        box("inner", "columns: 2; column-fill: auto; column-gap: 0; width: 100px; height: 30px",
          `<table id=nested style="border-spacing: 0"><caption id=caption>${filler(30)}</caption>
           <colgroup id=group><col id=col></colgroup>${row("nested-row", cell("nested-cell", 20))}</table>`)))}</thead>
       <tbody>${row("r1", cell("c1", 400))}</tbody>`, "", 0),
    "height: 200px",
  ));

  // One change after another, each read after its own layout.
  run("changes", ({ root, element, rects }) => {
    root.innerHTML = columns(
      box("a", "height: 60px") + box("float", "float: left; width: 20px; height: 70px") +
        box("b", "height: 90px; position: relative", child("p", "bottom: 0; width: 10px; height: 60px")) +
        box("across", "height: 20px") + box("c", "height: 40px"),
    );
    const ids = "columns a float b p across c".split(" ");
    const read = () => ids.map((id) => (element(id) ? rects(element(id)) : "-")).join("; ");
    const record = [read()];
    const style = (id, name, value) => {
      element(id).style[name] = value;
      record.push(read());
    };
    style("a", "height", "80px");
    style("a", "height", "30px");
    style("columns", "height", "70px");
    style("columns", "columnFill", "balance");
    style("columns", "height", "auto");
    style("across", "columnSpan", "all");
    style("p", "height", "200px");
    style("p", "bottom", "20px");
    style("b", "position", "static");
    style("columns", "columnCount", "2");
    style("b", "breakInside", "avoid");
    style("a", "breakAfter", "column");
    style("columns", "width", "210px");
    style("across", "columnSpan", "none");
    style("b", "position", "relative");
    element("float").remove();
    record.push(read());
    style("columns", "columns", "auto");
    style("columns", "columns", "4");
    element("columns").append(element("a"));
    record.push(read());
    return record;
  });

  return JSON.stringify(cases);
})();
