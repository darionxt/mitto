// Which source an image picks again as the viewport of its frame or its own box gets another size, and what it asks the
// server for then. Each case has a frame of its own. It gives the events of the frame from the first move on, with the
// sources and natural widths that its images have by then, and the files that the server was asked for from the start.
// The server holds its answers back after each move until some frames have been, so that nothing goes by when an image
// arrives, and a `load`, which a frame may overtake, stands beside the state at the end and not among the events.
// KEY sets the files of one case apart from those of the others.
(async () => {
  const cases = {};
  const work = document.body.appendChild(document.createElement("div"));
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
  // Until a frame has asked for all it asks for after a change.
  const ask = async () => {
    for (let i = 0; i < 4; i++) await frame();
  };
  // And until its images have come, with their events.
  const rest = async (inner) => {
    await ask();
    while (inner.eval("images()").some((image) => !image.complete)) await frame();
    for (let i = 0; i < 2; i++) await frame();
  };
  const get = async (path) => (await fetch(path)).json();
  let key = 0;

  const three = (name) => `/${name}-100-KEY.png 100w, /${name}-300-KEY.png 300w, /${name}-900-KEY.png 900w`;
  const byViewport = {
    "a width": `<img id=w sizes=100vw srcset="${three("w")}">`,
    "a media query in sizes": `<img id=s sizes="(min-width: 250px) 300px, 100px" srcset="${three("s")}">`,
    "a density": `<img id=x srcset="/x-1-KEY.png 1x, /x-2-KEY.png 2x">`,
    "a picture": `<picture><source media="(min-width: 250px)" srcset="/p-wide-KEY.png">
      <img id=p src="/p-narrow-KEY.png"></picture>`,
    "a picture with sizes":
      `<picture><source sizes=100vw srcset="${three("q")}"><img id=q src="/q-narrow-KEY.png"></picture>`,
    "a source": `<img id=n src="/n-KEY.png">`,
    "a lazy width": `<img id=l loading=lazy sizes=100vw srcset="${three("l")}">`,
    "a high priority": `<img id=h fetchpriority=high sizes=100vw srcset="${three("h")}">`,
    "another mode": `<img id=c crossorigin sizes=100vw srcset="${three("c")}">`,
    "another referrer policy": `<img id=r referrerpolicy=no-referrer sizes=100vw srcset="${three("r")}">`,
    "no box": `<img id=d style="display: none" sizes=100vw srcset="${three("d")}">`,
    "no document": `<script>
      const o = new Image();
      o.id = "o"; o.sizes = "100vw"; o.srcset = "${three("o")}"; o.onload = () => loads.push("load o");
      </script>`,
  };
  const head = `<!DOCTYPE html>
    <style>html, body { margin: 0; scrollbar-width: none } img { height: 10px }</style><script>
    const log = [], loads = [];
    const say = (what) => log.push(what);
    const images = () => [...document.images, ...(typeof o === "undefined" ? [] : [o])];
    const now = () => images().map((image) => {
      const file = image.currentSrc.split("/").at(-1).split("-");
      return image.id + "=" + (file.length > 2 ? file[1] : file[0]) + "/" + image.naturalWidth;
    }).join(" ");
    addEventListener("resize", () => say("resize " + now()));
    for (const type of ["load", "error"]) {
      document.addEventListener(type, ({ target }) => { if (target.id) loads.push(type + " " + target.id); }, true);
    }
    const query = matchMedia("(min-width: 250px)");
    query.onchange = () => say("change " + now());
    </script>`;

  const start = async (html, width) => {
    const name = `k${++key}x`;
    const element = document.createElement("iframe");
    element.style.cssText = `width: ${width}px; height: 200px; border: 0`;
    // The element is laid out before its document comes, as the preload scanner goes by the size of the viewport.
    work.append(element);
    await frame();
    const loaded = new Promise((resolve) => { element.onload = resolve; });
    element.srcdoc = (head + html).replaceAll("KEY", name);
    await loaded;
    const inner = element.contentWindow;
    await rest(inner);
    inner.eval("log.length = loads.length = 0");
    return { element, name, inner };
  };
  // The files in the order in which the server was asked for them, and whether each came with the headers of the
  // image's first one.
  const files = (asked) => {
    const first = {};
    const same = asked.every(([file, headers]) => {
      const id = file.split("-")[0];
      first[id] ??= JSON.stringify(headers);
      return first[id] === JSON.stringify(headers);
    });
    return `${asked.map(([file]) => file.replace(/-k\d+x\.png$/, "")).join(", ")}${same ? "" : ", other headers"}`;
  };
  const play = async (name, html, moves, width = 100) => {
    const { element, name: files_of, inner } = await start(html, width);
    const at = (when) => inner.eval(`say(${JSON.stringify(when)} + " " + now())`);
    at("start");
    for (const move of moves) {
      await get(`/hold/${files_of}/1000`);
      inner.requestAnimationFrame(() => at("frame"));
      move(element, inner);
      at("moved");
      await ask();
      at("asked");
      await get(`/hold/${files_of}/0`);
      await rest(inner);
      at("settled");
      inner.eval('if (loads.length) say(loads.splice(0).join(", "))');
    }
    cases[name] = `${inner.eval('log.join("; ")')}. Files: ${files(await get(`/asked/${files_of}`))}`;
    element.remove();
  };

  const width = (to) => (element) => { element.style.width = `${to}px`; };
  for (const [name, html] of Object.entries(byViewport)) {
    await play(`${name}, grows`, html, [width(300)]);
  }
  for (const name of ["a width", "a picture", "a lazy width"]) {
    await play(`${name}, shrinks`, byViewport[name], [width(100)], 300);
    await play(`${name}, grows by steps`, byViewport[name], [width(150), width(260), width(1000)]);
  }
  await play("a width, grows and is read", byViewport["a width"], [(element, inner) => {
    element.style.width = "300px";
    inner.innerWidth;
  }]);
  await play("a width, grows and shrinks before a frame", byViewport["a width"], [(element, inner) => {
    element.style.width = "300px";
    inner.innerWidth;
    element.style.width = "100px";
  }]);
  await play("a width, another height", byViewport["a width"], [(element) => { element.style.height = "300px"; }]);
  await play("a width, to nothing and back", byViewport["a width"], [width(0), width(100)]);
  await play("a width, hidden and shown larger", byViewport["a width"], [
    (element) => { element.style.display = "none"; },
    (element) => { element.style.display = ""; element.style.width = "300px"; },
  ]);
  await play("a width, a broken larger one",
    `<img id=b sizes=100vw srcset="/b-100-KEY.png 100w, /broken-300-KEY.png 300w">`, [width(300), width(100)]);
  await play("a width, another source without srcset", byViewport["a width"], [
    (element, inner) => {
      const [image] = inner.document.images;
      image.src = image.currentSrc.replace("-100-", "-src-");
      image.removeAttribute("srcset");
    },
    width(300),
  ]);
  await play("a width, copied and moved out", byViewport["a width"], [
    (element, inner) => {
      const copy = inner.document.images[0].cloneNode();
      copy.id = "copy";
      inner.document.body.append(copy);
      inner.document.images[0].remove();
    },
    width(300),
  ]);
  await play("a picture, its source moved and another added", byViewport["a picture"], [
    (element, inner) => {
      const picture = inner.document.querySelector("picture");
      const source = picture.firstChild.cloneNode();
      source.media = "(min-width: 400px)";
      source.srcset = source.srcset.replace("p-wide", "p-widest");
      picture.prepend(source);
    },
    width(300),
    width(500),
  ]);
  await play("a picture, its source taken out and put back", byViewport["a picture"], [
    (element, inner) => {
      const picture = inner.document.querySelector("picture");
      picture.prepend(picture.removeChild(picture.firstChild));
    },
    width(300),
    (element, inner) => {
      const picture = inner.document.querySelector("picture");
      picture.append(picture.lastChild);
    },
    width(100),
  ]);
  // Its media goes by the new width, though no frame has come since.
  await play("a picture, made right after a resize", byViewport["a picture"], [(element, inner) => {
    element.style.width = "300px";
    inner.document.body.innerHTML = inner.document.body.innerHTML;
  }]);
  await play("a picture, no document", `<script>
    const picture = document.createElement("picture");
    picture.innerHTML = '<source media="(min-width: 250px)" srcset="/o-wide-KEY.png"><img src="/o-narrow-KEY.png">';
    const o = picture.lastChild;
    o.id = "o"; o.onload = () => loads.push("load o");
    </script>`, [width(300)]);

  // All at once. The server answers the files after the move once it has been asked for six, as many as Chrome has
  // connections to one, so that the first six come before the others.
  for (const [name, styles] of Object.entries({
    "all": "",
    "all, with styles that go by the viewport":
      "<style>p { width: 10vw } @media (min-width: 250px) { p { color: red } }</style><p>a</p>",
  })) {
    const { element, name: files_of, inner } = await start(styles + Object.values(byViewport).join(""), 100);
    const before = (await get(`/asked/${files_of}`)).length;
    await get(`/hold/${files_of}/${before + 6}`);
    element.style.width = "300px";
    await rest(inner);
    const asked = files(await get(`/asked/${files_of}`)).split(", ").slice(before);
    cases[`${name}, grows`] =
      `${inner.eval("now()")}. Files: ${asked.slice(0, 6).sort().join(", ")}, then ${asked.slice(6).sort().join(", ")}`;
    element.remove();
  }

  // A frame without a source has its document at once, before the element's first layout. An image picks its source for
  // a viewport of 0 then, and another once the viewport has its first size.
  for (const [name, html] of Object.entries({
    "a width": byViewport["a width"], "a width and one file": `<img id=w srcset="/w-300-KEY.png 300w">`,
    "a picture": byViewport["a picture"],
  })) {
    const files_of = `k${++key}x`;
    const element = document.createElement("iframe");
    element.style.cssText = "width: 300px; height: 200px; border: 0";
    work.append(element);
    const inner = element.contentWindow;
    inner.document.body.innerHTML = html.replaceAll("KEY", files_of);
    const [image] = inner.document.images;
    // The first source is asked for in a microtask. A request that holds the page up keeps the frame back, which
    // cancels that one for another, until the server has it.
    await null;
    const end = performance.now() + 10000;
    let asked_first;
    do {
      asked_first = new XMLHttpRequest();
      asked_first.open("GET", `/asked/${files_of}`, false);
      asked_first.send();
    } while (asked_first.responseText === "[]" && performance.now() < end);
    for (let i = 0; i < 6; i++) await frame();
    while (!image.complete) await frame();
    const asked = files(await get(`/asked/${files_of}`));
    cases[`${name}, before the first size`] =
      `${image.currentSrc.split("/").at(-1).split("-")[1]}/${image.naturalWidth}. Files: ${asked}`;
    element.remove();
  }

  // By the width of the image's own box.
  const auto = (attributes) => `<img id=a loading=lazy srcset="${three("a")}" ${attributes}>`;
  const image = (change) => (element, inner) => change(inner.document.images[0]);
  const imageWidth = (to) => image((a) => { a.style.width = `${to}px`; });
  const small = 'sizes=auto style="width: 100px"';
  await play("auto, grows", auto(small), [imageWidth(300)], 900);
  await play("auto, shrinks", auto('sizes=auto style="width: 300px"'), [imageWidth(100)], 900);
  await play("auto, grows by steps", auto(small), [imageWidth(150), imageWidth(260), imageWidth(800)], 900);
  await play("auto, another height", auto(small), [image((a) => { a.style.height = "50px"; })], 900);
  await play("auto with a fallback, grows", auto(small.replace("auto", '"auto, 900px"')), [imageWidth(300)], 900);
  await play("auto after another size", auto(small.replace("auto", '"300px, auto"')), [imageWidth(300)], 900);
  await play("auto, a padding and a border",
    auto('sizes=auto style="width: 100px; padding: 0 150px; border: 1px solid"'), [
      image((a) => { a.style.padding = "0 200px"; }),
      image((a) => { a.style.boxSizing = "border-box"; a.style.width = "700px"; }),
    ], 900);
  await play("auto, no width", auto('sizes=auto style="width: 0"'), [imageWidth(300)], 900);
  await play("auto, by its container", `<div style="width: 100px">${auto('sizes=auto style="width: 100%"')}</div>`,
    [(element, inner) => { inner.document.querySelector("div").style.width = "300px"; }], 900);
  await play("auto, by the viewport", auto('sizes=auto style="width: 100%"'), [width(300)]);
  await play("auto, hidden", auto(small), [
    image((a) => { a.style.display = "none"; }),
    image((a) => { a.style.width = "300px"; }),
    image((a) => { a.style.display = ""; }),
  ], 900);
  await play("auto, hidden, with another srcset", auto(small), [
    image((a) => { a.style.display = "none"; }),
    image((a) => { a.srcset = a.srcset.replaceAll("/a-", "/b-"); }),
    image((a) => { a.style.display = ""; }),
  ], 900);
  await play("auto, taken out and put back larger", auto(small), [
    (element, inner) => { inner.kept = inner.document.images[0]; inner.kept.remove(); },
    (element, inner) => { inner.kept.style.width = "300px"; inner.document.body.append(inner.kept); },
  ], 900);
  await play("auto, not lazy", auto(small).replace("loading=lazy", ""), [imageWidth(300)], 900);
  await play("auto, not lazy any more", auto(small), [
    image((a) => { a.loading = "eager"; }),
    imageWidth(300),
    image((a) => { a.srcset = a.srcset.replaceAll("/a-", "/b-"); }),
  ], 900);
  await play("auto, from a script", auto('sizes=100px style="width: 300px"'),
    [image((a) => { a.sizes = "auto"; }), imageWidth(800)], 900);
  await play("auto, a zoom", auto(`${small.slice(0, -1)}; zoom: 2"`), [imageWidth(300)], 900);
  await play("auto, a density of the image", auto(small).replace("100w", "200w"), [imageWidth(250)], 900);
  await play("auto in a picture",
    `<picture><source srcset="${three("a")}"><img id=a loading=lazy sizes=auto style="width: 100px"></picture>`,
    [imageWidth(300)], 900);
  await play("auto, moved out of its picture", `<picture>${auto(small)}</picture>`, [(element, inner) => {
    inner.document.body.append(inner.document.images[0]);
  }], 900);
  await play("auto in a source alone",
    `<picture><source sizes=auto srcset="${three("a")}"><img id=a loading=lazy style="width: 100px"></picture>`,
    [imageWidth(300)], 900);

  // An iframe has its box, whose width a `picture` goes by, once its document has been parsed, also if the page has
  // drawn nothing since the iframe came, as here, where the callbacks have the next drawing wait for the display.
  let goesOn = true;
  const next = () => { if (goesOn) requestAnimationFrame(next); };
  next();
  const sources = [];
  for (let i = 0; i < 20; i++) {
    const element = document.createElement("iframe");
    element.width = 350;
    element.srcdoc = "<!DOCTYPE html>";
    await new Promise((resolve) => {
      element.onload = () => {
        const inner = element.contentDocument;
        const [picture, source, image] = ["picture", "source", "img"].map((name) => inner.createElement(name));
        source.media = "(min-width: 300px)";
        source.srcset = "data:,wide";
        image.src = "data:,narrow";
        picture.append(source, image);
        queueMicrotask(() => resolve(sources.push(image.currentSrc.split(",")[1])));
      };
      work.append(element);
    });
    element.remove();
  }
  goesOn = false;
  cases["pictures made at the load of their frames, before the next frame"] = sources.join(" ");
  return JSON.stringify(cases);
})()
