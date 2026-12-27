// The sizes of images, canvases, videos, frames, objects and image buttons, of the images of styles, and which area of
// an image's map a point hits, which tests/test_page_replaced_sizes.py runs in the Page program and compares with what
// Chrome 157 gave for the same script on the same markup, in tests/data/replaced_size_cases.json. Each case builds what
// it asks about in #work, 400 pixels wide, with #a for the box it reads, and waits until its images, whose URLs are all
// `data:`, have loaded or failed. Its value is the record as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  // Grey, 40 by 30 and 20 by 10 pixels.
  const large =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACgAAAAeCAAAAAB7tgMBAAAAGElEQVR4nGNoIBIwjCocVTiqcFThYFYIAME9WB/23J5xAAAAAElFTkSuQmCC";
  const small =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAABQAAAAKCAAAAACRPiE6AAAAD0lEQVR4nGNowAIYhrIgAAc5ZAHyxX4TAAAAAElFTkSuQmCC";
  const broken = "data:image/png,none";
  const $ = (id) => document.getElementById(id);
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
  // Until what the frame before asked for has loaded, and boxes have its size.
  const settle = async () => {
    await frame();
    for (const url of [large, small, broken]) {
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
  const number = (value) => String(Math.round(value * 1000) / 1000);
  const size = (element = $("a")) => {
    const rect = element.getBoundingClientRect();
    return `${number(rect.width)}x${number(rect.height)}`;
  };
  const natural = (image = $("a")) => `${image.naturalWidth}x${image.naturalHeight}`;
  const attributes = (element = $("a")) => `${element.width}x${element.height}`;
  // The size of #a in each markup, by a name of its own.
  const sizes = async (group, markups) => {
    for (const [name, html] of Object.entries(markups)) {
      await run(`${group}: ${name}`, async () => {
        await build(html);
        return size();
      });
    }
  };

  await run("image: natural size", async () => {
    await build(`<img id=a src="${large}">`);
    return `${size()} ${natural()} ${attributes()}`;
  });
  const styles = [
    "width: 100px", "height: 15px", "width: 100px; height: 10px", "max-width: 20px", "min-width: 80px",
    "max-width: 20px; max-height: 3px", "width: 50%", "width: 50px; padding: 5px; box-sizing: border-box",
    "width: 100px; aspect-ratio: 1", "width: 100px; aspect-ratio: auto 1", "width: min-content", "width: stretch",
    "position: absolute; left: 0; right: 0", "contain: size", "contain: size; contain-intrinsic-size: 7px 5px",
  ];
  await sizes("image of a style", Object.fromEntries(
    styles.map((style) => [style, `<img id=a src="${large}" style="${style}">`])));
  const markup = ["width=100", "height=15", "width=10 height=60", "width=50%", "width=100 height=50 style='height: auto'"];
  await sizes("image of attributes", Object.fromEntries(
    markup.map((names) => [names, `<img id=a src="${large}" ${names}>`])));
  for (const [name, html] of Object.entries({
    "2x": `<img id=a srcset="${large} 2x">`,
    "80w in 40px": `<img id=a srcset="${large} 80w" sizes=40px>`,
    "80w in 160px": `<img id=a srcset="${large} 80w" sizes=160px>`,
    "a source's size": `<picture><source srcset="${large}" width=100 height=100><img id=a src="${small}"></picture>`,
  })) {
    await run(`image of a source: ${name}`, async () => {
      await build(html);
      return `${size()} ${natural()}`;
    });
  }
  await run("image: another src", async () => {
    await build(`<img id=a src="${large}">`);
    const before = size();
    $("a").src = small;
    await settle();
    return `${before} ${size()} ${natural()}`;
  });
  await run("image: width and height without a box", async () => {
    await build(`<img id=a src="${large}" style="display: none"><img id=b src="${large}" style="width: 100px">`);
    const image = new Image(70, 80);
    const plain = new Image();
    image.src = plain.src = large;
    await settle();
    return `${attributes()} ${attributes($("b"))} ${attributes(image)} ${attributes(plain)}`;
  });

  for (const names of [
    "", "width='40' height='20'", "width='40'", "height='20'", "width='40' viewBox='0 0 1 2'", "viewBox='0 0 2 1'",
    "viewBox='0 0 1 2'", "width='50%' height='20'", "viewBox='0 0 2 1' preserveAspectRatio='none'",
  ]) {
    await run(`svg image: ${names || "no attributes"}`, async () => {
      const url = "data:image/svg+xml," + encodeURIComponent(`<svg xmlns="http://www.w3.org/2000/svg" ${names}/>`);
      work.innerHTML = "<img id=a>";
      await new Promise((resolve) => {
        $("a").onload = $("a").onerror = resolve;
        $("a").src = url;
      });
      await frame();
      return `${size()} ${natural()}`;
    });
  }

  await sizes("canvas", {
    "no attributes": "<canvas id=a></canvas>",
    "20 by 10": "<canvas id=a width=20 height=10></canvas>",
    "no width": "<canvas id=a width=0></canvas>",
    "a style's width": "<canvas id=a width=20 height=10 style='width: 40px'></canvas>",
    "a style's ratio": "<canvas id=a width=20 height=10 style='height: 50px; aspect-ratio: 1'></canvas>",
  });
  await run("canvas: another width", async () => {
    await build("<canvas id=a width=20 height=10></canvas>");
    $("a").width = 50;
    const wide = size();
    $("a").removeAttribute("height");
    return `${wide} ${size()}`;
  });

  await sizes("video", {
    "no poster": "<video id=a></video>",
    "controls": "<video id=a controls></video>",
    "a width": "<video id=a width=100></video>",
    "the ratio of its attributes": "<video id=a width=100 height=50 style='width: 60px; height: auto'></video>",
    "a poster": `<video id=a poster="${large}"></video>`,
    "a poster and a width": `<video id=a width=100 poster="${large}"></video>`,
    "a poster that fails": `<video id=a poster="${broken}"></video>`,
    "a lazy video's poster": `<video id=a loading=lazy poster="${large}"></video>`,
    "an image as its content": `<video id=a poster="${large}" style="content: url(${small})"></video>`,
    "a gradient as its content": `<video id=a style="content: linear-gradient(red, blue)"></video>`,
    "an image that fails as its content": `<video id=a style="content: url(${broken})"></video>`,
  });
  await run("video: another poster", async () => {
    await build("<video id=a></video>");
    const seen = [size()];
    for (const url of [large, small, broken, large]) {
      $("a").poster = url;
      await settle();
      seen.push(size());
    }
    $("a").removeAttribute("poster");
    await settle();
    return [...seen, size()].join(" ");
  });
  await run("video: a poster for a lazy video of the document", async () => {
    await build("<video id=a loading=lazy></video>");
    const video = $("a");
    video.poster = large;
    await settle();
    const before = size();
    video.remove();
    work.append(video);
    await settle();
    return `${before} ${size()}`;
  });

  await run("video: a source for a lazy video that waits with its poster", async () => {
    await build("<video id=a loading=lazy></video>");
    $("a").poster = large;
    await settle();
    const before = size();
    $("a").append(document.createElement("source"));
    await settle();
    return `${before} ${size()}`;
  });

  await sizes("frames and objects", {
    "iframe": "<iframe id=a></iframe>",
    "iframe without a border": "<iframe id=a frameborder=0></iframe>",
    "iframe with a width": "<iframe id=a width=100></iframe>",
    "object of an image": `<object id=a type=image/png data="${large}"></object>`,
    "object of a page": "<object id=a type=text/html data='data:text/html,x'></object>",
    "embed of an image": `<embed id=a type=image/png src="${large}">`,
    "embed of a page": "<embed id=a type=text/html src='data:text/html,x'>",
    "image button": `<input id=a type=image src="${large}">`,
    "image button with a width": `<input id=a type=image width=20 src="${large}">`,
    "image button with padding": `<input id=a type=image style="padding: 3px" src="${large}">`,
  });
  // The first read goes by the box that the button still has, and the next by the attribute.
  await run("image button: hidden just before", async () => {
    await build(`<input id=a type=image width=20 height=10 src="${large}">`);
    const seen = [attributes()];
    for (const name of ["width", "height"]) {
      $("a").style.display = "none";
      seen.push(`${name} ${$("a")[name]} ${$("a")[name]}`);
      $("a").style.display = "";
      seen.push(size());
    }
    return seen.join(" ");
  });

  await sizes("image of content", {
    "on an image": `<img id=a src="${large}" style="content: url(${small})">`,
    "on another element": `<b id=a style="content: url(${small})">x</b>`,
    "a width": `<b id=a style="content: url(${small}); display: inline-block; width: 50px">x</b>`,
    "a gradient on an image": `<img id=a src="${large}" style="content: linear-gradient(red, blue)">`,
    "a gradient on another element": "<b id=a style='content: linear-gradient(red, blue)'>x</b>",
    "a gradient on a zoomed element": "<b id=a style='content: linear-gradient(red, blue); zoom: 2'>x</b>",
    "a gradient of a pseudo-element":
      "<style>#a::before { content: linear-gradient(red, blue); display: block; width: 40px; height: 20px }</style>" +
      "<div id=a style='width: max-content'></div>",
  });
  await run("image of content: on an image that gets a density", async () => {
    await build(`<img id=a src="${small}" style="content: url(${large})">`);
    const before = size();
    $("a").srcset = `${small} 2x`;
    await settle();
    const after = size();
    $("a").style.content = "";
    await settle();
    return `${before} ${after} ${size()}`;
  });
  // The line that holds an image is as high as its font says, so only widths are read.
  for (const [name, image] of Object.entries({
    "url()": `url(${large})`,
    "image-set()": `image-set(url(${large}) 2x)`,
    "-webkit-cross-fade()": `-webkit-cross-fade(url(${large}), url(${small}), 50%)`,
  })) {
    await run(`image of a pseudo-element: ${name}`, async () => {
      await build(`<style>#a::before { content: ${image} }</style><div id=a style="width: max-content"></div>`);
      return number($("a").getBoundingClientRect().width);
    });
  }
  for (const position of ["inside", "outside"]) {
    await run(`image of a marker: ${position}`, async () => {
      await build(`<ul style="margin: 0; padding: 0; list-style: ${position} url(${large})"><li id=a>x</ul>`);
      const range = new Range();
      range.selectNodeContents($("a"));
      return number(range.getBoundingClientRect().left - $("a").getBoundingClientRect().left);
    });
  }
  await run("image of a marker: inside, with a content of its own", async () => {
    await build(`<style>.m::marker { content: "" }</style>` +
      `<ul style="margin: 0; padding: 0; list-style: inside url(${large})"><li id=a>x<li id=b class=m>x</ul>`);
    const start = (id) => {
      const range = new Range();
      range.selectNodeContents($(id));
      return number(range.getBoundingClientRect().left - $(id).getBoundingClientRect().left);
    };
    return `${start("a")} ${start("b")}`;
  });
  // Blink's image of a cross-fade tells only the first of the boxes that show it that its images are there.
  const fade = `-webkit-cross-fade(url(${large}), url(${small}), 50%)`;
  const grey = "linear-gradient(grey, grey)";
  const turn = async () => {
    work.append(Object.assign(document.createElement("style"), { textContent: "#work * { image-orientation: none }" }));
    await settle();
  };
  // An image without a size of its own has one once the box hears of a change.
  for (const [name, image] of Object.entries({
    "a gradient": grey,
    "a gradient of an image-set()": `image-set(${grey} 1x)`,
    "a cross-fade of an image-set()": `image-set(${fade} 1x)`,
    "a cross-fade of gradients of an image-set()": `image-set(-webkit-cross-fade(${grey}, ${grey}, 50%) 1x)`,
    "a paint() of an image-set()": "image-set(paint(a) 1x)",
    "a cross-fade of none": `-webkit-cross-fade(none, url(${large}), 50%)`,
    "a cross-fade of a paint()": `-webkit-cross-fade(paint(a), url(${large}), 50%)`,
  })) {
    await run(`content of another kind: ${name}`, async () => {
      await build(`<b id=a style="content: ${image}">x</b>`);
      const before = size();
      await turn();
      return `${before} ${size()}`;
    });
  }
  await run("content of another kind: a gradient, and another srcset", async () => {
    await build(`<img id=a srcset="${large} 1x" style="content: ${grey}">`);
    const seen = [size()];
    for (const srcset of [`${small} 1x`, `${small} 2x`]) {
      $("a").srcset = srcset;
      await settle();
      seen.push(size());
    }
    return seen.join(" ");
  });
  // The image of a gradient fills its pseudo-element until that gets another style, and again in a new box.
  await run("content of another kind: a gradient of a pseudo-element, and another color", async () => {
    await build(
      `<style>#a { font: 0/0 Arial } #b { display: inline-block; width: 5px; height: 5px }` +
      `#a::before { content: ${grey}; display: inline-block; width: 50px; height: 20px }</style><div id=a><i id=b></i></div>`);
    const read = () => `${size()},${$("b").offsetTop - $("a").offsetTop}`;
    const seen = [read()];
    $("a").style.color = "red";
    seen.push(read());
    $("a").style.display = "none";
    seen.push(size());
    $("a").style.display = "";
    seen.push(read());
    return seen.join(" ");
  });
  // An embed has the type of its first data: URL for good, so the second page shows the image as a document.
  for (const page of ["about:blank", "data:text/html,x"]) {
    await run(`embed of ${page} that becomes an image`, async () => {
      await build(`<embed id=a src="${page}">`);
      const before = size();
      $("a").src = large;
      await settle();
      const after = size();
      $("a").style.display = "none";
      await settle();
      $("a").style.display = "";
      await settle();
      return `${before} ${after} ${size()}`;
    });
  }
  await run("cross-fade: two elements of one rule", async () => {
    await build(`<style>.x { content: ${fade} }</style><b id=a class=x>x</b><b id=b class=x>x</b>`);
    const before = `${size()} ${size($("b"))}`;
    await turn();
    return `${before} ${size()} ${size($("b"))}`;
  });
  await run("cross-fade: two elements of rules of their own", async () => {
    await build(`<style>#a { content: ${fade} } #b { content: ${fade} }</style><b id=a>x</b><b id=b>x</b>`);
    return `${size()} ${size($("b"))}`;
  });
  await run("cross-fade: a pseudo-element with a text before it", async () => {
    await build(`<style>#a::before { content: "" ${fade} }</style><div id=a style="width: max-content"></div>`);
    return number($("a").getBoundingClientRect().width);
  });
  await run("cross-fade: a pseudo-element with another style", async () => {
    await build(`<style>#a::before { content: ${fade} }</style><div id=a style="width: max-content"></div>`);
    const before = number($("a").getBoundingClientRect().width);
    work.append(Object.assign(document.createElement("style"), { textContent: "#a::before { image-orientation: none }" }));
    await settle();
    return `${before} ${number($("a").getBoundingClientRect().width)}`;
  });
  await run("cross-fade: two markers of one list", async () => {
    await build(`<ul style="margin: 0; padding: 0; list-style: inside ${fade}"><li id=a>x<li id=b>x</ul>`);
    const start = (id) => {
      const range = new Range();
      range.selectNodeContents($(id));
      return number(range.getBoundingClientRect().left - $(id).getBoundingClientRect().left);
    };
    const before = `${start("a")} ${start("b")}`;
    await turn();
    return `${before} ${start("a")} ${start("b")}`;
  });
  const ratio = "data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 2 1'/>";
  const boxes = ["inset(5px 10px)", "inset(5px 10px); width: 100px", "inset(0 0 10px); width: 100px", "inset(25%)",
    "inset(-10px)", "xywh(5px 5px 10px 10px)", "rect(0 30px 10px 10px)", "inset(10px 0)", "inset(5px 10px); zoom: 2",
    "inset(50%)", "none"];
  await sizes("object-view-box", {
    ...Object.fromEntries(boxes.map((box) => [box, `<img id=a src="${large}" style="object-view-box: ${box}">`])),
    "an image of a ratio alone": `<img id=a src="${ratio}" style="object-view-box: inset(10px)">`,
    "an svg": '<svg id=a width=40 height=20 style="object-view-box: inset(5px)"></svg>',
    "a canvas": '<canvas id=a width=40 height=20 style="object-view-box: inset(5px)"></canvas>',
  });

  const hit = (x, y) => document.elementFromPoint(x, y).id;
  await run("image map: shapes", async () => {
    const image = (name) => `<img id=a usemap="#${name}" src="${large}" style="display: block; width: 100px; height: 100px">`;
    const areas = `<area id=rect coords=0,0,20,20><area id=circle shape=circle coords=50,50,10>
      <area id=poly shape=poly coords=80,0,100,0,100,20><area id=few coords=0,0,100>`;
    await build(`${image("m")}<map name=m>${areas}</map>`);
    const hits = () => [[10, 10], [50, 50], [42, 42], [95, 5], [85, 15], [30, 80]].map(([x, y]) => hit(x, y)).join(" ");
    const before = hits();
    document.querySelector("map").insertAdjacentHTML("afterbegin", "<area id=default shape=default>");
    return `${before} | ${hits()}`;
  });
  await run("image map: names", async () => {
    await build(`<img id=a src="${large}" style="display: block; width: 100px; height: 100px">
      <map name=one><area id=first shape=default></map><map id=two><area id=second shape=default></map>`);
    const seen = [];
    for (const name of ["#one", "x#one", "one", "#ONE", "#two", "#"]) {
      $("a").useMap = name;
      seen.push(hit(10, 10));
    }
    return seen.join(" ");
  });
  await run("video: a positioned box before one with controls", async () => {
    await build(`<div id=over style="position: absolute; width: 50px; height: 50px"></div>
      <video id=a controls style="display: block"></video>`);
    const before = hit(10, 10);
    $("a").style.position = "relative";
    return `${before} ${hit(10, 10)} ${hit(200, 10)}`;
  });
  for (const controls of ["controls", ""]) {
    await run(`video: a z-index in a grid ${controls ? "with" : "without"} controls`, async () => {
      await build(`<div style="display: grid"><video id=a ${controls} style="grid-area: 1 / 1; z-index: 2"></video>
        <div id=over style="grid-area: 1 / 1; z-index: 1"></div></div>`);
      return hit(10, 10);
    });
  }

  // The animations of #a and what it generates, and the events that it had of them.
  const animations = () => $("a").getAnimations({ subtree: true });
  const heard = [];
  for (const type of ["animationstart", "animationcancel"]) {
    work.addEventListener(type, (event) => heard.push(`${type.slice(9)}${event.pseudoElement}`));
  }
  const animate = async (keyframes, html) => {
    work.innerHTML = `<style>@keyframes move { ${keyframes} }</style>${html}`;
    const at_once = animations().length;
    heard.length = 0;
    await settle();
    return `${at_once} ${animations().length} [${heard}]`;
  };
  const tint = "from { color: red } to { color: blue }";
  const list = (image) => `<style>#a::marker { animation: move 100s }</style>
    <ul style="font-size: 0"><li id=a style="list-style: none url('${image}')"></ul>`;
  await run("animation: of a marker whose image fails", () => animate(tint, list(broken + "-marker")));
  await run("animation: of a marker whose image loads", () => animate(tint, list(large)));
  await run("animation: of a marker whose next image fails", async () => {
    const before = await animate(tint, list(large));
    $("a").style.listStyleImage = `url("${broken}-next")`;
    const at_once = animations().length;
    await settle();
    return `${before} ${at_once} ${animations().length} [${heard}]`;
  });
  const before = (image, animation = "move 100s") => `<style>
    #a::before { content: url("${image}"); display: block; animation: ${animation} }</style>
    <div id=a style="font-size: 0"></div>`;
  await run("animation: of content whose image fails", async () => animate(tint, before(broken + "-before")));
  await run("animation: that hides content of an image", async () => {
    const hide = "0%, 49% { display: block } 50%, 100% { display: none }";
    const values = [await animate(hide, before(large, "move 100s paused")), size()];
    const [animation] = animations();
    for (const time of [60000, 1000]) {
      animation.currentTime = time;
      values.push(size());
      await settle();
      values.push(size());
    }
    return `${values.join(" ")} ${animations()[0] === animation} [${heard}]`;
  });
  await run("animation: that names an image in content", async () => {
    const start = await animate(`from, to { content: url("${large}") }`, before(small, "move 100s paused"));
    return `${start} ${size()}`;
  });
  const grow = "from { width: 0 } to { width: 100px }";
  for (const [name, html] of Object.entries({
    "an image": `<img id=a src="${large}"`,
    "an image whose content fails": `<img id=a src="${large}" data-content="${broken}-image"`,
    "an element of content": `<div id=a data-content="${large}"`,
    "a video": "<video id=a",
  })) {
    await run(`animation: of the width of ${name}`, async () => {
      const content = /data-content="(.*?)"/.exec(html);
      const style = `animation: move 100s linear -50s paused${content ? `; content: url('${content[1]}')` : ""}`;
      return `${await animate(grow, `${html} style="${style}"></div>`)} ${size()}`;
    });
  }
  for (const keyword of ["revert", "revert-layer"]) {
    for (const [name, html] of Object.entries({
      "an image": `<img id=a src="${large}"`,
      "a frame": "<iframe id=a frameborder=0",
    })) {
      await run(`animation: to ${keyword} of the attributes of ${name}`, async () => {
        await animate(`from, to { width: ${keyword}; height: ${keyword} }`,
          `${html} width=44 height=33 style="animation: move 2s -1s paused"></iframe>`);
        return size();
      });
    }
  }

  return JSON.stringify(cases);
})();
