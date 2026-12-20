// Which rules in @scope and @container apply, and what attr(), if() and the functions of @function come to on elements
// of a page. tests/test_page_conditional_rules.py runs it in the Page program and compares it with what Chrome 157 gave
// for the same script, in tests/data/conditional_rule_cases.json. Its value is the record as JSON: what each case gave,
// by name. No case asks for the size of a container that has one.

(() => {
  const cases = {};
  const valueOf = (element, pseudo) => getComputedStyle(element, pseudo).getPropertyValue("--r");
  // What --r is on each element of the tree with an id, which some rule of the sheet gives it.
  const valuesIn = (tree) =>
    Object.fromEntries([...tree.querySelectorAll("[id]")].map((element) => [element.id, valueOf(element)]));
  const addSheet = (text, parent = document.head) => {
    const style = document.createElement("style");
    style.textContent = `@layer reset { * { --r: - } }` + text;
    parent.append(style);
    return style.sheet;
  };
  const run = (name, f) => {
    try {
      cases[name] = f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    document.head.textContent = "";
    document.body.textContent = "";
  };
  const runWith = (name, sheet, markup) =>
    run(name, () => {
      addSheet(sheet);
      document.body.innerHTML = markup;
      return valuesIn(document.body);
    });
  const shadowOf = (host, sheet, markup) => {
    const root = host.attachShadow({ mode: "open" });
    root.innerHTML = markup;
    if (sheet) {
      addSheet(sheet, root);
    }
    return root;
  };

  const kTree = `<p id=out></p><div id=a class=a><p id=p1></p><div id=b class=b><p id=p2></p><div id=a2 class=a><p id=p3>
    </p></div></div></div>`;
  runWith("a scope and what is in it", `@scope (.a) { p { --r: 1 } .a { --r: 2 } body { --r: 3 } }`, kTree);
  runWith("its root", `@scope (.a) { :scope { --r: 1 } p { --r: 2 } }`, kTree);
  runWith("its declarations", `@scope (.a) { --r: 1; p { --r: 2 } }`, kTree);
  runWith("a limit", `@scope (.a) to (.b) { p, .b { --r: 1 } }`, kTree);
  runWith("a limit that is the root", `@scope (.a) to (.a) { p, .a, .b { --r: 1 } }`, kTree);
  runWith("a limit below the root", `@scope (.a) to (:scope > .b) { p, .b { --r: 1 } }`, kTree);
  runWith("a limit that starts with a combinator", `@scope (.a) to (> .b) { p, .b { --r: 1 } }`, kTree);
  runWith("a limit that is never there", `@scope (.a) to (.none, :scope > p) { p, .b { --r: 1 } }`, kTree);
  runWith("selectors around the scope", `@scope (.b) { div p { --r: 1 } div > :scope { --r: 2 } }`, kTree);
  runWith("selectors from the scope", `@scope (.a) { > p { --r: 1 } + p { --r: 2 } & > .b { --r: 3 } }`, kTree);
  runWith("the nesting selector twice", `@scope (.a) { & & { --r: 1 } :scope :scope { --r: 2 } }`, kTree);
  runWith("a scope in none", `:scope { --r: 1 } :scope p { --r: 2 }`, kTree);
  runWith("not the scope", `@scope (.a) { :not(:scope) { --r: 1 } :is(:scope, p) { --r: 2 } }`, kTree);
  runWith("what the scope has", `@scope (.a) { :scope:has(.b) { --r: 1 } :has(> .a) { --r: 2 } }`, kTree);
  runWith("a list of roots", `@scope (.b, p) { :scope { --r: 1 } p { --r: 2 } }`, kTree);
  runWith("a list with what does not parse", `@scope (.b, :none-such) { :scope { --r: 1 } }`, kTree);
  runWith("rules in a scope", `@scope (.a) { @media all { p { --r: 1 } } @layer x { .b { --r: 2 } } }`, kTree);

  const kNested = `<div id=o class=dark><p id=p0></p><div id=i class=light><p id=p1></p><div id=j class=dark>
    <p id=p2></p><div id=k class=light><p id=p3></p></div></div></div></div>`;
  runWith("the nearer root counts", `@scope (.light) { p { --r: l } } @scope (.dark) { p { --r: d } }`, kNested);
  runWith("the nearer root in the other order", `@scope (.dark) { p { --r: d } } @scope (.light) { p { --r: l } }`,
    kNested);
  runWith("specificity before the nearer root", `@scope (.light) { p { --r: l } } @scope (.dark) { :scope p { --r: d } }`,
    kNested);
  runWith("the nesting selector has none", `@scope (.light) { p { --r: l } } @scope (.dark) { & p { --r: d } }`, kNested);
  runWith("a scope before none", `@scope (.light) { p { --r: l } } p { --r: n }`, kNested);
  runWith("layers before the nearer root",
    `@layer one, two; @layer one { @scope (.light) { p { --r: l } } } @layer two { @scope (.dark) { p { --r: d } } }`,
    kNested);
  runWith("important", `@scope (.light) { p { --r: l !important } } @scope (.dark) { p { --r: d !important } }`, kNested);
  runWith("a scope in a scope", `@scope (.dark) { @scope (.light) { p { --r: 1 } :scope { --r: 2 } } }`, kNested);
  runWith("a scope by the one around it", `@scope (.dark) { @scope (:scope > .light) { p { --r: 1 } } }`, kNested);
  runWith("a scope by both", `@scope (#o) { @scope (& .dark) to (& .light) { p { --r: 1 } :scope { --r: 2 } } }`, kNested);
  runWith("a scope with a limit in a scope",
    `@scope (#o) to (#j) { @scope (.light) { p { --r: 1 } } @scope (.dark) { p { --r: 2 } } }`, kNested);
  runWith("the proximity in a scope in a scope",
    `@scope (#o) { @scope (.light) { p { --r: l } } } @scope (#i) { @scope (.dark) { p { --r: d } } }`, kNested);
  runWith("a scope in a rule", `.light { @scope (& > p) { & { --r: 1 } } @scope { p { --r: 2 } } }`, kNested);
  runWith("a rule in a rule in a scope", `@scope (.light) { p { --r: 1; .dark & { --r: 2 } } }`, kNested);
  runWith("a root that the document's root is", `@scope (:root) { > body > div { --r: 1 } } @scope (body) { p { --r: 2 } }`,
    kNested);

  run("a scope without a root is the element around the sheet", () => {
    document.body.innerHTML = `<div id=a><p id=p1></p></div><p id=p2></p>`;
    addSheet(`@scope { p { --r: 1 } :scope { --r: 2 } @scope (p) { & { --r: 3 } } }`, document.getElementById("a"));
    return valuesIn(document.body);
  });
  run("two such sheets with the same text", () => {
    document.body.innerHTML = `<div id=a><p id=p1></p></div><div id=b><p id=p2></p><i id=i><b id=c></b></i></div>`;
    const text = `@scope to (i) { p, i, b { --r: 1 } :scope { --r: 2 } }`;
    addSheet(text, document.getElementById("a"));
    addSheet(text, document.getElementById("b"));
    return valuesIn(document.body);
  });
  run("a sheet in the head", () => {
    addSheet(`@scope { p { --r: 1 } title { --r: 2 } }`);
    document.body.innerHTML = `<p id=p1></p>`;
    const title = document.createElement("title");
    document.head.append(title);
    return [valuesIn(document.body), valueOf(title), valueOf(document.head)];
  });
  run("a scope in a shadow tree", () => {
    document.body.innerHTML = `<div class=a><div id=host class=h><p id=light></p></div></div>`;
    const host = document.getElementById("host");
    const root = shadowOf(
      host,
      `@scope { :scope { --r: 1 } p { --r: 2 } } @scope (.a) { p { --r: 3 } } @scope (.s) { p { --r: 4 } }
       @scope (:host) { i { --r: 5 } :scope { --i: 6 } } @scope (:host(.h)) to (.s) { b { --r: 7 } }
       @scope (.s) { ::slotted(p) { --r: 8 } }`,
      `<p id=p1></p><i id=i></i><b id=b1></b><div class=s><p id=p2></p><b id=b2></b><slot></slot></div>`,
    );
    return [valuesIn(root), valuesIn(document.body), getComputedStyle(host).getPropertyValue("--i")];
  });
  run("a scope and the parts of a host", () => {
    addSheet(`@scope (.a) { ::part(x) { --r: 1 } } @scope (#host) { :scope::part(y) { --r: 2 } }
      @scope (.none) { ::part(z) { --r: 3 } }`);
    document.body.innerHTML = `<div class=a><div id=host></div></div>`;
    const root = shadowOf(document.getElementById("host"), ``,
      `<style>* { --r: 0 }</style><p id=x part=x></p><p id=y part=y></p><p id=z part=z></p>`);
    return valuesIn(root);
  });
  run("a limit among the parts of a host", () => {
    addSheet(`@scope (#host) to (:scope > *) { :scope::part(x) { --r: 1 } } @scope (#host) to (:scope > p > *) {
      :scope::part(x) { --i: 1 } } @scope (#host) to (.a *) { :scope::part(y) { --r: 2 } }`);
    document.body.innerHTML = `<div class=a><div id=host></div></div>`;
    const root = shadowOf(document.getElementById("host"), ``,
      `<style>* { --r: 0 }</style><p id=x part=x></p><p id=y part=y></p><p><i id=i part="x y"></i></p>`);
    return [valuesIn(root), ...["x", "i"].map((id) =>
      getComputedStyle(root.getElementById(id)).getPropertyValue("--i"))];
  });
  run("a scope and pseudo-elements", () => {
    addSheet(`@scope (.a) { li::marker { --r: 1 } :scope::selection { --r: 2 } } @scope (li) { ::marker { --r: 3 } }`);
    document.body.innerHTML = `<ul class=a><li><ul><li id=e></ul></ul><li id=f>`;
    const [e, f] = [document.getElementById("e"), document.getElementById("f")];
    return [valueOf(e, "::marker"), valueOf(f, "::marker"), valueOf(document.querySelector(".a"), "::selection")];
  });
  run("a scope that changes", () => {
    const sheet = addSheet(`@scope (.a) to (.b) { p { --r: 1 } }`);
    document.body.innerHTML = kTree;
    const steps = [valuesIn(document.body)];
    document.getElementById("a").className = "";
    steps.push(valuesIn(document.body));
    document.getElementById("out").className = "a";
    document.getElementById("b").className = "a";
    steps.push(valuesIn(document.body));
    sheet.cssRules[1].insertRule(":scope { --r: 2 }");
    steps.push(valuesIn(document.body));
    sheet.deleteRule(1);
    steps.push(valuesIn(document.body));
    return steps;
  });

  // The container is the element around e, which is in another one.
  const queryStyle = (name, container, queries, outer = "", own = "") =>
    run(name, () => {
      document.body.innerHTML = `<div id=outer style="${outer}"><div id=container data-x=1px style="${container}">
        <p id=e style="${own}"></p></div></div>`;
      const e = document.getElementById("e");
      return Object.fromEntries(
        queries.map((query) => {
          const sheet = addSheet(`@container ${query} { #e { --r: yes } }`);
          const answer = [valueOf(e), sheet.cssRules.length].join(" ");
          sheet.ownerNode.remove();
          return [query, answer];
        }),
      );
    });
  queryStyle("style() of a container", `--a: x y; --b: ; --n: 12; --l: 2em; font-size: 10px`, [
    "style(--a)", "style(--b)", "style(--none)", "not style(--none)", "style(--a: x y)", "style(--a: x  y)",
    "style(--a:x y)", "style(--a: x)", "style(--b:)", "style(--a: X Y)", "style(--A)", "style(--a: initial)",
    "style(--none: initial)", "style(--a: inherit)", "style(--none: inherit)", "style(--none: unset)",
    "style(--none: revert)", "not style(--none: revert)", "style(--none: revert-layer)", "style(--a: var(--a))",
    "style(--a: var(--n))", "style(--n: var(--m, 12))", "style(--a: var(--none))", "style(--none: var(--none))",
    "style(--n: calc(6 * 2))", "style(--l: 2em)", "style(--l: 20px)", "style(--a) and style(--n: 12)",
    "style(--none) or style(--n)", "style((--a) and (--n: 12))", "style(not (--a))", "style((--none) or (--a: x y))",
    "(style(--a))", "style(color: red)", "not style(color: red)", "style(--a) or style(color: red)", "style(--a !important)",
    "style(--n: random(1, 2))", "not style(--n: random(1, 2))", "style(--n: attr(data-x))", "style(--none: 1)",
  ]);
  queryStyle("a range in style()", `--n: 12; --l: 2em; --p: 10px; --z: 0; --w: word; font-size: 10px`, [
    "style(--n > 5)", "style(--n > 12)", "style(--n >= 12)", "style(5 < --n)", "style(5 < --n < 13)", "style(5 < --n < 12)",
    "style(--n = 12)", "style(--n = 12.0)", "style(--l > 15px)", "style(--l = 20px)", "style(--l >= 2em)",
    "style(--l > --p)", "style(--p < --l)", "style(--n > 5px)", "style(--z < 1px)", "style(--z = 0px)", "style(--w > 1)",
    "not style(--w > 1)", "style(--none > 1)", "not style(--none > 1)", "style(var(--n) * 2 > 20)",
    "style(calc(var(--n) * 2) > 20)", "style(calc(var(--n) * 2) = 24)", "style(1turn = 360deg)", "style(1s > 999ms)",
    "style(attr(data-x type(<length>)) = 1px)", "style(random(1, 2) > 0)", "not style(random(1, 2) > 0)",
    "style(50% > 20%)", "style(1em = 10px)", "style(1rem = 16px)",
  ]);
  queryStyle("a value that the container inherits", ``, [
    "style(--a: 1)", "style(--a: inherit)", "style(--a: unset)", "style(--a: initial)", "style(--a: var(--none))",
  ], `--a: 1`);
  queryStyle("a container with a value of its own", `--a: 2`, [
    "style(--a: 1)", "style(--a: 2)", "style(--a: 3)", "style(--a: inherit)", "style(--a: var(--none))",
  ], `--a: 1`, `--a: 3`);
  queryStyle("names", `container-name: one two`, [
    "one", "two", "three", "One", "one style(--a: 1)", "three style(--a: 1)", "three style(--a: 2)", "one, none-such",
    "four, two", "style(--a: 2), two", "one (width > 0px)",
  ], `container-name: three; --a: 1`);
  queryStyle("what asks for a type of container", `container-type: normal`, [
    "(width > 0px)", "not (width > 0px)", "(orientation: portrait)", "scroll-state(stuck: none)",
    "not scroll-state(stuck: none)", "scroll-state(stuck: none) or style(--a)", "anchored(fallback: none)",
  ], `--a: 1`);
  queryStyle("a size that the container has not", `display: none; container-type: size`, [
    "(width > 0px)", "not (width > 0px)", "(height >= 0px)", "(inline-size >= 0px)", "(min-width: 0px)",
    "(orientation: landscape)", "(aspect-ratio > 0/1)", "(width > 0px) or style(--a)", "(width > 0px) and style(--a)",
    "not ((width > 0px) and style(--none))",
  ], `--a: 1`);
  queryStyle("the state of scrolling", `container-type: scroll-state`, [
    "scroll-state(stuck: none)", "scroll-state(stuck)", "scroll-state(stuck: top)", "not scroll-state(stuck: top)",
    "scroll-state(snapped: none)", "scroll-state(snapped: x)", "scroll-state(scrollable: none)",
    "scroll-state(scrollable: inline-end)", "scroll-state((stuck: none) and (scrollable: none))",
    "scroll-state(scrolled: none)", "scroll-state(none-such: none)",
  ]);
  queryStyle("an anchored container", `container-type: anchored`, [
    "anchored(fallback: none)", "anchored(fallback)", "anchored(fallback: flip-block)", "not anchored(fallback: none)",
  ]);
  queryStyle("what no container answers", `--a: 1; container: one / size`, [
    "(none-such: 1)", "not (none-such: 1)", "(none-such: 1) or style(--a)", "none-such(1) or style(--a)", "one (none-such)",
    "(color)", "(resolution > 0dppx)",
  ]);
  runWith("a container in a container",
    `@container one { @container style(--a: 1) { p { --r: 1 } } } @container two { @container one { p { --i: 2 } } }`,
    `<div style="container-name: one; --a: 1"><p id=p1></p><div style="--a: 2"><p id=p2></p></div></div>
     <div style="--a: 1"><p id=p3></p></div>`);
  run("a container of a pseudo-element", () => {
    addSheet(`@container style(--a: 1) { li::marker { --r: 1 } li::selection { --r: 2 } li { --r: 3 } }`);
    document.body.innerHTML = `<ul><li id=a style="--a: 1"></ul><ul style="--a: 1"><li id=b style="--a: 2"></ul>`;
    return ["a", "b"].map((id) => {
      const element = document.getElementById(id);
      return [valueOf(element), valueOf(element, "::marker"), valueOf(element, "::selection")];
    });
  });
  run("a container around a shadow tree", () => {
    document.body.innerHTML = `<div style="--a: 1; container-name: out"><div id=host style="--a: 2">
      <p id=light></p></div></div>`;
    addSheet(`@container style(--a: 3) { p { --r: slot } } @container style(--a: 2) { p { --r: host } }
      @container inner { p { --i: 1 } }`);
    const root = shadowOf(document.getElementById("host"),
      `@container style(--a: 2) { p { --r: 1 } } @container out { i { --r: 2 } } @container style(--a: 1) { :host { --i: 3 } }`,
      `<p id=p></p><i id=i></i><div style="--a: 3; container-name: inner"><slot></slot></div>`);
    return [valuesIn(root), valuesIn(document.body), getComputedStyle(document.getElementById("host"))
      .getPropertyValue("--i"), getComputedStyle(document.getElementById("light")).getPropertyValue("--i")];
  });
  run("a container that changes", () => {
    const sheet = addSheet(`@container style(--a: 1) { p { --r: 1 } } @container n { p { --r: 2 } }`);
    document.body.innerHTML = `<div id=c><p id=p></p></div>`;
    const container = document.getElementById("c");
    const steps = [valuesIn(document.body)];
    container.style.setProperty("--a", "1");
    steps.push(valuesIn(document.body));
    container.style.containerName = "n";
    steps.push(valuesIn(document.body));
    sheet.deleteRule(2);
    steps.push(valuesIn(document.body));
    container.style.removeProperty("--a");
    steps.push(valuesIn(document.body));
    return steps;
  });
  runWith("a container and a scope",
    `@scope (.a) { @container style(--a: 1) { p { --r: 1 } } } @container style(--a: 1) { @scope (.b) { p { --r: 2 } } }`,
    `<div class=a style="--a: 1"><p id=p1></p><div class=b><p id=p2></p></div></div><div class=b style="--a: 1"><p id=p3>
     </p></div><div class=a><p id=p4></p></div>`);

  // A query that only has a name crashes Chrome 157 in a function.
  runWith("a function with conditions",
    `@function --f() { result: none; @container style(--a: 1) { result: one } @container n style(--a) { result: name }
       @media (width < 0px) { result: media } @supports (color: red) { --x: 1; } }
     @function --g() { @supports (color: red) { --x: 1; } result: var(--x); }
     p { --r: --f() } i { --r: --g() }`,
    `<p id=p1></p><div style="--a: 1"><p id=p2></p><i id=i></i></div><div style="container-name: n; --a: 1"><p id=p3></p>
     </div>`);
  runWith("the function that counts",
    `@layer one, two; @layer two { @function --f() { result: two } } @layer one { @function --f() { result: one } }
     @function --g() { result: first } @function --g() { result: last } @layer one { @function --g() { result: layer } }
     @media (width < 0px) { @function --g() { result: media } }
     p { --r: --f() --g() --none() } i { --r: --f() --g() }`,
    `<p id=p></p><i id=i></i>`);
  run("functions of trees", () => {
    addSheet(`@function --f() { result: document } @function --g() { result: --f() }
      @function --only() { result: outer } ::part(x) { --r: --f() } #host { --i: --inner() }`);
    document.body.innerHTML = `<div id=host></div>`;
    const host = document.getElementById("host");
    const root = shadowOf(host,
      `@function --f() { result: shadow } @function --inner() { result: inner } :host { --j: --f() --inner() }
       p { --r: --f() --g() --only() } :host { --k: --f() }`,
      `<p id=p></p><i id=i part=x></i>`);
    const style = getComputedStyle(host);
    return [valuesIn(root), ...["--i", "--j", "--k"].map((name) => style.getPropertyValue(name))];
  });
  run("attributes", () => {
    addSheet(`p { --r: attr(data-a type(<length>), none) } i { --r: attr(Data-B) attr(id raw-string) }
      li::marker { --r: attr(data-b) }`);
    document.body.innerHTML = `<p id=p data-a=2em style="font-size: 10px"></p><i id=i data-b="1 2"></i><li id=l data-b=3>`;
    const steps = [valuesIn(document.body), valueOf(document.getElementById("l"), "::marker")];
    document.getElementById("p").dataset.a = "x";
    document.getElementById("i").removeAttribute("data-b");
    steps.push(valuesIn(document.body));
    return steps;
  });
  runWith("if()",
    `p { --r: if(style(--a: 1): one; style(--a): other; else: none) }
     i { --r: if(media(width < 0px): media; supports(color: red) and media(all): both; else: none) }
     b { --r: if(style(--a = 1): one) }`,
    `<p id=p1></p><p id=p2 style="--a: 1"></p><p id=p3 style="--a: 2"></p><i id=i></i><b id=b style="--a: 1"></b>
     <b id=c></b>`);
  runWith("if() with a bound that is no number",
    `p { --r: if(style(--none < 2 < --r): yes; else: no) } i { --r: if(style(3 < 2 < --r): yes; else: no) }
     b { --r: if(style(--none = --r): yes; else: no) }`,
    `<p id=p></p><i id=i></i><b id=b></b>`);
  runWith("if() with a CSS-wide keyword",
    `p { --r: if(style(--none: revert-rule): yes; else: no) } i { --r: if(style(--none: revert-layer): yes; else: no) }
     b { --r: if(style(--none: initial): yes; else: no) } u { --r: if(style(--a: revert-rule): yes; else: no) }`,
    `<p id=p></p><i id=i></i><b id=b></b><u id=u style="--a: 1"></u>`);
  run("a function in a query of a container in a shadow tree", () => {
    addSheet(`@function --f() { result: 1 }`);
    document.body.innerHTML = `<div id=host></div>`;
    return valuesIn(shadowOf(document.getElementById("host"),
      `@function --f() { result: 9 } @container style(--n > --f()) { p { --r: more } }
       @container style(--n: --f()) { i { --r: same } }`,
      [1, 5, 9].map((n) => `<div style="--n: ${n}"><p id=p${n}></p><i id=i${n}></i></div>`).join("")));
  });
  runWith("a function that asks two containers of itself",
    `@function --f() { result: 0; @container style(--f() = 1) { result: 2 } @container style(--f() = 2) { result: 1 }
       @container style(--a: 1) { result: 1 } }
     p { --r: --f() }`,
    `<p id=p></p><div style="--a: 1"><p id=p1></p>${"<div>".repeat(40)}<p id=p2></p>${"</div>".repeat(40)}</div>`);
  runWith("random() in a function on both sides of a range",
    `@function --roll() returns <number> { result: random(0, 100) } p { --r: no }
     @container style(--roll() = --roll()) { p { --r: same } } @container style(--roll() < --roll()) { i { --r: less } }
     @container style(--roll() >= 0) { b { --r: more } }`,
    `<div><p id=p></p><i id=i></i><b id=b></b></div>`);
  runWith("a container that is a part of the user agent's",
    `details::details-content { --theme: dark } @container style(--theme: dark) { #c, #s { --r: yes } }`,
    `<details open><summary id=s>s</summary><p id=c>a</p></details>`);
  run("a function that two custom properties call", () => {
    addSheet(`@function --f() { result: var(--a, ok); } #p { --b: --f(); --a: --f(); }`);
    document.body.innerHTML = `<p id=p></p>`;
    const style = getComputedStyle(document.getElementById("p"));
    return [style.getPropertyValue("--a"), style.getPropertyValue("--b")];
  });
  runWith("locals that ask for each other, declared in either order",
    `@function --g() { --b: var(--d, 1); --d: var(--b, 2); result: var(--d, safe); }
     @function --h() { --d: var(--b, 1); --b: var(--d, 2); result: var(--b, safe); }
     #g { --r: --g() } #h { --r: --h() }`,
    `<p id=g></p><p id=h></p>`);
  runWith("a query of an inherited value with random()",
    `@container not style(--n: inherit) { #a { --r: not } } @container style(--n: inherit) { #b { --r: same } }`,
    `<div style="--n: random(1, 2)"><div style="--n: 3"><p id=a></p><p id=b></p></div></div>`);
  run("random() in a function after another change", () => {
    const names = Array.from({ length: 40 }, (_, index) => `--c${index}`);
    addSheet(`@function --roll() returns <number> { result: random(0, 1000000) }
      p { ${names.map((name) => `${name}: --roll()`).join("; ")} }`);
    document.body.innerHTML = `<p id=p></p>`;
    const p = document.getElementById("p");
    const read = () => names.map((name) => getComputedStyle(p).getPropertyValue(name));
    const before = read();
    // Two of the draws may round to the same text now and then.
    const steps = [new Set(before).size > 35];
    for (const change of [() => (p.title = "x"), () => p.append("text"), () => p.style.setProperty("--other", "1")]) {
      change();
      addSheet(`i { --r: ${steps.length} }`);
      steps.push(read().join() === before.join());
    }
    return steps;
  });
  runWith("locals of a function in a cycle, in either order",
    `@function --f() { --a: var(--b, 1); --b: var(--a, 2); result: var(--b, safe) }
     @function --g() { --b: var(--a, 2); --a: var(--b, 1); result: var(--a, safe) } #p { --r: --f() } #q { --r: --g() }`,
    `<p id=p></p><p id=q></p>`);
  runWith("a scope in a scope whose start lies above the inner root",
    `@scope (.a) { @scope (#top:not(:scope)) { p { --r: in } } }`,
    `<div id=top class=a><div class=a><p id=p></p></div></div>`);
  runWith("an escaped name in if()",
    `p { --a\\:b: yes; --a: no; --r: if(style(--a\\:b: yes): pass; else: fail) }`,
    `<p id=p></p>`);

  return JSON.stringify(cases);
})();
