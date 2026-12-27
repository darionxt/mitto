// When an image of a data: URL is there at once because another document has it, which tests/test_page_data_images.py
// runs in the Page program and compares with what Chrome 157 gave for the same script, in
// tests/data/data_image_cases.json. An image is told by `complete` and by its natural width, which no two cases share.
// The page's `data-other` is its address at another port, a frame of which has the same renderer but another origin.
// There the page loads the images that it is asked for by a message. The value is the record as JSON.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  // GIFs of one color, whose size and comment set them apart.
  const gif = (width, name) => "data:image/gif;base64," + btoa(`GIF89a${String.fromCharCode(width)}\0\x02\0\x80\0\0` +
    `\xff\xff\xff\0\0\0!\xfe${String.fromCharCode(name.length)}${name}\0,\0\0\0\0\x01\0\x01\0\0\x02\x02D\x01\0;`);
  const look = (image) => `${image.complete} ${image.naturalWidth}`;
  const loaded = (image) => new Promise((resolve) => (image.onload = image.onerror = (event) => resolve(event.type)));
  const add = (doc, src, attributes = {}) => {
    const image = doc.createElement("img");
    for (const [name, value] of Object.entries(attributes)) {
      image.setAttribute(name, value);
    }
    image.src = src;
    doc.body.append(image);
    return image;
  };
  const frame = (attributes = {}) => new Promise((resolve) => {
    const element = document.createElement("iframe");
    for (const [name, value] of Object.entries(attributes)) {
      element.setAttribute(name, value);
    }
    if (!attributes.src) {
      element.srcdoc ||= "<!DOCTYPE html><body>";
    }
    element.onload = () => resolve(element);
    work.append(element);
  });
  const record = async (name, f) => {
    work.textContent = "";
    try {
      cases[name] = String(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  // The first image of a URL, before and after its load.
  const once = async (doc, src) => {
    const image = add(doc, src);
    const first = look(image);
    await loaded(image);
    return `${first} then ${look(image)}`;
  };
  await record("one document", async () => {
    const src = gif(3, "one");
    return [await once(document, src), look(add(document, src))].join("; ");
  });
  await record("a frame after its page", async () => {
    const src = gif(4, "page");
    const { contentDocument } = await frame();
    return [await once(document, src), look(add(contentDocument, src)), look(add(contentDocument, src))].join("; ");
  });
  await record("a page after its frame", async () => {
    const src = gif(5, "frame");
    const { contentDocument } = await frame();
    return [await once(contentDocument, src), look(add(document, src))].join("; ");
  });
  await record("a frame after another", async () => {
    const src = gif(6, "sibling");
    const [a, b] = [await frame(), await frame()];
    return [await once(a.contentDocument, src), look(add(b.contentDocument, src))].join("; ");
  });
  await record("innerHTML in a frame", async () => {
    const src = gif(7, "html");
    const { contentDocument } = await frame();
    const first = await once(document, src);
    contentDocument.body.innerHTML = `<img src="${src}">`;
    return [first, look(contentDocument.body.firstChild), contentDocument.body.firstChild.width].join("; ");
  });
  await record("another fragment", async () => {
    const src = gif(8, "fragment");
    const { contentDocument } = await frame();
    return [await once(document, src), look(add(contentDocument, src + "#a")),
      look(add(document, src + "#b"))].join("; ");
  });
  await record("crossorigin", async () => {
    const src = gif(9, "cors");
    const { contentDocument } = await frame();
    return [await once(document, src), look(add(contentDocument, src, { crossorigin: "" })),
      look(add(document, src, { crossorigin: "" }))].join("; ");
  });
  await record("lazy", async () => {
    const src = gif(10, "lazy");
    const { contentDocument } = await frame();
    return [await once(document, src), look(add(contentDocument, src, { loading: "lazy" }))].join("; ");
  });
  await record("while the first one loads", async () => {
    const src = gif(11, "loading");
    const { contentDocument } = await frame();
    const first = add(document, src);
    const second = add(contentDocument, src);
    const looks = [look(first), look(second)];
    await Promise.all([loaded(first), loaded(second)]);
    return [...looks, look(first), look(second)].join("; ");
  });
  await record("one that is no image", async () => {
    const src = "data:image/gif;base64,AAAA";
    const { contentDocument } = await frame();
    return [await once(document, src), look(add(contentDocument, src)), look(add(document, src))].join("; ");
  });
  await record("the image has gone", async () => {
    const src = gif(13, "removed");
    const { contentDocument } = await frame();
    const first = await once(contentDocument, src);
    contentDocument.body.textContent = "";
    return [first, look(add(document, src))].join("; ");
  });
  await record("a sandboxed frame", async () => {
    const src = gif(14, "sandbox");
    const first = await once(document, src);
    const said = new Promise((resolve) => {
      addEventListener("message", (event) => resolve(event.data), { once: true });
    });
    await frame({ sandbox: "allow-scripts", srcdoc: `<!DOCTYPE html><body><script>
      const image = new Image();
      image.src = "${src}";
      parent.postMessage(image.complete + " " + image.naturalWidth, "*");
      </script>` });
    return [first, await said].join("; ");
  });
  await record("events", async () => {
    const src = gif(15, "events");
    const { contentDocument } = await frame();
    await once(document, src);
    const image = add(contentDocument, src);
    const log = [look(image)];
    image.onload = () => log.push("load");
    queueMicrotask(() => log.push("microtask"));
    await new Promise((resolve) => setTimeout(resolve, 100));
    return log.join("; ");
  });
  await record("a style's image", async () => {
    const src = gif(16, "style");
    const { contentDocument } = await frame();
    work.insertAdjacentHTML("beforeend", `<div style='width: 20px; height: 20px; background: url("${src}")'></div>`);
    await new Promise((resolve) => setTimeout(resolve, 200));
    return [look(add(contentDocument, src)), look(add(document, src))].join("; ");
  });
  // What a frame of another origin says of an image of `src` with each of the attributes, one after the other's load.
  const ask = (element, src, attributes) => new Promise((resolve) => {
    addEventListener("message", (event) => resolve(event.data), { once: true });
    element.contentWindow.postMessage([src, attributes], "*");
  });
  await record("a frame of another origin", async () => {
    const src = gif(17, "origin");
    const element = await frame({ src: work.dataset.other });
    return [await once(document, src),
      await ask(element, src, [{}, { crossorigin: "" }, { crossorigin: "" }, {}])].join("; ");
  });
  await record("a page after a frame of another origin", async () => {
    const src = gif(18, "second");
    const element = await frame({ src: work.dataset.other });
    const first = await ask(element, src, [{}]);
    const image = add(document, src, { crossorigin: "" });
    const second = look(image);
    await loaded(image);
    return [first, second, look(image), look(add(document, src, { crossorigin: "" })), look(add(document, src))]
      .join("; ");
  });
  await record("a frame of another origin alone", async () => {
    const src = gif(19, "alone");
    const element = await frame({ src: work.dataset.other });
    return ask(element, src, [{ crossorigin: "" }, { crossorigin: "" }, {}]);
  });
  return JSON.stringify(cases);
})()
