// Tables, which tests/test_page_tables.py runs in the Page program and compares with what Chrome 157 gave for the same
// script, in tests/data/table_cases.json. Its value is the record as JSON: what each case gave, by name. No case has
// text or a scrollbar. The window's height decides a size in quirks mode alone, where percentages are taken of it.

(() => {
  const cases = {};
  const run = (name, f) => {
    const root = document.createElement("div");
    root.style.cssText = "width: 500px; display: flow-root; position: relative";
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    // The size of an element and its place in the root.
    const place = (e) => {
      const { left, top } = root.getBoundingClientRect();
      const rect = e.getBoundingClientRect();
      return `${rect.width}x${rect.height}@${rect.left - left},${rect.top - top}`;
    };
    // What `f` gives for each element that has an ID, in their order.
    const each = (f) => Object.fromEntries([...root.querySelectorAll("[id]")].map((e) => [e.id, f(e)]));
    try {
      cases[name] = f({ root, element, place, each });
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // Without the space and the padding of Chrome's sheet.
  const plain = "<style>table { border-spacing: 0 } td, th { padding: 0 }</style>";
  // A case of markup alone.
  const places = (name, markup, also = () => "") =>
    run(name, ({ root, place, each }) => {
      root.innerHTML = plain + markup;
      return each((e) => `${place(e)}${also(e)}`);
    });
  // A box of a size, which stands for the content of a cell.
  const box = (width, height, style = "") => `<div style="width: ${width}px; height: ${height}px; ${style}"></div>`;
  const cell = (id, width, height, attributes = "") => `<td id=${id} ${attributes}>${box(width, height)}</td>`;
  const offsets = (e) =>
    ` ${e.offsetWidth}x${e.offsetHeight}@${e.offsetLeft},${e.offsetTop} ${e.offsetParent?.id ?? ""}`;
  const client = (e) => ` ${e.clientLeft},${e.clientTop} ${e.clientWidth}x${e.clientHeight}`;

  // Chrome's own sheet, and the sizes that scripts read most.
  run("a table as it comes", ({ root, place, each }) => {
    root.innerHTML = `
      <table id=table><caption id=caption>${box(10, 7)}</caption>
        <thead id=head><tr id=row1><th id=a>${box(30, 10)}</th><th id=b>${box(20, 20)}</th></tr></thead>
        <tbody id=body><tr id=row2>${cell("c", 10, 10)}${cell("d", 40, 15)}</tr></tbody>
        <tfoot id=foot><tr id=row3>${cell("e", 5, 5, "colspan=2")}</tr></tfoot></table>
      <table id=bordered border=1 cellspacing=3 cellpadding=4 width=120><tr>${cell("f", 10, 10)}${cell("g", 20, 10)}
      </table>
      <table id=empty></table><table id=rowless><tbody id=rowless_body></table>`;
    return each((e) => place(e) + offsets(e) + client(e));
  });

  // Four columns in a table with a space of 4 and 6 pixels.
  const columns = (style, column = "") => `
    <table id=table style="border-spacing: 4px 6px; border: 2px solid; padding: 3px 5px; ${style}">
      <colgroup id=group><col id=one><col id=two span=2 style="${column}"></colgroup>
      <col id=four><col id=five>
      <tbody id=body><tr>${cell("a", 10, 10)}${cell("b", 20, 10)}${cell("c", 30, 10)}${cell("d", 40, 10)}</tr></tbody>
      <tbody><tr>${cell("e", 10, 20)}</tr></tbody></table>`;
  places("columns", columns(""), (e) => offsets(e) + client(e));
  places("columns from right to left", columns("direction: rtl"), offsets);
  places("columns in vertical-rl", columns("writing-mode: vertical-rl"), offsets);
  places("columns in vertical-lr from bottom to top", columns("writing-mode: vertical-lr; direction: rtl"), offsets);
  places("columns of which two collapse", columns("", "visibility: collapse"), offsets);
  places("columns with collapsed borders", columns("border-collapse: collapse", "border: 6px solid"), offsets);
  places(
    "columns without cells",
    `<table id=bare><colgroup id=bare_group><col id=bare_column style="width: 30px"></colgroup></table>
     <table id=wide style="width: 100px; height: 50px"><col id=wide_column></table>
     <table id=captioned><caption>${box(10, 20)}</caption><colgroup id=captioned_group span=2></colgroup>
       <tr>${cell("a", 10, 10)}${cell("b", 20, 10)}</tr></table>`,
    offsets,
  );
  places(
    "the widths of columns",
    `<table id=both><col id=wide style="width: 50px"><col id=share style="width: 25%"><tr>${cell("a", 10, 10)}
       ${cell("b", 20, 10)}</tr></table>
     <table id=stretched style="width: 300px"><col id=fixed style="width: 50px"><col id=percent style="width: 20%">
       <col id=auto><col id=other><tr>${cell("c", 10, 10)}${cell("d", 10, 10)}${cell("e", 10, 10)}
       ${cell("f", 30, 10)}</tr></table>
     <table id=group_wide><colgroup id=group style="width: 40px"><col id=in_group><col id=own style="width: 15px">
       </colgroup><tr>${cell("g", 10, 10)}${cell("h", 10, 10)}</tr></table>`,
  );

  const sides = "border-collapse: collapse; border";
  places(
    "collapsed borders",
    `<table id=table style="${sides}: 10px solid"><tr id=row1>${cell("a", 10, 10, "style='border: 4px solid'")}
       ${cell("b", 10, 10, "style='border: 6px solid'")}</tr>
       <tr id=row2>${cell("c", 10, 10, "style='border: 3px solid'")}${cell("d", 10, 10)}</tr></table>
     <table id=odd style="${sides}: 1px solid"><tr>${cell("e", 10, 10, "style='border: 5px solid'")}
       ${cell("f", 10, 10, "style='border: 3px solid'")}</tr></table>`,
    client,
  );
  places(
    "collapsed borders that another wins",
    `<table id=styles style="border-collapse: collapse"><tr>${cell("solid", 10, 10, "style='border: 4px solid'")}
       ${cell("double", 10, 10, "style='border: 4px double'")}${cell("hidden", 10, 10, "style='border: 1px hidden'")}
       ${cell("wide", 10, 10, "style='border: 8px solid'")}</tr></table>
     <table id=parts style="border-collapse: collapse"><col style="border: 6px solid"><col>
       <tbody id=body style="border: 4px solid"><tr id=row style="border: 2px solid">${cell("a", 10, 10)}
       ${cell("b", 10, 10)}</tr><tr>${cell("c", 10, 10)}${cell("d", 10, 10)}</tr></tbody></table>`,
    client,
  );
  places(
    "collapsed borders of spans",
    `<table id=table style="border-collapse: collapse"><tr id=row1>${cell("a", 10, 10, "rowspan=2")}
       ${cell("b", 10, 10, "colspan=2 style='border: 8px solid'")}</tr>
       <tr id=row2>${cell("c", 10, 10, "style='border: 2px solid'")}${cell("d", 10, 10)}</tr>
       <tr id=row3>${cell("e", 10, 10, "colspan=3 style='border-top: 12px solid'")}</tr></table>`,
    client,
  );
  places(
    "collapsed borders in other directions",
    ["direction: rtl", "writing-mode: vertical-rl", "writing-mode: vertical-lr; direction: rtl"]
      .map(
        (style, i) => `
        <table id=table${i} style="border-collapse: collapse; border-left: 12px solid; border-top: 6px solid; ${style}">
          <tr>${cell(`a${i}`, 10, 20, "style='border-right: 8px solid'")}${cell(`b${i}`, 30, 40)}</tr></table>`,
      )
      .join(""),
    client,
  );

  places(
    "spans of rows",
    `<table id=rest><tbody><tr id=row1>${cell("a", 10, 10, "rowspan=0")}${cell("b", 10, 10)}</tr>
       <tr id=row2>${cell("c", 10, 10)}</tr><tr id=row3>${cell("d", 10, 10)}</tr></tbody>
       <tbody><tr>${cell("e", 10, 10)}</tr></tbody></table>
     <table id=tall style="border-spacing: 2px">
       <tr id=tall1>${cell("f", 10, 100, "rowspan=3")}${cell("g", 10, 10)}</tr>
       <tr id=tall2>${cell("h", 10, 20)}</tr><tr id=tall3></tr></table>
     <table id=past><tr id=past1>${cell("i", 10, 40, "rowspan=65535")}${cell("j", 10, 10)}</tr></table>
     <table id=both><tr id=both1>${cell("k", 10, 50, "rowspan=2")}${cell("l", 10, 30, "rowspan=2")}
       ${cell("m", 10, 5)}</tr><tr id=both2 style="height: 10px">${cell("n", 10, 5)}</tr></table>`,
  );
  places(
    "spans of columns",
    `<table id=table><tr>${cell("a", 100, 10, "colspan=3")}</tr>
       <tr>${cell("b", 10, 10)}${cell("c", 20, 10)}${cell("d", 30, 10)}</tr></table>
     <table id=most><tr>${cell("e", 60, 10, "colspan=1001")}</tr><tr>${cell("f", 10, 10)}${cell("g", 20, 10)}</tr>
     </table>
     <table id=wide style="width: 200px"><tr>${cell("h", 10, 10, "colspan=2 style='width: 50%'")}${cell("i", 10, 10)}
       </tr><tr>${cell("j", 10, 10, "style='width: 30px'")}${cell("k", 10, 10)}${cell("l", 10, 10)}</tr></table>
     <table id=crossed><tr>${cell("m", 10, 10)}${cell("n", 10, 30, "rowspan=2")}</tr>
       <tr>${cell("o", 40, 10, "colspan=2")}</tr></table>`,
  );

  const collapsing = (row, section, style = "") => `
    <table id=table style="border-spacing: 3px; ${style}"><caption id=caption>${box(5, 5)}</caption>
      <tbody id=body1><tr id=row1>${cell("a", 10, 10)}${cell("b", 20, 40, "rowspan=2")}</tr>
      <tr id=row2 style="${row}">${cell("c", 30, 20)}</tr><tr id=row3>${cell("d", 10, 30)}</tr></tbody>
      <tbody id=body2 style="${section}"><tr id=row4>${cell("e", 50, 10)}</tr></tbody></table>
    <div id=after style="height: 1px"></div>`;
  places("a row that collapses", collapsing("visibility: collapse", ""));
  places("a section that collapses", collapsing("", "visibility: collapse"));
  places("a row and a section that collapse in a high table", collapsing("visibility: collapse", "visibility: collapse",
    "height: 200px"));

  places(
    "captions",
    `<table id=above><caption id=a style="margin: 3px 4px 5px 6px">${box(50, 10)}</caption>
       <tr>${cell("b", 10, 10)}</tr></table>
     <table id=below style="border: 2px solid; padding: 3px"><caption id=c style="caption-side: bottom">${box(10, 10)}
       </caption><caption id=d>${box(10, 20)}</caption><tr>${cell("e", 10, 10)}</tr></table>
     <table id=high style="height: 60px"><caption id=f>${box(10, 20)}</caption><tr>${cell("g", 10, 10)}</tr></table>
     <table id=vertical style="writing-mode: vertical-rl"><caption id=h>${box(10, 20)}</caption>
       <tr>${cell("i", 10, 10)}</tr></table>`,
    client,
  );
  places(
    "tables in flexible boxes",
    `<div id=column style="display: flex; flex-direction: column; height: 200px">
       <table id=basis style="flex: 0 0 50px"><caption id=a>${box(10, 20)}</caption>
         <tr>${cell("b", 10, 10)}</tr></table>
       <table id=grown style="flex: 1 0 auto"><caption id=c>${box(10, 20)}</caption>
         <tr>${cell("d", 10, 10)}</tr></table>
       <table id=high style="height: 40px"><caption id=e>${box(10, 20)}</caption>
         <tr>${cell("f", 10, 10)}</tr></table>
     </div>
     <div id=row style="display: flex; height: 90px">
       <table id=stretched><caption id=g>${box(10, 20)}</caption><tr>${cell("h", 10, 10)}</tr></table>
       <table id=wide style="flex: 1"><tr>${cell("i", 10, 10)}</tr></table>
       <table id=shrunk style="width: 600px"><tr>${cell("j", 80, 10)}</tr></table></div>`,
  );

  places(
    "fixed layout",
    `<table id=fixed style="table-layout: fixed; width: 200px"><tr>${cell("a", 90, 10)}
       ${cell("b", 10, 10, "style='width: 50px'")}${cell("c", 10, 10, "style='width: 25%'")}</tr>
       <tr>${cell("d", 10, 10, "style='width: 150px'")}</tr></table>
     <table id=auto style="table-layout: fixed"><tr>${cell("e", 90, 10)}${cell("f", 10, 10, "style='width: 50px'")}</tr>
     </table>
     <table id=columned style="table-layout: fixed; width: 200px"><col style="width: 30px"><col>
       <tr>${cell("g", 10, 10, "style='width: 90px'")}${cell("h", 10, 10)}${cell("i", 10, 10)}</tr></table>
     <table id=spanned style="table-layout: fixed; width: 200px"><tr>
       ${cell("j", 10, 10, "colspan=2 style='width: 100px'")}${cell("k", 10, 10)}</tr>
       <tr>${cell("l", 10, 10)}${cell("m", 10, 10)}${cell("n", 10, 10)}</tr></table>
     <table id=narrow style="table-layout: fixed; width: 20px"><tr>${cell("o", 90, 10)}
       ${cell("p", 10, 10, "style='width: 50px; padding: 5px'")}</tr></table>`,
  );

  // Values that no specification gives: a border that a cell above has too, a vertical padding that widens a column,
  // and three equal columns that share a width unequally.
  places(
    "sizes that only Chrome gives",
    `<table id=phantom style="border-collapse: collapse"><tr>${cell("above", 20, 10)}${cell("beside", 10, 10)}</tr>
       <tr>${cell("bordered", 10, 10, "style='border-left: 8px solid'")}${cell("last", 10, 10)}</tr></table>
     <table id=turned><tr>
       ${cell("vertical", 10, 10, "style='writing-mode: vertical-rl; width: 20px; padding-top: 30px'")}</tr></table>
     <table id=shares style="table-layout: fixed; width: 100px"><tr>
       ${["one", "two", "three"].map((id) => cell(id, 10, 10, "style='width: 0.001%'")).join("")}</tr></table>`,
    client,
  );

  run("used sizes", ({ root, each }) => {
    root.innerHTML = `${plain}
      <table id=table style="border: 2px solid; padding: 3px; width: 50%"><caption id=caption></caption>
        <colgroup id=group><col id=column style="padding: 7px; margin: 5%; width: 30px"></colgroup>
        <tbody id=body><tr id=row><td id=cell style="padding: 5%; border: 1px solid; margin: 5%"></td></tr></tbody>
      </table>
      <table id=collapsed style="border-collapse: collapse; border: 6px solid; padding: 10px; width: 200px">
        <tr id=row_between style="height: 30px; border: 3px solid"><td id=cell_between style="padding: 2px"></td></tr>
      </table>
      <table id=content_box style="box-sizing: content-box; width: 200px; height: 40px; border: 5px solid"></table>`;
    const properties = "width height padding-left margin-left border-left-width transform-origin".split(" ");
    return each((e) => {
      const style = getComputedStyle(e);
      return properties.map((property) => style.getPropertyValue(property)).join(" / ");
    });
  });

  const aligned = (value) => `<td id=${value.replace("-", "_")} style="vertical-align: ${value}">${box(10, 10)}</td>`;
  places(
    "where the content of cells goes",
    `<table id=table style="height: 80px"><tr>
       ${["top", "middle", "bottom", "baseline", "text-top", "5px"].map((value) => aligned(value)).join("")}
       <td id=high>${box(10, 60, "margin-top: 3px")}</td></tr></table>`,
    (e) => (e.firstElementChild ? ` ${e.firstElementChild.offsetTop - e.offsetTop}` : ""),
  );
  places(
    "baselines of rows",
    `<table id=table><tr id=row style="vertical-align: baseline">
       <td id=a><div id=in_a style="display: flex">${box(10, 30)}</div></td>
       <td id=b style="padding-top: 9px"><div id=in_b style="display: flex">${box(10, 10)}</div></td>
       <td id=c rowspan=2><div id=in_c style="display: flex">${box(10, 50)}</div></td>
       <td id=d><div id=in_d></div></td></tr>
       <tr id=row2><td id=e><div id=in_e style="display: flex">${box(10, 5)}</div></td></tr></table>
     <div style="display: flex; align-items: baseline"><table id=left><tr>${cell("f", 10, 10)}</tr></table>
       <table id=right><caption>${box(10, 20)}</caption><tr style="vertical-align: baseline">
       <td id=g style="padding-top: 8px"><div style="display: flex">${box(10, 10)}</div></td></tr></table></div>`,
  );

  places(
    "percentages in cells",
    `<table id=table style="width: 200px"><tr>
       <td id=a style="height: 50px"><div id=half style="height: 50%"></div></td>
       <td id=b><div id=full style="height: 100%"><div id=nested style="height: 50%"></div></div></td>
       <td id=c><div id=scroller style="height: 100%; overflow: hidden">${box(10, 30)}</div></td>
       <td id=d><div id=wide style="width: 50%; height: 5px; padding: 10%"></div></td></tr></table>
     <table id=high style="height: 100px"><tr id=row1 style="height: 25%"><td id=e><div id=in_row style="height: 100%">
       </div></td></tr><tr id=row2><td id=f style="height: 50%"></td></tr><tr id=row3>${cell("g", 10, 10)}</tr></table>
     <div id=sized style="height: 80px"><table id=part style="height: 50%"><tbody id=body style="height: 50%"><tr>
       ${cell("h", 10, 10)}</tr></tbody><tbody><tr>${cell("i", 10, 10)}</tr></tbody></table></div>
     <div id=unsized><table id=no_part style="height: 50%"><tr>${cell("j", 10, 10)}</tr></table></div>`,
  );
  places(
    "heights of rows and sections",
    `<table id=table style="height: 200px"><thead id=head style="height: 30px"><tr id=row1>${cell("a", 10, 10)}</tr>
       </thead><tbody id=body style="height: 50px"><tr id=row2 style="height: 10px">${cell("b", 10, 10)}</tr>
       <tr id=row3>${cell("c", 10, 20)}</tr><tr id=row4></tr></tbody><tbody id=empty></tbody>
       <tfoot id=foot><tr id=row5>${cell("d", 10, 10, "style='height: 25px; padding: 2px'")}</tr></tfoot></table>
     <table id=bounded style="min-height: 60px; max-height: 40px"><tr id=row6>${cell("e", 10, 10)}</tr></table>
     <table id=most style="max-width: 50px; min-width: 40px"><tr>${cell("f", 10, 10)}</tr></table>`,
  );
  places(
    "the space that a table has",
    `<table id=full style="width: 100%; margin: 0 10px"><tr>${cell("a", 10, 10)}</tr></table>
     <div style="width: 60px"><table id=over><tr>${cell("b", 40, 10)}${cell("c", 40, 10)}</tr></table>
       <table id=wraps><tr><td id=d>${box(40, 10, "float: left")}${box(40, 10, "float: left")}</td></tr></table></div>
     <table id=centered style="margin: 0 auto; width: 100px"><tr>${cell("e", 10, 10)}</tr></table>
     <div style="width: 300px"><div style="float: left; width: 250px; height: 20px"></div>
       <table id=beside><tr>${cell("f", 40, 10)}</tr></table><table id=under><tr>${cell("g", 60, 10)}</tr></table></div>
     <table id=absolute style="position: absolute; left: 0; right: 0; top: 1px"><tr>${cell("h", 10, 10)}</tr></table>
     <table id=inline style="display: inline-table; vertical-align: top"><tr>${cell("i", 10, 10)}</tr></table>`,
  );
  places(
    "parts without a table",
    `<div id=lone style="display: table-cell">${box(10, 10)}</div>
     <div id=row style="display: table-row"><div id=a style="display: table-cell">${box(20, 10)}</div>
       <div id=b>${box(30, 20)}</div></div>
     <div id=table style="display: table; width: 100px"><div id=c>${box(20, 10)}</div>
       <div id=section style="display: table-row-group">${box(10, 5)}</div></div>`,
  );
  places(
    "positioned boxes in tables",
    `<table id=table style="position: relative"><tr id=row style="position: relative">${cell("a", 40, 40)}
       <td id=b style="position: relative">${box(30, 10)}<div id=corner style="position: absolute; right: 0; bottom: 0;
         width: 5px; height: 6px"></div></td>
       <td><div id=in_row style="position: absolute; inset: 1px"></div></td></tr></table>
     <table id=still><tbody id=body style="position: relative; top: 7px"><tr><td id=c>
       <div id=static style="position: absolute; width: 5px; height: 6px"></div></td></tr></tbody></table>`,
    offsets,
  );

  // Sticky parts, in boxes that scroll without a scrollbar and are not scrolled.
  const scroller = (table) =>
    `<div style="width: 100px; height: 100px; overflow: hidden">${box(10, 50)}<table>${table}</table></div>`;
  const tall = `<tbody><tr><td>${box(25, 225)}</td></tr></tbody>`;
  const sticky = (bottom) => `style="position: sticky; bottom: ${bottom}px"`;
  places(
    "sticky parts",
    scroller(`${tall}<tbody><tr>${cell("a", 25, 25, sticky(0))}</tr></tbody>`) +
      scroller(`${tall}<tbody><tr id=row ${sticky(60)}>${cell("b", 25, 25)}</tr></tbody>`) +
      scroller(`${tall}<tbody id=body ${sticky(0)}><tr>${cell("c", 25, 25, sticky(60))}</tr></tbody>`),
    offsets,
  );
  // Scroll sizes, to which collapsed borders add the outer half of theirs.
  places(
    "scroll sizes",
    ["", "border-collapse: collapse;", "border-collapse: collapse; overflow: hidden;"]
      .map(
        (style, i) => `<table id=table${i} style="${style} border: 6px solid">
          <tr>${cell(`a${i}`, 30, 10, `style="border: 2px solid"`)}<td id=b${i} style="border: 10px solid">
            <div style="width: 20px; height: 10px; margin-right: -40px; position: relative; left: 60px"></div></td></tr>
          </table>`,
      )
      .join(""),
    (e) => ` ${e.scrollWidth}x${e.scrollHeight}${client(e)}`,
  );

  // Captions that a negative margin pulls so far up that a table without rows ends above its own top edge.
  const pulled = (id, style) => `
    <table id=${id} style="width: 40px; height: 100px">
      <caption id=${id}_caption style="${style}">${box(10, 20)}</caption></table>
    <div id=${id}_next style="width: 5px; height: 5px"></div>`;
  places(
    "captions pulled above their tables",
    pulled("above", "margin-top: -200px") +
      pulled("partly", "margin-top: -50px") +
      pulled("below", "caption-side: bottom; margin-top: -150px") +
      `<div style="display: flex; flex-direction: column">${pulled("item", "margin-top: -200px")}</div>`,
    offsets,
  );

  // Layout hides the cells of a collapsed column, empty cells by `empty-cells`, and boxes that an ellipsis stands for.
  // Such a box is at no point, but what is in the cell of a collapsed column is.
  run("elements at a point, some of them hidden", ({ root }) => {
    const name = (e) => e.id || e.localName;
    const at = (markup, ...points) => {
      root.innerHTML = plain + markup;
      const { x, y } = root.getBoundingClientRect();
      const hit = ([px, py]) => {
        const all = document.elementsFromPoint(x + px, y + py).map(name).join(",");
        return `${name(document.elementFromPoint(x + px, y + py))} [${all}]`;
      };
      return points.map(hit).join(" | ");
    };
    const inline = "display: inline-block; vertical-align: top; height: 20px";
    const row = (first, column = "") => `
      <table id=table><col style="${column}"><col><tr id=row>${first}${cell("b", 20, 20)}</tr></table>`;
    const collapsed = (style) =>
      at(row(`<td id=a><div id=inner style="width: 50px; height: 20px; ${style}"></div></td>`, "visibility: collapse"),
        [10, 10], [30, 10]);
    const empty = (value) => at(row(`<td id=a style="width: 30px; empty-cells: ${value}"></td>`), [10, 10], [40, 10]);
    const ellipsis = (style) =>
      at(`<div id=line style="width: 100px; overflow: hidden; white-space: nowrap; text-overflow: ellipsis"
        ><b id=first style="${inline}; width: 60px"></b
        ><b id=second style="${inline}; width: 60px; ${style}"></b></div>`,
        [30, 10], [95, 10]);
    return {
      block: collapsed(""),
      float: collapsed("float: left"),
      inlineBlock: collapsed(inline),
      relative: collapsed("position: relative"),
      emptyShown: empty("show"),
      emptyHidden: empty("hide"),
      ellipsis: ellipsis(""),
      relativeEllipsis: ellipsis("position: relative"),
    };
  });

  // One change after another, each read after its own layout.
  run("changes", ({ root, element, place }) => {
    root.innerHTML = `${plain}
      <table id=table style="border-collapse: collapse"><colgroup id=group><col id=column></colgroup>
        <tbody id=body1><tr id=row1>${cell("a", 10, 10)}${cell("b", 20, 10)}</tr>
        <tr id=row2>${cell("c", 30, 10)}${cell("d", 40, 10)}</tr></tbody>
        <tbody id=body2><tr id=row3>${cell("e", 50, 10)}</tr></tbody></table>`;
    const ids = "table column body1 row1 row2 body2 row3 a b c d e".split(" ");
    const read = () => ids.map((id) => (element(id) ? place(element(id)) : "-")).join(" ");
    const record = [read()];
    const change = (f) => {
      f();
      record.push(read());
    };
    change(() => (element("a").colSpan = 2));
    change(() => (element("b").rowSpan = 2));
    change(() => (element("a").style.border = "6px solid"));
    change(() => (element("column").span = 2));
    change(() => (element("column").style.width = "90px"));
    change(() => element("body1").append(element("row1")));
    change(() => element("table").insertBefore(element("body2"), element("body1")));
    change(() => element("table").createTHead().append(element("row3")));
    change(() => (element("table").style.borderCollapse = "separate"));
    change(() => element("row2").insertCell(0).append(document.createElement("div")));
    change(() => (element("column").style.visibility = "collapse"));
    change(() => element("d").remove());
    change(() => element("group").remove());
    change(() => (element("table").style.width = "300px"));
    change(() => element("table").deleteTHead());
    change(() => (element("a").firstChild.style.height = "50px"));
    change(() => (element("row2").style.display = "none"));
    return record;
  });

  return JSON.stringify(cases);
})();
