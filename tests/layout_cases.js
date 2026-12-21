// The sizes of boxes in block layout, which tests/test_page_layout.py runs in the Page program and compares with what
// Chrome 157 gave for the same script, in tests/data/layout_cases.json. Its value is the record as JSON: what each case
// gave, by name. No case has text, a scrollbar or a size that the window decides.

(() => {
  const cases = {};
  const run = (name, f) => {
    const root = document.createElement("div");
    root.style.cssText = "width: 500px; display: flow-root";
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    // The used values of each element that has an ID, in their order.
    const read = (names = "width height") =>
      Object.fromEntries(
        [...root.querySelectorAll("[id]")].map((e) => {
          const style = getComputedStyle(e);
          return [e.id, names.split(" ").map((property) => style.getPropertyValue(property)).join(" ")];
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

  sizes(
    "widths",
    `<div id=auto></div><div id=length style="width: 120.3px"></div><div id=percent style="width: 33.3%"></div>
     <div id=calc style="width: calc(50% - 7px)"></div><div id=least style="width: 10px; min-width: 25%"></div>
     <div id=most style="max-width: 80px"></div>
     <div id=both style="width: 90px; min-width: 70px; max-width: 60px"></div>
     <div id=stretch style="width: stretch; margin: 0 10px"></div>
     <div id=fit style="width: fit-content"></div>
     <div id=content style="width: min-content"><div style="width: 30px"></div></div>`,
  );
  sizes(
    "heights",
    `<div id=auto><div style="height: 12px"></div><div style="height: 30.5px"></div></div>
     <div id=length style="height: 40px"><div id=half style="height: 50%"></div></div>
     <div id=percent style="height: 50%"></div>
     <div id=least style="min-height: 15px"><div id=nothing style="height: 100%"></div></div>
     <div id=most style="max-height: 15px"><div id=over style="height: 100px"></div></div>
     <div id=ratio style="width: 50px; aspect-ratio: 2 / 1"></div>
     <div id=tall style="height: 50px; aspect-ratio: 2 / 1"></div>`,
  );
  sizes(
    "box-sizing, padding and border",
    `<div id=content style="width: 100px; height: 50px; padding: 5px 10%; border: 3px solid"></div>
     <div id=border style="box-sizing: border-box; width: 100px; height: 50px; padding: 5px 10%; border: 3px solid">
     </div>
     <div id=small style="box-sizing: border-box; width: 10px; height: 10px; padding: 20px; border: 1px solid"></div>
     <div id=auto style="padding: 1em 2em; font-size: 20px; border-left: 7px solid"><div id=in></div></div>`,
    "width height padding-top padding-left padding-inline",
  );
  sizes(
    "margins",
    `<div id=auto style="width: 100px; margin: 0 auto"></div><div id=left style="width: 100px; margin-left: auto"></div>
     <div id=percent style="margin: 10%"></div><div id=negative style="margin: 0 -20px"></div>
     <div id=over style="width: 600px; margin: 0 auto"></div>
     <div id=rtl style="direction: rtl"><div id=in style="width: 100px; margin: 0 5px"></div></div>`,
    "width margin margin-left margin-right margin-inline-start",
  );
  sizes(
    "margins that collapse",
    `<div id=siblings style="display: flow-root"><div style="height: 10px; margin: 15px 0"></div>
       <div style="height: 10px; margin: 25px 0"></div></div>
     <div id=negative style="display: flow-root"><div style="height: 10px; margin-bottom: 20px"></div>
       <div style="height: 10px; margin-top: -5px"></div></div>
     <div id=parent><div style="margin: 30px 0; height: 5px"></div></div>
     <div id=padded style="padding: 1px 0"><div style="margin: 30px 0; height: 5px"></div></div>
     <div id=empty style="display: flow-root"><div style="margin: 20px 0 40px"></div></div>
     <div id=through style="display: flow-root"><div style="height: 5px; margin-bottom: 10px"></div>
       <div style="margin: 20px 0"></div><div style="height: 5px; margin-top: 15px"></div></div>
     <div id=high style="display: flow-root"><div style="min-height: 50px">
       <div style="margin-bottom: 30px; height: 5px"></div></div></div>`,
  );
  sizes(
    "floats",
    `<div id=alone><div style="float: left; width: 50px; height: 50px"></div></div>
     <div id=context style="display: flow-root"><div style="float: left; width: 50px; height: 50px"></div></div>
     <div id=wrap style="display: flow-root"><div style="float: left; width: 300px; height: 20px"></div>
       <div style="float: left; width: 300px; height: 30px"></div></div>
     <div id=sides style="display: flow-root"><div style="float: left; width: 200px; height: 20px"></div>
       <div style="float: right; width: 200px; height: 30px"></div></div>
     <div id=clear style="display: flow-root"><div style="float: left; width: 50px; height: 50px"></div>
       <div style="clear: left; height: 10px"></div></div>
     <div id=clearance style="display: flow-root"><div style="float: left; width: 50px; height: 50px"></div>
       <div style="clear: both; height: 10px; margin-top: 70px"></div></div>
     <div id=shrink style="float: left; padding: 0 5px"><div style="width: 70px; margin: 0 4px"></div></div>
     <div id=two style="float: left"><div style="float: left; width: 30px"></div><div style="float: left; width: 40px">
       </div></div>
     <div id=margins style="float: left; margin: 5%"></div>`,
  );
  sizes(
    "a formatting context beside floats",
    `<div style="float: left; width: 120px; height: 40px"></div>
     <div id=beside style="display: flow-root; height: 10px"></div>
     <div id=hidden style="overflow: hidden; height: 10px; margin-left: 30px"></div>
     <div id=wide style="display: flow-root; width: 450px; height: 10px"></div>
     <div id=below style="display: flow-root; height: 10px"></div>`,
  );
  sizes(
    "writing modes",
    `<div id=vertical style="writing-mode: vertical-rl; height: 100px"><div id=line style="width: 20px"></div>
       <div id=percent style="height: 50%; width: 10px; margin: 10%"></div></div>
     <div id=orthogonal style="writing-mode: vertical-lr">
       <div id=across style="writing-mode: horizontal-tb; height: 7px; width: 60px"></div></div>
     <div id=logical style="inline-size: 80px; block-size: 20px; margin-inline: 5px 6px; padding-block: 1px 2px">
     </div>`,
    "width height margin inline-size block-size padding-top",
  );
  sizes(
    "boxes without a size",
    `<div id=none style="display: none; width: 10%; height: auto"></div>
     <div id=contents style="display: contents; width: 50%"><div id=in style="height: 10%"></div></div>`,
    "width height margin-left padding-left",
  );
  sizes(
    "relative offsets",
    `<div style="height: 200px"><div id=percent style="position: relative; left: 10%; top: 25%"></div>
     <div id=auto style="position: relative"></div><div id=one style="position: relative; right: 5px; bottom: 5%"></div>
     <div id=both style="position: relative; left: 5px; right: 7px; top: calc(10% + 1px)"></div>
     <div id=static style="left: 10%; top: auto"></div></div>`,
    "left right top bottom inset inset-inline-start",
  );
  sizes(
    "containment",
    `<div id=size style="contain: size"><div id=in style="height: 20px"></div></div>
     <div id=intrinsic style="contain: size; contain-intrinsic-size: 70px 80px; float: left"></div>
     <div id=layout style="contain: layout"><div style="margin: 10px 0; height: 1px"></div></div>
     <div id=hidden style="content-visibility: hidden; contain-intrinsic-height: 33px"><p></p></div>`,
  );
  sizes(
    "zoom",
    `<div id=zoomed style="zoom: 2; width: 50px; padding: 1%">
       <div id=in style="height: 10.4px; margin: 5%"></div></div>`,
    "width height margin-top padding-top",
  );
  sizes(
    "white space",
    `<div id=blocks>  <div style="height: 3px"></div>  <div style="height: 4px"></div>  </div>
     <div id=contents><div style="display: contents">  <div style="height: 3px"></div> </div></div>`,
  );
  sizes("a closed details", `<details id=closed><summary style="height: 10px"></summary><p></p></details>`);
  sizes(
    "an open details",
    `<details id=open open><summary style="display: block; height: 10px"></summary><div id=in style="height: 5%"></div>
       <div style="height: 20px"></div></details>`,
  );

  run("what a change of style does", ({ root, element, read }) => {
    root.innerHTML = `<div id=a><div id=b style="height: 10px"></div><div id=c style="height: 20px"></div></div>`;
    const record = [read()];
    for (const [id, style] of [
      ["b", "height: 30px"],
      ["b", "height: 30px; display: none"],
      ["b", "height: 30px; float: left"],
      ["a", "display: flow-root"],
      ["a", "display: contents"],
      ["a", "width: 100px"],
      ["b", "height: 30px; width: 50%; margin-bottom: 5px"],
      ["b", "height: 30px; position: absolute"],
      ["c", "height: 30px; margin-top: -40px; padding: 1%"],
    ]) {
      element(id).style.cssText = style;
      const { a, c } = read();
      record.push([a, c]);
    }
    return record;
  });
  run("what a change of the tree does", ({ root, element, read }) => {
    root.innerHTML = `<div id=a><div id=b style="height: 10px"></div></div><div id=c style="height: 20px"></div>`;
    const record = [read()];
    element("a").append(element("c"));
    record.push(read());
    element("b").remove();
    record.push(read());
    const added = document.createElement("div");
    added.id = "d";
    added.style.cssText = "height: 5px; margin: 1px";
    element("a").prepend(added);
    record.push(read());
    root.prepend(element("c"));
    record.push(read());
    element("a").replaceChildren();
    record.push(read());
    return record;
  });
  run("what a change of a class does", ({ root, element, read }) => {
    root.innerHTML = `<style>.on #b { height: 50px } .on + div > i { display: block; height: 7px }</style>
      <div id=a><div id=b></div></div><div id=c><i></i></div>`;
    const record = [];
    for (const on of [false, true, false]) {
      element("a").classList.toggle("on", on);
      record.push(read());
    }
    return record;
  });
  run("a shadow tree", ({ root, element, read }) => {
    root.innerHTML = `<div id=host><div id=first style="height: 10px"></div>
      <div id=second slot=s style="height: 20px"></div></div>`;
    const record = [read()];
    const shadow = element("host").attachShadow({ mode: "open" });
    record.push(read());
    shadow.innerHTML = `<div style="padding: 1px"><slot name=s></slot></div>`;
    record.push(read());
    element("first").slot = "s";
    record.push(read());
    shadow.firstElementChild.append(document.createElement("slot"));
    element("second").slot = "";
    record.push(read());
    return record;
  });
  run("pseudo-elements", ({ root, element, read }) => {
    root.innerHTML = `<style>
        .x::before { content: ""; display: block; height: 10px; width: 50%; margin: 5px auto }
        .x::after { content: ""; display: block; clear: both; padding-top: 10% }
        .y::before { display: block } .y::after { content: none; height: 9px }
      </style>
      <div id=a class=x><div style="float: left; width: 1px; height: 30px"></div></div>
      <div id=b class=y><div style="height: 3px; margin: 2px 0"></div></div>`;
    const readOf = (id, pseudo) => {
      const style = getComputedStyle(element(id), pseudo);
      return ["width", "height", "margin-left", "padding-top", "display"].map((name) => style.getPropertyValue(name));
    };
    const record = [];
    for (const name of ["x", "y", "", "x"]) {
      element("a").className = name;
      record.push(read(), readOf("a", "::before"), readOf("a", "::after"));
    }
    record.push(readOf("b", "::before"), readOf("b", "::after"));
    element("a").style.display = "none";
    record.push(readOf("a", "::before"));
    return record;
  });
  // padding-inline and padding-block give used values without asking for a layout.
  run("the shorthands of two paddings", ({ root, element }) => {
    root.innerHTML = `<div id=in style="padding: 5px 10%"></div>`;
    const style = getComputedStyle(element("in"));
    const read = () => [style.paddingInline, style.paddingBlock];
    const record = [read(), style.paddingLeft, read()];
    root.style.width = "300px";
    record.push(read(), style.padding, read());
    element("in").style.cssText = "padding: 1px 2px; padding-left: 10%; writing-mode: vertical-rl";
    record.push(read());
    element("in").style.display = "none";
    record.push(read());
    return record;
  });
  run("the root element and the body", () => {
    const html = document.documentElement;
    const body = document.body;
    const before = [getComputedStyle(html).width === `${innerWidth}px`, getComputedStyle(body).margin];
    html.style.width = "400px";
    const record = [...before, getComputedStyle(body).width];
    body.style.cssText = "margin: 10%; height: 50px";
    record.push(getComputedStyle(body).width, getComputedStyle(body).margin, getComputedStyle(html).height);
    body.style.cssText = "writing-mode: vertical-rl";
    record.push(getComputedStyle(html).writingMode, getComputedStyle(body).writingMode);
    html.removeAttribute("style");
    body.removeAttribute("style");
    return record;
  });

  return JSON.stringify(cases);
})();
