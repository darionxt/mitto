// The sizes of boxes in block layout, which tests/test_page_layout.py runs in the Page program and compares with what
// Chrome 157 gave for the same script, in tests/data/layout_cases.json. Its value is the record as JSON: what each case
// gave, by name. No case has a scrollbar or a size that a font or the window decides.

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
  const INSETS = "top right bottom left width height";
  sizes(
    "positioned boxes in a padding box",
    `<style>.r { position: relative; width: 200px; height: 100px; padding: 10px; border: 3px solid }
       .r > div { position: absolute }</style>
     <div class=r>
       <div id=start style="top: 0; left: 0; width: 50%; height: 50%"></div>
       <div id=end style="bottom: 5px; right: 5%; width: 8px; height: 8px"></div>
       <div id=stretched style="inset: 10%"></div>
       <div id=centered style="inset: 0; margin: auto; width: 20px; height: 40px"></div>
       <div id=shifted style="inset: 5px; margin: 10px auto 0 4px; width: 20px; height: 40px"></div>
       <div id=wide style="left: 5px; right: 5px; width: 500px; margin: 0 auto"></div>
       <div id=least style="top: 0; bottom: 0; min-height: 200px; max-width: 30px; left: 0; right: 0"></div>
       <div id=ratio style="top: 10px; bottom: 10px; aspect-ratio: 2 / 1"></div>
       <div id=content style="width: max-content"><div style="width: 33px; height: 7px"></div></div>
       <div id=shrunk style="right: 180px"><div style="width: 60px; height: 7px"></div></div>
       <div id=padded style="inset: 10px 20px; padding: 5px 10%; border: 2px solid; box-sizing: border-box"></div>
     </div>`,
    `${INSETS} margin-top margin-right margin-left`,
  );
  sizes(
    "static positions",
    `<style>.a { position: absolute; width: 5px; height: 5px }</style>
     <div style="position: relative; padding: 4px">
       <div style="height: 10px; margin-bottom: 7px"></div><div id=first class=a></div>
       <div style="margin: 20px 30px"><div id=second class=a style="margin: 3px"></div><div style="height: 9px"></div>
         <div id=third class=a></div></div>
       <div style="float: left; width: 40px; height: 30px"></div><div id=beside class=a></div>
       <div dir=rtl><div id=rtl class=a></div></div>
       <div dir=rtl style="width: 100px"><div id=inner class=a style="width: 110px"></div></div>
       <div style="writing-mode: vertical-rl; width: 50px; height: 60px"><div style="width: 8px"></div>
         <div id=vertical class=a></div></div>
       <div id=block class=a style="left: 9px"></div><div id=inline class=a style="top: 9px"></div>
     </div>`,
    INSETS,
  );
  sizes(
    "positioned boxes and floats among lines",
    `<style>.l { position: relative; width: 100px; font-size: 0; line-height: 0; margin-bottom: 5px }
       .l i { display: inline-block; vertical-align: top; width: 30px; height: 10px }
       .a { position: absolute; width: 5px; height: 5px }</style>
     <div class=l><span id=first class=a></span><i></i><span id=inline class=a></span><i></i>
       <div id=block class=a></div><i></i><i></i><span id=second class=a></span><div id=below class=a></div></div>
     <div class=l dir=rtl><i></i><span id=rtl class=a></span><i></i><div id=rtlblock class=a></div></div>
     <div class=l style="text-align: center"><span id=alone class=a></span><div id=aloneblock class=a></div></div>
     <div class=l style="text-align: center"><i></i><span id=centered class=a></span></div>
     <div class=l style="text-indent: 7px"><span id=indented class=a></span><div id=notindented class=a></div>
       <i></i></div>
     <div class=l><span style="padding-left: 3px"><i></i><b id=nested class=a style="width: 10%"></b></span></div>
     <div class=l><i></i><div id=placed class=a style="inset: 10% 20% auto auto; padding-left: 5%"></div></div>
     <div class=l><i></i><div id=float style="float: left; width: 25%; height: 4px">
       <div id=infloat style="width: 50%"></div></div><span id=besidefloat class=a></span></div>
     <div class=l><i id=atomic style="width: 50%; height: 40px; overflow: hidden">
       <div id=padded style="padding-left: 10%"></div><div id=stuck style="position: sticky; top: 10%"></div></i>
     </div>`,
    `${INSETS} padding-left`,
  );
  const lines = (id) =>
    [0, 1, 2, 3, 4, 5].map((line) => `<b id=${id}${line} class=a style="inset: auto"></b><i></i><br>`).join("");
  const beside = (id, style, attributes = "") =>
    `<div class=l ${attributes}><u style="${style}"></u>${lines(id)}</div>`;
  sizes(
    "lines beside shapes",
    `<style>.l { position: relative; width: 200px; height: 130px; font-size: 0; line-height: 0; margin-bottom: 5px }
       .l i { display: inline-block; vertical-align: top; width: 10px; height: 20px }
       .l u { float: left; width: 100px; height: 100px }
       .a { position: absolute }</style>
     ${beside("none", "")}
     ${beside("circle", "shape-outside: circle(50%)")}
     ${beside("placed", "shape-outside: circle(30px at 25% 40px)")}
     ${beside("ellipse", "shape-outside: ellipse(40% 25% at 50% 50%)")}
     ${beside("inset", "shape-outside: inset(10px 20px 30px 5px)")}
     ${beside("round", "shape-outside: inset(10px 20px 30px 5px round 25px)")}
     ${beside("polygon", "shape-outside: polygon(0 0, 100% 0, 30% 50%, 100% 100%, 0 100%)")}
     ${beside("evenodd", "shape-outside: polygon(evenodd, 0 0, 80% 0, 80% 80%, 0 80%, 0 20%, 40% 20%, 40% 40%, 0 40%)")}
     ${beside("margin", "shape-outside: circle(30%); shape-margin: 10px")}
     ${beside("percent", "shape-outside: polygon(0 0, 50% 0, 0 100%); shape-margin: 5%")}
     ${beside("box", "margin: 5px 10px; box-sizing: border-box; border: 3px solid; padding: 7px;" +
       " shape-outside: content-box")}
     ${beside("corners", "border-radius: 50px; margin: 6px; shape-outside: border-box")}
     ${beside("outer", "border-radius: 20px; margin: 15px; shape-outside: margin-box")}
     ${beside("both", "padding: 10px; width: 80px; height: 80px; shape-outside: circle(50%) padding-box")}
     ${beside("rtl", "float: right; shape-outside: circle(50%)", "dir=rtl")}
     ${beside("rtlmargin", "float: right; shape-outside: polygon(100% 0, 0 50%, 100% 100%); shape-margin: 4px",
       "dir=rtl")}
     ${beside("two", "shape-outside: circle(50%)").replace("</u>", '</u><u style="shape-outside: inset(20px)"></u>')}`,
    "left right top",
  );
  const LINES = `<style>.l { width: 100px; font-size: 0; line-height: 0; margin-bottom: 5px }
    .l i { display: inline-block; vertical-align: top; width: 30px; height: 10px }
    .r { position: relative; padding: 4px 3px; border: solid; border-width: 1px 2px }
    .a { position: absolute; inset: 0 }</style>`;
  sizes(
    "positioned boxes in an inline box",
    `${LINES}
     <div class=l><i></i><span class=r><i></i><b id=line class=a></b></span><i></i></div>
     <div class=l><span class=r><i></i><i></i><i></i><i></i><i></i><b id=lines class=a></b></span></div>
     <div class=l><i></i><i></i><span class=r><i></i><i></i><i></i><i></i><i></i><b id=none class=a></b></span></div>
     <div class=l><i></i><span class=r><i></i><b id=percent class=a style="inset: 10% 20%; padding-left: 10%"></b>
       <b id=sized class=a style="inset: auto 0 0 auto; width: 50%; height: 50%"></b>
       <b id=static class=a style="inset: auto; width: 5px; height: 5px"></b></span></div>
     <div class=l><i></i><span class=r><i></i><i style="width: 9px"><b id=inlineblock class=a></b></i></span></div>
     <div class=l><i></i><span class=r><i></i><div style="height: 12px"><b id=block class=a></b></div></span></div>
     <div class=l><i></i><span class=r><i></i><i style="float: right"><b id=float class=a></b></i></span></div>
     <div class=l><span class=r><i></i><span class=r><i></i><b id=inner class=a></b></span></span></div>
     <div class=l><span class=r><i></i><span><i></i><b id=outer class=a></b></span></span></div>
     <div class=l><span class=r><b id=alone class=a></b></span></div>
     <div class=l style="position: relative"><i></i><span class=a id=made><i></i><b id=in class=a></b></span></div>`,
    `${INSETS} padding-left`,
  );
  sizes(
    "directions of inline boxes with positioned ones",
    `${LINES}
     <style>.r { border-width: 1px 2px 3px 6px }</style>
     <div class=l dir=rtl><i></i><span class=r><i></i><i></i><i></i><b id=rtl class=a></b></span></div>
     <div class=l><i></i><span class=r dir=rtl><i></i><b id=opposite class=a></b></span></div>
     <div class=l><i></i><span class=r dir=rtl><i></i><i></i><i></i><b id=oppositelines class=a></b></span></div>
     <div class=l style="writing-mode: vertical-rl; height: 90px"><i></i><span class=r><i></i><b id=rl class=a></b>
       </span></div>`,
    INSETS,
  );
  sizes(
    "fixed boxes in an inline box",
    `${LINES}<style>.a { position: fixed }</style>
     <div style="contain: layout; width: 200px; height: 100px">
       <div class=l><span class=r><i></i><b id=fixed class=a></b></span></div>
       <div class=l><span class=r style="transform: scale(1)"><i></i><b id=transformed class=a></b></span></div></div>`,
    INSETS,
  );
  sizes(
    "relative boxes in an inline box",
    `${LINES}<style>.p { position: relative; top: 50%; left: 10% }</style>
     <div class=l style="height: 60px"><span class=r><i id=line class=p></i></span></div>
     <div class=l style="height: 60px"><span class=r><i id=lines class=p></i><i></i><i></i><i></i><i></i></span></div>
     <div class=l style="height: 60px"><span><i></i><i></i><i></i><i id=plain class=p></i></span></div>
     <div class=l><span class=r><i></i><i></i><i></i><i id=auto class=p style="top: auto; bottom: 25%"></i></span></div>
     <div class=l style="height: 60px"><span class=r><i></i><span id=inline class=p><i></i></span></span></div>`,
    INSETS,
  );
  run("positioned boxes in an inline box that changes", ({ root, element, read }) => {
    root.innerHTML = `${LINES}<div class=l id=l style="position: relative; height: 70px"><i id=i></i><span class=r id=r>
      <i></i><i id=last></i><b id=a class=a></b></span></div>`;
    const readA = () => {
      const style = getComputedStyle(element("a"));
      return INSETS.split(" ").map((name) => style.getPropertyValue(name)).join(" ");
    };
    const record = [readA()];
    const change = (id, style) => {
      element(id).style.cssText += style;
      record.push([id, style, readA()]);
    };
    change("i", "; width: 10px");
    change("l", "; width: 200px");
    change("l", "; text-align: center");
    change("last", "; height: 25px");
    change("r", "; padding: 0");
    change("last", "; display: none");
    change("r", "; position: static");
    change("r", "; position: sticky");
    change("l", "; width: 30px");
    change("r", "; display: block");
    change("r", "; display: inline");
    record.push(read(INSETS));
    return record;
  });
  sizes(
    "positioned boxes and floats among texts",
    `<div style="position: relative; width: 200px; height: 60px">some text
       <div id=placed style="position: absolute; top: 10%; right: 5%; width: 50%; height: 7px; padding-left: 5%"></div>
       and <b>more <i id=stretched style="position: absolute; inset: 5px 10%"></i></b> of it
       <div id=float style="float: right; width: 25%; height: 20%">
         <div id=in style="width: 50%; height: 3px"></div></div>
     </div>`,
    `${INSETS} padding-left`,
  );
  sizes(
    "directions of positioned boxes",
    `<style>.r { position: relative; width: 200px; height: 100px } .r > div { position: absolute }</style>
     <div class=r dir=rtl><div id=rtl style="left: 10px; right: 20px; width: 50px; height: 5px"></div>
       <div id=over style="left: 10px; right: 20px; width: 300px; margin: 0 auto"></div></div>
     <div class=r style="writing-mode: vertical-rl"><div id=rl style="inset: 10px; width: 50px"></div>
       <div id=rlauto style="top: 10%; height: 30px"><div style="width: 12px"></div></div></div>
     <div class=r><div id=lr style="writing-mode: vertical-lr; inset: auto 10px 10px auto; padding: 3px">
       <div style="height: 14px; width: 4px"></div></div></div>
     <div class=r style="writing-mode: vertical-lr; direction: rtl"><div id=lrrtl style="width: 9px; height: 9px"></div>
     </div>`,
    INSETS,
  );
  sizes(
    "alignment of positioned boxes",
    `<style>.r { position: relative; width: 200px; height: 100px } .r > div { position: absolute }</style>
     <div class=r style="justify-items: end">
       <div id=center style="inset: 0; place-self: center; width: 20px; height: 10px"></div>
       <div id=end style="inset: 10px; place-self: end; width: 20px; height: 10px"></div>
       <div id=stretch style="inset: 10px; place-self: stretch; width: auto"></div>
       <div id=fit style="inset: 10px; justify-self: start"><div style="width: 11px; height: 6px"></div></div>
       <div id=safe style="inset: 0; place-self: safe center; width: 300px; height: 120px"></div>
       <div id=unsafe style="inset: 0; place-self: unsafe center; width: 300px; height: 120px"></div>
       <div id=overflow style="inset: 0; place-self: end; width: 300px; height: 120px"></div>
     </div>`,
    INSETS,
  );
  run("the containers of positioned boxes", ({ root, element, read }) => {
    root.innerHTML = `<div id=outer style="position: relative; height: 90px"><div style="height: 40px; width: 60px"
      id=inner><div id=a style="position: absolute; inset: 0"></div>
      <div id=f style="position: fixed; width: 10px; height: 10%"></div></div></div>`;
    root.style.contain = "layout";
    const record = [read()];
    const styles = ["position: relative", "contain: layout", "contain: paint", "contain: size", "perspective: 1px"];
    styles.push("transform-style: preserve-3d", "container-type: size", "position: sticky", "");
    for (const style of styles) {
      element("inner").style.cssText = `height: 40px; width: 60px; ${style}`;
      record.push([style, getComputedStyle(element("a")).width, getComputedStyle(element("f")).height]);
    }
    element("a").style.position = "static";
    record.push(read());
    return record;
  });
  run("the styles that make an inline container", ({ root, element }) => {
    root.innerHTML = `<div style="position: relative; width: 200px; font-size: 0"><span id=s>
      <i style="display: inline-block; width: 30px; height: 10px"></i>
      <div id=f style="position: fixed; left: 10%; width: 50%"></div>
      <div id=a style="position: absolute; left: 10%; width: 50%"></div></span></div>`;
    const styles = ["", "position: relative", "transform: translateX(0)", "filter: blur(0)"];
    styles.push("backdrop-filter: blur(0)", "will-change: filter", "will-change: transform", "will-change: contain");
    styles.push("will-change: position");
    return styles.map((style) => {
      element("s").style.cssText = style;
      const fixed = getComputedStyle(element("f"));
      const absolute = getComputedStyle(element("a"));
      // The window decides the size of a fixed box that goes by the view.
      return [style, fixed.width === "15px", fixed.left === "3px", absolute.width, absolute.left];
    });
  });
  run("the styles that make a container", ({ root, element }) => {
    root.innerHTML = `<div id=t><div style="position: relative; height: 30px">
      <div id=f style="position: fixed; width: 50%; height: 50%"></div></div>
      <div id=a style="position: absolute; width: 50%; height: 50%"></div></div>`;
    root.style.cssText += "; position: relative; height: 300px";
    const styles = ["", "opacity: 0.5", "position: relative", "transform: translateX(0)", "translate: 0"];
    styles.push("rotate: 0deg", "scale: 1", "offset-path: path('M 0 0 H 1')", "offset-position: left");
    styles.push("offset-position: normal", "perspective: 1px", "transform-style: preserve-3d; opacity: 0.5");
    styles.push("contain: layout", "contain: size", "filter: blur(0)", "backdrop-filter: blur(0)");
    const names = ["transform", "-webkit-transform", "perspective", "transform-style", "translate", "rotate", "scale"];
    names.push("offset", "offset-path", "offset-position", "contain", "top, filter", "backdrop-filter", "position");
    names.push("opacity, contents");
    styles.push(...names.map((name) => `will-change: ${name}`));
    // Whether each box goes by #t, which is 200px by 100px.
    const read = () => ["f", "a"].map((id) => getComputedStyle(element(id)).width === "100px");
    const record = styles.map((style) => {
      element("t").style.cssText = `width: 200px; height: 100px; ${style}`;
      return [style, ...read()];
    });
    // The insets of a fixed box in a transformed one.
    element("t").style.cssText = "width: 200px; height: 100px; transform: translateX(0)";
    element("f").style.cssText += "; inset: 10% auto auto 5%";
    const { top, right, bottom, left } = getComputedStyle(element("f"));
    record.push([top, right, bottom, left]);
    // The root element's own effects are for the whole canvas.
    const html = document.documentElement;
    element("t").style.cssText = "";
    for (const style of ["", "filter: blur(1px)", "will-change: filter", "transform: rotate(0deg)"]) {
      html.style.cssText = `height: 100px; ${style}`;
      record.push([style, getComputedStyle(element("f")).height === "50px"]);
    }
    html.removeAttribute("style");
    return record;
  });
  run("positioned boxes that change", ({ root, element, read }) => {
    root.innerHTML = `<div id=r style="position: relative; height: 50px"><div id=before style="height: 5px"></div>
      <div id=a style="position: absolute; left: 10px; bottom: 10px; width: 10%"><div id=in style="height: 3px"></div>
      </div></div>`;
    const record = [read(INSETS)];
    const change = (id, style) => {
      element(id).style.cssText += style;
      record.push(read(INSETS));
    };
    change("a", "; left: 25px");
    change("in", "; height: 13px");
    change("r", "; width: 100px");
    change("r", "; height: 80px");
    change("a", "; bottom: auto");
    change("before", "; height: 15px");
    change("a", "; position: static");
    change("a", "; position: absolute");
    return record;
  });
  run("sticky boxes", ({ root, read }) => {
    root.innerHTML = `<div style="overflow: hidden; width: 200px; height: 100px; padding: 10px">
        <div id=lengths style="position: sticky; top: 10%; left: 5%; height: 10px"></div>
        <div id=end style="position: sticky; bottom: 25%; right: calc(10% + 1px); height: 10px"></div>
        <div id=fixed style="position: sticky; top: 7px; height: 10px"></div>
        <div style="overflow-x: hidden; overflow-y: clip; width: 50px">
          <div id=axes style="position: sticky; top: 10%; left: 10%; height: 10px"></div></div>
        <div id=none style="position: sticky; height: 10px"></div>
        <div style="height: 300px"></div></div>`;
    return read(INSETS);
  });
  run("sticky inline boxes", ({ root, element, read }) => {
    root.innerHTML = `${LINES}<style>.s { position: sticky }</style>
      <div style="overflow: hidden; width: 200px; height: 100px; padding: 10px">
        <div class=l><span id=lengths class=s style="top: 10%; left: 5%"><i></i></span></div>
        <div class=l><span id=end class=s style="bottom: 25%; right: calc(10% + 1px)"><i></i><i></i><i></i><i></i>
          </span></div>
        <div class=l><span id=outer class=s style="top: 7px"><i></i>
          <span id=inner class=s style="top: 20%"><i></i></span><i id=box class=s style="top: 30%"></i>
          <div id=block class=s style="top: 40%; height: 4px"></div></span></div>
        <div class=l><span id=none class=s><i></i></span></div>
        <div style="height: 300px"></div></div>`;
    // The first box that is no inline one asks for the layout that the others go by.
    const record = [read(INSETS), read(INSETS)];
    element("lengths").style.top = "50%";
    record.push(getComputedStyle(element("lengths")).top, read(INSETS).box, getComputedStyle(element("lengths")).top);
    return record;
  });
  run("dialogs and popovers", ({ root, element }) => {
    // The size of the viewport differs.
    root.innerHTML = `<style>[popover], dialog { border: 1px solid; padding: 0 } #view { position: fixed; inset: 0 }
        #tall { height: 200% } .b::backdrop { width: 50px }</style>
      <div id=view></div>
      <div style="position: relative; width: 300px; height: 200px"><div style="height: 13px"></div>
        <dialog id=dialog><div style="width: 50px; height: 30px"></div></dialog></div>
      <dialog id=tall></dialog><div id=popover popover><div style="width: 20px; height: 10px"></div></div>`;
    const numbers = (target, names, pseudo) => {
      const style = getComputedStyle(target, pseudo);
      return names.split(" ").map((name) => Number.parseFloat(style.getPropertyValue(name)));
    };
    const [viewWidth, viewHeight] = numbers(element("view"), "width height");
    const read = (target) => {
      const [top, bottom, left, right] = numbers(target, "margin-top margin-bottom margin-left margin-right");
      const centered = [Math.abs(top - bottom) < 0.1, Math.abs(left - right) < 0.1];
      const [width, height] = numbers(target, "width height");
      const free = [viewHeight - height - 2 - top - bottom, viewWidth - width - 2 - left - right];
      const backdrop = getComputedStyle(target, "::backdrop");
      const covers = [backdrop.width === `${viewWidth}px`, backdrop.height === `${viewHeight}px`];
      const { position, overlay } = getComputedStyle(target);
      return [width, height, centered, free.map(Math.round), position, overlay, covers];
    };
    const dialog = element("dialog");
    const record = [];
    dialog.show();
    record.push(read(dialog), numbers(dialog, "top left"));
    dialog.close();
    dialog.showModal();
    record.push(read(dialog), numbers(dialog, "top left bottom right"));
    dialog.className = "b";
    record.push(getComputedStyle(dialog, "::backdrop").width);
    dialog.close();
    record.push([getComputedStyle(dialog).display, getComputedStyle(dialog, "::backdrop").width]);
    const tall = element("tall");
    tall.showModal();
    // It is as high as the user agent lets it be.
    record.push([
      getComputedStyle(tall).overflow,
      Math.abs(viewHeight - numbers(tall, "height")[0]) < 60,
      numbers(tall, "margin-top margin-bottom"),
    ]);
    tall.close();
    const popover = element("popover");
    popover.showPopover();
    record.push(read(popover), numbers(popover, "top left bottom right"));
    popover.hidePopover();
    record.push(getComputedStyle(popover).display);
    return record;
  });
  // What follows reads the z-index that a rule gives where its query holds.
  const queries = (conditions, name = "") =>
    conditions.map((condition, i) => `@container ${name} ${condition} { .q${i} { z-index: 1 } }`).join("\n");
  const answers = (count) =>
    Array.from({ length: count }, (_, i) => `<i class=q${i}></i>`).join("");
  const answered = (container) =>
    [...container.querySelectorAll("i")].map((e) => (getComputedStyle(e).zIndex === "1" ? 1 : 0)).join("");
  run("queries of the size of a container", ({ root }) => {
    const conditions = [
      "(width = 200px)", "(width > 200px)", "(width >= 200px)", "(min-width: 201px)", "(max-width: 200px)", "(width)",
      "(height = 100px)", "(height < 100.5px)", "(min-height: 100px)", "(height)", "(inline-size = 200px)",
      "(block-size = 100px)", "(150px < width < 250px)", "(250px > width >= 201px)", "(aspect-ratio = 2 / 1)",
      "(min-aspect-ratio: 3 / 1)", "(orientation: landscape)", "(orientation: portrait)", "not (width > 200px)",
      "(width > 200px) or (height = 100px)", "(width = 20em)", "(width = 10rem)", "(width = calc(150px + 5em))",
      "(inline-size > 100px) and (block-size > 100px)", "(width: 200px)", "(unknown: 200px)", "not (unknown: 200px)",
    ];
    const boxes = {
      size: "container-type: size; width: 200px; height: 100px; font-size: 10px",
      inline: "container-type: inline-size; width: 200px; height: 100px; font-size: 10px",
      padded: "container-type: size; width: 200px; height: 100px; padding: 10px; border: 5px solid; margin: 7px",
      "border-box": "container-type: size; box-sizing: border-box; width: 200px; height: 100px; padding: 10px",
      auto: "container-type: size",
      percent: "container-type: size; width: 40%; height: 50%",
      least: "container-type: size; width: 10px; min-width: 200px; min-height: 100px",
      "block flow": "container-type: size; width: 200px; height: 100px; writing-mode: vertical-rl",
      "block flow, inline size": "container-type: inline-size; width: 200px; height: 100px; writing-mode: vertical-rl",
      zoomed: "container-type: size; width: 200px; height: 100px; zoom: 2",
      positioned: "container-type: size; position: absolute; left: 0; width: 200px; top: 0; height: 100px",
      none: "container-type: size; width: 200px; height: 100px; display: none",
      contents: "container-type: size; width: 200px; height: 100px; display: contents",
      inlined: "container-type: size; width: 200px; height: 100px; display: inline",
      "table cell": "container-type: size; width: 200px; height: 100px; display: table-cell",
      normal: "width: 200px; height: 100px",
    };
    return Object.fromEntries(
      Object.entries(boxes).map(([name, style]) => {
        root.innerHTML = `<style>${queries(conditions)}</style><div style="height: 200px; position: relative">
          <div id=c style="${style}">${answers(conditions.length)}</div></div>`;
        return [name, answered(root)];
      }),
    );
  });
  run("containers in containers", ({ root, element }) => {
    const conditions = ["(width > 100px)", "outer (width > 100px)", "inner (width > 100px)", "(height > 10px)"];
    root.innerHTML = `<style>${queries(conditions)}
      @container outer (width > 200px) { #inner { width: 150px } }
      @container inner (width > 120px) { #child { width: 33px } }
      @container (width > 140px) { @container outer (width > 300px) { #child { height: 44px } } }</style>
      <div id=outer style="container: outer / size; width: 200px; height: 50px">
        <div id=inner style="container: inner / inline-size"><div id=child></div>${answers(conditions.length)}</div>
      </div>`;
    const child = getComputedStyle(element("child"));
    const read = () => [answered(root), getComputedStyle(element("inner")).width, child.width, child.height];
    const record = [read()];
    element("inner").style.width = "90px";
    record.push(read());
    element("inner").style.width = "";
    for (const width of ["250px", "350px", "80px"]) {
      element("outer").style.width = width;
      record.push(read());
    }
    element("outer").style.containerType = "normal";
    record.push(read());
    element("outer").style.containerType = "inline-size";
    element("outer").style.width = "500px";
    record.push(read());
    return record;
  });
  sizes(
    "units of containers",
    `<style>.u { width: 10cqw; height: 10cqh; margin: 1cqi 1cqb 1cqmin 1cqmax }</style>
     <div style="container-type: size; width: 200px; height: 100px"><div id=both class=u></div>
       <div style="container-type: inline-size; width: 150px; height: 70px"><div id=inline class=u></div>
         <div style="container-type: size; writing-mode: vertical-lr; width: 50px; height: 90px">
           <div id=vertical class=u></div><div id=horizontal class=u style="writing-mode: horizontal-tb"></div></div>
       </div>
       <div id=self class=u style="container-type: size"><div id=child class=u></div></div>
       <div id=calculated style="width: calc(50cqw - 10cqh + 1px); min-height: max(5cqh, 2px)"></div>
       <div style="font-size: 10cqh"><div id=font style="width: 2em"></div></div>
       <div style="zoom: 2"><div id=zoomed class=u></div></div>
     </div>
     <div style="container-type: size; width: 200px; height: 100px; zoom: 2"><div id=in-zoom class=u></div></div>
     <div style="container-type: size; width: 200px; height: 100px; padding: 20px"><div id=padded class=u></div></div>`,
    "width height margin",
  );
  run("units without a container", ({ root, element }) => {
    root.innerHTML = `<div id=e style="width: 10cqw; height: 10cqh"></div>
      <div style="container-type: inline-size; width: 300px"><div id=f style="width: 10cqw; height: 10cqh"></div></div>
      <div style="container-type: size; width: 300px; height: 50px; display: none">
        <div id=g style="width: 10cqw; height: 10cqh"></div></div>`;
    const near = (value, expected) => Math.abs(Number.parseFloat(value) - expected) < 0.1;
    const [e, f, g] = ["e", "f", "g"].map((id) => getComputedStyle(element(id)));
    return [
      near(e.width, innerWidth / 10), near(e.height, innerHeight / 10), f.width, near(f.height, innerHeight / 10),
      near(g.width, innerWidth / 10), near(g.height, innerHeight / 10),
    ];
  });
  run("units in queries", ({ root }) => {
    const conditions = [
      "(width = 50cqw)", "(width = 25cqw)", "(width = 100cqw)", "(height = 50cqh)", "(width > 10cqb)", "(width = 5em)",
      "(width = 5rem)",
    ];
    root.innerHTML = `<style>${queries(conditions, "c")}</style>
      <div style="container-type: size; width: 200px; height: 100px; font-size: 10px">
        <div style="container: c / size; width: 50%; height: 50%; font-size: 20px">${answers(conditions.length)}</div>
      </div>`;
    return answered(root);
  });
  run("boxes that come and go with a query", ({ root, element, read }) => {
    root.innerHTML = `<style>
      @container (width < 200px) { #a { display: none } #b { float: left; width: 30px } .c::before { content: "" } }
      @container (width >= 300px) { #b { position: absolute; top: 5px; height: 9px } #d { display: contents } }
      #a { height: 10px } #b { height: 20px } #e { height: 5px } #f { height: 3px }
      .c::before { display: block; height: 7px }
      @container (width > 250px) { #container::after { content: ""; display: block; height: 40px } }</style>
      <div id=outer><div id=container style="container-type: inline-size; width: 220px">
        <div id=a></div><div id=b></div><div id=c class=c></div><div id=d><div id=e></div></div></div><div id=f></div>
      </div>`;
    const record = [read("width height display")];
    for (const width of ["190px", "260px", "300px", "199px", "220px"]) {
      element("container").style.width = width;
      record.push([read("width height"), getComputedStyle(element("container"), "::after").height]);
    }
    return record;
  });
  run("a container that changes", ({ root, element }) => {
    root.innerHTML = `<style>#e { width: 33px } @container (width > 100px) { #e { width: 11px } }
      @container (width <= 100px) { #e { width: 22px } }</style>
      <div id=around style="width: 300px"><div id=c style="container-type: inline-size"><div id=e></div></div></div>
      <div id=other style="container-type: size; width: 50px; height: 50px"></div>`;
    const e = getComputedStyle(element("e"));
    const c = element("c");
    const record = [e.width];
    const change = (f) => {
      f();
      record.push(e.width);
    };
    change(() => (element("around").style.width = "90px"));
    change(() => (c.style.padding = "0 10px"));
    change(() => (element("around").style.width = "110px"));
    change(() => (c.style.padding = ""));
    change(() => (c.style.display = "none"));
    change(() => (c.style.display = ""));
    change(() => (c.style.display = "inline"));
    change(() => (c.style.display = "contents"));
    change(() => (c.style.display = ""));
    change(() => (c.style.containerType = ""));
    change(() => (c.style.containerType = "size"));
    change(() => element("other").append(element("e")));
    change(() => (element("other").style.width = "101px"));
    change(() => c.append(element("e")));
    change(() => c.remove());
    change(() => root.append(c));
    return record;
  });
  run("a container that gets a box without a size to contain", ({ root, element }) => {
    root.innerHTML = `<style id=s></style>
      <div id=around><div id=c><p><b id=e></b></p></div></div>`;
    const rules = `#around { container: around / inline-size; width: 200px } #c { container-type: inline-size }
      #e { top: 3px } @container (width > 100px) { #e { top: 1px } } @container (width <= 100px) { #e { top: 2px } }`;
    const read = () => getComputedStyle(element("e")).top;
    const record = [];
    for (const display of ["inline", "table", "table-row", "table-cell", "inline-block", "flex"]) {
      const values = [];
      // Along with the container nothing changes, or something in it does, or a value that what is in it inherits.
      for (const change of ["", ".run #e { left: 1px }", ".run #c { color: red }"]) {
        element("s").textContent = `${rules} .run #c { display: ${display} } ${change}`;
        values.push(read());
        root.className = "run";
        values.push(read());
        // The box is there by now.
        element("e").style.right = "1px";
        values.push(read());
        element("e").style.right = "";
        root.className = "";
      }
      record.push([display, values.join(" ")]);
    }
    // A query of the container around it changes it, without and with a unit in there that goes by that one.
    for (const unit of ["", "#c { height: 1cqw }"]) {
      element("around").style.width = "";
      element("s").textContent = `${rules} @container around (width > 300px) { #c { display: inline } } ${unit}`;
      const values = [read()];
      for (const width of ["250px", "400px", "500px", "200px"]) {
        element("around").style.width = width;
        values.push(read());
      }
      record.push(values.join(" "));
    }
    return record;
  });
  run("a container that changes its slot", ({ root, element }) => {
    root.innerHTML = `<style>b { display: block; top: 1px } @container (width > 100px) { b { top: 2px } }</style>
      <div id=host><div id=c slot=wide style="container-type: inline-size"><b id=b></b></div></div>`;
    element("host").attachShadow({ mode: "open" }).innerHTML =
      "<slot name=wide></slot><div style='width: 50px'><slot name=narrow></slot></div>";
    const style = getComputedStyle(element("b"));
    const record = [style.top];
    for (const slot of ["narrow", "wide", "none", "narrow"]) {
      element("c").slot = slot;
      record.push([style.top, style.width]);
    }
    return record;
  });
  run("a container in hidden content", ({ root, element }) => {
    root.innerHTML = `<style>#c { container-type: inline-size; width: 200px } p { width: 10cqw }
      @container (width > 100px) { p { z-index: 1 } }</style><div id=o><div id=c><p id=e></p></div></div>`;
    const style = getComputedStyle(element("e"));
    // A unit without a container goes by the window.
    const read = () => {
      const byWindow = Math.abs(Number.parseFloat(style.width) - innerWidth / 10) < 0.1;
      return `${byWindow ? "window" : style.width} ${style.zIndex}`;
    };
    const record = [read()];
    const change = (f) => {
      f();
      record.push(read());
    };
    const c = element("c");
    change(() => (element("o").style.contentVisibility = "hidden"));
    change(() => element("e").style.setProperty("--x", "1"));
    change(() => (c.style.display = "none"));
    change(() => (c.style.display = "contents"));
    change(() => (c.style.display = ""));
    change(() => (c.style.containerType = "normal"));
    change(() => (c.style.containerType = ""));
    change(() => (element("o").style.contentVisibility = ""));
    return record;
  });
  run("containers of shadow trees", ({ root }) => {
    root.innerHTML = `<style>@container (width > 100px) { b { width: 10px } } b { display: block; width: 1px }</style>
      <div id=host style="container-type: inline-size; width: 200px"><b id=slotted></b></div>`;
    const host = root.querySelector("#host");
    const shadow = host.attachShadow({ mode: "open" });
    shadow.innerHTML = `<style>@container (width > 100px) { p { width: 20px } ::slotted(b) { height: 30px } }
      p { margin: 0; width: 2px }</style>
      <div style="container-type: inline-size; width: 50px"><slot></slot></div><p></p>`;
    const read = () => {
      const slotted = getComputedStyle(host.firstChild);
      return [slotted.width, slotted.height, getComputedStyle(shadow.querySelector("p")).width];
    };
    const record = [read()];
    shadow.querySelector("div").style.width = "150px";
    record.push(read());
    host.style.width = "90px";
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
    record.push(getComputedStyle(html).writingMode, getComputedStyle(body).writingMode, getComputedStyle(body).width);
    html.style.cssText = "container-type: inline-size; width: 300px";
    body.innerHTML = `<style>@container (width < 301px) { body { margin: 20px; overflow: clip } }</style>`;
    record.push(getComputedStyle(body).width, getComputedStyle(body).overflow);
    html.style.width = "400px";
    record.push(getComputedStyle(body).width, getComputedStyle(body).overflow);
    body.textContent = "";
    html.removeAttribute("style");
    body.removeAttribute("style");
    return record;
  });

  return JSON.stringify(cases);
})();
