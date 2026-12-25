// The geometry that CSSOM View gives scripts, which tests/test_page_geometry.py runs in the Page program and compares
// with what Chrome 157 gave for the same script, in tests/data/geometry_cases.json. Its value is the record as JSON:
// what each case gave, by name. No case has text, a scrollbar or a form control. Images without a source have a size in
// CSS, as Chrome shows their fallback content, whose line would go by the platform's fonts.

(() => {
  const cases = {};
  const rect = (r) => `${r.x},${r.y} ${r.width}x${r.height}`;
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
  run("reads after a change", ({ root, element }) => {
    root.innerHTML = `<div id=a style="height: 10px"></div><div id=b style="height: 5px"></div>`;
    const before = rect(element("b").getBoundingClientRect());
    element("a").style.height = "30px";
    const after = rect(element("b").getBoundingClientRect());
    element("b").style.width = "40px";
    const width = element("b").offsetWidth;
    element("a").style.display = "none";
    return { before, after, width, top: element("b").offsetTop };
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
