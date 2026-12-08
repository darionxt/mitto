// An <input type=image>'s image, which tests/test_page_input_image.py runs in a Page that a Session opened and compares
// with what Chrome 157 gave for the same script on tests/data/input_image_page.html, in
// tests/data/input_image_cases.json: the markup's inputs and the window's load, a src set before and after insertion, a
// type that becomes image or stops being one, the width and height that a script reads, a src that changes or goes,
// failed, missing and non-image responses, alt changes, the lines of the request beside an img's, a copy, a move to
// another document, the Resource Timing entry, empty alternative text, a shadow host's child that no slot takes, a
// type that a DOMContentLoaded listener makes image and an object that falls back. The server logs each request's
// lines, which /log gives. Its value is the record as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = await f();
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  // After the next frame, whose lifecycle update Chrome attaches layout objects in.
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
  // The load and error events of `target` from now: the first, and those that follow it within a second, or none in
  // `ms`.
  const events = (target, ms = 2500) =>
    new Promise((resolve) => {
      const seen = [];
      const done = () => {
        target.removeEventListener("load", note);
        target.removeEventListener("error", note);
        resolve(seen);
      };
      let timer = setTimeout(done, ms);
      const note = (event) => {
        seen.push(event.type);
        clearTimeout(timer);
        timer = setTimeout(done, 1000);
      };
      target.addEventListener("load", note);
      target.addEventListener("error", note);
    });
  // What the server logged of each request whose path has `part`, without the page's origin.
  const logged = async (part) => {
    const log = await (await fetch("/log")).json();
    return log
      .filter((entry) => entry.path.includes(part))
      .map((entry) => {
        const out = {};
        for (const [name, value] of Object.entries(entry)) {
          out[name] = typeof value === "string" ? value.replace(location.origin, "<origin>") : value;
        }
        return out;
      });
  };
  const requests = async (part) => (await logged(part)).length;
  // Until the server has logged a request whose path has `part`, which it holds if its query has "held".
  const received = async (part) => {
    for (let i = 0; i < 500 && (await requests(part)) === 0; i++) await wait(10);
  };
  // The server answers the requests that it holds whose paths have `part`.
  const release = (part) => fetch("/release?" + part);
  // A new input with `attributes`, set in their order.
  const input = (attributes = {}) => {
    const element = document.createElement("input");
    for (const [name, value] of Object.entries(attributes)) element.setAttribute(name, value);
    return element;
  };
  const size = (element) => element.width + "x" + element.height;

  await run("markup_events_and_the_window_load", () => {
    const at = order.indexOf("window load");
    const result = {};
    for (const id of ["m1", "m2", "m3", "m4", "m5", "m6", "m7", "m8", "m9", "m10"]) {
      const heard = order.map((entry, i) => [entry, i]).filter(([entry]) => entry.startsWith(id + " "));
      result[id] = heard.map(
        ([entry, i]) => entry.slice(id.length + 1) + (i < at ? " before" : " after") + " window load",
      );
    }
    return result;
  });
  await run("markup_requests", async () => {
    const result = {};
    for (const id of ["m1", "m2", "m3", "m5", "m9", "m10"]) result[id] = await requests("/img/" + id + "-");
    result.m6 = await requests("/text/m6");
    return result;
  });
  await run("markup_sizes", () =>
    ["m1", "m2", "m3", "m5", "m10"].map((id) => id + " " + size(document.getElementById(id))));
  await run("src_set_after_insertion_and_a_frame", async () => {
    // Its alt text shows until the image loads, which then shows, and loads again.
    const element = input({type: "image"});
    document.body.append(element);
    await frame();
    const seen = events(element);
    element.src = "/img/c1-5x3.png";
    const result = {events: await seen, size: size(element), requests: await requests("/img/c1-")};
    element.remove();
    return result;
  });
  await run("inserted_while_loading", async () => {
    const element = input({type: "image"});
    const seen = events(element);
    element.src = "/img/c11-2x2.png?held";
    await received("/img/c11-");
    document.body.append(element);
    await frame();
    await release("/img/c11-");
    const result = {events: await seen, size: size(element), requests: await requests("/img/c11-")};
    element.remove();
    return result;
  });
  await run("inserted_once_loaded", async () => {
    const element = input({type: "image"});
    let seen = events(element);
    element.src = "/img/c12-2x2.png";
    const loaded = await seen;
    seen = events(element);
    document.body.append(element);
    const result = {loaded, inserted: await seen, requests: await requests("/img/c12-")};
    element.remove();
    return result;
  });
  await run("src_set_on_a_detached_input", async () => {
    const element = input({type: "image"});
    const seen = events(element);
    element.src = "/img/c2-6x4.png";
    return {events: await seen, size: size(element), requests: await requests("/img/c2-")};
  });
  await run("src_then_type_on_a_detached_input_then_inserted", async () => {
    const element = input({src: "/img/c3-2x3.png"});
    let seen = events(element, 1500);
    element.type = "image";
    const detached = {events: await seen, requests: await requests("/img/c3-")};
    seen = events(element);
    document.body.append(element);
    const inserted = {events: await seen, size: size(element), requests: await requests("/img/c3-")};
    element.remove();
    return {detached, inserted};
  });
  await run("src_then_type_while_connected", async () => {
    const element = input({src: "/img/c4-3x3.png"});
    document.body.append(element);
    const seen = events(element);
    element.type = "image";
    const result = {events: await seen, size: size(element), requests: await requests("/img/c4-")};
    element.remove();
    return result;
  });
  await run("src_then_type_while_display_none", async () => {
    const element = input({src: "/img/c5-3x3.png", style: "display:none"});
    document.body.append(element);
    const seen = events(element, 1500);
    element.type = "image";
    const result = {events: await seen, requests: await requests("/img/c5-")};
    element.remove();
    return result;
  });
  await run("type_leaves_image_while_loading", async () => {
    const element = input({type: "image"});
    document.body.append(element);
    const seen = events(element);
    element.src = "/img/c6-2x2.png?held";
    await received("/img/c6-");
    element.type = "text";
    await release("/img/c6-");
    const result = {events: await seen, size: size(element), requests: await requests("/img/c6-")};
    element.remove();
    return result;
  });
  await run("src_of_an_input_that_left_image", async () => {
    const element = input({type: "image", src: "/img/c7-2x2.png"});
    await events(element);
    document.body.append(element);
    element.type = "text";
    const seen = events(element, 1500);
    element.src = "/img/c7b-3x3.png";
    const result = {events: await seen, requests: await requests("/img/c7b-")};
    element.remove();
    return result;
  });
  await run("type_back_to_image", async () => {
    const element = input({type: "image"});
    document.body.append(element);
    let seen = events(element);
    element.src = "/img/c9-2x2.png?waiting";
    const first = await seen;
    element.type = "text";
    seen = events(element, 1500);
    element.type = "image";
    const result = {first, again: await seen, size: size(element), requests: await requests("/img/c9-")};
    element.remove();
    return result;
  });
  await run("src_changes_while_loading", async () => {
    const element = input({type: "image"});
    document.body.append(element);
    const seen = events(element);
    element.src = "/img/c8-2x2.png?held";
    await received("/img/c8-");
    element.src = "/img/c8b-3x4.png";
    const result = {
      events: await seen,
      size: size(element),
      first: await requests("/img/c8-"),
      second: await requests("/img/c8b-"),
    };
    await release("/img/c8-");
    element.remove();
    return result;
  });
  await run("src_removed_after_load", async () => {
    const element = input({type: "image", src: "/img/c10-2x2.png"});
    const first = await events(element);
    const seen = events(element, 1500);
    element.removeAttribute("src");
    return {first, removed: await seen, size: size(element)};
  });
  await run("empty_blank_and_unresolvable_src", async () => {
    const result = {};
    for (const [name, value] of [["empty", ""], ["blank", "  "], ["unresolvable", "http://[/"]]) {
      const element = input({type: "image"});
      const seen = events(element, 1500);
      element.src = value;
      result[name] = {events: await seen, size: size(element)};
    }
    return result;
  });
  await run("responses", async () => {
    const result = {};
    for (const [name, path] of [["404 png", "/img/r1-2x2-404.png"], ["404 text", "/text/r2"], ["html", "/html/r3"]]) {
      const element = input({type: "image"});
      const seen = events(element);
      element.src = path;
      result[name] = {events: await seen, size: size(element)};
    }
    return result;
  });
  await run("width_and_height_of_a_detached_input", async () => {
    const element = input({type: "image", width: "10", height: "x"});
    const before = size(element);
    const seen = events(element);
    element.src = "/img/w1-3x2.png";
    const loaded = await seen;
    const after = size(element);
    element.width = 12;
    const set = [size(element), element.getAttribute("width")];
    element.removeAttribute("width");
    element.removeAttribute("height");
    return {before, loaded, after, set, unset: size(element)};
  });
  await run("alt_changes", async () => {
    const element = input({type: "image", alt: "first", src: "/text/a1"});
    const first = await events(element);
    document.body.append(element);
    const seen = events(element, 1000);
    element.alt = "second";
    const result = {first, changed: await seen, alt: element.alt, requests: await requests("/text/a1")};
    element.remove();
    return result;
  });
  await run("lines_of_its_request_beside_an_img_s", async () => {
    const element = input({type: "image"});
    let seen = events(element);
    element.src = "/img/h1-2x2.png";
    await seen;
    const image = document.createElement("img");
    document.body.append(image);
    seen = events(image);
    image.src = "/img/h2-2x2.png";
    await seen;
    image.remove();
    const [ofInput] = await logged("/img/h1-");
    const [ofImage] = await logged("/img/h2-");
    delete ofInput.path;
    delete ofImage.path;
    return {input: ofInput, sameAsImg: JSON.stringify(ofInput) === JSON.stringify(ofImage)};
  });
  await run("request_attributes", async () => {
    const result = {};
    const attributes = [
      ["crossorigin", {crossorigin: "anonymous"}],
      ["referrerpolicy", {referrerpolicy: "no-referrer"}],
      ["lazy", {loading: "lazy"}],
    ];
    for (const [name, more] of attributes) {
      const element = input({type: "image", ...more});
      const seen = events(element);
      element.src = "/img/x-" + name + "-2x2.png";
      const fired = await seen;
      const [line] = await logged("/img/x-" + name + "-");
      result[name] = {events: fired, mode: line ? line.mode : "none", referer: line ? line.referer : "none"};
    }
    return result;
  });
  await run("resource_timing", async () => {
    const element = input({type: "image"});
    const seen = events(element);
    element.src = "/img/rt-2x2.png";
    await seen;
    const entry = performance.getEntriesByName(new URL("/img/rt-2x2.png", location.href).href)[0];
    return entry ? entry.initiatorType : "none";
  });
  await run("copy_of_a_loaded_input", async () => {
    const element = input({type: "image", src: "/img/k1-4x4.png"});
    const first = await events(element);
    const copy = element.cloneNode();
    const seen = events(copy);
    return {first, copy: await seen, size: size(copy), requests: await requests("/img/k1-")};
  });
  await run("moved_to_another_document_while_loading", async () => {
    const element = input({type: "image"});
    document.body.append(element);
    const seen = events(element);
    element.src = "/img/d1-2x2.png?held";
    await received("/img/d1-");
    const other = document.implementation.createHTMLDocument("");
    other.body.append(element);
    await release("/img/d1-");
    return {events: await seen, size: size(element), requests: await requests("/img/d1-")};
  });
  await run("empty_alt_text_and_src_set_after_insertion_and_a_frame", async () => {
    // Without alt text it keeps its image, so it does not load again once the image shows.
    const result = {};
    const variants = [
      ["empty alt", {alt: ""}],
      ["empty title", {title: ""}],
      ["empty value", {value: ""}],
      ["empty alt over a title", {alt: "", title: "t"}],
      ["title", {title: "t"}],
    ];
    for (const [i, [name, more]] of variants.entries()) {
      const element = input({type: "image", ...more});
      document.body.append(element);
      await frame();
      const seen = events(element);
      element.src = "/img/e" + i + "-2x2.png";
      result[name] = await seen;
      element.remove();
    }
    return result;
  });
  // A connected host's child that no slot takes, which gets no layout object.
  const unslotted = (element) => {
    const host = document.createElement("div");
    host.attachShadow({mode: "open"});
    host.append(element);
    document.body.append(host);
    return host;
  };
  await run("unslotted_input_whose_type_becomes_image", async () => {
    const element = input({src: "/img/u1-2x2.png"});
    const host = unslotted(element);
    await frame();
    const seen = events(element, 1500);
    element.type = "image";
    const result = {events: await seen, requests: await requests("/img/u1-")};
    host.remove();
    return result;
  });
  await run("loaded_input_inserted_unslotted", async () => {
    const element = input({type: "image"});
    let seen = events(element);
    element.src = "/img/u2-2x2.png";
    const loaded = await seen;
    seen = events(element, 1500);
    const host = unslotted(element);
    const result = {loaded, inserted: await seen, requests: await requests("/img/u2-")};
    host.remove();
    return result;
  });
  await run("unslotted_input_then_slotted", async () => {
    const element = input({src: "/img/u3-2x2.png"});
    const host = unslotted(element);
    element.type = "image";
    await frame();
    const seen = events(element, 1500);
    host.shadowRoot.append(document.createElement("slot"));
    const result = {events: await seen, requests: await requests("/img/u3-")};
    host.remove();
    return result;
  });
  await run("type_made_image_by_a_domcontentloaded_listener", async () => {
    // The layout tree update after DOMContentLoaded loads its image, which the frame's load then waits for.
    const iframe = document.createElement("iframe");
    iframe.srcdoc =
      "<script>window.heard = []; addEventListener('DOMContentLoaded', () => {" +
      " const i = document.getElementById('q');" +
      " i.onload = i.onerror = (e) => heard.push('input ' + e.type); i.type = 'image'; });" +
      " addEventListener('load', () => heard.push('window load'));<\/script>" +
      "<input id='q' src='/img/q1-2x2.png?waiting'>";
    await new Promise((resolve) => {
      iframe.onload = resolve;
      document.body.append(iframe);
    });
    await wait(1500);
    const result = {heard: iframe.contentWindow.heard.slice(), requests: await requests("/img/q1-")};
    iframe.remove();
    return result;
  });
  await run("image_button_in_an_object_that_falls_back", async () => {
    // An object that loads lays out none of its children, until its 404 shows them.
    const object = document.createElement("object");
    object.data = "/text/o1?waiting";
    const element = input({src: "/img/o1-2x2.png"});
    object.append(element);
    document.body.append(object);
    await frame();
    const seen = events(element);
    element.type = "image";
    const result = {events: await seen, requests: await requests("/img/o1-")};
    object.remove();
    return result;
  });
  return JSON.stringify(cases);
})()
