// Runs a case of keys that a person presses: a body, where the focus or the selection is, and the keys. Whoever plays
// the keys, a Page's input or the recorder of Chrome's, asks start() for them, waits for settled() after each and reads
// result(), a line of the events in the order in which the window sees them and of what is left.
//
// In a body, "|" is the focus of the selection and "^" its anchor, where it is another place, as in what tree() gives.
globalThis.keyCases = (() => {
  "use strict";
  const MODIFIERS = ["Shift", "Control", "Alt", "Meta"];
  const SHORT = { keydown: "down", keypress: "press", keyup: "up", selectstart: "selectstart" };
  const TYPES = [
    "keydown", "keypress", "keyup", "click", "focus", "blur", "beforeinput", "input", "change", "select", "submit",
    "reset", "invalid", "beforetoggle", "toggle", "cancel", "close", "command", "selectstart", "cut", "copy", "paste",
    "search",
  ];
  const cases = new Map();
  let current = null;
  let log = [];
  let is_late = false;

  const nameOf = (node) => {
    if (node === window) return "window";
    if (!node || node === document || node === document.body) return node ? node.nodeName.toLowerCase() : "none";
    return node.nodeType === Node.TEXT_NODE ? `"${node.data}"` : node.id || node.localName;
  };

  // The events of the modifier keys themselves say nothing here, nor do those of the window.
  const listener = (event) => {
    if (!current || !event.isTrusted || event.target === window || MODIFIERS.includes(event.key)) return;
    if (current.skip?.includes(event.type)) return;
    const more = current.describe?.(event) ?? "";
    log.push(`${SHORT[event.type] ?? event.type}:${nameOf(event.target)}${more === "" ? "" : `(${more})`}`);
    if (current.cancel?.includes(event.type)) event.preventDefault();
    current.on?.[event.type]?.(event);
  };
  for (const type of TYPES) addEventListener(type, listener, true);
  // No form of a case may leave the document.
  addEventListener("submit", (event) => event.preventDefault());

  const settled = async () => {
    await current?.still?.();
    for (let i = 0; i < 3; ++i) {
      // The second timer comes after what the frame's layout has posted.
      await new Promise((resolve) => requestAnimationFrame(() => setTimeout(() => setTimeout(resolve, 0), 0)));
    }
  };

  const textNodesOf = (root) => {
    const nodes = [];
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
    while (walker.nextNode()) nodes.push(walker.currentNode);
    return nodes;
  };

  // Takes the marks out of the text and gives the places where they were.
  const takeMarks = (root) => {
    const places = {};
    for (const text of textNodesOf(root)) {
      for (;;) {
        const offset = text.data.search(/[\^|]/);
        if (offset < 0) break;
        places[text.data[offset]] = [text, offset];
        text.deleteData(offset, 1);
      }
    }
    for (const mark of Object.keys(places)) {
      const [text] = places[mark];
      if (text.data) continue;
      const parent = text.parentNode;
      if (parent) places[mark] = [parent, [...parent.childNodes].indexOf(text)];
    }
    for (const text of textNodesOf(root)) {
      if (!text.data) text.remove();
    }
    return places;
  };

  const escaped = (text) => text.replaceAll("&", "&amp;").replaceAll("<", "&lt;").replaceAll("\u00a0", "&nbsp;")
    .replaceAll("\n", "\\n").replaceAll("\t", "\\t");

  // The children of `root` as HTML with the selection's marks, and one text apart from the next by "¦".
  const tree = (root = document.body) => {
    const selection = getSelection();
    const mark = (node, offset) => {
      const is_focus = selection.focusNode === node && selection.focusOffset === offset;
      const is_anchor = selection.anchorNode === node && selection.anchorOffset === offset;
      return is_focus ? "|" : is_anchor ? "^" : "";
    };
    const children = (node) => {
      let out = "";
      const nodes = [...node.childNodes];
      nodes.forEach((child, i) => {
        out += mark(node, i);
        if (child.nodeType === Node.TEXT_NODE) {
          if (nodes[i - 1]?.nodeType === Node.TEXT_NODE) out += "¦";
          for (let j = 0; j <= child.length; ++j) out += mark(child, j) + escaped(child.data.slice(j, j + 1));
        } else if (child.nodeType === Node.ELEMENT_NODE) {
          const attributes = [...child.attributes].map((a) => ` ${a.name}="${escaped(a.value)}"`).join("");
          out += `<${child.localName}${attributes}>`;
          if (!["br", "img", "input", "hr"].includes(child.localName)) out += `${children(child)}</${child.localName}>`;
        }
      });
      return out + mark(node, nodes.length);
    };
    return children(root);
  };

  const find = (name) => document.getElementById(name);

  const start = async (name) => {
    current = null;
    const wanted = cases.get(name);
    document.designMode = "off";
    document.activeElement?.blur();
    getSelection().removeAllRanges();
    document.body.removeAttribute("style");
    document.body.innerHTML = wanted.html;
    const places = takeMarks(document.body);
    await wanted.setup?.();
    if (wanted.focus) find(wanted.focus).focus();
    if (places["|"]) getSelection().setBaseAndExtent(...(places["^"] ?? places["|"]), ...places["|"]);
    await wanted.last?.();
    window.scrollTo(0, 0);
    await settled();
    log = [];
    is_late = false;
    current = wanted;
    return JSON.stringify(wanted.keys);
  };

  const result = () => {
    const left = [`at ${nameOf(document.activeElement)}`];
    const report = current.report?.();
    if (report !== undefined) left.push(String(report));
    current = null;
    return is_late ? "" : `${log.join(" ")} | ${left.join(", ")}`;
  };

  return {
    // Adds the cases of an object of theirs by name.
    add: (more) => {
      for (const [name, one] of Object.entries(more)) {
        if (cases.has(name)) throw new Error(`two cases are named ${name}`);
        cases.set(name, one);
      }
    },
    names: () => JSON.stringify([...cases.keys()]),
    note: (text) => log.push(text),
    // A key or a frame of the case came too late for what it is to show, as on a busy machine. The result is empty
    // then, and whoever plays the keys plays the case again.
    tooLate: () => { is_late = true; },
    start, settled, result, tree, nameOf, find,
  };
})();
