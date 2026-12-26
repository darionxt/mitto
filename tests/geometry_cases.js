// The geometry that CSSOM View gives scripts, which tests/test_page_geometry.py runs in the Page program and compares
// with what Chrome 157 gave for the same script, in tests/data/geometry_cases.json. Its value is the record as JSON:
// what each case gave, by name. No case has a scrollbar or a form control. Images without a source have a size in CSS,
// as Chrome shows their fallback content, whose line would go by the platform's fonts. Motion paths follow no ray()
// or url(), which are Known Gaps. The cases of text read where its characters are from the rects that each browser gives
// of them, and give what is found there and how rects relate, so that they hold whatever the widths of the font's glyphs.

(() => {
  const cases = {};
  const rect = (r) => `${r.x},${r.y} ${r.width}x${r.height}`;
  // As numbers, which the test compares to 1/1000 of a pixel, as a platform's sines may end in another last bit.
  const nearRect = (r) => [r.x, r.y, r.width, r.height];
  // The distance of two places in a string, to 1/10000 of a pixel, as the places are not whole numbers.
  const near = (v) => Math.round(v * 10000) / 10000 || 0;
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
  // The scroll containers hide what overflows them, as those with scrollbars differ between platforms.
  const place = (e) => `${rect(e.getBoundingClientRect())} ${offsets(e)}`;
  markup(
    "sticky boxes",
    `<style>.sticky { position: sticky; height: 10px }</style>
     <div id=scroller style="overflow: hidden; width: 200px; height: 100px; padding: 10px; border: 2px solid">
       <div id=top class=sticky style="top: 15px"><div id=in_top style="height: 4px; margin: 1px 3px"></div></div>
       <div id=left class=sticky style="left: 5%; width: 50px"></div>
       <div style="width: 300px">
         <div id=right class=sticky style="right: 7px; width: 50px; margin-left: auto"></div></div>
       <div id=relative style="position: relative; top: 3px; height: 200px">
         <div id=held class=sticky style="bottom: 150px; margin-top: 60px"></div></div>
       <div id=bottom class=sticky style="bottom: 25%"><div id=in_bottom style="height: 4px"></div></div>
       <div id=zoomed class=sticky style="bottom: 1px; zoom: 2; width: 20px"></div>
       <div id=free class=sticky></div>
     </div>
     <div id=unmoved class=sticky style="top: 0; width: 30px"></div>`,
    place,
  );
  markup(
    "sticky boxes in sticky boxes",
    `<style>.sticky { position: sticky }</style>
     <div style="overflow: hidden; width: 200px; height: 100px">
       <div id=outer class=sticky style="top: 10px; height: 60px">
         <div id=inner class=sticky style="top: 25px; height: 10px"><div id=in_inner style="height: 3px"></div></div>
       </div>
       <div style="overflow: hidden; width: 150px">
         <div id=nested class=sticky style="top: 5px; left: 4px; width: 20px; height: 10px"></div></div>
       <div style="height: 300px"></div>
     </div>`,
    place,
  );
  run("offsets through a sticky box of a shadow tree", ({ root, element }) => {
    root.innerHTML = `<div style="overflow: hidden; width: 200px; height: 100px">
        <div id=host><div id=slotted style="height: 5px"></div></div><div style="height: 300px"></div></div>`;
    element("host").attachShadow({ mode: "open" }).innerHTML =
      `<div style="position: sticky; top: 20px; padding: 3px"><slot></slot></div><div style="height: 100px"></div>`;
    return place(element("slotted"));
  });
  run("a sticky box of the viewport", ({ root, element }) => {
    const { style } = document.documentElement;
    style.overflow = "hidden";
    root.innerHTML = `<div style="height: 1000px"></div>
      <div id=sticky style="position: sticky; bottom: 5px; height: 10px">
        <div id=child style="height: 4px"></div></div>`;
    const record = [place(element("sticky")), place(element("child"))];
    document.documentElement.removeAttribute("style");
    return record;
  });
  run("a sticky box after a change", ({ root, element }) => {
    root.innerHTML = `<div id=scroller style="overflow: hidden; width: 200px; height: 100px"><div id=before></div>
        <div id=sticky style="position: sticky; bottom: 0; height: 10px"></div></div>`;
    const record = [place(element("sticky"))];
    const change = (id, css) => {
      element(id).style.cssText += css;
      record.push(place(element("sticky")));
    };
    change("before", "; height: 200px");
    change("scroller", "; height: 80px");
    change("sticky", "; bottom: 20px");
    change("sticky", "; position: relative");
    change("sticky", "; position: sticky");
    change("before", "; height: 30px");
    return record;
  });
  markup(
    "absolutely positioned boxes",
    `<div id=block style="position: relative; width: 200px; height: 100px; margin: 10px; border: 3px solid;
         padding: 5px">
       <div id=start style="position: absolute; top: 10%; left: 7px; width: 40px; height: 20px">
         <div id=in_start style="height: 5px; margin: 2px"></div></div>
       <div id=end style="position: absolute; right: 4px; bottom: 6px; width: 30px; height: 10px"></div>
       <div id=stretched style="position: absolute; inset: 5px 20px 15px 10px; margin: 2px"></div>
       <div style="height: 12px"></div>
       <div style="height: 30px; padding: 4px 8px">
         <div style="height: 3px"></div>
         <div id=static style="position: absolute; width: 10px; height: 10px; margin: 1px">
           <div id=in_static style="height: 5px"></div></div>
         <div id=mixed style="position: absolute; left: 2px; width: 10px; height: 10px"></div></div>
     </div>`,
    place,
  );
  markup(
    "fixed boxes",
    `<div style="height: 15px"></div>
     <div style="position: relative; margin-left: 20px; height: 40px; overflow: hidden">
       <div id=start style="position: fixed; top: 25%; left: 9px; width: 40px; height: 20px">
         <div id=in_start style="height: 5px; margin: 2px"></div>
         <div id=absolute style="position: absolute; right: 1px; bottom: 2px; width: 6px; height: 4px"></div></div>
       <div id=end style="position: fixed; right: 5px; bottom: 7px; width: 30px; height: 10px"></div>
       <div id=static style="position: fixed; width: 10px; height: 10px; margin: 1px"></div>
     </div>`,
    place,
  );
  run("a dialog and the block it is in", ({ root, element, each }) => {
    root.innerHTML = `<div id=block style="position: relative; width: 300px; height: 60px; margin: 10px; padding: 4px">
        <div style="height: 13px"></div>
        <dialog id=dialog style="border: 1px solid; padding: 0">
          <div id=in_dialog style="width: 50px; height: 30px"></div></dialog></div>`;
    const dialog = element("dialog");
    const record = [each(place)];
    dialog.show();
    record.push(each(place));
    dialog.close();
    dialog.showModal();
    record.push(each(place));
    dialog.close();
    return record;
  });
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
  const nearPlace = (e) => ({ rect: nearRect(e.getBoundingClientRect()), offsets: offsets(e) });
  markup(
    "positioned boxes and transforms",
    `<div style="height: 9px"></div>
     <div id=block style="position: relative; width: 200px; height: 100px; transform: rotate(90deg)">
       <div id=in_turned style="position: absolute; top: 10%; right: 7px; width: 40px; height: 20px"></div>
       <div id=centred style="position: absolute; top: 50%; left: 50%; width: 30px; height: 10px;
         transform: translate(-50%, -50%)"></div></div>
     <div id=plain style="transform: translate(20px, 5px); width: 120px; height: 60px; padding: 3px">
       <div id=fixed style="position: fixed; top: 25%; right: 4px; width: 10px; height: 8px"></div>
       <div id=absolute style="position: absolute; bottom: 2px; left: 10%; width: 10px; height: 8px"></div></div>
     <div id=centred_fixed style="position: fixed; top: 50%; left: 50%; width: 31px; height: 11px;
       transform: translate(-50%, -50%)"></div>
     <div style="overflow: hidden; width: 100px; height: 50px; transform: scale(2)">
       <div style="height: 80px"></div>
       <div id=sticky style="position: sticky; bottom: 5px; height: 10px; transform: translateX(3px)"></div></div>
     <div style="position: absolute; width: 50px; clip: rect(1px, 20px, 30px, 4px); transform-style: preserve-3d;
       transform: rotateY(60deg)">
       <div id=clipped style="width: 50px; height: 50px; transform: rotateY(-60deg)"></div></div>`,
    nearPlace,
  );
  run("a modal dialog in a transformed block", ({ root, element }) => {
    root.innerHTML = `<div style="transform: translate(50px, 20px) rotate(30deg); width: 100px">
        <dialog id=dialog style="border: 1px solid; padding: 0; top: 7px; margin: 0 5px">
          <div style="width: 50px; height: 30px"></div></dialog></div>`;
    const dialog = element("dialog");
    dialog.show();
    const record = [nearPlace(dialog)];
    dialog.close();
    dialog.showModal();
    record.push(nearPlace(dialog));
    dialog.close();
    return record;
  });
  run("scroll sizes with transformed positioned boxes", ({ root, element }) => {
    root.innerHTML = `<div id=scroller style="position: relative; overflow: hidden; width: 100px; height: 50px">
        <div id=child style="position: absolute; top: 20px; left: 30px; width: 60px; height: 20px"></div></div>`;
    const sizes = () => [element("scroller").scrollWidth, element("scroller").scrollHeight];
    const record = [sizes()];
    for (const css of ["translate(50px, 40px)", "rotate(90deg)", "translate(-100px, -100px)", "none"]) {
      element("child").style.transform = css;
      record.push(sizes());
    }
    return record;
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
  markup(
    "motion paths along paths",
    `<style>.box { width: 20px; height: 20px }</style>
     <div style="width: 200px; height: 100px; padding: 10px; border: 5px solid">
       <div id=path class=box style="offset-path: path('M0 0H100V50'); offset-distance: 120px"></div>
       <div id=path_percent class=box style="offset-path: path('M10 10C20 80 90 80 100 10'); offset-distance: 30%"></div>
       <div id=path_end class=box style="offset-path: path('M0 0H100'); offset-distance: 300px"></div>
       <div id=path_before class=box style="offset-path: path('M10 0H100'); offset-distance: -30px"></div>
       <div id=path_around class=box style="offset-path: path('M0 0H100V20H0Z'); offset-distance: 290px"></div>
       <div id=path_backwards class=box style="offset-path: path('M0 0H100V20H0Z'); offset-distance: -30px"></div>
       <div id=path_arc class=box style="offset-path: path('M0 0a50 50 0 0 1 100 0'); offset-distance: 50%;
         offset-rotate: 0deg"></div>
       <div id=path_zoomed style="width: 10px; height: 10px; zoom: 2; offset-path: path('M0 0H100');
         offset-distance: 50px"></div>
       <div id=path_position class=box style="offset-path: path('M0 0H100'); offset-distance: 50px;
         offset-position: 50px 50px; offset-anchor: 0 0"></div>
       <div id=shape class=box style="offset-path: shape(from 0 0, hline to 100%); offset-distance: 50%"></div>
       <div id=shape_curve class=box style="offset-path: shape(from 10% 10%, curve to 90% 90% with 90% 0, close);
         offset-distance: 40%"></div>
       <div id=shape_content class=box style="offset-path: shape(from 0 0, line to 100% 100%) content-box;
         offset-distance: 100px"></div>
     </div>`,
    (e) => nearRect(e.getBoundingClientRect()),
  );
  markup(
    "motion paths along corner shapes",
    `<style>.box { position: absolute; width: 150px; height: 100px; padding: 10px; border: 5px solid; border-radius: 50px }
       .box > div { width: 20px; height: 20px; offset-path: border-box; offset-distance: 23% }</style>
     <div class=box style="corner-shape: bevel"><div id=bevel></div></div>
     <div class=box style="corner-shape: scoop"><div id=scoop></div></div>
     <div class=box style="corner-shape: notch"><div id=notch></div></div>
     <div class=box style="corner-shape: squircle"><div id=squircle></div></div>
     <div class=box style="corner-shape: square"><div id=square style="offset-distance: 60px"></div></div>
     <div class=box style="corner-shape: superellipse(1.5)"><div id=between></div></div>
     <div class=box style="corner-shape: superellipse(-0.5)"><div id=concave></div></div>
     <div class=box style="corner-shape: round bevel scoop notch">
       <div id=mixed style="offset-distance: 70%; offset-rotate: 0deg"></div></div>
     <div class=box style="corner-shape: bevel; border-radius: 0"><div id=no_radius></div></div>
     <div class=box style="corner-shape: bevel"><div id=padding_box style="offset-path: padding-box"></div></div>
     <div class=box style="corner-shape: bevel"><div id=content_box style="offset-path: content-box;
       offset-distance: -40px"></div></div>
     <div class=box style="corner-shape: bevel; zoom: 2; border-radius: 30px"><div id=zoomed></div></div>
     <div class=box style="corner-shape: scoop"><div id=shape style="offset-path: inset(0 round 50px)"></div></div>`,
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
  // What elementFromPoint() and elementsFromPoint() of `scope` give at each point, from the corner of the root.
  const hits = (root, points, scope = document) => {
    const { x, y } = root.getBoundingClientRect();
    return points
      .map(([px, py]) => {
        const all = scope.elementsFromPoint(x + px, y + py).map(name).join(",");
        return `${name(scope.elementFromPoint(x + px, y + py))} [${all}]`;
      })
      .join(" | ");
  };
  run("hit tests of stacked boxes", ({ root }) => {
    root.innerHTML = `<div id=flow style="height: 100px"></div>
      <div id=two style="position: relative; z-index: 2; margin-top: -100px; width: 100px; height: 100px"></div>
      <div id=one style="position: relative; z-index: 1; margin: -100px 0 0 50px; width: 100px; height: 100px"></div>
      <div id=auto style="position: relative; margin: -100px 0 0 200px; width: 100px; height: 100px"></div>
      <div id=negative style="position: relative; z-index: -1; margin-top: -50px; width: 300px; height: 100px"></div>
      <div id=faded style="opacity: 0.5; margin: -50px 0 0 350px; width: 50px; height: 50px">
        <div id=in_faded style="position: relative; z-index: 9; height: 20px"></div>
      </div>`;
    return hits(root, [
      [75, 25],
      [125, 25],
      [250, 75],
      [175, 75],
      [175, 125],
      [360, 110],
      [360, 140],
      [450, 10],
    ]);
  });
  // The layers of a container's items go by `order`. A layer deeper in an item has none, and what stands on either side
  // of it goes by the steps of Blink's sort: from four layers on, those of its second half can come first.
  run("hit tests of items by order", ({ root }) => {
    const layer = (id, order) => `<div id=${id} class=layer style="order: ${order}"></div>`;
    const deep = (id) => `<div id=${id}><div><div><div class=layer></div></div></div></div>`;
    root.innerHTML = `<style>#grids > div { display: grid; position: relative; width: 50px; height: 50px }
        #grids > div > div { grid-area: 1 / 1 }
        .layer { position: relative }</style>
      <div id=grids>
        <div id=two>${layer("a", 1)}${layer("b", 0)}</div>
        <div id=three>${layer("c", 1)}${deep("d")}${layer("e", 0)}</div>
        <div id=four>${layer("f", 1)}${deep("g")}${layer("h", 0)}${layer("i", 0)}</div>
        <div id=five>${layer("j", 2)}${deep("k")}${layer("l", 1)}${layer("m", 0)}${layer("n", 3)}</div>
        <div id=eight>${layer("o", 1)}${deep("p")}${["q", "r", "s", "t", "u", "v"].map((id) => layer(id, 0)).join("")}</div>
      </div>`;
    return hits(root, [
      [25, 25],
      [25, 75],
      [25, 125],
      [25, 175],
      [25, 225],
    ]);
  });
  run("hit tests of floats, clips and corners", ({ root }) => {
    root.innerHTML = `<div id=block style="height: 50px">
        <div id=float style="float: left; width: 50px; height: 30px"></div>
        <div id=after style="height: 20px"></div>
      </div>
      <div id=clip style="overflow: hidden; width: 100px; height: 50px">
        <div id=wide style="width: 200px; height: 100px"></div>
      </div>
      <div id=layer_clip style="overflow: hidden; position: relative; width: 100px; height: 50px">
        <div id=relative style="position: relative; width: 200px; height: 100px"></div>
      </div>
      <div id=margin style="overflow: clip; overflow-clip-margin: 20px; width: 100px; height: 50px">
        <div id=clipped style="width: 200px; height: 100px"></div>
      </div>
      <div id=round style="border-radius: 30px; width: 60px; height: 60px; margin-top: 30px"></div>
      <div id=round_clip style="border-radius: 30px; overflow: hidden; width: 60px; height: 60px">
        <div id=in_round style="position: relative; height: 60px"></div>
      </div>`;
    return hits(root, [
      [10, 10],
      [100, 10],
      [10, 40],
      [50, 75],
      [150, 75],
      [50, 125],
      [150, 125],
      [110, 175],
      [130, 175],
      [3, 233],
      [30, 260],
      [3, 293],
      [30, 320],
    ]);
  });
  // Where each box of 100px, or what is in it, takes hits: a word for each row of points, from outside the box on one
  // side to outside it on the other, with + for the box itself where it has data-inside. No point is on the edge of a
  // shape.
  const gridHits = (name, boxes) =>
    run(name, ({ root }) => {
      root.innerHTML = `<style>#boxes { width: 760px }
          #boxes > div { float: left; width: 100px; height: 100px; margin: 20px }</style>
        <div id=boxes>${boxes}</div>`;
      const places = [-13, 4, 17, 31, 47, 58, 73, 86, 95, 113];
      const rows = (box) => {
        const { x, y } = box.getBoundingClientRect();
        const mark = (hit) => (!box.contains(hit) ? "." : hit === box && "inside" in box.dataset ? "+" : "#");
        const row = (py) => places.map((px) => mark(document.elementFromPoint(x + px, y + py))).join("");
        return places.map(row).join(" ");
      };
      return Object.fromEntries([...root.querySelectorAll("#boxes > div")].map((box) => [box.id, rows(box)]));
    });
  gridHits(
    "hit tests of clip-path shapes",
    `<div id=polygon style="clip-path: polygon(50% 0, 100% 50%, 50% 100%, 0 50%)">
        <div style="position: relative; height: 50px"></div></div>
      <div id=circle style="clip-path: circle(40px)"></div>
      <div id=ellipse style="clip-path: ellipse(40px 20px at 50% 30px)"></div>
      <div id=inset style="clip-path: inset(10px 20px 30px 5px round 15px)"></div>
      <div id=path style="clip-path: path('M0 0H100L0 100Z')"></div>
      <div id=path_even_odd style="clip-path: path(evenodd, 'M0 0H100V100H0ZM25 25h50v50h-50z')"></div>
      <div id=path_curves style="clip-path: path('M0 50Q25 0 50 50T100 50V80C90 95 70 95 60 80S40 65 30 80A15 15 0 0 1 0 80z')">
        </div>
      <div id=even_odd style="clip-path: polygon(evenodd, 0 0, 100px 0, 100px 100px, 0 100px, 0 0, 25px 25px, 75px 25px,
        75px 75px, 25px 75px, 25px 25px)"></div>
      <div id=non_zero style="clip-path: polygon(0 0, 100px 0, 100px 100px, 0 100px, 0 0, 25px 25px, 75px 25px,
        75px 75px, 25px 75px, 25px 25px)"></div>
      <div id=zoomed style="width: 50px; height: 50px; margin: 10px; zoom: 2; clip-path: path('M0 0H50L0 50Z')"></div>`,
  );
  gridHits(
    "hit tests of clip-path shape()",
    `<div id=lines style="clip-path: shape(from 0 0, hline to 50%, line by 50% 50px, vline to 100%,
        hline by -100%, close)"></div>
      <div id=curve style="clip-path: shape(from 0 0, hline to 100%, curve to 0 100% with 100% 100%, close)"></div>
      <div id=curve_by style="clip-path: shape(from 0 0, hline to 100%,
        curve by -100% 100% with 0 0 from end / 0 100% from start, close)"></div>
      <div id=smooth style="clip-path: shape(from 0 50%, curve to 50% 50% with 25% 0, smooth to 100% 50%, close)"></div>
      <div id=smooth_with style="clip-path: shape(from 0 50%, curve to 50% 50% with 10% 0 / 40% 0,
        smooth by 50% 0 with 40% 50% from start, vline to 100%, hline to 0, close)"></div>
      <div id=arc style="clip-path: shape(from 0 50%, arc to 100% 50% of 50% cw, vline to 100%, hline to 0, close)"></div>
      <div id=arc_by style="clip-path: shape(from 20px 50%, arc by 60px 0 of 40px 20px large rotate 30deg, close)"></div>
      <div id=move style="clip-path: shape(evenodd from 0 0, hline to 100%, vline to 100%, hline to 0, close,
        move to 25% 25%, hline to 75%, vline to 75%, hline to 25%, close)"></div>
      <div id=in_box style="box-sizing: border-box; padding: 10px; border: 5px solid;
        clip-path: shape(from 0 0, line to 100% 0, line to 0 100%) content-box"></div>
      <div id=zoomed style="width: 50px; height: 50px; margin: 10px; zoom: 2;
        clip-path: shape(from 0 0, line to 50px 0, line to 0 50px, close)"></div>`,
  );
  gridHits(
    "hit tests of clip-path boxes",
    `<div id=border style="border-radius: 50px; clip-path: border-box">
        <div style="height: 100px"></div></div>
      <div id=content style="box-sizing: border-box; padding: 20px; clip-path: content-box"></div>
      <div id=padding style="box-sizing: border-box; border: 20px solid; border-radius: 40px; clip-path: padding-box">
        <div style="height: 60px"></div></div>
      <div id=shape_in_padding style="box-sizing: border-box; border: 20px solid;
        clip-path: inset(0 50% 0 0) padding-box"></div>
      <div id=margin style="border-radius: 30px; clip-path: margin-box">
        <div style="position: relative; top: -20px; left: -20px; width: 140px; height: 140px"></div></div>
      <div id=moved style="transform: translateX(30px); clip-path: inset(0 50% 0 0)"></div>
      <div id=nothing style="clip-path: url(#nothing_there)"></div>`,
  );
  gridHits(
    "hit tests of corner shapes",
    `<div id=bevel style="border-radius: 48px; corner-shape: bevel"></div>
      <div id=scoop style="border-radius: 48px; corner-shape: scoop"></div>
      <div id=notch style="border-radius: 40px; corner-shape: notch"></div>
      <div id=squircle style="border-radius: 48px; corner-shape: squircle"></div>
      <div id=between style="border-radius: 45px; corner-shape: superellipse(1.5)"></div>
      <div id=concave style="border-radius: 45px; corner-shape: superellipse(-0.5)"></div>
      <div id=mixed style="border-radius: 45px 30px; corner-shape: bevel scoop notch round"></div>
      <div id=kept_apart style="border-radius: 100px 0; corner-shape: scoop"></div>
      <div id=elliptic style="border-radius: 60px 30px / 20px 70px; corner-shape: bevel"></div>
      <div id=turned style="border-radius: 48px; corner-shape: bevel; transform: rotate(45deg)"></div>`,
  );
  gridHits(
    "hit tests inside the borders of corner shapes",
    `<style>#boxes > div { box-sizing: border-box; border: 20px solid; border-radius: 48px; overflow: hidden }
        #boxes > div > div { height: 100px }</style>
      <div id=bevel data-inside style="corner-shape: bevel"><div></div></div>
      <div id=scoop data-inside style="corner-shape: scoop"><div></div></div>
      <div id=notch data-inside style="corner-shape: notch; border-radius: 35px"><div></div></div>
      <div id=squircle data-inside style="corner-shape: squircle"><div></div></div>
      <div id=concave data-inside style="corner-shape: superellipse(-0.5)"><div></div></div>
      <div id=uneven data-inside style="corner-shape: superellipse(1.5); border-width: 6px 30px 15px 10px; border-radius: 45px">
        <div></div></div>
      <div id=uneven_scoop data-inside style="corner-shape: scoop; border-width: 6px 30px 15px 10px"><div></div></div>
      <div id=thick data-inside style="corner-shape: bevel; border-width: 40px; border-radius: 35px"><div></div></div>
      <div id=layer data-inside style="corner-shape: bevel"><div style="position: relative"></div></div>
      <div id=margin data-inside style="corner-shape: bevel; overflow: clip; overflow-clip-margin: 12px">
        <div style="position: relative; top: -30px; left: -30px; width: 120px; height: 120px"></div></div>`,
  );
  gridHits(
    "hit tests of clip-path boxes of corner shapes",
    `<style>#boxes > div { box-sizing: border-box; padding: 10px; border: 15px solid; border-radius: 48px }
        #boxes > div > div { position: relative; top: -45px; left: -45px; width: 140px; height: 140px }</style>
      <div id=border style="corner-shape: bevel; clip-path: border-box"><div></div></div>
      <div id=padding style="corner-shape: bevel; clip-path: padding-box"><div></div></div>
      <div id=content style="corner-shape: bevel; clip-path: content-box"><div></div></div>
      <div id=margin style="corner-shape: bevel; clip-path: margin-box"><div></div></div>
      <div id=scoop_padding style="corner-shape: scoop; clip-path: padding-box"><div></div></div>
      <div id=scoop_margin style="corner-shape: scoop; clip-path: margin-box"><div></div></div>
      <div id=squircle_content style="corner-shape: squircle; clip-path: content-box"><div></div></div>
      <div id=concave_margin style="corner-shape: superellipse(-0.5); clip-path: margin-box"><div></div></div>`,
  );
  run("hit tests of the clip-path of an inline box", ({ root, element }) => {
    root.innerHTML = `<p style="margin: 6px">
        <b style="display: inline-block; width: 30px; height: 20px"></b><span id=inline style="padding: 0 10px;
          clip-path: inset(0 50% 0 0)"><b id=inside style="display: inline-block; width: 60px; height: 20px"></b></span></p>`;
    const { x, y, height } = element("inside").getBoundingClientRect();
    return [-8, 2, 25, 35, 58, 68].map((dx) => name(document.elementFromPoint(x + dx, y + height / 2))).join(" ");
  });
  // What sticks out of a layer that clips it is hit only inside the clip, also if it has no layer of its own.
  run("hit tests outside the clip of a layer", ({ root }) => {
    root.innerHTML = `<style>#clips > div { width: 100px; height: 50px }
        #clips > div > div { width: 200px; height: 100px }</style>
      <div id=clips>
        <div id=positioned style="overflow: hidden; position: relative"><div id=in_positioned></div></div>
        <div id=stacked style="overflow: hidden; opacity: 0.5"><div id=in_stacked></div></div>
        <div id=x_clip style="overflow-x: clip; position: relative"><div id=in_x_clip></div></div>
        <div id=margin style="overflow: clip; overflow-clip-margin: 20px; margin-top: 50px; position: relative">
          <div id=in_margin></div></div>
      </div>`;
    return hits(root, [
      [50, 25],
      [150, 25],
      [50, 75],
      [150, 75],
      [150, 125],
      [50, 175],
      [150, 175],
      [110, 225],
      [130, 225],
      [50, 265],
    ]);
  });
  // A plain child of a box with rounded corners is hit only inside the curve of its padding box, whatever its overflow
  // shows beyond that, and a child with a layer of its own as far as the clip lets it out.
  run("hit tests outside the rounded clip of a layer", ({ root }) => {
    root.innerHTML = `<style>#clips > div { border-radius: 30px; width: 60px; height: 60px }
        #clips > div > div { width: 200px; height: 100px }</style>
      <div id=clips>
        <div id=round style="overflow: hidden; position: relative"><div id=in_round></div></div>
        <div id=faded style="overflow: hidden; opacity: 0.5"><div id=in_faded></div></div>
        <div id=x_clip style="overflow-x: clip; position: relative"><div id=in_x_clip></div></div>
        <div id=margin style="overflow: clip; overflow-clip-margin: 20px; margin-top: 50px; position: relative">
          <div id=in_margin></div></div>
        <div id=layer style="overflow: clip; overflow-clip-margin: 20px; margin-top: 50px; position: relative">
          <div id=in_layer style="position: relative"></div></div>
      </div>`;
    return hits(root, [
      [30, 30],
      [3, 3],
      [100, 30],
      [30, 90],
      [3, 63],
      [100, 90],
      [30, 150],
      [30, 200],
      [30, 260],
      [70, 260],
      [30, 370],
      [70, 370],
      [75, 328],
      [85, 370],
    ]);
  });
  // An image clips to its rounded corners, as it respects its overflow, so a point just inside its border box at a
  // corner hits what is under it.
  run("hit tests of a rounded image", ({ root }) => {
    root.innerHTML = `<div id=frame style="padding: 10px; width: 60px">
        <img id=round style="display: block; width: 60px; height: 60px; border-radius: 30px">
      </div>`;
    return hits(root, [
      [12, 12],
      [68, 12],
      [40, 40],
      [12, 40],
      [5, 5],
    ]);
  });
  run("hit tests of positioned boxes", ({ root }) => {
    root.innerHTML = `<div id=clip style="overflow: hidden; width: 100px; height: 50px">
        <div id=escapes style="position: absolute; margin-left: 80px; width: 100px; height: 20px"></div>
        <div id=fixed style="position: fixed; left: 400px; top: 300px; width: 50px; height: 40px"></div>
        <div id=wide style="width: 200px; height: 20px"></div>
      </div>
      <div id=block style="position: relative; width: 300px; height: 100px">
        <div id=first style="position: absolute; left: 0; top: 0; width: 60px; height: 60px"></div>
        <div id=second style="position: absolute; left: 30px; top: 30px; width: 60px; height: 60px"></div>
        <div id=below style="position: absolute; z-index: -1; left: 60px; top: 0; width: 100px; height: 40px"></div>
        <div id=clipped style="position: absolute; clip: rect(10px, 50px, 50px, 10px); left: 200px; top: 0;
          width: 60px; height: 60px"></div>
        <div id=flow style="height: 20px"></div>
      </div>
      <div style="height: 20px"></div>`;
    return hits(root, [
      [150, 10],
      [90, 10],
      [150, 40],
      [10, 60],
      [40, 90],
      [100, 60],
      [100, 80],
      [205, 55],
      [230, 80],
      [400, 300],
      [400, 360],
    ]);
  });
  run("hit tests of what takes no hits", ({ root }) => {
    root.innerHTML = `<div id=parent style="height: 40px">
        <div id=none style="pointer-events: none; height: 20px">
          <div id=auto style="pointer-events: auto; width: 50px; height: 10px"></div>
        </div>
        <div id=hidden style="visibility: hidden; height: 20px">
          <div id=shown style="visibility: visible; width: 50px; height: 10px"></div>
        </div>
      </div>
      <div id=layer style="position: relative; pointer-events: none; height: 20px"></div>
      <div id=collapsed style="visibility: collapse; height: 20px"></div>
      <div id=content style="content-visibility: hidden; height: 20px"><div style="height: 20px"></div></div>`;
    return hits(root, [
      [25, 5],
      [75, 5],
      [25, 25],
      [75, 25],
      [25, 45],
      [25, 65],
      [25, 85],
    ]);
  });
  run("hit tests of inert boxes", ({ root, element }) => {
    root.innerHTML = `<div id=parent style="height: 60px">
        <div id=by_attribute inert style="height: 20px">
          <div id=in_attribute style="interactivity: auto; pointer-events: auto; width: 50px; height: 10px"></div>
        </div>
        <div id=by_style style="interactivity: inert; height: 20px">
          <div id=in_style style="interactivity: auto; width: 50px; height: 10px"></div>
        </div>
        <div id=plain style="height: 20px"></div>
      </div>
      <div id=layer inert style="position: relative; height: 20px"></div>`;
    const points = [
      [25, 5],
      [75, 5],
      [25, 25],
      [75, 25],
      [25, 45],
      [25, 65],
    ];
    const before = hits(root, points);
    element("by_attribute").removeAttribute("inert");
    element("plain").setAttribute("inert", "");
    return { before, after: hits(root, points) };
  });
  run("hit tests of transformed boxes", ({ root }) => {
    root.innerHTML = `<div id=moved style="transform: translate(100px, 10px); width: 50px; height: 30px"></div>
      <div id=turned style="transform: rotate(45deg); width: 100px; height: 100px; margin: 50px">
        <div id=in_turned style="width: 50px; height: 50px"></div>
      </div>
      <div id=deep style="perspective: 100px; width: 100px; height: 100px">
        <div id=near style="transform: translateZ(50px); width: 50px; height: 50px; margin-left: 25px"></div>
        <div id=back style="transform: rotateY(180deg); backface-visibility: hidden; width: 50px; height: 50px"></div>
      </div>`;
    return hits(root, [
      [10, 10],
      [110, 20],
      [60, 120],
      [100, 100],
      [50, 210],
      [10, 250],
      [60, 290],
      [25, 320],
    ]);
  });
  // The clip property goes with its box's transform, and applies to a fixed box inside, which the viewport contains.
  run("hit tests of clips that are moved or hold a fixed box", ({ root }) => {
    root.innerHTML = `<div id=block style="position: relative; height: 100px">
        <div id=moved style="position: absolute; clip: rect(0px, 30px, 30px, 0px); transform: translateX(100px);
          width: 50px; height: 50px"></div>
        <div id=clip style="position: absolute; clip: rect(0px, 30px, 30px, 0px); left: 200px; top: 0;
          width: 200px; height: 100px">
          <div id=inside style="position: fixed; margin-left: 20px; width: 50px; height: 50px"></div>
          <div id=outside style="position: fixed; margin-left: 100px; width: 50px; height: 50px"></div>
        </div>
      </div>`;
    return hits(root, [
      [10, 10],
      [110, 10],
      [140, 10],
      [225, 10],
      [245, 10],
      [310, 10],
    ]);
  });
  // Chrome hits a child that sticks out into the border of a layer that clips it, unless it has a layer of its own.
  run("hit tests on the border of a box that clips", ({ root }) => {
    root.innerHTML = `<style>#boxes > div { overflow: hidden; border: 20px solid; width: 100px; height: 50px }
        #boxes > div > div { margin-left: -20px; height: 50px }</style>
      <div id=boxes>
        <div id=layer style="position: relative"><div id=in_layer></div></div>
        <div id=plain><div id=in_plain></div></div>
        <div id=stacked style="position: relative"><div id=in_stacked style="position: relative"></div></div>
      </div>`;
    return hits(root, [
      [10, 45],
      [50, 45],
      [10, 135],
      [50, 135],
      [10, 225],
      [50, 225],
    ]);
  });
  // A hit test goes through the perspective to a grandchild too, whose rect has none.
  run("hit tests through a box in a perspective", ({ root }) => {
    root.innerHTML = `<div id=deep style="perspective: 100px; perspective-origin: 0 0; width: 100px; height: 100px">
        <div id=between><div id=wrapped style="transform: translateZ(50px); width: 50px; height: 50px"></div></div>
      </div>`;
    return hits(root, [
      [40, 20],
      [60, 20],
      [60, 80],
      [120, 20],
    ]);
  });
  run("hit tests of pseudo-elements, shadow trees and the top layer", ({ root, element }) => {
    root.innerHTML = `<style>#gen::before { content: ""; display: block; width: 40px; height: 20px }</style>
      <div id=gen style="height: 40px"></div>
      <div id=host style="height: 60px"><span id=slotted style="display: block; height: 20px"></span></div>
      <div id=popover popover style="margin: 0; inset: 0 auto auto 0; padding: 0; border: 0; width: 6px; height: 6px">
      </div>`;
    const shadow = element("host").attachShadow({ mode: "open" });
    shadow.innerHTML = `<div id=inner style="height: 20px"></div><slot></slot>
      <div id=after_slot style="height: 20px"></div>`;
    const before = hits(root, [
      [10, 10],
      [10, 30],
      [10, 50],
      [10, 70],
      [10, 90],
    ]);
    const inShadow = hits(
      root,
      [
        [10, 50],
        [10, 70],
        [10, 90],
        [10, 10],
      ],
      shadow,
    );
    // The popover is over the corner of the viewport, which the body's margin leaves to the root element.
    const popover = element("popover");
    const corner = () => document.elementsFromPoint(3, 3).map(name).join(",");
    const hidden = corner();
    popover.showPopover();
    const shown = corner();
    popover.hidePopover();
    return { before, inShadow, topLayer: `${hidden} | ${shown}` };
  });
  run("hit tests of the top layer", ({ root, element }) => {
    root.innerHTML = `<div id=flow style="height: 100px"></div>
      <div id=high style="position: relative; z-index: 2147483647; height: 20px"></div>
      <dialog id=dialog style="left: 58px; top: 28px; margin: 0; border: 1px solid; padding: 0; width: 60px;
        height: 100px"><div id=in_dialog style="height: 10px"></div></dialog>
      <div id=popover popover style="inset: 88px auto auto 208px; margin: 0; border: 0; padding: 0; width: 40px;
        height: 40px"></div>`;
    const points = [
      [60, 25],
      [60, 60],
      [60, 110],
      [220, 110],
      [150, 50],
      [700, 395],
    ];
    const dialog = element("dialog");
    const states = { closed: hits(root, points) };
    dialog.show();
    element("popover").showPopover();
    states.shown = hits(root, points);
    element("popover").hidePopover();
    dialog.close();
    // The backdrop hits as its dialog does, over the whole viewport. What is below takes no hits, as it is inert.
    dialog.showModal();
    states.modal = hits(root, points);
    dialog.close();
    states["closed again"] = hits(root, points);
    return states;
  });
  run("hit tests in and over a frame", ({ root }) => {
    // Only a Page of a Session lets this page read the frame's document.
    const frame = document.createElement("iframe");
    frame.id = "frame";
    frame.style.cssText = "display: block; border: 5px solid; width: 300px; height: 150px";
    root.append(frame);
    const { contentDocument } = frame;
    contentDocument.body.innerHTML = "<div id=target style='height: 10px'></div>";
    const at = (x, y) => {
      const all = contentDocument.elementsFromPoint(x, y).map(name).join(",");
      return `${name(contentDocument.elementFromPoint(x, y))} [${all}]`;
    };
    const read = () => [at(50, 12), at(2, 2), at(50, 160)].join(" | ");
    const states = {
      over: hits(root, [
        [2, 2],
        [50, 17],
      ]),
      shown: read(),
    };
    frame.style.display = "none";
    states.hidden = read();
    frame.style.display = "block";
    states["shown again"] = read();
    root.style.display = "none";
    states["in a hidden box"] = read();
    return states;
  });
  // The name of a node, and the text of a text node.
  const nodeName = (n) => (n === null ? "null" : n.nodeType === Node.TEXT_NODE ? JSON.stringify(n.data) : name(n));
  const center = (r) => [r.x + r.width / 2, r.y + r.height / 2];
  // Whether a width is that of a collapsed range: its start is rounded down and its end up to 1/64 of a pixel, so it is
  // 0 or that, as the font has it.
  const isCollapsed = (width) => width >= 0 && width <= 1 / 64;
  // A range of `node` from `start` to `end`.
  const rangeOf = (node, start, end) => {
    const range = new Range();
    range.setStart(node, start);
    range.setEnd(node, end);
    return range;
  };
  run("rects of inline boxes and text", ({ root, element, each }) => {
    root.innerHTML = `<div id=block><span id=first>ab</span> <span id=lines>c<br>d</span><b id=culled
      ><i id=inside>e</i></b><span id=empty></span><span id=padded style="padding: 0 7px; border-left: 3px solid"
      >f</span></div>`;
    const { x } = root.getBoundingClientRect();
    const block = element("block").getBoundingClientRect();
    const first = element("first").getClientRects();
    const lines = element("lines").getClientRects();
    // The br has a rect of its own, at the end of the first line.
    const lastLine = lines[lines.length - 1];
    const padded = element("padded").getClientRects();
    const text = rangeOf(element("first").firstChild, 0, 2).getClientRects();
    const paddedText = rangeOf(element("padded").firstChild, 0, 1).getBoundingClientRect();
    const left = (r) => near(r.x - x);
    return {
      first: `${first.length} ${left(first[0])} ${first[0].width > 0} ${first[0].bottom <= block.bottom}`,
      lines: `${lines.length} ${lastLine.y > lines[0].y} ${left(lastLine)}`,
      culled: `${element("culled").getClientRects().length} ${
        rect(element("culled").getBoundingClientRect()) === rect(element("inside").getBoundingClientRect())
      }`,
      empty: element("empty").getClientRects().length,
      padded: `${padded.length} ${near(padded[0].width - paddedText.width)}`,
      text: `${text.length} ${left(text[0])} ${near(text[0].width - first[0].width)}`,
      offsets: each((e) => `${e.offsetLeft > 0} ${e.offsetTop >= 0} ${name(e.offsetParent)}`),
    };
  });
  run("rects of inline boxes that are all empty", ({ root, element }) => {
    // The boxes of an empty line are 0 high and those beside the br as high as the font, so the bounds are named by the
    // first rect that is the same.
    root.innerHTML = `<p style="margin: 6px"><span id=empty></span><span id=around><span id=in></span></span></p>
      <p style="margin: 6px"><span id=broken><span></span><br><span></span></span></p>`;
    const { x } = root.getBoundingClientRect();
    const read = (node) => {
      const bounds = node.getBoundingClientRect();
      const rects = [...node.getClientRects()].map(rect);
      const place = `at ${rects.indexOf(rect(bounds))} ${near(bounds.x - x)}`;
      return `${rects.length} ${place} ${bounds.width} ${bounds.height > 0}`;
    };
    const contents = new Range();
    contents.selectNodeContents(element("broken"));
    return {
      elements: ["empty", "around", "in", "broken"].map((id) => `${id} ${read(element(id))}`),
      offsets: ["empty", "around", "in", "broken"].map((id) => `${element(id).offsetLeft} ${element(id).offsetWidth}`),
      range: read(contents),
    };
  });
  run("offsets from an inline offset parent", ({ root, element }) => {
    root.innerHTML = `<p style="position: relative; margin: 6px"><span id=around
      style="position: relative; margin-left: 10px; border-left: 2px solid; padding-left: 5px"
      ><b id=chip style="display: inline-block; width: 10px; height: 10px; margin-left: 3px"></b></span></p>`;
    return ["around", "chip"].map((id) => `${id} ${element(id).offsetLeft} ${name(element(id).offsetParent)}`);
  });
  run("hit tests of text and inline boxes", ({ root, element }) => {
    root.innerHTML = `<div id=line_plain><span id=plain>plain</span></div>
      <div id=line_culled><b id=culled><i id=inner>nested</i></b></div>
      <div id=line_none><span id=none style="pointer-events: none">none</span></div>
      <div id=line_hidden><span id=hidden style="visibility: hidden">hidden</span></div>
      <div id=line_padded><span id=padded style="padding: 0 10px; border-left: 2px solid">padded</span></div>
      <div id=line_lifted><span id=lifted style="position: relative; left: 200px">lifted</span></div>
      <div id=line_chip>a<span id=chip style="display: inline-block; width: 20px; height: 10px"></span></div>
      <div id=line_block><span id=wrapper>a<div id=in_wrapper style="height: 10px"></div>b</span></div>`;
    const at = ([px, py]) => {
      const all = document.elementsFromPoint(px, py).map(name).join(",");
      return `${name(document.elementFromPoint(px, py))} [${all}]`;
    };
    const centerOf = (id) => center(element(id).getClientRects()[0]);
    const block = element("line_plain").getBoundingClientRect();
    const padded = element("padded").getClientRects()[0];
    const lifted = centerOf("lifted");
    return {
      plain: at(centerOf("plain")),
      pastPlain: at([block.right - 1, centerOf("plain")[1]]),
      inner: at(centerOf("inner")),
      none: at(centerOf("none")),
      hidden: at(centerOf("hidden")),
      padding: at([padded.x + 5, padded.y + padded.height / 2]),
      lifted: at(lifted),
      leftOfLifted: at([lifted[0] - 200, lifted[1]]),
      chip: at(centerOf("chip")),
      inWrapper: at(centerOf("in_wrapper")),
      wrapper: at(center(element("wrapper").getClientRects()[0])),
    };
  });
  run("caret positions from points", ({ root, element }) => {
    root.innerHTML = `<div id=block><span id=word>abcd</span></div>
      <div id=two>first<br>second</div>
      <div id=host></div>`;
    const shadow = element("host").attachShadow({ mode: "open" });
    shadow.innerHTML = "<span>shadow</span>";
    const caret = (point, options) => {
      const position = document.caretPositionFromPoint(...point, options);
      return position === null ? "null" : `${nodeName(position.offsetNode)} ${position.offset}`;
    };
    const word = element("word").firstChild;
    const char = (i) => rangeOf(word, i, i + 1).getBoundingClientRect();
    const middle = (r) => r.y + r.height / 2;
    const block = element("block").getBoundingClientRect();
    const two = element("two").getBoundingClientRect();
    const second = rangeOf(element("two").lastChild, 0, 1).getBoundingClientRect();
    const inShadow = center(shadow.querySelector("span").getBoundingClientRect());
    const range = document.caretRangeFromPoint(char(2).x + 1, middle(char(2)));
    const clientRect = document.caretPositionFromPoint(char(1).x + 1, middle(char(1))).getClientRect();
    return {
      start: caret([char(0).x + 1, middle(char(0))]),
      afterB: caret([char(1).right - 1, middle(char(1))]),
      beforeC: caret([char(2).x + 1, middle(char(2))]),
      pastEnd: caret([block.right - 1, middle(char(0))]),
      firstLine: caret([two.right - 1, two.y + 2]),
      secondLine: caret([two.right - 1, middle(second)]),
      leftOfSecond: caret([two.x, middle(second)]),
      shadow: `${caret(inShadow)} | ${caret(inShadow, { shadowRoots: [shadow] }).split(" ")[0]}`,
      range: `${nodeName(range.startContainer)} ${range.startOffset} ${range.collapsed}`,
      clientRect: `${isCollapsed(clientRect.width)} ${clientRect.height > 0} ${near(clientRect.x - char(1).x)}`,
    };
  });
  run("rects of ranges", ({ root, element }) => {
    root.innerHTML = `<div id=block>one <b id=bold>two</b><br>three<div id=inner style="height: 5px; width: 20px"></div
      ></div>`;
    const block = element("block");
    const across = new Range();
    across.setStart(block.firstChild, 1);
    across.setEnd(block.childNodes[3], 2);
    const whole = new Range();
    whole.selectNodeContents(block);
    const node = new Range();
    node.selectNode(element("inner"));
    const collapsed = rangeOf(block.firstChild, 2, 2);
    const bounds = across.getBoundingClientRect();
    const bold = element("bold").getBoundingClientRect();
    const sameAsInner = rect(node.getBoundingClientRect()) === rect(element("inner").getBoundingClientRect());
    return {
      across: `${across.getClientRects().length} ${bounds.height > bold.height} ${bounds.right >= bold.right}`,
      whole: whole.getClientRects().length,
      node: `${node.getClientRects().length} ${sameAsInner}`,
      collapsed: `${collapsed.getClientRects().length} ${isCollapsed(collapsed.getBoundingClientRect().width)}`,
      detached: rect(rangeOf(document.createTextNode("x"), 0, 1).getBoundingClientRect()),
    };
  });
  run("highlights from points", ({ root, element }) => {
    root.innerHTML = `<div id=block><span id=word>abcdef</span> <span id=other>ghi</span></div><div id=host></div>`;
    const shadow = element("host").attachShadow({ mode: "open" });
    shadow.innerHTML = "<span>shadowed</span>";
    const word = element("word").firstChild;
    const shadowed = shadow.querySelector("span").firstChild;
    const staticRange = (startOffset, endOffset) =>
      new StaticRange({ startContainer: word, startOffset, endContainer: word, endOffset });
    const highlights = {
      low: new Highlight(rangeOf(word, 0, 4)),
      high: new Highlight(rangeOf(word, 2, 6), rangeOf(word, 5, 6)),
      later: new Highlight(rangeOf(word, 3, 5)),
      collapsed: new Highlight(rangeOf(word, 1, 1)),
      fixed: new Highlight(staticRange(4, 6)),
      backwards: new Highlight(staticRange(5, 1)),
      inShadow: new Highlight(rangeOf(shadowed, 0, 8)),
    };
    highlights.high.priority = 1;
    for (const [key, highlight] of Object.entries(highlights)) {
      CSS.highlights.set(key, highlight);
    }
    const names = new Map(Object.entries(highlights).map(([key, highlight]) => [highlight, key]));
    const at = (point, options) =>
      CSS.highlights
        .highlightsFromPoint(...point, options)
        .map((r) => `${names.get(r.highlight)}:${r.ranges.length}`)
        .join(",");
    const char = (i) => center(rangeOf(word, i, i + 1).getBoundingClientRect());
    const block = element("block").getBoundingClientRect();
    const inShadow = center(shadow.querySelector("span").getBoundingClientRect());
    try {
      return {
        a: at(char(0)),
        c: at(char(2)),
        d: at(char(3)),
        f: at(char(5)),
        other: at(center(element("other").getBoundingClientRect())),
        pastLine: at([block.right - 1, char(0)[1]]),
        shadow: `${at(inShadow)} | ${at(inShadow, { shadowRoots: [shadow] })}`,
        removed: (() => {
          CSS.highlights.delete("high");
          return at(char(2));
        })(),
      };
    } finally {
      CSS.highlights.clear();
    }
  });
  run("hit tests outside the viewport", () =>
    [
      [-1, 5],
      [5, -1],
      [innerWidth, 5],
      [5, innerHeight],
      [1e9, 1e9],
      [0, 0],
      [0.5, 0.5],
    ]
      .map(([x, y]) => `${name(document.elementFromPoint(x, y))} ${document.elementsFromPoint(x, y).length}`)
      .join(" | "),
  );
  run("hit tests of no number", () => {
    try {
      return `gave ${name(document.elementFromPoint(NaN, 0))}`;
    } catch (e) {
      return `threw ${e.name}`;
    }
  });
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
