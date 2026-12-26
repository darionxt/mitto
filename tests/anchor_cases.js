// Where CSS anchor positioning puts boxes, which tests/test_page_layout.py runs in the Page program and compares with
// what Chrome 157 gave for the same script, in tests/data/anchor_cases.json. Its value is the record as JSON: what each
// case gave, by name. No case has text, a scrollbar or a size that the window decides.

(() => {
  const cases = {};
  // Each case has a container of 400px by 300px with an anchor of 50px by 40px at 100px, 80px.
  const run = (name, f) => {
    const root = document.createElement("div");
    root.style.cssText = "position: relative; width: 400px; height: 300px";
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    // The used values of each element whose ID begins with a "b", in their order.
    const read = (names = "left top width height") =>
      Object.fromEntries(
        [...root.querySelectorAll("[id^=b]")].map((e) => {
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
  const ANCHOR = `<style>[id^=b] { position: absolute; width: 10px; height: 10px }</style>
    <div id=a style="position: absolute; left: 100px; top: 80px; width: 50px; height: 40px; anchor-name: --a"></div>`;
  const boxes = (styles) => styles.map((style, i) => `<div id=b${i} style="${style}"></div>`).join("");
  // A case of one box for each style.
  const places = (name, styles, { before = ANCHOR, names } = {}) =>
    run(name, ({ root, read }) => {
      root.innerHTML = before + boxes(styles);
      return read(names);
    });

  places("sides of a named anchor", [
    "left: anchor(--a left); top: anchor(--a top)",
    "left: anchor(--a right); top: anchor(--a bottom)",
    "right: anchor(--a left); bottom: anchor(--a top)",
    "right: anchor(--a right); bottom: anchor(--a bottom)",
    "left: anchor(--a start); top: anchor(--a end)",
    "left: anchor(--a self-end); top: anchor(--a self-start)",
    "left: anchor(--a inside); top: anchor(--a outside)",
    "right: anchor(--a inside); bottom: anchor(--a outside)",
    "left: anchor(--a center); top: anchor(--a 25%)",
    "right: anchor(--a center); bottom: anchor(--a 25%)",
    "left: anchor(--a -50%); top: anchor(--a 200%)",
    "left: calc(anchor(--a right) + 10px); top: calc(anchor(--a bottom) * 2)",
    "left: anchor(left --a); top: anchor(top --a)",
  ]);
  places("a box between sides", [
    "width: auto; height: auto; left: anchor(--a right); right: 0; top: 0; bottom: anchor(--a top)",
    "width: auto; height: auto; inset: anchor(--a inside)",
    "width: auto; height: auto; left: 5px; right: anchor(--a left); top: anchor(--a bottom); bottom: 10%",
    "width: auto; height: auto; left: anchor(--a right); right: anchor(--a left); top: 0; bottom: 0",
  ]);
  places("the default anchor", [
    "position-anchor: --a; left: anchor(right); top: anchor(bottom)",
    "left: anchor(right); top: anchor(bottom)",
    "position-anchor: --none; left: anchor(right, 7px); top: anchor(bottom, 8px)",
    "position-anchor: --none; left: anchor(--a right); top: anchor(bottom)",
    "position-anchor: auto; left: anchor(right, 3px)",
    "position-anchor: none; left: anchor(right, 3px)",
  ]);
  places("what cannot be resolved", [
    "left: anchor(--none right); top: 5px",
    "left: anchor(--none right, 12px); top: anchor(--none bottom, anchor(--a top))",
    "left: anchor(--a top, 6px); top: anchor(--a left, 7px)",
    "left: anchor(--a top); top: 5px",
    "position: relative; left: anchor(--a right, 9px); top: anchor(--a bottom)",
    "position: static; left: anchor(--a right, 9px)",
    "margin-left: anchor(--a right); left: 4px",
    "left: calc(1px + anchor(--none right, 2px) + anchor-size(--none width, 3px))",
  ]);
  places("sizes of anchors", [
    "width: anchor-size(--a width); height: anchor-size(--a height); left: 0; top: 0",
    "width: anchor-size(--a height); height: anchor-size(--a width); left: 0; top: 0",
    "width: anchor-size(--a inline); height: anchor-size(--a self-block); left: 0; top: 0",
    "position-anchor: --a; width: anchor-size(); height: calc(anchor-size() * 2); left: 0; top: 0",
    "width: anchor-size(--none width, 33px); height: anchor-size(--none width); left: 0; top: 0",
    "min-width: anchor-size(--a width); max-height: anchor-size(--a height); height: 90px; left: 0; top: 0",
    "position-anchor: --a; left: anchor-size(width); margin-top: anchor-size(height); top: 0",
  ]);
  places(
    "writing modes",
    [
      "writing-mode: vertical-rl; left: anchor(--a start); top: anchor(--a end)",
      "writing-mode: vertical-rl; left: anchor(--a self-start); top: anchor(--a self-end)",
      "direction: rtl; left: anchor(--a start); top: anchor(--a end)",
      "direction: rtl; left: anchor(--a self-start); top: anchor(--a self-end)",
      "writing-mode: vertical-rl; width: anchor-size(--a block); height: anchor-size(--a self-inline)",
      "writing-mode: vertical-rl; position-anchor: --a; position-area: start",
      "writing-mode: vertical-rl; position-anchor: --a; position-area: self-start",
      "direction: rtl; position-anchor: --a; position-area: block-end self-inline-start",
    ],
  );
  run("a container of another writing mode", ({ root, read }) => {
    root.style.writingMode = "vertical-rl";
    root.style.direction = "rtl";
    root.innerHTML =
      ANCHOR +
      boxes([
        "left: anchor(--a start); top: anchor(--a end)",
        "width: anchor-size(--a block); height: anchor-size(--a inline)",
        "position-anchor: --a; position-area: start",
        "position-anchor: --a; position-area: start end",
        "position-anchor: --a; position-area: top; align-self: start",
        "position-anchor: --a; inset: 0; justify-self: anchor-center; align-self: anchor-center",
      ]);
    return read();
  });

  const AREAS = [
    "none", "top", "bottom", "left", "right", "center", "top left", "top right", "bottom left", "bottom right",
    "span-all", "span-top", "span-left", "top span-left", "bottom span-right", "left span-top", "span-all top",
    "block-start", "inline-end", "start", "end", "start end", "span-start", "x-start", "y-end", "self-start",
    "center center", "center left", "x-start span-y-end", "span-inline-start block-end",
  ];
  places(
    "areas",
    AREAS.map((area) => `position-anchor: --a; position-area: ${area}`),
    { names: "left top right bottom" },
  );
  places(
    "areas that a box fills",
    AREAS.map((area) => `position-anchor: --a; position-area: ${area}; width: 100%; height: 50%`),
  );
  places("sizes and insets in an area", [
    "position-anchor: --a; position-area: bottom right; width: auto; height: auto; place-self: stretch",
    "position-anchor: --a; position-area: bottom right; inset: 5px",
    "position-anchor: --a; position-area: bottom right; inset: 10%; width: auto; height: auto",
    "position-anchor: --a; position-area: top left; margin: 4px",
    "position-anchor: --a; position-area: top left; right: 7px; bottom: 9px",
    "position-anchor: --a; position-area: top left; width: 130px; height: 100px",
    "position-anchor: --a; position-area: bottom; width: 300px",
    "position-anchor: --a; position-area: bottom; width: 500px",
    "position-anchor: --a; position-area: top; place-self: center",
    "position-anchor: --a; position-area: top; place-self: start",
    "position-anchor: --a; position-area: right; place-self: end",
    "position-anchor: --a; position-area: top; margin: auto",
    "position-anchor: --none; position-area: top",
    "position-area: top",
    "position-anchor: --a; position-area: top; left: anchor(--a left); top: anchor(--a top)",
  ]);
  places("an anchor that is partly outside", [
    "position-anchor: --o; position-area: top left",
    "position-anchor: --o; position-area: bottom right",
    "position-anchor: --o; position-area: center; width: 100%; height: 100%",
    "position-anchor: --o; position-area: right; width: 100%; height: 100%",
    "position-anchor: --o; inset: 0; place-self: anchor-center",
    "left: anchor(--o left); top: anchor(--o top)",
  ], {
    before: `${ANCHOR}<div style="position: absolute; left: -20px; top: 280px; width: 50px; height: 40px;
      anchor-name: --o"></div>`,
  });
  places("anchor-center", [
    "position-anchor: --a; justify-self: anchor-center",
    "position-anchor: --a; align-self: anchor-center",
    "position-anchor: --a; place-self: anchor-center; inset: 0",
    "position-anchor: --a; place-self: anchor-center; left: 0; top: 0",
    "position-anchor: --a; place-self: anchor-center; inset: 0; width: 200px; height: 200px",
    "position-anchor: --a; place-self: unsafe anchor-center; inset: 0; width: 240px; height: 240px",
    "position-anchor: --a; place-self: safe anchor-center; inset: 0; width: 240px; height: 240px",
    "position-anchor: --a; place-self: anchor-center; inset: 0; width: auto; height: auto",
    "position-anchor: --a; place-self: anchor-center; inset: 0; margin: 2px 4px 6px 8px",
    "position-anchor: --none; place-self: anchor-center; inset: 0",
    "place-self: anchor-center; inset: 0",
  ]);

  run("which anchor a name finds", ({ root, read }) => {
    root.innerHTML = `<style>[id^=b] { position: absolute; width: 10px; height: 10px } i { display: block }</style>
      <div id=b0 style="left: 5px; top: anchor(--x bottom, 1px)"></div>
      <i style="anchor-name: --x; height: 20px"></i>
      <div id=b1 style="left: 5px; top: anchor(--x bottom, 2px)"></div>
      <i style="anchor-name: --y, --x; height: 30px"></i>
      <div id=b2 style="left: 5px; top: anchor(--x bottom, 3px)">
        <div id=b3 style="top: anchor(--x bottom, 4px)"></div></div>
      <div style="position: relative; height: 10px"><i style="anchor-name: --z; height: 5px"></i>
        <div id=b4 style="top: anchor(--x bottom, 5px)"></div>
        <div id=b5 style="top: anchor(--z bottom, 6px)"></div></div>
      <div id=b6 style="top: anchor(--z bottom, 7px)"></div>
      <div id=b7 style="top: 200px; anchor-name: --w"></div>
      <div id=b8 style="top: anchor(--w bottom, 8px)"></div>
      <div id=b9 style="top: anchor(--v bottom, 9px)"></div>
      <div id=b10 style="top: 210px; anchor-name: --v"></div>
      <div id=b11 style="anchor-name: --u; top: anchor(--u bottom, 10px)"></div>
      <i style="display: none; anchor-name: --t"></i><div id=b12 style="top: anchor(--t bottom, 11px)"></div>
      <i style="display: contents; anchor-name: --s"></i><div id=b13 style="top: anchor(--s bottom, 12px)"></div>`;
    return read("top");
  });
  run("the scope of names", ({ root, read }) => {
    const part = (scope, i) => `<section style="anchor-scope: ${scope}"><i style="anchor-name: --x"></i>
      <div id=b${i} style="top: anchor(--x bottom, 1px)"></div></section>`;
    root.innerHTML = `<style>[id^=b] { position: absolute; width: 10px; height: 10px }
      i { display: block; height: 20px }</style>
      ${["none", "all", "--x", "--y", "--y, --x"].map(part).join("")}
      <div id=b5 style="top: anchor(--x bottom, 2px)"></div>
      <section style="anchor-scope: all; anchor-name: --z; height: 10px">
        <div id=b6 style="top: anchor(--z bottom, 3px)"></div></section>
      <div id=b7 style="top: anchor(--z bottom, 4px)"></div>`;
    return read("top");
  });
  run("containers between an anchor and its box", ({ root, read }) => {
    root.innerHTML = `<style>[id^=b] { position: absolute; width: 10px; height: 10px }</style>
      <div style="position: relative; margin: 10px; border: 3px solid; padding: 5px">
        <div style="position: absolute; left: 30px; top: 20px; padding: 2px">
          <div style="width: 20px; height: 15px; anchor-name: --i"></div></div>
        <div style="overflow: hidden; width: 90px; height: 30px">
          <div style="width: 200px; height: 50px; anchor-name: --h"></div></div></div>
      ${boxes([
        "left: anchor(--i left); top: anchor(--i top)",
        "left: anchor(--i right); top: anchor(--i bottom)",
        "left: anchor(--h right); top: anchor(--h bottom)",
        "right: anchor(--i right); bottom: anchor(--i bottom)",
      ])}`;
    root.style.border = "4px solid";
    root.style.padding = "6px";
    return read();
  });
  run("anchors in the flow", ({ root, read }) => {
    root.innerHTML = `<style>[id^=b] { position: absolute; width: 10px; height: 10px }</style>
      <div style="margin: 10px 20px; height: 30px; width: 60px; anchor-name: --m"></div>
      <div style="float: right; width: 25px; height: 35px; anchor-name: --f"></div>
      <div style="position: relative; left: 8px; top: 9px; width: 70px; height: 12px; anchor-name: --r"></div>
      ${boxes([
        "left: anchor(--m right); top: anchor(--m bottom)",
        "left: anchor(--f left); top: anchor(--f bottom)",
        "left: anchor(--r left); top: anchor(--r top)",
        "width: anchor-size(--f width); height: anchor-size(--f height)",
      ])}`;
    return read();
  });
  run("pseudo-elements", ({ root }) => {
    root.innerHTML = `<style>
      #p { position: absolute; left: 100px; top: 80px; width: 50px; height: 40px }
      #q, #r, #s, #t { margin: 5px 10px; width: 60px; height: 20px }
      #p::before, #q::before, #q::after, #r::before, #s::before, #t::after { content: ""; position: absolute;
        width: 1px; height: 1px }
      #p::before, #q::before { position-anchor: auto; left: anchor(right, 7px); top: anchor(bottom, 8px) }
      #q::after { left: anchor(right, 7px); top: anchor(bottom, 8px) }
      #r::before, #s::before { position-area: bottom right; width: 100%; height: 100% }
      #s::before { position-anchor: none }
      #t::before { content: ""; display: block; height: 7px; anchor-name: --p }
      #t::after { top: anchor(--p bottom); left: anchor(--p right) }
    </style><div id=p></div><div id=q></div><div id=r></div><div id=s></div><div id=t></div>`;
    return ["p::before", "q::before", "q::after", "r::before", "s::before", "t::after"].map((name) => {
      const [id, pseudo] = name.split("::");
      const style = getComputedStyle(root.querySelector(`#${id}`), `::${pseudo}`);
      return `${name} ${style.left} ${style.top} ${style.width} ${style.height}`;
    });
  });
  run("the invoker of a popover", ({ root, element }) => {
    root.innerHTML = `<style>#p { margin: 0; padding: 0; border: 0; width: 10px; height: 10px; inset: auto;
        position: absolute; position-anchor: auto; left: anchor(right, 1px); top: anchor(bottom, 2px) }
      #i, #o { position: absolute; padding: 0; border: 0 }</style>
      <button id=i popovertarget=p style="left: 100px; top: 80px; width: 50px; height: 40px"></button>
      <div id=o style="left: 10px; top: 20px; width: 5px; height: 6px"></div>
      <div id=p popover></div>`;
    const popover = element("p");
    const record = [];
    const show = (options) => {
      popover.showPopover(options);
      // The container is that of the top layer, whose origin is not the root's.
      record.push(`${getComputedStyle(popover).left} ${getComputedStyle(popover).top}`);
      popover.hidePopover();
    };
    show();
    show({ source: element("i") });
    show({ source: element("o") });
    show();
    popover.style.positionAnchor = "none";
    show({ source: element("o") });
    return record;
  });

  const TRY = `${ANCHOR}<style>@position-try --right { inset: auto; left: anchor(--a right); top: anchor(--a top) }
    @position-try --wide { inset: auto; left: 0; top: 0; width: 300px }
    @position-try --area { position-area: bottom; width: 20px; margin: 3px }</style>`;
  places("fallbacks", [
    // It fits with its own style.
    "left: 0; top: 0; position-try-fallbacks: --right",
    "right: anchor(--a left); top: 0; width: 120px; position-try-fallbacks: flip-inline",
    "right: anchor(--a left); top: 0; width: 120px; position-try-fallbacks: --right",
    "right: anchor(--a left); top: 0; width: 120px; position-try-fallbacks: --none, --right",
    "right: anchor(--a left); top: 0; width: 120px; position-try-fallbacks: --none",
    "right: anchor(--a left); top: 0; width: 120px; position-try-fallbacks: --right flip-inline, --wide",
    "right: anchor(--a left); top: 0; width: 120px; position-anchor: --a; position-try-fallbacks: --area",
    "right: anchor(--a left); top: 0; width: 500px; position-try-fallbacks: --right, flip-inline",
    "bottom: anchor(--a top); left: anchor(--a left); height: 90px; position-try-fallbacks: flip-block",
    "bottom: anchor(--a top); left: anchor(--a left); height: 90px; position-try-fallbacks: flip-inline, flip-block",
    "bottom: anchor(--a top); left: anchor(--a left); height: 90px; margin: 1px 2px 3px 4px;" +
      "position-try-fallbacks: flip-block",
    "bottom: anchor(--a top); left: anchor(--a left); height: 90px; width: 20px; position-try-fallbacks: flip-start",
    "bottom: anchor(--a top); left: anchor(--a left); height: 90px; position-try-fallbacks: flip-y",
    "right: anchor(--a left); top: 0; width: 120px; position-try-fallbacks: flip-x",
  ], { before: TRY, names: "left top width height margin" });
  places("fallbacks for areas", [
    "position-anchor: --a; position-area: top; height: 90px; position-try-fallbacks: flip-block",
    "position-anchor: --a; position-area: top; height: 90px; position-try-fallbacks: bottom",
    "position-anchor: --a; position-area: top; height: 90px; position-try-fallbacks: top left, right, bottom",
    "position-anchor: --a; position-area: top left; height: 90px; position-try-fallbacks: flip-block",
    "position-anchor: --a; position-area: top left; height: 90px; width: 110px;" +
      "position-try-fallbacks: flip-block, flip-inline, flip-block flip-inline",
    "position-anchor: --a; position-area: left; width: 110px; position-try-fallbacks: flip-start",
    "position-anchor: --a; position-area: left; width: 110px; position-try-fallbacks: flip-inline",
    "position-anchor: --a; position-area: left; width: 260px; position-try-fallbacks: flip-inline",
  ], { before: TRY });
  places("the order of fallbacks", ["normal", "most-width", "most-height", "most-block-size", "most-inline-size"].map(
    (order) => `position-anchor: --a; position-area: top; position-try: ${order} left, right, bottom`,
  ));
  places("flipped values", [
    "top: anchor(--a -300%); left: 0; position-try-fallbacks: flip-block",
    "top: -5px; left: 3px; bottom: 7px; position-try-fallbacks: flip-block",
    "top: -5px; left: 3px; width: 20px; max-height: 8px; position-try-fallbacks: flip-start",
    "position-anchor: --a; inset: -5px auto auto 3px; align-self: start; position-try-fallbacks: flip-block",
    "top: -5px; left: 3px; width: anchor-size(--a width); height: anchor-size(--a height);" +
      "position-try-fallbacks: flip-start flip-block",
  ]);

  run("changes of an anchor", ({ root, element, read }) => {
    root.innerHTML =
      ANCHOR +
      boxes([
        "left: anchor(--a right, 1px); top: anchor(--a bottom, 2px)",
        "position-anchor: --a; position-area: top; height: 20px; position-try-fallbacks: flip-block",
        "position-anchor: --a; inset: 0; place-self: anchor-center",
        "left: 0; top: 0; width: anchor-size(--a width, 3px)",
      ]);
    const anchor = element("a");
    const record = [read()];
    const change = (f) => {
      f();
      record.push(read());
    };
    change(() => (anchor.style.left = "120px"));
    change(() => (anchor.style.top = "10px"));
    change(() => (anchor.style.width = "70px"));
    change(() => (anchor.style.anchorName = "--c"));
    change(() => (anchor.style.anchorName = "--a"));
    change(() => (anchor.style.display = "none"));
    change(() => (anchor.style.display = ""));
    change(() => anchor.remove());
    change(() => root.prepend(anchor));
    change(() => (anchor.style.cssText = "width: 30px; height: 20px; margin: 4px; anchor-name: --a"));
    change(() => (root.style.width = "200px"));
    return record;
  });
  run("changes of a box", ({ root, element, read }) => {
    root.innerHTML = TRY + boxes(["left: anchor(--a right); top: 0", "left: 0; top: 0"]);
    const box = element("b0");
    const record = [read()];
    const change = (f) => {
      f();
      record.push(read());
    };
    change(() => (box.style.left = "anchor(--a left)"));
    change(() => (box.style.left = "calc(1px + anchor(--a left))"));
    change(() => (box.style.position = "static"));
    change(() => (box.style.position = ""));
    change(() => (box.style.cssText = "right: anchor(--a left); top: 0; width: 120px"));
    change(() => (box.style.positionTryFallbacks = "--right"));
    change(() => (box.style.width = "50px"));
    change(() => (box.style.width = "120px"));
    change(() => {
      const { sheet } = root.querySelectorAll("style")[1];
      sheet.deleteRule(0);
      sheet.insertRule("@position-try --right { inset: auto; left: anchor(--a right); top: 33px }");
    });
    change(() => root.querySelectorAll("style")[1].sheet.deleteRule(0));
    change(() => (box.style.positionTryFallbacks = "flip-inline"));
    change(() => (box.style.display = "none"));
    change(() => (box.style.display = ""));
    return record;
  });
  run("anchors that a style names later", ({ root, element, read }) => {
    root.innerHTML = ANCHOR + boxes(["left: 7px; top: 7px", "width: 9px; left: 0; top: 0"]);
    const record = [read()];
    // Without layout each gives what the box has already.
    element("b0").style.left = "anchor(--a left, 7px)";
    element("b1").style.width = "anchor-size(--a width, 9px)";
    record.push(read());
    element("a").style.display = "none";
    record.push(read());
    element("a").style.display = "";
    record.push(read());
    return record;
  });
  run("hidden content", ({ root, element, read }) => {
    root.innerHTML = `${ANCHOR}<div id=c style="width: 30px; height: 20px; anchor-name: --c">
      <div style="width: 5px; height: 5px; anchor-name: --d"></div></div>
      ${boxes(["left: anchor(--c right, 7px); top: 0", "left: anchor(--d right, 7px); top: 0"])}`;
    const record = [read()];
    element("c").style.contentVisibility = "hidden";
    record.push(read());
    element("c").style.contentVisibility = "";
    record.push(read());
    return record;
  });
  run("a pseudo-element", ({ root, element }) => {
    root.innerHTML = `${ANCHOR}<style>
      #a::before { content: ""; position: absolute; width: 120px; height: 10px; position-anchor: --a;
        position-area: left; position-try-fallbacks: right }
      #a::after { content: ""; position: absolute; width: 10px; height: 10px; top: 0; left: anchor(--a right, 3px) }
      #a.c::before { width: 60px }</style>`;
    const read = () => [
      getComputedStyle(element("a"), "::before").positionArea,
      getComputedStyle(element("a"), "::after").left,
    ];
    element("a").style.position = "static";
    const record = [read()];
    element("a").style.cssText += "; position: static; margin: 50px 0 0 70px";
    record.push(read());
    element("a").className = "c";
    record.push(read());
    element("a").className = "";
    record.push(read());
    return record;
  });
  // The first layout does not know an anchor that a fallback alone asks for, and the next one does.
  // That first read depends on earlier layout in Chrome itself: in a document never laid out it gives 0px all round;
  // after any layout, as here after the cases before, the static position, as position-area falls away.
  run("an anchor that a fallback alone needs", ({ root, element }) => {
    const record = [];
    for (const rule of ["position-area: bottom; top: auto; left: auto", "position-anchor: auto; top: anchor(bottom, 7px)"]) {
      root.innerHTML = `<style>@position-try --r { ${rule} }
        #a::before { content: ""; position: absolute; width: 30px; height: 30px; top: 290px; left: 5px;
        position-try-fallbacks: --r }</style><div id=a style="width: 60px; height: 20px; margin: 50px 100px"></div>`;
      const style = getComputedStyle(element("a"), "::before");
      const read = () => record.push(["top", "left", "bottom", "right"].map((name) => style[name]).join(" "));
      read();
      root.style.width = "401px";
      read();
      element("a").style.height = "21px";
      read();
      root.style.width = "400px";
      read();
    }
    return record;
  });
  // A new scope counts for what is laid out again, which the box of the anchor is not at first.
  run("a scope that changes around an anchor", ({ root, element, read }) => {
    root.innerHTML = `<div id=s><div><div id=a style="anchor-name: --a; width: 50px; height: 20px"></div></div></div>
      ${boxes(["position: absolute; width: 10px; height: 10px; left: anchor(--a right, 1px)"])}`;
    const record = [read()];
    element("s").style.anchorScope = "--a";
    record.push(read());
    element("a").style.height = "21px";
    record.push(read());
    element("s").style.anchorScope = "";
    record.push(read());
    element("a").style.height = "22px";
    record.push(read());
    return record;
  });
  // Which sides a tactic flips goes by the container, and which properties it swaps by the box.
  run("flips between writing modes", ({ root, read }) => {
    const styles = ["flip-block", "flip-inline", "flip-start", "flip-block flip-inline"].map(
      (tactics) => `width: 40px; height: 100px; top: anchor(--a bottom, 1px); left: anchor(--a left, 2px); margin: 1px 2px 3px 4px;
        align-self: start; position-try-fallbacks: ${tactics}`,
    );
    const record = [];
    for (const [outer, inner] of [["", "vertical-rl"], ["vertical-rl", "horizontal-tb"], ["vertical-lr", "vertical-lr"]]) {
      root.style.writingMode = outer;
      root.innerHTML = `${ANCHOR}<style>#a { top: 240px !important; left: 370px !important; width: 20px !important }
        [id^=b] { writing-mode: ${inner} }</style>${boxes(styles)}`;
      record.push(read("left top width height margin align-self justify-self"));
    }
    return record;
  });
  run("what is in a box with a fallback", ({ root, element, read }) => {
    root.innerHTML = `${TRY}<div id=b0 style="right: anchor(--a left); top: 0; width: 120px; height: auto;
      position-try-fallbacks: --right, --wide">
      <div id=b1 style="position: static; width: 50%; height: 12px"></div>
      <div id=b2 style="position: static; width: auto; height: inherit; margin-left: 5px"></div></div>`;
    const record = [read("width height left")];
    element("b1").style.width = "auto";
    record.push(read("width height left"));
    element("b0").style.width = "280px";
    record.push(read("width height left"));
    return record;
  });
  run("scroll containers", ({ root, read }) => {
    root.innerHTML = `<style>[id^=b] { position: absolute; width: 10px; height: 10px }</style>
      <div style="position: relative; overflow: hidden; width: 100px; height: 100px; padding: 5px">
      <div style="width: 300px; height: 150px"></div>
      <div style="width: 30px; height: 20px; anchor-name: --s"></div><div style="height: 200px"></div>
      ${boxes([
        "left: anchor(--s right); top: anchor(--s bottom)",
        "right: anchor(--s right); bottom: anchor(--s bottom)",
        "position-anchor: --s; position-area: bottom; width: 100%; height: 100%",
        "position-anchor: --s; position-area: right; width: 100%; height: 100%",
        "position-anchor: --s; inset: 0; place-self: anchor-center",
        "position-anchor: --s; position-area: bottom; height: 190px; position-try-fallbacks: flip-block",
        "position-anchor: --s; position-area: bottom; height: 230px; position-try-fallbacks: flip-block",
      ])}</div>`;
    return read();
  });
  run("a shadow tree", ({ root }) => {
    root.innerHTML = `<style>#h { position: absolute; left: 10px; top: 20px; width: 30px; height: 40px; anchor-name: --h }
      </style><div id=h></div>`;
    const shadow = root.querySelector("#h").attachShadow({ mode: "open" });
    shadow.innerHTML = `<style>:host { anchor-name: --h } i { display: block; height: 5px; anchor-name: --i }
      @position-try --r { left: 5px }
      p { margin: 0; position: absolute; width: 1px; height: 1px; left: 0 }
      #x { top: anchor(--i bottom, 7px) } #y { left: -9px; top: 0; position-try-fallbacks: --r }</style>
      <i></i><p id=x></p><p id=y></p>`;
    const style = (id) => getComputedStyle(shadow.querySelector(id));
    return [style("#x").top, style("#y").left];
  });
  // Where an animation of `left` between two keyframes puts an element: at its start, at three quarters and at its end.
  const animatedLefts = (e, from, to) => {
    const animation = e.animate([from, to], { duration: 1000, fill: "both" });
    animation.pause();
    const lefts = [0, 750, 1000].map((time) => {
      animation.currentTime = time;
      return getComputedStyle(e).left;
    });
    animation.cancel();
    return lefts;
  };
  run("the default anchor of keyframes", ({ root, element }) => {
    root.innerHTML =
      ANCHOR + boxes(["position-anchor: --a", "position-anchor: --a; zoom: 2", "zoom: 2; left: anchor(--a left)"]);
    return {
      "to a percentage": animatedLefts(element("b0"), { left: "anchor(left)" }, { left: "10%" }),
      "with a percentage": animatedLefts(element("b0"), { left: "calc(anchor(right) + 10%)" }, { left: "0px" }),
      "with a zoom": animatedLefts(element("b1"), { left: "anchor(left)" }, { left: "10px" }),
      "a sheet's, with a zoom": animatedLefts(element("b2"), { left: "revert-layer" }, { left: "10px" }),
    };
  });
  // An anchor() in a rule of the page that an element of a shadow tree falls back to finds that tree's anchors.
  run("a fallback of the tree around", ({ root }) =>
    ["<div style='left: 200px; anchor-name: --a'></div>", ""].map((anchor) => {
      root.innerHTML = `<style>@position-try --r { left: anchor(--a left, 1px) }</style>${ANCHOR}<div id=h></div>`;
      const shadow = root.querySelector("#h").attachShadow({ mode: "open" });
      shadow.innerHTML = `<style>div { position: absolute; top: 0; width: 10px; height: 10px }
        #x { left: 500px; position-try-fallbacks: --r }</style>${anchor}<div id=x></div>`;
      return getComputedStyle(shadow.querySelector("#x")).left;
    }),
  );
  // A name in a keyframe of a script is of no tree, so that it finds no anchor, but `revert-layer` in one goes back to
  // the value of a sheet, with the anchors of its tree.
  run("the trees of keyframes", ({ root, element }) => {
    const sheets = { left: "revert-layer" };
    const styles = ["left: anchor(--a left)", "zoom: 2; left: anchor(--a left)", "left: anchor(--n left, 5px)"];
    styles.push("position-anchor: --a", "position-anchor: --a; zoom: 2", "left: calc(anchor-size(--a width) + 10%)");
    root.innerHTML = `${ANCHOR}${boxes(styles)}
      <div id=h></div><div id=n style="position: absolute; left: 70px"></div>`;
    const shadow = element("h").attachShadow({ mode: "open" });
    shadow.innerHTML = `<style>div { position: absolute; top: 0; width: 10px; height: 10px }
      #x { left: anchor(--a left) }</style><div style="left: 200px; anchor-name: --a"></div><div id=x></div>`;
    const x = shadow.querySelector("#x");
    const found = {
      "to one of no tree": animatedLefts(x, sheets, { left: "anchor(--a left, 2px)" }),
      "to a length": animatedLefts(x, sheets, { left: "calc(8px + 10%)" }),
      "to a keyword": animatedLefts(x, sheets, { left: "auto" }),
      "from an empty keyframe": animatedLefts(x, {}, { left: "anchor(--a left, 2px)" }),
      "to the page's": animatedLefts(element("b0"), { left: "anchor(--a left, 3px)" }, sheets),
      "with a zoom": animatedLefts(element("b1"), sheets, { left: "10px" }),
      "a name without a fallback": animatedLefts(element("b3"), { left: "anchor(--a left)" }, { left: "10%" }),
      "the anchor's size": animatedLefts(element("b5"), sheets, { left: "calc(anchor-size(--a width, 1px) + 10%)" }),
      "the default anchor": animatedLefts(element("b3"), { left: "anchor(left)" }, { left: "10%" }),
      "that and a percentage": animatedLefts(element("b3"), { left: "calc(anchor(right) + 10%)" }, { left: "0px" }),
      "that with a zoom": animatedLefts(element("b4"), { left: "anchor(left)" }, { left: "10px" }),
    };
    element("n").animate({ anchorName: ["--n", "--n"] }, { duration: 1000, fill: "both" });
    found["an anchor's name"] = [getComputedStyle(element("n")).anchorName, getComputedStyle(element("b2")).left];
    return found;
  });

  return JSON.stringify(cases);
})();
