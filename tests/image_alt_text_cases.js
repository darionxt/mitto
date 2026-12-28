// The boxes of images and image buttons that have no image to show but their alternative text, which
// tests/test_page_image_alt_text.py runs in the Page program and compares with what Chrome 157 gave for the same script
// on the same page, in tests/data/image_alt_text_cases.json. Each case builds what it asks about in #work, 400 pixels
// wide, and waits until its images, whose URLs are all `data:` but one, have loaded or failed. In the page's font each
// letter is 12 pixels wide and each line 20 pixels high, and the icon in front of the text is 16 by 16 pixels. The value
// is the record as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  await document.fonts.load("20px even");
  // Grey, 40 by 30 pixels.
  const good =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACgAAAAeCAAAAAB7tgMBAAAAGElEQVR4nGNoIBIwjCocVTiqcFThYFYIAME9WB/23J5xAAAAAElFTkSuQmCC";
  const broken = "data:image/png,none";
  const $ = (id) => document.getElementById(id);
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
  // Until what the frame before asked for has loaded or failed.
  const settle = async () => {
    await frame();
    for (const url of [good, broken]) {
      await new Promise((resolve) => {
        const image = new Image();
        image.onload = image.onerror = resolve;
        image.src = url;
      });
    }
    for (let i = 0; i < 3; i++) await frame();
  };
  const run = async (name, f) => {
    work.textContent = "";
    try {
      cases[name] = String(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const build = async (html) => {
    work.innerHTML = html;
    await settle();
  };
  const number = (value) => String(Math.round(value * 100) / 100);
  const size = (element = $("a")) => {
    const rect = element.getBoundingClientRect();
    return `${number(rect.width)}x${number(rect.height)}`;
  };
  const place = (element = $("a")) => {
    const rect = element.getBoundingClientRect();
    return `${size(element)}@${number(rect.left)},${number(rect.top)}`;
  };

  // What an image is named by, and whether it has an image to look for.
  const texts = {
    "alt": `src="${broken}" alt=abc`,
    "title": `src="${broken}" title=abc`,
    "neither": `src="${broken}"`,
    "empty alt": `src="${broken}" alt=""`,
    "no src": "alt=abc",
  };
  // The size of an image with each of them.
  const sizes = async (more, before = "", after = "") => {
    const names = Object.keys(texts);
    await build(names.map((name, i) => `<div>${before}<img id=i${i} ${texts[name]} ${more}>${after}</div>`).join(""));
    return names.map((name, i) => `${name} ${size($(`i${i}`))}`).join(", ");
  };
  await run("as it is", () => sizes(""));
  for (const more of [
    "width=100 height=50", "width=100", "height=50", "width=10 height=10", "width=100 height=17", "width=17 height=50",
    "width=18 height=18", "width=50%", "width=50% height=50", "width=100 height=50 border=3", "width=0 height=0",
    "hspace=5 vspace=5", "align=right", "sizes=100px",
  ]) {
    await run(`attributes: ${more}`, () => sizes(more));
  }
  for (const style of [
    "display: block", "display: inline-block", "display: flex", "display: inline-flex", "display: grid",
    "display: table", "display: list-item", "display: contents", "display: none", "display: block; width: 100px",
    "display: inline-block; width: 100px; height: 50px", "float: left", "float: left; width: 100px",
    "position: absolute", "position: absolute; width: 100px; height: 50px", "width: 100px; aspect-ratio: 2",
    "height: 50px; aspect-ratio: 2", "aspect-ratio: 2", "width: 100px; height: 50px; max-width: 60px; max-height: 40px",
    "width: 100px; height: 50px; min-width: 200px", "max-width: 20px", "min-height: 60px",
    "padding: 5px; border: 3px solid", "width: 100px; height: 50px; padding: 5px; border: 3px solid",
    "width: 100px; height: 50px; padding: 5px; box-sizing: border-box", "zoom: 2", "zoom: 2; width: 100px; height: 50px",
    "zoom: 2; width: 17px; height: 17px", "direction: rtl", "writing-mode: vertical-rl", "writing-mode: vertical-lr",
    "writing-mode: sideways-lr", "writing-mode: vertical-rl; width: 100px; height: 50px", "font-size: 40px",
    "line-height: 40px", "letter-spacing: 2px", "text-transform: uppercase", "white-space: pre", "contain: size",
    "contain: size; contain-intrinsic-size: 30px 40px", "overflow: hidden", "object-fit: cover; width: 100px; height: 50px",
    "vertical-align: top", "columns: 2", "visibility: hidden", "width: min-content; height: 50px",
    "width: max-content; height: max-content", "width: calc(10px + 5%); height: 50px",
  ]) {
    await run(`style: ${style}`, () => sizes(`style="${style}"`));
  }
  for (const around of [
    "display: flex", "display: inline-flex", "display: flex; flex-direction: column", "display: grid",
    "display: flex; height: 100px", "display: flex; width: 20px", "width: 20px", "width: min-content",
    "direction: rtl", "writing-mode: vertical-rl", "white-space: nowrap; width: 20px", "text-align: center",
  ]) {
    await run(`in a box: ${around}`, () => sizes("", `<div style="${around}">`, "</div>"));
  }
  await run("in a ruby", () => sizes("", "<ruby>", "</ruby>"));
  await run("in a ruby's text", () => sizes("", "<ruby>b<rt>", "</rt></ruby>"));
  await run("in a table's cell", () => sizes("", "<table><tr><td>", "</td></tr></table>"));

  await run("words that wrap", async () => {
    await build(`<div style="width: 80px"><img id=a src="${broken}" alt="ab cd ef gh"></div>`);
    return `${size()} ${$("a").getClientRects().length}`;
  });
  await run("words with spaces around them", async () => {
    await build(`<div><img id=a src="${broken}" alt="  ab   cd "></div>`);
    return size();
  });
  for (const [name, more] of Object.entries({
    "text": "alt=abc", "nothing": 'alt=""', "a size": "width=100 height=50", "a size in a small line": "width=10 height=5",
    "two lines": "alt='ab cd' style='display: inline-block; width: 50px'",
  })) {
    await run(`baseline: ${name}`, async () => {
      await build(`<div>x<img id=a src="${broken}" ${more}><i id=b style="display: inline-block; width: 7px; height: 9px"></i></div>`);
      return `${place()} ${place($("b"))}`;
    });
  }
  await run("points", async () => {
    await build(`<div><img id=a src="${broken}" alt=abc></div><div><img id=b src="${broken}" width=100 height=50></div>`);
    const at = (x, y) => (document.elementFromPoint(x, y) ?? {}).id;
    return [at(5, 5), at(30, 10), at(51, 10), at(60, 10), at(5, 25), at(90, 60)].join(" ");
  });
  await run("text", async () => {
    await build(`<div id=b>x<img id=a src="${broken}" alt=abc>y</div>`);
    return `${JSON.stringify($("b").innerText)} ${$("a").childNodes.length} ${$("a").shadowRoot}`;
  });
  await run("what the image says of itself", async () => {
    await build(
      `<div><img id=a src="${broken}" alt=abc></div><div><img id=b src="${broken}" width=100 height=50></div>` +
        `<div><img id=c src="${broken}" alt=abc width=100 height=50></div>`);
    return ["a", "b", "c"]
      .map($)
      .map((i) => `${i.width}x${i.height} ${i.naturalWidth}x${i.naturalHeight} ${i.complete} ${i.x},${i.y}`)
      .join(", ");
  });
  await run("computed style", async () => {
    await build(
      `<div><img id=a src="${broken}" alt=abc width=100 height=50></div>` +
        `<div><img id=b src="${broken}" width=100 height=50></div><div><img id=c src="${good}" width=100 height=50></div>`);
    return ["a", "b", "c"]
      .map((id) => getComputedStyle($(id)))
      .map((s) => `${s.display} ${s.width} ${s.height} ${s.aspectRatio} ${s.overflowX} ${s.verticalAlign}`)
      .join(", ");
  });

  // What a script does to an image, with its size after each step.
  const steps = async (html, ...changes) => {
    await build(html);
    const sizes = [size()];
    for (const change of changes) {
      change($("a"));
      await settle();
      sizes.push(size());
    }
    return sizes.join(" ");
  };
  await run("change: alt", () =>
    steps(`<img id=a src="${broken}" alt=abc title=a>`, (i) => (i.alt = "abcdef"), (i) => (i.title = "ab"),
      (i) => i.removeAttribute("alt"), (i) => i.removeAttribute("title"), (i) => (i.alt = "")));
  await run("change: alt, at once", async () => {
    await build(`<img id=a src="${broken}" alt=abc>`);
    const before = size();
    $("a").alt = "abcdef";
    return `${before} ${size()}`;
  });
  // The style of the image goes by the attribute only when something else changes it.
  await run("change: alt, of a size", () =>
    steps(`<img id=a src="${broken}" alt=abc width=100 height=50>`, (i) => i.removeAttribute("alt"),
      (i) => (i.style.color = "red"), (i) => (i.alt = "abc"), (i) => (i.style.color = "blue")));
  await run("change: src", () =>
    steps(`<img id=a src="${broken}" alt=abc>`, (i) => (i.src = good), (i) => (i.src = broken),
      (i) => i.removeAttribute("src"), (i) => (i.src = good), (i) => (i.src = "")));
  await run("change: src, of a size", () =>
    steps(`<img id=a src="${good}" width=100 height=50>`, (i) => (i.src = broken), (i) => (i.width = 10),
      (i) => i.removeAttribute("width"), (i) => (i.src = good)));
  await run("change: src, at once", async () => {
    await build(`<img id=a src="${broken}" alt=abc>`);
    const sizes = [size()];
    $("a").src = good;
    sizes.push(size());
    await settle();
    sizes.push(size());
    $("a").removeAttribute("src");
    sizes.push(size());
    return sizes.join(" ");
  });
  await run("change: attributes of one without a src", () =>
    steps("<img id=a>", (i) => (i.alt = "abc"), (i) => (i.src = broken), (i) => i.removeAttribute("src")));
  await run("a source of white space", async () => {
    const sizes = [];
    for (const more of ["", "alt=''", "alt=abc"]) {
      sizes.push(await steps(`<img id=a src="  " width=100 ${more}>`, (i) => (i.src = "")));
    }
    return sizes.join(", ");
  });
  // The error event of the source before has not run yet then.
  await run("a source set as decode() fails", async () => {
    await build("<img id=a alt=abc>");
    const image = $("a");
    const sizes = [size()];
    image.src = broken + "#decode";
    await image.decode().catch(() => {});
    image.src = "/none";
    sizes.push(size());
    for (let i = 0; i < 5; i++) await null;
    sizes.push(size());
    await new Promise((resolve) => (image.onerror = resolve));
    sizes.push(size());
    return sizes.join(" ");
  });
  await run("change: style", () =>
    steps(`<img id=a src="${broken}" alt=abc>`, (i) => (i.style.width = "100px"), (i) => (i.style.display = "block"),
      (i) => (i.style.height = "50px"), (i) => (i.style.display = "inline"), (i) => (i.style.fontSize = "10px"),
      (i) => i.removeAttribute("alt")));
  await run("change: out and in again", () =>
    steps(`<img id=a src="${broken}" alt=abc>`, (i) => { i.remove(); work.append(i); },
      (i) => { i.remove(); i.src = good; work.append(i); }));
  await run("made by script", async () => {
    const sizes = [];
    for (const attributes of [{ alt: "abc" }, { title: "abc" }, {}, { alt: "" }, { src: broken, alt: "abc" }]) {
      const image = document.createElement("img");
      Object.assign(image, attributes);
      work.append(image);
      sizes.push(size(image));
      await settle();
      sizes.push(size(image));
    }
    return sizes.join(" ");
  });
  await run("a copy", async () => {
    await build(`<div><img id=a src="${broken}" alt=abc></div>`);
    const copy = $("a").cloneNode(true);
    work.append(copy);
    await settle();
    return `${size(copy)} ${copy.childNodes.length}`;
  });
  await run("an image that is lazy", async () => {
    await build(`<div style="height: 20000px"></div><img id=a loading=lazy src="${broken}" alt=abc>`);
    return size();
  });
  await run("candidates", async () => {
    await build(
      `<img id=a srcset="${broken} 2x" alt=abc><picture><source srcset="${broken}"><img id=b src="${good}" alt=abc></picture>`);
    return `${size()} ${size($("b"))}`;
  });

  await run("generated content", async () => {
    await build(
      `<style>#work img::before { content: "xy" } #work img::after { content: "z" }</style>` +
        `<div><img id=a src="${broken}" alt=abc></div><div><img id=b src="${good}" alt=abc></div>` +
        `<div><img id=c src="${broken}" width=100 height=50></div><div><img id=d alt=abc></div>`);
    return ["a", "b", "c", "d"].map((id) => size($(id))).join(" ");
  });
  await run("content that names an image", async () => {
    await build(
      `<div><img id=a src="${broken}" alt=abc style="content: url(${good})"></div>` +
        `<div><img id=b src="${good}" alt=abc style="content: url(${broken})"></div>` +
        `<div><img id=c src="${broken}" alt=abc style="content: url(${broken})"></div>` +
        `<div><img id=d alt=abc style="content: url(${good})"></div>`);
    return ["a", "b", "c", "d"].map((id) => size($(id))).join(" ");
  });
  await run("content that names an image, changed", () =>
    steps(`<img id=a src="${broken}" alt=abc>`, (i) => (i.style.content = `url(${good})`), (i) => (i.style.content = "")));

  // Image buttons.
  for (const more of [
    "alt=abc", "title=abc", "value=abc", "", 'alt=""', "alt=abc width=100 height=50", "width=100 height=50", "width=100",
    "width=10 height=10", 'alt=abc style="display: inline"', 'alt=abc style="display: inline; width: 100px"',
    'alt=abc style="display: block"', 'alt=abc style="display: flex"', 'alt=abc style="padding: 5px; border: 3px solid"',
    'alt=abc style="zoom: 2"',
  ]) {
    await run(`button: ${more || "no attributes"}`, async () => {
      await build(`<div><input id=a type=image src="${broken}" ${more}></div><div><input id=b type=image ${more}></div>`);
      return `${size()} ${size($("b"))}`;
    });
  }
  await run("button: changes", () =>
    steps(`<input id=a type=image src="${broken}" alt=abc>`, (i) => (i.alt = "abcdef"), (i) => (i.value = "ab"),
      (i) => i.removeAttribute("alt"), (i) => (i.src = good), (i) => (i.src = broken), (i) => (i.type = "submit"),
      (i) => (i.type = "image")));
  await run("button: a type that becomes image", () =>
    steps(`<input id=a type=checkbox src="${broken}" alt=abc>`, (i) => (i.type = "image")));

  // The first document of a frame is in quirks mode.
  await run("quirks mode", async () => {
    await build("<iframe id=a width=600 height=600></iframe>");
    const page = $("a").contentDocument;
    page.head.innerHTML = `<style>@font-face { font-family: even; src: url(${new URL("even.ttf", location.href)}) }</style>`;
    await page.fonts.load("20px even");
    page.body.style = "margin: 0; font: 20px/20px even";
    const markups = [
      "alt=abc", "", 'alt=""', "alt=abc width=60", "alt=abc height=30", "alt=abc width=100 height=50", "width=60",
      "alt=abc width=10", "alt=abc width=50%", 'alt=abc style="display: block; width: 60px"',
      'alt=abc style="width: 60px; aspect-ratio: 2"',
    ];
    page.body.innerHTML = markups
      .map((more) => `<div>x<img src="${broken}" ${more}><i style="display: inline-block; width: 7px; height: 9px"></i></div>`)
      .join("");
    await settle();
    const boxes = [...page.querySelectorAll("div")].map((box) => {
      const [image, mark] = [box.querySelector("img"), box.querySelector("i")];
      return `${size(image)} ${size(box)} ${number(mark.getBoundingClientRect().top - box.getBoundingClientRect().top)}`;
    });
    return `${page.compatMode}: ${boxes.join(", ")}`;
  });

  work.textContent = "";
  return JSON.stringify(cases);
})()
