// What innerText and outerText give and do beyond the web-platform-tests, which
// tests/test_page_inner_text.py runs in the Page program and compares with what
// Chrome 157 gave for the same script, in tests/data/inner_text_cases.json: the
// records that an observer gets of both setters, where ranges end up, when
// custom elements hear of it, the errors, what a script's text runs, and the
// text of what is hidden, masked, in a select, positioned or in the top layer.
// Its value is the record as JSON, what each case gave by name.

(() => {
  const cases = {};
  const run = (name, f) => {
    const host = document.createElement("div");
    document.body.append(host);
    try {
      cases[name] = f(host);
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    host.remove();
  };
  const show = (node) => {
    if (!node) return null;
    if (node.nodeType === Node.TEXT_NODE) return JSON.stringify(node.data);
    if (node.nodeType === Node.CDATA_SECTION_NODE) return `cdata ${node.data}`;
    if (node.nodeType === Node.COMMENT_NODE) return `comment ${node.data}`;
    return node.id ? `${node.nodeName}#${node.id}` : node.nodeName;
  };
  const children = (node) => [...node.childNodes].map(show).join(" ");
  const observing = (root, f) => {
    const observer = new MutationObserver(() => {});
    observer.observe(root, {childList: true, characterData: true, characterDataOldValue: true, subtree: true});
    f();
    return observer.takeRecords().map((record) => record.type === "childList"
      ? {
        target: show(record.target),
        removed: [...record.removedNodes].map(show).join(" "),
        added: [...record.addedNodes].map(show).join(" "),
        between: [show(record.previousSibling), show(record.nextSibling)],
      }
      : {target: show(record.target), was: record.oldValue});
  };

  // The setter of innerText.
  const markups = {
    "nothing": "",
    "a text": "old",
    "the same text": "new",
    "an element": "<b id=b>old</b>",
    "several nodes": "one<b id=b>two</b><!--three-->four",
  };
  const texts = {
    "nothing": "",
    "null": null,
    "one line": "new",
    "two lines": "one\ntwo",
    "a line break": "\n",
    "every line break": "\r\none\rtwo\n\n\rthree\r",
  };
  for (const [from, markup] of Object.entries(markups)) {
    for (const [to, text] of Object.entries(texts)) {
      run(`innerText from ${from} to ${to}`, (host) => {
        host.innerHTML = markup;
        const first = host.firstChild;
        const records = observing(host, () => { host.innerText = text; });
        return {children: children(host), kept: first !== null && host.firstChild === first, records};
      });
    }
  }
  run("innerText of a template", (host) => {
    const template = document.createElement("template");
    template.innerHTML = "<i>content</i>";
    host.append(template);
    template.innerText = "a\nb";
    return [children(template), children(template.content), template.innerText];
  });
  run("innerText of what does not convert", (host) => {
    const results = [];
    for (const value of [undefined, 5, {toString() { return "object"; }}, Symbol("s")]) {
      try {
        host.innerText = value;
        results.push(children(host));
      } catch (e) {
        results.push(`${e.name}: ${e.message}`);
      }
    }
    return results;
  });
  run("innerText in an XML document", () => {
    const xml = new DOMParser().parseFromString(
      "<r xmlns='http://www.w3.org/1999/xhtml'><p>a <b> b</b></p><![CDATA[ c ]]></r>", "application/xhtml+xml");
    const root = xml.documentElement;
    const text = root.innerText;
    root.innerText = "x\ny";
    return [text, new XMLSerializer().serializeToString(root)];
  });

  // The setter of outerText.
  const surroundings = {
    "nothing around": "<b id=t>old</b>",
    "texts around": "before<b id=t>old</b>after",
    "a text before": "before<b id=t>old</b><i id=i></i>",
    "a text after": "<i id=i></i><b id=t>old</b>after",
    "elements around": "<i id=i></i><b id=t>old</b><u id=u></u>",
    "several texts around": null,
  };
  for (const [around, markup] of Object.entries(surroundings)) {
    for (const [to, text] of Object.entries({...texts, "a line break first": "\nnew", "a line break last": "new\n"})) {
      run(`outerText with ${around} to ${to}`, (host) => {
        if (markup === null) {
          host.innerHTML = "<b id=t>old</b>";
          host.prepend("one", "two");
          host.append("three", "four");
        } else {
          host.innerHTML = markup;
        }
        const first = host.firstChild;
        const last = host.lastChild;
        const element = host.querySelector("#t");
        const records = observing(host, () => { element.outerText = text; });
        return {
          children: children(host),
          kept: [host.firstChild === first, host.lastChild === last],
          parent: show(element.parentNode),
          records,
        };
      });
    }
  }
  run("outerText beside a CDATA section", () => {
    const xml = new DOMParser().parseFromString(
      "<r xmlns='http://www.w3.org/1999/xhtml'><![CDATA[one]]><b/><![CDATA[two]]></r>", "application/xhtml+xml");
    const root = xml.documentElement;
    root.querySelector("b").outerText = "new";
    return children(root);
  });
  run("outerText of an element without a parent", () => {
    const results = [];
    for (const text of ["", "one", "one\ntwo"]) {
      try {
        document.createElement("div").outerText = text;
        results.push("no error");
      } catch (e) {
        results.push(`${e.name}: ${e.message}`);
      }
    }
    return results;
  });
  run("outerText of a document's element", () => {
    const results = [];
    for (const text of ["", "one", "one\ntwo", "\n"]) {
      const other = document.implementation.createHTMLDocument("t");
      try {
        other.documentElement.outerText = text;
        results.push("no error");
      } catch (e) {
        results.push(`${e.name}: ${e.message}`);
      }
      results.push(children(other));
    }
    return results;
  });
  run("outerText in a fragment and in a shadow root", (host) => {
    const fragment = document.createDocumentFragment();
    fragment.append("a", document.createElement("b"), "c");
    fragment.querySelector("b").outerText = "b";
    const root = host.attachShadow({mode: "open"});
    root.innerHTML = "a<b></b>c";
    root.querySelector("b").outerText = "\n";
    return [children(fragment), children(root)];
  });

  // Ranges.
  const place = (range) => [show(range.startContainer), range.startOffset, show(range.endContainer), range.endOffset];
  run("ranges and innerText", (host) => {
    host.innerHTML = "<div id=d>one<b id=b>two</b>three</div>";
    const element = host.firstChild;
    const make = (start, startOffset, end, endOffset) => {
      const range = document.createRange();
      range.setStart(start, startOffset);
      range.setEnd(end, endOffset);
      return range;
    };
    const ranges = [
      make(element.firstChild, 1, element.lastChild, 2),
      make(element, 1, element, 3),
      make(element.querySelector("b").firstChild, 1, host, 1),
      make(host, 0, element, 2),
    ];
    element.innerText = "new\ntext";
    return ranges.map(place);
  });
  run("ranges and outerText", (host) => {
    host.innerHTML = "before<b id=t>old</b>after";
    const [before, element, after] = host.childNodes;
    const make = (start, startOffset, end, endOffset) => {
      const range = document.createRange();
      range.setStart(start, startOffset);
      range.setEnd(end, endOffset);
      return range;
    };
    const ranges = [
      make(before, 2, after, 3),
      make(element.firstChild, 1, after, 0),
      make(host, 1, host, 2),
      make(host, 2, host, 3),
      make(after, 5, after, 5),
    ];
    element.outerText = "new";
    return [children(host), ranges.map(place)];
  });

  // Custom elements.
  run("custom element reactions", (host) => {
    const log = [];
    customElements.define("inner-text-case", class extends HTMLElement {
      connectedCallback() { log.push(`${this.id} connected, ${children(host)}`); }
      disconnectedCallback() { log.push(`${this.id} disconnected, ${children(host)}`); }
    });
    const markup = "<inner-text-case id=a></inner-text-case>x<inner-text-case id=b></inner-text-case>";
    host.innerHTML = markup;
    log.push("innerText");
    host.innerText = "one\ntwo";
    log.push("set");
    host.innerHTML = markup;
    log.push("outerText");
    host.firstChild.outerText = "one";
    log.push("set");
    return log;
  });

  // Scripts, where no policy asks for Trusted Types.
  const setHTMLElementInnerText = Object.getOwnPropertyDescriptor(HTMLElement.prototype, "innerText").set;
  const setters = {
    "its own innerText": (script, text) => { script.innerText = text; },
    "HTMLElement's innerText": (script, text) => { setHTMLElementInnerText.call(script, text); },
  };
  for (const [name, set] of Object.entries(setters)) {
    for (const connected of [false, true]) {
      run(`a script's text by ${name}, ${connected ? "connected" : "not connected"}`, (host) => {
        window.innerTextRan = [];
        const script = document.createElement("script");
        if (connected) host.append(script);
        set(script, "innerTextRan.push('one'),\ninnerTextRan.push('two')");
        const before = innerTextRan.length;
        if (!connected) host.append(script);
        set(script, "innerTextRan.push('again')");
        return [before, innerTextRan, children(script), script.text, script.innerText];
      });
    }
  }
  run("a script's innerText by a TrustedScript", (host) => {
    window.innerTextRan = [];
    const policy = trustedTypes.createPolicy("inner-text", {createScript: (s) => s, createHTML: (s) => s});
    const script = document.createElement("script");
    script.innerText = policy.createScript("innerTextRan.push('trusted')");
    host.append(script);
    const div = document.createElement("div");
    div.innerText = policy.createScript("a script");
    div.innerText += policy.createHTML(" and markup");
    return [innerTextRan, div.innerHTML];
  });

  // The text of what is hidden.
  const reading = (name, markup, ids = []) => run(name, (host) => {
    host.innerHTML = markup;
    const read = (element) => [element.innerText, element.outerText === element.innerText];
    return Object.fromEntries([["host", read(host)], ...ids.map((id) => [id, read(host.querySelector(`#${id}`))])]);
  });
  reading("display: none",
    "a<div id=n style='display: none'>b<p id=p>c</p><br><i id=v style='visibility: visible'>d</i>" +
    "<table id=t><tr><td id=c>e<td>f</table><select id=s><option>g</select></div>h", ["n", "p", "v", "t", "c", "s"]);
  reading("display: contents in display: none",
    "a<div id=n style='display: none'>b<div id=c style='display: contents'>c<p id=p>d</p></div>e</div>f",
    ["n", "c", "p"]);
  reading("display: none in display: contents",
    "a<div id=c style='display: contents'>b<p id=p>c</p><i id=n style='display: none'>d" +
    "<b id=b style='display: contents'>e</b></i>f</div>g", ["c", "p", "n", "b"]);
  run("what no slot shows", (host) => {
    host.innerHTML = "<div id=o>a<i id=i>b</i><u id=u slot=none>c<b id=b style='display: contents'>d</b></u></div>e";
    const outer = host.firstChild;
    outer.attachShadow({mode: "open"}).innerHTML = "<slot><p>f</p></slot><slot name=g><p>h</p></slot>";
    const texts = ["#o", "#i", "#u", "#b"].map((id) => host.querySelector(id).innerText);
    return [host.innerText, ...texts];
  });
  const hidden = "content-visibility: hidden";
  reading("content-visibility: hidden", `a<div id=h style="${hidden}">b<p id=p>c</p></div>d`, ["h", "p"]);
  reading("content-visibility: hidden in a line",
    `a<span id=s style="${hidden}">b</span><span id=i style="display: inline-block; ${hidden}">c</span>d`, ["s", "i"]);
  reading("content-visibility: hidden and display",
    `a<div id=n style="display: none; ${hidden}">b<i id=ni>c</i></div>` +
    `<div style="display: none"><div id=d style="${hidden}">e<i id=di>f</i></div></div>` +
    `<div id=c style="display: contents; ${hidden}">g<i id=ci>h</i></div>` +
    `<div style="${hidden}"><div id=hn style="display: none">i</div></div>j`, ["n", "ni", "d", "di", "c", "ci", "hn"]);
  reading("content-visibility: hidden in a table",
    `<table id=t><tr id=r1 style="${hidden}"><td>a<td>b</tr><tr><td id=c style="${hidden}">c<td>d</tr></table>`,
    ["t", "r1", "c"]);
  reading("content-visibility: hidden and visibility",
    `a<div id=h style="${hidden}; visibility: hidden">b<i id=i style="visibility: visible">c</i></div>d`, ["h", "i"]);
  reading("content-visibility: auto", `a<div id=h style="content-visibility: auto">b<i id=i>c</i></div>d`, ["h", "i"]);
  reading("hidden=until-found", "a<div id=h hidden=until-found>b<i id=i>c</i></div>d", ["h", "i"]);
  reading("a closed details",
    "a<details id=d>b<summary id=s>c<i id=i>d</i></summary><p id=p>e<b id=b>f</b></p>" +
    "<summary id=s2>g</summary><u id=u style='display: none'>h</u></details>i", ["d", "s", "i", "p", "b", "s2", "u"]);
  reading("an open details",
    "a<details id=d open>b<summary id=s>c</summary><p id=p>e<b id=b>f</b></p>g</details>i", ["d", "s", "p", "b"]);
  reading("a closed details whose content shows",
    "<style>#d::details-content { content-visibility: visible }</style>a<details id=d><summary>b</summary>c</details>d",
    ["d"]);
  run("a slot in hidden content", (host) => {
    host.innerHTML = "<div id=o>a<i id=i>b</i><u id=u slot=none>c</u></div>";
    const outer = host.firstChild;
    outer.attachShadow({mode: "open"}).innerHTML = `<div style="${hidden}"><slot></slot></div>`;
    return ["#o", "#i", "#u"].map((id) => host.querySelector(id).innerText);
  });
  run("a hidden element that comes to show", (host) => {
    host.innerHTML = `<div id=h style="${hidden}">a <b>b</b></div>`;
    const element = host.firstChild;
    const texts = [element.innerText];
    element.style.contentVisibility = "visible";
    texts.push(element.innerText);
    element.style.contentVisibility = "hidden";
    texts.push(element.innerText, element.firstElementChild.innerText);
    return texts;
  });

  // The text that a style changes, and what no node has.
  for (const security of ["disc", "circle", "square", "none"]) {
    reading(`-webkit-text-security: ${security}`,
      `<p id=p style="-webkit-text-security: ${security}">one  <b>t\u{1F44D}\u{1F3FD}o</b>\n</p>`, ["p"]);
  }
  reading("text-transform",
    "<p id=u style='text-transform: uppercase'>stra\u00dfe <b>\u0149</b></p>" +
    "<p id=c style='text-transform: capitalize'>one t<b>wo</b> <b>thr</b>ee</p>" +
    "<p id=w style='text-transform: full-width'>a b</p>", ["u", "c", "w"]);
  reading("what no node has",
    "<style>.g::before { content: 'before' } .g::after { content: 'after' }</style>" +
    "<div id=g class=g>a</div><ol id=l><li>b<li>c</ol><q id=q>d</q><p id=b><bdi>e</bdi><bdo dir=rtl>f</bdo>" +
    "<span dir=rtl>g</span></p>", ["g", "l", "q", "b"]);
  reading("lines that wrap", "<p id=p style='width: 1px'>one two\u00adthree<wbr>four</p>", ["p"]);
  reading("white space",
    ["normal", "nowrap", "pre", "pre-wrap", "pre-line", "break-spaces"].map((value) =>
      `<p id=${value} style='white-space: ${value}'> a \t b \n c <span> d </span> </p>`).join(""),
    ["normal", "nowrap", "pre", "pre-wrap", "pre-line", "break-spaces"]);
  reading("boxes in flexboxes, grids and floats",
    "<div id=f style='display: flex'>a<span>b</span>c</div><div id=g style='display: inline-grid'><i>d</i><i>e</i></div>" +
    "<div id=o>f<span style='float: left'>g</span>h</div>", ["f", "g", "o"]);
  reading("a table",
    "<table id=t><caption>a</caption><tfoot><tr><td>b</td></tr></tfoot><tr><th>c</th><td>d</td><td></td></tr>" +
    "<tbody></tbody><tr><td>e<br>f</td></tr></table>g", ["t"]);
  reading("parts of a table alone",
    "<div id=c>a<span style='display: table-cell'>b</span><span style='display: table-cell'>c</span>d</div>" +
    "<div id=r><span style='display: table-row'>e</span><span style='display: table-row'>f</span></div>", ["c", "r"]);

  // Selects.
  const options = "<option id=o1>a  <b>b</b>\n</option><optgroup id=g label=G><option id=o2 label=L>c</option>" +
    "<optgroup id=n><option id=o3>d</option></optgroup><div><option id=o4>e</option></div>f</optgroup><hr>" +
    "<option id=o5 style='display: none'>g</option><option id=o6 style='visibility: hidden'>h</option>" +
    "<option id=o7 hidden>i</option>j";
  const ids = ["s", "o1", "g", "o2", "o4", "o5", "o6", "o7"];
  reading("a drop-down select", `x<select id=s>${options}</select>y`, ids);
  reading("a list box", `x<select id=s multiple>${options}</select>y`, ids);
  run("an optgroup in an optgroup", (host) => {
    host.innerHTML = "<select id=s><optgroup id=g><option>a</option></optgroup></select>";
    const inner = document.createElement("optgroup");
    inner.innerHTML = "<option>b</option>";
    host.querySelector("#g").append(inner, new Option("c"));
    return [host.querySelector("#s").innerText, inner.innerText];
  });
  reading("a select that is hidden",
    `<div id=v style='visibility: hidden'>a<select id=s>${options}</select></div>` +
    `<div id=n style='display: none'>b<select id=s2>${options}</select></div>`, ["v", "s", "n", "s2"]);
  reading("options outside a select",
    "x<option id=o>a <b>b</b></option><optgroup id=g><option>c</option>d</optgroup>" +
    "<datalist id=l><option id=lo>e</option></datalist>y", ["o", "g", "l", "lo"]);
  reading("other controls",
    "a<textarea id=t>b</textarea><button id=b>c <i>d</i></button><input id=i value=e><progress id=p>f</progress>" +
    "<meter id=m>g</meter><fieldset id=f><legend>h</legend>i</fieldset><video id=v>j</video>k",
    ["t", "b", "i", "p", "m", "f", "v"]);

  // Documents.
  run("documents without boxes", (host) => {
    const markup = "<style>i { display: none }</style><p>a  <i>b</i><script>c</" + "script></p>d";
    const other = document.implementation.createHTMLDocument("t");
    other.body.innerHTML = markup;
    const element = document.createElement("div");
    element.innerHTML = markup;
    const template = document.createElement("template");
    template.innerHTML = markup;
    return [other.body.innerText, element.innerText, template.content.querySelector("p").innerText];
  });

  // Boxes out of the flow and in the top layer, whose text stays where the
  // element is in the tree.
  reading("positioned boxes",
    "<div id=a>a<span id=s style='position: absolute'>b</span>c<p id=p style='position: fixed'>d</p>e" +
    "<i id=i style='position: sticky; top: 0'>f</i>g</div>" +
    "<div id=v style='position: absolute; visibility: hidden'>h<b style='visibility: visible'>i</b></div>",
    ["a", "s", "p", "i", "v"]);
  const opening = (name, markup, open, close) => run(name, (host) => {
    host.innerHTML = `<style>#m::backdrop { content: "x" }</style>${markup}`;
    const top = host.querySelector("#m");
    const texts = () => [host.querySelector("#o").innerText, top.innerText];
    const before = texts();
    open(top);
    const during = texts();
    close(top);
    return {before, during, after: texts()};
  });
  const around = {
    "": "",
    " in display: none": "display: none",
    " in visibility: hidden": "visibility: hidden",
    " in content-visibility: hidden": "content-visibility: hidden",
  };
  for (const [where, style] of Object.entries(around)) {
    opening(`a modal dialog${where}`,
      `<div id=o>a<div style='${style}'>b<dialog id=m>c<p>d</p></dialog>e</div>f</div>`,
      (dialog) => dialog.showModal(), (dialog) => dialog.close());
    opening(`a popover${where}`,
      `<div id=o>a<div style='${style}'>b<span id=m popover>c<b>d</b></span>e</div>f</div>`,
      (popover) => popover.showPopover(), (popover) => popover.hidePopover());
  }
  opening("a modal dialog in a closed details",
    "<div id=o><details><summary>a</summary>b<dialog id=m>c</dialog></details>d</div>",
    (dialog) => dialog.showModal(), (dialog) => dialog.close());

  return JSON.stringify(cases);
})();
