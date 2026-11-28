// What declarative shadow roots give, which tests/test_page_shadow_dom.py runs
// in the Page program on the markup of DECLARATIVE_PAGE there and compares with
// what Chrome 157 gave for the same markup and script, in
// tests/data/declarative_shadow_dom_cases.json. Its value is the record as
// JSON, each case's value or error by name.

(() => {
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
  const byId = (id) => document.getElementById(id);
  const rootOf = (id) => {
    const host = byId(id);
    return host.shadowRoot || (() => { try { return host.attachShadow({mode: "closed"}); } catch (e) { return null; } })();
  };
  const describe = (root) => root ? [root.mode, root.delegatesFocus, root.slotAssignment, root.serializable, root.clonable, root.referenceTarget, root.customElementRegistry === customElements ? "window" : String(root.customElementRegistry)].map(String).join(",") : "none";

  // What the parser attached.
  run("open", () => describe(byId("open").shadowRoot) + " | " + byId("open").shadowRoot.innerHTML + " | " + byId("open").innerHTML);
  run("options", () => describe(byId("options").shadowRoot));
  run("slot assignment values", () => ["manual", "MANUAL", "named", "bogus"].map((id) => byId("slotting-" + id).shadowRoot.slotAssignment).join());
  run("mode case", () => [byId("upper").shadowRoot && byId("upper").shadowRoot.mode, byId("bogus-mode").shadowRoot, byId("bogus-mode").innerHTML].map(String).join(" | "));
  run("closed", () => [byId("closed").shadowRoot, byId("closed").innerHTML, byId("closed").attachShadow({mode: "closed"}).childNodes.length].map(String).join(" | "));
  run("closed takes over", () => {
    const host = byId("closed-takeover");
    return [tryIt(() => host.attachShadow({mode: "open"})), tryIt(() => host.attachShadow({mode: "closed"}).childNodes.length), tryIt(() => host.attachShadow({mode: "closed"}))].join(" | ");
  });
  run("open takes over", () => {
    const host = byId("open-takeover");
    const root = host.shadowRoot;
    const again = host.attachShadow({mode: "open", delegatesFocus: false});
    return [again === root, again.childNodes.length, again.delegatesFocus, again.clonable].map(String).join(" | ");
  });
  run("second", () => [byId("second").shadowRoot.innerHTML, byId("second").innerHTML].join(" | "));
  run("invalid host", () => [byId("invalid-host").shadowRoot, byId("invalid-host").innerHTML].map(String).join(" | "));
  run("nested", () => {
    const outer = byId("nested").shadowRoot;
    const inner = outer.getElementById("inner");
    return [outer.innerHTML, inner.shadowRoot && inner.shadowRoot.innerHTML, inner.shadowRoot && inner.shadowRoot.getElementById("deep") !== null].map(String).join(" | ");
  });
  run("in template contents", () => {
    const content = byId("tmpl").content;
    const host = content.firstElementChild;
    return [String(host.shadowRoot), host.innerHTML, byId("tmpl").innerHTML].join(" | ");
  });
  run("text and comments", () => byId("mixed").shadowRoot.childNodes.length + " | " + Array.from(byId("mixed").shadowRoot.childNodes, (n) => n.nodeName).join(","));
  run("connected", () => [byId("open").shadowRoot.firstChild.isConnected, byId("open").shadowRoot.firstChild.getRootNode() === byId("open").shadowRoot].join());
  run("ids", () => [document.getElementById("inside-open"), byId("open").shadowRoot.getElementById("inside-open") !== null].map(String).join());
  run("getHTML", () => [byId("options").getHTML({serializableShadowRoots: true}), byId("open").getHTML({shadowRoots: [byId("open").shadowRoot]}), byId("open").getHTML()].join(" | "));
  run("clone", () => {
    const copy = byId("options").cloneNode(true);
    return describe(copy.shadowRoot) + " | " + copy.shadowRoot.innerHTML;
  });
  run("template members", () => {
    const t = document.createElement("template");
    const before = [t.shadowRootMode, t.shadowRootDelegatesFocus, t.shadowRootClonable, t.shadowRootSerializable, t.shadowRootSlotAssignment, t.shadowRootCustomElementRegistry];
    t.shadowRootMode = "CLOSED";
    t.shadowRootDelegatesFocus = true;
    t.shadowRootSlotAssignment = "Manual";
    const after = [t.shadowRootMode, t.getAttribute("shadowrootmode"), t.shadowRootDelegatesFocus, t.shadowRootSlotAssignment];
    t.shadowRootMode = "bogus";
    return [...before, ...after, t.shadowRootMode, t.getAttribute("shadowrootmode")].map(String).join(",");
  });

  // Parses that attach none.
  run("innerHTML", () => {
    const div = document.createElement("div");
    div.innerHTML = "<div><template shadowrootmode=open>x</template></div>";
    return [String(div.firstChild.shadowRoot), div.innerHTML].join(" | ");
  });
  run("DOMParser", () => {
    const doc = new DOMParser().parseFromString("<div><template shadowrootmode=open>x</template></div>", "text/html");
    return [String(doc.body.firstChild.shadowRoot), doc.body.innerHTML].join(" | ");
  });
  run("createContextualFragment", () => {
    const fragment = document.createRange().createContextualFragment("<div><template shadowrootmode=open>x</template></div>");
    return String(fragment.firstChild.shadowRoot);
  });
  run("insertAdjacentHTML", () => {
    const div = document.createElement("div");
    div.insertAdjacentHTML("beforeend", "<p><template shadowrootmode=open>x</template></p>");
    return String(div.firstChild.shadowRoot);
  });

  // The one-argument setHTMLUnsafe() and parseHTMLUnsafe().
  run("setHTMLUnsafe", () => {
    const div = document.createElement("div");
    div.setHTMLUnsafe("<div><template shadowrootmode=open shadowrootserializable>x</template>y</div>");
    return [describe(div.firstChild.shadowRoot), div.getHTML({serializableShadowRoots: true})].join(" | ");
  });
  run("setHTMLUnsafe top level", () => {
    const div = document.createElement("div");
    div.setHTMLUnsafe("<template shadowrootmode=open>x</template>");
    return [String(div.shadowRoot), div.innerHTML].join(" | ");
  });
  run("setHTMLUnsafe on a root", () => {
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open"});
    root.setHTMLUnsafe("<span><template shadowrootmode=closed>c</template></span><b>b</b>");
    return [root.innerHTML, String(root.firstChild.shadowRoot)].join(" | ");
  });
  run("setHTMLUnsafe template", () => {
    const t = document.createElement("template");
    t.setHTMLUnsafe("<div><template shadowrootmode=open>x</template></div>");
    return [t.childNodes.length, t.content.childNodes.length, String(t.content.firstChild.shadowRoot)].join(" | ");
  });
  run("setHTMLUnsafe xml", () => {
    const doc = document.implementation.createDocument("http://www.w3.org/2000/svg", "svg");
    const e = doc.createElementNS("http://www.w3.org/1999/xhtml", "div");
    e.setHTMLUnsafe("<p>a<br>b");
    return e.innerHTML;
  });
  run("setHTMLUnsafe records", () => {
    const div = document.createElement("div");
    div.innerHTML = "<i></i><i></i>";
    const o = new MutationObserver(() => {});
    o.observe(div, {childList: true});
    div.setHTMLUnsafe("<b></b>");
    return o.takeRecords().map((m) => m.type + m.removedNodes.length + m.addedNodes.length).join();
  });
  run("parseHTMLUnsafe", () => {
    const doc = Document.parseHTMLUnsafe("<!DOCTYPE html><div><template shadowrootmode=open shadowrootserializable>x</template></div><script>window.parsedScript = 1</script>");
    return [doc.constructor.name, doc.URL, doc.baseURI, doc.compatMode, doc.contentType, String(doc.location), String(doc.defaultView), describe(doc.body.firstChild.shadowRoot), doc.body.getHTML({serializableShadowRoots: true}), String(window.parsedScript)].join(" | ");
  });
  run("parseHTMLUnsafe empty", () => {
    const doc = Document.parseHTMLUnsafe("");
    return doc.documentElement.outerHTML;
  });
  run("parseHTMLUnsafe arguments", () => [tryIt(() => Document.parseHTMLUnsafe()), tryIt(() => Document.parseHTMLUnsafe(null).body.textContent), tryIt(() => Document.parseHTMLUnsafe(5).body.textContent)].join(" | "));
  return JSON.stringify(cases, null, 1);
})()
