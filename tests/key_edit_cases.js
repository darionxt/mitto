// What typing does to an editing host: key_case_harness.js says what a case is.
keyCases.add((() => {
  "use strict";
  const { find, tree, nameOf } = keyCases;
  const KEYS = ["keydown", "keypress", "keyup", "selectstart"];
  const describe = (event) => {
    if (event.type !== "beforeinput" && event.type !== "input") return "";
    const data = event.data === null ? "" : `:${event.data}`;
    const ranges = event.type === "input" ? "" : event.getTargetRanges().map((r) =>
      ` ${nameOf(r.startContainer)}@${r.startOffset}${r.collapsed ? "" : `-${nameOf(r.endContainer)}@${r.endOffset}`}`);
    return `${event.inputType}${data}${ranges}${event.cancelable || event.type === "input" ? "" : "!"}`;
  };
  const one = (html, keys, more = {}) =>
    ({ html, keys, skip: KEYS, describe, report: () => tree(find("e")), ...more });
  const host = (inside, keys, more) => one(`<div id="e" contenteditable>${inside}</div>`, keys, more);
  const shadow = (html) =>
    ({ setup: () => { find("s").attachShadow({ mode: "open" }).innerHTML = html; } });
  const lines = (inside, keys) =>
    one(`<div id="e" contenteditable style="font: 20px/20px Arial; width: 400px">${inside}</div>`, keys);
  const plain = (inside, keys, more) =>
    one(`<div id="e" contenteditable="plaintext-only">${inside}</div>`, keys, more);
  const pre = (inside, keys, more) =>
    one(`<div id="e" contenteditable style="white-space: pre-wrap">${inside}</div>`, keys, more);

  return {
    // Text.
    "typing in a text": host("ab|c", ["x", "y"]),
    "typing in an empty editing host": host("|", ["x", "y"]),
    "typing before a br alone": host("|<br>", ["x"]),
    "typing in an empty paragraph": host("<p>a</p><p>|<br></p>", ["x"]),
    "typing at the end of an inline element": host("a<b>b|</b>c", ["x"]),
    "typing at the start of an inline element": host("a<b>|b</b>c", ["x"]),
    "typing behind a link": host(`a<a href="#">b|</a>`, ["x"]),
    "typing before a link": host(`<a href="#">|b</a>a`, ["x"]),
    "typing over a range": host("a^bc|d", ["x"]),
    "typing over a range of two paragraphs": host("<p>a^b</p><p>c|d</p>", ["x"]),
    "typing over a range of an inline element": host("a<b>^b|</b>c", ["x"]),
    "typing over all of a paragraph in an inline element": host("<p><b>^ab|</b></p>", ["x"]),
    "typing capitals": host("|", ["Shift+a", "Shift+1"]),
    "typing a space": host("a|", ["Space"]),
    "typing two spaces and a letter": host("a|", ["Space", "Space", "b"]),
    "typing a space between letters": host("a|b", ["Space"]),
    "typing a space at the start": host("|a", ["Space"]),
    "typing a space beside a space": host("a |b", ["Space"]),
    "typing spaces in a text that keeps them": pre("a|", ["Space", "Space", "b"]),
    "typing in a document in design mode": one("<p>a|b</p>", ["x"],
      { setup: () => { document.designMode = "on"; }, report: () => tree() }),
    "typing in a text that is not editable": one("<p>a|b</p>", ["x"], { report: () => tree() }),
    "typing at an image": host(`a<img>|`, ["x"]),
    "typing beside what is not editable": host(`<span contenteditable="false">n</span>|`, ["x"]),
    "a canceled beforeinput of a letter": host("a|", ["x"], { cancel: ["beforeinput"] }),
    "a canceled keydown of a letter": host("a|", ["x"], { skip: [], cancel: ["keydown"] }),
    "a canceled keypress of a letter": host("a|", ["x"], { skip: [], cancel: ["keypress"] }),
    "the events of a letter": host("a|", ["x"], { skip: [] }),
    "a listener of beforeinput that changes the text": host("a|", ["x"],
      { on: { beforeinput: () => { find("e").textContent = "b"; } } }),
    "a letter with Control and with Alt": host("a|", ["Control+j", "Alt+j"]),
    "a letter with Control and Alt": host("a|", ["Control+Alt+j"]),

    // Enter.
    "Enter in a text": host("ab|cd", ["Enter"]),
    "Enter at the end of a text": host("ab|", ["Enter", "x"]),
    "Enter at the start of a text": host("|ab", ["Enter"]),
    "Enter in an empty editing host": host("|", ["Enter"]),
    "Enter in a paragraph": host("<p>ab|cd</p>", ["Enter"]),
    "Enter at the end of a paragraph": host("<p>ab|</p>", ["Enter", "x"]),
    "Enter at the start of a paragraph": host("<p>|ab</p>", ["Enter"]),
    "Enter at the end of a heading": host("<h1>ab|</h1>", ["Enter", "x"]),
    "Enter in a heading": host("<h1>a|b</h1>", ["Enter"]),
    "Enter in an inline element": host("<p>a<b>b|c</b>d</p>", ["Enter"]),
    "Enter in an element with an ID": host(`<p id="p">a|b</p>`, ["Enter"]),
    "Enter in a list item": host("<ul><li>a|b</li></ul>", ["Enter"]),
    "Enter in an empty list item": host("<ul><li>a</li><li>|<br></li></ul>", ["Enter"]),
    "Enter in an empty list item between others": host("<ul><li>a</li><li>|<br></li><li>b</li></ul>", ["Enter"]),
    "Enter in a quotation": host("<blockquote>a|b</blockquote>", ["Enter"]),
    "Enter in a table cell": host("<table><tbody><tr><td>a|b</td></tr></tbody></table>", ["Enter"]),
    "Enter in a pre": host("<pre>a|b</pre>", ["Enter"]),
    "Enter over a range": host("<p>a^b</p><p>c|d</p>", ["Enter"]),
    "Enter in an inline editing host": one(`<span id="e" contenteditable>a|b</span>`, ["Enter"]),
    "Enter where paragraphs are p": host("ab|cd", ["Enter"], {
      setup: () => { document.execCommand("defaultParagraphSeparator", false, "p"); },
    }),
    "Shift and Enter in a text": host("ab|cd", ["Shift+Enter"],
      { setup: () => { document.execCommand("defaultParagraphSeparator", false, "div"); } }),
    "Shift and Enter at the end of a text": host("ab|", ["Shift+Enter", "x"]),
    "Shift and Enter in a paragraph": host("<p>ab|</p>", ["Shift+Enter"]),
    "Enter in a text that keeps its line breaks": pre("a|b", ["Enter"]),
    "Shift and Enter in a text that keeps its line breaks": pre("a|b", ["Shift+Enter"]),
    "Control and Enter": host("a|b", ["Control+Enter"]),
    "a canceled beforeinput of Enter": host("a|b", ["Enter"], { cancel: ["beforeinput"] }),

    // Backspace and Delete.
    "Backspace in a text": host("abc|d", ["Backspace", "Backspace"]),
    "Delete in a text": host("a|bcd", ["Delete", "Delete"]),
    "Backspace of the only letter": host("a|", ["Backspace", "x"]),
    "Backspace of the only letter of a paragraph": host("<p>a</p><p>b|</p>", ["Backspace"]),
    "Backspace at the start of an editing host": host("|a", ["Backspace"]),
    "Delete at the end of an editing host": host("a|", ["Delete"]),
    "Backspace in an empty editing host": host("|", ["Backspace"]),
    "Backspace of a range": host("a^bc|d", ["Backspace"]),
    "Delete of a range of two paragraphs": host("<p>a^b</p><p>c|d</p>", ["Delete"]),
    "Delete of all": host("<p>^ab</p><p>cd|</p>", ["Delete"]),
    "Control and A and Backspace": host("<p>a|b</p><p>cd</p>", ["Control+a", "Backspace"]),
    "Backspace at the start of a paragraph": host("<p>ab</p><p>|cd</p>", ["Backspace"]),
    "Delete at the end of a paragraph": host("<p>ab|</p><p>cd</p>", ["Delete"]),
    "Backspace of an empty paragraph": host("<p>ab</p><p>|<br></p>", ["Backspace"]),
    "Backspace behind an empty paragraph": host("<p><br></p><p>|cd</p>", ["Backspace"]),
    "Backspace of a heading into a paragraph": host("<p>ab</p><h1>|cd</h1>", ["Backspace"]),
    "Backspace of a br": host("a<br>|b", ["Backspace"]),
    "Backspace of an image": host("a<img>|b", ["Backspace"]),
    "Delete of an image": host("a|<img>b", ["Delete"]),
    "Backspace of what is not editable": host(`a<span contenteditable="false">nn</span>|b`, ["Backspace"]),
    "Backspace into an inline element": host("a<b>bc</b>|d", ["Backspace"]),
    "Backspace of all of an inline element": host("a<b>b|</b>c", ["Backspace", "x"]),
    "Backspace of a pair of code units": host("a\u{1f600}|", ["Backspace"]),
    "Backspace of a combining mark": host("ae\u0301|", ["Backspace"]),
    "Delete of a letter with its mark": host("|e\u0301a", ["Delete"]),
    "Backspace of a flag": host("a\u{1f1e8}\u{1f1ed}|", ["Backspace"]),
    "Backspace of a space beside a letter": host("a b|", ["Backspace"]),
    "Backspace in the first item of a list": host("<ul><li>|a</li><li>b</li></ul>", ["Backspace"]),
    "Backspace in the second item of a list": host("<ul><li>a</li><li>|b</li></ul>", ["Backspace"]),
    "Backspace of an empty item of a list": host("<ul><li>a</li><li>|<br></li></ul>", ["Backspace"]),
    "Backspace in a quotation": host("<p>a</p><blockquote>|b</blockquote>", ["Backspace"]),
    "Backspace at the start of a table cell": host(
      "<table><tbody><tr><td>a</td><td>|b</td></tr></tbody></table>", ["Backspace"]),
    "Delete over the cells of a table": host(
      "<table><tbody><tr><td>a^b</td><td>c|d</td></tr></tbody></table>", ["Delete"]),
    "Backspace behind a table": host("<table><tbody><tr><td>a</td></tr></tbody></table>|b", ["Backspace"]),
    "Control and Backspace": host("one two three|", ["Control+Backspace"]),
    "Control and Delete": host("|one two three", ["Control+Delete"]),
    "Control and Backspace in a word": host("one tw|o", ["Control+Backspace"]),
    "Shift and Backspace": host("ab|", ["Shift+Backspace"]),
    "a canceled beforeinput of Backspace": host("ab|", ["Backspace"], { cancel: ["beforeinput"] }),
    "Backspace in a text that is styled": host(`<p>a</p><p><span style="color: red">|b</span></p>`, ["Backspace"]),
    "Backspace of the text that typing made in bold": host("<p>^ab|</p>", ["Backspace", "x"]),

    // An editing host of plain text.
    "typing in a host of plain text": plain("ab|c", ["x"]),
    "Enter in a host of plain text": plain("ab|cd", ["Enter"]),
    "Enter at the end of a host of plain text": plain("ab|", ["Enter", "x"]),
    "Shift and Enter in a host of plain text": plain("ab|cd", ["Shift+Enter"]),
    "Backspace in a host of plain text": plain("ab<br>|cd", ["Backspace"]),
    "typing over a range in a host of plain text": plain("a^b<br>c|d", ["x"]),

    // Undo and redo.
    "Control and Z of typing": host("a|", ["x", "y", "Control+z"]),
    "Control and Z of a deletion": host("abc|", ["Backspace", "Backspace", "Control+z"]),
    "Control and Z of Enter": host("<p>a|b</p>", ["Enter", "Control+z"]),
    "Control and Z of typing over a range": host("a^bc|d", ["x", "Control+z", "Control+z"]),
    "Control and Y": host("a|", ["x", "Control+z", "Control+y"]),
    "Control, Shift and Z": host("a|", ["x", "Control+z", "Control+Shift+z"]),
    // On Windows a deletion by words stops at punctuation behind a space, an undone one selects nothing, and Alt and
    // Backspace undo.
    "Control and Delete before dots": lines("one |... two", ["Control+Delete"]),
    "Control and Delete before a space": lines("one| two", ["Control+Delete"]),
    "undo of Backspace and Delete": lines("abc|d", ["Backspace", "Delete", "Control+z"]),
    "undo of a deleted word": lines("one two|", ["Control+Backspace", "Control+z"]),
    "Alt and Backspace": lines("ab|", ["Backspace", "Alt+Backspace"]),
    "Alt, Shift and Backspace": lines("ab|", ["Backspace", "Alt+Backspace", "Alt+Shift+Backspace"]),
    "Control, Shift and Backspace": lines("one two|", ["Control+Shift+Backspace"]),
    "Control and Z with nothing to undo": one(`<div id="e" contenteditable>a|</div>`, ["Control+y"]),
    "typing around a move of the caret is two steps": host("a|", ["x", "ArrowLeft", "y", "Control+z"]),
    "Control and Z of a joined paragraph": host("<p>ab</p><p>|cd</p>", ["Backspace", "Control+z"]),
    "a canceled beforeinput of an undo": host("a|", ["x", "Control+z"],
      { on: { beforeinput: (event) => { if (event.inputType === "historyUndo") event.preventDefault(); } } }),

    // The clipboard, which the last of these cases left as it is.
    "Control and C, Control and V": host("a^bc|d", ["Control+c", "ArrowRight", "Control+v"]),
    "Control and X, Control and V": host("a^bc|d", ["Control+x", "Control+v"]),
    "Control and V over a range": host("a^bc|d", ["Control+c", "End", "Shift+ArrowLeft", "Control+v"]),
    "Control and V of a bold text": host("a^<b>b</b>|c", ["Control+c", "End", "Control+v"]),
    "Control, Shift and V of a bold text": host("a^<b>b</b>|c", ["Control+c", "End", "Control+Shift+v"]),
    "Control and V in a host of plain text": plain("a^bc|d", ["Control+c", "End", "Control+v"]),
    "Control and V of two paragraphs": host("<p>a^b</p><p>c|d</p>", ["Control+c", "Control+End", "Control+v"]),
    "Control and V of two lines in a host of plain text": plain("a^b<br>c|d", ["Control+c", "Control+End", "Control+v"]),
    "a canceled cut": host("a^bc|d", ["Control+x"], { cancel: ["cut"] }),
    "a canceled paste": host("a^bc|d", ["Control+c", "Control+v"], { cancel: ["paste"] }),
    "Control and C of a caret": host("ab|c", ["Control+c"]),
    "Control and X of a text that is not editable": one("<p>a^b|c</p>", ["Control+x"],
      { report: () => tree() }),

    // Tab, and the styles that keys set.
    "Tab in a document in design mode types a tab": one("<p>a|b</p>", ["Tab"],
      { setup: () => { document.designMode = "on"; }, report: () => tree() }),
    "Control and B of a range": host("a^bc|d", ["Control+b"]),
    "Control and B and a letter": host("a|", ["Control+b", "x"]),

    // A paragraph with the host of a shadow tree, whose end Chrome looks for in the flat tree.
    "Backspace of a paragraph with a shadow host":
      host(`<p>ab</p><p>|cd<span id="s">ef</span>gh</p>`, ["Backspace"], shadow("<slot></slot>")),
    "Backspace of a paragraph with a shadow host that shows its own text":
      host(`<p>ab</p><p>|cd<span id="s">ef</span>gh</p>`, ["Backspace"], shadow("x")),
    "Backspace of a paragraph with an empty shadow tree":
      host(`<p>ab</p><p>|cd<span id="s">ef</span>gh</p>`, ["Backspace"], shadow("")),
    "Delete before a paragraph with a shadow host":
      host(`<p>ab|</p><p>cd<span id="s">ef</span>gh</p>`, ["Delete"], shadow("<slot></slot>")),
    "Delete of a range into a paragraph with a shadow host":
      host(`<p>a^b</p><p>c|d<span id="s">ef</span>gh</p>`, ["Delete"], shadow("<slot></slot>")),
    "Delete of a range past a shadow host":
      host(`<p>a^b</p><p>cd<span id="s">ef</span>g|hi</p>`, ["Delete"], shadow("<slot></slot>")),
    "Backspace of a paragraph that a shadow host begins":
      host(`<p>ab</p><p><span id="s">|ef</span>gh</p>`, ["Backspace"], shadow("<slot></slot>")),
    "Backspace of a paragraph in a slot":
      host(`<p>ab</p><div id="s"><p>|cd</p></div>`, ["Backspace"], shadow("<slot></slot>")),
  };
})());
