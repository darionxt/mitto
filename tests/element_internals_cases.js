// What attachInternals(), ElementInternals and its CustomStateSet do, :state(), and a fragment parse's customized
// built-in elements, which tests/test_page_custom_elements.py runs in the Page program and compares with what Chrome
// 157 gave for the same script, in tests/data/element_internals_cases.json. Its value is a promise for the record as
// JSON, each case's value or error by name. The members of form-associated custom elements are left out: they are
// Known Gaps, with forms.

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
  const fresh = (prefix = "x-i") => `${prefix}-${++counter}`;
  const tryCall = (f) => {
    try {
      return show(f());
    } catch (e) {
      return "threw " + e.name + ": " + e.message;
    }
  };

  // attachInternals()'s checks, in their order.
  await run("attach on a built-in", () => document.createElement("div").attachInternals());
  await run("attach on an undefined element", () => document.createElement(fresh()).attachInternals());
  await run("attach on a customized built-in", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLParagraphElement {}, {extends: "p"});
    return document.createElement("p", {is: name}).attachInternals();
  });
  await run("attach with an is value", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    return document.createElement(name, {is: fresh()}).attachInternals();
  });
  await run("attach disabled", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement { static disabledFeatures = ["internals"]; });
    return document.createElement(name).attachInternals();
  });
  await run("attach twice", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    const element = document.createElement(name);
    element.attachInternals();
    return element.attachInternals();
  });
  await run("attach before upgrade", () => {
    const name = fresh();
    const element = document.createElement(name);
    customElements.define(name, class extends HTMLElement {});
    return tryCall(() => element.attachInternals()) + " ; " + (customElements.upgrade(element), show(element.attachInternals()));
  });
  await run("attach in the constructor", () => {
    const name = fresh();
    let inside;
    customElements.define(name, class extends HTMLElement { constructor() { super(); inside = this.attachInternals(); } });
    const element = document.createElement(name);
    return show(inside) + " " + (inside instanceof ElementInternals) + " ; " + tryCall(() => element.attachInternals());
  });
  await run("attach after a failed upgrade", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement { constructor() { super(); throw new Error("no"); } });
    const div = document.createElement("div");
    div.innerHTML = `<${name}></${name}>`;
    return tryCall(() => div.firstChild.attachInternals());
  });
  await run("attach in a template's document", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    const template = document.createElement("template");
    template.innerHTML = `<${name}></${name}>`;
    return tryCall(() => template.content.firstChild.attachInternals());
  });

  // shadowRoot.
  await run("shadowRoot", () => {
    const name = fresh();
    let log = [];
    customElements.define(name, class extends HTMLElement {
      constructor() {
        super();
        const internals = this.attachInternals();
        log.push(show(internals.shadowRoot));
        const open = this.attachShadow({mode: "closed"});
        log.push(internals.shadowRoot === open);
      }
    });
    document.createElement(name);
    return log.join(" ");
  });
  await run("shadowRoot attached before the upgrade", () => {
    const name = fresh();
    const element = document.createElement(name);
    element.attachShadow({mode: "closed"});
    let internals;
    customElements.define(name, class extends HTMLElement { constructor() { super(); internals = this.attachInternals(); } });
    customElements.upgrade(element);
    return show(internals.shadowRoot);
  });
  await run("shadowRoot attached after", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    const element = document.createElement(name);
    const internals = element.attachInternals();
    const root = element.attachShadow({mode: "open"});
    return internals.shadowRoot === root;
  });
  await run("shadowRoot of a declarative root", () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    const div = document.createElement("div");
    div.setHTMLUnsafe(`<${name}><template shadowrootmode=closed><p>in</p></template></${name}>`);
    const element = div.firstChild;
    const internals = element.attachInternals();
    return show(internals.shadowRoot) + " " + (internals.shadowRoot && internals.shadowRoot.firstChild.textContent);
  });
  await run("shadowRoot of a declarative root taken over before the upgrade", () => {
    const name = fresh();
    const div = document.createElement("div");
    div.setHTMLUnsafe(`<${name}><template shadowrootmode=open><p>in</p></template></${name}>`);
    const element = div.firstChild;
    const root = element.attachShadow({mode: "open"});
    let internals;
    customElements.define(name, class extends HTMLElement { constructor() { super(); internals = this.attachInternals(); } });
    customElements.upgrade(element);
    return (internals.shadowRoot === root) + " " + root.childNodes.length;
  });
  await run("shadowRoot of a clone", () => {
    const name = fresh();
    const element = document.createElement(name);
    element.attachShadow({mode: "closed", clonable: true});
    let made = [];
    customElements.define(name, class extends HTMLElement { constructor() { super(); made.push(this.attachInternals()); } });
    customElements.upgrade(element);
    const copy = element.cloneNode(true);
    customElements.upgrade(copy);
    return made.map((internals) => show(internals.shadowRoot)).join(" ");
  });

  // states.
  const internalsOf = () => {
    const name = fresh();
    customElements.define(name, class extends HTMLElement {});
    const element = document.createElement(name);
    return [element, element.attachInternals()];
  };
  await run("states initial", () => {
    const [, internals] = internalsOf();
    const states = internals.states;
    return [states instanceof CustomStateSet, states === internals.states, states.size, states.has("a"),
            String(states), Object.prototype.toString.call(states)].join(" ");
  });
  await run("states add has delete", () => {
    const [, internals] = internalsOf();
    const states = internals.states;
    states.add("b");
    states.add("a");
    states.add("b");
    states.add("");
    states.add("--x\ty");
    const before = [...states].join(",");
    const deleted = [states.delete("b"), states.delete("missing")].join(",");
    return `${before} | ${deleted} | ${[...states].join(",")} | ${states.size} ${states.has("a")}`;
  });
  await run("states clear", () => {
    const [, internals] = internalsOf();
    internals.states.add("a");
    internals.states.add("b");
    const result = internals.states.clear();
    return show(result) + " " + internals.states.size;
  });
  await run("states iteration live", () => {
    const [, internals] = internalsOf();
    const states = internals.states;
    states.add("one");
    states.add("two");
    states.add("three");
    const log = [];
    const values = states.values();
    states.delete("one");
    log.push(values.next().value);
    states.add("four");
    log.push(values.next().value, values.next().value);
    states.clear();
    log.push(values.next().done);
    return log.join(",");
  });
  await run("states entries keys forEach", () => {
    const [, internals] = internalsOf();
    const states = internals.states;
    states.add("a");
    states.add("b");
    const log = [JSON.stringify([...states.entries()]), JSON.stringify([...states.keys()])];
    states.forEach(function (value, key, set) { log.push(`${value}=${key} ${set === states} ${this}`); }, "this");
    return log.join(" | ");
  });
  await run("states members", () => {
    const [, internals] = internalsOf();
    const states = internals.states;
    return [typeof states.supports, typeof states.add, typeof states.delete, typeof states.clear,
            states[Symbol.iterator] === states.values, CustomStateSet.prototype.add.length].join(" ");
  });
  await run("states of another element", () => {
    const [, first] = internalsOf();
    const [, second] = internalsOf();
    first.states.add("a");
    return second.states.has("a") + " " + (first.states === second.states);
  });

  // :state(), as querySelector(), matches() and closest() read it.
  await run(":state matching", () => {
    const [element, internals] = internalsOf();
    document.body.append(element);
    const log = [element.matches(":state(on)")];
    internals.states.add("on");
    log.push(element.matches(":state(on)"), element.matches(":state(ON)"), element.matches(":not(:state(on))"));
    log.push(document.querySelector(":state(on)") === element, element.matches(":is(:state(off), :state(on))"));
    internals.states.delete("on");
    log.push(element.matches(":state(on)"));
    element.remove();
    return log.join(" ");
  });
  await run(":state parsing", () => {
    const element = document.createElement("div");
    return [":state()", ":state(a b)", ":state(1)", ":state(--a)", ":state( a )", ":state(\\31 a)", ":--a", "::state(a)"]
      .map((selector) => selector + "=" + tryCall(() => element.matches(selector))).join(" | ");
  });
  await run(":state in a shadow tree", () => {
    const [element, internals] = internalsOf();
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open"});
    root.append(element);
    internals.states.add("x");
    return [root.querySelector(":state(x)") === element, host.matches(":state(x)"), element.matches(":host(:state(x)) *")].join(" ");
  });
  await run(":state of a built-in", () => {
    const div = document.createElement("div");
    return div.matches(":state(x)");
  });

  // A fragment parse's customized built-in elements, which its is attribute names.
  await run("fragment customized built-ins", () => {
    const log = [];
    const builtIn = fresh(), autonomous = fresh();
    customElements.define(builtIn, class extends HTMLButtonElement { constructor() { super(); log.push("built-in"); } }, {extends: "button"});
    customElements.define(autonomous, class extends HTMLElement { constructor() { super(); log.push("autonomous"); } });
    const div = document.createElement("div");
    div.innerHTML = `<button is="${builtIn}"></button><${autonomous} is="x-other"></${autonomous}><div is="x-none"></div>`;
    const [button, auto, plain] = div.children;
    return [log.join(","), button.matches(":defined"), Object.getPrototypeOf(button) !== HTMLButtonElement.prototype,
            auto.matches(":defined"), plain.matches(":defined"), button.cloneNode().matches(":defined")].join(" ");
  });

  // ARIA strings, which the internals keep apart from the element's attributes.
  await run("aria reflection", () => {
    const [element, internals] = internalsOf();
    internals.role = "button";
    internals.ariaLabel = "label";
    internals.ariaLabel = null;
    return [internals.role, show(internals.ariaLabel), element.getAttribute("role"), show(element.role)].join(" ");
  });

  return JSON.stringify(cases);
})()
