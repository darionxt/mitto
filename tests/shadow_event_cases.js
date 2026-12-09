// How events go through shadow trees and slots, which tests/test_page_shadow_dom.py runs in the Page program and
// compares with what Chrome 157 gave for the same script, in tests/data/shadow_event_cases.json. Its value is the record
// as JSON, each case's value or error by name: for each listener that ran, in order, its current target, the target and
// related target it saw, the phase and composedPath(), and what the event says once the dispatch is over.

(() => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") return Object.prototype.toString.call(value);
    return typeof value + ":" + String(value);
  };
  const cases = {};
  const run = (name, f) => {
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const label = (target) => {
    if (target === null || target === undefined) return String(target);
    if (target === window) return "window";
    if (target.id) return target.id;
    if (target.nodeType === Node.DOCUMENT_FRAGMENT_NODE && target.host) return "root(" + label(target.host) + ")";
    if (target.nodeType === Node.TEXT_NODE) return JSON.stringify(target.data);
    return target.nodeName;
  };
  const path = (event) => event.composedPath().map(label).join(",");
  // Builds a tree from markup in a fresh div in the document: an element with a shadow attribute gets a shadow root of
  // that mode, whose markup is the content of its first template child. Each tree's nodes, closed ones too, are kept
  // by id, and each shadow root as "root(host)".
  const trees = new Map();
  const build = (markup) => {
    const container = document.createElement("div");
    container.id = "container";
    document.body.append(container);
    container.innerHTML = markup;
    const found = {container};
    const attach = (scope) => {
      for (const element of Array.from(scope.querySelectorAll("*"))) {
        if (element.id) found[element.id] = element;
      }
      for (const element of Array.from(scope.querySelectorAll("[shadow]"))) {
        const template = element.querySelector(":scope > template");
        const root = element.attachShadow({mode: element.getAttribute("shadow"), slotAssignment: element.getAttribute("slotting") || "named"});
        root.append(template.content.cloneNode(true));
        template.remove();
        found["root(" + element.id + ")"] = root;
        attach(root);
      }
    };
    attach(container);
    trees.set(container, found);
    return container;
  };
  const nodes = (container) => trees.get(container);
  // Dispatches `event` at `target` with listeners on every node of the tree, the document and the window, and gives
  // what each saw, then the event's target, related target and composedPath() after the dispatch.
  const trace = (container, target, event, options = {}) => {
    const all = nodes(container);
    const seen = [];
    const listener = (e) => {
      let line = label(e.currentTarget) + ">" + label(e.target) + "/" + e.eventPhase;
      if ("relatedTarget" in e) line += "~" + label(e.relatedTarget);
      if ("source" in e) line += "^" + label(e.source);
      if (options.paths) line += "[" + path(e) + "]";
      if (options.windowEvent) line += "{" + (window.event === e ? "event" : label(window.event)) + "}";
      seen.push(line);
      if (options.stopAt === label(e.currentTarget)) e.stopPropagation();
    };
    const listened = [window, document, ...Object.values(all)];
    for (const node of listened) node.addEventListener(event.type, listener);
    const result = (typeof target === "string" ? all[target] : target).dispatchEvent(event);
    for (const node of listened) node.removeEventListener(event.type, listener);
    let after = "after:" + label(event.target) + "/" + label(event.srcElement) + "/" + event.eventPhase + "/" + label(event.currentTarget);
    if ("relatedTarget" in event) after += "~" + label(event.relatedTarget);
    if ("source" in event) after += "^" + label(event.source);
    after += "[" + path(event) + "] " + result;
    return seen.join(" ") + " | " + after;
  };
  const NESTED = '<div id=host shadow=open><template><div id=inside><div id=inner shadow=open><template><span id=deep></span></template></div></div></template></div>';

  for (const composed of [false, true]) {
    for (const mode of ["open", "closed"]) {
      run(`event in ${mode} tree, composed ${composed}`, () => {
        const c = build(`<div id=host shadow=${mode}><template><p id=inside><b id=deep></b></p></template></div>`);
        return trace(c, "deep", new Event("x", {bubbles: true, composed}), {paths: true});
      });
    }
    run(`event in nested trees, composed ${composed}`, () => {
      return trace(build(NESTED), "deep", new Event("x", {bubbles: true, composed}), {paths: true});
    });
    run(`event in closed tree in open tree, composed ${composed}`, () => {
      const c = build('<div id=host shadow=open><template><div id=inside><div id=inner shadow=closed><template><span id=deep></span></template></div></div></template></div>');
      return trace(c, "deep", new Event("x", {bubbles: true, composed}), {paths: true});
    });
    run(`event in open tree in closed tree, composed ${composed}`, () => {
      const c = build('<div id=host shadow=closed><template><div id=inside><div id=inner shadow=open><template><span id=deep></span></template></div></div></template></div>');
      return trace(c, "deep", new Event("x", {bubbles: true, composed}), {paths: true});
    });
    run(`event at shadow root, composed ${composed}`, () => {
      const c = build('<div id=host shadow=open><template><p id=inside></p></template></div>');
      return trace(c, c.firstChild.shadowRoot, new Event("x", {bubbles: true, composed}), {paths: true});
    });
    run(`event at slotted node, composed ${composed}`, () => {
      const c = build('<div id=host shadow=open><template><div id=wrap><slot id=slot></slot></div></template><span id=light></span></div>');
      return trace(c, "light", new Event("x", {bubbles: true, composed}), {paths: true});
    });
    run(`event at node slotted twice, composed ${composed}`, () => {
      const c = build('<div id=host shadow=open><template><div id=inner shadow=closed><template><slot id=last></slot></template><slot id=pass></slot></div></template><span id=light></span></div>');
      return trace(c, "light", new Event("x", {bubbles: true, composed}), {paths: true});
    });
    run(`event at fallback, composed ${composed}`, () => {
      const c = build('<div id=host shadow=open><template><slot id=slot><i id=fallback></i></slot></template></div>');
      return trace(c, "fallback", new Event("x", {bubbles: true, composed}), {paths: true});
    });
    run(`event at unassigned child, composed ${composed}`, () => {
      const c = build('<div id=host shadow=open><template><slot id=slot name=x></slot></template><span id=light></span></div>');
      return trace(c, "light", new Event("x", {bubbles: true, composed}), {paths: true});
    });
    run(`event at manually slotted node, composed ${composed}`, () => {
      const c = build('<div id=host shadow=open slotting=manual><template><slot id=s1></slot><slot id=s2></slot></template><span id=light></span></div>');
      const all = nodes(c);
      all.s2.assign(all.light);
      return trace(c, "light", new Event("x", {bubbles: true, composed}), {paths: true});
    });
  }
  run("event that does not bubble", () => trace(build(NESTED), "deep", new Event("x", {composed: true})));
  run("stopPropagation at shadow root", () => trace(build(NESTED), "deep", new Event("x", {bubbles: true, composed: true}), {stopAt: "root(inner)"}));
  run("stopPropagation at host", () => trace(build(NESTED), "deep", new Event("x", {bubbles: true, composed: true}), {stopAt: "inner"}));
  run("window.event", () => trace(build(NESTED), "deep", new Event("x", {bubbles: true, composed: true}), {windowEvent: true}));
  run("tree out of the document", () => {
    const c = build(NESTED);
    c.remove();
    return trace(c, "deep", new Event("x", {bubbles: true, composed: true}), {paths: true});
  });
  run("host with no parent", () => {
    const host = document.createElement("div");
    host.id = "lone";
    const root = host.attachShadow({mode: "open"});
    root.innerHTML = "<p id=inside></p>";
    const seen = [];
    for (const node of [host, root, root.firstChild]) node.addEventListener("x", (e) => seen.push(label(e.currentTarget) + ">" + label(e.target) + "[" + path(e) + "]"));
    const e = new Event("x", {bubbles: true, composed: true});
    root.firstChild.dispatchEvent(e);
    return seen.join(" ") + " | after:" + label(e.target);
  });
  run("click in shadow tree", () => {
    const c = build('<div id=host shadow=open><template><button id=button></button></template></div>');
    const all = nodes(c);
    const seen = [];
    for (const node of [document, all.host, all["root(host)"], all.button]) node.addEventListener("click", (e) => seen.push(label(e.currentTarget) + ">" + label(e.target) + "/" + e.composed));
    all.button.click();
    return seen.join(" ");
  });
  run("listener moves target", () => {
    const c = build(NESTED);
    const all = nodes(c);
    const seen = [];
    all.deep.addEventListener("x", () => document.body.append(all.deep));
    for (const node of [document, all.host, all.inner, all["root(inner)"]]) node.addEventListener("x", (e) => seen.push(label(e.currentTarget) + ">" + label(e.target)));
    const e = new Event("x", {bubbles: true, composed: true});
    all.deep.dispatchEvent(e);
    return seen.join(" ") + " | after:" + label(e.target);
  });
  run("composedPath after dispatch", () => {
    const c = build(NESTED);
    const e = new Event("x", {bubbles: true, composed: true});
    nodes(c).deep.dispatchEvent(e);
    return path(e) + "|" + label(e.target);
  });
  run("redispatch", () => {
    const c = build(NESTED);
    const all = nodes(c);
    const e = new Event("x", {bubbles: true, composed: true});
    all.deep.dispatchEvent(e);
    return trace(c, "inside", e, {paths: true});
  });

  // Related targets.
  const RELATED = '<div id=host shadow=open><template><div id=a><b id=a1></b></div><div id=b shadow=open><template><i id=b1></i></template></div><slot id=slot></slot></template><span id=light></span></div><p id=outside></p>';
  for (const [name, target, related, composed] of [
    ["same tree", "a1", "a", true],
    ["related outside", "a1", "outside", true],
    ["target outside", "outside", "a1", true],
    ["related in inner tree", "a1", "b1", true],
    ["target in inner tree", "b1", "a1", true],
    ["target and related the same", "a1", "a1", true],
    ["related is host", "a1", "host", true],
    ["related is shadow root", "a1", "root(host)", true],
    ["related slotted", "a1", "light", true],
    ["target slotted", "light", "a1", true],
    ["related in inner tree, not composed", "b1", "a1", false],
    ["same tree, not composed", "a1", "a", false],
  ]) {
    run(`MouseEvent ${name}`, () => {
      const c = build(RELATED);
      const all = nodes(c);
      return trace(c, target, new MouseEvent("x", {bubbles: true, composed, relatedTarget: all[related]}), {paths: true});
    });
  }
  run("FocusEvent related in inner tree", () => {
    const c = build(RELATED);
    return trace(c, "a1", new FocusEvent("x", {bubbles: true, composed: true, relatedTarget: nodes(c).b1}));
  });
  run("PointerEvent related outside", () => {
    const c = build(RELATED);
    return trace(c, "b1", new PointerEvent("x", {bubbles: true, composed: true, relatedTarget: nodes(c).outside}));
  });
  run("MouseEvent related window", () => {
    const c = build(RELATED);
    return trace(c, "a1", new MouseEvent("x", {bubbles: true, composed: true, relatedTarget: window}));
  });
  run("MouseEvent related in other document", () => {
    const c = build(RELATED);
    const other = document.implementation.createHTMLDocument("").body;
    return trace(c, "a1", new MouseEvent("x", {bubbles: true, composed: true, relatedTarget: other}));
  });
  run("MouseEvent related in tree out of the document", () => {
    const c = build(RELATED);
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "closed"});
    root.innerHTML = "<em id=far></em>";
    return trace(c, "a1", new MouseEvent("x", {bubbles: true, composed: true, relatedTarget: root.firstChild}));
  });
  run("MouseEvent redispatch", () => {
    const c = build(RELATED);
    const all = nodes(c);
    const e = new MouseEvent("x", {bubbles: true, composed: true, relatedTarget: all.b1});
    all.a1.dispatchEvent(e);
    return label(e.relatedTarget) + " " + trace(c, "outside", e);
  });
  run("CustomEvent with relatedTarget detail", () => {
    const c = build(RELATED);
    return trace(c, "a1", new CustomEvent("x", {bubbles: true, composed: true, detail: nodes(c).b1}));
  });

  run("WheelEvent related in inner tree", () => {
    const c = build(RELATED);
    return trace(c, "a1", new WheelEvent("x", {bubbles: true, composed: true, relatedTarget: nodes(c).b1}));
  });
  run("WheelEvent target and related the same", () => {
    const c = build(RELATED);
    return trace(c, "a1", new WheelEvent("x", {bubbles: true, composed: true, relatedTarget: nodes(c).a1}));
  });
  run("DragEvent target and related the same", () => {
    const c = build(RELATED);
    return trace(c, "a1", new DragEvent("x", {bubbles: true, composed: true, relatedTarget: nodes(c).a1}));
  });

  run("WheelEvent not composed in shadow tree", () => {
    const c = build(RELATED);
    return trace(c, "a1", new WheelEvent("x", {bubbles: true, relatedTarget: nodes(c).a}));
  });

  // Sources, which ToggleEvent, CommandEvent and InterestEvent retarget, and which shape the path as related targets do.
  const SOURCES = '<div id=host shadow=closed><template><div id=a><b id=a1></b></div><div id=b shadow=open><template><i id=b1></i></template></div></template></div><p id=outside></p>';
  for (const [name, target, source] of [
    ["source in same tree", "a1", "a"],
    ["source outside", "a1", "outside"],
    ["target outside", "outside", "a1"],
    ["source in inner tree", "a1", "b1"],
    ["target in inner tree", "b1", "a1"],
    ["source is target", "a1", "a1"],
  ]) {
    run(`ToggleEvent ${name}`, () => {
      const c = build(SOURCES);
      return trace(c, target, new ToggleEvent("x", {bubbles: true, composed: true, source: nodes(c)[source]}), {paths: true});
    });
  }
  run("ToggleEvent not composed, source outside", () => {
    const c = build(SOURCES);
    return trace(c, "a1", new ToggleEvent("x", {bubbles: true, source: nodes(c).outside}));
  });
  run("ToggleEvent source read outside dispatch", () => {
    const c = build(SOURCES);
    const e = new ToggleEvent("x", {source: nodes(c).a1});
    return label(e.source);
  });
  // CommandEvent and InterestEvent retarget their sources as ToggleEvent does.
  for (const Interface of ["CommandEvent", "InterestEvent"]) {
    for (const [name, target, source] of [
      ["source in same tree", "a1", "a"],
      ["source outside", "a1", "outside"],
      ["target outside", "outside", "a1"],
      ["source in inner tree", "a1", "b1"],
    ]) {
      run(`${Interface} traced ${name}`, () => {
        const c = build(SOURCES);
        return trace(c, target, new window[Interface]("x", {bubbles: true, composed: true, source: nodes(c)[source]}), {paths: true});
      });
    }
    run(`${Interface} source read outside dispatch`, () => {
      const c = build(SOURCES);
      return label(new window[Interface]("x", {source: nodes(c).a1}).source);
    });
  }
  run("CommandEvent members", () => {
    const e = new CommandEvent("x", {command: "--y", source: document.body});
    const d = new CommandEvent("x");
    return [e.command, label(e.source), JSON.stringify(d.command), label(d.source),
            "command" in InterestEvent.prototype, CommandEvent.length, InterestEvent.length].join(" ");
  });
  run("CommandEvent source in same tree", () => {
    const c = build(SOURCES);
    const all = nodes(c);
    const seen = [];
    for (const node of [document, all.host, all["root(host)"], all.a, all.a1]) {
      node.addEventListener("command", (e) => seen.push(label(e.currentTarget) + ">" + label(e.target)));
    }
    all.a1.dispatchEvent(new CommandEvent("command", {bubbles: true, composed: true, source: all.a, command: "--x"}));
    return seen.join(" ");
  });
  run("SubmitEvent submitter in same tree", () => {
    const c = build(SOURCES);
    const all = nodes(c);
    const seen = [];
    const button = document.createElement("button");
    all.a.append(button);
    for (const node of [document, all.host, all["root(host)"], all.a, all.a1]) {
      node.addEventListener("submit", (e) => seen.push(label(e.currentTarget) + ">" + label(e.target)));
    }
    all.a1.dispatchEvent(new SubmitEvent("submit", {bubbles: true, composed: true, submitter: button}));
    return seen.join(" ");
  });

  return JSON.stringify(cases, null, 1);
})()
