// Lazy images, frames and videos in a Page that a Session opened at an empty page, which tests/test_page_lazy_loading.py runs
// and compares with what Chrome 157 gave for the same script on the same page, in tests/data/lazy_loading_cases.json.
// Its value is a promise of the results as JSON, by the cases' names: what loads of the elements that each case adds.
// What waits is fixed to the window's edges, so that nothing overflows and no scrollbar takes room, but in boxes that
// scroll without one. The frames of the last cases show tests/lazy_loading_frame.html.

(async () => {
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const sleep = (delay) => new Promise((resolve) => setTimeout(resolve, delay));
  // The names of the elements that have loaded since the case began, but an initial about:blank.
  const loaded = new Set();
  let images = 0;
  const image = (width = 1, height = 1) =>
    `data:image/svg+xml,<svg xmlns="http://www.w3.org/2000/svg" width="${width}" height="${height}" id="i${++images}"/>`;
  // A video tells nothing of its poster's load, but has the poster's size from then on, 37 by 10 pixels here, which a
  // look between two frames finds.
  const poster = () => image(37, 10);
  const videos = new Map();
  const lookAtVideos = () => {
    for (const [e, name] of videos) {
      const { width, height } = e.style;
      Object.assign(e.style, { width: "auto", height: "auto" });
      if (e.offsetWidth === 37) loaded.add(name);
      Object.assign(e.style, { width, height });
    }
  };
  const has = (window, name) => {
    try {
      return decodeURIComponent(window.location.hash) === `#${name}`;
    } catch {
      return true;
    }
  };
  // Elements load in the order of their requests at most, so once some that were added later have loaded and nothing
  // else has meanwhile, the rest waits.
  const sentinels = async () => {
    const all = [Object.assign(new Image(), { src: image() })];
    for (let i = 0; i < 6; ++i) all.push(Object.assign(document.createElement("iframe"), { src: "/frame" }));
    await Promise.all(
      all.map((e) => {
        const loads = new Promise((resolve) => (e.onload = resolve));
        document.body.append(e);
        return loads;
      }),
    );
    for (const e of all) e.remove();
  };
  const settled = async () => {
    let before;
    do {
      before = loaded.size;
      for (let i = 0; i < 3; ++i) await frame();
      await sentinels();
      await sleep(50);
      lookAtVideos();
    } while (loaded.size !== before);
  };
  // A lazy img, iframe or video that tells its load by `name`.
  const lazy = (kind, name, style = "", parent = document.body, attributes = { loading: "lazy" }) => {
    const e = parent.ownerDocument.createElement(kind);
    for (const [key, value] of Object.entries(attributes)) e.setAttribute(key, value);
    e.style.cssText = `border: 0; width: 10px; height: 10px; ${style}`;
    if (kind === "video") {
      e.poster = poster();
      videos.set(e, name);
      parent.append(e);
      return e;
    }
    e.onload = () => {
      if (kind === "img" || has(e.contentWindow, name)) loaded.add(name);
    };
    e.src = kind === "img" ? image() : `/frame#${name}`;
    parent.append(e);
    return e;
  };
  const box = (style, parent = document.body) => {
    const e = parent.ownerDocument.createElement("div");
    e.style.cssText = style;
    parent.append(e);
    return e;
  };
  const names = () => [...loaded].sort();
  const results = {};
  const run = async (name, body) => {
    loaded.clear();
    videos.clear();
    results[name] = await body();
    document.body.replaceChildren();
  };

  // On each side of the window, the distances at which elements load, of those at and just below every margin that
  // Chrome has for some connection, and half of it.
  const margins = [625, 1250, 1500, 2500, 3000, 3500, 4000, 6000, 8000];
  const distances = [0, ...margins.flatMap((margin) => [margin - 1, margin])];
  const sides = {
    below: (d) => `left: 0; bottom: ${-d - 10}px`,
    above: (d) => `left: 0; top: ${-d - 10}px`,
    right: (d) => `top: 0; right: ${-d - 10}px`,
    left: (d) => `top: 0; left: ${-d - 10}px`,
  };
  for (const kind of ["img", "iframe", "video"]) {
    for (const [side, style] of Object.entries(sides)) {
      await run(`${kind} ${side}`, async () => {
        for (const d of distances) lazy(kind, `${d}`, `position: fixed; ${style(d)}`);
        await settled();
        return distances.filter((d) => loaded.has(`${d}`));
      });
    }
  }

  // Of no size, an element that only touches the margin's edge counts as near.
  const near = navigator.connection.effectiveType;
  const margin = { "slow-2g": [8000, 8000], "2g": [6000, 6000], "3g": [2500, 3500], "4g": [1250, 2500] }[near];
  await run("sizes", async () => {
    for (const [kind, m] of [["img", margin[0]], ["iframe", margin[1]], ["video", margin[0]]]) {
      const at = (d, size) => `position: fixed; left: 0; top: calc(100vh + ${d}px); ${size}`;
      lazy(kind, `${kind} empty at the edge`, at(m, "width: 0; height: 0"));
      lazy(kind, `${kind} empty past it`, at(m + 1, "width: 0; height: 0"));
      lazy(kind, `${kind} flat at the edge`, at(m, "height: 0"));
      lazy(kind, `${kind} narrow at the edge`, at(m, "width: 0"));
      lazy(kind, `${kind} at the edge`, at(m, ""));
    }
    await settled();
    return names();
  });
  await run("corners", async () => {
    const [m, f] = margin;
    lazy("img", "img in", `position: fixed; right: ${-m / 2 - 9}px; bottom: ${-m - 9}px`);
    lazy("img", "img past the side", `position: fixed; right: ${-m / 2 - 10}px; bottom: ${-m - 9}px`);
    lazy("img", "img past the bottom", `position: fixed; right: ${-m / 2 - 9}px; bottom: ${-m - 10}px`);
    lazy("iframe", "iframe in", `position: fixed; right: ${-f - 9}px; bottom: ${-f - 9}px`);
    lazy("iframe", "iframe past the side", `position: fixed; right: ${-f - 10}px; bottom: ${-f - 9}px`);
    lazy("iframe", "iframe past the bottom", `position: fixed; right: ${-f - 9}px; bottom: ${-f - 10}px`);
    await settled();
    return names();
  });
  // The rest goes by no margin's size.
  if (near !== "4g") return JSON.stringify(results);

  await run("styles", async () => {
    const styles = {
      none: "display: none",
      hidden: "visibility: hidden",
      transparent: "opacity: 0",
      contents: "display: contents",
      collapsed: "visibility: collapse",
      moved: "position: fixed; transform: translateY(20000px)",
      "moved back": "position: fixed; top: 20000px; transform: translateY(-20000px)",
      scaled: "position: fixed; top: 0; transform: scale(0)",
    };
    for (const kind of ["img", "iframe", "video"]) {
      for (const [name, style] of Object.entries(styles)) lazy(kind, `${kind} ${name}`, style);
    }
    lazy("img", "img in none", "", box("display: none"));
    lazy("iframe", "iframe in none", "", box("display: none"));
    await settled();
    return names();
  });

  // The margin also goes round each box that scrolls between the element and the window, but round no other box that
  // clips.
  const inside = (kind, clip, size) => {
    const m = margin[kind === "iframe" ? 1 : 0];
    for (const d of [0, m - 1, m]) {
      const outer = box(`position: fixed; left: 0; top: 0; width: 50px; height: 50px; scrollbar-width: none; ${clip}`);
      const inner = box(`position: relative; ${size}`, outer);
      lazy(kind, `${kind} ${d === m ? "at the margin" : d ? "within the margin" : "at the box"}`, `position: absolute; left: 0; top: ${50 + d}px`, inner);
    }
  };
  for (const [name, clip] of Object.entries({
    scroll: "overflow: scroll",
    auto: "overflow: auto",
    hidden: "overflow: hidden",
    clip: "overflow: clip",
    "contain paint": "contain: paint",
    "clip-path": "clip-path: inset(0)",
  })) {
    await run(`in overflow ${name}`, async () => {
      for (const kind of ["img", "iframe", "video"]) inside(kind, clip, "width: 50px; height: 20000px");
      await settled();
      return names();
    });
  }
  await run("in scrollers in scrollers", async () => {
    const m = margin[0];
    // The inner box is within the outer one's margin, and the image within the inner one's.
    for (const [name, outerTop, innerTop] of [["both", m - 1, m - 1], ["outer", m, 0], ["inner", 0, m]]) {
      const outer = box("position: fixed; left: 0; top: 0; width: 50px; height: 50px; overflow: scroll; scrollbar-width: none");
      const far = box("position: relative; height: 20000px", outer);
      const inner = box(
        `position: absolute; top: ${50 + outerTop}px; width: 50px; height: 50px; overflow: scroll; scrollbar-width: none`,
        far,
      );
      const content = box("position: relative; height: 20000px", inner);
      lazy("img", `${name} far`, `position: absolute; top: ${50 + innerTop}px`, content);
      lazy("img", `${name} near`, "position: absolute; top: 0", content);
    }
    await settled();
    return names();
  });

  // All that a filter draws of an element counts, one of its own and one around it.
  await run("in filters", async () => {
    for (const [kind, m] of [["img", margin[0]], ["iframe", margin[1]], ["video", margin[0]]]) {
      const at = (d) => `position: fixed; left: 0; bottom: ${-d - 10}px`;
      const shadow = "filter: drop-shadow(0 -1000px red)";
      const around = (d) => box(`${at(d)}; width: 10px; height: 10px; ${shadow}`);
      lazy(kind, `${kind} shadow near`, `${at(m + 990)}; ${shadow}`);
      lazy(kind, `${kind} shadow far`, `${at(m + 1010)}; ${shadow}`);
      lazy(kind, `${kind} blur near`, `${at(m + 20)}; filter: blur(10px)`);
      lazy(kind, `${kind} blur far`, `${at(m + 40)}; filter: blur(10px)`);
      // The blur's three standard deviations, where the kernel that Blink takes for it goes 57 pixels far.
      lazy(kind, `${kind} blur at its edge`, `${at(m + 58)}; filter: blur(20px)`);
      lazy(kind, `${kind} color`, `${at(m + 1)}; filter: grayscale(1)`);
      lazy(kind, `${kind} in a shadow near`, "position: absolute; top: 0", around(m + 990));
      lazy(kind, `${kind} in a shadow far`, "position: absolute; top: 0", around(m + 1010));
    }
    await settled();
    return names();
  });

  // What changes how far an element is.
  const far = "position: fixed; left: 0; top: 20000px";
  const change = async (name, changes) => {
    await run(name, async () => {
      const elements = ["img", "iframe", "video"].map((kind) => [kind, ...changes[0](kind)]);
      await settled();
      const before = names();
      for (const [kind, ...rest] of elements) changes[1](kind, ...rest);
      await settled();
      return { before, after: names() };
    });
  };
  await change("moved near", [(kind) => [lazy(kind, kind, far)], (kind, e) => (e.style.top = "0")]);
  await change("shown", [(kind) => [lazy(kind, kind, "display: none")], (kind, e) => (e.style.display = "")]);
  await change("scrolled to", [
    (kind) => {
      const outer = box("position: fixed; top: 0; width: 50px; height: 50px; overflow: scroll; scrollbar-width: none");
      return [outer, lazy(kind, kind, "position: relative; top: 20000px", box("height: 40000px", outer))];
    },
    (kind, outer) => (outer.scrollTop = 20000),
  ]);
  await change("inserted", [
    (kind) => {
      const parent = document.createElement("div");
      return [parent, lazy(kind, kind, "", parent)];
    },
    (kind, parent) => document.body.append(parent),
  ]);
  await change("eager", [(kind) => [lazy(kind, kind, far)], (kind, e) => (e.loading = "eager")]);
  await change("no loading", [(kind) => [lazy(kind, kind, far)], (kind, e) => e.removeAttribute("loading")]);
  await change("removed and back near", [
    (kind) => [lazy(kind, kind, far)],
    (kind, e) => {
      e.remove();
      e.style.top = "0";
      document.body.append(e);
    },
  ]);
  await change("another src", [
    (kind) => [lazy(kind, kind, far)],
    (kind, e) => {
      if (kind === "video") e.poster = poster();
      else e.src = kind === "img" ? image() : "/frame#iframe";
    },
  ]);
  await change("no src and near", [
    (kind) => [lazy(kind, kind, far)],
    (kind, e) => {
      e.removeAttribute(kind === "video" ? "poster" : "src");
      e.style.top = "0";
    },
  ]);
  // A poster beside a film, whose choice waits too, or that a film joins while it waits.
  for (const [name, before] of [["a video with a film", true], ["a film while it waits", false]]) {
    await run(name, async () => {
      const film = (e) => (e.src = "/film");
      const e = lazy("video", "video", far);
      if (before) film(e);
      await settled();
      const heard = [names()];
      if (!before) film(e);
      await settled();
      heard.push(names());
      e.style.top = "0";
      await settled();
      return [...heard, names()];
    });
  }
  // Where no script runs, no image and no frame waits, and no film either, whose poster then never loads. A poster alone
  // does wait.
  await run("without scripts", async () => {
    const e = document.createElement("iframe");
    e.sandbox = "allow-same-origin";
    e.style.cssText = "border: 0; position: fixed; left: 0; top: 0; width: 300px; height: 150px";
    e.src = "/frame";
    const loads = new Promise((resolve) => (e.onload = resolve));
    document.body.append(e);
    await loads;
    const { body } = e.contentDocument;
    const moved = ["img", "video"].map((kind) => lazy(kind, `${kind} moved there`, far));
    for (const kind of ["img", "iframe", "video"]) lazy(kind, `${kind} far`, far, body);
    lazy("video", "video near", "position: fixed; left: 0; top: 0", body);
    const films = [far, "position: fixed; left: 0; top: 0"].map((style, i) => {
      const parent = e.contentDocument.createElement("div");
      const film = lazy("video", `video with a film ${i ? "near" : "far"}`, style, parent);
      film.src = "/film";
      return parent;
    });
    body.append(...films);
    await settled();
    const before = names();
    body.append(...moved);
    await settled();
    return { before, after: names() };
  });
  // An image that waits has its request already, which any element of its URL starts. It has the image from then on, but
  // tells of its load only once it comes near.
  await run("another element of its URL", async () => {
    const e = lazy("img", "lazy", `${far}; width: auto; height: auto`);
    e.src = image(20, 10);
    const heard = [];
    const look = () => {
      const { complete, naturalWidth, offsetWidth } = e;
      heard.push({ complete, naturalWidth, offsetWidth, currentSrc: e.currentSrc === e.src, loaded: names() });
    };
    await settled();
    look();
    lazy("img", "eager", "", document.body, {}).src = e.src;
    await settled();
    look();
    e.style.top = "0";
    await settled();
    look();
    return heard;
  });
  // One whose URL has loaded, or failed, by then waits for nothing.
  await run("a URL that has ended", async () => {
    const add = (name, style, attributes) => {
      for (const url of [image(), "data:image/png,none"]) {
        const e = lazy("img", name, style, document.body, attributes);
        e.onerror = () => loaded.add(`${name} failed`);
        e.src = url === "data:image/png,none" ? url : (shared ??= url);
      }
    };
    let shared;
    add("eager", "", {});
    await settled();
    const before = names();
    add("lazy", far);
    await settled();
    return { before, after: names() };
  });
  // One that has loaded loads again in another document, wherever it is, and one that waits goes on waiting there.
  await run("moved to another document", async () => {
    const other = document.createElement("iframe");
    other.style.cssText = "border: 0; position: fixed; left: 0; top: 0; width: 300px; height: 150px";
    other.src = "/frame";
    const loads = new Promise((resolve) => (other.onload = resolve));
    document.body.append(other);
    await loads;
    const counts = { near: 0, far: 0 };
    const images = Object.keys(counts).map((name) => {
      const e = lazy("img", name, name === "near" ? "" : far);
      e.addEventListener("load", () => ++counts[name]);
      return e;
    });
    const heard = [];
    await settled();
    heard.push({ ...counts });
    for (const e of images) {
      e.style.cssText += far;
      other.contentDocument.body.append(e);
    }
    await settled();
    heard.push({ ...counts });
    for (const e of images) e.style.top = "0";
    await settled();
    return [...heard, counts];
  });
  // A policy blocks one that waits at once, and once more as it stops waiting.
  await run("blocked while far", async () => {
    const other = document.createElement("iframe");
    other.src = "/frame";
    const loads = new Promise((resolve) => (other.onload = resolve));
    document.body.append(other);
    await loads;
    const { contentDocument } = other;
    const meta = contentDocument.createElement("meta");
    meta.httpEquiv = "Content-Security-Policy";
    meta.content = "img-src 'none'";
    contentDocument.head.append(meta);
    const heard = [];
    contentDocument.addEventListener("securitypolicyviolation", ({ blockedURI }) => heard.push(`blocked ${blockedURI}`));
    lazy("img", "img", far, contentDocument.body).onerror = () => heard.push("error");
    await settled();
    return heard;
  });
  // The frame that waits was there before the image, and comes near with it: its navigation takes the image out before the
  // image hears that it has come near.
  await run("taken out as it comes near", async () => {
    const e = lazy("iframe", "frame", far);
    e.style.top = "0";
    await settled();
    let taken = 0;
    e.contentWindow.addEventListener("beforeunload", () => {
      ++taken;
      img.remove();
    });
    e.style.top = "20000px";
    e.src = "/frame?again#frame";
    const img = lazy("img", "img", far);
    await settled();
    const before = { taken, loaded: names() };
    e.style.top = img.style.top = "0";
    await settled();
    return [before, { taken, loaded: names() }];
  });
  // Neither loads twice, whichever way it hears that it may.
  await run("loads once", async () => {
    const counts = {};
    for (const kind of ["img", "iframe"]) {
      const e = lazy(kind, kind, far);
      counts[kind] = 0;
      e.addEventListener("load", () => ++counts[kind]);
      await settled();
      e.style.top = "0";
      e.loading = "eager";
      await settled();
      e.style.top = "20000px";
      await settled();
      e.style.top = "0";
      await settled();
    }
    return counts;
  });

  // An image in a frame of this origin waits for the window's viewport too, with the margin round the frame, and one in
  // a frame of another origin for what of its frame shows, without any margin.
  const inFrame = async (host, m) => {
    const heard = [];
    const listener = ({ data }) => heard.push(data);
    addEventListener("message", listener);
    const e = document.createElement("iframe");
    e.style.cssText = "border: 0; position: fixed; left: 0; top: 0; width: 300px; height: 150px";
    e.src = `http://${host}:${location.port}/images#${m}`;
    document.body.append(e);
    while (!heard.includes("ready")) await sleep(10);
    await settled();
    const shown = heard.filter((name) => name !== "ready").sort();
    heard.length = 0;
    e.contentWindow.postMessage("scroll", "*");
    while (!heard.includes("scrolled")) await sleep(10);
    await settled();
    removeEventListener("message", listener);
    return { shown, "once scrolled": heard.filter((name) => name !== "scrolled").sort() };
  };
  await run("in a frame", () => inFrame("127.0.0.1", margin[0]));
  await run("in a frame of another site", () => inFrame("localhost", margin[0]));

  return JSON.stringify(results);
})();
