// What Trusted Types' policies and objects give, with no enforcement, which
// tests/test_page_trusted_types.py runs in the Page program and compares with
// what Chrome 157 gave for the same script, in
// tests/data/trusted_types_cases.json: createPolicy() and the default policy,
// what each callback is given and what its result makes, TrustedHTML,
// TrustedScript and TrustedScriptURL, emptyHTML and emptyScript,
// getPropertyType(), getTypeMapping(), the sinks that take a trusted type's
// data, eval() of a TrustedScript, and createParserOptions() with the
// TrustedHTMLParserOptions it makes, which setHTMLUnsafe() takes. Its value is
// the record as JSON, each case's value or error by name.

(() => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") {
      return Object.prototype.toString.call(value) + ":" + String(value);
    }
    return typeof value + ":" + String(value);
  };
  const tryIt = (f) => {
    try {
      return show(f());
    } catch (e) {
      return "threw " + (e && e.name) + ": " + (e && e.message);
    }
  };
  const cases = {};
  const run = (name, f) => {
    cases[name] = tryIt(f);
  };
  const identity = trustedTypes.createPolicy("identity", {
    createHTML: (s) => s,
    createScript: (s) => s,
    createScriptURL: (s) => s,
  });

  // createPolicy().
  run("policy", () => [identity instanceof TrustedTypePolicy, identity.name, Object.keys(identity).length].join());
  run("policy without options", () => {
    const p = trustedTypes.createPolicy("bare");
    return [p.name, tryIt(() => p.createHTML("x")), tryIt(() => p.createScript("x")), tryIt(() => p.createScriptURL("x"))].join(" | ");
  });
  run("policy with an empty name", () => trustedTypes.createPolicy("").name);
  run("policy name conversion", () => [trustedTypes.createPolicy(1).name, trustedTypes.createPolicy(null).name,
                                       trustedTypes.createPolicy(undefined).name].join());
  run("policy without a name", () => trustedTypes.createPolicy());
  run("duplicate names", () => [trustedTypes.createPolicy("twice").name, trustedTypes.createPolicy("twice").name].join());
  run("options not an object", () => trustedTypes.createPolicy("bad", 5));
  run("options member not callable", () => trustedTypes.createPolicy("bad", {createHTML: 5}));
  run("options getters order", () => {
    const order = [];
    const options = {};
    for (const key of ["createScriptURL", "createScript", "createParserOptions", "createHTML"]) {
      Object.defineProperty(options, key, {get() { order.push(key); return undefined; }});
    }
    trustedTypes.createPolicy("order", options);
    return order.join();
  });
  run("default policy before", () => trustedTypes.defaultPolicy);
  run("default policy", () => {
    const p = trustedTypes.createPolicy("default", {createHTML: (s) => "default:" + s});
    return [trustedTypes.defaultPolicy === p, trustedTypes.defaultPolicy === trustedTypes.defaultPolicy, p.name].join();
  });
  run("second default policy", () => trustedTypes.createPolicy("default", {}));
  run("default policy after a refusal", () => trustedTypes.defaultPolicy.createHTML("x").toString());
  run("default policy changes no sink", () => {
    const div = document.createElement("div");
    div.innerHTML = "<b>plain</b>";
    return div.innerHTML;
  });

  // The callbacks.
  run("callback arguments", () => {
    let seen;
    const p = trustedTypes.createPolicy("args", {createHTML: function (...args) { seen = [this, args.length, ...args.map(show)]; return "r"; }});
    p.createHTML("in", 1, {}, null);
    return seen.map(String).join(" | ");
  });
  run("callback input conversion", () => {
    let seen;
    const p = trustedTypes.createPolicy("conv", {createScript: (s) => { seen = typeof s + ":" + s; return s; }});
    p.createScript({toString() { return "obj"; }});
    return seen;
  });
  run("callback results", () => {
    const results = [null, undefined, 5, false, {toString() { return "t"; }}, "", "s\ud800"];
    return results.map((r) => {
      const p = trustedTypes.createPolicy("r", {createHTML: () => r, createScriptURL: () => r});
      return JSON.stringify([p.createHTML("x").toString(), p.createScriptURL("x").toString()]);
    }).join(" ");
  });
  run("callback throws", () => {
    const error = new RangeError("boom");
    const p = trustedTypes.createPolicy("throws", {createHTML: () => { throw error; }});
    try {
      p.createHTML("x");
      return "no throw";
    } catch (e) {
      return [e === error, e.message].join();
    }
  });
  run("callback result toString throws", () => {
    const p = trustedTypes.createPolicy("tostring", {createHTML: () => ({toString() { throw new SyntaxError("inner"); }})});
    return p.createHTML("x");
  });
  run("callback symbol result", () => {
    const p = trustedTypes.createPolicy("symbol", {createHTML: () => Symbol("s")});
    return p.createHTML("x");
  });
  run("callback reentrant", () => {
    const p = trustedTypes.createPolicy("reentrant", {createHTML: (s) => s.length > 3 ? s : p.createHTML(s + "a").toString()});
    return p.createHTML("a").toString();
  });
  run("method on another object", () => TrustedTypePolicy.prototype.createHTML.call({}, "x"));
  run("method without arguments", () => identity.createHTML());

  // The objects.
  run("TrustedHTML", () => {
    const h = identity.createHTML("<b>x</b>");
    return [h instanceof TrustedHTML, h.toString(), String(h), `${h}`, JSON.stringify(h), JSON.stringify({h}), h.toJSON(),
            Object.keys(h).length, trustedTypes.isHTML(h), trustedTypes.isScript(h), trustedTypes.isScriptURL(h)].join(" | ");
  });
  run("TrustedScript", () => {
    const s = identity.createScript("1+1");
    return [s instanceof TrustedScript, String(s), s.toJSON(), trustedTypes.isHTML(s), trustedTypes.isScript(s)].join(" | ");
  });
  run("TrustedScriptURL", () => {
    const u = identity.createScriptURL("https://a.test/x.js");
    return [u instanceof TrustedScriptURL, String(u), u.toJSON(), trustedTypes.isScriptURL(u)].join(" | ");
  });
  run("objects are new each time", () => identity.createHTML("a") === identity.createHTML("a"));
  run("constructors", () => [tryIt(() => new TrustedHTML()), tryIt(() => new TrustedTypePolicy()),
                             tryIt(() => new TrustedTypePolicyFactory())].join(" | "));
  run("fromLiteral", () => typeof TrustedHTML.fromLiteral);
  run("emptyHTML", () => [trustedTypes.emptyHTML === trustedTypes.emptyHTML, trustedTypes.emptyHTML instanceof TrustedHTML,
                          JSON.stringify(String(trustedTypes.emptyHTML)), trustedTypes.isHTML(trustedTypes.emptyHTML)].join());
  run("emptyScript", () => [trustedTypes.emptyScript === trustedTypes.emptyScript, trustedTypes.emptyScript instanceof TrustedScript,
                            JSON.stringify(String(trustedTypes.emptyScript))].join());
  run("toString on another object", () => TrustedHTML.prototype.toString.call(identity.createScript("x")));

  // getPropertyType() and getTypeMapping().
  run("getPropertyType", () => [
    ["script", "src"], ["SCRIPT", "text"], ["script", "TEXT"], ["script", "innerText"], ["div", "innerHTML"],
    ["div", "outerHTML"], ["iframe", "srcdoc"], ["object", "codeBase"], ["object", "codebase"], ["embed", "src"],
    ["div", "src"], ["script", "href"],
  ].map(([e, p]) => String(trustedTypes.getPropertyType(e, p))).join());
  run("getPropertyType namespaces", () => [
    trustedTypes.getPropertyType("script", "href", "http://www.w3.org/2000/svg"),
    trustedTypes.getPropertyType("script", "src", "http://www.w3.org/2000/svg"),
    trustedTypes.getPropertyType("script", "src", null), trustedTypes.getPropertyType("script", "src", ""),
    trustedTypes.getPropertyType("foo", "innerHTML", "urn:x"),
  ].map(String).join());
  run("getTypeMapping", () => {
    const m = trustedTypes.getTypeMapping();
    return [Object.keys(m).join(), JSON.stringify(m.script), JSON.stringify(m["*"].properties),
            Object.keys(m["*"].attributes).length, m["*"].attributes.onclick, Object.getPrototypeOf(m) === Object.prototype].join(" | ");
  });
  run("getTypeMapping namespaces", () => [trustedTypes.getTypeMapping("urn:x"), JSON.stringify(trustedTypes.getTypeMapping("").embed),
                                          trustedTypes.getTypeMapping(undefined) !== null].map(String).join(" | "));
  run("getTypeMapping is new each time", () => trustedTypes.getTypeMapping() === trustedTypes.getTypeMapping());
  run("getTypeMapping through an inherited property", () => {
    const shared = {};
    Object.defineProperty(Object.prototype, "embed", {value: shared, configurable: true, writable: true});
    try {
      const m = trustedTypes.getTypeMapping();
      return [Object.keys(m).join(), Object.prototype.hasOwnProperty.call(m, "embed"), JSON.stringify(shared)].join(" | ");
    } finally {
      delete Object.prototype.embed;
    }
  });

  // Sinks take a trusted type's data, whatever its toString() says.
  const tricked = (object) => {
    object.toString = () => "<i>toString</i>";
    return object;
  };
  run("innerHTML", () => {
    const div = document.createElement("div");
    div.innerHTML = tricked(identity.createHTML("<b>data</b>"));
    return div.innerHTML;
  });
  run("innerHTML with a script", () => {
    const div = document.createElement("div");
    div.innerHTML = tricked(identity.createScript("<b>script</b>"));
    return div.innerHTML;
  });
  run("insertAdjacentHTML", () => {
    const div = document.createElement("div");
    div.insertAdjacentHTML("beforeend", tricked(identity.createHTML("<u>u</u>")));
    return div.innerHTML;
  });
  run("outerHTML", () => {
    const outer = document.createElement("div");
    const inner = outer.appendChild(document.createElement("p"));
    inner.outerHTML = tricked(identity.createHTML("<s>s</s>"));
    return outer.innerHTML;
  });
  run("script text", () => {
    const script = document.createElement("script");
    script.text = tricked(identity.createScript("var a = 1;"));
    const other = document.createElement("script");
    other.textContent = tricked(identity.createScript("var b = 2;"));
    return [script.text, other.textContent].join(" | ");
  });
  run("script src", () => {
    const script = document.createElement("script");
    script.src = tricked(identity.createScriptURL("https://a.test/x.js"));
    return script.getAttribute("src");
  });
  run("iframe srcdoc", () => {
    const frame = document.createElement("iframe");
    frame.srcdoc = tricked(identity.createHTML("<p>doc</p>"));
    return frame.getAttribute("srcdoc");
  });
  run("setAttribute", () => {
    const div = document.createElement("div");
    div.setAttribute("onclick", tricked(identity.createScript("go()")));
    div.setAttribute("title", tricked(identity.createHTML("t")));
    div.setAttributeNS(null, "data-x", tricked(identity.createScriptURL("u")));
    return [div.getAttribute("onclick"), div.getAttribute("title"), div.getAttribute("data-x")].join(" | ");
  });
  run("setAttribute with a plain object", () => {
    const div = document.createElement("div");
    div.setAttribute("title", {toString() { return "plain"; }});
    return div.getAttribute("title");
  });
  run("append", () => {
    const div = document.createElement("div");
    div.append(tricked(identity.createScript("text")), "s");
    return [div.childNodes.length, div.textContent].join(" | ");
  });
  run("document.write", () => {
    const doc = document.implementation.createHTMLDocument("t");
    doc.open();
    doc.write(tricked(identity.createHTML("<p id=w>w</p>")));
    doc.close();
    return doc.body.innerHTML;
  });
  run("Range.createContextualFragment", () => {
    const range = document.createRange();
    range.selectNodeContents(document.body);
    const fragment = range.createContextualFragment(tricked(identity.createHTML("<em>e</em>")));
    return fragment.firstChild.outerHTML;
  });

  // eval() and Function() of a TrustedScript compile its data.
  run("eval", () => eval(identity.createScript("1+1")));
  run("indirect eval", () => (0, eval)(identity.createScript("2+2")));
  run("eval of a tricked script", () => eval(tricked(identity.createScript("3+3"))));
  run("eval of TrustedHTML", () => typeof eval(identity.createHTML("1+1")));
  run("eval of a plain object", () => {
    const object = {toString() { return "4+4"; }};
    return eval(object) === object;
  });
  run("Function", () => new Function(identity.createScript("return 5"))());
  run("Function arguments", () => new Function(identity.createScript("a"), identity.createScript("return a * 2"))(6));
  run("setTimeout with a TrustedScript", () => {
    const id = setTimeout(identity.createScript("void 0"), 100000);
    clearTimeout(id);
    return typeof id;
  });

  // createParserOptions() and TrustedHTMLParserOptions.
  let parserPolicies = 0;
  const parserPolicy = (options) => trustedTypes.createPolicy("parser" + parserPolicies++, options);
  // What the callback got: whether it is a plain object, and its members, a
  // Sanitizer by the names of its elements.
  const parserInput = (input) => {
    if (input === null || typeof input !== "object") return String(input);
    const members = {};
    for (const key of Object.keys(input)) {
      const value = input[key];
      if (value instanceof Sanitizer) {
        const config = value.get();
        members[key] = config.elements ? "Sanitizer:" + config.elements.map((e) => e.name).join(" ")
                                       : "Sanitizer removing:" + config.removeElements.length;
      } else {
        members[key] = value;
      }
    }
    return JSON.stringify([Object.getPrototypeOf(input) === Object.prototype, members]);
  };
  const seenBy = (input, ...args) => {
    let seen;
    parserPolicy({createParserOptions: (got, ...rest) => { seen = [parserInput(got), JSON.stringify(rest)].join(" "); }})
        .createParserOptions(input, ...args);
    return seen;
  };
  run("parser options interface", () => [typeof TrustedHTMLParserOptions, TrustedHTMLParserOptions.length,
                                         Object.getOwnPropertyNames(TrustedHTMLParserOptions.prototype).join(),
                                         Object.getPrototypeOf(TrustedHTMLParserOptions.prototype) === Object.prototype].join());
  run("parser options constructor", () => new TrustedHTMLParserOptions());
  run("createParserOptions member", () => [typeof TrustedTypePolicy.prototype.createParserOptions,
                                           TrustedTypePolicy.prototype.createParserOptions.length].join());
  run("createParserOptions without callback", () => parserPolicy({createHTML: (s) => s}).createParserOptions());
  run("createParserOptions without callback, bad input", () => parserPolicy({})
      .createParserOptions({sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("createParserOptions result", () => {
    const result = parserPolicy({createParserOptions: () => ({})}).createParserOptions();
    return [Object.prototype.toString.call(result), result instanceof TrustedHTMLParserOptions,
            Object.keys(result).length].join();
  });
  run("createParserOptions input default", () => seenBy());
  run("createParserOptions input runScripts", () => seenBy({runScripts: true}));
  run("createParserOptions input config", () => seenBy({sanitizer: {elements: ["b"]}}));
  run("createParserOptions input empty config", () => seenBy({sanitizer: {}}));
  run("createParserOptions input preset", () => seenBy({sanitizer: "default"}).length > 100);
  run("createParserOptions input sanitizer copy", () => {
    let same;
    const sanitizer = new Sanitizer({elements: ["i"]});
    parserPolicy({createParserOptions: (got) => { same = got.sanitizer === sanitizer; }}).createParserOptions({sanitizer});
    return same;
  });
  run("createParserOptions input sanitizer after setDataAttributes", () => {
    const sanitizer = new Sanitizer({});
    sanitizer.setDataAttributes(true);
    let seen;
    parserPolicy({createParserOptions: (got) => {
      const config = got.sanitizer.get();
      seen = [got.sanitizer !== sanitizer, config.dataAttributes, "removeAttributes" in config].join();
    }}).createParserOptions({sanitizer});
    return seen;
  });
  run("createParserOptions args", () => seenBy({}, 1, "a", null));
  run("createParserOptions bad config", () => parserPolicy({createParserOptions: () => ({})})
      .createParserOptions({sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("createParserOptions bad preset", () => parserPolicy({createParserOptions: () => ({})})
      .createParserOptions({sanitizer: "bogus"}));
  run("createParserOptions input not an object", () => parserPolicy({createParserOptions: () => ({})})
      .createParserOptions(1));
  run("createParserOptions callback throws", () => parserPolicy({createParserOptions: () => { throw new RangeError("x"); }})
      .createParserOptions());
  run("createParserOptions callback gives null", () => parserPolicy({createParserOptions: () => null})
      .createParserOptions() instanceof TrustedHTMLParserOptions);
  run("createParserOptions callback gives a number", () => parserPolicy({createParserOptions: () => 1})
      .createParserOptions());
  run("createParserOptions callback gives a bad config", () => parserPolicy({createParserOptions: () =>
      ({sanitizer: {elements: ["a"], removeElements: ["b"]}})}).createParserOptions());
  run("createParserOptions callback gives a bad preset", () => parserPolicy({createParserOptions: () => ({sanitizer: "x"})})
      .createParserOptions());
  run("createParserOptions callback gives a Sanitizer", () => parserPolicy({createParserOptions: () =>
      ({sanitizer: new Sanitizer({}), runScripts: 1})}).createParserOptions() instanceof TrustedHTMLParserOptions);
  run("createParserOptions callback not callable", () => parserPolicy({createParserOptions: 1}));
  run("createParserOptions default policy", () => {
    const p = trustedTypes.defaultPolicy;
    return tryIt(() => p.createParserOptions());
  });


  // setHTMLUnsafe() with a TrustedHTMLParserOptions, and the overload
  // resolution between it and SetHTMLUnsafeOptions.
  const vetting = trustedTypes.createPolicy("vetting", {createParserOptions: (input) => input});
  const fresh = () => document.createElement("div");
  for (const [label, value] of [["number", 1], ["string", "s"], ["null", null], ["undefined", undefined],
                                ["boolean", true], ["symbol", Symbol("x")]]) {
    run("setHTMLUnsafe options " + label, () => {
      const div = fresh();
      div.setHTMLUnsafe("<b>1</b><script><\/script>", value);
      return div.innerHTML;
    });
  }
  run("setHTMLUnsafe options shadow root number", () => {
    const root = fresh().attachShadow({mode: "open"});
    root.setHTMLUnsafe("<b>1</b>", 1);
    return root.innerHTML;
  });
  run("setHTMLUnsafe options plain object", () => {
    const div = fresh();
    div.setHTMLUnsafe("<b>1</b><i>2</i>", {sanitizer: {elements: ["b"]}});
    return div.innerHTML;
  });
  run("setHTMLUnsafe options other wrapper", () => {
    const div = fresh();
    div.setHTMLUnsafe("<b>1</b><i>2</i>", new Sanitizer({elements: ["b"]}));
    return div.innerHTML;
  });
  run("setHTMLUnsafe parser options sanitizer", () => {
    const div = fresh();
    div.setHTMLUnsafe("<b>1</b><i>2</i>", vetting.createParserOptions({sanitizer: {elements: ["b"]}}));
    return div.innerHTML;
  });
  run("setHTMLUnsafe parser options none", () => {
    const div = fresh();
    div.setHTMLUnsafe("<b onclick='x()'>1</b><script><\/script>", vetting.createParserOptions());
    return div.innerHTML;
  });
  run("setHTMLUnsafe parser options from null", () => {
    const empty = trustedTypes.createPolicy("vetting-null", {createParserOptions: () => null});
    const div = fresh();
    div.setHTMLUnsafe("<b>1</b><script><\/script>", empty.createParserOptions({sanitizer: {elements: ["b"]}}));
    return div.innerHTML;
  });
  run("setHTMLUnsafe parser options runScripts", () => {
    delete window.ranVetted;
    const div = fresh();
    document.body.append(div);
    div.setHTMLUnsafe("<script>window.ranVetted = 1<\/script>", vetting.createParserOptions({runScripts: true}));
    div.remove();
    return window.ranVetted;
  });
  run("setHTMLUnsafe parser options no runScripts", () => {
    delete window.ranVetted;
    const div = fresh();
    document.body.append(div);
    div.setHTMLUnsafe("<script>window.ranVetted = 1<\/script>", vetting.createParserOptions({runScripts: false}));
    div.remove();
    return window.ranVetted;
  });
  run("setHTMLUnsafe parser options keep their copy", () => {
    const sanitizer = new Sanitizer({elements: ["b", "i"]});
    const options = vetting.createParserOptions({sanitizer});
    sanitizer.removeElement("b");
    const div = fresh();
    div.setHTMLUnsafe("<b>1</b><i>2</i>", options);
    return div.innerHTML;
  });
  run("setHTMLUnsafe parser options keep the callback's copy", () => {
    let kept;
    const keeping = trustedTypes.createPolicy("vetting-keep", {createParserOptions: (input) => { kept = input.sanitizer; return input; }});
    const options = keeping.createParserOptions({sanitizer: {elements: ["b", "i"]}});
    kept.removeElement("b");
    const div = fresh();
    div.setHTMLUnsafe("<b>1</b><i>2</i>", options);
    return div.innerHTML;
  });
  run("setHTMLUnsafe parser options empty config keeps scripts", () => {
    const div = fresh();
    div.setHTMLUnsafe("<script>x<\/script><b onclick='y'>1</b>", vetting.createParserOptions({sanitizer: {}}));
    return div.innerHTML;
  });
  run("setHTMLUnsafe parser options shadow root", () => {
    const root = fresh().attachShadow({mode: "open"});
    root.setHTMLUnsafe("<b>1</b><i>2</i>", vetting.createParserOptions({sanitizer: {elements: ["i"]}}));
    return root.innerHTML;
  });
  run("setHTMLUnsafe lengths", () => [Element.prototype.setHTMLUnsafe.length, ShadowRoot.prototype.setHTMLUnsafe.length].join());

  return JSON.stringify(cases);
})()
