// What the callbacks that changes of the DOM queue for custom elements do and when they run, which
// tests/test_page_custom_elements.py runs in the Page program and compares with what Chrome 157 gave for the same script,
// in tests/data/custom_element_reaction_cases.json. Its value is a promise for the record as JSON, each case's value or
// error by name.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") return Object.prototype.toString.call(value);
    return typeof value + ":" + String(value);
  };
  const cases = {};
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
  const fresh = (prefix = "x-r") => `${prefix}-${++counter}`;
  const settle = () => new Promise((resolve) => setTimeout(resolve, 0));
  // A class that logs each callback, with its arguments, into `log`.
  const logging = (log, observed = []) => class extends HTMLElement {
    static observedAttributes = observed;
    constructor() { super(); log.push("constructor"); }
    connectedCallback() { log.push("connected " + this.isConnected); }
    disconnectedCallback() { log.push("disconnected " + this.isConnected); }
    adoptedCallback(oldDocument, newDocument) {
      log.push("adopted " + (oldDocument === document) + " " + (newDocument === document));
    }
    attributeChangedCallback(name, oldValue, newValue, namespace) {
      log.push(`attribute ${name} ${oldValue} ${newValue} ${namespace}`);
    }
  };
  const define = (log, observed) => {
    const name = fresh();
    customElements.define(name, logging(log, observed));
    return name;
  };

  // connectedCallback and disconnectedCallback.
  await run("connected and disconnected", () => {
    const log = [];
    const element = document.createElement(define(log));
    log.push("created");
    document.body.append(element);
    log.push("appended");
    element.remove();
    log.push("removed");
    return log.join(" | ");
  });
  await run("connected in a subtree", () => {
    const log = [];
    const name = define(log);
    const div = document.createElement("div");
    div.append(document.createElement(name), document.createElement(name));
    log.length = 0;
    document.body.append(div);
    log.push("appended");
    div.remove();
    return log.join(" | ");
  });
  await run("connected order", () => {
    const order = [];
    const name = fresh();
    customElements.define(name, class extends HTMLElement {
      connectedCallback() { order.push(this.id); }
      disconnectedCallback() { order.push("-" + this.id); }
    });
    const div = document.createElement("div");
    div.innerHTML = `<${name} id=a><${name} id=b></${name}></${name}><${name} id=c></${name}>`;
    document.body.append(div);
    div.remove();
    return order.join(",");
  });
  await run("not connected to a fragment", () => {
    const log = [];
    const fragment = document.createDocumentFragment();
    fragment.append(document.createElement(define(log)));
    return log.join(" | ");
  });
  await run("connected in a shadow tree", () => {
    const log = [];
    const name = define(log);
    const host = document.createElement("div");
    host.attachShadow({mode: "open"}).append(document.createElement(name));
    log.push("in a detached host");
    document.body.append(host);
    log.push("host appended");
    host.remove();
    return log.join(" | ");
  });
  await run("reinserted", () => {
    const log = [];
    const element = document.createElement(define(log));
    document.body.append(element);
    document.body.append(element);
    log.push("again");
    element.remove();
    return log.join(" | ");
  });
  await run("replaceWith and replaceChild", () => {
    const log = [];
    const name = define(log);
    const a = document.createElement(name);
    const b = document.createElement(name);
    document.body.append(a);
    a.replaceWith(b);
    log.push("replaced");
    document.body.replaceChild(a, b);
    a.remove();
    return log.join(" | ");
  });
  await run("textContent and innerHTML remove", () => {
    const log = [];
    const name = define(log);
    const div = document.createElement("div");
    document.body.append(div);
    div.innerHTML = `<${name}></${name}>`;
    log.push("set");
    div.textContent = "";
    log.push("cleared");
    div.remove();
    return log.join(" | ");
  });

  // When the reactions run: once the call that queued them returns.
  await run("reactions after the call", () => {
    const log = [];
    const element = document.createElement(define(log, ["a"]));
    document.body.append(element);
    log.length = 0;
    const result = element.setAttribute("a", "1");
    log.push("returned " + result);
    element.remove();
    return log.join(" | ");
  });
  await run("reactions inside a callback", () => {
    const log = [];
    const inner = fresh(), outer = fresh();
    customElements.define(inner, class extends HTMLElement {
      connectedCallback() { log.push("inner connected"); }
    });
    customElements.define(outer, class extends HTMLElement {
      connectedCallback() {
        log.push("outer connected");
        this.append(document.createElement(inner));
        log.push("outer appended");
      }
    });
    const element = document.createElement(outer);
    document.body.append(element);
    log.push("done");
    element.remove();
    return log.join(" | ");
  });
  await run("reactions of several elements", () => {
    const log = [];
    const name = fresh();
    customElements.define(name, class extends HTMLElement {
      static observedAttributes = ["a"];
      connectedCallback() { log.push("connected " + this.id); }
      attributeChangedCallback(attribute, oldValue, newValue) { log.push(`${this.id} ${attribute}=${newValue}`); }
    });
    const div = document.createElement("div");
    div.innerHTML = `<${name} id=x a=1></${name}><${name} id=y a=2></${name}>`;
    document.body.append(div);
    log.push("appended");
    div.remove();
    return log.join(" | ");
  });
  await run("callback throws", () => {
    const log = [];
    const name = fresh();
    customElements.define(name, class extends HTMLElement {
      connectedCallback() { log.push("first"); throw new Error("connected"); }
      disconnectedCallback() { log.push("second"); }
    });
    const element = document.createElement(name);
    document.body.append(element);
    element.remove();
    return log.join(" | ");
  });

  // attributeChangedCallback.
  await run("attribute observed", () => {
    const log = [];
    const element = document.createElement(define(log, ["a", "b"]));
    log.length = 0;
    element.setAttribute("a", "1");
    element.setAttribute("a", "2");
    element.setAttribute("a", "2");
    element.setAttribute("c", "3");
    element.removeAttribute("a");
    element.removeAttribute("a");
    element.toggleAttribute("b");
    element.toggleAttribute("b");
    return log.join(" | ");
  });
  await run("attribute namespaced", () => {
    const log = [];
    const element = document.createElement(define(log, ["a"]));
    log.length = 0;
    element.setAttributeNS("urn:x", "p:a", "1");
    element.setAttributeNS("urn:x", "q:a", "2");
    element.removeAttributeNS("urn:x", "a");
    element.setAttributeNS(null, "a", "3");
    return log.join(" | ");
  });
  await run("attribute through Attr", () => {
    const log = [];
    const element = document.createElement(define(log, ["a"]));
    log.length = 0;
    const attr = document.createAttribute("a");
    attr.value = "1";
    element.setAttributeNode(attr);
    attr.value = "2";
    attr.nodeValue = "3";
    attr.textContent = "4";
    element.removeAttributeNode(attr);
    attr.value = "5";
    element.attributes.setNamedItem(attr);
    element.attributes.removeNamedItem("a");
    return log.join(" | ");
  });
  await run("attribute reflected", () => {
    const log = [];
    const element = document.createElement(define(log, ["id", "class", "data-x", "title"]));
    log.length = 0;
    element.id = "i";
    element.className = "c";
    element.classList.add("d");
    element.dataset.x = "y";
    element.title = "t";
    return log.join(" | ");
  });
  await run("attribute on a clone", () => {
    const log = [];
    const name = define(log, ["a"]);
    const element = document.createElement(name);
    element.setAttribute("a", "1");
    log.length = 0;
    const copy = element.cloneNode();
    return log.join(" | ") + " ; " + copy.getAttribute("a");
  });
  await run("attribute before upgrade", () => {
    const log = [];
    const name = fresh();
    const element = document.createElement(name);
    element.setAttribute("a", "1");
    customElements.define(name, logging(log, ["a"]));
    customElements.upgrade(element);
    element.setAttribute("a", "2");
    return log.join(" | ");
  });
  await run("attribute of a failed element", () => {
    const log = [];
    const name = fresh();
    customElements.define(name, class extends HTMLElement {
      static observedAttributes = ["a"];
      constructor() { super(); throw new Error("no"); }
      attributeChangedCallback() { log.push("changed"); }
    });
    const element = document.createElement("div");
    element.innerHTML = `<${name}></${name}>`;
    document.body.append(element);
    element.firstChild.setAttribute("a", "1");
    element.remove();
    return log.join(" | ") + " ; " + element.firstChild.matches(":defined");
  });

  // adoptedCallback.
  await run("adopted", () => {
    const log = [];
    const name = define(log);
    const other = document.implementation.createHTMLDocument("");
    const element = document.createElement(name);
    document.body.append(element);
    log.length = 0;
    other.adoptNode(element);
    log.push("adopted away");
    document.body.append(element);
    log.push("appended back");
    element.remove();
    return log.join(" | ");
  });
  await run("adopted through append", () => {
    const log = [];
    const name = define(log);
    const other = document.implementation.createHTMLDocument("");
    const element = document.createElement(name);
    document.body.append(element);
    log.length = 0;
    other.body.append(element);
    log.push("moved");
    return log.join(" | ");
  });
  await run("adopted in a subtree", () => {
    const log = [];
    const name = define(log);
    const other = document.implementation.createHTMLDocument("");
    const div = document.createElement("div");
    div.append(document.createElement(name));
    const host = document.createElement("div");
    host.attachShadow({mode: "open"}).append(document.createElement(name));
    div.append(host);
    log.length = 0;
    other.adoptNode(div);
    return log.join(" | ");
  });
  await run("not adopted by import", () => {
    const log = [];
    const name = define(log);
    const other = document.implementation.createHTMLDocument("");
    const element = document.createElement(name);
    log.length = 0;
    const copy = other.importNode(element);
    return log.join(" | ") + " ; " + copy.matches(":defined");
  });

  // connectedMoveCallback, or disconnected and connected, for moveBefore().
  await run("moveBefore with connectedMoveCallback", () => {
    const log = [];
    const name = fresh();
    customElements.define(name, class extends HTMLElement {
      connectedCallback() { log.push("connected"); }
      disconnectedCallback() { log.push("disconnected"); }
      connectedMoveCallback() { log.push("moved"); }
    });
    const a = document.createElement("div");
    const b = document.createElement("div");
    document.body.append(a, b);
    const element = document.createElement(name);
    a.append(element);
    log.length = 0;
    b.moveBefore(element, null);
    log.push("done");
    a.remove();
    b.remove();
    return log.join(" | ");
  });
  await run("moveBefore without connectedMoveCallback", () => {
    const log = [];
    const element = document.createElement(define(log));
    const a = document.createElement("div");
    const b = document.createElement("div");
    document.body.append(a, b);
    a.append(element);
    log.length = 0;
    b.moveBefore(element, null);
    log.push("done");
    a.remove();
    b.remove();
    return log.join(" | ");
  });
  await run("moveBefore of a subtree", () => {
    const order = [];
    const name = fresh();
    customElements.define(name, class extends HTMLElement {
      connectedMoveCallback() { order.push(this.id); }
    });
    const a = document.createElement("div");
    const b = document.createElement("div");
    document.body.append(a, b);
    const outer = document.createElement(name);
    outer.id = "outer";
    const inner = document.createElement(name);
    inner.id = "inner";
    outer.append(inner);
    a.append(outer);
    b.moveBefore(outer, null);
    a.remove();
    b.remove();
    return order.join(",");
  });

  return JSON.stringify(cases);
})()
