// What XPath gives in a page: expressions over HTML, XML and XHTML documents
// with HTML's rules for names, every axis and node test, predicates,
// operators and the conversions between values, every XPathResult type with
// its iterator and snapshot forms, the namespace resolver, the functions and
// the tree scopes that id() looks in, and the errors and messages of each. tests/test_page_xpath.py runs it in the Page program on
// the markup of _PAGE there and compares with what Chrome 157 gave for the
// same script on the same page, from a new profile, in
// tests/data/xpath_cases.json. Its value is the record as JSON.

(() => {
  const record = {};
  // Errors that a resolver throws reach the window's error event, whose
  // listener keeps them from the console.
  const reported = [];
  window.addEventListener("error", (event) => {
    reported.push([event.message, event.error instanceof Error ? event.error.message : String(event.error)]);
    event.preventDefault();
  });

  const outcome = (f) => {
    try {
      return f();
    } catch (error) {
      return { threw: `${error.name}: ${error.message}` };
    }
  };

  // A node, named the same way in both browsers.
  const describe = (node) => {
    if (node === null || node === undefined) {
      return null;
    }
    switch (node.nodeType) {
      case Node.ELEMENT_NODE:
        return node.id ? `${node.nodeName}#${node.id}` : node.nodeName;
      case Node.ATTRIBUTE_NODE:
        return `@${node.name}=${node.value}${node.ownerElement ? ` of ${describe(node.ownerElement)}` : ""}`;
      case Node.TEXT_NODE:
        return `text:${JSON.stringify(node.data)}`;
      case Node.CDATA_SECTION_NODE:
        return `cdata:${JSON.stringify(node.data)}`;
      case Node.COMMENT_NODE:
        return `comment:${JSON.stringify(node.data)}`;
      case Node.PROCESSING_INSTRUCTION_NODE:
        return `pi:${node.target}`;
      default:
        return node.nodeName;
    }
  };

  // What a result holds, read as its type allows.
  const read = (result) => {
    const type = result.resultType;
    switch (type) {
      case XPathResult.NUMBER_TYPE: {
        const n = result.numberValue;
        return [type, Object.is(n, -0) ? "-0" : Number.isNaN(n) ? "NaN" : n];
      }
      case XPathResult.STRING_TYPE:
        return [type, result.stringValue];
      case XPathResult.BOOLEAN_TYPE:
        return [type, result.booleanValue];
      case XPathResult.UNORDERED_NODE_ITERATOR_TYPE:
      case XPathResult.ORDERED_NODE_ITERATOR_TYPE: {
        const nodes = [];
        for (let node = result.iterateNext(); node; node = result.iterateNext()) {
          nodes.push(describe(node));
        }
        return [type, nodes];
      }
      case XPathResult.UNORDERED_NODE_SNAPSHOT_TYPE:
      case XPathResult.ORDERED_NODE_SNAPSHOT_TYPE: {
        const nodes = [];
        for (let i = 0; i < result.snapshotLength; ++i) {
          nodes.push(describe(result.snapshotItem(i)));
        }
        return [type, nodes];
      }
      default:
        return [type, describe(result.singleNodeValue)];
    }
  };

  const evaluate = (doc, expression, context, type = XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, resolver = null) =>
    outcome(() => read(doc.evaluate(expression, context, resolver, type, null)));

  // Each expression from `context` of `doc`, as an ordered snapshot or as the
  // value it is.
  const table = (doc, context, expressions) =>
    expressions.map((expression) => {
      const as_nodes = evaluate(doc, expression, context);
      if (as_nodes.threw && as_nodes.threw.startsWith("TypeError")) {
        return [expression, evaluate(doc, expression, context, XPathResult.ANY_TYPE)];
      }
      return [expression, as_nodes];
    });

  // An HTML document, of no window.
  const html = new DOMParser().parseFromString(
    `<!doctype html><html><head><title>t</title></head><body>
<div id=d1 class=a TITLE=T lang=en><p id=p1>One <b id=b1>bold</b> two</p><!--c1--><p id=p2 data-x=Y>3</p></div>
<DIV id=d2><span id=s1>x</span><SPAN id=s2>y</SPAN><span id=s3>z</span></DIV>
<svg id=g1 viewBox="0 0 1 1"><circle id=c1 r=1 /><foreignObject id=fo><div id=d3>in</div></foreignObject></svg>
<math id=m1><mi id=mi1>x</mi></math>
<table id=t1><tr id=r1><td id=td1>1</td><td id=td2>2</td></tr></table>
</body></html>`,
    "text/html"
  );
  const foreign = html.createElementNS(null, "foo");
  foreign.id = "nons";
  foreign.setAttributeNS(null, "Bar", "1");
  html.body.append(foreign);
  const upper = html.createElement("i");
  upper.id = "up";
  upper.setAttributeNS(null, "MiXeD", "v");
  html.body.append(upper);
  const in_ns = html.createElementNS("urn:x", "x:thing");
  in_ns.id = "xns";
  in_ns.setAttributeNS("urn:x", "x:attr", "a");
  html.body.append(in_ns);
  record.html = table(html, html, [
    "/", "/html", "/HTML", "/html/body/div", "//div", "//DIV", "//Div", "//span", "//SPAN", "//p/b", "//b/..",
    "//svg", "//SVG", "//circle", "//foreignObject", "//foreignobject", "//math", "//mi", "//foo", "//FOO",
    "//thing", "//x:thing", "//*[@id='xns']", "//@id", "//@ID", "//@title", "//@TITLE", "//@Bar", "//@bar",
    "//@MiXeD", "//@mixed", "//@viewBox", "//@viewbox", "//i/@*", "//*[@data-x]", "//p[@data-x='Y']",
    "//div[@id='d1']/*", "//div[@id='d1']/node()", "//div[@id='d1']/text()", "//comment()", "//p/text()",
    "//td", "//tr/td[2]", "//table/tbody", "//td[. = '2']", "//*[@class='a']/p[2]", "//div//p", "//body/*",
    "id", "/html/body/*[1]", "//p[1]", "(//p)[1]", "//span[2]", "(//span)[2]", "//span[1]/following-sibling::*",
    "//span[3]/preceding-sibling::*", "//div[@id='d3']/ancestor::*", "//*[@lang]", "//*[@lang='en']/@lang",
  ]);

  // The same rules in the page's own document, on a tree under the body.
  const host = document.createElement("div");
  host.id = "host";
  host.innerHTML = "<p id=hp1>a</p><P id=hp2 Class=k>b</P><svg id=hg><g id=hgg /></svg>";
  document.body.append(host);
  record.page = table(document, host, [
    "*", "p", "P", "./p", "//div[@id='host']/p", "svg", "svg/g", "*/*", "@id", "p/@class", "p/@CLASS", "..",
    "/", "/html/body/div[@id='host']", ".//*",
  ]);
  record["detached tree"] = (() => {
    const top = document.createElement("section");
    top.id = "top";
    top.innerHTML = "<p id=dp><b id=db>x</b></p>";
    const b = top.querySelector("b");
    return table(document, b, ["/", "/*", "//*", "ancestor::*", "/p", "//b"]);
  })();

  // An XML document, whose names keep their case and need their namespace.
  const xml = new DOMParser().parseFromString(
    `<?xml version="1.0"?>
<?root-pi data?>
<root xmlns:a="urn:a" xmlns:b="urn:b" id="r">
  <item id="i1" n="1">one<!--c--><?pi one?><![CDATA[cd]]></item>
  <Item id="i2" n="2">two</Item>
  <a:item id="i3" a:n="3" b:n="4">three</a:item>
  <deep xmlns="urn:default" id="dd"><inner id="in"/></deep>
  <num id="n1">10</num><num id="n2"> 2.5 </num><num id="n3">x</num>
</root>`,
    "application/xml"
  );
  const resolve = (prefix) => ({ a: "urn:a", b: "urn:b", d: "urn:default", e: "" })[prefix] ?? null;
  record.xml = table(xml, xml, [
    "/", "/root", "/Root", "//item", "//Item", "//ITEM", "//*", "//deep", "//inner", "//@id", "//@*", "//@n",
    "//item/node()", "//item/text()", "//text()", "//comment()", "//processing-instruction()",
    "//processing-instruction('pi')", "//processing-instruction(' pi ')", "//processing-instruction('root-pi')",
    "//processing-instruction('\u2003pi\u3000')", "//processing-instruction('\u00a0pi')",
    "/processing-instruction()", "/node()", "/comment()", "//item/@*", "//*[@id='i3']/@*", "//item[@n=1]",
    "//item[@n='1']", "//num[. > 5]", "//num[. < 5]", "//num[. = 2.5]", "//num[. != 10]",
  ]);
  record["xml with a resolver"] = ["//a:item", "//a:*", "//b:*", "//*/@a:n", "//@b:*", "//d:deep", "//d:*",
    "//d:inner", "//e:item", "//a:item/@n", "//*[@a:n = 3]"].map((expression) => [
    expression,
    evaluate(xml, expression, xml, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, resolve),
  ]);

  // An XHTML document is an XML one, so an HTML name needs its namespace.
  const xhtml = new DOMParser().parseFromString(
    `<html xmlns="http://www.w3.org/1999/xhtml"><body><div id="x1"><P id="x2">p</P></div></body></html>`,
    "application/xhtml+xml"
  );
  const xhtml_resolver = (prefix) => (prefix === "h" ? "http://www.w3.org/1999/xhtml" : null);
  record.xhtml = ["//div", "//DIV", "//h:div", "//h:DIV", "//h:P", "//h:p", "//*"].map((expression) => [
    expression,
    evaluate(xhtml, expression, xhtml, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, xhtml_resolver),
  ]);

  // Every axis, from an element, an attribute, a text node and the document.
  const axes = [
    "ancestor", "ancestor-or-self", "attribute", "child", "descendant", "descendant-or-self", "following",
    "following-sibling", "namespace", "parent", "preceding", "preceding-sibling", "self",
  ];
  const tree = new DOMParser().parseFromString(
    `<r id="r"><a id="a" x="1" y="2"><b id="b">t<c id="c"/></b><d id="d"/></a><e id="e"><f id="f"/></e></r>`,
    "application/xml"
  );
  const b_element = tree.getElementById("b");
  const contexts = {
    element: b_element,
    attribute: tree.getElementById("a").getAttributeNode("y"),
    text: b_element.firstChild,
    document: tree,
  };
  record.axes = Object.entries(contexts).map(([name, context]) => [
    name,
    axes.map((axis) => [axis, evaluate(tree, `${axis}::node()`, context)]),
  ]);
  record["axes by name test"] = axes.map((axis) => [axis, evaluate(tree, `${axis}::*`, b_element)]);
  record["abbreviations"] = table(tree, b_element, [".", "..", "../..", "@*", "../@x", "./c", "*", "//c/..",
    ".//.", "..//*", "/", "//*", "/descendant::*[2]", "//*[2]", "descendant::node()[2]"]);

  // A shadow tree, whose root is "/" for its nodes, as Blink's
  // HighestAncestorOrSelf() gives it, and no context node itself.
  record["shadow trees"] = (() => {
    const holder = document.createElement("div");
    holder.id = "holder";
    holder.innerHTML = "<span id=s>light</span>";
    document.body.append(holder);
    const root = holder.attachShadow({ mode: "open" });
    root.innerHTML = "<p id=x><span id=s>shadow</span><slot></slot></p>";
    const span = root.getElementById("s");
    const detached = document.createElement("div").attachShadow({ mode: "closed" });
    detached.innerHTML = "<i id=q>d</i>";
    const results = [
      ["/", evaluate(document, "/", span)],
      ["/*", evaluate(document, "/*", span)],
      ["//*", evaluate(document, "//*", span)],
      ["ancestor::node()", evaluate(document, "ancestor::node()", span)],
      ["following::*", evaluate(document, "following::*", span)],
      ["the root", evaluate(document, ".", root)],
      [".//span from the host", evaluate(document, ".//span", holder)],
      ["* from the host", evaluate(document, "*", holder)],
      ["string(/)", evaluate(document, "/", span, XPathResult.STRING_TYPE)],
      ["/ in a detached tree", evaluate(document, "/", detached.firstChild)],
      ["//* in a detached tree", evaluate(document, "//*", detached.firstChild)],
      ["/ | .. from an attribute", evaluate(document, "/ | ..", span.getAttributeNode("id"))],
    ];
    holder.remove();
    return results;
  })();

  // Predicates, by position, by value and in sequence.
  record.predicates = table(tree, tree, [
    "//*[1]", "//*[2]", "(//*)[2]", "//*[0]", "//*[1.5]", "//*[-1]", "//*[@x]", "//*[@x][@y]", "//*[@x=1]",
    "//*[@y=1]", "//a/*[1]", "//a/*[2]", "//a/*[3]", "//*[*]", "//*[not-a-name]", "//*[*[*]]", "//*[@id][2]",
    "//*[@id='a' or @id='e']", "//*[@id='a' and @x]", "//*[true]", "(//a | //e)[2]", "(//e | //a)[1]",
    "//a/*[@id='d'][1]", "//*[c][1]", "//*[.//c]",
  ]);

  // Operators and the conversions they make.
  const values = (expressions) =>
    expressions.map((expression) => [expression, evaluate(tree, expression, tree, XPathResult.ANY_TYPE)]);
  record.operators = values([
    "1 + 2", "1 - 2", "2 * 3", "7 div 2", "7 mod 2", "-7 mod 2", "7 mod -2", "5.5 mod 2", "1 div 0", "-1 div 0",
    "0 div 0", "-0", "- -1", "--1", "-(1)", "1 - - 1", "2*3*4", "10 div 2 div 5", "1 + 2 * 3", "(1 + 2) * 3",
    "1 = 1", "1 != 1", "1 < 2", "2 <= 2", "3 > 2", "3 >= 4", "'a' = 'a'", "'a' = 'b'", "'1' = 1", "'1.0' = 1",
    "'a' < 'b'", "'2' < '10'", "true = 1", "1 = true", "'' = false", "0 = false", "'0' = true", "1 and 0",
    "1 or 0", "0 or 0", "'' or 'x'", "1 = 1 = 1", "1 < 2 < 3", "3 > 2 > 1", "//a = //a", "//a = 'missing'",
    "//*[@x] = 1", "//@x = 1", "//@x = '1'", "//@x < //@y", "//@y > //@x", "//nothing = //nothing",
    "//nothing != //nothing", "//a != 'x'", "//@* = 2", "//@* != 2", "//nothing = false", "//a = true",
    "//a | //e", "//e | //a", "//a | //a", "//@x | //a", "//a/@* | //a", "$x", "$x = ''", "1 + $x",
  ]);
  const as_type = (expressions, type) =>
    expressions.map((expression) => [expression, evaluate(tree, expression, tree, type)]);
  record["as numbers"] = as_type([
    "'12'", "' 12 '", "'\t12\n'", "'1 2'", "'-'", "''", "'.5'", "'5.'", "'1.2.3'", "'1e3'", "'+1'", "'--1'",
    "'-1'", "' 12'", "'0x10'", "'Infinity'", "true", "false", "//a", "//e", "//@x", "//nothing",
    "'-0'", "'00012.50'", "'1.'", "'.'", "'1 '", "' -1.5 '", "'\u200312\u2003'", "'\u300012'",
    "'\u2028 12 \u2029'", "'\u008512'", "'\ufeff12'", "'1\u20032'",
  ], XPathResult.NUMBER_TYPE);
  record["as strings"] = as_type([
    "1", "-1", "0.1 + 0.2", "1 div 3", "2 div 3", "100000", "999999", "1000000", "1234567", "123456789",
    "0.0001", "0.00001", "0.0000001", "1.5", "-0.5", "1 div 0", "-1 div 0", "0 div 0", "-0", "0 * -1",
    "123.456", "12345.678", "0.1", "true", "1 = 2", "//b", "//a", "//nothing", "//@y", "/", "'x'",
  ], XPathResult.STRING_TYPE);
  record["as booleans"] = as_type([
    "1", "0", "-0", "0 div 0", "'a'", "''", "' '", "'false'", "//a", "//nothing", "//@x",
  ], XPathResult.BOOLEAN_TYPE);

  // Every result type of a node-set, and of the other values.
  const types = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 65535];
  record["result types"] = ["//e | //a | //b", "//b | //a", "//nothing", "1", "'s'", "1 = 1"].map(
    (expression) => [expression, types.map((type) => [type, evaluate(tree, expression, tree, type)])]
  );
  record["the wrong getter"] = (() => {
    const result = tree.evaluate("//a", tree, null, XPathResult.UNORDERED_NODE_ITERATOR_TYPE, null);
    const number = tree.evaluate("1", tree, null, XPathResult.NUMBER_TYPE, null);
    const snapshot = tree.evaluate("//*", tree, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);
    return [
      outcome(() => result.numberValue), outcome(() => result.stringValue), outcome(() => result.booleanValue),
      outcome(() => result.singleNodeValue), outcome(() => result.snapshotLength),
      outcome(() => result.snapshotItem(0)), outcome(() => number.iterateNext()),
      outcome(() => number.invalidIteratorState), outcome(() => snapshot.snapshotItem(99)),
      outcome(() => describe(snapshot.snapshotItem(-1))), outcome(() => describe(snapshot.snapshotItem(4294967296 + 1))),
      outcome(() => snapshot.iterateNext()), outcome(() => snapshot.invalidIteratorState),
      Object.keys(XPathResult).length, XPathResult.FIRST_ORDERED_NODE_TYPE, XPathResult.prototype.ANY_TYPE,
    ];
  })();

  // An iterator that a change to its document's tree invalidates.
  record.iterators = (() => {
    const doc = new DOMParser().parseFromString(`<r><a id="a">t</a><b id="b"/></r>`, "application/xml");
    const other = new DOMParser().parseFromString(`<o/>`, "application/xml");
    // A Text node with a parent outside the document's tree, made before the
    // iterators.
    const held = doc.createElement("h");
    held.append("ab");
    const changes = {
      "nothing": () => {},
      "an appended child": () => doc.documentElement.append(doc.createElement("c")),
      "a removed child": () => doc.getElementById("b").remove(),
      "a set attribute": () => doc.getElementById("a").setAttribute("z", "1"),
      "the same attribute value": () => doc.getElementById("a").setAttribute("id", "a"),
      "a removed attribute": () => doc.getElementById("a").removeAttribute("id"),
      "text data": () => { doc.getElementById("a").firstChild.data = "u"; },
      "appended text data": () => doc.getElementById("a").firstChild.appendData("u"),
      "the same text data": () => { doc.getElementById("a").firstChild.data = doc.getElementById("a").firstChild.data; },
      "a detached element of the document": () => doc.createElement("x").append(doc.createElement("y")),
      "another document": () => other.documentElement.append(other.createElement("p")),
      "the page's document": () => document.body.append(document.createElement("i")),
      "normalize with nothing to do": () => doc.normalize(),
      "an attribute node's value": () => { doc.getElementById("a").getAttributeNode("id").value = "a2"; },
      "a reading of the tree": () => doc.getElementsByTagName("*").length,
      "a shallow clone with attributes": () => doc.getElementById("a").cloneNode(false),
      "a shallow clone without attributes": () => doc.createElement("q").cloneNode(false),
      "a deep clone": () => doc.getElementById("a").cloneNode(true),
      "a split text with a parent": () => doc.getElementById("a").firstChild.splitText(0),
      "a parentless deleteData()": () => doc.createTextNode("ab").deleteData(0, 1),
      "a parentless split text": () => doc.createTextNode("ab").splitText(1),
      "a parentless split CDATA section": () => doc.createCDATASection("ab").splitText(1),
      "a split text in a detached element": () => held.lastChild.splitText(1),
    };
    return Object.entries(changes).map(([name, change]) => {
      const fresh = new DOMParser().parseFromString(`<r><a id="a">t</a><b id="b"/></r>`, "application/xml");
      doc.replaceChild(doc.adoptNode(fresh.documentElement), doc.documentElement);
      const iterator = doc.evaluate("//*", doc, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);
      const snapshot = doc.evaluate("//*", doc, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);
      const first = describe(iterator.iterateNext());
      change();
      return [name, first, iterator.invalidIteratorState, outcome(() => describe(iterator.iterateNext())),
        snapshot.snapshotLength, snapshot.invalidIteratorState];
    });
  })();

  // What else a split of a node with no parent does, which leaves the
  // iterators valid: the observers hear of it, and the live ranges past the
  // offset move back to it.
  record["parentless split"] = (() => {
    const xml_doc = new DOMParser().parseFromString("<r/>", "application/xml");
    return [document.createTextNode("abcdef"), xml_doc.createCDATASection("abcdef")].map((node) => {
      const doc = node.ownerDocument;
      const observer = new MutationObserver(() => {});
      observer.observe(node, { characterData: true, characterDataOldValue: true });
      const ranges = [[0, 1], [1, 4], [5, 6], [2, 2]].map(([start, end]) => {
        const range = doc.createRange();
        range.setStart(node, start);
        range.setEnd(node, end);
        return range;
      });
      const next = node.splitText(2);
      const records = observer.takeRecords().map((r) => [r.type, r.oldValue, describe(r.target)]);
      observer.disconnect();
      return [describe(node), describe(next), next.parentNode, next.ownerDocument === doc, records,
        ranges.map((range) => [describe(range.startContainer), range.startOffset, range.endOffset])];
    });
  })();

  // An iterator that an attribute's change hook makes, such as a popover's
  // beforetoggle listener, which Blink's version counts after.
  record["attribute hooks"] = (() => {
    const holder = document.createElement("div");
    holder.innerHTML = "<div id=pop popover=auto>p</div>";
    document.body.append(holder);
    const pop = holder.firstChild;
    pop.showPopover();
    let iterator = null;
    pop.addEventListener("beforetoggle", () => {
      iterator = document.evaluate("//*", document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);
    });
    pop.setAttribute("popover", "manual");
    const state = iterator ? iterator.invalidIteratorState : "no event";
    holder.remove();
    return [state, pop.matches(":popover-open")];
  })();

  // An SVG property's change, which reaches its attribute only when it is
  // read, invalidates no iterator, as Blink's lazy synchronization of it.
  record["svg properties"] = (() => {
    const holder = document.createElement("div");
    holder.innerHTML = "<svg><rect width=10 height=5 /></svg>";
    document.body.append(holder);
    const rect = holder.querySelector("rect");
    const start = () => document.evaluate("//*", document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);
    const record = [];
    let iterator = start();
    rect.width.baseVal.value = 20;
    record.push(iterator.invalidIteratorState);
    iterator = start();
    record.push(rect.getAttribute("width"), iterator.invalidIteratorState);
    iterator = start();
    rect.height.baseVal.newValueSpecifiedUnits(SVGLength.SVG_LENGTHTYPE_NUMBER, 7);
    record.push(iterator.invalidIteratorState);
    iterator = start();
    rect.setAttribute("width", "30");
    record.push(iterator.invalidIteratorState);
    holder.remove();
    return record;
  })();

  // Errors and their messages.
  const errors = (doc, context, expressions) =>
    expressions.map((expression) => [expression, evaluate(doc, expression, context, XPathResult.ANY_TYPE)]);
  record.errors = errors(tree, tree, [
    "", " ", "/ /", "//", "a/", "a//", "@", "a::b", "child::", "child", "::a", "a[", "a[]", "a]", "(1", "1)",
    "()", "'unterminated", "\"x'", "!", "!a", "1 +", "+ 1", "1 = = 1", "1 ! = 1", "a b", "a | ", "| a", "$", "$1",
    "$a:b", "$a:", "$ a", "1.2.3", "..1", ".5.5", "@@a", "a/@", "child::@a", "node", "node(", "node(1)",
    "text('x')", "comment('x')", "processing-instruction(1)", "processing-instruction('a', 'b')", "a:b", "a:*",
    "@a:b", "a : b", "a: b", "a :b", "x:y/z", "foo(", "foo()", "'a'/b", "'a'[1]", "1/a",
    "(1)[1]", "$x/a", "//*[1]/'a'", "* * *", "div div div", "and and and", "mod", "or", "and", "*", "a*", "a * b",
    "2*3", "-a", "a-b", "a - b", "-'x'", "1--1", "child :: a", "child ::a", "child:: a", "descendant-or-self::*",
    "following-sibling ::*", "self ::node()", "namespace::*", "ancestor-or-self::a/..", "é", "//él",
    "à", "̀a", "_a", "a.b", "a-", ".a", "-1", "--1", "1", "1.", ".1", "a.", "a..", "a　b",
    "a b", "a\tb", "a\nb", "a\rb", "a\fb", "a<b", "a<=b", "a>b", "a>=b", "a=b", "a!=b", "a!b",
  ]);
  record["context nodes"] = (() => {
    const fragment = tree.createDocumentFragment();
    fragment.append(tree.createElement("x"));
    const doctype = html.doctype;
    const comment = tree.createComment("k");
    const pi = tree.createProcessingInstruction("t", "d");
    const cdata = tree.createCDATASection("c");
    const attr = tree.createAttribute("lone");
    return [
      ["fragment", outcome(() => read(tree.evaluate("*", fragment, null, 0, null)))],
      ["fragment, through createExpression", outcome(() => read(tree.createExpression("*").evaluate(fragment)))],
      ["fragment, with a bad expression", outcome(() => read(tree.evaluate("((", fragment, null, 0, null)))],
      ["doctype", outcome(() => read(html.evaluate(".", doctype, null, 0, null)))],
      ["comment", outcome(() => read(tree.evaluate("self::comment() | ..", comment, null, 7, null)))],
      ["processing instruction", outcome(() => read(tree.evaluate("self::node()", pi, null, 7, null)))],
      ["cdata", outcome(() => read(tree.evaluate("self::text()", cdata, null, 7, null)))],
      ["lone attribute", outcome(() => read(tree.evaluate("/ | .. | self::node()", attr, null, 7, null)))],
      ["null", outcome(() => read(tree.evaluate("*", null, null, 0, null)))],
      ["undefined", outcome(() => read(tree.evaluate("*", undefined, null, 0, null)))],
      ["a window", outcome(() => read(tree.evaluate("*", window, null, 0, null)))],
      ["no context", outcome(() => read(tree.evaluate("*")))],
      ["a node of another document", outcome(() => read(html.evaluate("*", tree.documentElement, null, 7, null)))],
      ["inResult 5", outcome(() => read(tree.evaluate("*", tree, null, 0, 5)))],
      ["inResult a string", outcome(() => read(tree.evaluate("*", tree, null, 0, "x")))],
      ["inResult an old result", outcome(() => read(tree.evaluate("//b", tree, null, 7,
        tree.evaluate("//a", tree, null, 7, null))))],
      ["inResult undefined", outcome(() => read(tree.evaluate("*", tree, null, 0, undefined)))],
      ["type -1", outcome(() => read(tree.evaluate("1", tree, null, -1, null)))],
      ["type 65537", outcome(() => read(tree.evaluate("1", tree, null, 65537, null)))],
      ["type 'x'", outcome(() => read(tree.evaluate("1", tree, null, "x", null)))],
      ["a resolver that is a number", outcome(() => read(tree.evaluate("*", tree, 1, 0, null)))],
      ["a resolver that is a string", outcome(() => read(tree.evaluate("*", tree, "x", 0, null)))],
      ["an expression that is null", outcome(() => read(tree.evaluate(null, tree, null, 7, null)))],
      ["an expression that is a number", outcome(() => read(tree.evaluate(1, tree, null, 0, null)))],
    ];
  })();

  // The namespace resolver.
  record.resolvers = (() => {
    const calls = [];
    function logging(prefix) {
      calls.push([prefix, arguments.length]);
      return resolve(prefix);
    }
    const cases = [
      ["a function", "//a:item", resolve],
      ["an object", "//a:item", { lookupNamespaceURI: resolve }],
      ["an object whose this is it", "//a:item", { uri: "urn:a", lookupNamespaceURI(p) { return p === "a" ? this.uri : null; } }],
      ["a function with a lookupNamespaceURI", "//a:item", Object.assign(() => "urn:b", { lookupNamespaceURI: () => "urn:a" })],
      ["an object without one", "//a:item", {}],
      ["an object whose member is not callable", "//a:item", { lookupNamespaceURI: "urn:a" }],
      ["a node", "//a:item", xml.documentElement],
      ["a node of no such prefix", "//q:item", xml.documentElement],
      ["createNSResolver's node", "//b:*", xml.createNSResolver(xml.documentElement)],
      ["null", "//a:item", null],
      ["undefined", "//a:item", undefined],
      ["one that gives null", "//a:item", () => null],
      ["one that gives undefined", "//a:item", () => undefined],
      ["one that gives the empty string", "//a:item", () => ""],
      ["one that gives a number", "//a:item", () => 7],
      ["one that gives an object", "//a:item", () => ({ toString: () => "urn:a" })],
      ["one that gives a symbol", "//a:item", () => Symbol("s")],
      ["one that throws", "//a:item", () => { throw new Error("boom"); }],
      ["one that throws a string", "//a:item", () => { throw "plain"; }],
      ["one whose toString throws", "//a:item", () => ({ toString() { throw new Error("str"); } })],
      ["a getter that throws", "//a:item", { get lookupNamespaceURI() { throw new Error("getter"); } }],
      ["a resolver for a name without a prefix", "//item", () => { throw new Error("never"); }],
      ["a resolver for a syntax error after a prefix", "//a:item[", resolve],
      ["a resolver for a syntax error inside predicates", "//a:item[b:x)", resolve],
      ["a prefix in a predicate first", "//a:item[b:x]", logging],
      ["a prefix that fails before a syntax error", "//q:item )", logging],
      ["a variable's prefix", "$a:b", logging],
      ["a prefix and a star", "//a:*", logging],
      ["the same prefix twice", "//a:item | //a:item", logging],
      ["a prefix of an attribute", "//@a:n", logging],
      ["a prefix of an axis step", "child::a:item | descendant::b:x", logging],
    ];
    const results = cases.map(([name, expression, resolver]) => {
      calls.length = 0;
      reported.length = 0;
      const result = evaluate(xml, expression, xml, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, resolver);
      return [name, result, [...calls], [...reported]];
    });
    calls.length = 0;
    const expression = outcome(() => xml.createExpression("//a:item | //b:x", logging));
    results.push(["createExpression", calls.slice(), outcome(() => read(expression.evaluate(xml, 7)))]);
    calls.length = 0;
    results.push(["createExpression without a resolver", outcome(() => xml.createExpression("//a:item"))]);
    return results;
  })();

  // The interfaces themselves.
  record.interfaces = (() => {
    const evaluator = new XPathEvaluator();
    const expression = evaluator.createExpression("//*[@id]");
    const node = tree.getElementById("a");
    return [
      outcome(() => read(evaluator.evaluate("//b", tree, null, 7, null))),
      outcome(() => read(expression.evaluate(tree, 7))),
      outcome(() => read(expression.evaluate(html, 6))),
      outcome(() => read(expression.evaluate(tree))),
      outcome(() => read(expression.evaluate(node, XPathResult.FIRST_ORDERED_NODE_TYPE))),
      outcome(() => expression.evaluate()),
      outcome(() => expression.evaluate(null)),
      outcome(() => read(evaluator.evaluate("1"))),
      outcome(() => evaluator.createNSResolver(node) === node),
      outcome(() => document.createNSResolver(node) === node),
      outcome(() => document.createNSResolver(null)),
      outcome(() => document.createNSResolver()),
      outcome(() => evaluator.createExpression("((")),
      outcome(() => evaluator.createExpression()),
      outcome(() => evaluator.createExpression(undefined) instanceof XPathExpression),
      outcome(() => read(evaluator.createExpression(undefined).evaluate(tree, 7))),
      outcome(() => document.createExpression("a") instanceof XPathExpression),
      outcome(() => tree.evaluate("//a", tree) instanceof XPathResult),
      outcome(() => new XPathResult()),
      outcome(() => new XPathExpression()),
      outcome(() => XPathEvaluator.length),
      outcome(() => [document.evaluate.length, document.createExpression.length, evaluator.evaluate.length,
        expression.evaluate.length, document.createNSResolver.length]),
      outcome(() => tree.evaluate("//a", tree) !== tree.evaluate("//a", tree)),
      outcome(() => {
        const result = tree.evaluate("//a", tree, null, 7, null);
        return result.snapshotItem(0) === node && result.snapshotItem(0) === result.snapshotItem(0);
      }),
      outcome(() => {
        const attribute = tree.evaluate("//a/@x", tree, null, 9, null).singleNodeValue;
        return attribute === node.getAttributeNode("x");
      }),
      outcome(() => XPathEvaluator.prototype.evaluate.call(document, "1", document)),
    ];
  })();

  // XPath's function library.
  const lang = new DOMParser().parseFromString(
    `<r xml:lang="en-US" id="lr"><a id="la"><b id="lb" xml:lang="FR"/><c id="lc" xml:lang=""/></a>
<d id="dup">1</d><d id="dup">2</d><n id="n1">3</n><n id="n2">x</n><n id="n3"> 4.5 </n><?target data ?></r>`,
    "application/xml"
  );
  const lang_values = (context, expressions) =>
    expressions.map((expression) => [expression, evaluate(lang, expression, context, XPathResult.ANY_TYPE)]);
  record.functions = lang_values(lang, [
    "count(//*)", "count(//n)", "count(1)", "count()", "count(//n, //d)", "last()", "position()", "(//n)[last()]",
    "(//n)[position() = 2]", "//n[last() - 1]", "id('la')", "id('la lb  lc\tla')", "id('dup')", "id(//n)",
    "id('missing')", "id(1)", "id(true())", "id('lc la missing lb')", "id('missing n3 la')",
    "count(//*[id('lb')])", "//*[id(@id)]", "local-name()", "local-name(//a)", "local-name(//@xml:lang)",
    "local-name(//processing-instruction())", "local-name(//text())", "local-name(1)", "local-name(//nothing)",
    "namespace-uri(//@xml:lang)", "namespace-uri(//a)", "name(//@xml:lang)", "name(//a)", "name('a')", "name(1, 2)",
    "string()", "string(//n)", "string(3.0)", "string(1 div 0)", "string(true())", "concat('a', 'b')",
    "concat('a', 1, true(), //n)", "concat('a')", "starts-with('abc', 'ab')", "starts-with('abc', '')",
    "starts-with('', '')", "starts-with('abc', 'c')", "contains('abc', 'b')", "contains('abc', '')",
    "contains('', 'a')", "substring-before('a/b/c', '/')", "substring-before('abc', '')",
    "substring-before('abc', 'x')", "substring-after('a/b/c', '/')", "substring-after('abc', '')",
    "substring-after('abc', 'x')", "substring('12345', 2, 3)", "substring('12345', 2)", "substring('12345', 1.5, 2.6)",
    "substring('12345', 0, 3)", "substring('12345', 0 div 0, 3)", "substring('12345', 1, 0 div 0)",
    "substring('12345', -42, 1 div 0)", "substring('12345', -1 div 0, 1 div 0)", "substring('12345', -0.5, 2)",
    "substring('12345', 6)", "substring('12345')", "substring('12345', 1, 2, 3)", "string-length('abc')",
    "string-length()", "string-length('\ud83d\ude00')", "normalize-space('  a \t b\n c  ')",
    "normalize-space('a\u2003b')", "normalize-space()", "translate('bar', 'abc', 'ABC')",
    "translate('--aaa--', 'abc-', 'ABC')", "translate('aab', 'aa', 'xy')", "translate('a', 'a')", "boolean(0)",
    "boolean('')", "boolean(//a)", "boolean(//nothing)", "not(1)", "not(//nothing)", "true()", "false()", "true(1)",
    "number('12')", "number()", "number(//n)", "number(true())", "number('x')", "sum(//n)", "sum(//d)", "sum(1)",
    "sum(//nothing)", "floor(1.5)", "floor(-1.5)", "floor(-0.5)", "ceiling(1.5)", "ceiling(-1.5)",
    "ceiling(-0.5)", "round(1.5)", "round(2.5)", "round(-1.5)", "round(-0.5)", "round(-0.2)", "round(0.5)",
    "round(0 div 0)", "round(1 div 0)", "round(-0)", "unknown()", "Count(//*)", "count (//*)", "count(//*",
  ]);
  record["functions in context"] = [lang.getElementById("lb"), lang.getElementById("lc"),
    lang.getElementById("la"), lang.getElementById("lb").getAttributeNode("xml:lang"),
    lang.getElementById("n1").firstChild].map((context) => [describe(context), lang_values(context, [
      "lang('en')", "lang('EN')", "lang('en-us')", "lang('fr')", "lang('')", "lang('e')", "local-name()", "name()",
      "string()", "number()", "string-length()", "normalize-space()", "count(ancestor::*)",
    ])]);
  record["functions in HTML"] = table(html, html, [
    "id('d1')", "id('d1 s1 nope')", "count(//DIV)", "local-name(//DIV)", "name(//svg)", "name(//@viewBox)",
    "namespace-uri(//body)", "namespace-uri(//svg)", "namespace-uri(//foo)", "local-name(//x:thing)",
    "name(//*[@id='xns'])", "lang('en')", "//div[lang('en')]", "//p[starts-with(@id, 'p')]",
    "//*[contains(@class, 'a')]", "//span[position() > 1]", "//span[last()]", "(//span | //p)[last()]",
    "//td[number(.) = 2]", "//*[local-name() = 'circle']", "//*[name() = 'DIV']",
  ]);
  record["id in shadow trees"] = (() => {
    const holder = document.createElement("div");
    holder.innerHTML = "<span id=s>light</span><b id=lightonly>l</b>";
    document.body.append(holder);
    const root = holder.attachShadow({ mode: "open" });
    root.innerHTML = "<p id=x><span id=s>shadow</span><span id=s>second</span></p>";
    const span = root.getElementById("s");
    const detached = document.createElement("div").attachShadow({ mode: "closed" });
    detached.innerHTML = "<i id=q>d</i><i id=q>e</i>";
    const results = [
      ["id('s') in the shadow tree", evaluate(document, "id('s')", span)],
      ["id('s x lightonly') in the shadow tree", evaluate(document, "id('s x lightonly')", span)],
      ["string(id('s')) in the shadow tree", evaluate(document, "string(id('s'))", span, XPathResult.STRING_TYPE)],
      ["id('s') from the document", evaluate(document, "id('s')", document)],
      ["id('x') from the document", evaluate(document, "id('x')", document)],
      ["id('q') in a detached shadow tree", evaluate(document, "id('q')", detached.firstChild)],
      ["id('s') from an attribute in the shadow tree", evaluate(document, "id('s')", span.getAttributeNode("id"))],
      ["string(id('s')) from an attribute in the shadow tree",
        evaluate(document, "string(id('s'))", span.getAttributeNode("id"), XPathResult.STRING_TYPE)],
      ["string(id('s')) from the document", evaluate(document, "string(id('s'))", document, XPathResult.STRING_TYPE)],
      ["count(//*[id('s')]) in the shadow tree",
        evaluate(document, "count(//*[id('s')])", span, XPathResult.NUMBER_TYPE)],
      ["count(//*[id('lightonly')]) in the shadow tree",
        evaluate(document, "count(//*[id('lightonly')])", span, XPathResult.NUMBER_TYPE)],
    ];
    holder.remove();
    return results;
  })();

  record["id from a detached tree"] = (() => {
    const holder = html.createElement("div");
    holder.innerHTML = "<p id=d1>detached</p>";
    const p = holder.firstChild;
    return [
      evaluate(html, "id('d1')", p, XPathResult.UNORDERED_NODE_ITERATOR_TYPE),
      evaluate(html, "count(id('d1') | .)", p, XPathResult.NUMBER_TYPE),
      evaluate(html, "string(id('d1'))", p, XPathResult.STRING_TYPE),
    ];
  })();

  // id() from an attribute that left its element, which keeps the tree scope
  // its element had then, as Blink's Attr does, until it joins another
  // element or adoptNode() moves it into the document's.
  record["id from a detached attribute"] = (() => {
    const holder = document.createElement("div");
    holder.innerHTML = "<b id=twin>light</b>";
    document.body.append(holder);
    const root = holder.attachShadow({ mode: "open" });
    root.innerHTML = "<p id=twin data-a data-b data-c data-d data-e data-f data-g>shadow</p>";
    const p = root.firstChild;
    const unhosted = document.createElement("div").attachShadow({ mode: "open" });
    unhosted.innerHTML = "<i id=twin data-a>unhosted</i>";
    const other = document.implementation.createHTMLDocument("");
    other.body.innerHTML = "<u id=twin>other</u>";
    const removed = (element, name) => element.removeAttributeNode(element.getAttributeNode(name));
    const contexts = {
      "an attribute in the shadow tree": () => p.getAttributeNode("id"),
      "removeAttributeNode() in the shadow tree": () => removed(p, "data-a"),
      "removeAttribute() in the shadow tree": () => {
        const attr = p.getAttributeNode("data-b");
        p.removeAttribute("data-b");
        return attr;
      },
      "a replaced attribute in the shadow tree": () => {
        const attr = p.getAttributeNode("data-c");
        p.setAttributeNode(document.createAttribute("data-c"));
        return attr;
      },
      "removeAttributeNode() in an unhosted shadow tree": () => removed(unhosted.firstChild, "data-a"),
      "an element that left the shadow tree first": () => {
        const q = document.createElement("q");
        q.setAttribute("data-a", "");
        root.append(q);
        const attr = q.getAttributeNode("data-a");
        q.remove();
        return q.removeAttributeNode(attr);
      },
      "an element that moved into the shadow tree": () => {
        const q = document.createElement("q");
        q.setAttribute("data-a", "");
        const attr = q.getAttributeNode("data-a");
        root.append(q);
        q.removeAttributeNode(attr);
        q.remove();
        return attr;
      },
      "adoptNode() into the same document": () => document.adoptNode(removed(p, "data-d")),
      "adoptNode() into another document": () => other.adoptNode(removed(p, "data-e")),
      "setAttributeNode() on a light element": () => {
        const attr = removed(p, "data-f");
        holder.firstChild.setAttributeNode(attr);
        return attr;
      },
      "a clone": () => removed(p, "data-g").cloneNode(),
      "createAttribute()": () => document.createAttribute("data-z"),
    };
    const results = Object.entries(contexts).map(([name, context]) => {
      const attr = context();
      return [name, describe(attr), evaluate(document, "id('twin')", attr),
        evaluate(document, "string(id('twin'))", attr, XPathResult.STRING_TYPE)];
    });
    holder.remove();
    return results;
  })();

  // A node that a change hook of setAttributeNode() gives to a second element
  // too, which Blink's does not check again, and that both let go.
  record["an attribute given to two elements"] = (() => {
    const holder = document.createElement("div");
    document.body.append(holder);
    const root = holder.attachShadow({ mode: "open" });
    root.innerHTML = "<div id=pop popover=auto>p</div>";
    const pop = root.firstChild;
    const light = document.createElement("b");
    pop.showPopover();
    const attr = document.createAttribute("popover");
    attr.value = "manual";
    pop.addEventListener("beforetoggle", () => light.setAttributeNode(attr), { once: true });
    const steps = [outcome(() => describe(pop.setAttributeNode(attr))), describe(attr),
      pop.getAttribute("popover"), light.getAttribute("popover")];
    light.removeAttribute("popover");
    steps.push(describe(attr), light.hasAttribute("popover"));
    pop.removeAttribute("popover");
    steps.push(describe(attr), pop.hasAttribute("popover"), evaluate(document, "id('pop')", attr));
    holder.remove();
    return steps;
  })();

  // Such an attribute's document is its tree scope's, which moves with the
  // host, and an iterator from it watches that document.
  record["id from a detached attribute whose host moved"] = (() => {
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "open" });
    root.innerHTML = "<p id=twin data-a>moved</p>";
    const p = root.firstChild;
    const attr = p.removeAttributeNode(p.getAttributeNode("data-a"));
    const other = document.implementation.createHTMLDocument("");
    other.adoptNode(host);
    const moved = [attr.ownerDocument === other, attr.ownerDocument === document];
    const iterator = document.evaluate("id('twin')", attr, null, XPathResult.UNORDERED_NODE_ITERATOR_TYPE, null);
    const first = describe(iterator.iterateNext());
    p.setAttribute("data-b", "");
    const string = evaluate(document, "string(id('twin'))", attr, XPathResult.STRING_TYPE);
    document.adoptNode(host);
    return [moved, first, iterator.invalidIteratorState, string, attr.ownerDocument === document];
  })();

  // Deep expressions, which Blink's parser takes on a stack of any depth.
  record.depth = [
    outcome(() => read(tree.evaluate(`${"(".repeat(3000)}1${")".repeat(3000)}`, tree, null, 0, null))),
    outcome(() => read(tree.evaluate(`${"-".repeat(1001)}1`, tree, null, 0, null))),
    outcome(() => read(tree.evaluate(`//a${"[1]".repeat(500)}`, tree, null, 7, null))),
    outcome(() => read(tree.evaluate(Array(300).fill("//b").join(" | "), tree, null, 7, null))),
    outcome(() => read(tree.evaluate(`${"(".repeat(3000)}1`, tree, null, 0, null))),
  ];

  return JSON.stringify(record);
})();
