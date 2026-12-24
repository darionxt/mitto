// The geometry that CSSOM View gives scripts, which tests/test_page_geometry.py runs in the Page program and compares
// with what Chrome 157 gave for the same script, in tests/data/geometry_cases.json. Its value is the record as JSON:
// what each case gave, by name. No case has a scrollbar, a form control or a box that is positioned out of the flow and
// read for its place, or reads a place that text goes into. Images without a source have a size in CSS, as Chrome shows
// their fallback content, whose line would go by the platform's fonts. Motion paths follow basic shapes and boxes
// alone, as path(), shape(), ray() and url() are Known Gaps.

(() => {
  const cases = {};
  const rect = (r) => `${r.x},${r.y} ${r.width}x${r.height}`;
  // As numbers, which the test compares to 1/1000 of a pixel, as a platform's sines may end in another last bit.
  const nearRect = (r) => [r.x, r.y, r.width, r.height];
  const name = (e) => (e === null ? "null" : e.id || e.localName);
  const offsets = (e) => `${e.offsetLeft},${e.offsetTop} ${e.offsetWidth}x${e.offsetHeight} ${name(e.offsetParent)}`;
  const sizes = (e) =>
    `${e.clientLeft},${e.clientTop} ${e.clientWidth}x${e.clientHeight} scroll ${e.scrollWidth}x${e.scrollHeight}`;
  const visibility = (e) =>
    [
      {},
      { checkVisibilityCSS: true },
      { visibilityProperty: true },
      { checkOpacity: true },
      { opacityProperty: true },
    ]
      .map((options) => e.checkVisibility(options))
      .join(" ");
  const run = (name, f) => {
    const root = document.createElement("div");
    root.style.cssText = "width: 500px; display: flow-root";
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    // What `read` gives of each element that has an ID, in their order.
    const each = (read) => Object.fromEntries([...root.querySelectorAll("[id]")].map((e) => [e.id, read(e)]));
    try {
      cases[name] = f({ root, element, each });
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // A case of markup alone.
  const markup = (name, html, read) =>
    run(name, ({ root, each }) => {
      root.innerHTML = html;
      return each(read);
    });

  markup(
    "bounding rects of blocks",
    `<div id=plain style="height: 20px"></div>
     <div id=boxed style="margin: 5px 10px; border: 2px solid; padding: 3px; width: 50px; height: 20px"></div>
     <div id=fraction style="width: 10.4px; height: 7.7px; margin-left: 0.3px"></div>
     <div id=relative style="position: relative; left: 4px; top: -3px; height: 10px"></div>
     <div id=percent style="width: 33.3%; height: 1px"></div>
     <div style="border: 3px solid; padding: 2px"><div id=nested style="height: 5px; margin: 1px"></div></div>
     <div id=none style="display: none"></div>
     <div id=contents style="display: contents"><div id=in_contents style="height: 4px"></div></div>
     <div id=zoomed style="zoom: 2; width: 5px; height: 5px; margin: 1px"></div>`,
    (e) => rect(e.getBoundingClientRect()),
  );
  run("client rect lists", ({ root, element }) => {
    root.innerHTML = `<div id=block style="margin: 3px; height: 6px"></div><div id=none style="display: none"></div>
      <div id=contents style="display: contents"></div>`;
    const block = element("block");
    const list = block.getClientRects();
    return {
      types: [block.getBoundingClientRect() instanceof DOMRect, list instanceof DOMRectList].join(" "),
      fresh: [block.getClientRects() !== list, block.getBoundingClientRect() !== block.getBoundingClientRect()].join(" "),
      block: [...list].map(rect).join(" | "),
      length: list.length,
      past: String(list.item(1)),
      none: element("none").getClientRects().length,
      contents: element("contents").getClientRects().length,
    };
  });
  run("offsets", ({ root, each }) => {
    root.innerHTML = `<div id=rel style="position: relative; margin: 10px; border: 2px solid; padding: 1px">
        <div id=a style="margin: 5px; border: 1px solid; width: 20px; height: 30px"></div>
        <div id=b style="height: 3.5px; width: 10.5px"></div>
        <div id=c style="height: 3.4px; width: 10.4px; margin-left: 0.5px"></div>
      </div>
      <div id=static style="margin: 4px; border: 3px solid"><div id=d style="height: 2px"></div></div>
      <div id=zoomed style="zoom: 2; width: 5px; height: 5px; margin: 1px"></div>`;
    return { ...each(offsets), body: offsets(document.body), html: offsets(document.documentElement) };
  });
  run("offset parents", ({ root, each }) => {
    root.innerHTML = `<div id=fixed style="position: fixed"><div id=in_fixed></div></div>
      <div id=rel style="position: relative"><div><div id=absolute style="position: absolute"></div></div></div>
      <div id=contained style="contain: paint"><div id=in_contained></div></div>
      <div id=zoom style="zoom: 2"><div id=unzoomed style="zoom: 0.5"></div><div id=still_zoomed></div></div>
      <div id=none style="display: none"><div id=in_none></div></div>
      <div id=contents style="display: contents"><div id=in_contents></div></div>`;
    return {
      ...each((e) => name(e.offsetParent)),
      body: name(document.body.offsetParent),
      html: name(document.documentElement.offsetParent),
      detached: name(document.createElement("div").offsetParent),
    };
  });
  for (const mode of ["open", "closed"]) {
    run(`offsets through a ${mode} shadow tree`, ({ root, element }) => {
      root.innerHTML = `<div id=host style="position: relative; padding-top: 2px">
        <div id=slotted style="margin-top: 3px; height: 4px"></div></div>`;
      const shadow = element("host").attachShadow({ mode });
      shadow.innerHTML = `<div id=inner style="position: relative; padding-top: 7px; border-top: 1px solid">
        <slot></slot><div id=after style="height: 2px"></div></div>`;
      return {
        slotted: offsets(element("slotted")),
        inner: offsets(shadow.getElementById("inner")),
        after: offsets(shadow.getElementById("after")),
        slotted_rect: rect(element("slotted").getBoundingClientRect()),
      };
    });
  }
  run("client and scroll sizes", ({ root, each }) => {
    root.innerHTML = `<div id=hidden style="overflow: hidden; width: 100px; height: 50px; border: 3px solid;
        border-left-width: 5px; padding: 4px"><div style="width: 300px; height: 250px"></div></div>
      <div id=visible style="width: 100px; height: 50px; padding: 5px">
        <div style="width: 200px; height: 80px; margin-left: 10px"></div></div>
      <div id=small style="width: 100px; height: 50px; border: 1px solid"><div style="height: 10px"></div></div>
      <div id=clip style="overflow: clip; width: 40px; height: 20px"><div style="width: 90px; height: 60px"></div></div>
      <div id=fraction style="width: 10.5px; height: 7.5px; border: 0.5px solid"></div>
      <div id=none style="display: none"></div>`;
    return { ...each(sizes), body: sizes(document.body), html: sizes(document.documentElement) };
  });
  markup(
    "check visibility",
    `<div id=plain></div>
     <div id=hidden style="visibility: hidden"></div>
     <div style="visibility: hidden"><div id=visible_in_hidden style="visibility: visible"></div></div>
     <div style="opacity: 0"><div id=transparent></div></div>
     <div id=none style="display: none"></div>
     <div id=locked style="content-visibility: hidden"><div id=skipped></div></div>
     <div id=contents style="display: contents"></div>`,
    visibility,
  );
  markup(
    "current CSS zoom",
    `<div id=one></div><div id=two style="zoom: 2"><div id=three style="zoom: 1.5"></div></div>
     <div id=none style="display: none; zoom: 3"></div>`,
    (e) => e.currentCSSZoom,
  );
  markup(
    "image x and y",
    `<img id=block style="display: block; margin-left: 7px; width: 10px; height: 6px">
     <div style="padding: 3px; border: 2px solid"><img id=nested style="display: block; width: 10px; height: 6px"></div>
     <img id=none style="display: none">`,
    (e) => `${e.x},${e.y}`,
  );
  markup(
    "rects of transformed boxes",
    `<div id=turned style="width: 100px; height: 50px; transform: rotate(90deg)"></div>
     <div id=scaled style="width: 40px; height: 20px; transform: scale(2) translate(5px, 3px)"></div>
     <div id=origin style="width: 40px; height: 20px; transform: rotate(45deg); transform-origin: 0 0"></div>
     <div id=percent style="width: 40px; height: 20px; transform: translate(50%, -25%)"></div>
     <div id=individual style="width: 30px; height: 30px; translate: 10px 5px; rotate: 30deg; scale: 1.5"></div>
     <div id=both style="width: 30px; height: 30px; translate: 10px; transform: rotate(90deg)"></div>
     <div id=skewed style="width: 30px; height: 30px; transform: skewX(30deg) matrix(1, 0, 0, 1, 2, 3)"></div>
     <div id=content_box style="width: 40px; height: 20px; padding: 5px 10px; transform-box: content-box;
       transform: rotate(90deg); transform-origin: 0 0"></div>
     <div style="transform: translateX(20px)"><div id=in_transformed style="height: 5px; margin-left: 3px"></div></div>
     <div style="perspective: 100px; width: 50px; height: 50px">
       <div id=perspective style="width: 50px; height: 50px; transform: translateZ(50px)"></div></div>
     <div style="perspective: 200px; perspective-origin: 0 0"><div>
       <div id=not_child style="width: 50px; height: 50px; transform: translateZ(100px)"></div></div></div>
     <div style="width: 50px; transform-style: preserve-3d; transform: rotateY(60deg)">
       <div id=preserved style="width: 50px; height: 50px; transform: rotateY(-60deg)"></div></div>
     <div style="width: 50px; transform: rotateY(60deg)">
       <div id=flattened style="width: 50px; height: 50px; transform: rotateY(-60deg)"></div></div>
     <div style="width: 50px; opacity: 0.5; transform-style: preserve-3d; transform: rotateY(60deg)">
       <div id=grouped style="width: 50px; height: 50px; transform: rotateY(-60deg)"></div></div>
     <div style="width: 50px; overflow: hidden; transform-style: preserve-3d; transform: rotateY(60deg)">
       <div id=clipped style="width: 50px; height: 50px; transform: rotateY(-60deg)"></div></div>
     <div id=behind style="width: 20px; height: 20px; transform: rotateX(180deg)"></div>
     <div id=none style="display: none; transform: scale(2)"></div>`,
    (e) => nearRect(e.getBoundingClientRect()),
  );
  run("offsets and sizes of transformed boxes", ({ root, element }) => {
    root.innerHTML = `<div id=rel style="position: relative; transform: translate(7px, 9px) scale(0.5)">
        <div id=turned style="margin: 4px; width: 60px; height: 20px; padding: 2px; transform: rotate(30deg)"></div>
      </div>`;
    const turned = element("turned");
    return {
      offsets: offsets(turned),
      sizes: sizes(turned),
      rects: [...turned.getClientRects()].map(nearRect),
      rel: nearRect(element("rel").getBoundingClientRect()),
    };
  });
  markup(
    "scroll sizes beside transformed boxes",
    `<div id=moved style="width: 100px; height: 100px"><div style="width: 100px; height: 100px;
       transform: translateX(150px)"></div></div>
     <div id=scaled style="width: 100px; height: 100px"><div style="width: 100px; height: 100px;
       transform: scale(3); transform-origin: 0 0"></div></div>
     <div id=turned style="width: 100px; height: 100px; overflow: hidden"><div style="width: 200px; height: 20px;
       transform: rotate(90deg)"></div></div>
     <div id=nested style="width: 100px; height: 100px"><div style="transform: translateY(40px)">
       <div style="width: 10px; height: 100px; transform: translateX(300px)"></div></div></div>
     <div id=in_a_line style="width: 100px; height: 100px; font-size: 0"><div style="display: inline-block;
       vertical-align: top; width: 100px; height: 100px; transform: translate(150px, 20px)"></div></div>`,
    sizes,
  );
  run("computed transforms", ({ root, element }) => {
    root.innerHTML = `<div id=box style="width: 200px; height: 100px; padding: 5px; border: 1px solid;
        transform: translate(50%, 10px) rotate(90deg); transform-origin: 25% 10px 3px;
        perspective-origin: 10% 100%; translate: 10% 2px"></div>
      <div id=plain style="width: 200px; height: 100px"></div>
      <div id=three style="transform: translate3d(1px, 2px, 3px) rotateX(10deg)"></div>
      <div id=none style="display: none; transform: translate(50%); transform-origin: 25% 10%"></div>`;
    const read = (e) => {
      const style = getComputedStyle(e);
      return [style.transform, style.transformOrigin, style.perspectiveOrigin, style.translate].join(" | ");
    };
    return {
      box: read(element("box")),
      plain: read(element("plain")),
      three: read(element("three")),
      none: read(element("none")),
      detached: read(document.createElement("div")),
    };
  });
  markup(
    "motion paths",
    `<div style="width: 200px; height: 100px; padding: 10px; border: 5px solid; border-radius: 20px">
       <div id=inset style="width: 20px; height: 20px; offset-path: inset(0); offset-distance: 100px"></div>
       <div id=inset_far style="width: 20px; height: 20px; offset-path: inset(0); offset-distance: 250px"></div>
       <div id=fixed_rotate style="width: 20px; height: 20px; offset-path: inset(0); offset-distance: 250px;
         offset-rotate: 30deg"></div>
       <div id=reverse style="width: 20px; height: 20px; offset-path: inset(0); offset-distance: 250px;
         offset-rotate: reverse"></div>
       <div id=percent style="width: 20px; height: 20px; offset-path: inset(10px round 5px); offset-distance: 30%"></div>
       <div id=negative style="width: 20px; height: 20px; offset-path: inset(0); offset-distance: -50px"></div>
       <div id=circle style="width: 20px; height: 20px; offset-path: circle(50px at 50% 50%); offset-distance: 25%"></div>
       <div id=circle_at_position style="width: 20px; height: 20px; offset-path: circle(30px);
         offset-position: 40px 60px; offset-distance: 10%"></div>
       <div id=circle_at_place style="width: 20px; height: 20px; offset-path: circle(30px); offset-distance: 10%"></div>
       <div id=ellipse style="width: 20px; height: 20px; offset-path: ellipse(60px 30px); offset-position: center;
         offset-distance: 50%"></div>
       <div id=polygon style="width: 20px; height: 20px;
         offset-path: polygon(0 0, 100px 0, 100px 50px); offset-distance: 120px"></div>
       <div id=rounded_polygon style="width: 20px; height: 20px;
         offset-path: polygon(round 10px, 0 0, 100px 0, 100px 50px); offset-distance: 120px"></div>
       <div id=rect style="width: 20px; height: 20px; offset-path: rect(10px 150px 90px 20px); offset-distance: 40px"></div>
       <div id=xywh style="width: 20px; height: 20px; offset-path: xywh(5px 5px 50% 50px); offset-distance: 60%"></div>
       <div id=content_box style="width: 20px; height: 20px; offset-path: inset(0) content-box;
         offset-distance: 100px"></div>
       <div id=padding_box style="width: 20px; height: 20px; offset-path: circle(40px) padding-box;
         offset-distance: 0"></div>
       <div id=box_alone style="width: 20px; height: 20px; offset-path: border-box; offset-distance: 10px"></div>
       <div id=padding_alone style="width: 20px; height: 20px; offset-path: padding-box; offset-distance: 30%"></div>
       <div id=anchor style="width: 20px; height: 20px; offset-path: inset(0); offset-distance: 100px;
         offset-anchor: 0 0"></div>
       <div id=with_transform style="width: 20px; height: 20px; offset-path: inset(0); offset-distance: 100px;
         transform: scale(2); transform-origin: 0 0"></div>
       <div id=none style="width: 20px; height: 20px; offset-path: none; offset-distance: 100px"></div>
     </div>`,
    (e) => nearRect(e.getBoundingClientRect()),
  );
  run("scroll sizes under a perspective", ({ root, element }) => {
    // Blink adds the place of the child after the perspective in the overflow, and before it in the rect.
    root.innerHTML = `<div id=parent style="width: 100px; height: 50px; overflow: hidden; perspective: 100px;
        perspective-origin: 0 0">
        <div id=child style="width: 50px; height: 20px; margin-left: 50px; transform: translateZ(50px)"></div>
      </div>`;
    return { child: nearRect(element("child").getBoundingClientRect()), parent: sizes(element("parent")) };
  });
  markup(
    "turned boxes in a flat one",
    // Blink flattens what is in an untransformed box only once it moves it.
    `<div style="width: 200px; transform: rotateY(-60deg)">
       <div style="transform-style: preserve-3d">
         <div id=corner style="height: 10px; transform: rotateY(60deg)"></div>
       </div>
       <div style="transform-style: preserve-3d">
         <div id=moved style="height: 10px; transform: rotateY(60deg)"></div>
       </div>
     </div>`,
    (e) => nearRect(e.getBoundingClientRect()),
  );
  run("a frame whose element has no box", ({ root }) => {
    // Only a Page of a Session lets this page read the frame's document.
    const frame = document.createElement("iframe");
    root.append(frame);
    const { contentDocument, contentWindow } = frame;
    contentDocument.body.innerHTML = "<p id=target>a</p>";
    const target = contentDocument.getElementById("target");
    const read = () => [
      target.offsetWidth, target.getBoundingClientRect().width, target.getClientRects().length,
      target.offsetParent?.localName ?? null, target.checkVisibility(), contentWindow.getComputedStyle(target).width,
    ];
    const states = { shown: read() };
    frame.style.display = "none";
    states.hidden = read();
    frame.style.display = "";
    states["shown again"] = read();
    root.style.display = "none";
    states["in a hidden box"] = read();
    return states;
  });
  run("resolved transforms of pseudo-elements", ({ root, element }) => {
    // With display: contents, the style that is asked for is not that of its box.
    root.innerHTML = `<style>
        #contents::before { content: "x"; display: contents; transform: rotate(10deg); transform-origin: 12px 34px;
          perspective-origin: 45px 67px }
        #block::before { content: ""; display: block; width: 40px; height: 20px; transform: translate(50%, 0) }
      </style><div id=contents></div><div id=block></div>`;
    const read = (id) => {
      const style = getComputedStyle(element(id), "::before");
      return [style.transform, style.transformOrigin, style.perspectiveOrigin].join(" | ");
    };
    return { contents: read("contents"), block: read("block") };
  });
  markup(
    "boxes with a side of 0",
    `<div id=flat style="width: 100px; height: 0; margin: 7px 9px"></div>
     <div id=thin style="width: 0; height: 12px; margin: 3px 5px"></div>
     <div id=point style="width: 0; height: 0; margin: 2px 4px"></div>`,
    (e) => [rect(e.getBoundingClientRect()), offsets(e), [...e.getClientRects()].map(rect).join(" ")].join(" | "),
  );
  run("reads after a change", ({ root, element }) => {
    root.innerHTML = `<div id=a style="height: 10px"></div><div id=b style="height: 5px"></div>`;
    const before = rect(element("b").getBoundingClientRect());
    element("a").style.height = "30px";
    const after = rect(element("b").getBoundingClientRect());
    element("b").style.width = "40px";
    const width = element("b").offsetWidth;
    element("a").style.display = "none";
    const top = element("b").offsetTop;
    element("b").style.transform = "translateX(15px) scale(2)";
    const transformed = rect(element("b").getBoundingClientRect());
    return { before, after, width, top, transformed };
  });
  run("current CSS zoom after a change", ({ root, element }) => {
    root.innerHTML = `<div id=a><div id=b></div></div>`;
    const before = element("b").currentCSSZoom;
    element("a").style.zoom = "2";
    return { before, after: element("b").currentCSSZoom };
  });
  run("elements without boxes", () => {
    const detached = document.createElement("div");
    return [
      rect(detached.getBoundingClientRect()),
      detached.getClientRects().length,
      offsets(detached),
      sizes(detached),
      detached.checkVisibility(),
      detached.currentCSSZoom,
    ].join(" | ");
  });

  return JSON.stringify(cases);
})();
