// What the HTML-setting methods with options give, which
// tests/test_page_set_html.py runs in the Page program and compares with what
// Chrome 157 gave for the same script, in tests/data/set_html_cases.json:
// setHTML() and setHTMLUnsafe() of an element and of a shadow root, with each
// kind of Sanitizer, and what the parser does with what a Sanitizer takes out
// of the middle of a tree. Its value is the record as JSON, each case's value
// or error by name.

(() => {
  const SVG = "http://www.w3.org/2000/svg";
  const MATHML = "http://www.w3.org/1998/Math/MathML";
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
  // The markup of a connected div after setHTML() or setHTMLUnsafe() with the
  // options; a throw leaves "old" in place, which the error then shows.
  const container = document.createElement("div");
  document.body.append(container);
  const set = (method, html, options) => {
    const div = document.createElement("div");
    container.append(div);
    div.innerHTML = "old";
    try {
      if (options === undefined) {
        div[method](html);
      } else {
        div[method](html, options);
      }
    } catch (e) {
      return "threw " + e.name + ": " + e.message + " | " + div.innerHTML;
    } finally {
      div.remove();
    }
    return div.innerHTML;
  };
  const safe = (html, options) => set("setHTML", html, options);
  const unsafe = (html, options) => set("setHTMLUnsafe", html, options);
  // The markup of a shadow root after the method.
  const shadow = (method, html, options) => {
    const host = document.createElement("div");
    container.append(host);
    const root = host.attachShadow({mode: "open"});
    root.innerHTML = "old";
    try {
      root[method](html, options);
    } catch (e) {
      return "threw " + e.name + ": " + e.message + " | " + root.innerHTML;
    } finally {
      host.remove();
    }
    return root.innerHTML;
  };
  const dirty = '<b onclick="x()">b</b><script>window.ran = 1<\/script><img src="data:," onerror="x()"><!--c-->' +
                '<i style="color: red" title="t">i</i><iframe></iframe><style>p {}</style>';

  // setHTML() with the default Sanitizer and the forms of its option.
  run("safe default", () => safe(dirty));
  run("safe empty options", () => safe(dirty, {}));
  run("safe default preset", () => safe(dirty, {sanitizer: "default"}));
  run("safe empty config", () => safe(dirty, {sanitizer: {}}));
  run("safe allow list", () => safe(dirty, {sanitizer: {elements: ["i", "b"]}}));
  run("safe remove list", () => safe(dirty, {sanitizer: {removeElements: ["i"]}}));
  run("safe allow script", () => safe(dirty, {sanitizer: {elements: ["script", "b"], attributes: ["onclick"]}}));
  run("safe sanitizer object", () => safe(dirty, {sanitizer: new Sanitizer({elements: ["i"], attributes: ["title"]})}));
  run("safe unsafe modifiers", () => {
    const sanitizer = new Sanitizer({});
    sanitizer.allowElement("script");
    sanitizer.allowAttribute("onclick");
    return safe(dirty, {sanitizer});
  });
  run("safe comments", () => safe("<!--a--><p>p</p>", {sanitizer: {comments: true}}));
  run("safe no comments", () => safe("<!--a--><p>p</p>", {sanitizer: {comments: false}}));
  run("safe data attributes", () => safe('<p data-x="1" title="t" lang="en">p</p>',
                                         {sanitizer: {elements: ["p"], attributes: ["title"], dataAttributes: true}}));
  run("safe no data attributes", () => safe('<p data-x="1" title="t">p</p>',
                                            {sanitizer: {elements: ["p"], attributes: ["title"], dataAttributes: false}}));
  run("safe replace with children", () => safe("<p><b>1<i>2</i></b>3</p>",
                                               {sanitizer: {replaceWithChildrenElements: ["b"]}}));
  run("safe replace and drop", () => safe("<p><b>1<i>2</i></b>3<u>4</u></p>",
                                          {sanitizer: {elements: ["p", "i"], replaceWithChildrenElements: ["b"]}}));
  run("safe nested drop", () => safe("<div><p>1<b>2</b></p><span>3</span></div>",
                                     {sanitizer: {elements: ["div", "span"]}}));
  run("safe element attributes", () => safe('<p title="t" lang="l" dir="d">p</p><b title="t">b</b>',
                                            {sanitizer: {elements: [{name: "p", attributes: ["lang"]}, "b"],
                                                         attributes: ["title"]}}));
  run("safe element remove attributes", () => safe('<p title="t" lang="l">p</p>',
                                                   {sanitizer: {elements: [{name: "p", removeAttributes: ["title"]}],
                                                                attributes: ["title", "lang"]}}));
  run("safe global remove attributes", () => safe('<p title="t" lang="l">p</p>',
                                                  {sanitizer: {removeAttributes: ["title"]}}));

  // What a bad option does: the children stay.
  run("safe bad config", () => safe("<b>x</b>", {sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("safe bad preset", () => safe("<b>x</b>", {sanitizer: "bogus"}));
  run("safe number sanitizer", () => safe("<b>x</b>", {sanitizer: 1}));
  run("safe null sanitizer", () => safe("<b>x</b>", {sanitizer: null}));
  run("safe empty markup bad config", () => safe("", {sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("safe no argument", () => document.createElement("div").setHTML());
  run("safe options not an object", () => safe("<b>x</b>", 1));

  // setHTMLUnsafe() with options.
  run("unsafe no options", () => unsafe(dirty));
  run("unsafe empty options", () => unsafe(dirty, {}));
  run("unsafe default preset", () => unsafe(dirty, {sanitizer: "default"}));
  run("unsafe empty config", () => unsafe(dirty, {sanitizer: {}}));
  run("unsafe allow script", () => unsafe(dirty, {sanitizer: {elements: ["script", "b"], attributes: ["onclick"]}}));
  run("unsafe sanitizer object", () => unsafe(dirty, {sanitizer: new Sanitizer({removeElements: ["b"]})}));
  run("unsafe bad config", () => unsafe("<b>x</b>", {sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("unsafe empty markup bad config", () => unsafe("", {sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("unsafe scripts do not run", () => {
    delete window.ran;
    unsafe("<script>window.ran = 1<\/script>");
    return window.ran;
  });
  run("unsafe run scripts", () => {
    delete window.ran;
    const div = document.createElement("div");
    container.append(div);
    div.setHTMLUnsafe("<script>window.ran = (window.ran || 0) + 1<\/script>", {runScripts: true});
    const ran = window.ran;
    div.remove();
    return ran;
  });
  run("unsafe run scripts detached", () => {
    delete window.ran;
    const div = document.createElement("div");
    div.setHTMLUnsafe("<script>window.ran = 1<\/script>", {runScripts: true});
    const before = window.ran;
    container.append(div);
    const after = window.ran;
    div.remove();
    return [before, after];
  });
  run("unsafe run scripts false", () => {
    delete window.ran;
    const div = document.createElement("div");
    container.append(div);
    div.setHTMLUnsafe("<script>window.ran = 1<\/script>", {runScripts: false});
    const ran = window.ran;
    div.remove();
    return ran;
  });
  run("unsafe run scripts sanitized", () => {
    delete window.ran;
    const div = document.createElement("div");
    container.append(div);
    div.setHTMLUnsafe('<script>window.ran = 1<\/script><b onclick="x()">b</b>',
                      {runScripts: true, sanitizer: {removeElements: ["script"]}});
    const result = [window.ran, div.innerHTML];
    div.remove();
    return result;
  });
  run("safe scripts do not run", () => {
    delete window.ran;
    const div = document.createElement("div");
    container.append(div);
    div.setHTML("<script>window.ran = 1<\/script>", {sanitizer: {elements: ["script"]}});
    const result = [window.ran, div.innerHTML];
    div.remove();
    return result;
  });

  // The context: a script element, a template, a table, a shadow root.
  run("safe script context", () => {
    const script = document.createElement("script");
    script.textContent = "old";
    script.setHTML("new");
    return script.textContent;
  });
  run("safe svg script context", () => {
    const script = document.createElementNS(SVG, "script");
    script.textContent = "old";
    script.setHTML("new");
    return script.textContent;
  });
  run("safe script context empty", () => {
    const script = document.createElement("script");
    script.textContent = "old";
    script.setHTML("");
    return script.textContent;
  });
  run("unsafe script context sanitized", () => {
    const script = document.createElement("script");
    script.textContent = "old";
    script.setHTMLUnsafe("new", {sanitizer: {}});
    return script.textContent;
  });
  run("safe style context", () => {
    const style = document.createElement("style");
    style.textContent = "old";
    style.setHTML("p {}");
    return style.textContent;
  });
  run("safe template context", () => {
    const template = document.createElement("template");
    template.setHTML('<b onclick="x()">b</b><script><\/script>');
    return [template.childNodes.length, template.innerHTML];
  });
  run("safe tbody context", () => {
    const table = document.createElement("table");
    const tbody = table.createTBody();
    tbody.setHTML("<tr><td>1</td><th>2</th></tr><b>3</b>", {sanitizer: {elements: ["tr", "td", "b"]}});
    return table.outerHTML;
  });
  run("safe select context", () => {
    const select = document.createElement("select");
    select.setHTML("<option>1</option><b>2</b><optgroup><option>3</option></optgroup>",
                   {sanitizer: {elements: ["option", "b"]}});
    return select.outerHTML;
  });
  run("safe shadow root", () => shadow("setHTML", dirty));
  run("safe shadow root config", () => shadow("setHTML", dirty, {sanitizer: {elements: ["i"]}}));
  run("safe shadow root empty", () => shadow("setHTML", ""));
  run("safe shadow root bad config", () => shadow("setHTML", "<b>x</b>",
                                                  {sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("safe shadow root empty bad config", () => shadow("setHTML", "",
                                                        {sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("unsafe shadow root config", () => shadow("setHTMLUnsafe", dirty, {sanitizer: {removeElements: ["b"]}}));
  run("unsafe shadow root no options", () => shadow("setHTMLUnsafe", dirty, {}));

  // Templates and declarative shadow roots in the markup.
  run("safe template in markup", () => safe('<template><b onclick="x()">b</b><script><\/script><u>u</u></template>',
                                            {sanitizer: {elements: ["template", "b"], attributes: ["onclick"]}}));
  run("safe template default", () => safe("<template><b>b</b><script><\/script></template>"));
  run("safe declarative shadow default", () => {
    const html = safe('<div><template shadowrootmode="open"><b onclick="x()">s</b><script><\/script></template>l</div>');
    return html;
  });
  run("safe declarative shadow allowed", () => {
    const div = document.createElement("div");
    div.setHTML('<p><template shadowrootmode="open" shadowrootserializable=""><b onclick="x()">s</b>' +
                "<script><\/script><i>i</i></template>l</p>",
                {sanitizer: {elements: [{name: "template", attributes: ["shadowrootmode", "shadowrootserializable"]},
                                        "p", "b"]}});
    const p = div.firstChild;
    return [div.innerHTML, p.shadowRoot && p.shadowRoot.innerHTML];
  });
  run("safe declarative shadow template dropped", () => {
    const div = document.createElement("div");
    div.setHTML('<p><template shadowrootmode="open"><b>s</b></template>l</p>', {sanitizer: {elements: ["p", "b"]}});
    const p = div.firstChild;
    return [div.innerHTML, String(p.shadowRoot)];
  });
  run("unsafe declarative shadow sanitized", () => {
    const div = document.createElement("div");
    div.setHTMLUnsafe('<p><template shadowrootmode="open"><b onclick="x()">s</b><i>i</i></template>l</p>',
                      {sanitizer: {removeElements: ["i"]}});
    const p = div.firstChild;
    return [div.innerHTML, p.shadowRoot && p.shadowRoot.innerHTML];
  });

  // The tree builder with elements that go: foster parenting, the adoption
  // agency, the table, text beside what goes.
  run("table replaced", () => safe("<table><tr><td>a</td></tr>x<b>y</b></table>z",
                                   {sanitizer: {replaceWithChildrenElements: ["table", "tbody"]}}));
  run("table kept", () => safe("<table><tr><td>a</td></tr>x<b>y</b></table>z",
                               {sanitizer: {elements: ["table", "tbody", "tr", "td", "b"]}}));
  run("table dropped", () => safe("<table><tr><td>a</td></tr>x<b>y</b></table>z",
                                  {sanitizer: {elements: ["td", "b"]}}));
  run("table foster replaced", () => safe("<div><table>x<i>y</i><tr><td>a</td></tr></table></div>",
                                          {sanitizer: {replaceWithChildrenElements: ["div"]}}));
  run("table foster dropped parent", () => safe("<div><table>x<i>y</i><tr><td>a</td></tr></table></div>",
                                                {sanitizer: {removeElements: ["div"]}}));
  run("adoption replaced formatting", () => safe("<b>1<p>2</b>3</p>4",
                                                 {sanitizer: {replaceWithChildrenElements: ["b"]}}));
  run("adoption dropped formatting", () => safe("<b>1<p>2</b>3</p>4", {sanitizer: {removeElements: ["b"]}}));
  run("adoption replaced block", () => safe("<b>1<p>2</b>3</p>4", {sanitizer: {replaceWithChildrenElements: ["p"]}}));
  run("adoption dropped block", () => safe("<b>1<p>2</b>3</p>4", {sanitizer: {removeElements: ["p"]}}));
  run("adoption nested", () => safe("<a href=\"#\">1<i>2<div>3</a>4</div>5</i>",
                                    {sanitizer: {replaceWithChildrenElements: ["i"]}}));
  run("adoption nested dropped", () => safe("<a href=\"#\">1<i>2<div>3</a>4</div>5</i>",
                                            {sanitizer: {removeElements: ["div"]}}));
  run("reconstructed formatting", () => safe("<p><b>1</p><p>2</p>", {sanitizer: {replaceWithChildrenElements: ["b"]}}));
  run("reconstructed formatting dropped", () => safe("<p><b>1</p><p>2</p>", {sanitizer: {removeElements: ["b"]}}));
  run("text beside replaced", () => safe("a<b>b</b>c<b>d</b>e", {sanitizer: {replaceWithChildrenElements: ["b"]}}));
  run("text beside replaced count", () => {
    const div = document.createElement("div");
    div.setHTML("a<b>b</b>c", {sanitizer: {replaceWithChildrenElements: ["b"]}});
    return Array.from(div.childNodes, (node) => node.nodeName + ":" + node.data);
  });
  run("list items replaced", () => safe("<ul><li>1<li>2</ul>", {sanitizer: {replaceWithChildrenElements: ["ul"]}}));
  run("form replaced", () => {
    const div = document.createElement("div");
    div.setHTML("<form><input name=a></form><input name=b>",
                {sanitizer: {elements: ["input"], attributes: ["name"], replaceWithChildrenElements: ["form"]}});
    return Array.from(div.querySelectorAll("input"), (input) => input.name + ":" + String(input.form));
  });
  run("select replaced", () => safe("<select><option>1<option>2</select>",
                                    {sanitizer: {replaceWithChildrenElements: ["select"]}}));
  run("headings replaced", () => safe("<h1>1<h2>2</h2></h1>", {sanitizer: {replaceWithChildrenElements: ["h1"]}}));
  run("nobr replaced", () => safe("<nobr>1<nobr>2</nobr>", {sanitizer: {replaceWithChildrenElements: ["nobr"]}}));
  run("body and html in markup", () => safe('<html lang="x"><body class="y">b</body></html>'));
  run("head elements in markup", () => safe('<meta charset="x"><title>t</title><link rel="x"><base href="/">b'));
  run("frameset in markup", () => safe("<frameset><frame></frameset>"));
  // The scripting flag: off in the template document that a parse with a
  // Sanitizer goes into, on for one without.
  run("noscript sanitized", () => safe("<noscript><b>x</b></noscript>",
                                       {sanitizer: {replaceWithChildrenElements: ["noscript"]}}));
  run("noscript unsafe sanitized", () => {
    const div = document.createElement("div");
    div.setHTMLUnsafe("<noscript><b>x</b></noscript>", {sanitizer: {}});
    return Array.from(div.firstChild.childNodes, (node) => node.nodeName);
  });
  run("noscript unsafe", () => {
    const div = document.createElement("div");
    div.setHTMLUnsafe("<noscript><b>x</b></noscript>");
    return Array.from(div.firstChild.childNodes, (node) => node.nodeName);
  });

  // Names: foreign content, the namespaces, attributes by namespace.
  run("svg default", () => safe('<svg><circle r="1" onclick="x()"></circle><script><\/script><foreignObject>' +
                                "<b>b</b></foreignObject></svg>"));
  run("math default", () => safe("<math><mi>x</mi><mtext><b>b</b></mtext><annotation-xml>" +
                                 "<svg></svg></annotation-xml></math>"));
  run("svg allow list", () => safe('<svg viewBox="0 0 1 1"><circle r="1"></circle><rect></rect></svg>',
                                   {sanitizer: {elements: [{name: "svg", namespace: SVG, attributes: ["viewBox"]},
                                                           {name: "circle", namespace: SVG}]}}));
  run("svg by html name", () => safe("<svg><circle></circle></svg>", {sanitizer: {elements: ["svg", "circle"]}}));
  run("svg replaced", () => safe('<p><svg><circle r="1"></circle>t</svg></p>',
                                 {sanitizer: {replaceWithChildrenElements: [{name: "svg", namespace: SVG}]}}));
  run("svg xlink href", () => safe('<svg><a xlink:href="javascript:x()" href="javascript:y()"><text>t</text></a>' +
                                   '<use href="#a" xlink:href="#b"></use></svg>',
                                   {sanitizer: {elements: [{name: "svg", namespace: SVG},
                                                           {name: "a", namespace: SVG,
                                                            attributes: ["href",
                                                                         {name: "href",
                                                                          namespace: "http://www.w3.org/1999/xlink"}]},
                                                           {name: "text", namespace: SVG},
                                                           {name: "use", namespace: SVG,
                                                            attributes: ["href"]}]}}));
  run("svg animate href", () => safe('<svg><a><animate attributeName="href" to="javascript:x()"></animate>' +
                                     '<set attributeName="xlink:href" to="javascript:y()"></set>' +
                                     '<animate attributeName="width" to="1"></animate></a></svg>',
                                     {sanitizer: {elements: [{name: "svg", namespace: SVG},
                                                             {name: "a", namespace: SVG},
                                                             {name: "animate", namespace: SVG,
                                                              attributes: ["attributeName", "to"]},
                                                             {name: "set", namespace: SVG,
                                                              attributes: ["attributeName", "to"]}]}}));
  run("svg animate href unsafe", () => unsafe('<svg><a><animate attributeName="href" to="javascript:x()"></animate>' +
                                              "</a></svg>",
                                              {sanitizer: {elements: [{name: "svg", namespace: SVG},
                                                                      {name: "a", namespace: SVG},
                                                                      {name: "animate", namespace: SVG,
                                                                       attributes: ["attributeName", "to"]}]}}));
  run("math href", () => safe('<math><mi href="javascript:x()">x</mi><mi href="https://a.test/">y</mi></math>',
                              {sanitizer: {elements: [{name: "math", namespace: MATHML},
                                                      {name: "mi", namespace: MATHML, attributes: ["href"]}]}}));
  run("javascript urls", () => safe('<a href="javascript:x()">1</a><a href=" JavaScript:y()">2</a>' +
                                    '<a href="https://a.test/">3</a><form action="javascript:z()"></form>' +
                                    '<button formaction="javascript:w()"></button><area href="javascript:v()">' +
                                    '<iframe src="javascript:u()"></iframe>',
                                    {sanitizer: {elements: [{name: "a", attributes: ["href"]},
                                                            {name: "form", attributes: ["action"]},
                                                            {name: "button", attributes: ["formaction"]},
                                                            {name: "area", attributes: ["href"]},
                                                            {name: "iframe", attributes: ["src"]}]}}));
  run("javascript urls unsafe", () => unsafe('<a href="javascript:x()">1</a><form action="javascript:z()"></form>',
                                             {sanitizer: {elements: [{name: "a", attributes: ["href"]},
                                                                     {name: "form", attributes: ["action"]}]}}));
  run("event handlers allowed", () => safe('<b onclick="x()" onmouseover="y()" title="t">b</b>',
                                           {sanitizer: {attributes: ["onclick", "title"]}}));
  run("event handlers allowed unsafe", () => unsafe('<b onclick="x()" title="t">b</b>',
                                                    {sanitizer: {attributes: ["onclick", "title"]}}));
  run("upper case names", () => safe('<B TITLE="t" LANG="l">b</B>', {sanitizer: {elements: ["b"], attributes: ["title"]}}));
  run("unknown element", () => safe("<x-y><foo>1</foo></x-y><bar>2</bar>", {sanitizer: {elements: ["x-y", "bar"]}}));
  run("unknown default", () => safe("<x-y>1</x-y><foo>2</foo>"));
  run("processing instruction", () => safe('<?xml-stylesheet href="x"?><p>p</p>'));

  // Custom elements: none of what goes is made, and `is` only when allowed.
  run("custom element constructors", () => {
    const made = [];
    customElements.define("set-html-a", class extends HTMLElement {
      constructor() { super(); made.push("a"); }
    });
    customElements.define("set-html-b", class extends HTMLElement {
      constructor() { super(); made.push("b"); }
    });
    const div = document.createElement("div");
    container.append(div);
    div.setHTML("<set-html-a>1</set-html-a><set-html-b>2</set-html-b>", {sanitizer: {elements: ["set-html-a"]}});
    const result = [made, div.innerHTML];
    div.remove();
    return result;
  });
  run("custom element replaced", () => {
    const made = [];
    customElements.define("set-html-c", class extends HTMLElement {
      constructor() { super(); made.push("c"); }
    });
    const div = document.createElement("div");
    container.append(div);
    div.setHTML("<set-html-c><i>1</i></set-html-c>", {sanitizer: {replaceWithChildrenElements: ["set-html-c"]}});
    const result = [made, div.innerHTML];
    div.remove();
    return result;
  });
  run("customized builtin is", () => {
    const made = [];
    customElements.define("set-html-button", class extends HTMLButtonElement {
      constructor() { super(); made.push("button"); }
    }, {extends: "button"});
    const kept = document.createElement("div");
    const dropped = document.createElement("div");
    container.append(kept, dropped);
    kept.setHTML('<button is="set-html-button">1</button>', {sanitizer: {elements: ["button"], attributes: ["is"]}});
    dropped.setHTML('<button is="set-html-button">2</button>', {sanitizer: {elements: ["button"]}});
    const result = [made, kept.innerHTML, dropped.innerHTML,
                    kept.firstChild.constructor.name, dropped.firstChild.constructor.name];
    kept.remove();
    dropped.remove();
    return result;
  });
  run("customized builtin is unsafe", () => {
    const made = [];
    customElements.define("set-html-button-2", class extends HTMLButtonElement {
      constructor() { super(); made.push("button"); }
    }, {extends: "button"});
    const sanitized = document.createElement("div");
    const plain = document.createElement("div");
    container.append(sanitized, plain);
    sanitized.setHTMLUnsafe('<button is="set-html-button-2">1</button>', {sanitizer: {elements: ["button"]}});
    plain.setHTMLUnsafe('<button is="set-html-button-2">2</button>');
    const result = [made, sanitized.innerHTML, sanitized.firstChild.constructor.name,
                    plain.firstChild.constructor.name];
    sanitized.remove();
    plain.remove();
    return result;
  });

  // What the observers see: one record for the children.
  run("mutation records", () => {
    const div = document.createElement("div");
    div.innerHTML = "<i>old</i>";
    const observer = new MutationObserver(() => {});
    observer.observe(div, {childList: true, subtree: true, attributes: true});
    div.setHTML("<b>1</b><script><\/script>2");
    return observer.takeRecords().map((record) => [record.type, record.addedNodes.length, record.removedNodes.length]);
  });
  run("mutation records bad config", () => {
    const div = document.createElement("div");
    div.innerHTML = "<i>old</i>";
    const observer = new MutationObserver(() => {});
    observer.observe(div, {childList: true});
    try {
      div.setHTML("<b>1</b>", {sanitizer: {elements: ["a"], removeElements: ["b"]}});
    } catch (e) {
      // The records say what it did.
    }
    return observer.takeRecords().length;
  });

  // The members.
  run("members", () => [Element.prototype.setHTML.length, Element.prototype.setHTMLUnsafe.length,
                        ShadowRoot.prototype.setHTML.length, ShadowRoot.prototype.setHTMLUnsafe.length,
                        typeof Document.prototype.setHTML]);

  return JSON.stringify(cases);
})()
