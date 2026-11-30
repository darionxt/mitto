// What the Sanitizer API's Sanitizer gives, which tests/test_page_sanitizer.py
// runs in the Page program and compares with what Chrome 157 gave for the same
// script, in tests/data/sanitizer_cases.json: its constructor, get(), the
// checks of a configuration, the order of what get() lists, and each modifier.
// Its value is the record as JSON, each case's value or error by name.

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
  const get = (config) => new Sanitizer(config).get();
  // What each step of a sequence of modifiers returns, and get() after it.
  const steps = (config, ...calls) => {
    const sanitizer = new Sanitizer(config);
    const results = calls.map(([method, ...args]) => tryIt(() => sanitizer[method](...args)));
    return results.join(" ") + " | " + JSON.stringify(sanitizer.get());
  };

  // The constructor.
  run("default", () => get());
  run("default preset", () => JSON.stringify(get("default")) === JSON.stringify(get()));
  run("undefined", () => JSON.stringify(get(undefined)) === JSON.stringify(get()));
  run("empty", () => get({}));
  run("null", () => get(null));
  run("bogus preset", () => get("bogus"));
  run("number", () => get(1));
  run("default element lists", () => get().elements.filter((e) => ["a", "img", "svg", "math", "td"].includes(e.name)));
  run("default counts", () => {
    const c = get();
    return [c.elements.length, c.attributes.length, c.processingInstructions.length, c.comments, c.dataAttributes,
            "removeElements" in c, "removeAttributes" in c].join();
  });
  run("not a constructor call", () => Sanitizer());

  // Configurations.
  run("elements", () => get({elements: ["div", "P", {name: "circle", namespace: "http://www.w3.org/2000/svg"}]}));
  run("elements namespaces", () => get({elements: [{name: "x", namespace: null}, {name: "y", namespace: ""},
                                                   {name: "z"}, {name: "w", namespace: "urn:a"}]}));
  run("element attributes", () => get({elements: [{name: "div", attributes: ["title", {name: "href", namespace: "http://www.w3.org/1999/xlink"}]},
                                                  {name: "span", removeAttributes: ["id"]}]}));
  run("element both lists", () => get({elements: [{name: "div", attributes: ["a"], removeAttributes: ["b"]}]}));
  run("element both lists global", () => get({elements: [{name: "div", attributes: ["a"], removeAttributes: ["b"]}], attributes: ["b"]}));
  run("remove per element not in attributes", () => get({elements: [{name: "div", removeAttributes: ["b"]}], attributes: ["a"]}));
  run("remove per element in attributes", () => get({elements: [{name: "div", removeAttributes: ["a"]}], attributes: ["a"]}));
  run("per element also global", () => get({elements: [{name: "div", attributes: ["a"]}], attributes: ["a"]}));
  run("per element in remove", () => get({elements: [{name: "div", attributes: ["a"]}], removeAttributes: ["a"]}));
  run("remove per element in remove", () => get({elements: [{name: "div", removeAttributes: ["a"]}], removeAttributes: ["a"]}));
  run("element without name", () => get({elements: [{}]}));
  run("elements and removeElements", () => get({elements: ["div"], removeElements: ["p"]}));
  run("duplicate element", () => get({elements: ["div", "div"]}));
  run("duplicate element namespaces", () => get({elements: ["div", {name: "div", namespace: "urn:a"}]}));
  run("duplicate attribute", () => get({attributes: ["a", "a"]}));
  run("duplicate per element", () => get({elements: [{name: "div", attributes: ["a", "a"]}]}));
  run("duplicate processing instruction", () => get({processingInstructions: ["a", {target: "a"}]}));
  run("removeElements", () => get({removeElements: ["script", "B", {name: "a", namespace: "http://www.w3.org/2000/svg"}]}));
  run("replace", () => get({replaceWithChildrenElements: ["b", "i"]}));
  run("replace html", () => get({replaceWithChildrenElements: ["html"]}));
  run("replace svg", () => get({replaceWithChildrenElements: [{name: "svg", namespace: "http://www.w3.org/2000/svg"}]}));
  run("replace svg in html", () => get({replaceWithChildrenElements: ["svg"]}));
  run("replace and elements", () => get({elements: ["b"], replaceWithChildrenElements: ["b"]}));
  run("replace and removeElements", () => get({removeElements: ["b"], replaceWithChildrenElements: ["b"]}));
  run("attributes", () => get({attributes: ["title", "ID", {name: "lang", namespace: "http://www.w3.org/XML/1998/namespace"}]}));
  run("attributes and removeAttributes", () => get({attributes: ["a"], removeAttributes: ["b"]}));
  run("removeAttributes", () => get({removeAttributes: ["onclick", "style"]}));
  run("dataAttributes with attributes", () => get({attributes: ["a"], dataAttributes: true}));
  run("dataAttributes with data attribute", () => get({attributes: ["data-x"], dataAttributes: true}));
  run("dataAttributes false with data attribute", () => get({attributes: ["data-x"], dataAttributes: false}));
  run("dataAttributes with per element data attribute", () => get({elements: [{name: "div", attributes: ["data-x"]}], attributes: [], dataAttributes: true}));
  run("dataAttributes with removeAttributes", () => get({removeAttributes: ["a"], dataAttributes: true}));
  run("dataAttributes alone", () => get({dataAttributes: false}));
  run("comments", () => [get({comments: false}), get({comments: true})].map(JSON.stringify).join(" "));
  run("processing instructions", () => get({processingInstructions: ["b", {target: "a"}]}));
  run("remove processing instructions", () => get({removeProcessingInstructions: ["b", "a"]}));
  run("both processing instruction lists", () => get({processingInstructions: ["a"], removeProcessingInstructions: ["b"]}));
  run("pi without target", () => get({processingInstructions: [{}]}));
  run("all empty lists", () => get({elements: [], attributes: [], processingInstructions: [], replaceWithChildrenElements: []}));
  run("order", () => get({elements: ["b", "a", "é", "😀", "￿", "B", {name: "a", namespace: "urn:z"},
                                     {name: "a", namespace: "urn:b"}, {name: "c", namespace: null}],
                          attributes: ["z", {name: "y", namespace: "urn:a"}, "a"]}));
  run("pi order", () => get({removeProcessingInstructions: ["b", "B", "é", "a"]}));
  run("element as number", () => get({elements: [1]}));
  run("elements not a list", () => get({elements: "div"}));
  run("config getters order", () => {
    const order = [];
    const config = {};
    for (const key of ["replaceWithChildrenElements", "removeProcessingInstructions", "processingInstructions",
                       "removeElements", "elements", "removeAttributes", "attributes", "dataAttributes", "comments"]) {
      Object.defineProperty(config, key, {get() { order.push(key); return undefined; }});
    }
    new Sanitizer(config);
    return order.join();
  });

  // The modifiers.
  run("allowElement on default", () => steps(undefined, ["allowElement", "div"], ["allowElement", "div"], ["allowElement", "blink"]).slice(0, 40));
  run("allowElement on elements", () => steps({elements: ["p"]}, ["allowElement", "div"], ["allowElement", "div"],
                                              ["allowElement", {name: "div", attributes: ["a"]}], ["allowElement", {name: "div", attributes: ["a"]}],
                                              ["allowElement", {name: "div", removeAttributes: ["b"]}]));
  run("allowElement on removeElements", () => steps({removeElements: ["p", "div"]}, ["allowElement", "div"], ["allowElement", "div"],
                                                    ["allowElement", {name: "p", attributes: []}], ["allowElement", {name: "p", removeAttributes: []}],
                                                    ["allowElement", {name: "p", removeAttributes: ["x"]}]));
  run("allowElement takes from replace", () => steps({replaceWithChildrenElements: ["b"], elements: []}, ["allowElement", "b"]));
  run("allowElement takes from replace with remove list", () => steps({replaceWithChildrenElements: ["b"]}, ["allowElement", "b"], ["allowElement", "b"]));
  run("allowElement with global attributes", () => steps({elements: [], attributes: ["a", "e"], dataAttributes: true},
                                                         ["allowElement", {name: "div", attributes: ["a", "b", "data-x"], removeAttributes: ["a", "c"]}]));
  run("allowElement with global removeAttributes", () => steps({elements: [], removeAttributes: ["a"]},
                                                               ["allowElement", {name: "div", attributes: ["a", "b", "c"], removeAttributes: ["c"]}],
                                                               ["allowElement", {name: "span", removeAttributes: ["a", "d"]}]));
  run("removeElement", () => steps({elements: ["p", {name: "div", attributes: ["a"]}]}, ["removeElement", "div"], ["removeElement", "div"],
                                   ["removeElement", {name: "p", namespace: "urn:x"}]));
  run("removeElement on removeElements", () => steps({}, ["removeElement", "div"], ["removeElement", "div"]));
  run("removeElement takes from replace", () => steps({replaceWithChildrenElements: ["b"]}, ["removeElement", "b"]));
  run("replaceElementWithChildren", () => steps({elements: ["b", "i"]}, ["replaceElementWithChildren", "b"], ["replaceElementWithChildren", "b"],
                                                ["replaceElementWithChildren", "html"], ["replaceElementWithChildren", {name: "math", namespace: "http://www.w3.org/1998/Math/MathML"}],
                                                ["replaceElementWithChildren", "math"]));
  run("replaceElementWithChildren on removeElements", () => steps({removeElements: ["b"]}, ["replaceElementWithChildren", "b"], ["replaceElementWithChildren", "u"]));
  run("allowAttribute", () => steps({attributes: ["a"], elements: [{name: "div", attributes: ["b"]}]},
                                    ["allowAttribute", "a"], ["allowAttribute", "b"], ["allowAttribute", {name: "c", namespace: "urn:x"}]));
  run("allowAttribute data", () => steps({attributes: [], dataAttributes: true}, ["allowAttribute", "data-x"],
                                         ["allowAttribute", {name: "data-x", namespace: "urn:x"}]));
  run("allowAttribute on removeAttributes", () => steps({removeAttributes: ["a"]}, ["allowAttribute", "a"], ["allowAttribute", "a"]));
  run("removeAttribute", () => steps({attributes: ["a", "b"], elements: [{name: "div", attributes: ["c"], removeAttributes: ["a"]}]},
                                     ["removeAttribute", "a"], ["removeAttribute", "a"], ["removeAttribute", "c"], ["removeAttribute", "z"]));
  run("removeAttribute on removeAttributes", () => steps({elements: [{name: "div", attributes: ["a"]}, {name: "p", removeAttributes: ["b"]}]},
                                                         ["removeAttribute", "a"], ["removeAttribute", "a"], ["removeAttribute", "b"]));
  run("setComments", () => steps({}, ["setComments", true], ["setComments", false], ["setComments", false]));
  run("setComments absent", () => steps({removeElements: []}, ["setComments", true]));
  run("setDataAttributes", () => steps({attributes: []}, ["setDataAttributes", true], ["setDataAttributes", true], ["setDataAttributes", false]));
  run("setDataAttributes on removeAttributes", () => steps({}, ["setDataAttributes", true], ["get"]).slice(0, 200));
  run("processing instruction modifiers", () => steps({processingInstructions: ["a"]}, ["allowProcessingInstruction", "a"],
                                                      ["allowProcessingInstruction", {target: "b"}], ["removeProcessingInstruction", "a"],
                                                      ["removeProcessingInstruction", "a"]));
  run("processing instruction modifiers on remove list", () => steps({}, ["removeProcessingInstruction", "a"], ["removeProcessingInstruction", "a"],
                                                                     ["allowProcessingInstruction", "a"], ["allowProcessingInstruction", "a"]));
  run("removeUnsafe on empty", () => steps({}, ["removeUnsafe"], ["removeUnsafe"]));
  run("removeUnsafe on default", () => {
    const sanitizer = new Sanitizer();
    return sanitizer.removeUnsafe() + " " + (JSON.stringify(sanitizer.get()) === JSON.stringify(get()));
  });
  run("removeUnsafe on elements", () => steps({elements: ["script", "div", {name: "use", namespace: "http://www.w3.org/2000/svg"}],
                                               attributes: ["onclick", "title"]}, ["removeUnsafe"]));
  run("removeUnsafe on replace", () => steps({replaceWithChildrenElements: ["script", "b"]}, ["removeUnsafe"]));
  run("modifier argument missing", () => new Sanitizer().allowElement());
  run("modifier name missing", () => new Sanitizer().allowElement({}));
  run("modifier on another object", () => Sanitizer.prototype.get.call({}));
  run("get gives a new object", () => {
    const sanitizer = new Sanitizer({});
    const a = sanitizer.get();
    a.removeElements.push({name: "x"});
    return [a === sanitizer.get(), JSON.stringify(sanitizer.get())].join(" ");
  });
  run("modifiers after setDataAttributes on removeAttributes", () => steps({}, ["setDataAttributes", true], ["allowElement", "div"],
                                                                         ["removeAttribute", "a"], ["allowAttribute", "a"], ["removeUnsafe"]).slice(0, 300));
  run("modifiers after setDataAttributes beside a data attribute", () => steps({attributes: ["data-x"], dataAttributes: false},
                                                                             ["setDataAttributes", true], ["allowElement", "div"],
                                                                             ["allowAttribute", "data-y"], ["removeAttribute", "data-x"]));
  run("modifiers after setDataAttributes beside a per-element data attribute", () => steps(
      {elements: [{name: "div", attributes: ["data-x"]}], attributes: [], dataAttributes: false},
      ["setDataAttributes", true], ["allowElement", {name: "p", attributes: ["data-y", "z"]}], ["allowAttribute", "q"]));
  run("get object shape", () => {
    const c = get({elements: [{name: "div", attributes: ["a"]}], processingInstructions: ["p"]});
    return [Object.getPrototypeOf(c) === Object.prototype, Array.isArray(c.elements), Object.keys(c).join(),
            Object.keys(c.elements[0]).join(), Object.keys(c.elements[0].attributes[0]).join(),
            Object.keys(c.processingInstructions[0]).join()].join(" ");
  });

  return JSON.stringify(cases);
})()
