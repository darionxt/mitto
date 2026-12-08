// Scoped custom element registries: new CustomElementRegistry(), initialize(), the registry options of createElement(),
// createElementNS(), importNode() and attachShadow(), the registry that an element keeps across moves, clones and
// adoption, and the registry that a parse gives its elements, which tests/test_page_custom_elements.py runs in the Page
// program and compares with what Chrome 157 gave for the same script, in tests/data/scoped_registry_cases.json. Its
// value is a promise for the record as JSON, each case's value or error by name.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") return Object.prototype.toString.call(value);
    return typeof value + ":" + String(value);
  };
  const cases = {};
  // What window's error events said while a case ran.
  let errors = [];
  addEventListener("error", (e) => {
    errors.push(e.error && e.error.name ? e.error.name + ": " + e.message : e.message);
    e.preventDefault();
  });
  const run = async (name, f) => {
    errors = [];
    let value;
    try {
      value = show(await f());
    } catch (e) {
      value = "threw " + e.name + ": " + e.message;
    }
    cases[name] = errors.length ? value + " ; errors: " + errors.join(" / ") : value;
  };
  let counter = 0;
  const fresh = (prefix = "x-s") => `${prefix}-${++counter}`;
  const tryCall = (f) => {
    try {
      return show(f());
    } catch (e) {
      return "threw " + e.name + ": " + e.message;
    }
  };
  // Which registry `registry` is, by name.
  const names = new Map();
  const nameOf = (registry) => (registry === null ? "null" : registry === undefined ? "undefined" : names.get(registry) || "other");
  const scoped = (name) => {
    const registry = new CustomElementRegistry();
    names.set(registry, name);
    return registry;
  };
  names.set(customElements, "global");
  const registryOf = (node) => nameOf(node.customElementRegistry);
  // A class whose instances say which registry made them.
  const tagged = (tag) => class extends HTMLElement { constructor() { super(); this.madeBy = tag; } };

  // The registry objects.
  await run("constructor", () => {
    const a = scoped("a");
    const b = scoped("b");
    return [a instanceof CustomElementRegistry, a !== b, a !== customElements, CustomElementRegistry.length,
            typeof a.initialize, CustomElementRegistry.prototype.initialize.length].join(" ");
  });
  await run("constructor called as a function", () => CustomElementRegistry());
  await run("define get getName whenDefined in a scoped registry", async () => {
    const a = scoped("a");
    const name = fresh();
    const C = tagged("a");
    const promise = a.whenDefined(name);
    a.define(name, C);
    return [a.get(name) === C, a.getName(C), customElements.get(name), (await promise) === C].join(" ");
  });
  await run("one constructor in two registries", () => {
    const a = scoped("a");
    const b = scoped("b");
    const C = tagged("both");
    a.define(fresh(), C);
    return tryCall(() => b.define(fresh(), C)) + " ; " + tryCall(() => customElements.define(fresh(), C));
  });

  // customElementRegistry of nodes.
  await run("customElementRegistry of document nodes", () => {
    const div = document.createElement("div");
    const template = document.createElement("template");
    template.innerHTML = "<span></span>";
    const other = document.implementation.createHTMLDocument("");
    return [registryOf(document), registryOf(div), registryOf(document.body), registryOf(template.content.firstChild),
            registryOf(other), registryOf(other.createElement("div")), registryOf(other.body)].join(" ");
  });

  // createElement() and createElementNS().
  await run("createElement with a scoped registry", () => {
    const a = scoped("a");
    const name = fresh();
    a.define(name, tagged("a"));
    customElements.define(name, tagged("global"));
    const scopedOne = document.createElement(name, {customElementRegistry: a});
    const globalOne = document.createElement(name);
    return [scopedOne.madeBy, registryOf(scopedOne), globalOne.madeBy, registryOf(globalOne)].join(" ");
  });
  await run("createElement candidate of a scoped registry", () => {
    const a = scoped("a");
    const name = fresh();
    const element = document.createElement(name, {customElementRegistry: a});
    const before = element.matches(":defined");
    a.define(name, tagged("a"));
    const afterDefine = element.matches(":defined");
    document.body.append(element);
    const connected = element.madeBy;
    element.remove();
    a.upgrade(element);
    return [before, afterDefine, connected, element.madeBy, registryOf(element)].join(" ");
  });
  await run("createElement built-in with a scoped registry", () => {
    const a = scoped("a");
    const div = document.createElement("div", {customElementRegistry: a});
    const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg", {customElementRegistry: a});
    return [registryOf(div), registryOf(svg)].join(" ");
  });
  await run("createElement with a null registry", () => {
    const name = fresh();
    customElements.define(name, tagged("global"));
    const element = document.createElement(name, {customElementRegistry: null});
    document.body.append(element);
    const result = [registryOf(element), String(element.madeBy), element.matches(":defined")].join(" ");
    element.remove();
    return result;
  });
  await run("createElement registry and is", () => {
    const a = scoped("a");
    return tryCall(() => document.createElement("div", {customElementRegistry: a, is: "x-y"}));
  });
  await run("createElementNS options before the whole name", () => {
    return [tryCall(() => document.createElementNS("urn:x", "1:div", {is: "x-y", customElementRegistry: customElements})),
            tryCall(() => document.createElementNS("urn:x", "1:div", {customElementRegistry: customElements}))].join(" ; ");
  });
  await run("createElement global registry of another document", () => {
    const other = document.implementation.createHTMLDocument("");
    return [tryCall(() => other.createElement("div", {customElementRegistry: customElements})),
            tryCall(() => other.createElementNS("x", "div", {customElementRegistry: customElements})),
            registryOf(other.createElement("div", {customElementRegistry: scoped("a")}))].join(" ; ");
  });
  await run("constructor reads its registry", () => {
    const a = scoped("a");
    const name = fresh();
    let seen;
    a.define(name, class extends HTMLElement { constructor() { super(); seen = nameOf(this.customElementRegistry); } });
    document.createElement(name, {customElementRegistry: a});
    return seen;
  });
  await run("constructor throws in a scoped registry", () => {
    const a = scoped("a");
    const name = fresh();
    a.define(name, class extends HTMLElement { constructor() { super(); throw new Error("no"); } });
    const element = document.createElement(name, {customElementRegistry: a});
    return [Object.prototype.toString.call(element), registryOf(element), element.matches(":defined")].join(" ");
  });

  // Shadow roots.
  await run("shadow root with a scoped registry parses with it", () => {
    const a = scoped("a");
    const name = fresh();
    a.define(name, tagged("a"));
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open", customElementRegistry: a});
    root.innerHTML = `<${name}></${name}><p></p>`;
    document.body.append(host);
    const [custom, p] = root.children;
    const result = [registryOf(root), custom.madeBy, registryOf(custom), registryOf(p)].join(" ");
    host.remove();
    return result;
  });
  await run("shadow root with a null registry, then initialize", () => {
    const a = scoped("a");
    const name = fresh();
    a.define(name, tagged("a"));
    customElements.define(name, tagged("global"));
    const host = document.createElement("div");
    document.body.append(host);
    const root = host.attachShadow({mode: "open", customElementRegistry: null});
    root.innerHTML = `<${name}></${name}>`;
    const element = root.firstChild;
    const before = [registryOf(root), registryOf(element), String(element.madeBy)].join(" ");
    a.initialize(root);
    const after = [registryOf(root), registryOf(element), element.madeBy].join(" ");
    host.remove();
    return before + " | " + after;
  });
  await run("initialize keeps registries it finds", () => {
    const a = scoped("a");
    const b = scoped("b");
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open", customElementRegistry: null});
    root.innerHTML = "<p><span></span></p>";
    const kept = document.createElement("i", {customElementRegistry: b});
    root.firstChild.append(kept);
    a.initialize(root.firstChild);
    return [registryOf(root), registryOf(root.firstChild), registryOf(root.firstChild.firstChild), registryOf(kept)].join(" ");
  });
  await run("initialize a document", () => {
    const a = scoped("a");
    const other = document.implementation.createHTMLDocument("");
    const before = registryOf(other);
    a.initialize(other);
    return [before, registryOf(other), registryOf(other.body), registryOf(other.createElement("div"))].join(" ");
  });
  await run("initialize with the global registry", () => {
    const other = document.implementation.createHTMLDocument("");
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open", customElementRegistry: null});
    root.innerHTML = "<b></b>";
    return [tryCall(() => customElements.initialize(other)), tryCall(() => customElements.initialize(root)),
            registryOf(root), registryOf(root.firstChild)].join(" ; ");
  });
  await run("attachShadow global registry of another document", () => {
    const other = document.implementation.createHTMLDocument("");
    return tryCall(() => other.createElement("div").attachShadow({mode: "open", customElementRegistry: customElements}));
  });
  await run("define upgrades a scoped registry's candidates in tree order", () => {
    const a = scoped("a");
    const name = fresh();
    const host = document.createElement("div");
    document.body.append(host);
    const root = host.attachShadow({mode: "open", customElementRegistry: a});
    root.innerHTML = `<${name} id=one></${name}><div><${name} id=two></${name}></div>`;
    const order = [];
    a.define(name, class extends HTMLElement { constructor() { super(); order.push(this.id); } });
    host.remove();
    return order.join(",");
  });

  // Moves, clones and adoption.
  await run("element of the global registry moved into a scoped root", () => {
    const a = scoped("a");
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open", customElementRegistry: a});
    const fresh_ = document.createElement("span");
    const connected = document.createElement("span");
    document.body.append(connected, host);
    root.append(fresh_, connected);
    const result = [registryOf(fresh_), registryOf(connected)].join(" ");
    host.remove();
    return result;
  });
  await run("element of a scoped root moved out", () => {
    const a = scoped("a");
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open", customElementRegistry: a});
    root.innerHTML = "<span><b></b></span>";
    const span = root.firstChild;
    document.body.append(host);
    document.body.append(span);
    const result = [registryOf(span), registryOf(span.firstChild)].join(" ");
    span.remove();
    host.remove();
    return result;
  });
  await run("element of a null root moved out and back", () => {
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open", customElementRegistry: null});
    root.innerHTML = "<span></span>";
    const span = root.firstChild;
    document.body.append(span);
    const out = registryOf(span);
    root.append(span);
    return out + " " + registryOf(span);
  });
  await run("cloneNode keeps the registry", () => {
    const a = scoped("a");
    const name = fresh();
    a.define(name, tagged("a"));
    const element = document.createElement(name, {customElementRegistry: a});
    element.append(document.createElement("i"));
    const copy = element.cloneNode(true);
    return [copy.madeBy, registryOf(copy), registryOf(copy.firstChild)].join(" ");
  });
  await run("importNode with a registry", () => {
    const a = scoped("a");
    const name = fresh();
    a.define(name, tagged("a"));
    const template = document.createElement("template");
    template.innerHTML = `<${name}><span></span></${name}>`;
    const copy = document.importNode(template.content, {customElementRegistry: a});
    const plain = document.importNode(template.content, true);
    const self = document.importNode(template.content.firstChild, {selfOnly: true, customElementRegistry: a});
    return [copy.firstChild.madeBy, registryOf(copy.firstChild), registryOf(copy.firstChild.firstChild),
            registryOf(plain.firstChild), String(plain.firstChild.madeBy), registryOf(self), self.childNodes.length].join(" ");
  });
  await run("importNode global registry of another document", () => {
    const other = document.implementation.createHTMLDocument("");
    return tryCall(() => other.importNode(document.createElement("div"), {customElementRegistry: customElements}));
  });
  await run("adoptNode into a document of no window", () => {
    const a = scoped("a");
    const other = document.implementation.createHTMLDocument("");
    const globalOne = document.createElement("div");
    const scopedOne = document.createElement("div", {customElementRegistry: a});
    other.adoptNode(globalOne);
    other.adoptNode(scopedOne);
    document.adoptNode(globalOne);
    return [registryOf(scopedOne), registryOf(globalOne)].join(" ");
  });
  await run("template contents adopted into the document", () => {
    const name = fresh();
    customElements.define(name, tagged("global"));
    const template = document.createElement("template");
    template.innerHTML = `<${name}></${name}>`;
    const element = template.content.firstChild;
    const before = registryOf(element);
    document.body.append(element);
    const result = [before, registryOf(element), element.madeBy].join(" ");
    element.remove();
    return result;
  });

  // Parsing.
  await run("customelementregistry attribute", () => {
    const name = fresh();
    customElements.define(name, tagged("global"));
    const div = document.createElement("div");
    div.innerHTML = `<${name} customelementregistry></${name}><p customelementregistry><b></b></p>`;
    document.body.append(div);
    const [custom, p] = div.children;
    const result = [registryOf(custom), String(custom.madeBy), registryOf(p), registryOf(p.firstChild)].join(" ");
    div.remove();
    return result;
  });
  await run("declarative root waiting for a registry", () => {
    const a = scoped("a");
    const name = fresh();
    a.define(name, tagged("a"));
    const div = document.createElement("div");
    div.setHTMLUnsafe(`<div><template shadowrootmode=open shadowrootcustomelementregistry><${name}></${name}></template></div>`);
    document.body.append(div);
    const root = div.firstChild.shadowRoot;
    const element = root.firstChild;
    const before = [registryOf(root), registryOf(element), String(element.madeBy),
                    div.getHTML({serializableShadowRoots: true}).includes("shadowrootcustomelementregistry")].join(" ");
    a.initialize(root);
    const after = [registryOf(root), registryOf(element), element.madeBy].join(" ");
    div.remove();
    return before + " | " + after;
  });
  await run("innerHTML of an element of a scoped registry", () => {
    const a = scoped("a");
    const name = fresh();
    a.define(name, tagged("a"));
    customElements.define(name, tagged("global"));
    const container = document.createElement("div", {customElementRegistry: a});
    container.innerHTML = `<${name}></${name}>`;
    document.body.append(container);
    const element = container.firstChild;
    const result = [registryOf(element), element.madeBy].join(" ");
    container.remove();
    return result;
  });

  await run("script parsed into an element of a scoped registry", () => {
    const a = scoped("a");
    const container = document.createElement("div", {customElementRegistry: a});
    container.innerHTML = "<script><\/script><p></p>";
    const [script, p] = container.children;
    return [registryOf(script), registryOf(p)].join(" ");
  });
  await run("template contents of a scoped registry adopted", () => {
    const a = scoped("a");
    const template = document.createElement("template");
    template.innerHTML = "<span></span>";
    a.initialize(template.content);
    const before = registryOf(template.content.firstChild);
    const other = document.implementation.createHTMLDocument("");
    other.adoptNode(template);
    return [before, registryOf(template.content.firstChild)].join(" ");
  });

  // What part G left to this part.
  await run("attachInternals after a move into a null root", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    const element = document.createElement(name);
    const div = document.createElement("div");
    div.setHTMLUnsafe("<div><template shadowrootmode=open shadowrootcustomelementregistry></template></div>");
    div.firstChild.shadowRoot.append(element);
    return [registryOf(element), show(element.attachInternals())].join(" ");
  });
  await run("fragment customized built-in in a null root", () => {
    const name = fresh();
    let made = 0;
    customElements.define(name, class extends HTMLButtonElement { constructor() { super(); made++; } }, {extends: "button"});
    const host = document.createElement("div");
    document.body.append(host);
    const root = host.attachShadow({mode: "open", customElementRegistry: null});
    root.innerHTML = `<button is="${name}"></button>`;
    const button = root.firstChild;
    const result = [made, button.matches(":defined"), registryOf(button)].join(" ");
    host.remove();
    return result;
  });

  return JSON.stringify(cases);
})()
