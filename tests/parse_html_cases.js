// What Document.parseHTML() and the forms of Document.parseHTMLUnsafe() with
// options give, which tests/test_page_parse_html.py runs in the Page program
// and compares with what Chrome 157 gave for the same script, in
// tests/data/parse_html_cases.json: each kind of Sanitizer and its errors, the
// root element that the Sanitizer acts on once the parse ends, what goes
// outside it, the document that they make, declarative shadow roots, the
// scripting flag, and the options that a policy's createParserOptions()
// vetted. Its value is the record as JSON, each case's value or error by name.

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
  const markup = (doc) => doc.documentElement ? doc.documentElement.outerHTML : "(no root) " + doc.childNodes.length;
  const dirty = '<!DOCTYPE html><html lang="en" onclick="x()"><head><title>t</title><script>window.ranDoc = 1<\/script>' +
                '<meta charset="utf-8"></head><body class="c" onload="y()"><b onclick="z()">b</b><i>i</i><!--c-->' +
                '<template shadowrootmode="open"><b>s</b></template></body></html>';

  run("parseHTML default", () => markup(Document.parseHTML(dirty)));
  run("parseHTML empty options", () => markup(Document.parseHTML(dirty, {})));
  run("parseHTML preset", () => markup(Document.parseHTML(dirty, {sanitizer: "default"})));
  run("parseHTML empty config", () => markup(Document.parseHTML(dirty, {sanitizer: {}})));
  run("parseHTML allow list", () => markup(Document.parseHTML(dirty, {sanitizer: {elements: ["html", "head", "body", "b"]}})));
  run("parseHTML allow list no root", () => markup(Document.parseHTML(dirty, {sanitizer: {elements: ["b", "i"]}})));
  run("parseHTML allow list no head", () => markup(Document.parseHTML(dirty, {sanitizer: {elements: ["html", "body", "b"]}})));
  run("parseHTML replace body", () => markup(Document.parseHTML(dirty, {sanitizer: {replaceWithChildrenElements: ["body"]}})));
  run("parseHTML replace html", () => markup(Document.parseHTML(dirty, {sanitizer: {replaceWithChildrenElements: ["html"]}})));
  run("parseHTML remove html", () => markup(Document.parseHTML(dirty, {sanitizer: {removeElements: ["html"]}})));
  run("parseHTML remove body", () => markup(Document.parseHTML(dirty, {sanitizer: {removeElements: ["body"]}})));
  run("parseHTML remove head", () => markup(Document.parseHTML(dirty, {sanitizer: {removeElements: ["head"]}})));
  run("parseHTML html attributes", () => markup(Document.parseHTML('<html lang="en" dir="rtl" title="t"><body></body></html>',
                                                                   {sanitizer: {attributes: ["lang"]}})));
  run("parseHTML sanitizer object", () => markup(Document.parseHTML("<p>1</p><b>2</b>", {sanitizer: new Sanitizer({removeElements: ["b"]})})));
  run("parseHTML bad config", () => Document.parseHTML("x", {sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("parseHTML bad preset", () => Document.parseHTML("x", {sanitizer: "bogus"}));
  run("parseHTML no argument", () => Document.parseHTML());
  run("parseHTML scripts", () => {
    delete window.ranDoc;
    Document.parseHTML(dirty, {sanitizer: {elements: ["html", "head", "body", "script"]}});
    return window.ranDoc;
  });
  run("parseHTML document", () => {
    const doc = Document.parseHTML("<p>x</p>");
    return [doc.URL, doc.contentType, doc.compatMode, doc.characterSet, doc.defaultView === null,
            doc instanceof Document, Object.prototype.toString.call(doc), doc.readyState, doc.doctype === null];
  });
  run("parseHTML doctype", () => {
    const doc = Document.parseHTML("<!DOCTYPE html><p>x</p>");
    return [doc.compatMode, doc.doctype && doc.doctype.name];
  });
  run("parseHTML declarative shadow", () => {
    const doc = Document.parseHTML('<div><template shadowrootmode="open"><b>s</b></template></div>',
                                   {sanitizer: {elements: ["html", "head", "body", "div", "b",
                                                           {name: "template", attributes: ["shadowrootmode"]}]}});
    const div = doc.querySelector("div");
    return [div.outerHTML, div.shadowRoot && div.shadowRoot.innerHTML];
  });
  run("parseHTML noscript", () => markup(Document.parseHTML("<noscript><b>x</b></noscript>",
                                                            {sanitizer: {replaceWithChildrenElements: ["noscript"]}})));
  run("parseHTML frameset", () => markup(Document.parseHTML("<frameset><frame></frameset>",
                                                            {sanitizer: {elements: ["html", "head", "frameset", "frame"]}})));
  run("parseHTML comments", () => markup(Document.parseHTML("<!--a--><p>1</p><!--b-->", {sanitizer: {comments: true}})));
  run("parseHTML comments outside", () => {
    const doc = Document.parseHTML("<!--a--><html><body></body></html><!--b-->", {sanitizer: {comments: false}});
    return Array.from(doc.childNodes, (n) => n.nodeName);
  });
  run("parseHTMLUnsafe no options", () => markup(Document.parseHTMLUnsafe(dirty)));
  run("parseHTMLUnsafe empty options", () => markup(Document.parseHTMLUnsafe(dirty, {})));
  run("parseHTMLUnsafe runScripts", () => markup(Document.parseHTMLUnsafe("<script>x<\/script>", {runScripts: true})));
  run("parseHTMLUnsafe empty config", () => markup(Document.parseHTMLUnsafe(dirty, {sanitizer: {}})));
  run("parseHTMLUnsafe preset", () => markup(Document.parseHTMLUnsafe(dirty, {sanitizer: "default"})));
  run("parseHTMLUnsafe allow script", () => markup(Document.parseHTMLUnsafe(dirty, {sanitizer: {elements: ["html", "head", "body", "script"],
                                                                                              attributes: ["onclick"]}})));
  run("parseHTMLUnsafe bad config", () => Document.parseHTMLUnsafe("x", {sanitizer: {elements: ["a"], removeElements: ["b"]}}));
  run("parseHTMLUnsafe number options", () => Document.parseHTMLUnsafe("x", 1));
  run("parseHTMLUnsafe null options", () => markup(Document.parseHTMLUnsafe("<b>x</b>", null)));
  run("parseHTMLUnsafe trusted options", () => {
    const policy = trustedTypes.createPolicy("doc", {createParserOptions: (input) => input});
    return markup(Document.parseHTMLUnsafe("<b>1</b><i>2</i>", policy.createParserOptions({sanitizer: {elements: ["html", "head", "body", "i"]}})));
  });
  run("parseHTMLUnsafe trusted options no sanitizer", () => {
    const policy = trustedTypes.createPolicy("doc2", {createParserOptions: () => null});
    return markup(Document.parseHTMLUnsafe("<script>x<\/script>", policy.createParserOptions()));
  });
  run("members", () => [Document.parseHTML.length, Document.parseHTMLUnsafe.length, typeof Document.prototype.parseHTML]);
  return JSON.stringify(cases);
})()
