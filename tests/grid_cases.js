// Grids, which tests/test_page_grid.py runs in the Page program and compares with what Chrome 157 gave for the same
// script, in tests/data/grid_cases.json. Its value is the record as JSON: what each case gave, by name. No case has
// text, a scrollbar or a size that the window decides.

(() => {
  const cases = {};
  const run = (name, f) => {
    const root = document.createElement("div");
    root.style.cssText = "width: 500px; display: flow-root";
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    // The used values of each element that has an ID, in their order: those of a grid's tracks, or an item's size.
    const read = (names) =>
      Object.fromEntries(
        [...root.querySelectorAll("[id]")].map((e) => {
          const style = getComputedStyle(e);
          const isGrid = /grid$/.test(style.display);
          const properties = names ?? (isGrid ? "grid-template-columns grid-template-rows" : "width height");
          return [e.id, properties.split(" ").map((property) => style.getPropertyValue(property)).join(" / ")];
        }),
      );
    try {
      cases[name] = f({ root, element, read });
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // A case of markup alone.
  const sizes = (name, markup, names) =>
    run(name, ({ root, read }) => {
      root.innerHTML = markup;
      return read(names);
    });
  // A box of a size, which stands for the content of an item.
  const box = (width, height, style = "") => `<div style="width: ${width}px; height: ${height}px; ${style}"></div>`;

  sizes(
    "track sizes",
    `<div id=fixed style="display: grid; grid-template: 20px 10% / 30.3px 25% calc(10% - 1px)"></div>
     <div id=flexible style="display: grid; grid-template-columns: 1fr 2fr 50px"></div>
     <div id=fraction style="display: grid; grid-template-columns: 0.2fr 0.3fr"></div>
     <div id=minmax style="display: grid; grid-template-columns: minmax(20px, 60px) minmax(300px, 1fr) minmax(0, 2fr)">
     </div>
     <div id=crossed style="display: grid; grid-template-columns: minmax(80px, 40px) auto"></div>
     <div id=autos style="display: grid; grid-template-columns: auto auto 100px"></div>
     <div id=start style="display: grid; grid-template-columns: auto auto 100px; justify-content: start"></div>
     <div id=high style="display: grid; height: 90px; grid-template-rows: 1fr 50% auto"></div>
     <div id=percent style="display: grid; grid-template-rows: 50%"><div style="height: 30px"></div></div>
     <div id=most style="display: grid; max-height: 40px; grid-template-rows: 1fr 1fr">${box(1, 70)}</div>
     <div id=least style="display: grid; min-height: 40px; grid-template-rows: 1fr 3fr"></div>`,
  );
  sizes(
    "tracks that the content sizes",
    `<div id=content style="display: grid; grid-template-columns: min-content max-content auto fit-content(40px) 1fr">
       ${box(30, 5)}${box(40, 5)}${box(50, 5)}${box(60, 5)}${box(70, 9)}</div>
     <div id=floats style="display: grid; justify-content: start;
                           grid-template-columns: min-content max-content fit-content(75px)">
       ${`<div>${box(50, 0, "float: left")}${box(40, 0, "float: left")}</div>`.repeat(3)}
     </div>
     <div id=span style="display: grid; justify-content: start; grid-template-columns: auto 20px auto">
       ${box(100, 1, "grid-column: span 3")}${box(10, 1)}</div>
     <div id=spans style="display: grid; width: 300px;
                          grid-template-columns: min-content auto minmax(10px, max-content)">
       ${box(90, 1, "grid-column: 1 / span 2")}${box(120, 2, "grid-column: 2 / span 2")}${box(15, 3)}</div>
     <div id=flexed style="display: grid; width: 100px; grid-template-columns: 1fr 1fr">${box(80, 1)}${box(5, 1)}</div>
     <div id=zero style="display: grid; width: 100px; grid-template-columns: minmax(0, 1fr) 1fr">
       ${box(80, 1)}${box(5, 1)}</div>
     <div id=hidden style="display: grid; width: 100px; grid-template-columns: 1fr 1fr">
       <div style="overflow: hidden"><div style="width: 80px"></div></div><div></div></div>
     <div id=most style="display: grid; justify-content: start; grid-template-columns: auto auto">
       <div style="max-width: 20px"><div style="width: 80px"></div></div>
       <div style="min-width: 33px; padding: 1px 2px; border: 3px solid; margin: 4px"></div></div>`,
  );
  sizes(
    "the size of a grid",
    `<div id=fit style="display: grid; width: fit-content; grid-template-columns: 1fr 2fr">${box(20, 1)}
      ${box(30, 1)}</div>
     <div id=least style="display: grid; width: min-content; grid-template-columns: auto minmax(5px, 1fr)">
       ${box(20, 1)}${box(30, 1)}</div>
     <div id=float style="float: left; display: grid; grid-template-columns: 40px 50%">${box(7, 1)}</div>
     <div id=inline style="display: inline-grid; grid: 5px 6px / 7px 8px; gap: 1px 2px"></div>`,
    "width height grid-template-columns grid-template-rows",
  );
  sizes(
    "gaps and the space between tracks",
    `<div id=gaps style="display: grid; gap: 10px 5%; grid-template-columns: 1fr 1fr 1fr">${box(1, 5).repeat(4)}</div>
     <div id=between style="display: grid; justify-content: space-between; grid-template-columns: 50px 60px">
       <div id=both style="grid-column: 1 / 3"></div></div>
     <div id=evenly style="display: grid; justify-content: space-evenly; gap: 4px; grid-template-columns: 50px 60px">
       <div id=across style="grid-column: 1 / 3"></div></div>
     <div id=rows style="display: grid; height: 100px; align-content: space-around; grid-template-rows: 10px auto 20px">
       <div id=all style="grid-row: 1 / 4"></div></div>
     <div id=stretched style="display: grid; height: 100px; row-gap: 10px; grid-template-rows: auto 20px auto">
       ${box(1, 10)}${box(1, 5)}${box(1, 6)}</div>`,
  );
  sizes(
    "repeat()",
    `<div id=integer style="display: grid; grid-template-columns: repeat(3, 10px 20px)"></div>
     <div id=fill style="display: grid; grid-template-columns: repeat(auto-fill, 90px)"></div>
     <div id=filled style="display: grid; gap: 10px;
                           grid-template-columns: 50px repeat(auto-fill, 40px 60px) 30px"></div>
     <div id=wide style="display: grid; grid-template-columns: repeat(auto-fill, 600px)"></div>
     <div id=share style="display: grid; grid-template-columns: repeat(auto-fill, minmax(120px, 1fr))"></div>
     <div id=fits style="display: grid; gap: 10px; grid-template-columns: repeat(auto-fit, 90px)">
       ${box(1, 1)}${box(1, 1, "grid-column: 3")}</div>
     <div id=fitted style="display: grid; gap: 10px; grid-template-columns: repeat(auto-fit, minmax(90px, 1fr))">
       ${box(1, 1)}${box(1, 1)}</div>
     <div id=empty style="display: grid; grid-template-columns: repeat(auto-fit, 90px)"></div>
     <div id=intrinsic style="display: grid; grid-template-columns: repeat(auto-fill, min-content)">${box(20, 1)}</div>
     <div id=rows style="display: grid; height: 95px; grid-template-rows: repeat(auto-fill, 20px)"></div>
     <div id=least style="display: grid; min-height: 95px; grid-template-rows: repeat(auto-fill, 20px)"></div>`,
  );
  sizes(
    "implicit tracks",
    `<div id=none style="display: grid"></div>
     <div id=one style="display: grid">${box(10, 11)}</div>
     <div id=rows style="display: grid; grid-template-columns: 10px 10px; grid-auto-rows: 5px minmax(6px, auto)">
       ${box(1, 1).repeat(7)}</div>
     <div id=before style="display: grid; grid-template-columns: [a] 10px [b]; grid-auto-columns: 3px 4px">
       ${box(1, 1, "grid-column: -5")}${box(1, 1, "grid-column: 4")}</div>
     <div id=both style="display: grid; grid-template: [r] 10px / [c] 20px; grid-auto-flow: column; grid-auto-rows: 7px;
                         grid-auto-columns: 8px">
       ${box(1, 1, "grid-row: 3")}${box(1, 1)}${box(1, 1)}</div>
     <div id=names style="display: grid; grid-template-columns: [x] 10px; grid-auto-columns: 5px">
       ${box(1, 1, "grid-column: y")}${box(1, 1, "grid-column: x / span y 2")}</div>`,
  );
  sizes(
    "the names of lines",
    `<div id=plain style="display: grid; grid-template-columns: [a] 10px [b c] 20px [d]"></div>
     <div id=integer style="display: grid; grid-template-columns: [a] repeat(2, [b] 10px [c]) [d] 20px [e]"></div>
     <div id=fill style="display: grid; width: 100px;
                         grid-template-columns: [a] 10px [b] repeat(auto-fill, [c] 30px [d])
                         [e] 5px [f]"></div>
     <div id=pairs style="display: grid; width: 100px;
                          grid-template-columns: repeat(auto-fill, [a] 10px [b] 20px [c]) [d]"></div>
     <div id=fit style="display: grid; width: 100px; grid-template-columns: [a] repeat(auto-fit, [b] 30px) [c]"></div>
     <div id=areas style="display: grid; grid-template: 'a a b' 10px [x] '. c c' 20px / [y] 1px 2px 3px"></div>
     <div id=before style="display: grid; grid-template-columns: [a] 10px [b]; grid-auto-columns: 5px">
       ${box(1, 1, "grid-column: b -2")}</div>`,
  );
  sizes(
    "the shorthands",
    `<div id=none style="display: grid"></div>
     <div id=implicit style="display: grid">${box(10, 11)}</div>
     <div id=tracks style="display: grid; grid: 10% / 1fr 2fr"></div>
     <div id=integer style="display: grid; grid-template: 1px / [a] repeat(2, [b] 10px [c]) [d]"></div>
     <div id=fill style="display: grid; grid-template: 1px / [a] repeat(auto-fill, [b] 200px [c]) [d]"></div>
     <div id=intrinsic style="display: grid; grid-template: none / repeat(auto-fill, auto)">${box(3, 4)}</div>
     <div id=areas style="display: grid; grid-template: 'a b' 10px 'c d' auto / 1fr 3fr"></div>
     <div id=named style="display: grid; grid-template-areas: 'a b'"></div>
     <div id=lone style="display: grid; grid-template: subgrid / subgrid [a]"></div>
     <div id=block style="grid-template: 'a b' 10px / 1fr repeat(2, [b] 3fr)"></div>
     <div style="display: grid; grid-template-columns: 10px 20px 30px"><div id=sub
       style="display: grid; grid-column: 1 / 4;
              grid-template: 1px / subgrid [a] repeat(auto-fill, [b]) [c]"></div></div>`,
    "grid-template grid",
  );
  sizes(
    "where items go",
    `<div id=sparse style="display: grid; grid-template-columns: repeat(3, 10px); grid-auto-rows: auto">
       ${box(1, 1, "grid-column: span 2")}${box(1, 2, "grid-column: span 2")}${box(1, 4)}${box(1, 8)}</div>
     <div id=dense style="display: grid; grid-template-columns: repeat(3, 10px); grid-auto-flow: dense">
       ${box(1, 1, "grid-column: span 2")}${box(1, 2, "grid-column: span 2")}${box(1, 4)}${box(1, 8)}</div>
     <div id=columns style="display: grid; grid-template-rows: 10px 10px; grid-auto-flow: column">
       ${box(1, 1)}${box(2, 1)}${box(4, 1)}${box(8, 1)}${box(16, 1, "grid-row: 2")}</div>
     <div id=locked style="display: grid; grid-template-columns: repeat(2, 10px)">
       ${box(1, 1, "grid-row: 2")}${box(1, 2, "grid-row: 2")}${box(1, 4, "grid-column: 2")}${box(1, 8)}</div>
     <div id=order style="display: grid">${box(1, 1, "order: 2")}${box(1, 2, "order: -1")}${box(1, 4)}</div>
     <div id=areas style="display: grid; grid-template-areas: 'a a' 'b c'">
       ${box(1, 1, "grid-area: c")}${box(2, 2, "grid-area: a")}${box(4, 4, "grid-row: b-start / span 2")}</div>
     <div id=swapped style="display: grid; grid-template-columns: repeat(3, 10px)">
       ${box(1, 1, "grid-column: 3 / 1; grid-row: 2 / 2")}</div>
     <div id=contents style="display: grid"><div style="display: contents">${box(1, 1)}${box(1, 2)}</div>
       <div style="display: none"></div>${box(1, 4, "float: left")}</div>`,
  );
  sizes(
    "the sizes of items",
    `<div style="display: grid; grid-template: 50px 60px 70px / 100px 150px; justify-content: start">
       <div id=stretch></div><div id=center style="place-self: center">
         <div style="width: 20px; height: 5px"></div></div>
       <div id=margins style="margin: 5px 10%"></div><div id=auto style="margin: auto"></div>
       <div id=percent style="width: 50%; height: 50%"></div>
       <div id=padded style="padding: 5px; border: 2px solid; box-sizing: border-box"></div></div>
     <div style="display: grid; align-items: start; justify-items: end; grid-template-columns: 100px 100px">
       <div id=end></div><div id=own style="justify-self: stretch; height: 3px"></div>
       <div id=least style="min-width: 50%; min-height: 4px"></div>
       <div id=most style="justify-self: stretch; max-width: 30px"></div></div>
     <div style="display: grid; grid-template: 40px / 100px 100px 100px">
       <div id=ratio style="aspect-ratio: 1"></div>
       <div id=tall style="aspect-ratio: 1; justify-self: stretch; align-self: start"></div>
       <div id=both style="aspect-ratio: 2; place-self: stretch"></div></div>
     <div style="display: grid; grid-template-columns: 1fr 1fr">
       <div id=span style="grid-column: span 2; height: 1px"></div>
       <div id=left style="float: left; height: 2px"></div>
       <div id=beside></div></div>
     <div style="display: grid; align-items: baseline; grid-template-columns: 50px 50px">
       <div id=first style="padding-top: 20px"></div><div id=second style="height: 10px"></div></div>`,
  );
  sizes(
    "baselines",
    `<div id=rows style="display: grid; align-items: first baseline; grid-template-columns: 50px 50px 50px">
       ${box(10, 10, "margin-top: 15px")}${box(10, 30)}
       <div style="padding-bottom: 7px"><div style="display: flex">${box(5, 5)}</div></div></div>
     <div id=last style="display: grid; align-items: last baseline; grid-template-columns: 50px 50px">
       ${box(10, 10, "margin-bottom: 15px")}${box(10, 30)}</div>`,
  );
  sizes(
    "subgrids",
    `<div id=outer style="display: grid; justify-content: start; gap: 4px;
                          grid-template-columns: auto [m] auto [n] auto">
       ${box(10, 1)}
       <div id=inner style="display: grid; grid-column: 2 / 4; grid-template-columns: subgrid [a] [b]">
         ${box(30, 2)}${box(40, 3)}</div>
       <div id=deep style="display: grid; grid-column: 1 / 4; padding: 0 5px;
                           grid-template-columns: subgrid; column-gap: 0">
         <div id=deeper style="display: grid; grid-column: 1 / 3; border: 1px solid; grid-template-columns: subgrid">
           ${box(20, 1)}<div id=item></div></div></div></div>
     <div id=rowed style="display: grid; grid-template-columns: 20px 20px">
       ${box(1, 5)}<div id=rows style="display: grid; grid-row: span 3; grid-template-rows: subgrid">
         ${box(1, 7)}${box(1, 9)}${box(1, 11)}</div></div>
     <div id=lone style="display: grid; grid-template-columns: subgrid [a]"><div id=only></div></div>
     <div style="display: grid; grid-template-columns: repeat(4, 10px)">
       <div id=fill style="display: grid; grid-column: 1 / 5;
                           grid-template-columns: subgrid [a] repeat(auto-fill, [b] [c]) [d]"></div>
       <div id=full style="display: grid; grid-column: 1 / 3;
                           grid-template-columns: subgrid [a] [b] repeat(auto-fill, [c]) [d]"></div>
       <div id=over style="display: grid; grid-column: 1 / 2;
                           grid-template-columns: subgrid [a] [b] [c] [d]"></div></div>
     <div style="display: grid; grid-template-columns: repeat(3, 10px)"><div id=turned
       style="display: grid; writing-mode: vertical-lr; grid-column: 1 / 4; grid-template-rows: subgrid [a] [b]"></div>
     </div>`,
  );
  sizes(
    "writing modes",
    `<div id=vertical style="display: grid; writing-mode: vertical-rl; height: 100px;
                             grid-template: 20px auto / 1fr 3fr">
       <div id=turned style="writing-mode: horizontal-tb"></div><div id=thick style="width: 7px"></div>
       <div id=below style="width: 9px; justify-self: start"></div></div>
     <div id=rtl style="display: grid; direction: rtl; justify-content: start;
                        grid-template-columns: [a] 10px [b] 20px">
     </div>
     <div id=orthogonal style="display: grid; justify-content: start; grid-template-columns: auto auto">
       <div id=across style="writing-mode: vertical-lr"><div style="block-size: 30px; inline-size: 40px"></div></div>
     </div>`,
    "width height grid-template-columns grid-template-rows",
  );
  sizes(
    "zoom",
    `<div id=zoomed style="display: grid; zoom: 1.5; width: 101px; gap: 1px; grid-template-columns: 1fr 2fr 10.1px">
       <div id=in></div></div>`,
    "width height grid-template-columns grid-template-rows",
  );
  sizes(
    "grids in other boxes",
    `<div style="display: flex"><div id=item style="display: grid; flex: 1; grid-template-columns: 1fr 1fr"></div>
       <div style="width: 100px"></div></div>
     <div style="float: left"><div id=shrunk style="display: grid; grid-template-columns: 1fr 1fr">
       ${box(9, 1)}</div></div>
     <div id=nested style="display: grid; clear: both; grid-template-columns: 1fr 1fr">
       <div id=within style="display: grid; grid-template-columns: repeat(auto-fill, 60px); height: 5px"></div>
       <div style="display: flex"><div id=grows style="flex: 1"></div>${box(30, 3)}</div></div>
     <div id=contained style="display: grid; contain: size; grid-template-columns: auto 10px">${box(5, 5)}</div>`,
  );

  run("what a change of style does", ({ root, element, read }) => {
    root.innerHTML = `<div id=grid style="display: grid; grid-template-columns: 1fr 1fr">
      <div id=a style="height: 10px"></div><div id=b style="height: 20px"></div><div id=c></div></div>`;
    const record = [read()];
    for (const [id, property, value] of [
      ["grid", "grid-template-columns", "1fr 1fr 2fr"],
      ["grid", "grid-template-columns", "repeat(auto-fill, 200px)"],
      ["grid", "width", "700px"],
      ["grid", "gap", "10px"],
      ["b", "grid-column", "1 / -1"],
      ["a", "order", "1"],
      ["grid", "grid-auto-flow", "column"],
      ["grid", "grid-template-areas", "'x y' 'z z'"],
      ["c", "grid-area", "z"],
      ["b", "display", "none"],
      ["grid", "grid-auto-columns", "11px"],
      ["b", "display", "block"],
      ["grid", "display", "block"],
      ["grid", "display", "inline-grid"],
      ["a", "min-width", "33px"],
      ["grid", "display", "flex"],
      ["grid", "display", "grid"],
    ]) {
      element(id).style.setProperty(property, value);
      record.push(read());
    }
    return record;
  });
  run("what a change of the tree does", ({ root, element, read }) => {
    root.innerHTML = `<div id=grid style="display: grid; grid-template-columns: auto auto; justify-content: start">
      <div id=a style="width: 10px; height: 1px"></div></div>`;
    const record = [read()];
    const added = document.createElement("div");
    added.id = "b";
    added.style.cssText = "width: 20px; height: 2px";
    element("grid").prepend(added);
    record.push(read());
    element("grid").append(added);
    record.push(read());
    added.innerHTML = "<div style='width: 30px; height: 40px'></div>";
    added.style.cssText = "";
    record.push(read());
    added.firstChild.style.width = "50px";
    record.push(read());
    element("a").remove();
    record.push(read());
    element("grid").replaceChildren();
    record.push(read());
    return record;
  });
  run("what a change in a subgrid does", ({ root, element, read }) => {
    root.innerHTML = `<div id=grid style="display: grid; grid-template-columns: auto auto; justify-content: start">
      <div id=sub style="display: grid; grid-column: span 2; grid-template-columns: subgrid">
        <div id=a style="width: 10px"></div><div id=b style="width: 20px"></div></div></div>`;
    const record = [read()];
    element("b").style.width = "60px";
    record.push(read());
    element("sub").style.columnGap = "10px";
    record.push(read());
    element("a").style.gridColumn = "2";
    record.push(read());
    element("sub").style.gridTemplateColumns = "1fr 1fr";
    record.push(read());
    element("sub").style.gridTemplateColumns = "subgrid [x]";
    element("grid").style.gridTemplateColumns = "5px 6px 7px";
    record.push(read());
    element("b").remove();
    record.push(read());
    return record;
  });
  run("changes that keep the tracks", ({ root, element, read }) => {
    // Paint alone takes the first one. The others lay out no more than the positioned box.
    root.innerHTML = `<div id=named style="display: grid; width: 100px;
                                           grid-template-columns: repeat(auto-fill, [x] 50px)"></div>
      <div id=grid style="display: grid; position: relative; width: 100px; grid-template-columns: 1fr 1fr">
        <div><div id=a style="position: absolute; width: 5px; height: 5px"></div></div></div>`;
    const record = [read()];
    element("named").style.backgroundColor = "red";
    record.push(read());
    element("a").style.position = "fixed";
    record.push(read());
    element("a").style.position = "absolute";
    element("a").style.left = "3px";
    record.push(read());
    return record;
  });
  sizes(
    "a subgrid and its parent's repeats",
    `<div id=short style="display: grid; width: 100px; grid-template-columns: repeat(auto-fill, [a] 20px 30px)">
       <div style="display: grid; grid-column: 1 / -1; grid-template-columns: subgrid">
         <div id=second style="grid-column: a 2; height: 5px"></div>
         <div id=third style="grid-column: a 3; height: 5px"></div></div></div>
     <div id=long style="display: grid; width: 100px; grid-template-columns: repeat(auto-fill, 20px)">
       <div id=own style="display: grid; grid-column: 1 / -1; grid-template-columns: subgrid [a] [b]">
         <div id=item style="grid-column: a / 6; height: 5px"></div></div></div>`,
  );
  sizes(
    "a subgrid of the other direction and its parent's repeats",
    `<div style="display: grid; width: 100px; grid-template-columns: repeat(auto-fill, [b] 25px)">
       <div style="display: grid; grid-column: 1 / -1; direction: rtl; grid-template-columns: subgrid [a] [b]">
         <div id=both style="grid-column: 1 / b; height: 5px"></div></div>
       <div style="display: grid; grid-column: 1 / -1; direction: rtl; grid-template-columns: subgrid">
         <div id=parent style="grid-column: 1 / b; height: 5px"></div></div></div>`,
  );
  run("pseudo-elements as items", ({ root, element, read }) => {
    root.innerHTML = `<style>
        #grid { display: grid; grid-template-columns: 1fr 1fr }
        .x::before { content: ""; height: 10px } .x::after { content: ""; height: 20px; grid-column: 1 / 3 }
      </style><div id=grid class=x><div id=a></div></div>`;
    const after = () => getComputedStyle(element("grid"), "::after").width;
    const record = [read(), after()];
    element("grid").className = "";
    record.push(read(), after());
    return record;
  });

  // The place of a positioned box in the grid around it, whose border box has its corner at 0,0.
  const place = (e) => {
    const grid = e.closest(".g").getBoundingClientRect();
    const r = e.getBoundingClientRect();
    return `${r.x - grid.x},${r.y - grid.y} ${r.width}x${r.height}`;
  };
  const insets = (e) => {
    const { top, right, bottom, left } = getComputedStyle(e);
    return [top, right, bottom, left].join(" ");
  };
  // Tracks of 40, 60 and 50 by 20 and 30 pixels, in a box with other widths on each side. `.p` fills what it is
  // positioned in, and `.s` has a size and no insets.
  const areaStyle = `<style>
      .g { display: grid; position: relative; width: 200px; height: 100px; grid-template: 20px 30px / 40px 60px 50px;
           gap: 5px 10px; padding: 7px 9px 11px 13px; border: solid; border-width: 1px 2px 3px 4px }
      .p, .s { position: absolute } .p { inset: 0 } .s { width: 10px; height: 6px }
    </style>`;
  const places = (name, markup, read = place) =>
    run(name, ({ root }) => {
      root.innerHTML = areaStyle + markup;
      return Object.fromEntries([...root.querySelectorAll("[id]")].map((e) => [e.id, read(e)]));
    });

  places(
    "the lines of positioned boxes",
    `<div class=g>
       <div id=both class=p style="grid-area: 1 / 2 / 3 / 4"></div>
       <div id=start class=p style="grid-column-start: 3; grid-row-start: 2"></div>
       <div id=end class=p style="grid-column: auto / 2; grid-row: auto / 2"></div>
       <div id=one class=p style="grid-column: 2"></div>
       <div id=auto class=p></div>
       <div id=beyond class=p style="grid-column: 2 / 9; grid-row: 7 / 8"></div>
       <div id=before class=p style="grid-column: -9 / 2"></div>
       <div id=span class=p style="grid-column: 1 / span 2; grid-row: span 2"></div>
       <div id=last class=p style="grid-column: 4"></div>
       <div id=first class=p style="grid-column: auto / 1"></div>
       <div id=swapped class=p style="grid-column: 3 / 1"></div>
       <div id=same class=p style="grid-column: 2 / 2"></div>
       <div id=negative class=p style="grid-column: -2 / -1"></div>
       <div id=unknown class=p style="grid-column: x / 3"></div>
     </div>`,
  );
  places(
    "positioned boxes and the tracks that items add",
    `<div class=g><div style="grid-column: 5; width: 10px"></div>
       <div id=after class=p style="grid-column: 5 / 6"></div><div id=empty class=p style="grid-column: 4 / 5"></div>
     </div>
     <div class=g><div style="grid-column: -5; width: 10px"></div>
       <div id=explicit class=p style="grid-column: 1 / 2"></div>
       <div id=implicit class=p style="grid-column: -5 / 1"></div></div>
     <div class=g style="grid-template: none; width: 50px; height: 20px">
       <div id=none class=p style="grid-area: 1 / 1 / 2 / 2"></div></div>`,
  );
  places(
    "sizes and alignment in an area",
    `<style>.g > * { grid-area: 2 / 2 / 3 / 3 }</style>
     <div class=g>
       <div id=static class=s></div>
       <div id=aligned class=s style="justify-self: center; align-self: end"></div>
       <div id=inset class="p s" style="justify-self: center; align-self: end"></div>
       <div id=percent class=s style="left: 10%; top: 50%; width: 50%; height: 50%; padding: 5%"></div>
       <div id=margins class="p s" style="margin: auto"></div>
       <div id=ends class=s style="right: 5px; bottom: 4px"></div>
       <div id=shrunk style="position: absolute; right: 0"><div style="width: 80px; height: 7px"></div></div>
     </div>
     <div class=g style="place-items: center"><div id=centered class=s></div></div>`,
    (e) => `${place(e)} ${insets(e)}`,
  );
  places(
    "areas in other directions",
    `<div class=g style="direction: rtl">
       <div id=rtl class=p style="grid-column: 2 / 3"></div>
       <div id=rtl_start class=p style="grid-column: 2"></div>
       <div id=rtl_end class=p style="grid-column: auto / 2"></div>
       <div id=rtl_static class=s style="grid-area: 2 / 2 / 3 / 3"></div>
       <div id=ltr_static class=s style="grid-area: 2 / 2 / 3 / 3; direction: ltr; justify-self: self-start"></div>
     </div>
     <div class=g style="writing-mode: vertical-rl">
       <div id=vertical class=p style="grid-area: 2 / 1 / 3 / 2"></div>
       <div id=vertical_start class=p style="grid-column-start: 2"></div></div>`,
  );
  places(
    "fixed boxes, descendants and subgrids",
    `<div class=g style="position: static; will-change: transform">
       <div id=fixed class=p style="position: fixed; grid-area: 1 / 1 / 2 / 2"></div></div>
     <div class=g>
       <div id=outside class=s style="position: fixed; grid-area: 2 / 2 / 3 / 3"></div>
       <div><div style="height: 3px"></div>
         <div id=descendant class=p style="grid-area: 2 / 2 / 3 / 3"></div>
         <div id=in_item class=s style="grid-area: 2 / 2 / 3 / 3"></div></div></div>
     <div class=g><div style="display: grid; position: relative; grid-column: 2 / 4; grid-template-columns: subgrid">
       <div id=in_subgrid class=p style="grid-column: 2 / 3"></div></div></div>`,
  );
  run("a positioned box after a change", ({ root, element }) => {
    root.innerHTML = `${areaStyle}<div id=grid class=g><div id=item style="width: 10px"></div>
      <div id=box class=p style="grid-column: 1 / 2"></div></div>`;
    const record = [place(element("box"))];
    const change = (id, property, value) => {
      element(id).style[property] = value;
      record.push(place(element("box")));
    };
    change("box", "gridColumn", "3 / 4");
    change("grid", "gridTemplateColumns", "30px 30px");
    change("item", "gridColumn", "4");
    change("box", "left", "5px");
    change("grid", "paddingTop", "0");
    element("item").remove();
    record.push(place(element("box")));
    return record;
  });

  // Tracks of 40 and 60 by 30 and 40 pixels in a grid of 200 by 100.
  const percentStyle = `<style>
      .q { display: grid; width: 200px; height: 100px; grid-template: 30px 40px / 40px 60px; gap: 5px 10px }
      .q > * { grid-area: 2 / 2 }
    </style>`;
  const percentNames = "padding-left padding-top left right top width height";
  sizes(
    "percentages of an item's area",
    `${percentStyle}
     <div class=q>
       <div id=padded style="padding: 10% 5%"></div>
       <div id=border_box style="padding: 10%; box-sizing: border-box"></div>
       <div id=relative style="position: relative; left: 10%; top: 10%; padding: 1px"></div>
       <div id=opposite style="position: relative; right: 10%; margin: 1px"></div>
       <div id=neither style="position: relative; left: 10%; top: 10%"></div>
       <div style="display: contents">
         <div id=contents style="grid-area: 2 / 2; padding-left: calc(10% + 1px)"></div></div>
       <div><div id=inside style="padding-left: 10%"></div></div>
     </div>
     <div class=q style="position: relative">
       <div id=absolute style="position: absolute; inset: 0; padding: 10%"></div></div>
     <div class=q style="grid-template-columns: auto; justify-content: start">
       <div id=content style="grid-area: 1 / 1; padding-left: 10%"><div style="width: 50px"></div></div></div>`,
    percentNames,
  );
  sizes(
    "percentages in subgrids and other writing modes",
    `${percentStyle}
     <div class=q style="grid-template-columns: 40px 60px 50px">
       <div id=subgrid style="display: grid; grid-column: 2 / 4; grid-template-columns: subgrid; padding-left: 10%">
         <div id=first style="padding-left: 10%"></div><div id=second style="padding-left: 10%"></div></div></div>
     <div class=q style="writing-mode: vertical-rl">
       <div id=vertical style="position: relative; left: 10%; top: 10%; padding: 10% 0 0 1px"></div>
       <div id=orthogonal style="writing-mode: horizontal-tb; position: relative; top: 10%; padding-left: 10%"></div>
     </div>`,
    percentNames,
  );
  run("percentages of an area after a change", ({ root, element }) => {
    root.innerHTML = `${percentStyle}<div id=grid class=q><div id=item></div></div>`;
    const { style } = element("item");
    style.cssText = "position: relative; left: 10%; padding-left: 10%; grid-area: 1 / 1";
    const read = () => {
      const { left, paddingLeft, width } = getComputedStyle(element("item"));
      return [left, paddingLeft, width].join(" ");
    };
    const record = [read()];
    const change = (f) => {
      f();
      record.push(read());
    };
    change(() => (style.gridArea = "2 / 2"));
    change(() => (element("grid").style.gridTemplateColumns = "40px 80px"));
    // Without a margin and a padding, the item keeps the area that it had. Chrome resolves the whole style anew only as
    // the declaration goes: with "0" in its place, the item would still go by its area.
    change(() => (style.paddingLeft = ""));
    change(() => (element("grid").style.gridTemplateColumns = "40px 100px"));
    change(() => (style.marginLeft = "1px"));
    change(() => (element("grid").style.display = "block"));
    change(() => (style.marginLeft = ""));
    change(() => (element("grid").style.display = "grid"));
    return record;
  });

  return JSON.stringify(cases);
})();
