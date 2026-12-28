// The viewports of frames, which tests/test_page_frame_viewports.py runs in the Page program and compares with what
// Chrome 157 gave for the same script on the same page, in tests/data/frame_viewport_cases.json: their sizes by the boxes
// of their elements, what a frame reads before its element's document has laid out, and what a change of the size does
// and in which order: `resize`, media queries and viewport units, and who may call `requestResize()`. No value depends
// on a font or a scrollbar. The value is the record as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  const $ = (id) => document.getElementById(id);
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
  const frames = async (count = 3) => {
    for (let i = 0; i < count; i++) await frame();
  };
  const run = async (name, f) => {
    work.textContent = "";
    try {
      cases[name] = String(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const head = "<!DOCTYPE html><style>html, body { margin: 0; scrollbar-width: none }</style>";
  // Puts `html` in the page and waits for the `load` of its frames.
  const build = async (html) => {
    const root = document.createElement("div");
    root.innerHTML = html;
    const loads = Array.from(root.querySelectorAll("iframe, object, embed"), (element) =>
      new Promise((resolve) => element.addEventListener("load", resolve, { once: true })));
    work.append(root);
    await Promise.all(loads);
    await frames();
  };
  const srcdoc = (html) => `srcdoc="${(head + html).replaceAll('"', "&quot;")}"`;
  const view = (w) => `${w.innerWidth}x${w.innerHeight}`;
  const all = (w) =>
    `${view(w)} ${w.document.documentElement.clientWidth}x${w.document.documentElement.clientHeight} ` +
    `${w.visualViewport.width}x${w.visualViewport.height}`;
  // The `resize` events of a window and its visual viewport, and the `change` of `query`, as they come.
  const listen = (w, log, query) => {
    w.addEventListener("resize", () => log.push(`window ${view(w)}`));
    w.visualViewport.addEventListener("resize", () => log.push(`visual ${w.visualViewport.width}`));
    if (query) w.matchMedia(query).addEventListener("change", (e) => log.push(`media ${e.matches}`));
  };
  // Nothing holds the page's frames back until a new document has loaded, in Chrome neither, and one that comes before the
  // load gives the document its size. An initial empty document has loaded at once, but its page is laid out only in a task
  // soon after, which such a frame may precede too. So `play` says with its value whether both came first, and has another
  // try if not: many, as a busy machine is late in most of them. The late tries of all cases have a minute together. A
  // case that is late to the end says so, as its value is of another order, which nobody asked Chrome for.
  let timeForLateTries = 60000;
  const untilLoadedInTime = async (play) => {
    for (let tries = 1; ; tries++) {
      const start = performance.now();
      work.textContent = "";
      const [value, isInTime] = await play();
      if (isInTime) return value;
      timeForLateTries -= performance.now() - start;
      if (timeForLateTries < 0) return `the load was late in each of ${tries} tries`;
    }
  };
  const loadsBeforeNextFrame = (element) =>
    new Promise((resolve) => {
      // A load that takes as long as a frame is late too, even if none came: a Page then takes it that Chrome had one.
      const start = performance.now();
      let loaded = start;
      element.addEventListener("load", () => (loaded = performance.now()), { once: true });
      // Its message comes after that task.
      const channel = new MessageChannel();
      let isAfterTask = false;
      channel.port1.onmessage = () => (isAfterTask = true);
      channel.port2.postMessage(0);
      requestAnimationFrame(() => {
        const page = element.contentDocument;
        resolve(isAfterTask && loaded - start < 16 && page.readyState === "complete" &&
          (!element.srcdoc || page.URL === "about:srcdoc"));
      });
    });

  // Sizes.
  const boxes = ["", "width=200 height=100", "width=50%", "width=0 height=0", 'style="border: none"',
    'style="width: 200px; height: 100px; padding: 5px 7px"',
    'style="width: 200px; height: 100px; padding: 5px 7px; border: 3px solid; box-sizing: border-box"',
    'style="width: 100.2px; height: 50.6px"', 'style="width: 100.5px; margin-left: .5px"', 'style="width: 100.99px"',
    'style="width: min-content; height: 20px"', 'style="width: calc(100% - 50px)"', 'style="position: absolute; inset: 0; height: 40px"',
    'style="aspect-ratio: 1; width: 120px"', 'style="transform: scale(2)"', 'style="writing-mode: vertical-rl"',
    'style="object-fit: contain"', 'style="visibility: hidden"', 'style="display: block; width: 100%"',
    'style="contain: size"'];
  for (const box of boxes) {
    await run(`size: iframe ${box}`, async () => {
      await build(`<iframe id=a ${srcdoc("")} ${box}></iframe>`);
      return all($("a").contentWindow);
    });
  }
  // An SVG document in an object or an embed gives it its size, and fills the frame.
  const svg = (attributes) =>
    `data:image/svg+xml,${encodeURIComponent(`<svg xmlns="http://www.w3.org/2000/svg" ${attributes}><rect width="9" height="9"/></svg>`)}`;
  const box = (id) => {
    const rect = $(id).getBoundingClientRect();
    return `${rect.width}x${rect.height}`;
  };
  for (const [name, attributes] of Object.entries({
    "no size": "",
    "a width": 'width="100"',
    "a height": 'height="60"',
    "both": 'width="100" height="60"',
    "a ratio": 'viewBox="0 0 10 8"',
    "a width and a ratio": 'width="100" viewBox="0 0 10 8"',
    "percentages and a ratio": 'width="50%" height="50%" viewBox="0 0 10 8"',
    "a size of its style": 'style="width: 70px; height: 40px"',
    "ems": 'width="5em" height="3em" style="font-size: 10px"',
    "no width": 'width="0" height="40"',
  })) {
    await run(`size: an svg document with ${name}`, async () => {
      await build(`<div style="width: 500px"><object id=a data="${svg(attributes)}"></object><embed id=b src="${svg(attributes)}">` +
        `<object id=c data="${svg(attributes)}" width=50></object><iframe id=d src="${svg(attributes)}" frameborder=0></iframe></div>`);
      return ["a", "b", "c", "d"].map(box).join(" ");
    });
  }
  await run("size: an svg document in boxes of other styles", async () => {
    const source = svg('width="100" height="60"');
    const styles = ["padding: 3px; border: 2px solid", "height: 30px", "max-width: 40px", "zoom: 2", "object-fit: contain; width: 200px",
      "display: block; width: 50%", "width: min-content", "contain: size", "writing-mode: vertical-rl", "aspect-ratio: 1; width: 80px"];
    await build(`<div style="width: 500px">${styles.map((style, i) => `<object id=o${i} data="${source}" style="${style}"></object>`).join("")}</div>`);
    return styles.map((_, i) => box(`o${i}`)).join(" ");
  });
  // A frame of the page's site, whose document the page reads and changes.
  const buildSvg = async (attributes, tag = "object") => {
    await build(`<div style="width: 500px"><${tag} id=a ${tag === "object" ? "data" : "src"}="/svg"></${tag}></div>`);
    const root = $("a").getSVGDocument().documentElement;
    for (const [name, value] of Object.entries(attributes)) root.setAttribute(name, value);
    return root;
  };
  const inner = () => `${view($("a").contentWindow ?? $("a").getSVGDocument().defaultView)}`;
  for (const tag of ["object", "embed", "iframe"]) {
    await run(`size: ${tag}, as the svg document changes`, async () => {
      const root = await buildSvg({}, tag);
      const results = [box("a")];
      for (const [name, value] of [["width", "100"], ["height", "60"], ["viewBox", "0 0 40 30"], ["width", null], ["height", null],
        ["viewBox", "0 0 50 10"], ["width", "50%"], ["viewBox", null], ["width", null]]) {
        if (value === null) root.removeAttribute(name);
        else root.setAttribute(name, value);
        results.push(box("a"));
      }
      return results.join(" ");
    });
  }
  // The frame stays in the box, which the change of the type keeps.
  await run("size: an embed with an svg document, as its type changes", async () => {
    await buildSvg({ width: "100", height: "60" }, "embed");
    const results = [box("a")];
    for (const type of ["text/html", ""]) {
      $("a").setAttribute("type", type);
      results.push(box("a"));
      await frames();
      results.push(box("a"));
    }
    return results.join(" ");
  });
  // It has no view for the document to come, and another box and no frame once that has failed.
  await run("size: an object with an svg document that falls back to its content", async () => {
    await build(`<object id=a data="${svg('width="100" height="60"')}" style="display: inline-block">` +
      `<b style="display: block; width: 30px; height: 20px"></b></object>`);
    const results = [box("a")];
    const failed = new Promise((resolve) => $("a").addEventListener("error", resolve, { once: true }));
    $("a").data = "/missing";
    results.push(box("a"));
    await failed;
    await frames();
    results.push(box("a"));
    $("a").style.margin = "1px";
    results.push(box("a"));
    return results.join(" ");
  });
  await run("size: what the svg document reads", async () => {
    const root = await buildSvg({ width: "100", height: "60" });
    const results = [inner()];
    root.setAttribute("width", "120");
    results.push(inner());
    const rect = root.getBoundingClientRect();
    results.push(`${rect.width}x${rect.height}`);
    root.setAttribute("style", "border: 2px solid; padding: 1px");
    const second = root.getBoundingClientRect();
    return [...results, `${second.width}x${second.height}`, box("a")].join(" ");
  });
  await run("size: the svg document's `resize`", async () => {
    const root = await buildSvg({ width: "100", height: "60" });
    await frames();
    const log = [];
    const w = root.ownerDocument.defaultView;
    w.addEventListener("resize", () => log.push(view(w)));
    root.setAttribute("width", "130");
    await frames();
    root.setAttribute("viewBox", "0 0 1 1");
    await frames();
    return log.join(" ");
  });
  await run("size: what a script of the svg document sees first", async () => {
    const log = [];
    window.report = (w) => log.push(view(w));
    await build('<div style="width: 500px"><object id=a data="/talking-svg"></object></div>');
    return `${log.join(" ")}, ${box("a")}`;
  });
  await run("size: a font of the svg document that changes", async () => {
    const root = await buildSvg({ width: "10em", height: "20", style: "font-size: 10px" });
    await frames();
    const before = box("a");
    root.style.fontSize = "15px";
    await frames();
    return `${before} ${box("a")}`;
  });
  // The width of its svg goes by the font, and the font by the height of the object: a layout of the document around comes
  // before the font and another one after it.
  const buildSvgWithFontByHeight = async () => {
    const root = await buildSvg({ width: "10em" });
    const style = root.ownerDocument.createElementNS(root.namespaceURI, "style");
    style.textContent = "svg { font-size: 10px } @media (min-height: 80px) { svg { font-size: 15px } }";
    root.append(style);
    $("a").style.height = "50px";
    await frames();
    return root;
  };
  await run("size: a font of the svg document that goes by its height", async () => {
    const root = await buildSvgWithFontByHeight();
    const results = [inner()];
    const w = root.ownerDocument.defaultView;
    for (const [height, read] of [["100px", () => "resize"], ["50px", () => view(w)]]) {
      const log = [];
      const listener = () => log.push(read());
      w.addEventListener("resize", listener);
      $("a").style.height = height;
      // A second size would have an event in the frame after the first one's.
      for (let i = 0; i < 3; i++) await frames();
      w.removeEventListener("resize", listener);
      results.push(`[${log.join(" ")}] ${inner()}`);
    }
    return results.join(", ");
  });
  await run("size: a font of the svg document that goes by its height, and a scroller in it", async () => {
    const root = await buildSvgWithFontByHeight();
    const outer = root.ownerDocument.createElementNS(root.namespaceURI, "foreignObject");
    outer.setAttribute("width", "500");
    outer.setAttribute("height", "50");
    outer.innerHTML = '<div xmlns="http://www.w3.org/1999/xhtml" style="width: 100vw; height: 20px; overflow: scroll; scrollbar-width: none">' +
      '<div style="width: 400px; height: 9px"></div></div>';
    root.append(outer);
    const scroller = outer.firstChild;
    // Chrome's frames have settled the font and the width by now, and a Page does so as it is asked for the size.
    inner();
    const log = [inner()];
    scroller.scrollLeft = 1000;
    await frames();
    log.push(scroller.scrollLeft);
    scroller.addEventListener("scroll", () => log.push("scroll"));
    $("a").style.height = "100px";
    // Nothing reads a size before the event.
    await frames();
    return [...log, scroller.scrollLeft, inner()].join(" ");
  });
  await run("size: a font of the svg document that goes by its height, once it is scrolled", async () => {
    const root = await buildSvgWithFontByHeight();
    root.style.marginRight = "400px";
    const w = root.ownerDocument.defaultView;
    w.scrollTo(1000, 0);
    await frames();
    const start = w.scrollX;
    const log = [start > 0];
    w.document.addEventListener("scroll", () => log.push("scroll"));
    $("a").style.height = "100px";
    // Nothing reads a size before the event.
    await frames();
    return [...log, w.scrollX - start, inner()].join(" ");
  });
  await run("size: another root in the svg document", async () => {
    const root = await buildSvg({ width: "100", height: "60" });
    const other = root.cloneNode(true);
    other.setAttribute("width", "80");
    root.replaceWith(other);
    await frames();
    return box("a");
  });
  await run("size: an svg document hidden and shown", async () => {
    await buildSvg({ width: "100", height: "60" });
    $("a").style.display = "none";
    await frames();
    $("a").style.display = "";
    await frames();
    return box("a");
  });
  await run("size: an svg document's place taken by a page's", async () => {
    await buildSvg({ width: "100", height: "60" });
    const before = box("a");
    const loaded = new Promise((resolve) => $("a").addEventListener("load", resolve, { once: true }));
    $("a").data = "/empty";
    await loaded;
    await frames();
    const after = box("a");
    $("a").style.margin = "1px";
    return `${before} ${after} ${box("a")}`;
  });
  await run("size: scrollbars of an svg document", async () => {
    const root = await buildSvg({ width: "100", height: "60", style: "width: 400px; height: 300px; overflow: scroll" });
    const element = root.ownerDocument.documentElement;
    return `${inner()} ${element.clientWidth}x${element.clientHeight} ${root.ownerDocument.scrollingElement?.scrollWidth}`;
  });

  await run("size: an object", async () => {
    await build('<object id=a data="/empty" type="text/html" width=120 height=60></object><object id=b data="/empty" type="text/html"></object>');
    return `${all($("a").contentWindow)} ${all($("b").contentWindow)}`;
  });
  await run("size: a frameset", async () => {
    await build('<iframe id=a src="/frameset" width=400 height=200></iframe>');
    const w = $("a").contentWindow;
    const before = Array.from(w.frames, view).join(" ");
    $("a").width = 200;
    return `${before}|${Array.from(w.frames, view).join(" ")}`;
  });
  await run("size: flex and grid items", async () => {
    await build(`<div style="display: flex; width: 500px; height: 80px"><iframe id=a ${srcdoc("")} style="flex: 1; border: 0"></iframe>` +
      `<iframe id=b ${srcdoc("")} style="flex: 3; border: 0"></iframe></div>`);
    return `${view($("a").contentWindow)} ${view($("b").contentWindow)}`;
  });
  await run("size: zoom", async () => {
    await build(`<iframe id=a ${srcdoc("<p id=p style='margin: 0; width: 50vw'>")} style="zoom: 2; width: 100px; height: 50px"></iframe>`);
    const w = $("a").contentWindow;
    const p = w.document.getElementById("p");
    return `${all(w)} ${w.devicePixelRatio / devicePixelRatio} ${p.getBoundingClientRect().width} ${w.matchMedia("(width: 100px)").matches}`;
  });
  await run("size: frames in frames", async () => {
    const inner = "<iframe id=b srcdoc='<!DOCTYPE html>' style='width: 50%; height: 40px; border: 0'></iframe>";
    await build(`<iframe id=a ${srcdoc(inner)} width=200 height=100></iframe>`);
    const outer = $("a").contentWindow;
    const nested = outer.document.getElementById("b").contentWindow;
    const results = [view(nested)];
    $("a").width = 100;
    results.push(view(nested));
    $("a").width = 300;
    results.push(nested.document.documentElement.clientWidth, view(outer));
    $("a").width = 80;
    results.push(nested.matchMedia("(width: 40px)").matches);
    return results.join(" ");
  });

  // What the first script of a frame reads, each in a frame of its own, right after the element comes to the page.
  // Whether a media query matches goes by whether a frame came before the script, so that value is left out.
  const reads = {
    innerWidth: "innerWidth",
    clientWidth: "document.documentElement.clientWidth",
    matches: "matchMedia('(width: 200px)').matches",
    visualViewport: "visualViewport.width",
    "computed vw": "getComputedStyle(document.getElementById('p')).width",
    "computed vw of a rule": "getComputedStyle(document.getElementById('q')).width",
    "computed letter-spacing": "getComputedStyle(document.getElementById('p')).letterSpacing",
    "computed colour": "getComputedStyle(document.getElementById('q')).color",
    offsetWidth: "document.getElementById('p').offsetWidth",
  };
  const body = "<style>@media (width: 200px) { #q { color: rgb(1, 2, 3); width: 7px } }</style>" +
    "<p id=p style='margin: 0; width: 50vw; letter-spacing: 10vw'><p id=q style='margin: 0'>";
  for (const [name, read] of Object.entries(reads)) {
    await run(`first read: ${name}`, async () => {
      window.firstRead = undefined;
      await build(`<iframe id=a ${srcdoc(`${body}<script>parent.firstRead = ${read}</script>`)} width=200 height=100></iframe>`);
      const script = name === "matches" ? "" : `${window.firstRead} `;
      // In the initial empty document, whose parent hasn't laid the new element out.
      const element = document.createElement("iframe");
      element.width = 200;
      work.append(element);
      const w = element.contentWindow;
      w.document.body.innerHTML = body;
      return `${script}${w.eval(read)}`;
    });
  }
  // Without a query, a style alone doesn't lay out the page around, so units go by a viewport of 0 until something does.
  for (const [name, wait] of [["at once", 0], ["after a frame", 1]]) {
    await run(`first read: computed letter-spacing without a query, ${name}`, async () => {
      const element = document.createElement("iframe");
      element.width = 200;
      work.append(element);
      const w = element.contentWindow;
      w.document.body.innerHTML = "<p id=p style='letter-spacing: 10vw'>";
      await frames(wait);
      const read = () => w.eval(reads["computed letter-spacing"]);
      return [read(), read(), w.innerWidth, read()].join(" ");
    });
  }
  await run("first read: after a change of the element's size", async () => {
    const results = [];
    for (const read of Object.values(reads)) {
      work.textContent = "";
      await build(`<iframe id=a ${srcdoc(body)} width=100 height=100></iframe>`);
      $("a").width = 200;
      results.push($("a").contentWindow.eval(read));
    }
    return results.join(" ");
  });

  // Without a box.
  await run("no box: from the start", async () => {
    await build(`<iframe id=a ${srcdoc(body)} width=200 height=100 style="display: none"></iframe>`);
    const w = $("a").contentWindow;
    const results = [all(w), w.eval(reads.matches), w.matchMedia("(width: 0px)").matches];
    $("a").style.display = "";
    results.push(all(w), w.eval(reads.matches));
    return results.join(" ");
  });
  await run("no box: hidden later", async () => {
    await build(`<iframe id=a ${srcdoc(body)} width=200 height=100></iframe>`);
    const w = $("a").contentWindow;
    const log = [];
    listen(w, log, "(width: 200px)");
    const results = [];
    $("a").style.display = "none";
    results.push(all(w), w.eval(reads.matches));
    await frames();
    $("a").width = 150;
    results.push(all(w));
    $("a").style.display = "";
    results.push(all(w));
    await frames();
    return `${results.join(" ")}|${log.join(", ")}`;
  });
  await run("no box: a navigation while hidden", async () => {
    await build(`<iframe id=a ${srcdoc("")} width=200 height=100></iframe>`);
    $("a").style.display = "none";
    await frames();
    const loaded = new Promise((resolve) => $("a").addEventListener("load", resolve, { once: true }));
    $("a").srcdoc = head;
    await loaded;
    const w = $("a").contentWindow;
    const hidden = all(w);
    $("a").style.display = "";
    return `${hidden} ${all(w)}`;
  });
  await run("no box: the element leaves", async () => {
    await build(`<iframe id=a ${srcdoc("")} width=200 height=100></iframe>`);
    const w = $("a").contentWindow;
    const list = w.matchMedia("(width: 200px)");
    $("a").remove();
    return `${view(w)} ${w.visualViewport?.width} ${list.matches}`;
  });
  await run("no box: content-visibility", async () => {
    await build(`<div style="content-visibility: hidden"><iframe id=a ${srcdoc("")} width=200 height=100></iframe></div>`);
    return all($("a").contentWindow);
  });
  await run("navigation: the next document", async () => {
    await build(`<iframe id=a ${srcdoc("")} width=200 height=100></iframe>`);
    const log = [];
    window.report = (w) => {
      log.push(`script ${view(w)}`);
      listen(w, log);
    };
    const loaded = new Promise((resolve) => $("a").addEventListener("load", resolve, { once: true }));
    $("a").srcdoc = `${head}<script>parent.report(window)<\/script>`;
    await loaded;
    await frames();
    return log.join(", ");
  });
  await run("navigation: a document that a script opens", async () => {
    await build(`<iframe id=a ${srcdoc("")} width=200 height=100></iframe>`);
    const w = $("a").contentWindow;
    w.document.open();
    w.document.write(head);
    w.document.close();
    return all(w);
  });

  // The zoom of the element, which its frame takes over as a scale of the display.
  const zoomed = (w) => {
    const p = w.document.getElementById("p");
    return `${all(w)} ${w.devicePixelRatio / devicePixelRatio} ${p.getBoundingClientRect().width},${p.offsetWidth},` +
      `${w.getComputedStyle(p).width} ${p.currentCSSZoom}`;
  };
  await run("zoom: of the element", async () => {
    await build(`<iframe id=a ${srcdoc(body)} width=200 height=100 style="zoom: 2"></iframe>`);
    const w = $("a").contentWindow;
    const matches = ["(width: 200px)", "(resolution: 2dppx)", "(-webkit-device-pixel-ratio: 2)", "(device-width: 0px)"]
      .map((query) => w.matchMedia(query).matches).join(" ");
    return `${zoomed(w)} ${matches} ${w.screen.width === screen.width} ${w.outerWidth === outerWidth}`;
  });
  await run("zoom: around the element", async () => {
    await build(`<div style="zoom: 1.5"><iframe id=a ${srcdoc(body)} width=101 height=100></iframe></div>`);
    return zoomed($("a").contentWindow);
  });
  await run("zoom: less than 1", async () => {
    await build(`<iframe id=a ${srcdoc(body)} width=201 height=100 style="zoom: .5"></iframe>`);
    return zoomed($("a").contentWindow);
  });
  await run("zoom: frames in frames", async () => {
    const inner = `<iframe id=b srcdoc="<!DOCTYPE html><style>body { margin: 0 }</style><p id=p style='margin: 0; width: 50vw'>" ` +
      'width=80 height=40 style="zoom: 1.5"></iframe>';
    await build(`<iframe id=a ${srcdoc(inner)} width=200 height=100 style="zoom: 2"></iframe>`);
    return zoomed($("a").contentWindow.document.getElementById("b").contentWindow);
  });
  // Chrome has had the element's style by the time of the read, though a script has changed another one since.
  await run("zoom: first read after another change", async () => {
    const change = () => (work.style.color = work.style.color ? "" : "red");
    await build(`<iframe id=a ${srcdoc(body)} width=200 height=100 style="zoom: 2"></iframe><iframe id=b ${srcdoc(body)} width=200 height=100 style="zoom: 2"></iframe>`);
    change();
    const results = [view($("a").contentWindow), $("b").contentWindow.devicePixelRatio / devicePixelRatio];
    const blank = document.createElement("iframe");
    blank.style.cssText = "zoom: 2; width: 200px; height: 100px";
    work.append(blank);
    await frames();
    change();
    results.push(view(blank.contentWindow));
    const loaded = new Promise((resolve) => $("a").addEventListener("load", resolve, { once: true }));
    $("a").style.zoom = 0.5;
    $("a").srcdoc = head;
    await loaded;
    change();
    results.push(view($("a").contentWindow));
    return results.join(" ");
  });
  await run("zoom: later, and back", async () => {
    await build(`<iframe id=a ${srcdoc(body)} width=200 height=100></iframe>`);
    const w = $("a").contentWindow;
    const log = [];
    listen(w, log, "(resolution: 2dppx)");
    w.matchMedia("(width: 200px)").addEventListener("change", (e) => log.push(`width ${e.matches}`));
    const results = [zoomed(w)];
    $("a").style.zoom = 2;
    results.push(w.devicePixelRatio / devicePixelRatio, zoomed(w));
    await frames();
    $("a").style.zoom = "";
    results.push(zoomed(w));
    await frames();
    return `${results.join(" ")}|${log.join(", ")}`;
  });
  await run("zoom: with a size that makes up for it", async () => {
    await build(`<iframe id=a ${srcdoc(body)} width=200 height=100></iframe>`);
    const w = $("a").contentWindow;
    const log = [];
    listen(w, log, "(width: 100px)");
    $("a").style.cssText = "zoom: 2; width: 100px; height: 50px";
    await frames();
    return `${zoomed(w)}|${log.join(", ")}`;
  });
  await run("zoom: without a box", async () => {
    await build(`<iframe id=a ${srcdoc(body)} width=200 height=100 style="zoom: 2; display: none"></iframe>`);
    const w = $("a").contentWindow;
    const results = [w.devicePixelRatio / devicePixelRatio];
    $("a").style.display = "";
    results.push(w.devicePixelRatio / devicePixelRatio, zoomed(w));
    $("a").style.display = "none";
    results.push(w.devicePixelRatio / devicePixelRatio, w.innerWidth);
    return results.join(" ");
  });
  await run("zoom: a navigation", async () => {
    await build(`<iframe id=a ${srcdoc(body)} width=200 height=100 style="zoom: 2"></iframe>`);
    const loaded = new Promise((resolve) => $("a").addEventListener("load", resolve, { once: true }));
    window.firstRead = undefined;
    $("a").srcdoc = `${head}<script>parent.firstRead = [devicePixelRatio, innerWidth].join()</script>`;
    await loaded;
    return `${window.firstRead} ${all($("a").contentWindow)}`;
  });
  // An SVG document can refuse another zoom than the one that its frame has. If the element has no box yet when the
  // document comes, that is the zoom of the page, so no case has another one from the start.
  const fixed = (name, steps) =>
    run(`zoom: an SVG document with zoomAndPan, ${name}`, async () => {
      await build(`<iframe id=a src="/fixed-zoom-svg" width=200 height=100></iframe>`);
      const w = $("a").contentWindow;
      // The first size by a new zoom hangs on the platform, unless something has laid out before.
      const read = () => [w.devicePixelRatio / devicePixelRatio, $("a").offsetWidth && view(w)].join(" ");
      const results = [read()];
      for (const step of steps) {
        step($("a"), w.document.documentElement);
        results.push(read());
        await frames();
        results.push(read());
      }
      return results.join(", ");
    });
  await fixed("disable", [(a) => (a.style.zoom = 2)]);
  for (const value of ["magnify", "magnify2", "", "none", null]) {
    await fixed(`${value === null ? "taken away" : `"${value}"`}`, [
      (a, root) => (value === null ? root.removeAttribute("zoomAndPan") : root.setAttribute("zoomAndPan", value)),
      (a) => (a.style.zoom = 2),
    ]);
  }
  for (const [name, start] of [["the first document", "/held/svg/zoom"], ["the next document", "/empty"]]) {
    await run(`zoom: an SVG document with zoomAndPan, disable in ${name}, once the element has a box`, async () => {
      work.innerHTML = `<iframe id=a src="${start}" width=200 height=100 style="zoom: 2"></iframe>`;
      await frames();
      const loaded = new Promise((resolve) => $("a").addEventListener("load", resolve, { once: true }));
      if (start === "/empty") $("a").src = "/fixed-zoom-svg";
      fetch("/release/zoom");
      await loaded;
      const w = $("a").contentWindow;
      const read = () => `${w.devicePixelRatio / devicePixelRatio} ${view(w)}`;
      const results = [read()];
      await frames();
      results.push(read());
      $("a").style.zoom = 3;
      await frames();
      return results.concat(read()).join(", ");
    });
  }
  await fixed("disable after a zoom", [
    (a, root) => root.setAttribute("zoomAndPan", "magnify"),
    (a) => (a.style.zoom = 3),
    (a, root) => (root.setAttribute("zoomAndPan", "disable"), (a.style.zoom = 1)),
  ]);
  await run("zoom: hits", async () => {
    await build(`<iframe id=a ${srcdoc("<div id=p style='position: absolute; left: 50px; top: 20px; width: 50px; height: 20px'></div>")} width=200 height=100 style="zoom: 2"></iframe>`);
    const { document: inner } = $("a").contentWindow;
    return [[49, 30], [50, 30], [99, 30], [100, 30]].map(([x, y]) => inner.elementFromPoint(x, y).id || "-").join(" ");
  });

  // `resize`.
  const resized = (name, change, query) =>
    run(`resize: ${name}`, async () => {
      await build(`<iframe id=a ${srcdoc(body)} width=200 height=100></iframe>`);
      const a = $("a");
      const log = [];
      listen(a.contentWindow, log, query);
      await change(a, a.contentWindow, log);
      await frames();
      return log.join(", ");
    });
  await resized("the width", (a) => (a.width = 150));
  await resized("the height", (a) => (a.height = 50));
  await resized("both", (a) => ((a.width = 150), (a.height = 50)));
  await resized("nothing", () => {});
  await resized("there and back", (a) => ((a.width = 150), (a.width = 200)));
  await resized("there and back with a layout", (a) => ((a.width = 150), a.offsetWidth, (a.width = 200), a.offsetWidth));
  await resized("there and back with a read in the frame", (a, w) => ((a.width = 150), w.innerWidth, (a.width = 200)));
  await resized("less than a pixel", (a) => (a.style.width = "199.5px"));
  await resized("border and padding", (a) => (a.style.cssText = "border: 9px solid; padding: 3px"));
  await resized("two frames", async (a, w, log) => {
    a.width = 150;
    await frame();
    log.push("next");
    a.width = 140;
  });
  await resized("moved in the page", (a) => (a.style.marginLeft = "50px"));
  await resized("the parent's content", (a) => ((a.style.width = "50%"), (a.parentNode.style.width = "300px")));
  await resized("zoom", (a) => (a.style.zoom = 2));
  await resized("in an animation frame", async (a, w, log) => {
    await new Promise((resolve) => requestAnimationFrame(() => {
      log.push("frame");
      a.width = 150;
      w.requestAnimationFrame(() => log.push(`callback ${w.innerWidth}`));
      requestAnimationFrame(() => {
        log.push("next frame");
        resolve();
      });
    }));
  });
  await resized("a listener that changes it", (a, w) => {
    w.addEventListener("resize", () => {
      if (a.width === "150") a.width = "140";
    });
    a.width = 150;
  });
  await resized("media queries", (a) => (a.width = 150), "(width: 200px)");
  await resized("media queries that keep their value", (a) => (a.width = 150), "(width > 10px)");
  await resized("media queries read at once", (a, w, log) => {
    a.width = 150;
    log.push(w.matchMedia("(width: 150px)").matches);
  }, "(width: 200px)");
  await resized("media queries after a layout of clean styles", (a, w, log) => {
    const list = w.matchMedia("(width: 150px)");
    list.addEventListener("change", () => log.push("list"));
    a.width = 150;
    a.offsetWidth;
    log.push(list.matches);
    a.width = 200;
    a.offsetWidth;
    log.push(list.matches);
  }, "(width: 150px)");
  await resized("media queries there and back in one frame", (a) => ((a.width = 150), a.offsetWidth, (a.width = 200)), "(width: 200px)");
  // A list of media queries has its new answer with the size, or with the frame's next style if something in it waits for
  // one. A script that reads the answer before that takes the event.
  const answered = (name, act, html = "") =>
    run(`resize: a list of media queries, ${name}`, async () => {
      await build(`<iframe id=a ${srcdoc(html)} width=200 height=100></iframe>`);
      const a = $("a");
      const w = a.contentWindow;
      const log = [];
      const list = w.matchMedia("(width: 200px)");
      w.addEventListener("resize", () => log.push("resize"));
      list.addEventListener("change", (e) => log.push(`change ${e.matches}`));
      await frames();
      const value = act(a, w, list, log);
      if (value !== undefined) log.push(value);
      requestAnimationFrame(() => log.push("frame"));
      await frames();
      return log.join(", ");
    });
  const color = (w) => (w.document.body.style.color = "red");
  const colorOf = (w) => w.getComputedStyle(w.document.body).color;
  await answered("not read", (a) => void (a.width = 150));
  await answered("read", (a, w, list) => ((a.width = 150), list.matches));
  await answered("read after innerWidth", (a, w, list) => ((a.width = 150), w.innerWidth, list.matches));
  await answered("not read while a style waits", (a, w) => (color(w), void (a.width = 150)));
  await answered("read while a style waits", (a, w, list) => (color(w), (a.width = 150), list.matches));
  await answered("read while a later style waits", (a, w, list) => ((a.width = 150), color(w), list.matches));
  await answered("read after a style", (a, w, list) => (color(w), colorOf(w), (a.width = 150), list.matches));
  await answered("laid out while a style waits", (a, w) => (color(w), (a.width = 150), void a.offsetWidth));
  await answered("laid out while a style waits, read after it", (a, w, list) =>
    (color(w), (a.width = 150), a.offsetWidth, colorOf(w), list.matches));
  await answered("read while a new text waits", (a, w, list) => (w.document.body.append("a"), (a.width = 150), list.matches));
  await answered("read while a new sheet waits", (a, w, list) => {
    w.document.head.append(w.document.createElement("style"));
    w.document.head.lastChild.textContent = "p { color: red }";
    a.width = 150;
    return list.matches;
  });
  await answered("read after an attribute that no style asks for", (a, w, list) =>
    ((w.document.body.dataset.a = 1), (a.width = 150), list.matches));
  await answered("read after a new sheet around", (a, w, list) => {
    work.append(document.createElement("style"));
    work.lastChild.textContent = "p { color: red }";
    a.width = 150;
    return list.matches;
  });
  await answered("read by another list", (a, w) => ((a.width = 150), w.matchMedia("(width: 200px)").matches));
  await answered("read by another list while a style waits", (a, w) =>
    (color(w), (a.width = 150), w.matchMedia("(width: 200px)").matches));
  await answered("there and back", (a, w, list) => ((a.width = 150), list.matches, (a.width = 200), list.matches));
  await answered("two lists and two sizes", (a, w, list, log) => {
    const wide = w.matchMedia("(width > 120px)");
    wide.addEventListener("change", (e) => log.push(`wide ${e.matches}`));
    a.width = 150;
    log.push(list.matches, wide.matches);
    a.width = 100;
    return wide.matches;
  });
  for (const [name, sheet] of [["the width", "@media (width: 150px) { p { color: red } }"],
    ["the scheme", "@media (prefers-color-scheme: dark) { p { color: red } }"], ["viewport units", "p { margin-left: 1vw }"]]) {
    await answered(`read beside a sheet that asks for ${name}`, (a, w, list) => ((a.width = 150), list.matches),
      `<style>${sheet}</style><p>`);
  }
  await resized("a ResizeObserver", (a, w, log) => {
    let first = true;
    new w.ResizeObserver(([entry]) => {
      if (!first) log.push(`observer ${entry.contentRect.width}`);
      first = false;
    }).observe(w.document.documentElement);
    return frames().then(() => (a.width = 150));
  });
  // An animation sizes the element, which no script asks for. It ends in one step, so that no size hangs on the time.
  const step = [{ width: ["200px", "150px"] }, { duration: 100, easing: "steps(1)", fill: "forwards" }];
  await resized("an animation of the element", (a) => a.animate(...step).finished, "(width: 150px)");
  await resized("an animation of the element, moved on by a script", async (a) => {
    const animation = a.animate({ width: ["200px", "100px"] }, { duration: 100, fill: "forwards" });
    animation.pause();
    for (const time of [0, 50, 100]) {
      animation.currentTime = time;
      await frames();
    }
  }, "(width: 150px)");
  // Then the styles of the page are made in each frame, with the zoom among them, and not only what listeners ask for.
  await resized("zoom beside an animation", (a) => {
    a.parentNode.animate({ opacity: [0, 1] }, 100000);
    a.style.zoom = 2;
  }, "(width: 200px)");
  await resized("zoom beside an animation, with another size", (a) => {
    a.parentNode.animate({ opacity: [0, 1] }, 100000);
    a.style.cssText = "zoom: 2; width: 75px; height: 50px";
  }, "(width: 200px)");
  await resized("an animation of the element and a ResizeObserver", async (a, w, log) => {
    let first = true;
    new w.ResizeObserver(([entry]) => {
      if (!first) log.push(`observer ${entry.contentRect.width}`);
      first = false;
    }).observe(w.document.documentElement);
    await frames();
    await a.animate(...step).finished;
  });
  await run("resize: an animation of the element around another frame", async () => {
    await build(`<iframe id=a ${srcdoc("<style>iframe { width: 50vw; height: 20px; border: 0 }</style><iframe srcdoc=''></iframe>")} width=200 height=100></iframe>`);
    const inner = $("a").contentDocument.querySelector("iframe").contentWindow;
    const log = [];
    listen(inner, log, "(width: 75px)");
    await $("a").animate(...step).finished;
    await frames();
    return log.join(", ");
  });
  await run("resize: before the load", async () => {
    const log = [];
    window.report = (w) => {
      log.push(`script ${view(w)}`);
      listen(w, log);
      w.addEventListener("load", () => log.push(`load ${view(w)}`));
      $("a").width = 150;
      log.push(`changed ${view(w)}`);
    };
    await build(`<iframe id=a ${srcdoc("<script>parent.report(window)</script>")} width=200 height=100></iframe>`);
    return log.join(", ");
  });
  await run("resize: while the load event runs", async () => {
    const log = [];
    window.report = (w) => {
      listen(w, log);
      w.addEventListener("load", () => {
        $("a").width = 150;
        log.push(`load ${view(w)}`);
      });
    };
    await build(`<iframe id=a ${srcdoc("<script>parent.report(window)</script>")} width=200 height=100></iframe>`);
    return log.join(", ");
  });
  // A frame before the task that lays out the page fires `resize` for the first size, whose listener then has the page laid
  // out, so another one comes for the new size, in Chrome too.
  await run("resize: the initial empty document", () => untilLoadedInTime(async () => {
    const element = document.createElement("iframe");
    element.width = 200;
    work.append(element);
    const log = [];
    listen(element.contentWindow, log);
    log.push(view(element.contentWindow));
    element.width = 150;
    const isInTime = loadsBeforeNextFrame(element);
    await frames();
    return [log.join(", "), await isInTime];
  }));
  await run("resize: a child in a frame that changes", async () => {
    const inner = "<iframe id=b srcdoc='<!DOCTYPE html>' style='width: 50%; height: 40px; border: 0'></iframe>";
    await build(`<iframe id=a ${srcdoc(inner)} width=200 height=100></iframe>`);
    const log = [];
    const outer = $("a").contentWindow;
    listen(outer, log);
    const nested = outer.document.getElementById("b").contentWindow;
    nested.addEventListener("resize", () => log.push(`nested ${view(nested)}`));
    $("a").width = 100;
    await frames();
    return log.join(", ");
  });

  // Framesets, with the box of each `frameset` and `frame` in the order of the tree, in a frame of 400 by 300 pixels.
  const grids = (w) =>
    Array.from(w.document.querySelectorAll("frameset, frame"), (element) => {
      const rect = element.getBoundingClientRect();
      const inner = element.localName === "frame" ? `=${view(element.contentWindow)}` : "";
      return `${rect.width}x${rect.height}@${rect.left},${rect.top}${inner}`;
    }).join(" ");
  const framed = async (html) => {
    const element = document.createElement("iframe");
    element.style.cssText = "width: 400px; height: 300px; border: 0";
    const loaded = new Promise((resolve) => element.addEventListener("load", resolve, { once: true }));
    element.srcdoc = html;
    work.append(element);
    await loaded;
    await frames();
    return element.contentWindow;
  };
  const two = "<frame><frame>";
  for (const [attributes, content] of [
    ["", two], ['cols="25%,*"', two], ['rows="50,50%,*"', `${two}<frame>`], ['cols="100,100"', two], ['cols="*,2*,0*"', `${two}<frame>`],
    ['cols="600,600"', two], ['cols="50%,75%"', two], ['cols="25%,25%"', two], ['cols="33,33,33"', `${two}<frame>`],
    ['cols="300,50%,*"', `${two}<frame>`], ['cols="*,*" rows="100,*"', `${two}${two}`], ['cols="*,*" rows="*,*"', two],
    ['cols="*,*"', `${two}${two}`], ['cols=""', two], ['cols=","', two], ['cols="100,"', two], ['cols="abc,10px"', two],
    ['cols="1.5,*"', two], ['cols="0,*"', two], ['cols="*,*" border=0', two], ['cols="*,*" border=10', two],
    ['cols="*,*" border=abc', two], ['cols="*,*" frameborder=0', two], ['cols="*,*" frameborder=no border=10', two],
    ['cols="*,*" frameborder=1 border=1', two], ['cols="*,*" style="zoom: 2"', two], ['cols="*,*" style="display: none"', two],
    ['cols="*,*" style="width: 50px; height: 50px; margin: 5px; padding: 5px; border: 5px solid"', two],
    ['cols="*,*" style="writing-mode: vertical-rl; direction: rtl"', two],
    ['cols="*,*"', '<frame style="width: 10px; border: 5px solid; margin: 5px"><frame frameborder=0 noresize>'],
    ['cols="100,*"', '<frame><frameset rows="*,*"><frame><frame></frameset>'],
    ['cols="100,*" border=2', '<frame><frameset rows="*,*" border=20><frame><frame></frameset>'],
    ['cols="100,*" frameborder=0', '<frame><frameset rows="*,*" frameborder=1><frame><frame></frameset>'],
    ['cols="1. 5 %,*"', two], ['cols="99999999999,*"', two], ['cols="*,*" border=-3', two], ['cols="*,*" border=4px', two],
    ['cols="*,*" frameborder=abc', two],
  ]) {
    await run(`frameset: ${attributes} ${content}`, async () => grids(await framed(`<frameset ${attributes}>${content}</frameset>`)));
  }
  await run("frameset: changes", async () => {
    const w = await framed(`<frameset cols="*,*">${two}</frameset>`);
    const set = w.document.querySelector("frameset");
    const results = [grids(w)];
    for (const change of [
      () => (set.cols = "100,*"), () => (set.rows = "*,*"), () => set.setAttribute("border", 0), () => set.removeAttribute("border"),
      () => set.setAttribute("frameborder", "no"), () => set.firstChild.remove(), () => set.append(w.document.createElement("frame")),
      () => set.removeAttribute("cols"), () => (w.frameElement.style.width = "200px"),
    ]) {
      change();
      results.push(grids(w));
    }
    return results.join("|");
  });

  await run("frameset: changes of the one around", async () => {
    const w = await framed(`<frameset><frameset cols="*,*">${two}</frameset></frameset>`);
    const set = w.document.querySelector("frameset");
    const results = [grids(w)];
    for (const change of [
      () => set.setAttribute("border", 20), () => (w.frameElement.style.width = "300px"), () => set.setAttribute("frameborder", 0),
      () => set.setAttribute("frameborder", "x"), () => set.removeAttribute("frameborder"),
    ]) {
      change();
      results.push(grids(w));
    }
    return results.join("|");
  });

  // The first size that a frame gets, with a number after each of the page's frames. No listener reads a size, which
  // would lay the page out.
  const first = (name, build, later) =>
    run(`first size: ${name}`, () => untilLoadedInTime(async () => {
      const log = [];
      const tell = (w) => {
        w.addEventListener("resize", () => log.push("window"));
        w.visualViewport.addEventListener("resize", () => log.push("visual"));
        w.addEventListener("load", () => log.push("load"));
      };
      window.report = tell;
      const element = await build(tell);
      const isInTime = loadsBeforeNextFrame(work.lastChild);
      for (let i = 1; i < 5; i++) {
        await frame();
        if (!(await isInTime)) return [null, false];
        log.push(i);
        if (i === 2) later?.(element);
      }
      return [log.join(" "), true];
    }));
  const appended = (attributes, listen) => {
    const element = document.createElement(attributes.data ? "object" : "iframe");
    for (const [name, value] of Object.entries({ width: 200, height: 100, ...attributes })) {
      element.setAttribute(name, value);
    }
    work.append(element);
    listen?.(element.contentWindow);
    return element;
  };
  const reporting = `${head}<script>parent.report(window)</script>`;
  await first("no source", (tell) => appended({}, tell));
  await first("no source, read at once", (tell) => appended({}, (w) => (tell(w), w.innerWidth)));
  await first("no source, read before anyone listens", (tell) => appended({}, (w) => (w.innerWidth, tell(w))));
  await first("no source, laid out at once", (tell) => {
    const element = appended({}, tell);
    element.offsetWidth;
    return element;
  });
  await first("no source, and another size later", (tell) => appended({}, tell), (a) => (a.width = 150));
  await first("no source and no box", (tell) => appended({ style: "display: none" }, tell), (a) => (a.style.display = ""));
  await first("no source and no size", (tell) => appended({ style: "width: 0; height: 0; border: 0" }, tell),
    (a) => a.removeAttribute("style"));
  await first("about:blank", (tell) => appended({ src: "about:blank" }, tell));
  await first("a written document", () => {
    const element = appended({});
    element.contentDocument.open();
    element.contentDocument.write(reporting);
    element.contentDocument.close();
    return element;
  });
  await first("srcdoc", () => appended({ srcdoc: reporting }));
  await first("srcdoc without a box", () => appended({ srcdoc: reporting, style: "display: none" }), (a) => (a.style.display = ""));
  await first("srcdoc in a box that is laid out", () => {
    const element = appended({ srcdoc: reporting });
    element.offsetWidth;
    return element;
  });
  await first("srcdoc that reads at once", () =>
    appended({ srcdoc: `${head}<script>parent.report(window); innerWidth</script>` }));
  await first("srcdoc whose load event has the listener", (tell) => {
    const element = appended({ srcdoc: head });
    element.onload = () => tell(element.contentWindow);
  });
  // Chrome lays the page out in a task soon after an element without a source came.
  const message = () => new Promise((resolve) => {
    const { port1, port2 } = new MessageChannel();
    port1.onmessage = resolve;
    port2.postMessage(0);
  });
  await first("no source, hidden at once", (tell) => { appended({}, tell).style.display = "none"; });
  await first("no source, hidden in a later task", async (tell) => {
    const element = appended({}, tell);
    await message();
    element.style.display = "none";
  });
  await first("no source, from the callback of a frame", async (tell) => {
    await new Promise((resolve) => requestAnimationFrame(resolve));
    appended({}, tell);
  });
  await first("no source, and a listener from the first frame on", (tell) => {
    const w = appended({}).contentWindow;
    requestAnimationFrame(() => tell(w));
  });

  const asking = `${head}<style>@media (min-width: 1px) { p { color: red } }</style>`;
  for (const [name, build] of Object.entries({
    "from its script": () => appended({ srcdoc: `${asking}<script>parent.report(window)</script>` }),
    "from its load on": (tell) => {
      const element = appended({ srcdoc: asking });
      element.onload = () => tell(element.contentWindow);
    },
  })) {
    await first(`srcdoc with a media query, between two frames, and a listener ${name}`, async (tell) => {
      await message();
      await message();
      return build(tell);
    });
  }

  // Styles that go by a layout have the document laid out at the end of its parse, and those around it first.
  const sized = "<style>div { container-type: inline-size }</style><div><p>a</p></div>";
  for (const [name, html] of Object.entries({
    "a container": sized,
    "a container and a query": `${sized}<style>@container (min-width: 1px) { p { color: red } }</style>`,
    "a container after its first boxes": `<p>a</p><script>document.queryCommandSupported("bold")</script>${sized}`,
    "a container that hides what is in it": sized.replace("inline-size", "inline-size; content-visibility: hidden"),
    "a query without a container": "<style>@container (min-width: 1px) { p { color: red } }</style><p>a</p>",
    "a media query in if()": "<style>p { color: if(media(min-width: 150px): red; else: blue) }</style><p>a</p>",
    "an anchor": "<style>div { anchor-name: --a } p { position: absolute; left: anchor(--a right, 1px) }</style><div>a</div><p>a</p>",
  })) {
    await first(`srcdoc with ${name}, between two frames`, async () => {
      await message();
      await message();
      return appended({ srcdoc: `${head}${html}<script>parent.report(window)</script>` });
    });
    if (!html.includes("@container")) {
      // A Page has not looked for these before the listener comes, which is a Known Gap.
      continue;
    }
    await first(`srcdoc with ${name}, between two frames, and a listener from its load on`, async (tell) => {
      await message();
      await message();
      const element = appended({ srcdoc: head + html });
      element.onload = () => tell(element.contentWindow);
      return element;
    });
  }

  // What is in a button's container never waits for its size, and a container that comes with the load event is too late.
  await first("srcdoc with a button for a container, between two frames", async () => {
    await message();
    await message();
    return appended({ srcdoc: `${head}<button style="container-type: inline-size">a</button><script>parent.report(window)</script>` });
  });
  await first("srcdoc between two frames, and a container and a listener from load", async (tell) => {
    await message();
    await message();
    const element = appended({ srcdoc: `${head}<div><p>a</p></div>` });
    element.onload = () => {
      element.contentDocument.head.insertAdjacentHTML("beforeend", "<style>div { container-type: inline-size }</style>");
      tell(element.contentWindow);
    };
    return element;
  });

  // What the server is asked for when a document's styles go by the size of its frame, in each way that one gets there.
  // Chrome makes no style in a container for another size than the frame's, and none at all once a frame has given it one.
  const byWidth = (condition) => `p { background-image: url(/narrow-KEY.png) } ${condition} { p { background-image: url(/wide-KEY.png) } }`;
  const container = "div { container-type: inline-size }";
  const inFrame = (html) => `<iframe style="width: 90vw; border: 0" srcdoc="${html}"></iframe>`;
  const ways = [
    // After frames of the page, which have given the frame its size.
    async (element, show) => { work.append(element); await frames(3); show("srcdoc"); },
    async (element, show) => { element.srcdoc = head; work.append(element); await frames(3); show("srcdoc"); },
    async (element, show) => { work.append(element); await frames(3); show("src"); },
    // With the element.
    (element, show) => { show("srcdoc"); work.append(element); },
    (element, show) => { show("src"); work.append(element); },
    (element, show) => { work.append(element); show("write"); },
  ];
  let documents = 0;
  const askedFor = async (html, way) => {
    const key = `key${++documents}x`;
    const page = head + html.replaceAll("KEY", key);
    const element = document.createElement("iframe");
    element.style.cssText = "width: 200px; height: 100px; border: 0";
    way(element, (how) => {
      if (how === "srcdoc") element.srcdoc = page;
      if (how === "src") element.src = `/echo/${encodeURIComponent(page)}`;
      if (how === "write") {
        element.contentDocument.write(page);
        element.contentDocument.close();
      }
    });
    const asked = async () => (await fetch(`/asked/${key}`)).text();
    // The server answers once there is something to tell. Then what is not to come has the time to.
    await asked();
    await frames(5);
    return asked();
  };
  for (const [name, html] of Object.entries({
    "a container's background": `<style>${container} ${byWidth("@container (min-width: 150px)")}</style><div><p>a</p></div>`,
    "a container's ::before":
      `<style>${container} ${byWidth("@container (min-width: 150px)").replaceAll("p {", "p::before {").replaceAll("background-image", "content")}</style><div><p>a</p></div>`,
    "a container's font": `<style>@font-face { font-family: narrow; src: url(/narrow-KEY.woff) } @font-face { font-family: wide; src: url(/wide-KEY.woff) }
      ${container} p { font-family: narrow } @container (min-width: 150px) { p { font-family: wide } }</style><div><p>a</p></div>`,
    "a container in vw": `<style>div { container-type: inline-size; width: 90vw } ${byWidth("@container (min-width: 150px)")}</style><div><p>a</p></div>`,
    "a container in cqw": `<style>${container} ${byWidth("@container (min-width: 80px)")}</style><div><div style="width: 50cqw"><p>a</p></div></div>`,
    "a container of a height": `<style>div { container-type: size; height: 90vh } ${byWidth("@container (min-height: 80px)")}</style><div><p>a</p></div>`,
    "a narrow container": `<style>div { container-type: inline-size; width: 100px } ${byWidth("@container (min-width: 150px)")}</style><div><p>a</p></div>`,
    "a media query in if()": `<style>p { background-image: if(media(min-width: 150px): url(/wide-KEY.png); else: url(/narrow-KEY.png)) }</style><p>a</p>`,
    "a style that a script reads":
      `<style>${container} ${byWidth("@container (min-width: 150px)")}</style><div><p>a</p></div><script>getComputedStyle(document.querySelector("p")).color</script>`,
    "a width that a script reads":
      `<p style="width: 50vw">a</p><script>new Image().src = getComputedStyle(document.querySelector("p")).width === "100px" ? "/wide-KEY.png" : "/narrow-KEY.png"</script>`,
    "a container in a frame of the frame":
      inFrame(`<style>body { margin: 0 } ${container} ${byWidth("@container (min-width: 150px)")}</style><div><p>a</p></div>`),
    "a media query in a frame of the frame": inFrame(`<style>${byWidth("@media (min-width: 150px)")}</style><p>a</p>`),
  })) {
    await run(`asked for: ${name}`, async () => {
      work.textContent = "";
      // Three at a time, as a question that waits holds one of the six connections that there are to a server.
      const three = (from) => Promise.all(ways.slice(from, from + 3).map((way) => askedFor(html, way)));
      const asked = await three(0);
      if (!html.includes("if(media")) {
        asked.push(...await three(3));
      }
      return asked.join(" | ");
    });
  }

  // Transitions in a frame, which start from the size that it had in Chrome's last frame.
  const later = async (html, attributes = {}) => {
    const element = appended(attributes);
    await frames(3);
    element.srcdoc = head + html;
    return element;
  };
  const moving = "width: 50vw; transition: width 100s linear";
  const started = (w) =>
    w.document.getAnimations().map(({ effect }) => effect.getKeyframes().map(({ width, color }) => width ?? color).join(" to ")).join() || "none";
  const transitions = (name, style, act, html = "") =>
    run(`transition: ${name}`, async () => {
      await build(`<iframe id=a ${srcdoc(`${html}<p id=p style="${style}">`)} width=200 height=100></iframe>`);
      const w = $("a").contentWindow;
      // The first size of the document has started one.
      for (const animation of w.document.getAnimations()) animation.finish();
      await frames();
      const log = [];
      w.document.addEventListener("transitionrun", (e) => log.push(`run ${e.propertyName}`));
      await act($("a"), w, w.document.getElementById("p"), log);
      await frames();
      return [...log, started(w)].join(", ");
    });
  await transitions("a new size", moving, (a) => (a.width = 150));
  await transitions("a new size, with listeners", moving, (a, w, p, log) => (listen(w, log, "(width: 200px)"), (a.width = 150)));
  await transitions("a new size, whose style is read", moving, (a, w, p, log) =>
    ((a.width = 150), log.push(w.getComputedStyle(p).width, started(w))));
  await transitions("a new size, whose animations are read", moving, (a, w, p, log) => ((a.width = 150), log.push(started(w))));
  await transitions("a new size there and back", moving, (a) => ((a.width = 150), a.offsetWidth, (a.width = 200)));
  await transitions("a media query", "transition: color 100s linear", (a) => (a.width = 150),
    "<style>@media (width: 150px) { p { color: rgb(1, 2, 3) } }</style>");
  await transitions("a zoom", moving, (a) => (a.style.zoom = 2));
  await transitions("a zoom of a width", "width: 50px; transition: width 100s linear", (a) => (a.style.zoom = 2));
  await transitions("a zoom with a new size", moving, (a) => (a.style.cssText = "zoom: 2; width: 75px; height: 50px"));
  await transitions("an animation of the element", moving, (a) => a.animate(...step).finished);
  await transitions("a transition of the element", moving, async (a, w, p, log) => {
    listen(w, log, "(width: 150px)");
    a.style.cssText = "width: 200px; transition: width 100ms steps(1)";
    a.offsetWidth;
    a.style.width = "150px";
    a.offsetWidth;
    await a.getAnimations()[0].finished;
  });
  // The first transition that a document names. Nothing asks for a frame after the change before it.
  const wait = () => new Promise((resolve) => setTimeout(resolve, 100));
  const name = (p) => (p.style.transition = "width 100s linear");
  for (const [when, before, act] of [
    ["with no other change", () => {}, (a, w, p) => name(p)],
    ["a while after a new size", (a) => (a.width = 150), (a, w, p) => name(p)],
    ["a while after a new size, with another width", (a) => (a.width = 150),
      (a, w, p) => (p.style.cssText = "width: 10vw; transition: width 100s linear")],
    ["right after a new size", () => {}, (a, w, p) => ((a.width = 150), name(p))],
    ["right after a new size, whose style is read", () => {}, (a, w, p) => ((a.width = 150), w.getComputedStyle(p).width, name(p))],
    ["right before a new size", () => {}, (a, w, p) => (name(p), (a.width = 150))],
  ]) {
    await transitions(`the first one, ${when}`, "width: 50vw", async (a, w, p) => {
      await wait();
      before(a);
      await wait();
      act(a, w, p);
    });
  }
  for (const [name, attributes, html, after] of [
    ["a new document", {}, "", () => {}],
    ["a new document in a box that is laid out", {}, "", (element) => element.offsetWidth],
    ["a new document with a media query", {}, "<style>@media (min-width: 1px) { p { color: red } }</style>", () => {}],
    ["a new document whose element gets a box later", { style: "display: none" }, "", async (element) => {
      await frames();
      element.style.display = "";
    }],
  ]) {
    await run(`transition: ${name}`, () => untilLoadedInTime(async () => {
      await message();
      await message();
      const element = appended({ srcdoc: `${head}${html}<p style="${moving}">`, ...attributes });
      const isInTime = loadsBeforeNextFrame(element);
      await after(element);
      await frames(5);
      return [started(element.contentWindow), await isInTime];
    }));
  }

  // One that comes after a frame of the page has its size from the start, and one that waits for a layout has it with that.
  for (const [name, html, act] of [
    ["a later document", `<p style="${moving}">`, later],
    ["a later document with a sheet", `<style>p { ${moving} }</style><p>`, later],
    ["a second document", `<p style="${moving}">`, (page) => later(page, { srcdoc: head })],
    ["a later document whose style is read at once",
      `<p style="${moving}"><script>getComputedStyle(document.querySelector("p")).width</script>`, later],
    ["a later document in a box that is laid out", `<p style="${moving}">`, async (page) => {
      const element = appended({});
      await frames(3);
      element.offsetWidth;
      element.srcdoc = head + page;
      return element;
    }],
  ]) {
    await run(`transition: ${name}`, async () => {
      const element = await act(html);
      await new Promise((resolve) => { element.onload = resolve; });
      await frames(5);
      return started(element.contentWindow);
    });
  }
  for (const [name, html] of Object.entries({
    "in a container": `<div style="container-type: inline-size"><p style="width: 50cqw; transition: width 100s linear"></div>`,
    "beside a container": `<p style="${moving}"></p><div style="container-type: inline-size"><p></p></div>`,
  })) {
    await run(`transition: a new document, ${name}`, () => untilLoadedInTime(async () => {
      await message();
      await message();
      const element = appended({ srcdoc: head + html });
      const isInTime = loadsBeforeNextFrame(element);
      await frames(5);
      return [started(element.contentWindow), await isInTime];
    }));
  }

  // The end of the parse decides, after `DOMContentLoaded`.
  const adding = "const style = document.createElement('style'); style.textContent = '@media (min-width: 1px) { p { color: red } }'; document.head.append(style)";
  for (const [name, script] of Object.entries({
    DOMContentLoaded: `document.addEventListener("DOMContentLoaded", () => { ${adding}; parent.report(window); })`,
    load: `addEventListener("load", () => { ${adding}; parent.report(window); })`,
  })) {
    await first(`srcdoc between two frames, and a media query and a listener from ${name}`, async () => {
      await message();
      await message();
      return appended({ srcdoc: `${head}<script>${script}</script>` });
    });
  }

  // The window of the initial empty document is that of the first document of its origin too, with its listeners.
  let attempts = 0;
  for (const [name, attributes] of Object.entries({
    "a document": { src: "/empty" }, "a srcdoc document": { srcdoc: head }, "a document that waits": {},
  })) {
    const waits = name.endsWith("waits");
    await run(`resize: listeners from before ${name}`, () => untilLoadedInTime(async () => {
      const id = `listeners-${++attempts}`;
      const element = appended(waits ? { src: `/held/document/${id}` } : attributes);
      const w = element.contentWindow;
      const log = [];
      w.mark = 1;
      w.addEventListener("resize", () => log.push(`window ${view(w)}`));
      w.visualViewport.addEventListener("resize", () => log.push(`visual ${w.visualViewport.width}`));
      const loaded = new Promise((resolve) => element.addEventListener("load", resolve, { once: true }));
      if (waits) {
        window.report = () => log.push("script");
        await frames();
        log.push("released");
        fetch(`/release/${id}`);
      }
      await loaded;
      await frames();
      log.push(`loaded ${w.mark}`);
      element.width = 150;
      await frames();
      // A document that is late has its size without the event.
      return [log.join(", "), log[0].startsWith("window")];
    }));
  }

  // The same with a load that waits, which the server ends once it is asked to.
  let held = 0;
  const hold = (name, build, change) =>
    run(`first size while a load waits: ${name}`, async () => {
      const log = [];
      const reported = new Promise((resolve) => (window.report = (w) => {
        w.addEventListener("resize", () => log.push("window"));
        w.visualViewport.addEventListener("resize", () => log.push("visual"));
        w.addEventListener("load", () => log.push("load"));
        resolve();
      }));
      const id = ++held;
      const element = appended(build(id));
      const loaded = new Promise((resolve) => element.addEventListener("load", resolve, { once: true }));
      if (element.srcdoc) await reported;
      for (let i = 1; i < 9; i++) {
        await frame();
        log.push(i);
        if (i === 2 && change) element.width = 150;
        if (i === 5) {
          fetch(`/release/${id}`);
          await loaded;
        }
      }
      return log.join(" ");
    });
  for (const [change, words] of [[false, ""], [true, ", and another size"]]) {
    await hold(`the document${words}`, (id) => ({ src: `/held/document/${id}` }), change);
    await hold(`an async script${words}`, (id) => ({ srcdoc: `${reporting}<script async src="/held/script/${id}"></script>` }), change);
    await hold(`an async script and a media query${words}`, (id) =>
      ({ srcdoc: `${asking}<script>parent.report(window)</script><script async src="/held/script/${id}"></script>` }), change);
    await hold(`a script${words}`, (id) => ({ srcdoc: `${reporting}<script src="/held/script/${id}"></script>` }), change);
    await hold(`a style sheet${words}`, (id) => ({ srcdoc: `${reporting}<link rel=stylesheet href="/held/style/${id}">` }), change);
  }

  // The page hears of the load event, listens and gives the element another box. Frames have passed by then, which gave
  // the document its first size, or found its element without a box.
  for (const [name, attributes, change] of [
    ["a box", { style: "display: none" }, (element) => (element.style.display = "")],
    ["another size", {}, (element) => (element.width = 150)],
  ]) {
    await run(`first size while a load waits: ${name} from the load event`, async () => {
      const id = ++held;
      const log = [];
      const element = appended({ srcdoc: `${head}<script async src="/held/script/${id}"></script>`, ...attributes });
      const loaded = new Promise((resolve) => (element.onload = () => {
        const w = element.contentWindow;
        w.addEventListener("resize", () => log.push("window"));
        w.visualViewport.addEventListener("resize", () => log.push("visual"));
        change(element);
        resolve();
      }));
      await frames(5);
      fetch(`/release/${id}`);
      await loaded;
      for (let i = 1; i < 4; i++) {
        await frame();
        log.push(i);
      }
      return log.join(" ");
    });
  }

  // What goes by the viewport without a layout: the images, the preloads and the style sheet of "/images" that a frame of
  // that document asks for. `fill` starts it, in an element that may be there already. A preload holds no `load` back, so
  // `count` says how many files to wait for.
  const asksFor = (name, attributes, count, fill) =>
    run(`requests: ${name}`, async () => {
      const element = await fill(() => appended(attributes));
      do await frame();
      while (element.contentDocument.URL === "about:blank" || element.contentDocument.readyState !== "complete");
      let entries;
      const end = performance.now() + 6000;
      do {
        await frames();
        entries = element.contentWindow.performance.getEntriesByType("resource");
      } while (entries.length < count && performance.now() < end);
      const files = entries.map((entry) => entry.name.split("/").at(-1) +
        (entry.initiatorType === "link" && entry.name.endsWith(".css") ? ` ${entry.renderBlockingStatus}` : ""));
      const shown = Array.from(element.contentDocument.images, (image) => image.currentSrc.split("/").at(-1));
      return `${files.sort().join(", ")} | ${shown.join(", ")}`;
    });
  const images = await (await fetch("/images")).text();
  const write = (element) => {
    element.contentDocument.open();
    element.contentDocument.write(images);
    element.contentDocument.close();
    return element;
  };
  for (const [name, attributes, count] of [["", {}, 5], [", zoomed", { style: "zoom: 4" }, 5], [", narrow", { width: 100 }, 4]]) {
    await asksFor(`a document that comes after frames${name}`, { src: `/held/images/${++held}`, ...attributes }, count, async (append) => {
      const element = append();
      await frames();
      fetch(`/release/${held}`);
      return element;
    });
    await asksFor(`a document written after frames${name}`, attributes, count, async (append) => {
      const element = append();
      await frames();
      return write(element);
    });
  }
  await asksFor("a document written after another size and frames", {}, 4, async (append) => {
    const element = append();
    await frames();
    element.width = 100;
    await frames();
    return write(element);
  });
  // The load event is followed by a layout.
  await asksFor("an image after the load event", { srcdoc: head }, 1, async (append) => {
    await message();
    await message();
    const element = append();
    await new Promise((resolve) => element.addEventListener("load", resolve, { once: true }));
    await message();
    const image = element.contentDocument.createElement("img");
    image.srcset = "/img-100.png 100w, /img-300.png 300w, /img-2000.png 2000w";
    element.contentDocument.body.append(image);
    return element;
  });
  // The layout comes after the callbacks of the same frame, and the document later.
  await asksFor("a srcdoc document of an animation frame", { srcdoc: images }, 5, async (append) => {
    await new Promise((resolve) => requestAnimationFrame(resolve));
    return append();
  });

  // What a point in an SVG document hits, by the frame's size and zoom.
  for (const [tag, attribute] of [["object", "data"], ["embed", "src"], ["iframe", "src"]]) {
    await run(`hits: ${tag} with an svg document, by its size and its zoom`, async () => {
      const element = document.createElement(tag);
      for (const [name, value] of Object.entries({ width: 200, height: 120, [attribute]: "/shapes-svg" })) element.setAttribute(name, value);
      const loaded = new Promise((resolve) => element.addEventListener("load", resolve, { once: true }));
      work.append(element);
      await loaded;
      const hits = (scale) =>
        [[9, 20], [11, 20], [29, 20], [31, 20], [49, 30], [51, 30]]
          .map(([x, y]) => element.getSVGDocument().elementFromPoint(scale * x, scale * y)?.id).join(" ");
      const results = [hits(2)];
      element.width = 100;
      element.height = 60;
      results.push(hits(1));
      element.style.zoom = 2;
      element.offsetWidth;
      results.push(hits(1));
      return results.join(", ");
    });
  }

  // Styles that go by the viewport.
  // Before an SVG document says which size it wants, its element's box has the usual one, which the styles forget again.
  for (const [tag, attribute] of [["object", "data"], ["embed", "src"]]) {
    await run(`units: ${tag} with an svg document that wants no size`, async () => {
      const element = document.createElement(tag);
      element.setAttribute(attribute, "/no-size-svg");
      const loaded = new Promise((resolve) => element.addEventListener("load", resolve, { once: true }));
      work.append(element);
      await loaded;
      const w = element.getSVGDocument().defaultView;
      const log = [];
      const read = () => {
        const { fill, strokeWidth } = w.getComputedStyle(w.document.querySelector("rect"));
        log.push(`${fill} ${strokeWidth} ${view(w)}`);
      };
      read();
      await frames();
      read();
      return log.join(", ");
    });
  }
  // That box has had a layout here, and the size that the document wants comes before its load event, without `resize`, only
  // if its styles go by the viewport.
  for (const [tag, attribute] of [["object", "data"], ["embed", "src"]]) {
    for (const [name, source] of [["no size", "/no-size-svg"], ["a size", "/sized-svg"]]) {
      await run(`resize: ${tag}, laid out, with an svg document that wants ${name}`, async () => {
        const element = document.createElement(tag);
        element.setAttribute(attribute, source);
        const loaded = new Promise((resolve) => element.addEventListener("load", resolve, { once: true }));
        work.append(element);
        element.offsetWidth;
        await loaded;
        const w = element.getSVGDocument().defaultView;
        const log = [];
        w.addEventListener("resize", () => log.push(`resize ${view(w)}`));
        await frames();
        log.push(view(w));
        return log.join(", ");
      });
    }
  }
  await run("units: after a change", async () => {
    const units = ["vw", "vh", "vi", "vb", "vmin", "vmax", "svw", "lvh", "dvw", "cqw"];
    await build(`<iframe id=a ${srcdoc(units.map((unit) => `<p style='width: 10${unit}'>`).join(""))} width=200 height=100></iframe>`);
    const w = $("a").contentWindow;
    const read = () => Array.from(w.document.querySelectorAll("p"), (p) => parseFloat(w.getComputedStyle(p).width)).join(" ");
    const before = read();
    $("a").width = 300;
    $("a").height = 60;
    return `${before}|${read()}`;
  });
  // Blink lays out the parent first only where media queries or registered properties go by the viewport.
  await run("units: a style that needs no layout", async () => {
    await build(`<iframe id=a ${srcdoc("<p id=p style='letter-spacing: 10vw'>")} width=200 height=100></iframe>`);
    const w = $("a").contentWindow;
    const read = () => w.getComputedStyle(w.document.getElementById("p")).letterSpacing;
    const results = [read()];
    $("a").width = 100;
    results.push(read(), w.innerWidth, read());
    return results.join(" ");
  });
  // What has come since the last style counts there too.
  const pending = (name, change) =>
    run(`units: ${name}`, async () => {
      await build(`<iframe id=a ${srcdoc("<p id=p style='letter-spacing: 10vw'>")} width=200 height=100></iframe>`);
      const w = $("a").contentWindow;
      const read = () => w.getComputedStyle(w.document.getElementById("p")).letterSpacing;
      const results = [read()];
      change(w.document, w);
      $("a").width = 100;
      results.push(read(), w.innerWidth, read());
      return results.join(" ");
    });
  const media = "@media (width: 100px) { p { color: red } }";
  const shadow = (inner) => inner.createElement("div").attachShadow({ mode: "open" });
  await pending("a new rule that needs no layout", (inner) => (inner.head.appendChild(inner.createElement("style")).textContent = "p { color: red }"));
  await pending("a new media rule", (inner) => (inner.head.appendChild(inner.createElement("style")).textContent = media));
  await pending("a new media rule in a shadow tree", (inner) => {
    const root = shadow(inner);
    root.innerHTML = `<style>${media}</style>`;
    inner.body.append(root.host);
  });
  await pending("a new media rule in an adopted sheet of a shadow tree", (inner, w) => {
    const root = shadow(inner);
    const sheet = new w.CSSStyleSheet();
    sheet.replaceSync(media);
    root.adoptedStyleSheets = [sheet];
    inner.body.append(root.host);
  });
  await pending("a new media rule in a shadow tree that has left", (inner) => {
    const root = shadow(inner);
    inner.body.append(root.host);
    root.innerHTML = `<style>${media}</style>`;
    root.host.remove();
  });
  for (const [name, value] of [["a registered property that goes by the viewport", "10vw"], ["a registered property", "10px"]]) {
    await pending(`a new rule of ${name}`, (inner) => (inner.head.appendChild(inner.createElement("style")).textContent =
      `@property --x { syntax: "<length>"; inherits: false; initial-value: ${value} }`));
  }
  await run("units: percentages and media rules", async () => {
    await build(`<iframe id=a ${srcdoc(`${body}<div id=d style='width: 50%; height: 50%'>`)} width=200 height=100></iframe>`);
    const w = $("a").contentWindow;
    const read = () => ["p", "q", "d"].map((id) => w.document.getElementById(id).getBoundingClientRect().width).join(" ");
    const before = read();
    $("a").width = 120;
    return `${before}|${read()}|${w.getComputedStyle(w.document.getElementById("q")).color}`;
  });

  // Who may ask for the size of its document. The frames keep their sizes, as no style here lets them change.
  const ask = (w) => {
    try {
      return String(w.requestResize());
    } catch (e) {
      return `${e.name} ${e instanceof w.DOMException}: ${e.message}`;
    }
  };
  const permit = (content) => `<meta name=responsive-embedded-sizing content="${content}">`;
  await run("requestResize: the page", () => ask(window));
  await run("requestResize: a frame", async () => {
    await build(`<iframe id=a ${srcdoc("")}></iframe>`);
    return ask($("a").contentWindow);
  });
  const askAll = async (elements) => {
    await build(elements.join(""));
    return Array.from(work.querySelectorAll("iframe, object"), (element) => ask(element.contentWindow).split(" ")[0]).join(" ");
  };
  await run("requestResize: by the origins that a meta element allows", () =>
    askAll(["allow-origins=*", "allow-origins='self'", "allow-origins='none'", "allow-origins=", "",
      "allow-origins", "allow-origins=http:", "allow-origins=https:", `allow-origins=${location.origin}`,
      "allow-origins=http://127.0.0.1:*", "allow-origins=http://127.0.0.1:1", "allow-origins=http://other.test",
      "allow-origins=http://other.test 'self'", "Allow-Origins=*", " allow-origins=*", "allow-origins= *",
    ].map((content) => `<iframe ${srcdoc(permit(content))}></iframe>`)));
  await run("requestResize: by where and when the meta element comes", () => {
    const later = (after = "") => `const meta = document.createElement("meta"); meta.name = "responsive-embedded-sizing";
      document.head.append(meta); meta.content = "allow-origins=*"; ${after}`;
    return askAll([permit("allow-origins=*") + "<body>", "<body>" + permit("allow-origins=*"), "text" + permit("allow-origins=*"),
      permit("allow-origins=*").replace("responsive", "RESPONSIVE"), "<meta name=responsive-embedded-sizing>",
      `<script>${later()}</script>`, `<script>${later("meta.remove()")}</script>`, `<script>${later("meta.content = ''")}</script>`,
      `<body><script>${later()}</script>`, `<script>onload = () => { ${later()} }</script>`,
      permit("allow-origins=*") + permit("allow-origins='none'"),
    ].map((html) => `<iframe ${srcdoc(html)}></iframe>`));
  });
  await run("requestResize: other frames", () => {
    const page = `/echo/${encodeURIComponent(permit("allow-origins=*"))}`;
    return askAll([`<iframe src="${page}"></iframe>`, `<object data="${page}" type="text/html"></object>`,
      '<iframe src="/svg"></iframe>', "<iframe></iframe>"]);
  });
  await run("requestResize: an opaque origin", async () => {
    const said = [];
    const listener = (event) => said.push(event.data);
    addEventListener("message", listener);
    for (const origins of ["*", "'self'"]) {
      await build(`<iframe sandbox="allow-scripts" ${srcdoc(permit(`allow-origins=${origins}`) +
        `<script>let r = "none"; try { requestResize() } catch (e) { r = e.name } parent.postMessage(r, "*")</script>`)}></iframe>`);
    }
    removeEventListener("message", listener);
    return said.join(" ");
  });

  work.textContent = "";
  return JSON.stringify(cases);
})()
