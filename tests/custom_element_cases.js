// What custom element definitions, upgrades and constructors do, which tests/test_page_custom_elements.py runs in the
// Page program and compares with what Chrome 157 gave for the same script, in tests/data/custom_element_cases.json. Its
// value is a promise for the record as JSON, each case's value or error by name. The callbacks that DOM changes queue
// after an upgrade are left out: these cases read what an upgrade itself queues.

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
  const fresh = (prefix = "x-e") => `${prefix}-${++counter}`;
  const settle = () => new Promise((resolve) => setTimeout(resolve, 0));

  // define()'s checks, in their order.
  await run("define not a constructor", () => customElements.define(fresh(), () => {}));
  await run("define not a function", () => customElements.define(fresh(), {}));
  await run("define invalid name", () => customElements.define("div", class extends HTMLElement {}));
  await run("define invalid name upper", () => customElements.define("X-UP", class extends HTMLElement {}));
  await run("define reserved name", () => customElements.define("font-face", class extends HTMLElement {}));
  await run("define name twice", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    customElements.define(name, class extends HTMLElement {});
  });
  await run("define constructor twice", () => {
    const C = class extends HTMLElement {};
    customElements.define(fresh(), C);
    customElements.define(fresh(), C);
  });
  await run("define extends valid name", () => customElements.define(fresh(), class extends HTMLElement {}, {extends: "x-a"}));
  await run("define extends unknown", () => customElements.define(fresh(), class extends HTMLElement {}, {extends: "bgsound"}));
  await run("define extends upper", () => customElements.define(fresh(), class extends HTMLElement {}, {extends: "P"}));
  await run("define prototype not object", () => {
    const C = function () {};
    C.prototype = 5;
    customElements.define(fresh(), C);
  });
  await run("define callback not function", () => {
    const C = class extends HTMLElement {};
    C.prototype.connectedCallback = 3;
    customElements.define(fresh(), C);
  });
  await run("define reads in order", () => {
    const read = [];
    const C = function () {};
    const prototype = new Proxy({}, {get(target, key) { read.push("p." + String(key)); return undefined; }});
    const handler = {get(target, key) {
      read.push(String(key));
      if (key === "prototype") return prototype;
      if (key === "formAssociated") return true;
      return target[key];
    }};
    customElements.define(fresh(), new Proxy(C, Object.assign({construct() { return {}; }}, handler)));
    return read.join(",");
  });
  await run("define observedAttributes with callback", () => {
    const read = [];
    const C = class extends HTMLElement { attributeChangedCallback() {} };
    Object.defineProperty(C, "observedAttributes", {get() { read.push("observed"); return ["a", "b"]; }});
    Object.defineProperty(C, "disabledFeatures", {get() { read.push("disabled"); return ["shadow"]; }});
    Object.defineProperty(C, "formAssociated", {get() { read.push("form"); return 0; }});
    customElements.define(fresh(), C);
    return read.join(",");
  });
  await run("define observedAttributes bad", () => {
    const C = class extends HTMLElement { attributeChangedCallback() {} };
    C.observedAttributes = 5;
    customElements.define(fresh(), C);
  });
  await run("define getter throws", () => {
    const C = class extends HTMLElement {};
    Object.defineProperty(C.prototype, "connectedCallback", {get() { throw new RangeError("nope"); }});
    customElements.define(fresh(), C);
  });
  await run("define while defining", () => {
    const C = class extends HTMLElement {};
    Object.defineProperty(C.prototype, "connectedCallback", {get() {
      customElements.define(fresh(), class extends HTMLElement {});
    }});
    customElements.define(fresh(), C);
  });
  await run("define failed leaves name free", () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    Object.defineProperty(C.prototype, "connectedCallback", {get() { throw new Error("x"); }});
    try { customElements.define(name, C); } catch (e) {}
    return String(customElements.get(name));
  });

  // get(), getName() and whenDefined().
  await run("get", () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    const before = customElements.get(name);
    customElements.define(name, C);
    return [String(before), customElements.get(name) === C, String(customElements.get("not-defined"))].join(" ");
  });
  await run("get invalid name", () => String(customElements.get("div")));
  await run("getName", () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    customElements.define(name, C);
    return [customElements.getName(C) === name, String(customElements.getName(class {}))].join(" ");
  });
  await run("getName not a function", () => customElements.getName(5));
  await run("whenDefined invalid", () => customElements.whenDefined("div").then(() => "resolved", (e) => e.name + ": " + e.message));
  await run("whenDefined same promise", () => {
    const name = fresh();
    return customElements.whenDefined(name) === customElements.whenDefined(name);
  });
  await run("whenDefined resolves", async () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    const order = [];
    const promise = customElements.whenDefined(name).then((value) => order.push(value === C ? "resolved C" : "resolved"));
    customElements.define(name, C);
    order.push("defined");
    await promise;
    return order.join(",");
  });
  await run("whenDefined defined", async () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    customElements.define(name, C);
    const first = customElements.whenDefined(name);
    return [first !== customElements.whenDefined(name), (await first) === C].join(" ");
  });

  // Upgrades by define().
  await run("upgrade on define order", () => {
    const name = fresh();
    const container = document.createElement("div");
    document.body.append(container);
    container.innerHTML = `<${name} id=u1><${name} id=u2></${name}></${name}><div id=host></div><${name} id=u4></${name}>`;
    const root = container.querySelector("#host").attachShadow({mode: "closed"});
    root.innerHTML = `<${name} id=u3></${name}>`;
    const detached = document.createElement(name);
    detached.id = "detached";
    const order = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); order.push(this.id); } });
    return order.join(",") + " | " + detached.matches(":defined");
  });
  await run("upgrade sees attributes and children", () => {
    const name = fresh();
    const container = document.createElement("div");
    document.body.append(container);
    container.innerHTML = `<${name} a=1 b=2><span></span></${name}>`;
    let seen;
    customElements.define(name, class extends HTMLElement {
      constructor() { super(); seen = [this.getAttribute("a"), this.children.length, this.isConnected, this.matches(":defined")].join(","); }
    });
    return seen + " " + container.firstChild.matches(":defined");
  });
  await run("upgrade callbacks", () => {
    const name = fresh();
    const container = document.createElement("div");
    document.body.append(container);
    container.innerHTML = `<${name} b=2 a=1 c=3></${name}>`;
    const log = [];
    customElements.define(name, class extends HTMLElement {
      static observedAttributes = ["a", "b", "z"];
      constructor() { super(); log.push("constructor"); }
      connectedCallback() { log.push("connected " + this.isConnected); }
      attributeChangedCallback(n, o, v, ns) { log.push(`attribute ${n} ${o} ${v} ${ns}`); }
    });
    return log.join(" | ");
  });
  await run("upgrade keeps the wrapper", () => {
    const name = fresh();
    const element = document.createElement(name);
    element.expando = 7;
    document.body.append(element);
    let self;
    const C = class extends HTMLElement { constructor() { super(); self = this; } };
    customElements.define(name, C);
    return [self === element, element instanceof C, element.expando, Object.getPrototypeOf(element) === C.prototype].join(" ");
  });
  await run("upgrade constructor throws", () => {
    const name = fresh();
    const element = document.createElement(name);
    document.body.append(element);
    customElements.define(name, class extends HTMLElement { constructor() { super(); throw new TypeError("boom"); } });
    return [element.matches(":defined"), element.constructor.name].join(" ");
  });
  await run("upgrade constructor without super", () => {
    const name = fresh();
    const element = document.createElement(name);
    document.body.append(element);
    customElements.define(name, class extends HTMLElement { constructor() { return {}; } });
    return element.matches(":defined");
  });
  await run("upgrade constructor returns other", () => {
    const name = fresh();
    const element = document.createElement(name);
    document.body.append(element);
    customElements.define(name, class extends HTMLElement { constructor() { super(); return document.createElement("div"); } });
    return element.matches(":defined");
  });
  await run("upgrade super twice", () => {
    const name = fresh();
    const element = document.createElement(name);
    document.body.append(element);
    let second;
    customElements.define(name, class extends HTMLElement {
      constructor() { super(); try { new.target.call ? Reflect.construct(HTMLElement, [], new.target) : 0; } catch (e) { second = e.name + ": " + e.message; } }
    });
    return second + " " + element.matches(":defined");
  });
  await run("upgrade disabled shadow", () => {
    const name = fresh();
    const element = document.createElement(name);
    element.attachShadow({mode: "open"});
    document.body.append(element);
    customElements.define(name, class extends HTMLElement { static disabledFeatures = ["shadow"]; });
    return element.matches(":defined");
  });
  await run("upgrade failed stays failed", () => {
    const name = fresh();
    const element = document.createElement(name);
    document.body.append(element);
    let calls = 0;
    customElements.define(name, class extends HTMLElement { constructor() { super(); calls++; throw new Error("first"); } });
    element.remove();
    document.body.append(element);
    customElements.upgrade(element);
    return calls + " " + element.matches(":defined");
  });

  // Upgrades on insertion and by upgrade().
  await run("upgrade on insertion", () => {
    const name = fresh();
    const log = [];
    const element = document.createElement(name);
    customElements.define(name, class extends HTMLElement { constructor() { super(); log.push("constructor " + this.isConnected); } });
    log.push("defined " + element.matches(":defined"));
    document.body.append(element);
    log.push("appended " + element.matches(":defined"));
    return log.join(" | ");
  });
  await run("upgrade on import", () => {
    const name = fresh();
    const log = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); log.push("constructor " + this.isConnected); } });
    const template = document.createElement("template");
    template.innerHTML = `<${name}></${name}>`;
    const element = document.importNode(template.content, true).firstChild;
    log.push("imported " + element.matches(":defined"));
    document.body.append(element);
    log.push("appended " + element.matches(":defined"));
    return log.join(" | ");
  });
  await run("upgrade in template content", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    const template = document.createElement("template");
    template.innerHTML = `<${name}></${name}>`;
    return template.content.firstChild.matches(":defined");
  });
  await run("upgrade innerHTML detached", () => {
    const name = fresh();
    const log = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); log.push("constructor " + this.isConnected); } });
    const div = document.createElement("div");
    div.innerHTML = `<${name}></${name}>`;
    log.push("set " + div.firstChild.matches(":defined"));
    return log.join(" | ");
  });
  await run("upgrade innerHTML timing", () => {
    const name = fresh();
    const log = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); log.push("constructor " + this.parentNode.childNodes.length); } });
    const div = document.createElement("div");
    document.body.append(div);
    div.innerHTML = `<${name}></${name}><p></p>`;
    log.push("after");
    return log.join(" | ");
  });
  await run("upgrade clone", () => {
    const name = fresh();
    const original = document.createElement(name);
    const log = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); log.push("constructor"); } });
    const copy = original.cloneNode();
    log.push("cloned " + copy.matches(":defined") + " " + original.matches(":defined"));
    return log.join(" | ");
  });
  await run("upgrade()", () => {
    const name = fresh();
    const container = document.createElement("div");
    container.innerHTML = `<${name} id=a></${name}><svg><${name} id=b></${name}></svg><span><${name} id=c></${name}></span>`;
    const host = document.createElement("div");
    container.append(host);
    host.attachShadow({mode: "open"}).innerHTML = `<${name} id=d></${name}>`;
    const order = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); order.push(this.id); } });
    order.push("defined");
    customElements.upgrade(container);
    return order.join(",");
  });
  await run("upgrade() of a node", () => {
    customElements.upgrade(document.createTextNode("t"));
    return "ok";
  });
  await run("upgrade() bad", () => customElements.upgrade(5));
  await run("upgrade by insertion order", () => {
    const name = fresh();
    const order = [];
    const fragment = document.createDocumentFragment();
    for (const id of ["f1", "f2"]) {
      const element = document.createElement("div");
      element.innerHTML = `<${name} id=${id}></${name}>`;
      fragment.append(element);
    }
    customElements.define(name, class extends HTMLElement { constructor() { super(); order.push(this.id); } });
    order.push("undefined " + fragment.querySelectorAll(":not(:defined)").length);
    document.body.append(fragment);
    return order.join(",");
  });
  await run("upgrade results", () => {
    const results = [];
    for (const make of [() => ({}), () => document.createTextNode("t"), () => document.createElement("div")]) {
      const name = fresh();
      const element = document.createElement(name);
      document.body.append(element);
      customElements.define(name, class extends HTMLElement { constructor() { super(); return make(); } });
      results.push(element.matches(":defined"));
    }
    return results.join(" ");
  });
  await run("thrown objects reported", () => {
    const log = [];
    const thrown = () => ({toString() { log.push("toString"); return "custom"; }});
    const name = fresh();
    customElements.define(name, class extends HTMLElement { constructor() { super(); throw thrown(); } });
    log.push(document.createElement(name).constructor.name);
    const later = fresh();
    document.body.append(document.createElement(later));
    customElements.define(later, class extends HTMLElement { constructor() { super(); throw thrown(); } });
    return log.join(" ");
  });
  await run("clones keep is values", () => {
    const log = [];
    const builtIn = fresh();
    customElements.define(builtIn, class extends HTMLButtonElement { constructor() { super(); log.push("built-in"); } }, {extends: "button"});
    const button = document.createElement("button", {is: builtIn});
    const results = [button.cloneNode(), document.importNode(button)].map((copy) => copy.outerHTML.replace(builtIn, "N") + " " + copy.matches(":defined"));
    const autonomous = fresh(), other = fresh();
    const before = document.createElement(autonomous, {is: other});
    customElements.define(autonomous, class extends HTMLElement { constructor() { super(); log.push("autonomous"); } });
    const copy = before.cloneNode();
    results.push(copy.outerHTML.replace(autonomous, "A").replace(autonomous, "A") + " " + copy.matches(":defined"));
    results.push(document.createElement(autonomous, {is: other}).outerHTML.replace(autonomous, "A").replace(autonomous, "A"));
    results.push(document.createElement("div", {is: other}).cloneNode().outerHTML.replace(other, "O"));
    return results.join(" | ") + " ; " + log.join(",");
  });
  await run("upgrade candidates in tree order", () => {
    const name = fresh();
    const order = [];
    const container = document.createElement("div");
    document.body.append(container);
    const make = (id) => Object.assign(document.createElement(name), {id});
    const last = make("last");
    container.append(last);
    const host = document.createElement("div");
    container.prepend(host);
    host.attachShadow({mode: "open"}).append(make("shadow"));
    const first = make("first");
    host.before(first);
    host.append(make("light"));
    const gone = make("gone");
    container.append(gone);
    gone.remove();
    customElements.define(name, class extends HTMLElement { constructor() { super(); order.push(this.id); } });
    order.push("defined " + gone.matches(":defined"));
    return order.join(",");
  });
  await run("upgrade by parser", async () => {
    const name = fresh();
    const order = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); order.push("constructor"); } });
    const frame = document.createElement("div");
    document.body.append(frame);
    frame.insertAdjacentHTML("beforeend", `<${name}></${name}>`);
    order.push("inserted");
    return order.join(",");
  });

  // createElement() and new.
  await run("createElement constructs", () => {
    const name = fresh();
    const log = [];
    const C = class extends HTMLElement {
      static observedAttributes = ["a"];
      constructor() { super(); log.push("constructor"); }
      attributeChangedCallback() { log.push("attribute"); }
    };
    customElements.define(name, C);
    const element = document.createElement(name);
    log.push([element instanceof C, element.matches(":defined"), element.localName].join(" "));
    return log.join(" | ");
  });
  await run("createElement upper", () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    customElements.define(name, C);
    return document.createElement(name.toUpperCase()) instanceof C;
  });
  await run("createElementNS constructs", () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    customElements.define(name, C);
    const element = document.createElementNS("http://www.w3.org/1999/xhtml", "p:" + name);
    const other = document.createElementNS("http://www.w3.org/2000/svg", name);
    return [element instanceof C, element.prefix, element.tagName, other instanceof C, other.matches(":defined")].join(" ");
  });
  await run("createElement constructor throws", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement { constructor() { super(); throw new SyntaxError("bad"); } });
    const element = document.createElement(name);
    return [Object.prototype.toString.call(element), element.localName, element.matches(":defined")].join(" ");
  });
  for (const [label, make] of [
    ["attributes", function () { this.setAttribute("a", "1"); }],
    ["children", function () { this.append("t"); }],
    ["parent", function () { document.body.append(this); }],
    ["other document", () => document.implementation.createHTMLDocument("").createElement("div")],
    ["not element", () => ({})],
    ["svg", () => document.createElementNS("http://www.w3.org/2000/svg", "g")],
  ]) {
    await run(`createElement result ${label}`, () => {
      const name = fresh();
      customElements.define(name, class extends HTMLElement {
        constructor() { super(); const result = make.call(this); if (result) return result; }
      });
      const element = document.createElement(name);
      const result = [Object.prototype.toString.call(element), element.matches(":defined")].join(" ");
      if (element.parentNode) element.remove();
      return result;
    });
  }
  await run("createElement without definition", () => {
    const element = document.createElement(fresh());
    return [Object.prototype.toString.call(element), element.matches(":defined")].join(" ");
  });
  await run("new", () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    customElements.define(name, C);
    const element = new C();
    return [element.localName, element.matches(":defined"), element.ownerDocument === document, element.isConnected].join(" ");
  });
  await run("new undefined", () => { const C = class extends HTMLElement {}; return new C(); });
  await run("new HTMLElement", () => new HTMLElement());
  await run("HTMLElement as function", () => HTMLElement());
  await run("new wrong interface", () => {
    const name = fresh();
    const C = class extends HTMLParagraphElement {};
    customElements.define(name, C);
    return new C();
  });
  await run("new other prototype", () => {
    const name = fresh();
    const C = class extends HTMLElement {};
    customElements.define(name, C);
    const element = Reflect.construct(HTMLElement, [], C);
    return [element instanceof C, Object.getPrototypeOf(element) === C.prototype].join(" ");
  });
  await run("new prototype not object", () => {
    const name = fresh();
    const C = function () { return Reflect.construct(HTMLElement, [], new.target); };
    customElements.define(name, C);
    C.prototype = 5;
    const element = new C();
    return Object.getPrototypeOf(element) === HTMLElement.prototype;
  });

  // :defined and states.
  await run("defined states", () => {
    const name = fresh();
    const plain = document.createElement("div");
    const undefinedElement = document.createElement(name);
    const isValue = document.createElement("p", {is: fresh()});
    const svg = document.createElementNS("http://www.w3.org/2000/svg", name);
    return [plain, undefinedElement, isValue, svg].map((element) => element.matches(":defined")).join(" ");
  });
  await run("defined parser", () => {
    const div = document.createElement("div");
    const name = fresh();
    div.innerHTML = `<${name}></${name}><p is=${fresh()}></p><unknown-element-name></unknown-element-name>`;
    return Array.from(div.children, (element) => element.matches(":defined")).join(" ");
  });

  // Reactions run once the call returns, or with no call, from a microtask.
  await run("reactions after the call", () => {
    const name = fresh();
    const log = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); log.push("constructor"); } });
    const div = document.createElement("div");
    div.innerHTML = `<${name}></${name}>`;
    log.push("parsed");
    document.body.append(div);
    log.push("appended");
    return log.join(",");
  });
  await run("reactions nested", () => {
    const outer = fresh(), inner = fresh();
    const log = [];
    customElements.define(inner, class extends HTMLElement { constructor() { super(); log.push("inner"); } });
    customElements.define(outer, class extends HTMLElement {
      constructor() { super(); log.push("outer start"); this.innerHTML = `<${inner}></${inner}>`; log.push("outer end"); }
    });
    const div = document.createElement("div");
    div.innerHTML = `<${outer}></${outer}>`;
    return log.join(",");
  });

  return JSON.stringify(cases, null, 1);
})()
