// What shadow roots give and throw, which tests/test_page_shadow_dom.py runs in
// the Page program and compares with what Chrome 157 gave for the same script,
// in tests/data/shadow_dom_cases.json. Its value is the record as JSON, each
// case's value or error by name.

(() => {
  const SVG = "http://www.w3.org/2000/svg";
  const HTML = "http://www.w3.org/1999/xhtml";
  const MATHML = "http://www.w3.org/1998/Math/MathML";
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") return Object.prototype.toString.call(value);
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
  const host = (name = "div", init = {mode: "open"}) => {
    const element = document.createElement(name);
    document.body.append(element);
    return [element, element.attachShadow(init)];
  };

  // Which elements may host one, and attachShadow()'s errors.
  for (const name of ["article", "aside", "blockquote", "body", "div", "footer", "h1", "h6", "header", "main", "nav", "p", "section", "span", "my-element", "a-", "button", "input", "img", "x", "font-face", "annotation-xml", "template", "slot"]) {
    run("attach " + name, () => document.createElement(name).attachShadow({mode: "open"}));
  }
  for (const [label, ns] of [["svg", SVG], ["mathml", MATHML], ["null", null], ["other", "urn:x"]]) {
    run("attach " + label + " div", () => document.createElementNS(ns, "div").attachShadow({mode: "closed"}).mode);
    run("attach " + label + " my-element", () => document.createElementNS(ns, "my-element").attachShadow({mode: "open"}));
  }
  run("attach html upper", () => document.createElementNS(HTML, "DIV").attachShadow({mode: "open"}));
  run("attach is", () => document.createElement("button", {is: "x-b"}).attachShadow({mode: "open"}));
  run("attach no mode", () => document.createElement("div").attachShadow({}));
  run("attach no init", () => document.createElement("div").attachShadow());
  run("attach bad mode", () => document.createElement("div").attachShadow({mode: "user-agent"}));
  run("attach bad slotting", () => document.createElement("div").attachShadow({mode: "open", slotAssignment: "auto"}));
  run("attach twice", () => {
    const e = document.createElement("div");
    e.attachShadow({mode: "closed"});
    return e.attachShadow({mode: "closed"});
  });
  run("attach registry", () => document.createElement("div").attachShadow({mode: "open", customElementRegistry: customElements}).customElementRegistry === customElements);
  run("attach registry null", () => document.createElement("div").attachShadow({mode: "open", customElementRegistry: null}).customElementRegistry === customElements);
  run("attach registry scoped", () => {
    const registry = new CustomElementRegistry();
    return document.createElement("div").attachShadow({mode: "open", customElementRegistry: registry}).customElementRegistry === registry;
  });
  run("getHTML registry", () => {
    const html = [];
    for (const registry of [undefined, null, customElements, new CustomElementRegistry()]) {
      const e = document.createElement("div");
      const init = {mode: "open", serializable: true};
      if (registry !== undefined) init.customElementRegistry = registry;
      e.attachShadow(init);
      html.push(e.getHTML({serializableShadowRoots: true}));
    }
    return html.join(" | ");
  });
  run("clone registry", () => {
    const out = [];
    for (const registry of [null, customElements]) {
      const e = document.createElement("div");
      e.attachShadow({mode: "open", clonable: true, customElementRegistry: registry});
      out.push(String(e.cloneNode().shadowRoot.customElementRegistry === registry));
    }
    return out.join();
  });
  run("attach registry wrong", () => document.createElement("div").attachShadow({mode: "open", customElementRegistry: {}}));
  run("attach reads init", () => {
    const read = [];
    const init = {};
    for (const key of ["mode", "delegatesFocus", "slotAssignment", "customElementRegistry", "serializable", "clonable", "referenceTarget"]) {
      Object.defineProperty(init, key, {get: () => { read.push(key); return key === "mode" ? "open" : undefined; }});
    }
    document.createElement("div").attachShadow(init);
    return read.join(" ");
  });

  // What a shadow root says of itself.
  run("root members", () => {
    const [e, r] = host("div", {mode: "open", delegatesFocus: true, slotAssignment: "manual", serializable: true, clonable: true, referenceTarget: "t"});
    return [r.mode, r.host === e, r.delegatesFocus, r.slotAssignment, r.serializable, r.clonable, r.referenceTarget, r.activeElement, r.fullscreenElement, r.pointerLockElement, r.pictureInPictureElement, r.customElementRegistry === customElements, r.nodeName, r.nodeType, r.parentNode, r.ownerDocument === document, r.isConnected, String(r), r instanceof DocumentFragment, r.onslotchange].map(String).join(" | ");
  });
  run("root defaults", () => {
    const [, r] = host("span", {mode: "closed"});
    return [r.mode, r.delegatesFocus, r.slotAssignment, r.serializable, r.clonable, r.referenceTarget].map(String).join(" | ");
  });
  run("root referenceTarget set", () => {
    const [, r] = host();
    r.referenceTarget = "a";
    const first = r.referenceTarget;
    r.referenceTarget = null;
    const second = r.referenceTarget;
    r.referenceTarget = 7;
    return [first, second, r.referenceTarget, typeof r.referenceTarget].map(String).join(" | ");
  });
  run("shadowRoot getter", () => {
    const open = document.createElement("div");
    const r = open.attachShadow({mode: "open"});
    const closed = document.createElement("div");
    closed.attachShadow({mode: "closed"});
    return [open.shadowRoot === r, closed.shadowRoot, document.createElement("div").shadowRoot].map(String).join(" | ");
  });
  run("root prototype", () => [Object.getPrototypeOf(ShadowRoot.prototype) === DocumentFragment.prototype, Object.getOwnPropertyNames(ShadowRoot.prototype).length > 10].join());

  // Trees: connected, roots, ancestors.
  run("connected", () => {
    const outer = document.createElement("div");
    const r = outer.attachShadow({mode: "open"});
    const inner = document.createElement("p");
    r.append(inner);
    const before = [inner.isConnected, r.isConnected];
    document.body.append(outer);
    const after = [inner.isConnected, r.isConnected];
    outer.remove();
    return [...before, ...after, inner.isConnected].join();
  });
  run("root node", () => {
    const [e, r] = host();
    const inner = document.createElement("b");
    r.append(inner);
    const [, r2] = (() => { const h = document.createElement("span"); inner.append(h); return [h, h.attachShadow({mode: "closed"})]; })();
    const deep = document.createElement("u");
    r2.append(deep);
    return [inner.getRootNode() === r, inner.getRootNode({composed: true}) === document, deep.getRootNode() === r2, deep.getRootNode({composed: true}) === document, r.getRootNode() === r, r.getRootNode({composed: true}) === document, e.getRootNode() === document].join();
  });
  run("contains and position", () => {
    const [e, r] = host();
    const inner = document.createElement("b");
    r.append(inner);
    return [e.contains(inner), r.contains(inner), document.contains(inner), inner.compareDocumentPosition(e) & 0x21, e.compareDocumentPosition(r) & 0x21, inner.parentNode === r, inner.parentElement, r.parentElement].map(String).join(" | ");
  });

  // IDs and names stay in their tree.
  run("ids", () => {
    const [e, r] = host();
    e.id = "light-host";
    r.innerHTML = "<p id=shadow-only>x</p><a id=dup name=n1></a>";
    const dup = document.createElement("b");
    dup.id = "dup";
    document.body.append(dup);
    const out = [document.getElementById("shadow-only"), r.getElementById("shadow-only") === r.firstChild, r.getElementById("dup") === r.lastChild, document.getElementById("dup") === dup, "shadow-only" in window, window["light-host"] === e, document.getElementsByName("n1").length, document.querySelector("#shadow-only"), r.querySelector("#shadow-only") === r.firstChild];
    r.firstChild.id = "renamed";
    out.push(r.getElementById("renamed") === r.firstChild, "renamed" in window);
    dup.remove();
    return out.map(String).join(" | ");
  });
  run("named items", () => {
    const [, r] = host();
    r.innerHTML = "<img name=shadowimg><form name=shadowform></form><iframe name=shadowframe></iframe>";
    return ["shadowimg" in document, "shadowform" in document, "shadowimg" in window, window.length].join();
  });

  // Markup.
  run("innerHTML", () => {
    const [, r] = host();
    r.innerHTML = "<p>a</p><!--c-->text<template><b>t</b></template>";
    const read = r.innerHTML;
    r.innerHTML = "";
    return [read, r.childNodes.length, r.innerHTML].map(String).join(" | ");
  });
  run("innerHTML null", () => {
    const [, r] = host();
    r.innerHTML = null;
    return JSON.stringify(r.innerHTML) + r.childNodes.length;
  });
  run("innerHTML context", () => {
    const [, r] = host("p");
    r.innerHTML = "<li>x</li><tr><td>y</td></tr>";
    return r.innerHTML;
  });
  run("innerHTML declarative ignored", () => {
    const [, r] = host();
    r.innerHTML = "<div><template shadowrootmode=open><b>s</b></template></div>";
    return [r.innerHTML, r.firstChild.shadowRoot].map(String).join(" | ");
  });
  run("innerHTML records", () => {
    const [, r] = host();
    r.innerHTML = "<i></i><i></i>";
    const o = new MutationObserver(() => {});
    o.observe(r, {childList: true});
    r.innerHTML = "<b></b>";
    return o.takeRecords().map((m) => m.type + m.removedNodes.length + m.addedNodes.length + (m.target === r)).join();
  });
  run("getHTML", () => {
    const [e, r] = host("div", {mode: "open", serializable: true, delegatesFocus: true, clonable: true, slotAssignment: "manual", referenceTarget: "x"});
    r.innerHTML = "<span>s</span>";
    e.innerHTML = "<p>light</p>";
    return [e.getHTML(), e.getHTML({serializableShadowRoots: true}), e.getHTML({serializableShadowRoots: false, shadowRoots: [r]}), r.getHTML(), e.innerHTML, e.outerHTML].join(" | ");
  });
  run("getHTML closed", () => {
    const [e, r] = host("section", {mode: "closed", serializable: true});
    r.innerHTML = "<b>c</b>";
    return [e.getHTML({serializableShadowRoots: true}), e.getHTML()].join(" | ");
  });
  run("getHTML not serializable", () => {
    const [e, r] = host();
    r.innerHTML = "<b>x</b>";
    return [e.getHTML({serializableShadowRoots: true}), e.getHTML({shadowRoots: [r]})].join(" | ");
  });
  run("getHTML nested", () => {
    const outer = document.createElement("div");
    const r1 = outer.attachShadow({mode: "open", serializable: true});
    r1.innerHTML = "<div id=inner>i</div>";
    const r2 = r1.firstChild.attachShadow({mode: "closed"});
    r2.innerHTML = "<em>deep</em>";
    const wrap = document.createElement("div");
    wrap.append(outer);
    return [wrap.getHTML({serializableShadowRoots: true}), wrap.getHTML({serializableShadowRoots: true, shadowRoots: [r2]}), wrap.getHTML({shadowRoots: [r2]})].join(" | ");
  });
  run("getHTML bad roots", () => document.createElement("div").getHTML({shadowRoots: [document.createElement("div")]}));
  run("getHTML void host", () => {
    const e = document.createElement("span");
    const r = e.attachShadow({mode: "open", serializable: true});
    r.innerHTML = "<br>";
    return document.createElement("div").appendChild(e).parentNode.getHTML({serializableShadowRoots: true});
  });
  run("getHTML xml", () => {
    const doc = document.implementation.createDocument(HTML, "html");
    const e = doc.createElementNS(HTML, "div");
    doc.documentElement.append(e);
    const r = e.attachShadow({mode: "open", serializable: true});
    r.append(doc.createElementNS(SVG, "svg"));
    return [doc.documentElement.getHTML({serializableShadowRoots: true}), r.getHTML(), r.innerHTML].join(" | ");
  });

  // Cloning, importing and adopting.
  run("clone clonable", () => {
    const [e, r] = host("div", {mode: "closed", clonable: true, serializable: true, delegatesFocus: true, slotAssignment: "manual"});
    r.innerHTML = "<p>a<b>b</b></p>";
    e.innerHTML = "<i>light</i>";
    const shallow = e.cloneNode(false);
    const deep = e.cloneNode(true);
    return [shallow.shadowRoot, shallow.getHTML({serializableShadowRoots: true}), deep.getHTML({serializableShadowRoots: true})].map(String).join(" | ");
  });
  run("clone open clonable", () => {
    const [e, r] = host("div", {mode: "open", clonable: true});
    r.innerHTML = "<p>x</p>";
    const copy = e.cloneNode();
    return [copy.shadowRoot.mode, copy.shadowRoot.clonable, copy.shadowRoot.serializable, copy.shadowRoot.innerHTML, copy.childNodes.length, copy.shadowRoot.firstChild !== r.firstChild].map(String).join(" | ");
  });
  run("clone not clonable", () => {
    const [e, r] = host();
    r.innerHTML = "<p>x</p>";
    return String(e.cloneNode(true).shadowRoot);
  });
  run("clone nested", () => {
    const [e, r] = host("div", {mode: "open", clonable: true});
    r.innerHTML = "<span></span><div></div>";
    const r2 = r.lastChild.attachShadow({mode: "open", clonable: true});
    r2.innerHTML = "<em>n</em>";
    const copy = e.cloneNode(false);
    return copy.shadowRoot.lastChild.shadowRoot.innerHTML;
  });
  run("clone root", () => host()[1].cloneNode());
  run("clone root deep", () => host()[1].cloneNode(true));
  run("import root", () => document.importNode(host()[1], true));
  run("adopt root", () => document.adoptNode(host()[1]));
  run("adopt host", () => {
    const [e, r] = host();
    r.innerHTML = "<p>x</p>";
    const doc = document.implementation.createHTMLDocument("");
    doc.adoptNode(e);
    return [e.ownerDocument === doc, r.ownerDocument === doc, r.firstChild.ownerDocument === doc, e.shadowRoot === r, r.firstChild.isConnected].join();
  });
  run("import host", () => {
    const [e, r] = host("div", {mode: "open", clonable: true});
    r.innerHTML = "<p>x</p>";
    const doc = document.implementation.createHTMLDocument("");
    const copy = doc.importNode(e, false);
    return [copy.ownerDocument === doc, copy.shadowRoot.ownerDocument === doc, copy.shadowRoot.firstChild.ownerDocument === doc].join();
  });

  // A shadow root is a document fragment in insertion.
  run("append root", () => {
    const [, r] = host();
    r.innerHTML = "<p>1</p><p>2</p>";
    const target = document.createElement("div");
    target.appendChild(r);
    return [target.innerHTML, r.childNodes.length].join(" | ");
  });
  run("append host into own root", () => {
    const [e, r] = host();
    return tryIt(() => r.appendChild(e));
  });
  run("append ancestor into root", () => {
    const outer = document.createElement("div");
    document.body.append(outer);
    const [e, r] = (() => { const h = document.createElement("div"); outer.append(h); return [h, h.attachShadow({mode: "open"})]; })();
    return tryIt(() => r.appendChild(outer));
  });
  run("move before across boundary", () => {
    const [e, r] = host();
    const light = document.createElement("b");
    document.body.append(light);
    r.moveBefore(light, null);
    const first = [light.parentNode === r, light.isConnected];
    document.body.moveBefore(light, null);
    return [...first, light.parentNode === document.body].join();
  });
  run("move before disconnected", () => {
    const e = document.createElement("div");
    const r = e.attachShadow({mode: "open"});
    const b = document.createElement("b");
    e.append(b);
    r.moveBefore(b, null);
    return b.parentNode === r;
  });

  // Mutation observers stay in their tree.
  run("observers", () => {
    const [e, r] = host();
    const fromDocument = new MutationObserver(() => {});
    fromDocument.observe(document, {childList: true, subtree: true});
    const fromRoot = new MutationObserver(() => {});
    fromRoot.observe(r, {childList: true, subtree: true});
    r.append(document.createElement("p"));
    r.firstChild.append("t");
    return [fromDocument.takeRecords().length, fromRoot.takeRecords().map((m) => m.target === r ? "root" : m.target.nodeName).join("+")].join(" | ");
  });

  // Selectors in a shadow tree's context.
  run("host selectors", () => {
    const [e, r] = host("section");
    e.className = "c";
    const a = document.createElement("article");
    r.append(a);
    const span = document.createElement("span");
    a.append(span);
    return [r.querySelector(":host > article") === a, r.querySelector("section > article"), r.querySelector(":host(.c) span") === span, r.querySelector(":host(.d) span"), r.querySelector(":host-context(body) article") === a, r.querySelector(":host-context(.zzz) article"), a.matches(":host > article"), a.matches(":host *"), e.matches(":host"), document.querySelector(":host"), r.querySelector(":host"), r.querySelectorAll("*").length, a.closest("section"), span.closest(":host")].map(String).join(" | ");
  });
  run("host selector errors", () => {
    const [, r] = host();
    return [tryIt(() => r.querySelector(":host(a b)")), tryIt(() => document.querySelector(":host(.a, .b)")), tryIt(() => document.querySelector(":host-context()"))].join(" | ");
  });
  run("host in logical pseudo-classes", () => {
    const [e, r] = host("section");
    e.id = "h";
    const p = document.createElement("p");
    r.append(p);
    return [":is(:host) > p", ":where(:host, .x) > p", ":not(:host) > p", ":is(section) > p", ":not(.x) > p", ":is(:host#h) > p", ":host:not(:host(.x)) > p", ":is(:host > p)", ":host:is(:scope) > p", ":host:has(p) > p"].map((s) => s + "=" + tryIt(() => r.querySelector(s) === p)).join(" | ");
  });
  run("host scope and context", () => {
    const detached = document.createElement("div");
    const r = detached.attachShadow({mode: "open"});
    const p = document.createElement("p");
    r.append(p);
    const outer = document.createElement("div");
    document.body.append(outer);
    outer.attachShadow({mode: "open"});
    const inner = document.createElement("span");
    outer.append(inner);
    const innerRoot = inner.attachShadow({mode: "open"});
    const q = document.createElement("p");
    innerRoot.append(q);
    const slotted = document.createElement("span");
    document.body.append(slotted);
    const slottedRoot = slotted.attachShadow({mode: "open"});
    const t = document.createElement("p");
    slottedRoot.append(t);
    return [r.querySelector(":host(:scope) > p"), r.querySelector(":host(div) > p") === p, innerRoot.querySelector(":host-context(body) p"), innerRoot.querySelector(":host-context(span) p") === q, slottedRoot.querySelector(":host-context(body) p") === t].map(String).join(" | ");
  });
  run("inherited through host", () => {
    const [e, r] = host();
    e.spellcheck = false;
    e.setAttribute("writingsuggestions", "false");
    const p = document.createElement("p");
    r.append(p);
    return [p.spellcheck, p.writingSuggestions, p.translate, e.spellcheck].map(String).join(" | ");
  });
  run("popover across boundary", () => {
    const [e, r] = host();
    e.popover = "auto";
    e.showPopover();
    const inner = document.createElement("div");
    inner.popover = "auto";
    r.append(inner);
    inner.showPopover();
    const out = [e.matches(":popover-open"), inner.matches(":popover-open")];
    const other = document.createElement("div");
    other.popover = "auto";
    document.body.append(other);
    other.showPopover();
    out.push(e.matches(":popover-open"), inner.matches(":popover-open"), other.matches(":popover-open"));
    other.hidePopover();
    return out.join();
  });
  run("dir through host", () => {
    const [e, r] = host();
    e.dir = "rtl";
    const p = document.createElement("p");
    r.append(p);
    const b = document.createElement("b");
    p.append(b);
    return [p.matches(":dir(rtl)"), b.matches(":dir(rtl)"), e.matches(":dir(rtl)")].join();
  });
  run("lang through host", () => {
    const [e, r] = host();
    e.lang = "de-CH";
    const p = document.createElement("p");
    r.append(p);
    return [p.matches(":lang(de)"), p.matches(":lang(fr)")].join();
  });

  // Scripts in shadow trees run once connected.
  run("script in root", () => {
    const [, r] = host();
    window.ranInRoot = 0;
    const s = document.createElement("script");
    s.textContent = "window.ranInRoot++";
    r.append(s);
    const disconnected = document.createElement("div").attachShadow({mode: "open"});
    const s2 = document.createElement("script");
    s2.textContent = "window.ranInRoot += 10";
    disconnected.append(s2);
    return window.ranInRoot;
  });

  run("currentScript in root", () => {
    const [, r] = host();
    window.seenScripts = [];
    const outer = document.createElement("script");
    outer.id = "outer";
    outer.textContent = `
      window.seenScripts.push(String(document.currentScript && document.currentScript.id));
      const inner = document.createElement("script");
      inner.textContent = "window.seenScripts.push(String(document.currentScript))";
      window.shadowForScripts.append(inner);
      window.seenScripts.push(String(document.currentScript && document.currentScript.id));`;
    window.shadowForScripts = r;
    document.body.append(outer);
    const closedHost = document.createElement("div");
    document.body.append(closedHost);
    const closed = closedHost.attachShadow({mode: "closed"});
    const s = document.createElement("script");
    s.textContent = "window.seenScripts.push(String(document.currentScript))";
    closed.append(s);
    return window.seenScripts.join(",") + "," + String(document.currentScript);
  });
  run("adopt host iterator", () => {
    const [e, r] = host();
    const a = document.createElement("a");
    const b = document.createElement("b");
    r.append(a, b);
    const iterator = document.createNodeIterator(r);
    iterator.nextNode();
    iterator.nextNode();
    const doc = document.implementation.createHTMLDocument("");
    doc.adoptNode(e);
    a.remove();
    return [iterator.referenceNode === r ? "root" : iterator.referenceNode.nodeName, String(iterator.nextNode() && iterator.referenceNode.nodeName)].join(" | ");
  });

  // Element reflection across the boundary.
  run("element reflection", () => {
    const [e, r] = host();
    const inner = document.createElement("div");
    r.append(inner);
    const light = document.createElement("div");
    document.body.append(light);
    inner.ariaActiveDescendantElement = light;
    light.ariaActiveDescendantElement = inner;
    return [inner.ariaActiveDescendantElement === light, light.ariaActiveDescendantElement].map(String).join(" | ");
  });
  return JSON.stringify(cases, null, 1);
})()
