// What the stream methods of the HTML-setting methods give, which
// tests/test_page_stream_html.py runs in the Page program and compares with
// what Chrome 157 gave for the same script, in
// tests/data/stream_html_cases.json: streamHTML(), streamAppendHTML() and
// streamPrependHTML() of an element, a template and a shadow root,
// streamBeforeHTML(), streamAfterHTML() and streamReplaceWithHTML() of an
// element and of character data, safe and unsafe, the stream they give, what
// each piece written to it makes and when, the errors of the methods and of
// their writes, an abort, declarative shadow roots, custom elements and
// patching templates, and with runScripts the markup's own scripts. Its value
// is a promise for the record as JSON, each case's value or error by name.
// The scripts that come from elsewhere, which a page of the Page program
// cannot load, are tests/stream_script_cases.js's.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object") return JSON.stringify(value);
    return typeof value + ":" + String(value);
  };
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = show(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  // What a promise settles with, without throwing.
  const settled = (promise) => promise.then(
      (value) => "fulfilled " + show(value),
      (e) => "rejected " + e.name + ": " + e.message);
  // Writes each piece, in turn, and closes the stream; gives what `read`
  // reads after each write and after the close.
  const pour = async (stream, pieces, read) => {
    const writer = stream.getWriter();
    const seen = [];
    for (const piece of pieces) {
      await writer.write(piece);
      seen.push(read());
    }
    await writer.close();
    seen.push(read());
    return seen;
  };
  const dirty = '<b onclick="x()">b</b><script>window.ranStream = 1<\/script><i>i</i>';
  const host = () => {
    const div = document.createElement("div");
    div.innerHTML = "<p>1</p><p>2</p>";
    return div;
  };

  await run("members", () => [
    typeof Element.prototype.streamHTML, typeof Element.prototype.streamHTMLUnsafe,
    typeof Element.prototype.streamAppendHTML, typeof Element.prototype.streamPrependHTMLUnsafe,
    typeof Element.prototype.streamBeforeHTML, typeof Element.prototype.streamReplaceWithHTMLUnsafe,
    typeof ShadowRoot.prototype.streamHTML, typeof ShadowRoot.prototype.streamBeforeHTML,
    typeof CharacterData.prototype.streamAfterHTML, typeof CharacterData.prototype.streamHTML,
    typeof DocumentType.prototype.streamBeforeHTML, typeof Document.prototype.streamHTML,
    Element.prototype.streamHTML.length, Element.prototype.streamAfterHTMLUnsafe.length]);
  await run("stream", () => {
    const d = host();
    const s = d.streamAppendHTML();
    const t = d.streamAppendHTML();
    const writer = s.getWriter();
    return [Object.prototype.toString.call(s), s instanceof WritableStream, s === t, s.locked,
            writer.desiredSize];
  });

  for (const method of ["streamHTML", "streamHTMLUnsafe", "streamAppendHTML", "streamAppendHTMLUnsafe",
                        "streamPrependHTML", "streamPrependHTMLUnsafe"]) {
    await run(method, async () => {
      const d = host();
      const s = d[method]();
      const before = d.innerHTML;
      return [before, ...await pour(s, ["<u>a", "</u>", dirty], () => d.innerHTML)];
    });
    await run(method + " config", async () => {
      const d = host();
      return pour(d[method]({sanitizer: {elements: ["i", "u"]}}), [dirty, "<u>u</u>"], () => d.innerHTML);
    });
    await run(method + " template", async () => {
      const t = document.createElement("template");
      t.innerHTML = "<p>1</p>";
      const seen = await pour(t[method](), ["<b>b</b>"], () => t.innerHTML);
      return [t.childNodes.length, ...seen];
    });
    await run(method + " shadow root", async () => {
      const r = document.createElement("div").attachShadow({mode: "open"});
      r.innerHTML = "<p>1</p>";
      return pour(r[method](), ["<b>b", "</b>", dirty], () => r.innerHTML);
    });
  }

  for (const method of ["streamBeforeHTML", "streamBeforeHTMLUnsafe", "streamAfterHTML",
                        "streamAfterHTMLUnsafe", "streamReplaceWithHTML", "streamReplaceWithHTMLUnsafe"]) {
    await run(method, async () => {
      const d = host();
      const s = d.firstChild[method]();
      const before = d.innerHTML;
      return [before, ...await pour(s, ["<u>a", "</u>", dirty], () => d.innerHTML)];
    });
    await run(method + " text", async () => {
      const d = host();
      return pour(d.firstChild.firstChild[method](), ["<b>b</b>"], () => d.innerHTML);
    });
    await run(method + " comment in shadow root", async () => {
      const r = document.createElement("div").attachShadow({mode: "open"});
      r.append(document.createComment("c"), document.createElement("p"));
      return pour(r.firstChild[method](), ["<b>b</b>"], () => r.innerHTML);
    });
    await run(method + " template contents", async () => {
      const t = document.createElement("template");
      t.innerHTML = "<p>1</p>";
      return pour(t.content.firstChild[method](), ["<b>b</b>"], () => t.innerHTML);
    });
    await run(method + " no parent", () => document.createElement("p")[method]());
    await run(method + " template child", () => {
      const t = document.createElement("template");
      t.appendChild(document.createElement("p"));
      return t.firstChild[method]();
    });
    await run(method + " document child", () => document.documentElement[method]());
    await run(method + " fragment child", () => {
      const f = document.createDocumentFragment();
      f.append(document.createElement("p"));
      return f.firstChild[method]();
    });
  }

  await run("script element", () => {
    const s = document.createElement("script");
    return [String(s.streamHTMLUnsafe()), s.streamAppendHTML()];
  });
  await run("svg script element", () =>
    document.createElementNS("http://www.w3.org/2000/svg", "script").streamHTML());
  await run("child of script", async () => {
    const s = document.createElement("script");
    s.append("x");
    return pour(s.firstChild.streamAfterHTMLUnsafe(), ["<b>b</b>"], () => s.innerHTML);
  });
  await run("bad config", () => host().streamHTML({sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  await run("bad config keeps children", () => {
    const d = host();
    try {
      d.streamHTML({sanitizer: {elements: ["a"], removeElements: ["b"]}});
    } catch (e) {
    }
    return d.innerHTML;
  });
  await run("replaceWith removes at once", () => {
    const d = host();
    const p = d.firstChild;
    d.firstChild.streamReplaceWithHTML();
    return [d.innerHTML, p.parentNode];
  });

  await run("symbol", async () => {
    const d = host();
    const writer = d.streamAppendHTML().getWriter();
    await writer.write("<b>1</b>");
    const symbol = await settled(writer.write(Symbol("s")));
    const after = await settled(writer.write("<i>2</i>"));
    return [symbol, after, d.innerHTML];
  });
  await run("throwing toString", async () => {
    const d = host();
    const writer = d.streamAppendHTML().getWriter();
    const thrown = await settled(writer.write({toString() { throw new RangeError("no"); }}));
    return [thrown, await settled(writer.closed), d.innerHTML];
  });
  await run("number and object", async () => {
    const d = document.createElement("div");
    return pour(d.streamAppendHTML(), [1, {toString: () => "<b>x</b>"}, null], () => d.innerHTML);
  });
  await run("ref node moved", async () => {
    const d = host();
    const writer = d.firstChild.streamBeforeHTML().getWriter();
    await writer.write("<b>1</b>");
    d.lastChild.after(d.firstChild.nextSibling);
    const moved = await settled(writer.write("<i>2</i>"));
    return [moved, d.innerHTML];
  });
  await run("ref node removed", async () => {
    const d = host();
    const p = d.firstChild;
    const writer = p.streamAfterHTML().getWriter();
    d.removeChild(p.nextSibling);
    const moved = await settled(writer.write("<i>2</i>"));
    return [moved, d.innerHTML];
  });
  await run("prepend ref node removed", async () => {
    const d = host();
    const writer = d.streamPrependHTML().getWriter();
    d.firstChild.remove();
    return [await settled(writer.write("<i>2</i>")), d.innerHTML];
  });
  await run("abort", async () => {
    const d = host();
    const writer = d.streamAppendHTML().getWriter();
    await writer.write("<ul><li>1");
    const aborted = await settled(writer.abort("why"));
    return [aborted, d.innerHTML, await settled(writer.closed)];
  });
  await run("close leaves open elements", async () => {
    const d = document.createElement("div");
    return pour(d.streamAppendHTML(), ["<table><tr><td>1", "<p>2"], () => d.innerHTML);
  });

  await run("split tokens", async () => {
    const d = document.createElement("div");
    return pour(d.streamAppendHTMLUnsafe(), ["<di", "v cla", "ss=a>x", "y</d", "iv><!-", "- c --", ">&am", "p;z"],
                () => d.innerHTML);
  });
  await run("text joins", async () => {
    const d = document.createElement("div");
    d.append("a");
    const seen = await pour(d.streamAppendHTML(), ["b", "c"], () => d.childNodes.length);
    return [d.textContent, ...seen];
  });
  await run("prepend text joins", async () => {
    const d = document.createElement("div");
    d.append("a", document.createElement("b"));
    await pour(d.streamPrependHTML(), ["x", "y"], () => 0);
    return [d.childNodes.length, d.firstChild.data];
  });
  await run("foster parenting", async () => {
    const d = document.createElement("div");
    return pour(d.streamAppendHTMLUnsafe(), ["<table>a<tr><td>1</td>b</tr>", "c</table>"], () => d.innerHTML);
  });
  await run("textarea context", async () => {
    const t = document.createElement("textarea");
    await pour(t.streamHTML(), ["<b>x</b>", "&lt;"], () => 0);
    return [t.childNodes.length, t.textContent];
  });
  await run("style context", async () => {
    const s = document.createElement("style");
    await pour(s.streamAppendHTMLUnsafe(), ["<b>x</b>"], () => 0);
    return [s.childNodes.length, s.textContent];
  });
  await run("table context", async () => {
    const t = document.createElement("table");
    return pour(t.streamAppendHTMLUnsafe(), ["<tr><td>1</td></tr>x"], () => t.innerHTML);
  });
  await run("svg context", async () => {
    const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
    await pour(svg.streamAppendHTMLUnsafe(), ["<circle/><p>x</p>"], () => 0);
    return [...svg.childNodes].map((n) => [n.nodeName, n.namespaceURI]);
  });
  await run("noscript context", async () => {
    const n = document.createElement("noscript");
    await pour(n.streamAppendHTMLUnsafe(), ["<b>x</b>"], () => 0);
    return [n.childNodes.length, n.firstChild.nodeName];
  });
  await run("html and body tags", async () => {
    const d = document.createElement("div");
    return pour(d.streamHTMLUnsafe(), ["<html a=1><head><title>t</title></head><body b=2>x</body></html>"],
                () => d.innerHTML);
  });

  await run("declarative shadow root", async () => {
    const d = document.createElement("div");
    await pour(d.streamHTMLUnsafe(),
               ['<p><template shadowrootmode="open"><b>s</b>', "</template>x</p>"], () => 0);
    const p = d.firstChild;
    return [d.innerHTML, p.shadowRoot && p.shadowRoot.innerHTML];
  });
  await run("declarative shadow root safe", async () => {
    const d = document.createElement("div");
    await pour(d.streamHTML(), ['<p><template shadowrootmode="open"><b>s</b></template>x</p>'], () => 0);
    return [d.innerHTML, d.firstChild.shadowRoot];
  });
  await run("declarative shadow root at the top", async () => {
    const d = document.createElement("div");
    await pour(d.streamHTMLUnsafe(), ['<template shadowrootmode="open"><b>s</b></template>'], () => 0);
    return [d.innerHTML, d.shadowRoot];
  });

  await run("custom element", async () => {
    const log = [];
    class StreamedElement extends HTMLElement {
      constructor() { super(); log.push("constructed " + this.isConnected); }
      connectedCallback() { log.push("connected " + this.textContent); }
    }
    customElements.define("x-streamed", StreamedElement);
    const d = document.createElement("div");
    document.body.append(d);
    const writer = d.streamAppendHTMLUnsafe().getWriter();
    await writer.write("<x-streamed>1");
    log.push("written");
    await writer.write("</x-streamed>");
    await writer.close();
    d.remove();
    return [log, d.firstChild instanceof StreamedElement];
  });
  await run("custom element disconnected", async () => {
    customElements.define("x-unconnected", class extends HTMLElement {});
    const d = document.createElement("div");
    await pour(d.streamAppendHTMLUnsafe(), ["<x-unconnected></x-unconnected>"], () => 0);
    return [d.firstChild.constructor.name, customElements.get("x-unconnected") === d.firstChild.constructor];
  });
  await run("scoped registry", async () => {
    const registry = new CustomElementRegistry();
    class Scoped extends HTMLElement {}
    registry.define("x-stream-scoped", Scoped);
    const h = document.createElement("div");
    document.body.append(h);
    const r = h.attachShadow({mode: "open", customElementRegistry: registry});
    await pour(r.streamAppendHTMLUnsafe(), ["<x-stream-scoped></x-stream-scoped>"], () => 0);
    await pour(r.firstChild.streamAfterHTMLUnsafe(), ["<x-stream-scoped></x-stream-scoped>"], () => 0);
    h.remove();
    return [...r.children].map((e) => [e instanceof Scoped, e.customElementRegistry === registry]);
  });
  await run("template contents registry", async () => {
    customElements.define("x-stream-inert", class extends HTMLElement {});
    const t = document.createElement("template");
    await pour(t.streamAppendHTMLUnsafe(), ["<x-stream-inert></x-stream-inert>"], () => 0);
    const e = t.content.firstChild;
    return [e.constructor.name, e.customElementRegistry];
  });

  await run("patching template", async () => {
    const d = document.createElement("div");
    return pour(d.streamAppendHTMLUnsafe(),
                ['<div><?start name="p">Old<?end> content</div><templ', 'ate for="p">New</template>'],
                () => d.innerHTML);
  });
  await run("patching template safe", async () => {
    const d = document.createElement("div");
    return pour(d.streamAppendHTML(), ['<div><?start name="p">Old<?end></div><template for="p">New</template>'],
                () => d.innerHTML);
  });

  await run("ref node moved by a callback", async () => {
    const d = document.createElement("div");
    const other = document.createElement("section");
    d.innerHTML = "<p>ref</p>";
    other.append("t");
    document.body.append(d, other);
    const ref = d.firstChild;
    customElements.define("x-stream-mover", class extends HTMLElement {
      connectedCallback() {
        if (this.parentNode === d) other.append(ref);
      }
    });
    const writer = ref.streamBeforeHTMLUnsafe().getWriter();
    const first = await settled(writer.write("<b>1</b><x-stream-mover></x-stream-mover><i>2</i>tail"));
    const next = await settled(writer.write("<u>3</u>"));
    d.remove();
    other.remove();
    return [first, next, d.innerHTML, other.innerHTML];
  });
  await run("child of an unwrapped element", async () => {
    const log = [];
    class StreamKept extends HTMLElement {
      constructor() { super(); log.push("constructed"); }
    }
    customElements.define("x-stream-kept", StreamKept);
    const d = document.createElement("div");
    document.body.append(d);
    await pour(d.streamAppendHTML({sanitizer: {elements: ["x-stream-kept"], replaceWithChildrenElements: ["section"]}}),
               ["<section><x-stream-kept>k</x-stream-kept></section>"], () => 0);
    const e = d.firstChild;
    d.remove();
    return [d.innerHTML, log, e.ownerDocument === document, e instanceof StreamKept];
  });
  await run("registry taken at the start", async () => {
    const h = document.createElement("div");
    document.body.append(h);
    const r = h.attachShadow({mode: "open", customElementRegistry: null});
    const before = r.customElementRegistry;
    const writer = r.streamAppendHTMLUnsafe().getWriter();
    const registry = new CustomElementRegistry();
    let constructed = 0;
    registry.define("x-stream-late", class extends HTMLElement {
      constructor() { super(); constructed++; }
    });
    registry.initialize(r);
    await writer.write("<x-stream-late></x-stream-late>");
    await writer.close();
    const e = r.firstChild;
    h.remove();
    return [before === null, constructed, e.customElementRegistry === registry, r.customElementRegistry === registry];
  });

  // runScripts: the scripts that a stream parses run as Chrome's parser runs
  // them. They log into window.streamLog.
  const tasks = (n) => new Promise((resolve) => {
    const next = (left) => left ? setTimeout(() => next(left - 1), 0) : resolve();
    next(n);
  });
  const script = (body, attributes = "") =>
      `<script ${attributes}>${body}<\/script>`;
  const connected = () => {
    const d = document.createElement("div");
    document.body.append(d);
    return d;
  };
  await run("runScripts inline", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write('<p id="before-script"></p>' + script(
        "streamLog.push(['ran', !!document.getElementById('before-script'), !!document.getElementById('after-script')])") +
        '<p id="after-script"></p>');
    const afterWrite = streamLog.slice();
    await writer.close();
    d.remove();
    return [afterWrite, d.innerHTML.replace(/<script>.*<\/script>/, "<script/>")];
  });
  await run("runScripts split script", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write("<script>streamLog.push(");
    const first = streamLog.slice();
    await writer.write("'split')<\/script>");
    const second = streamLog.slice();
    await writer.close();
    d.remove();
    return [first, second];
  });
  await run("runScripts off", async () => {
    window.streamLog = [];
    const d = connected();
    await pour(d.streamAppendHTMLUnsafe(), [script("streamLog.push('off')")], () => 0);
    await pour(d.streamAppendHTMLUnsafe({runScripts: false}), [script("streamLog.push('false')")], () => 0);
    await pour(d.streamAppendHTML(), [script("streamLog.push('safe')")], () => 0);
    d.remove();
    return streamLog;
  });
  await run("runScripts disconnected target", async () => {
    window.streamLog = [];
    const d = document.createElement("div");
    await pour(d.streamAppendHTMLUnsafe({runScripts: true}), [script("streamLog.push('detached')")], () => 0);
    return [streamLog, d.innerHTML];
  });
  await run("runScripts target disconnected midway", async () => {
    window.streamLog = [];
    const d = connected();
    window.removeStreamTarget = () => d.remove();
    const writer = d.streamHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write(script("streamLog.push('first'); removeStreamTarget()") + "<p>kept</p>" +
                       script("streamLog.push('second')"));
    await writer.close();
    delete window.removeStreamTarget;
    return [streamLog, d.isConnected, d.querySelector("p") && d.querySelector("p").textContent];
  });
  await run("runScripts positional", async () => {
    window.streamLog = [];
    const d = connected();
    d.innerHTML = "<p>1</p><p>2</p>";
    await pour(d.firstChild.streamAfterHTMLUnsafe({runScripts: true}),
               [script("streamLog.push(document.currentScript.previousSibling.textContent)")], () => 0);
    window.streamTarget = d;
    await pour(d.lastChild.streamReplaceWithHTMLUnsafe({runScripts: true}),
               [script("streamLog.push(document.currentScript.parentNode === streamTarget)")], () => 0);
    delete window.streamTarget;
    d.remove();
    return streamLog;
  });
  await run("runScripts currentScript and error", async () => {
    window.streamLog = [];
    const errors = [];
    const onerror = (e) => { errors.push(e.message); e.preventDefault(); };
    window.addEventListener("error", onerror);
    const d = connected();
    await pour(d.streamAppendHTMLUnsafe({runScripts: true}),
               [script("streamLog.push(document.currentScript.id); throw new Error('boom')", 'id="cur"'),
                script("streamLog.push('after error')")], () => 0);
    window.removeEventListener("error", onerror);
    d.remove();
    return [streamLog, errors];
  });
  await run("runScripts abort open script", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write("<script>streamLog.push('never')");
    await writer.abort();
    await tasks(2);
    const s = d.querySelector("script");
    document.body.append(s);
    s.remove();
    d.remove();
    return [streamLog, d.innerHTML];
  });
  await run("runScripts trusted options", async () => {
    window.streamLog = [];
    const p = trustedTypes.createPolicy("stream-run", {createParserOptions: (i) => i});
    const d = connected();
    await pour(d.streamAppendHTMLUnsafe(p.createParserOptions({runScripts: true})),
               [script("streamLog.push('trusted')")], () => 0);
    await pour(d.streamAppendHTMLUnsafe(p.createParserOptions({runScripts: false})),
               [script("streamLog.push('trusted off')")], () => 0);
    d.remove();
    return streamLog;
  });
  await run("runScripts with a sanitizer", async () => {
    window.streamLog = [];
    const d = connected();
    await pour(d.streamAppendHTMLUnsafe({runScripts: true, sanitizer: {removeElements: ["i"]}}),
               ["<i>x</i>" + script("streamLog.push(document.querySelectorAll('i').length)")], () => 0);
    d.remove();
    return [streamLog, d.innerHTML.includes("<script>")];
  });
  await run("runScripts svg script", async () => {
    window.streamLog = [];
    const d = connected();
    await pour(d.streamAppendHTMLUnsafe({runScripts: true}),
               ["<svg><script>streamLog.push('svg')<\/script></svg>"], () => 0);
    d.remove();
    return streamLog;
  });

  await run("mutation records", async () => {
    const d = host();
    const records = [];
    const describe = (r) => [r.type, r.target.nodeName, r.addedNodes.length, r.removedNodes.length];
    const o = new MutationObserver((list) => records.push(list.map(describe)));
    o.observe(d, {childList: true, subtree: true, characterData: true});
    const s = d.streamHTML();
    const removed = o.takeRecords().map(describe);
    await pour(s, ["<b>1</b><i>", "2</i>"], () => records.length);
    o.disconnect();
    return [removed, records];
  });
  await run("streamHTML of a connected element", async () => {
    const d = host();
    document.body.append(d);
    const seen = await pour(d.streamHTML(), ["<b>1</b>"], () => d.isConnected && d.innerHTML);
    d.remove();
    return seen;
  });
  await run("two streams", async () => {
    const d = document.createElement("div");
    const a = d.streamAppendHTML().getWriter();
    const b = d.streamAppendHTML().getWriter();
    await a.write("<b>a");
    await b.write("<i>b");
    await a.write("1</b>");
    await b.write("2</i>");
    await a.close();
    await b.close();
    return d.innerHTML;
  });
  await run("sanitizer image", async () => {
    const d = document.createElement("div");
    await pour(d.streamHTML(), ['<img src="data:," onerror="x()"><iframe src="about:blank"></iframe>'], () => 0);
    return d.innerHTML;
  });
  return JSON.stringify(cases);
})()
