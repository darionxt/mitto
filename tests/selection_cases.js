// The Selection of a document, which tests/test_page_selection.py runs in the Page program and compares with what
// Chrome 157 gave for the same script on the same markup, in tests/data/selection_cases.json: getSelection(), the
// members that read and set the selection, their errors, the Range that the selection keeps and how it follows the
// DOM's changes and the scripts that move that Range, modify() and Range.expand(), and the selectionchange events. Each
// case builds what it selects in #work and starts from no selection. Its value is the record as JSON, each case's value
// or error by name.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") {
      return Object.prototype.toString.call(value);
    }
    return typeof value + ":" + String(value);
  };
  const cases = {};
  const work = document.getElementById("work");
  const fresh = () => {
    getSelection().removeAllRanges();
    work.textContent = "";
  };
  const run = (name, f) => {
    fresh();
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const runAsync = async (name, f) => {
    fresh();
    try {
      cases[name] = show(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const attempt = (f) => {
    try {
      const result = f();
      return result === undefined ? "ok" : show(result);
    } catch (e) {
      return `${e.name}: ${e.message}`;
    }
  };
  // The elements in a node by id and its Text nodes by their data.
  const nodesIn = (root) => {
    const nodes = {};
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_ALL);
    for (let node = walker.nextNode(); node; node = walker.nextNode()) {
      if (node.nodeType === Node.TEXT_NODE) nodes[node.data] = node;
      else if (node.id) nodes[node.id] = node;
    }
    return nodes;
  };
  // Builds markup in #work and gives its nodes.
  const build = (html) => {
    work.innerHTML = html;
    return nodesIn(work);
  };
  const name = (node) => {
    if (node === null) return "null";
    if (node.nodeType === Node.TEXT_NODE) return JSON.stringify(node.data);
    if (node.nodeType === Node.DOCUMENT_NODE) return "#document";
    if (node.nodeType === Node.DOCUMENT_FRAGMENT_NODE) return "#fragment";
    return node.id ? "#" + node.id : node.nodeName.toLowerCase();
  };
  const point = (node, offset) => `${name(node)}@${offset}`;
  // The selection: type, range count, anchor, focus, isCollapsed and direction.
  const state = () => {
    const s = getSelection();
    return [
      s.type,
      s.rangeCount,
      point(s.anchorNode, s.anchorOffset),
      point(s.focusNode, s.focusOffset),
      s.isCollapsed,
      s.direction,
    ].join("|");
  };
  const range = (r) => `${point(r.startContainer, r.startOffset)}-${point(r.endContainer, r.endOffset)}`;
  // Waits for the next animation frame and a task after it, by which time a selectionchange event that a change
  // queued has fired.
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));

  // getSelection().
  run("getSelection: the same object", () => {
    const s = getSelection();
    return `${s === window.getSelection()}|${s === document.getSelection()}|${Object.prototype.toString.call(s)}`;
  });
  run("getSelection: none at first", () => `${state()}|${JSON.stringify(String(getSelection()))}`);
  run("getSelection: a document of no window", () => {
    const html = document.implementation.createHTMLDocument("");
    const xml = new DOMParser().parseFromString("<a/>", "application/xml");
    return `${html.getSelection()}|${xml.getSelection()}`;
  });
  run("getSelection: the aliases", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 4, n.abcdef, 1);
    const s = getSelection();
    return `${point(s.baseNode, s.baseOffset)}|${point(s.extentNode, s.extentOffset)}`;
  });

  // collapse() and setPosition().
  run("collapse: in a Text node", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().collapse(n.abcdef, 2);
    return state();
  });
  run("collapse: in an element", () => {
    const n = build("<span id=s>ab</span><span id=t>cd</span>");
    getSelection().collapse(work, 1);
    return `${state()}|${range(getSelection().getRangeAt(0))}`;
  });
  run("collapse: the offset defaults to 0", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc);
    return state();
  });
  run("collapse: null removes the ranges", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    getSelection().collapse(null);
    return state();
  });
  run("collapse: an offset past a Text node's length", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    return `${attempt(() => getSelection().collapse(n.abc, 4))}|${state()}`;
  });
  run("collapse: an offset past an element's children", () => {
    build("<span id=s>abc</span>");
    return `${attempt(() => getSelection().collapse(work, 2))}|${state()}`;
  });
  run("collapse: a doctype", () => attempt(() => getSelection().collapse(document.doctype, 0)));
  run("collapse: a node of no document tree", () => {
    const div = document.createElement("div");
    div.textContent = "abc";
    return `${attempt(() => getSelection().collapse(div.firstChild, 1))}|${state()}`;
  });
  run("collapse: a node of another document", () => {
    const other = document.implementation.createHTMLDocument("");
    return `${attempt(() => getSelection().collapse(other.body, 0))}|${state()}`;
  });
  run("collapse: an error before the node's document is checked", () => {
    const other = document.implementation.createHTMLDocument("");
    return attempt(() => getSelection().collapse(other.body, 5));
  });
  run("setPosition: as collapse", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().setPosition(n.abc, 3);
    return state();
  });

  // setBaseAndExtent().
  run("setBaseAndExtent: forward", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().setBaseAndExtent(n.abc, 1, n.def, 2);
    return `${state()}|${range(getSelection().getRangeAt(0))}|${getSelection()}`;
  });
  run("setBaseAndExtent: backward", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().setBaseAndExtent(n.def, 2, n.abc, 1);
    return `${state()}|${range(getSelection().getRangeAt(0))}|${getSelection()}`;
  });
  run("setBaseAndExtent: the same point", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().setBaseAndExtent(n.abc, 2, n.abc, 2);
    return state();
  });
  run("setBaseAndExtent: an ancestor and a descendant", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().setBaseAndExtent(work, 2, n.abc, 0);
    return `${state()}|${range(getSelection().getRangeAt(0))}`;
  });
  run("setBaseAndExtent: a null anchor", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    return `${attempt(() => getSelection().setBaseAndExtent(null, 0, n.abc, 2))}|${state()}`;
  });
  run("setBaseAndExtent: a null focus", () => {
    const n = build("<span id=s>abc</span>");
    return `${attempt(() => getSelection().setBaseAndExtent(n.abc, 2, null, 7))}|${state()}`;
  });
  run("setBaseAndExtent: a bad anchor offset", () => {
    const n = build("<span id=s>abc</span>");
    return `${attempt(() => getSelection().setBaseAndExtent(n.abc, 9, n.abc, 1))}|${state()}`;
  });
  run("setBaseAndExtent: a bad focus offset", () => {
    const n = build("<span id=s>abc</span>");
    return `${attempt(() => getSelection().setBaseAndExtent(n.abc, 1, work, 5))}|${state()}`;
  });
  run("setBaseAndExtent: a node of no document tree", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    const div = document.createElement("div");
    return `${attempt(() => getSelection().setBaseAndExtent(n.abc, 0, div, 0))}|${state()}`;
  });
  run("setBaseAndExtent: a new Range", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().setBaseAndExtent(n.abc, 0, n.abc, 1);
    const first = getSelection().getRangeAt(0);
    getSelection().setBaseAndExtent(n.abc, 0, n.abc, 1);
    return `${first === getSelection().getRangeAt(0)}|${range(first)}`;
  });
  run("setBaseAndExtent: no argument", () => attempt(() => getSelection().setBaseAndExtent()));

  // selectAllChildren().
  run("selectAllChildren: an element", () => {
    const n = build("<p id=p>a<b>b</b>c</p>");
    getSelection().selectAllChildren(n.p);
    return `${state()}|${getSelection()}`;
  });
  run("selectAllChildren: a Text node", () => {
    const n = build("<p id=p>abc</p>");
    getSelection().selectAllChildren(n.abc);
    return state();
  });
  run("selectAllChildren: a doctype", () => attempt(() => getSelection().selectAllChildren(document.doctype)));
  run("selectAllChildren: null", () => attempt(() => getSelection().selectAllChildren(null)));

  // extend().
  run("extend: forward", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().collapse(n.abc, 1);
    getSelection().extend(n.def, 2);
    return `${state()}|${getSelection()}`;
  });
  run("extend: backward", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().collapse(n.def, 2);
    getSelection().extend(n.abc, 1);
    return `${state()}|${range(getSelection().getRangeAt(0))}`;
  });
  run("extend: back over the anchor", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 2, n.abcdef, 4);
    getSelection().extend(n.abcdef, 1);
    return state();
  });
  run("extend: to the anchor", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 2, n.abcdef, 4);
    getSelection().extend(n.abcdef, 2);
    return state();
  });
  run("extend: no range", () => {
    const n = build("<span id=s>abc</span>");
    return attempt(() => getSelection().extend(n.abc, 1));
  });
  run("extend: a bad offset", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    return `${attempt(() => getSelection().extend(n.abc, 4))}|${state()}`;
  });
  run("extend: a node of no document tree", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    return `${attempt(() => getSelection().extend(document.createElement("i"), 0))}|${state()}`;
  });
  run("extend: no range and a node of no document tree", () =>
    attempt(() => getSelection().extend(document.createElement("i"), 0)));
  run("extend: null", () => attempt(() => getSelection().extend(null)));

  // getRangeAt(), addRange(), removeRange(), removeAllRanges() and empty().
  run("getRangeAt: the same Range", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    const r = getSelection().getRangeAt(0);
    return `${r === getSelection().getRangeAt(0)}|${range(r)}|${r.collapsed}`;
  });
  run("getRangeAt: past the ranges", () => {
    const n = build("<span id=s>abc</span>");
    const empty = attempt(() => getSelection().getRangeAt(0));
    getSelection().collapse(n.abc, 1);
    return `${empty}|${attempt(() => getSelection().getRangeAt(1))}`;
  });
  run("addRange: the Range it gives", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    const r = new Range();
    r.setStart(n.abc, 1);
    r.setEnd(n.def, 1);
    getSelection().addRange(r);
    return `${state()}|${getSelection().getRangeAt(0) === r}|${getSelection()}`;
  });
  run("addRange: a second Range", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    const first = document.createRange();
    first.selectNodeContents(n.abc);
    const second = document.createRange();
    second.selectNodeContents(n.def);
    getSelection().addRange(first);
    getSelection().addRange(second);
    return `${state()}|${getSelection().getRangeAt(0) === first}`;
  });
  run("addRange: a Range of no document tree", () => {
    const div = document.createElement("div");
    div.textContent = "abc";
    const r = document.createRange();
    r.selectNodeContents(div);
    return `${attempt(() => getSelection().addRange(r))}|${state()}`;
  });
  run("addRange: a Range of another document", () => {
    const other = document.implementation.createHTMLDocument("");
    const r = other.createRange();
    r.selectNodeContents(other.body);
    return `${attempt(() => getSelection().addRange(r))}|${state()}`;
  });
  run("addRange: the same Range again", () => {
    const n = build("<span id=s>abc</span>");
    const r = document.createRange();
    r.setStart(n.abc, 1);
    getSelection().addRange(r);
    getSelection().addRange(r);
    return `${state()}|${getSelection().getRangeAt(0) === r}`;
  });
  run("addRange: null", () => attempt(() => getSelection().addRange(null)));
  run("removeRange: the Range", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    getSelection().removeRange(getSelection().getRangeAt(0));
    return state();
  });
  run("removeRange: another Range", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    return `${attempt(() => getSelection().removeRange(document.createRange()))}|${state()}`;
  });
  run("removeRange: no range", () => attempt(() => getSelection().removeRange(document.createRange())));
  run("removeAllRanges and empty", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    getSelection().removeAllRanges();
    const after = state();
    getSelection().collapse(n.abc, 2);
    getSelection().empty();
    return `${after}|${state()}`;
  });

  // collapseToStart() and collapseToEnd().
  run("collapseToStart", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 4, n.abcdef, 1);
    const before = getSelection().getRangeAt(0);
    getSelection().collapseToStart();
    return `${state()}|${before === getSelection().getRangeAt(0)}|${range(before)}`;
  });
  run("collapseToEnd", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 4, n.abcdef, 1);
    getSelection().collapseToEnd();
    return state();
  });
  run("collapseToStart: no range", () => attempt(() => getSelection().collapseToStart()));
  run("collapseToEnd: no range", () => attempt(() => getSelection().collapseToEnd()));

  // deleteFromDocument() and containsNode().
  run("deleteFromDocument", () => {
    const n = build("<p id=p>ab<b id=b>cd</b>ef</p>");
    getSelection().setBaseAndExtent(n.ef, 1, n.ab, 1);
    getSelection().deleteFromDocument();
    return `${work.innerHTML}|${state()}`;
  });
  run("deleteFromDocument: no range", () => {
    build("<p id=p>ab</p>");
    getSelection().deleteFromDocument();
    return work.innerHTML;
  });
  run("containsNode", () => {
    const n = build("<p id=p>ab<b id=b>cd</b><i id=i>ef</i>gh</p>");
    getSelection().setBaseAndExtent(n.ab, 1, n.ef, 1);
    const s = getSelection();
    return [
      s.containsNode(n.b),
      s.containsNode(n.i),
      s.containsNode(n.i, true),
      s.containsNode(n.ab),
      s.containsNode(n.cd),
      s.containsNode(n.gh, true),
      s.containsNode(n.p),
      s.containsNode(n.p, true),
      s.containsNode(document.createElement("b")),
      s.containsNode(document),
    ].join(",");
  });
  run("containsNode: a caret", () => {
    const n = build("<p id=p>ab<b id=b>cd</b></p>");
    getSelection().collapse(n.ab, 1);
    const s = getSelection();
    return [s.containsNode(n.ab), s.containsNode(n.b), s.containsNode(n.b, true), s.containsNode(n.cd, true)].join(",");
  });
  run("containsNode: no range", () => {
    const n = build("<p id=p>ab</p>");
    return getSelection().containsNode(n.p, true);
  });
  run("containsNode: null", () => attempt(() => getSelection().containsNode(null)));
  // A selection whose ends are in different tree scopes, which Chrome reads in one: the end goes to the host of its
  // shadow tree, or to the edge of the other end's shadow tree.
  const shadowed = () => {
    const n = build("<span id=p>abc</span><span id=h></span><span id=q>def</span>");
    const root = n.h.attachShadow({ mode: "open" });
    root.innerHTML = "<b>xyz</b>";
    return { n, inner: root.firstChild.firstChild, root };
  };
  run("across shadow: into a shadow tree", () => {
    const { n, inner } = shadowed();
    getSelection().setBaseAndExtent(n.abc, 1, inner, 2);
    const s = getSelection();
    return [
      state(),
      range(s.getRangeAt(0)),
      s.containsNode(n.abc),
      s.containsNode(n.abc, true),
      s.containsNode(n.h),
      s.containsNode(n.def, true),
      s.containsNode(inner, true),
      JSON.stringify(s.toString()),
    ].join("|");
  });
  run("across shadow: out of a shadow tree", () => {
    const { n, inner } = shadowed();
    getSelection().setBaseAndExtent(inner, 1, n.def, 2);
    const s = getSelection();
    return [
      state(),
      s.containsNode(n.abc, true),
      s.containsNode(n.h, true),
      s.containsNode(n.def, true),
      s.containsNode(inner, true),
      JSON.stringify(s.toString()),
    ].join("|");
  });
  run("across shadow: backward into a shadow tree", () => {
    const { n, inner } = shadowed();
    getSelection().setBaseAndExtent(n.def, 2, inner, 1);
    const s = getSelection();
    return [
      state(),
      s.containsNode(n.abc, true),
      s.containsNode(n.h),
      s.containsNode(n.def),
      s.containsNode(n.def, true),
      JSON.stringify(s.toString()),
    ].join("|");
  });
  run("across shadow: an earlier paragraph", () => {
    const n = build("<span id=o>one</span><span id=p>abc</span><span id=h></span>");
    const root = n.h.attachShadow({ mode: "open" });
    root.innerHTML = "<b>xyz</b>";
    getSelection().setBaseAndExtent(n.abc, 1, root.firstChild.firstChild, 2);
    const s = getSelection();
    return [s.containsNode(n.one), s.containsNode(n.one, true), s.containsNode(n.o, true)].join(",");
  });

  // A shadow root's Selection reads the document's selection in its shadow tree, and getComposedRanges() gives the
  // selection's range with its ends moved out of each shadow tree that the options do not name. #h holds a shadow tree
  // whose #g holds another.
  const nested = () => {
    const n = build("<span id=p>abc</span><span id=h></span><span id=q>def</span>");
    const outer = n.h.attachShadow({ mode: "open" });
    outer.innerHTML = "<span id=i>xyz</span><span id=g></span>";
    const inner = outer.getElementById("g").attachShadow({ mode: "open" });
    inner.innerHTML = "<b>uvw</b>";
    return { n, outer, inner, xyz: outer.getElementById("i").firstChild, uvw: inner.firstChild.firstChild };
  };
  const view = (s) => {
    const first = s.rangeCount ? s.getRangeAt(0) : undefined;
    return [
      s.type,
      s.rangeCount,
      point(s.anchorNode, s.anchorOffset),
      point(s.focusNode, s.focusOffset),
      s.isCollapsed,
      first === undefined ? "-" : first === null ? "null" : range(first),
    ].join("|");
  };
  const composed = (ranges) =>
    ranges.map((r) => `${Object.prototype.toString.call(r)} ${range(r)}`).join(",") || "none";
  run("shadow root: getSelection", () => {
    const { outer, inner } = nested();
    const s = outer.getSelection();
    return [
      Object.prototype.toString.call(s),
      s === outer.getSelection(),
      s === getSelection(),
      s === inner.getSelection(),
      view(s),
    ].join("|");
  });
  run("shadow root: a selection in its tree", () => {
    const { outer, inner, xyz } = nested();
    getSelection().setBaseAndExtent(xyz, 2, xyz, 1);
    return [state(), view(outer.getSelection()), view(inner.getSelection())].join(" / ");
  });
  run("shadow root: a selection in a tree inside it", () => {
    const { outer, inner, uvw } = nested();
    getSelection().setBaseAndExtent(uvw, 0, uvw, 2);
    return [state(), view(outer.getSelection()), view(inner.getSelection())].join(" / ");
  });
  run("shadow root: a selection across its tree", () => {
    const { n, outer, inner, uvw } = nested();
    getSelection().setBaseAndExtent(n.abc, 1, uvw, 2);
    return [state(), view(outer.getSelection()), view(inner.getSelection())].join(" / ");
  });
  run("shadow root: a selection outside it", () => {
    const { n, outer } = nested();
    getSelection().setBaseAndExtent(n.abc, 1, n.def, 2);
    return [state(), view(outer.getSelection())].join(" / ");
  });
  run("shadow root: its Selection sets the selection", () => {
    const { outer, xyz } = nested();
    outer.getSelection().setBaseAndExtent(xyz, 0, xyz, 3);
    const s = outer.getSelection();
    return [state(), view(s), JSON.stringify(s.toString()), s.containsNode(xyz)].join(" / ");
  });
  run("shadow root: its Selection adds a Range", () => {
    const { outer, xyz } = nested();
    const r = new Range();
    r.setStart(xyz, 1);
    r.setEnd(xyz, 2);
    outer.getSelection().addRange(r);
    return [state(), view(outer.getSelection()), outer.getSelection().getRangeAt(0) === r].join(" / ");
  });
  run("shadow root: a host's removal", () => {
    const { n, outer, xyz } = nested();
    getSelection().setBaseAndExtent(xyz, 1, xyz, 2);
    n.h.remove();
    return [state(), view(outer.getSelection())].join(" / ");
  });
  run("shadow root: its host moved into a frame", () => {
    const { n, outer, xyz } = nested();
    const s = outer.getSelection();
    const frame = document.createElement("iframe");
    work.append(frame);
    // The frame's initial document, whose window's getSelection() nothing asked for.
    frame.contentDocument.body.append(n.h);
    const moved = s === outer.getSelection();
    s.setBaseAndExtent(xyz, 0, xyz, 2);
    const inFrame = frame.contentWindow.getSelection();
    return [
      moved,
      view(s),
      inFrame.type,
      inFrame.rangeCount,
      point(inFrame.anchorNode, inFrame.anchorOffset),
      point(inFrame.focusNode, inFrame.focusOffset),
      state(),
    ].join(" / ");
  });
  run("getComposedRanges: no selection", () => {
    nested();
    return composed(getSelection().getComposedRanges());
  });
  run("getComposedRanges: in the document", () => {
    const { n } = nested();
    getSelection().setBaseAndExtent(n.def, 2, n.abc, 1);
    const ranges = getSelection().getComposedRanges();
    return [composed(ranges), ranges !== getSelection().getComposedRanges()].join(" / ");
  });
  run("getComposedRanges: into nested trees", () => {
    const { n, outer, inner, uvw } = nested();
    getSelection().setBaseAndExtent(n.abc, 1, uvw, 2);
    const s = getSelection();
    return [
      composed(s.getComposedRanges()),
      composed(s.getComposedRanges({})),
      composed(s.getComposedRanges({ shadowRoots: [outer] })),
      composed(s.getComposedRanges({ shadowRoots: [inner] })),
      composed(s.getComposedRanges({ shadowRoots: [inner, outer] })),
      composed(outer.getSelection().getComposedRanges()),
      composed(s.getComposedRanges(inner)),
    ].join(" / ");
  });
  run("getComposedRanges: backward out of nested trees", () => {
    const { n, outer, uvw } = nested();
    getSelection().setBaseAndExtent(n.def, 1, uvw, 1);
    const s = getSelection();
    return [
      composed(s.getComposedRanges()),
      composed(s.getComposedRanges({ shadowRoots: [outer] })),
    ].join(" / ");
  });
  run("getComposedRanges: within one tree", () => {
    const { outer, inner, xyz, uvw } = nested();
    getSelection().setBaseAndExtent(xyz, 1, uvw, 1);
    const s = getSelection();
    return [
      composed(s.getComposedRanges()),
      composed(s.getComposedRanges({ shadowRoots: [outer] })),
      composed(s.getComposedRanges({ shadowRoots: [inner] })),
    ].join(" / ");
  });
  run("getComposedRanges: a static range", () => {
    const { n } = nested();
    getSelection().setBaseAndExtent(n.abc, 1, n.def, 2);
    const [r] = getSelection().getComposedRanges();
    n.p.remove();
    return [range(r), r.collapsed, state()].join(" / ");
  });
  run("getComposedRanges: errors", () => {
    const { n } = nested();
    getSelection().setBaseAndExtent(n.abc, 1, n.def, 2);
    const s = getSelection();
    return [
      attempt(() => composed(s.getComposedRanges({ shadowRoots: [null] }))),
      attempt(() => composed(s.getComposedRanges({ shadowRoots: [n.p] }))),
      attempt(() => composed(s.getComposedRanges({ shadowRoots: 5 }))),
      attempt(() => composed(s.getComposedRanges(5))),
      attempt(() => composed(s.getComposedRanges(null))),
    ].join(" / ");
  });

  // What a user sees of the selection, which layout tells: its ends are where a caret may stand, and it keeps out of
  // what can be edited if its anchor is outside, or in there. Chrome reads this in containsNode(), toString() and
  // deleteFromDocument(), and in each other member where no Range holds the selection, as in a shadow root's Selection
  // and after an element took the focus. No case depends on the width of a text.
  const shadow = (html) => {
    const root = build("<div id=h></div>").h.attachShadow({ mode: "open" });
    root.innerHTML = html;
    return { n: nodesIn(root), root, s: root.getSelection() };
  };
  const seen = (s) => `${view(s)}|${s.direction}`;
  const contained = (nodes) => nodes.map((node) => getSelection().containsNode(node)).join(",");
  const touched = (nodes) => nodes.map((node) => getSelection().containsNode(node, true)).join(",");
  run("layout: white space that collapses", () => {
    const { n, s } = shadow("<p>  ab  </p>");
    s.setBaseAndExtent(n["  ab  "], 0, n["  ab  "], 6);
    return seen(s);
  });
  run("layout: points between elements", () => {
    const { root, s } = shadow("<p>ab</p><p>cd</p>");
    s.setBaseAndExtent(root, 0, root, 2);
    return seen(s);
  });
  run("layout: points between elements, backward", () => {
    const { root, s } = shadow("<p>ab</p><p>cd</p>");
    s.setBaseAndExtent(root, 2, root, 0);
    return seen(s);
  });
  run("layout: an empty inline element", () => {
    const { n, s } = shadow("<p>ab<b id=b></b>cd</p>");
    s.collapse(n.b, 0);
    return seen(s);
  });
  run("layout: text without a box", () => {
    const { n, s } = shadow('<p>ab<span style="display:none">xx</span></p>');
    s.collapse(n.xx, 1);
    return seen(s);
  });
  run("layout: nothing with a box", () => {
    const { n, s } = shadow('<p style="display:none">xx</p>');
    s.collapse(n.xx, 1);
    return seen(s);
  });
  run("layout: nothing that can be selected", () => {
    const { n, s } = shadow('<p style="user-select:none">ab</p>');
    s.collapse(n.ab, 1);
    return seen(s);
  });
  run("layout: around an image", () => {
    const { n, s } = shadow("<p id=p>ab<img>cd</p>");
    s.setBaseAndExtent(n.ab, 2, n.cd, 0);
    return seen(s);
  });
  run("layout: in a grapheme cluster", () => {
    const { n, s } = shadow("<p id=p>a\u0301b</p>");
    s.collapse(n.p.firstChild, 1);
    return seen(s);
  });
  run("layout: deleteFromDocument beside white space that collapses", () => {
    const { n, s } = shadow("<p id=p>  ab  </p>");
    s.setBaseAndExtent(n["  ab  "], 0, n["  ab  "], 6);
    s.deleteFromDocument();
    return `${JSON.stringify(n.p.textContent)}|${seen(s)}`;
  });
  run("layout: an editing host of white space and text that takes the focus", () => {
    build("<div id=e contenteditable> ab</div>").e.focus();
    return state();
  });
  run("layout: an empty editing host that takes the focus", () => {
    build("<div id=e contenteditable></div>").e.focus();
    return state();
  });
  run("layout: an editing host of a paragraph that takes the focus", () => {
    build("<div id=e contenteditable><p>ab</p></div>").e.focus();
    return state();
  });
  run("layout: an editing host of a line break that takes the focus", () => {
    build("<div id=e contenteditable><br></div>").e.focus();
    return state();
  });
  run("layout: the focus follows the selection into an editing host, not out of it", () => {
    const n = build("<div id=e contenteditable>ab</div><p>cd</p>");
    const focused = [];
    for (const [node, offset] of [[n.cd, 1], [n.ab, 1], [n.cd, 1]]) {
      getSelection().collapse(node, offset);
      focused.push(name(document.activeElement));
    }
    return `${focused.join(",")}|${state()}`;
  });
  run("layout: containsNode at a text's end", () => {
    const n = build("<p id=x>ab<b id=b>cd</b></p>");
    getSelection().setBaseAndExtent(n.ab, 2, n.cd, 2);
    return `${contained([n.ab, n.b, n.cd])}|${touched([n.ab, n.b, n.cd])}`;
  });
  run("layout: containsNode of text that can't be selected", () => {
    const n = build('<p id=x>ab<span id=s style="user-select:none">cd</span></p>');
    getSelection().selectAllChildren(n.x);
    return `${contained([n.s, n.cd, n.ab])}|${touched([n.s, n.cd, n.ab])}`;
  });
  run("layout: containsNode of hidden text", () => {
    const n = build('<p id=x>ab<span id=s style="visibility:hidden">cd</span></p>');
    getSelection().selectAllChildren(n.x);
    return `${contained([n.s, n.cd, n.ab])}|${touched([n.s, n.cd, n.ab])}`;
  });
  run("layout: containsNode of a child that no slot takes", () => {
    const n = build("<div id=h><span id=light>x</span></div>");
    n.h.attachShadow({ mode: "open" }).innerHTML = "<span>y</span>";
    getSelection().selectAllChildren(work);
    return `${contained([n.light, n.h])}|${touched([n.light, n.h])}`;
  });
  run("layout: from an editing host to the text after it", () => {
    const n = build("<div id=e contenteditable>ab</div><p>cd</p>");
    getSelection().setBaseAndExtent(n.ab, 0, n.cd, 2);
    return `${touched([n.ab, n.cd])}|${contained([n.ab, n.cd])}|${state()}`;
  });
  run("layout: from text to an editing host after it", () => {
    const n = build("<p>ab</p><div id=e contenteditable>cd</div>");
    getSelection().setBaseAndExtent(n.ab, 0, n.cd, 1);
    return `${touched([n.ab, n.e, n.cd])}|${contained([n.ab, n.e])}|${state()}`;
  });
  run("layout: from an editing host to the text before it", () => {
    const n = build("<p>ab</p><div id=e contenteditable>cd</div>");
    getSelection().setBaseAndExtent(n.cd, 1, n.ab, 0);
    return `${touched([n.ab, n.e, n.cd])}|${contained([n.ab, n.cd])}|${state()}`;
  });
  run("layout: from an editing host into what can't be edited in it", () => {
    const n = build("<div id=e contenteditable>ab<b id=s contenteditable=false>cd</b>ef</div>");
    getSelection().setBaseAndExtent(n.ab, 0, n.cd, 1);
    return `${touched([n.ab, n.s, n.cd])}|${contained([n.ab, n.s])}|${state()}`;
  });

  // toString().
  run("toString: across elements", () => {
    const n = build("<span id=s>ab<b id=b>cd</b>ef</span>");
    getSelection().setBaseAndExtent(n.ef, 1, n.ab, 1);
    return `${JSON.stringify(getSelection().toString())}|${JSON.stringify(String(getSelection()))}`;
  });
  run("toString: within a Text node", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 1, n.abcdef, 4);
    return JSON.stringify(getSelection().toString());
  });
  run("toString: a caret", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().collapse(n.abcdef, 3);
    return JSON.stringify(getSelection().toString());
  });
  // The text that layout made of the markup, all of it.
  const said = (html) => {
    build(html);
    getSelection().selectAllChildren(work);
    return JSON.stringify(getSelection().toString());
  };
  run("toString: white space", () =>
    [
      said("<p>  a \n  b  </p>"),
      said("<p>a\tb</p>"),
      said("<p>a&nbsp;b</p>"),
      said("<pre>a  b\nc</pre>"),
      said("<b>a</b> <b>b</b>"),
      said("a<!--x-->b"),
    ].join(" / "),
  );
  run("toString: blocks", () =>
    [
      said("<p>ab</p><p>cd</p>"),
      said("<div>ab</div><div>cd</div>"),
      said("<p>ab</p><div>cd</div>"),
      said("<div>ab</div><p>cd</p>"),
      said("<ul><li>ab<li>cd</ul>"),
      said("ab<hr>cd"),
      said("ab<div></div>cd"),
      said("ab<details open><summary>cd</summary>ef</details>gh"),
    ].join(" / "),
  );
  run("toString: line breaks", () =>
    [
      said("<p>ab<br>cd</p>"),
      said("<p>ab<br><br>cd</p>"),
      said("<p>ab</p><p><br></p><p>cd</p>"),
      said('<p style="width:0">ab cd</p>'),
      said("ab<wbr>cd"),
    ].join(" / "),
  );
  run("toString: boxes in a line and beside it", () =>
    [
      said('ab<div style="float:left">xx</div>cd'),
      said('ab<span style="display:inline-block">xx</span>cd'),
      said('ab<div style="position:absolute">xx</div>cd'),
      said('<div style="display:contents">ab</div>cd'),
      said('<div style="display:flex"><b>ab</b><i>cd</i></div>'),
    ].join(" / "),
  );
  run("toString: tables", () =>
    [
      said("<table><tr><td>a</td><td>b</td></tr><tr><td>c</td><td>d</td></tr></table>"),
      said("x<table><caption>t</caption><tr><th>a</th><td>b</td></tr></table>y"),
      said("<table><tfoot><tr><td>f</td></tr></tfoot><tbody><tr><td>a</td></tr></tbody></table>"),
      said('x<table style="display:inline-table"><tr><td>a</td><td>b</td></tr></table>y'),
      said('x<div style="display:table-cell">a</div><div style="display:table-cell">b</div>'),
    ].join(" / "),
  );
  run("toString: what is not shown or can't be selected", () =>
    [
      said('ab<span style="display:none">xx</span>cd'),
      said('ab<span style="visibility:hidden">xx</span>cd'),
      said('ab<span style="user-select:none">xx</span>cd'),
      said("ab<span inert>xx</span>cd"),
      said('ab<span style="opacity:0">xx</span>cd'),
      said('<div style="content-visibility:hidden">ab</div>'),
      said('<div style="overflow:hidden;height:0">ab</div>cd'),
      said('<div>ab</div><div style="user-select:none">xx</div><div>cd</div>'),
    ].join(" / "),
  );
  run("toString: text that a style changes or makes", () =>
    [
      said('<p style="text-transform:uppercase">stra\u00dfe</p>'),
      said('<p style="-webkit-text-security:disc">ab</p>'),
      said("<style>#q::before { content: 'x' } #q::first-letter { color: red }</style><p id=q>abc</p>"),
      said("<ruby>ab<rt>cd</rt></ruby>"),
    ].join(" / "),
  );
  run("toString: elements that show something else than text", () =>
    [
      said("ab<img alt=xx>cd"),
      said("ab<input value=xx>cd"),
      said("ab<textarea>xx</textarea>cd"),
      said("ab<button>xx</button>cd"),
      said("ab<select><option>xx</option></select>cd"),
      said("ab<svg width=9 height=9></svg>cd"),
      said("ab<canvas width=9 height=9>xx</canvas>cd"),
    ].join(" / "),
  );
  run("toString: a shadow host", () => {
    const n = build("ab<span id=h>ef</span>cd");
    n.h.attachShadow({ mode: "open" }).innerHTML = "xx";
    getSelection().selectAllChildren(work);
    const none = JSON.stringify(getSelection().toString());
    n.h.shadowRoot.innerHTML = "xx<slot></slot>";
    return `${none} / ${JSON.stringify(getSelection().toString())}`;
  });
  run("toString: in a shadow tree", () => {
    const { n, s } = shadow("<p>ab</p><p>cd</p>");
    s.setBaseAndExtent(n.ab, 1, n.cd, 1);
    return `${JSON.stringify(s.toString())} / ${JSON.stringify(getSelection().toString())}`;
  });
  run("toString: from the end of a block and to the start of one", () => {
    const n = build("<p>ab</p><p id=q>cd</p>");
    getSelection().setBaseAndExtent(n.ab, 2, n.cd, 1);
    const from = JSON.stringify(getSelection().toString());
    getSelection().setBaseAndExtent(n.ab, 0, n.q, 0);
    return `${from} / ${JSON.stringify(getSelection().toString())}`;
  });
  run("toString: white space at the ends", () => {
    const n = build("<p>  ab  </p><p>  cd  </p>");
    getSelection().setBaseAndExtent(n["  ab  "], 0, n["  cd  "], 6);
    const all = JSON.stringify(getSelection().toString());
    getSelection().setBaseAndExtent(n["  ab  "], 5, n["  cd  "], 1);
    return `${all} / ${JSON.stringify(getSelection().toString())}`;
  });
  run("toString: after a change that no layout has seen", () => {
    const n = build("<div id=a>ab</div><div id=b>cd</div>");
    getSelection().selectAllChildren(work);
    const before = JSON.stringify(getSelection().toString());
    n.a.style.display = n.b.style.display = "inline";
    return `${before} / ${JSON.stringify(getSelection().toString())}`;
  });

  // The Range that the selection keeps, which takes the selection along as a script moves it.
  run("Range: setStart", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 4, n.abcdef, 2);
    getSelection().getRangeAt(0).setStart(n.abcdef, 1);
    return `${state()}|${getSelection()}`;
  });
  run("Range: setEnd", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 4, n.abcdef, 2);
    getSelection().getRangeAt(0).setEnd(n.abcdef, 6);
    return `${state()}|${getSelection()}`;
  });
  run("Range: setStart after the end", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 1, n.abcdef, 3);
    getSelection().getRangeAt(0).setStart(n.abcdef, 5);
    return state();
  });
  run("Range: collapse", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 1, n.abcdef, 3);
    getSelection().getRangeAt(0).collapse(false);
    return state();
  });
  run("Range: selectNode", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().collapse(n.abc, 1);
    getSelection().getRangeAt(0).selectNode(n.t);
    return `${state()}|${getSelection()}`;
  });
  run("Range: selectNodeContents", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().collapse(n.abc, 1);
    getSelection().getRangeAt(0).selectNodeContents(n.def);
    return state();
  });
  run("Range: setStartAfter", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span><span id=u>ghi</span>");
    getSelection().setBaseAndExtent(work, 0, work, 3);
    getSelection().getRangeAt(0).setStartAfter(n.s);
    return state();
  });
  run("Range: into another document", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    const r = getSelection().getRangeAt(0);
    const other = document.implementation.createHTMLDocument("");
    r.setStart(other.body, 0);
    return `${state()}|${range(r)}`;
  });
  run("Range: into a node of no document tree", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    const r = getSelection().getRangeAt(0);
    const div = document.createElement("div");
    r.setEnd(div, 0);
    return `${state()}|${range(r)}`;
  });
  run("Range: a failed setStart", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    const r = getSelection().getRangeAt(0);
    return `${attempt(() => r.setStart(n.abc, 9))}|${state()}|${getSelection().getRangeAt(0) === r}`;
  });
  run("Range: deleteContents", () => {
    const n = build("<p id=p>ab<b id=b>cd</b>ef</p>");
    getSelection().setBaseAndExtent(n.ab, 1, n.ef, 1);
    getSelection().getRangeAt(0).deleteContents();
    return `${work.innerHTML}|${state()}`;
  });
  run("Range: extractContents", () => {
    const n = build("<p id=p>ab<b id=b>cd</b>ef</p>");
    getSelection().setBaseAndExtent(n.ef, 1, n.ab, 1);
    getSelection().getRangeAt(0).extractContents();
    return `${work.innerHTML}|${state()}`;
  });
  run("Range: insertNode", () => {
    const n = build("<p id=p>abcd</p>");
    getSelection().setBaseAndExtent(n.abcd, 1, n.abcd, 3);
    getSelection().getRangeAt(0).insertNode(document.createElement("hr"));
    return `${work.innerHTML}|${state()}`;
  });
  run("Range: surroundContents", () => {
    const n = build("<p id=p>abcd</p>");
    getSelection().setBaseAndExtent(n.abcd, 1, n.abcd, 3);
    getSelection().getRangeAt(0).surroundContents(document.createElement("u"));
    return `${work.innerHTML}|${state()}`;
  });
  run("Range: a Range the selection no longer keeps", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().collapse(n.abcdef, 1);
    const r = getSelection().getRangeAt(0);
    getSelection().collapse(n.abcdef, 2);
    r.setEnd(n.abcdef, 5);
    return `${state()}|${range(r)}`;
  });
  run("Range: the selection keeps its end that a script did not set", () => {
    const n = build("<p id=p><b id=x>a</b><i id=y>b</i></p>");
    const r = document.createRange();
    r.setStart(n.p, 1);
    r.setEnd(n.p, 2);
    getSelection().addRange(r);
    // The Range moves past an inserted node, and the selection does not, so the selection's end that the Range's new
    // start takes is its start, a caret.
    n.p.prepend(document.createElement("hr"));
    const moved = `${range(r)}|${state()}`;
    r.setStart(n.p, 2);
    return `${moved}|${range(r)}|${state()}`;
  });

  // How the DOM's changes move the selection.
  run("DOM: the anchor's node goes", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().setBaseAndExtent(n.abc, 1, n.def, 2);
    n.s.remove();
    return `${state()}|${range(getSelection().getRangeAt(0))}`;
  });
  run("DOM: a node before the selection goes", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span><span id=u>ghi</span>");
    getSelection().setBaseAndExtent(work, 2, work, 3);
    n.s.remove();
    return state();
  });
  run("DOM: every node goes", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().setBaseAndExtent(n.abc, 1, n.def, 2);
    work.textContent = "";
    return state();
  });
  run("DOM: setting the data", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 2, n.abcdef, 4);
    n.abcdef.data = "xyzxyz";
    return `${state()}|${JSON.stringify(getSelection().toString())}`;
  });
  run("DOM: appendData", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 2, n.abcdef, 6);
    n.abcdef.appendData("gh");
    return `${state()}|${JSON.stringify(getSelection().toString())}`;
  });
  run("DOM: insertData before the selection", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 2, n.abcdef, 4);
    n.abcdef.insertData(1, "XY");
    return `${state()}|${JSON.stringify(getSelection().toString())}`;
  });
  run("DOM: deleteData across the anchor", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 2, n.abcdef, 5);
    n.abcdef.deleteData(1, 2);
    return `${state()}|${JSON.stringify(getSelection().toString())}`;
  });
  run("DOM: replaceData after the selection", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 4, n.abcdef, 1);
    n.abcdef.replaceData(5, 1, "XYZ");
    return `${state()}|${JSON.stringify(getSelection().toString())}`;
  });
  run("DOM: splitText", () => {
    const n = build("<span id=s>abcdef</span>");
    getSelection().setBaseAndExtent(n.abcdef, 1, n.abcdef, 5);
    const rest = n.abcdef.splitText(3);
    return `${state()}|${getSelection().containsNode(rest, true)}|${JSON.stringify(getSelection().toString())}`;
  });
  run("DOM: normalize", () => {
    const n = build("<span id=s></span>");
    n.s.append("abc", "def");
    const [first, second] = n.s.childNodes;
    getSelection().setBaseAndExtent(first, 1, second, 2);
    n.s.normalize();
    return `${state()}|${JSON.stringify(getSelection().toString())}`;
  });
  run("DOM: moveBefore", () => {
    const n = build("<span id=s>abc</span><span id=t>def</span>");
    getSelection().setBaseAndExtent(n.abc, 1, n.abc, 2);
    work.moveBefore(n.s, null);
    return `${state()}|${JSON.stringify(getSelection().toString())}`;
  });
  run("DOM: adopted into another document", () => {
    const n = build("<span id=s>abc</span>");
    getSelection().setBaseAndExtent(n.abc, 1, n.abc, 2);
    document.implementation.createHTMLDocument("").adoptNode(n.s);
    return state();
  });

  // modify() and expand(), of markup with a "^" at the selection's anchor and a "|" at its focus, or a "|" at both.
  // Each mark is a comment first, which goes, and the texts at its sides are one again.
  const marked = (html) => {
    build(html.replace("^", "<!--^-->").replace("|", "<!--|-->"));
    const places = {};
    const walker = document.createTreeWalker(work, NodeFilter.SHOW_COMMENT);
    for (let node = walker.nextNode(); node; node = walker.nextNode()) places[node.data] = node;
    const take = (node) => {
      const before = node.previousSibling;
      const after = node.nextSibling;
      const offset = before && before.nodeType === Node.TEXT_NODE ? before.length : 0;
      const parent = node.parentNode;
      const index = [...parent.childNodes].indexOf(node);
      node.remove();
      if (offset && after && after.nodeType === Node.TEXT_NODE) {
        before.appendData(after.data);
        after.remove();
      }
      if (offset) return [before, offset];
      return after && after.nodeType === Node.TEXT_NODE ? [after, 0] : [parent, index];
    };
    const anchor = places["^"] && take(places["^"]);
    const focus = take(places["|"]);
    getSelection().setBaseAndExtent(...(anchor || focus), ...focus);
  };
  const places = () => {
    const s = getSelection();
    return s.rangeCount ? `${point(s.anchorNode, s.anchorOffset)} ${point(s.focusNode, s.focusOffset)}` : "none";
  };
  // The places after each of `count` calls.
  const modified = (html, alter, direction, granularity, count = 1) => {
    marked(html);
    const steps = [];
    for (let i = 0; i < count; ++i) {
      getSelection().modify(alter, direction, granularity);
      steps.push(places());
    }
    return steps.join(", ");
  };
  run("modify: words forward", () => modified("<p>|(1) abc  def, ghi ... jkl</p>", "move", "forward", "word", 9));
  run("modify: words backward", () => modified("<p>(1) abc  def, ghi ... jkl|</p>", "move", "backward", "word", 9));
  run("modify: words across blocks", () =>
    modified("<p>|ab cd</p><div>ef <b>gh</b>ij</div><p>kl</p>", "extend", "forward", "word", 6));
  run("modify: words across blocks, backward", () =>
    modified("<p>ab cd</p><div>ef <b>gh</b>ij</div><p>kl|</p>", "extend", "backward", "word", 6));
  run("modify: characters", () =>
    modified("<p>|a\u0301b\u{1F602}<img>c<br>d</p><p>e</p>", "move", "forward", "character", 8));
  run("modify: characters backward", () =>
    modified("<p>a\u0301b\u{1F602}<img>c<br>d</p><p>e|</p>", "move", "backward", "character", 8));
  run("modify: characters beside white space that collapses", () =>
    modified("<p>  |ab  <b> cd </b> </p>", "move", "forward", "character", 6));
  run("modify: a range that moves", () =>
    ["character", "word"]
      .flatMap((unit) =>
        ["forward", "backward", "left", "right"].map((way) => modified("<p>a^bc|d ef</p>", "move", way, unit)))
      .join("; "));
  run("modify: a range that grows and shrinks", () =>
    ["forward", "backward"]
      .map((way) => modified("<p>ab ^cd ef| gh</p>", "extend", way, "word", 3))
      .join("; "));
  run("modify: left and right in text from right to left", () =>
    ["left", "right"]
      .flatMap((way) => ["character", "word", "sentence"].map((unit) =>
        modified("<p dir=rtl>\u05D0\u05D1 \u05D2|\u05D3 \u05D4\u05D5</p>", "move", way, unit)))
      .join("; "));
  run("modify: left and right in mixed text", () =>
    ["left", "right"]
      .map((way) => modified("<p>ab \u05D0|\u05D1 cd</p>", "extend", way, "character", 3))
      .join("; "));
  run("modify: sentences", () =>
    ["forward", "backward"]
      .map((way) => modified("<p>One. Two. T|hree.</p><p>Four. Five</p>", "move", way, "sentence", 4))
      .join("; "));
  run("modify: to the ends of a sentence", () =>
    ["forward", "backward"]
      .map((way) => modified("<p>One. T|wo. Three.</p>", "extend", way, "sentenceboundary", 2))
      .join("; "));
  run("modify: to the ends of an editing host", () =>
    ["forward", "backward"]
      .map((way) => modified("<p>ab</p><p id=e contenteditable>c|d</p><p>ef</p>", "extend", way, "documentboundary"))
      .join("; "));
  run("modify: out of an editing host", () =>
    ["character", "word", "sentence"]
      .map((unit) => modified("<p>ab</p><p id=e contenteditable>cd|</p><p>ef</p>", "move", "forward", unit, 2))
      .join("; "));
  run("modify: past an editing host", () =>
    ["character", "word"]
      .map((unit) => modified("<p>ab|<b id=e contenteditable>cd</b>ef</p>", "move", "forward", unit, 2))
      .join("; "));
  run("modify: past what is not editable", () =>
    ["character", "word"]
      .map((unit) =>
        modified("<p id=e contenteditable>ab|<b contenteditable=false>cd</b>ef</p>", "move", "forward", unit, 2))
      .join("; "));
  run("modify: user-select: all", () =>
    modified("<p>a|b<b id=b style='user-select: all'>cd</b>ef</p>", "extend", "forward", "character", 4));
  run("modify: user-select: none", () =>
    modified("<p>a|b<b id=b style='user-select: none'>cd</b>ef</p>", "extend", "forward", "character", 4));
  run("modify: a control", () =>
    modified("<p id=p>a|b<input value='x y'>cd</p>", "move", "forward", "word", 4));
  run("modify: a shadow tree", () => {
    const n = build("<p>ab</p><div id=host><i id=i>cd</i></div><p>ef</p>");
    n.host.attachShadow({ mode: "open" }).innerHTML = "<b>gh</b> <slot></slot>";
    getSelection().collapse(n.ab, 1);
    const steps = [];
    for (let i = 0; i < 6; ++i) {
      getSelection().modify("move", "forward", "word");
      steps.push(places());
    }
    return steps.join(", ");
  });
  run("modify: the words of its arguments", () =>
    [["MOVE", "Forward", "WORD"], ["", "forward", "word"], ["move", "", "word"], ["move", "forward", ""]]
      .map((words) => modified("<p>|ab cd</p>", ...words))
      .join("; "));
  run("modify: the defaults", () => {
    marked("<p>|ab cd</p>");
    return `${attempt(() => getSelection().modify())}|${places()}`;
  });
  run("modify: no range", () => `${attempt(() => getSelection().modify("move", "forward", "word"))}|${state()}`);
  run("modify: the range before it", () => {
    marked("<p>|ab cd</p>");
    const before = getSelection().getRangeAt(0);
    getSelection().modify("extend", "forward", "word");
    return `${range(before)}|${range(getSelection().getRangeAt(0))}|${before === getSelection().getRangeAt(0)}`;
  });
  run("modify: the focus of the document", () => {
    marked("<p id=e contenteditable>|ab cd</p>");
    const before = name(document.activeElement);
    getSelection().modify("move", "forward", "word");
    return `${before}|${name(document.activeElement)}`;
  });
  const expanded = (html, unit) => {
    marked(html);
    const r = getSelection().getRangeAt(0).cloneRange();
    const result = attempt(() => r.expand(unit));
    return `${result} ${range(r)}`;
  };
  run("expand: a word", () =>
    ["ab c|d ef", "ab| cd", "ab |cd", "a^b c|d", "ab cd|", "(a|b)"]
      .map((text) => expanded(`<p>${text}</p>`, "word"))
      .join("; "));
  run("expand: a sentence", () =>
    ["One. T|wo. Three.", "One.| Two.", "O^ne. T|wo."]
      .map((text) => expanded(`<p>${text}</p>`, "sentence"))
      .join("; "));
  run("expand: the document", () => {
    marked("<p>a|b</p>");
    const r = getSelection().getRangeAt(0).cloneRange();
    r.expand("document");
    return `${name(r.startContainer)}|${name(r.endContainer)}`;
  });
  run("expand: no unit", () =>
    ["", "Word", "character", "line"].map((unit) => expanded("<p>a|b</p>", unit)).join("; "));
  run("expand: a range of no document", () => {
    const r = document.createRange();
    r.selectNodeContents(document.createElement("p"));
    return `${attempt(() => r.expand("word"))}|${range(r)}`;
  });
  // What Ctrl and an arrow key, Ctrl and Backspace, and a double click go by.
  const HOST = "<div id=e contenteditable>";
  run("modify: words with marks in them", () =>
    [
      modified(HOST + "|don't 3.14 foo_bar a-b x.y\u00A0z</div>", "move", "right", "word", 10),
      modified(HOST + "don't 3.14 foo_bar a-b x.y\u00A0z|</div>", "move", "left", "word", 10),
    ].join("; "));
  run("modify: words of other scripts", () => {
    const text = "\u4F60\u597D\u4E16\u754C \u3053\u3093\u306B\u3061\u306F \uC548\uB155 \u{1F602}\u{1F602} a";
    return [
      modified(`<p>|${text}</p>`, "move", "forward", "word", 8),
      modified(`<p>${text}|</p>`, "move", "backward", "word", 8),
    ].join("; ");
  });
  run("modify: words across a line break", () =>
    [
      modified(HOST + "ab |cd<br>ef <br><br>gh</div>", "extend", "forward", "word", 5),
      modified(HOST + "ab cd<br>ef <br><br>g|h</div>", "extend", "backward", "word", 6),
    ].join("; "));
  run("modify: words across paragraphs of an editing host", () =>
    [
      modified(HOST + "<p>ab|</p><p id=q><br></p><p>cd</p></div>", "extend", "forward", "word", 4),
      modified(HOST + "<p>ab</p><p id=q><br></p><p>|cd</p></div>", "extend", "backward", "word", 4),
    ].join("; "));
  run("modify: words in preformatted text", () =>
    [
      modified("<pre id=e contenteditable>ab  |cd\nef\tgh \n\nij</pre>", "move", "forward", "word", 6),
      modified("<pre id=e contenteditable>ab  cd\nef\tgh \n\nij|</pre>", "move", "backward", "word", 7),
    ].join("; "));
  run("modify: words of several elements", () =>
    [
      modified("<p>a|b<b>cd</b>ef gh<i>ij</i></p>", "extend", "forward", "word", 3),
      modified("<p>ab<b>cd</b>ef gh<i>ij|</i></p>", "extend", "backward", "word", 3),
    ].join("; "));
  run("modify: words beside images", () =>
    [
      modified("<p id=p>|ab <img>cd <img> ef</p>", "move", "forward", "word", 6),
      modified("<p id=p>ab <img>cd <img> ef|</p>", "move", "backward", "word", 6),
    ].join("; "));
  run("modify: grapheme clusters", () => {
    const text = "\u{1F468}\u200D\u{1F469}\u200D\u{1F467}\u{1F1FA}\u{1F1F8}\u0915\u094D\u0937\u1100\u1161x";
    return [
      modified(`<p>|${text}</p>`, "extend", "forward", "character", 6),
      modified(`<p>${text}|</p>`, "extend", "backward", "character", 6),
    ].join("; ");
  });
  run("modify: characters across paragraphs of an editing host", () =>
    [
      modified(HOST + "<p>a|b</p><p id=q><br></p><p>cd</p></div>", "extend", "right", "character", 4),
      modified(HOST + "<p>ab</p><p id=q><br></p><p>c|d</p></div>", "extend", "left", "character", 4),
    ].join("; "));
  run("modify: an empty editing host", () =>
    ["character", "word", "sentence", "sentenceboundary", "documentboundary"]
      .map((unit) => modified(HOST + "|</div>", "extend", "backward", unit))
      .join("; "));
  run("expand: words with marks in them", () =>
    ["do|n't", "3.|14 x", "foo_|bar", "a|-b", "a-|b", "ab|, cd", "ab,| cd", "x.|y", "ab\u00A0|cd", "\u4F60|\u597D"]
      .map((text) => expanded(`<p>${text}</p>`, "word"))
      .join("; "));
  run("expand: words beside white space", () =>
    ["ab  |  cd", "|  ab", "ab  |", "ab|<br>cd", "ab<br>|cd", "a<b>b|</b>c d", "<b>ab</b>| <i>cd</i>"]
      .map((text) => expanded(`<p id=p>${text}</p>`, "word"))
      .join("; "));
  run("expand: words of an editing host", () =>
    [
      expanded("<p>xy<b id=e contenteditable>a|b</b>zz</p>", "word"),
      expanded("<p id=e contenteditable>xy<b contenteditable=false>ab</b>z|z</p>", "word"),
      expanded(HOST + "|</div>", "word"),
    ].join("; "));
  run("expand: from an image", () =>
    ["|<img>ab cd", "ab |<img>cd"].map((text) => expanded(`<p id=p>${text}</p>`, "word")).join("; "));

  // selectionchange.
  const listen = () => {
    const log = [];
    const listener = (event) =>
      log.push(`${event.type}:${name(event.target)}:${event.bubbles}:${event.cancelable}:${event.isTrusted}`);
    document.addEventListener("selectionchange", listener);
    document.addEventListener("selectstart", listener);
    return {
      log,
      stop: () => {
        document.removeEventListener("selectionchange", listener);
        document.removeEventListener("selectstart", listener);
      },
    };
  };
  await frame();
  await runAsync("selectionchange: one for the changes of a task", async () => {
    const n = build("<span id=s>abc</span>");
    await frame();
    const events = listen();
    getSelection().collapse(n.abc, 1);
    getSelection().extend(n.abc, 2);
    const synchronous = events.log.length;
    await frame();
    events.stop();
    return `${synchronous}|${events.log.join(" ")}`;
  });
  await runAsync("selectionchange: none for no change", async () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    await frame();
    const events = listen();
    getSelection().collapse(n.abc, 1);
    await frame();
    events.stop();
    return events.log.join(" ");
  });
  await runAsync("selectionchange: none for a node's removal", async () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    await frame();
    const events = listen();
    n.s.remove();
    await frame();
    events.stop();
    return `${events.log.join(" ")}|${state()}`;
  });
  await runAsync("selectionchange: a change of the data", async () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 2);
    await frame();
    const events = listen();
    n.abc.deleteData(0, 1);
    await frame();
    events.stop();
    return `${events.log.join(" ")}|${state()}`;
  });
  await runAsync("selectionchange: a change of the data that does not move it", async () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    await frame();
    const events = listen();
    n.abc.appendData("d");
    await frame();
    events.stop();
    return events.log.join(" ");
  });
  await runAsync("selectionchange: a Range that the selection keeps", async () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    const r = getSelection().getRangeAt(0);
    await frame();
    const events = listen();
    r.setEnd(n.abc, 3);
    await frame();
    events.stop();
    return events.log.join(" ");
  });
  await runAsync("selectionchange: removeAllRanges of no range", async () => {
    await frame();
    const events = listen();
    getSelection().removeAllRanges();
    await frame();
    events.stop();
    return events.log.join(" ");
  });
  await runAsync("selectionchange: removeAllRanges", async () => {
    const n = build("<span id=s>abc</span>");
    getSelection().collapse(n.abc, 1);
    await frame();
    const events = listen();
    getSelection().removeAllRanges();
    await frame();
    events.stop();
    return events.log.join(" ");
  });

  // By lines and paragraphs. A width of 0 breaks a line at each space, so no font matters.
  const ENDS = ["forward", "backward"];
  const WAYS = [...ENDS, "left", "right"];
  const each = (units, ways, html, alter, count) =>
    units.flatMap((unit) => ways.map((way) => `${unit} ${way}: ${modified(html, alter, way, unit, count)}`)).join("; ");
  const wrap = (text) => `<p style="width: 0">${text}</p>`;
  run("lines: the ends of a line at a break", () =>
    each(["lineboundary"], WAYS, "<p>ab<br>c|d ef<br>gh</p>", "move", 2));
  run("lines: the ends of a line that wraps", () => each(["lineboundary"], WAYS, wrap("ab c|d ef"), "move", 2));
  run("lines: the ends of a line that wraps, extended", () =>
    each(["lineboundary"], WAYS, wrap("ab c|d ef"), "extend", 2));
  run("lines: the ends of a line from right to left", () =>
    each(["lineboundary"], WAYS, "<p dir=rtl>\u05D0\u05D1|\u05D2<br>\u05D3</p>", "move", 1));
  run("lines: up and down", () => each(["line"], WAYS, "<p>abc<br>a|bc<br>abc</p><p>abc</p>", "move", 3));
  run("lines: up and down past a short line", () =>
    each(["line"], ["forward"], "<p>abcd|<br>a<br><br>abcd</p>", "move", 3));
  run("lines: up and down, extended", () => each(["line"], ENDS, "<p>abc<br>a|bc<br>abc</p>", "extend", 3));
  run("lines: up and down where lines wrap", () => each(["line"], ENDS, wrap("ab c|d ef"), "move", 3));
  run("lines: after the end of a line that wraps", () => {
    marked(wrap("ab c|d ef"));
    const steps = [];
    for (const [way, unit] of [
      ["forward", "lineboundary"],
      ["forward", "character"],
      ["backward", "character"],
      ["forward", "lineboundary"],
      ["forward", "line"],
    ]) {
      getSelection().modify("move", way, unit);
      steps.push(places());
    }
    return steps.join(", ");
  });
  run("lines: in an editing host", () =>
    each(["line", "lineboundary"], ENDS, "<p>xy</p>" + HOST + "ab<br>c|d</div><p>zz</p>", "move", 2));
  run("lines: in preformatted text", () =>
    each(["line", "lineboundary"], ENDS, "<pre>ab\nc|d\n\nef</pre>", "move", 3));
  run("lines: beside an image and a control", () =>
    each(["lineboundary"], ENDS, "<p id=p><img>a|b<input></p>", "move", 1));
  const PARAGRAPHS = ["paragraph", "paragraphboundary"];
  run("paragraphs: moves", () =>
    each(PARAGRAPHS, WAYS, "<p>ab cd<br>ef</p><p>g|h</p><div>ij<br><br>kl</div>", "move", 3));
  run("paragraphs: extensions", () =>
    each(PARAGRAPHS, ENDS, "<p>ab cd<br>ef</p><p>g|h</p><div>ij<br><br>kl</div>", "extend", 3));
  run("paragraphs: in an editing host", () =>
    each(PARAGRAPHS, ENDS, "<p>xy</p>" + HOST + "<p>ab</p><p>c|d</p></div><p>zz</p>", "move", 2));
  run("paragraphs: expand a block", () =>
    [
      "<p>a|b<br>cd</p>",
      "<p>ab</p><p>a<b>b|</b>c</p>",
      "<div>ab<p>c|d</p>ef</div>",
      "<pre>ab\nc|d\nef</pre>",
      wrap("ab c|d ef"),
      "<p>xy<b id=e contenteditable>a|b</b>zz</p>",
    ]
      .map((html) => expanded(html, "block"))
      .join("; "));

  // Where Blink's places look wrong, and where text or boxes are out of the ordinary.
  const UP = '<pre id=u style="text-transform: uppercase">';
  run("lines: the ends of a line that wraps in an editing host", () =>
    each(["lineboundary"], WAYS, "<div id=e contenteditable style='width: 0; overflow-wrap: normal'>ab c|d ef</div>",
      "move", 2));
  // The style of an editing host breaks inside words too, so that each letter has a line here.
  run("lines: the ends of a line that wraps in a word", () =>
    each(["lineboundary"], WAYS, "<div id=e contenteditable style='width: 0'>ab c|d ef</div>", "move", 2));
  run("lines: the ends of a line of Chinese text", () =>
    each(["lineboundary"], WAYS, wrap("\u4F60\u597D|\u4E16\u754C"), "move", 2));
  run("lines: the ends of a line of Chinese text in an editing host", () =>
    each(["lineboundary"], WAYS, "<div id=e contenteditable style='width: 0'>\u4F60\u597D|\u4E16\u754C</div>",
      "move", 2));
  run("lines: Latin text in a block from right to left", () =>
    each(["lineboundary", "line"], WAYS, "<p dir=rtl style='width: 0'>ab c|d ef</p>", "move", 2));
  run("modify: a caret after an image in a shadow tree", () =>
    ["forward", "backward"].map((way) => {
      const n = build("<p>ab</p><div id=host></div><p>ef</p>");
      const root = n.host.attachShadow({ mode: "open" });
      root.innerHTML = "<p id=p>gh<img id=i>jk</p>";
      getSelection().collapse(root.getElementById("p"), 2);
      const s = root.getSelection();
      const composed = getSelection().getComposedRanges({ shadowRoots: [root] })[0];
      const inside = `${s.type}|${point(s.anchorNode, s.anchorOffset)}|${point(s.focusNode, s.focusOffset)}`;
      const seen = `${state()} / ${inside} / ${range(composed)}`;
      const steps = [];
      for (let i = 0; i < 3; ++i) {
        getSelection().modify("move", way, "character");
        const t = root.getSelection();
        steps.push(`${places()} ${point(t.focusNode, t.focusOffset)}`);
      }
      return `${way}: ${seen} / ${steps.join(", ")}`;
    }).join("; "));
  run("modify: a caret beside a box of content-visibility: hidden", () =>
    ["forward", "backward"].map((way) => {
      const n = build("<p>ab</p><div id=d><div id=h style='content-visibility: hidden'>cd</div></div><p>ef</p>");
      getSelection().collapse(n.d, 0);
      const seen = `${state()}|${getSelection().containsNode(n.d, true)}|${JSON.stringify(String(getSelection()))}`;
      getSelection().modify("extend", way, "character");
      const first = `${places()} ${JSON.stringify(String(getSelection()))}`;
      getSelection().modify("extend", way, "character");
      return `${way}: ${seen} / ${first} / ${places()} ${JSON.stringify(String(getSelection()))}`;
    }).join("; "));
  run("expand: a word that text-transform makes longer", () =>
    ["|a\u00DF b", "a\u00DF| b", "a\u00DF |b", "|a\u00DF"]
      .map((text) => expanded(`<p style="text-transform: uppercase">${text}</p>`, "word"))
      .join("; "));
  run("expand: a block that text-transform makes longer", () =>
    ["|\u00DFa\nb", "\u00DFa\n|b", "|\u00DF\u00DF\u00DF\nb", "\u00DF\u00DF\u00DF\n|b"]
      .map((text) => expanded(`${UP}${text}</pre>`, "block"))
      .join("; "));
  run("paragraphs: text that text-transform makes longer", () =>
    [
      modified(`${UP}<b>|\u00DF\u00DF\u00DF\nb</b>c</pre>`, "move", "forward", "paragraphboundary", 2),
      modified(`${UP}<b>\u00DF\u00DF\u00DF\nb</b>c|</pre>`, "move", "backward", "paragraphboundary", 2),
      modified(`${UP}<b>|\u00DF\u00DF\u00DF\nb</b>c</pre>`, "extend", "forward", "paragraph", 2),
    ].join("; "));
  run("modify: past an empty editing host", () =>
    [
      modified("<p id=p>a|<span id=e contenteditable></span>b</p>", "extend", "forward", "character", 2),
      modified("<p id=p>a|<span id=e contenteditable></span>b</p>", "move", "forward", "character", 2),
      modified("<p id=p>a<span id=e contenteditable></span>b|</p>", "move", "backward", "character", 3),
    ].join("; "));
  // The same letters at the start of each line, so no font matters.
  run("lines: two editing hosts in one block", () =>
    [
      modified(
        "<p id=p><span id=e contenteditable>a|bx</span><br><span id=f contenteditable>aby</span></p>",
        "move", "forward", "line", 2,
      ),
      modified(
        "<p id=p><span id=e contenteditable>abx</span><br><span id=f contenteditable>a|by</span></p>",
        "move", "backward", "line", 2,
      ),
      modified(
        "<p id=p><span id=e contenteditable>a|bx</span><br><span id=f contenteditable>aby</span></p>",
        "extend", "forward", "line", 2,
      ),
    ].join("; "));
  run("lines: the ends of a line in an inline block of no width", () =>
    each(["lineboundary"], WAYS,
      "<p>xy<span id=b style='display: inline-block; width: 0; word-break: break-all'>ab|cd</span>z</p>", "move", 2));
  run("lines: a line of ::before alone", () => {
    const style = "<style>#q::before { content: 'xy\\A'; white-space: pre }</style>";
    return [
      modified(`${style}<p id=o>a|b</p><p id=q>abc</p>`, "move", "forward", "line", 3),
      modified(`${style}<p id=o>ab</p><p id=q>a|bc</p>`, "move", "backward", "line", 2),
      modified(`${style}<p id=o>ab</p><p id=q>a|bc</p>`, "move", "backward", "lineboundary", 2),
    ].join("; ");
  });
  run("lines: a focus listener that goes to another column", () => {
    const lines = ["abcde1", "abcde2", "abcde3", "abcde4", "abcde5"];
    marked(`<div id=e contenteditable>${lines.join("<br>").replace("a", "a|")}</div>`);
    const host = document.getElementById("e");
    const n = nodesIn(host);
    host.blur();
    const before = `${name(document.activeElement)} ${places()}`;
    let calls = 0;
    host.addEventListener("focus", () => {
      ++calls;
      getSelection().collapse(n.abcde3, 4);
    }, { once: true });
    const steps = [];
    for (let i = 0; i < 3; ++i) {
      getSelection().modify("move", "forward", "line");
      steps.push(places());
    }
    return `${before} / ${calls} / ${steps.join(", ")}`;
  });

  fresh();
  return JSON.stringify(cases);
})();
