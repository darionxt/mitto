// What the positional HTML-setting methods give, which
// tests/test_page_positional_html.py runs in the Page program and compares
// with what Chrome 157 gave for the same script, in
// tests/data/positional_html_cases.json: appendHTML() and prependHTML() of an
// element, a template and a shadow root, beforeHTML(), afterHTML() and
// replaceWithHTML() of an element and of character data, with each parent that
// Blink takes or refuses, their unsafe forms with their options, the custom
// element registry that a shadow root's markup takes, and the records that
// observers see. Its value is the record as JSON, each case's value or error by
// name.

(() => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object") return JSON.stringify(value);
    return typeof value + ":" + String(value);
  };
  const tryIt = (f) => {
    try {
      return show(f());
    } catch (e) {
      return "threw " + e.name + ": " + e.message;
    }
  };
  const cases = {};
  const run = (name, f) => {
    cases[name] = tryIt(f);
  };
  const dirty = '<b onclick="x()">b</b><script>window.ranPos = 1<\/script><i>i</i>';
  const host = () => {
    const div = document.createElement("div");
    div.innerHTML = "<p>1</p><p>2</p>";
    return div;
  };
  for (const method of ["appendHTML", "prependHTML", "appendHTMLUnsafe", "prependHTMLUnsafe"]) {
    run(method, () => { const d = host(); d[method](dirty); return d.innerHTML; });
    run(method + " config", () => { const d = host(); d[method](dirty, {sanitizer: {elements: ["i"]}}); return d.innerHTML; });
    run(method + " template", () => {
      const t = document.createElement("template");
      t.innerHTML = "<p>1</p>";
      t[method]("<b>b</b>");
      return [t.childNodes.length, t.innerHTML];
    });
    run(method + " shadow root", () => {
      const h = document.createElement("div");
      const r = h.attachShadow({mode: "open"});
      r.innerHTML = "<p>1</p>";
      r[method](dirty);
      return r.innerHTML;
    });
  }
  for (const method of ["beforeHTML", "afterHTML", "replaceWithHTML", "beforeHTMLUnsafe", "afterHTMLUnsafe", "replaceWithHTMLUnsafe"]) {
    run(method, () => { const d = host(); d.firstChild[method](dirty); return d.innerHTML; });
    run(method + " config", () => { const d = host(); d.firstChild[method](dirty, {sanitizer: {elements: ["b"]}}); return d.innerHTML; });
    run(method + " text", () => { const d = host(); d.firstChild.firstChild[method]("<b>b</b>"); return d.innerHTML; });
    run(method + " comment", () => {
      const d = document.createElement("div");
      d.append(document.createComment("c"));
      d.firstChild[method]("<b>b</b>");
      return d.innerHTML;
    });
    run(method + " no parent", () => { const p = document.createElement("p"); p[method]("<b>b</b>"); return p.outerHTML; });
    run(method + " template child", () => {
      const t = document.createElement("template");
      t.append(document.createElement("p"));
      t.firstChild[method]("<b>b</b>");
      return t.outerHTML;
    });
    run(method + " template content child", () => {
      const t = document.createElement("template");
      t.innerHTML = "<p>1</p>";
      t.content.firstChild[method]("<td>c</td><b>b</b>");
      return t.innerHTML;
    });
    run(method + " fragment child", () => {
      const f = document.createDocumentFragment();
      f.append(document.createElement("p"));
      f.firstChild[method]("<b>b</b>");
      return f.childNodes.length;
    });
    run(method + " document child", () => {
      const doc = document.implementation.createHTMLDocument("");
      doc.documentElement[method]("<b>b</b>");
      return doc.documentElement.outerHTML;
    });
    run(method + " shadow root child", () => {
      const h = document.createElement("div");
      const r = h.attachShadow({mode: "open"});
      r.innerHTML = "<p>1</p>";
      r.firstChild[method]("<b>b</b>");
      return r.innerHTML;
    });
    run(method + " table context", () => {
      const t = document.createElement("table");
      t.innerHTML = "<tbody><tr><td>1</td></tr></tbody>";
      t.querySelector("tr")[method]("<tr><td>2</td></tr>");
      return t.innerHTML;
    });
  }
  run("script context", () => {
    const s = document.createElement("script");
    s.textContent = "old";
    s.appendHTML("new");
    const u = document.createElement("script");
    u.textContent = "old";
    u.appendHTMLUnsafe("new");
    return [s.textContent, u.textContent];
  });
  run("scripts do not run", () => {
    delete window.ranPos;
    const d = host(); document.body.append(d);
    d.appendHTMLUnsafe("<script>window.ranPos = 1<\/script>");
    d.remove();
    return window.ranPos;
  });
  run("runScripts", () => {
    delete window.ranPos;
    const d = host(); document.body.append(d);
    d.appendHTMLUnsafe("<script>window.ranPos = 1<\/script>", {runScripts: true});
    d.remove();
    return window.ranPos;
  });
  run("trusted options", () => {
    const p = trustedTypes.createPolicy("pos", {createParserOptions: (i) => i});
    const d = host();
    d.appendHTMLUnsafe(dirty, p.createParserOptions({sanitizer: {elements: ["i"]}}));
    return d.innerHTML;
  });
  run("bad config", () => { const d = host(); d.appendHTML("<b>b</b>", {sanitizer: {elements: ["a"], removeElements: ["b"]}}); return d.innerHTML; });
  run("bad options", () => { const d = host(); d.appendHTMLUnsafe("<b>b</b>", 1); return d.innerHTML; });
  run("mutation records", () => {
    const d = host();
    const o = new MutationObserver(() => {});
    o.observe(d, {childList: true});
    d.firstChild.replaceWithHTML("<b>1</b><i>2</i>");
    d.appendHTML("<u>3</u>");
    return o.takeRecords().map((r) => [r.addedNodes.length, r.removedNodes.length]);
  });
  run("shadow root registry", () => {
    const registry = new CustomElementRegistry();
    class Scoped extends HTMLElement {}
    registry.define("x-pos", Scoped);
    const h = document.createElement("div");
    document.body.append(h);
    const r = h.attachShadow({mode: "open", customElementRegistry: registry});
    r.appendHTMLUnsafe("<x-pos></x-pos>");
    r.firstChild.afterHTMLUnsafe("<x-pos></x-pos>");
    h.remove();
    return [...r.children].map((e) => [e instanceof Scoped, e.customElementRegistry === registry]);
  });
  run("members", () => [typeof Element.prototype.appendHTML, typeof ShadowRoot.prototype.appendHTML,
                        typeof CharacterData.prototype.beforeHTML, typeof Text.prototype.appendHTML,
                        typeof DocumentType.prototype.beforeHTML, typeof Document.prototype.appendHTML,
                        typeof DocumentFragment.prototype.appendHTML, Element.prototype.appendHTML.length,
                        Element.prototype.beforeHTMLUnsafe.length]);
  return JSON.stringify(cases);
})()
