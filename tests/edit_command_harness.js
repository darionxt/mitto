// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Runs one of Blink's tests of a command of document.execCommand(): puts markup in the body of a frame, with its
// selection from a "^", the anchor, and a "|", the focus, runs commands, and gives the markup that is left with the
// selection in it, as Blink's assert_selection() does. A case with `texts` has "¦" between two texts that are side by
// side, which Blink's does not show.
//
// Upstream: third_party/blink/web_tests/editing/assert_selection.js

const VOID_ELEMENTS = new Set([
  "area", "base", "br", "col", "command", "embed", "hr", "img", "input", "keygen", "link", "meta", "param", "source",
  "track", "wbr",
]);

const isCharacterData = (node) => node.nodeType === Node.TEXT_NODE || node.nodeType === Node.COMMENT_NODE;

// Takes the markers out of `parent`, and gives where they were. A text of nothing else goes with them.
function takeMarkers(parent, places) {
  let index = 0;
  for (const child of Array.from(parent.childNodes)) {
    if (!isCharacterData(child)) {
      takeMarkers(child, places);
      ++index;
      continue;
    }
    const text = child.nodeValue;
    const left = text.replace("^", "").replace("|", "");
    for (const [marker, other] of ["^|", "|^"]) {
      const at = text.indexOf(marker);
      if (at < 0) continue;
      const before = text.indexOf(other);
      const offset = at - (before >= 0 && before < at ? 1 : 0);
      places[marker] = left ? [child, offset] : [parent, index];
    }
    child.nodeValue = left;
    if (left) {
      ++index;
    } else {
      child.remove();
    }
  }
  return places;
}

function serialize(parent, selection, showsTexts) {
  const { anchorNode, anchorOffset, focusNode, focusOffset } = selection;
  const markerAt = (node, offset) => {
    if (node === focusNode && offset === focusOffset) return "|";
    return node === anchorNode && offset === anchorOffset ? "^" : "";
  };
  const textOf = (node) => {
    let text = "";
    for (let offset = 0; offset <= node.length; ++offset) {
      text += markerAt(node, offset) + node.nodeValue.charAt(offset);
    }
    return text;
  };
  const markupOf = (element) => {
    const name = element.tagName.toLowerCase();
    const attributes = Array.from(element.attributes)
      .sort((one, other) => one.name.localeCompare(other.name))
      .map(({ name, value }) => {
        if (value === "") return ` ${name}`;
        const escaped = value.replace(/&/g, "&amp;").replace(/"/g, "&quot;").replace(/'/g, "&apos;");
        return ` ${name}="${escaped}"`;
      });
    const start = `<${name}${attributes.join("")}>`;
    return !element.firstChild && VOID_ELEMENTS.has(name) ? start : `${start}${childrenOf(element)}</${name}>`;
  };
  const childrenOf = (node) => {
    let markup = "";
    let index = 0;
    for (const child of node.childNodes) {
      if (showsTexts && [child, child.previousSibling].every((one) => one?.nodeType === Node.TEXT_NODE)) markup += "¦";
      markup += markerAt(node, index) + (isCharacterData(child) ? textOf(child) : markupOf(child));
      ++index;
    }
    return markup + markerAt(node, index);
  };
  return childrenOf(parent);
}

function runEditCommandCase({ input, commands, texts }) {
  const frame = document.createElement("iframe");
  document.body.append(frame);
  frame.focus();
  const { document: edited } = frame.contentWindow;
  edited.body.innerHTML = input;
  const places = takeMarkers(edited.body, {});
  const selection = frame.contentWindow.getSelection();
  if (places["|"]) {
    selection.collapse(...(places["^"] ?? places["|"]));
    selection.extend(...places["|"]);
  }
  for (const [name, value] of commands) {
    edited.execCommand(name, false, value);
  }
  const result = serialize(edited.body, selection, texts);
  frame.remove();
  return result;
}
