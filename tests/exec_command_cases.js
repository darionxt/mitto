// document.execCommand() and the queries beside it in a Page that a Session opened at an empty page, which
// tests/test_page_exec_command.py runs after tests/edit_command_harness.js and compares with what Chrome 157 on Windows
// gave for the same script on the same page, in tests/data/exec_command_cases.json: which commands are supported and
// enabled for a selection, what state and value they have, what a command returns, which events it fires, what it does
// in a text field, and its errors. No case needs a key or the clipboard. Its value is the record as JSON, each case's
// value or error by name.

(() => {
  const cases = {};
  const run = (name, f) => {
    if (name in cases) throw new Error(`two cases are named ${name}`);
    try {
      cases[name] = f();
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  // Those of Blink's table that a script may name.
  const COMMANDS = ["BackColor", "Bold", "Copy", "CreateLink", "Cut", "DefaultParagraphSeparator", "Delete",
    "FindString", "FontName", "FontSize", "FontSizeDelta", "ForeColor", "FormatBlock", "ForwardDelete", "HiliteColor",
    "Indent", "InsertHTML", "InsertHorizontalRule", "InsertImage", "InsertLineBreak", "InsertNewlineInQuotedContent",
    "InsertOrderedList", "InsertParagraph", "InsertText", "InsertUnorderedList", "Italic", "JustifyCenter",
    "JustifyFull", "JustifyLeft", "JustifyNone", "JustifyRight", "Outdent", "Paste", "PasteAndMatchStyle", "Print",
    "Redo", "RemoveFormat", "SelectAll", "Strikethrough", "StyleWithCSS", "Subscript", "Superscript", "Transpose",
    "Underline", "Undo", "Unlink", "Unselect", "UseCSS"];
  // Those that it names for the keys alone, and none.
  const OTHERS = ["AlignCenter", "BackwardDelete", "DeleteBackward", "DeleteToEndOfLine", "DeleteWordForward",
    "InsertBacktab", "InsertNewline", "InsertTab", "MoveLeft", "MoveWordRight", "PasteAsMarkup", "PasteGlobalSelection",
    "ScrollPageForward", "SelectWord", "ToggleBold", "Yank", "Heading", "Save", "Open", "SaveAs", "CreateBookmark",
    "contentReadOnly", "enableObjectResizing", "insertBrOnReturn", "", " Bold", "Bold "];
  const WITH_NO_STYLE = ["Copy", "Cut", "DefaultParagraphSeparator", "Delete", "ForwardDelete", "InsertHTML",
    "InsertLineBreak", "InsertNewlineInQuotedContent", "InsertParagraph", "InsertText", "Paste", "PasteAndMatchStyle",
    "Redo", "SelectAll", "StyleWithCSS", "Undo", "Unselect", "UseCSS"];

  // A frame whose body holds `markup`, with the selection that its "^" and "|" mark, which `f` reads before it goes.
  const inFrame = (markup, f, design = false) => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    try {
      frame.focus();
      const { document: edited } = frame.contentWindow;
      if (design) edited.designMode = "on";
      edited.body.innerHTML = markup;
      const places = takeMarkers(edited.body, {});
      const selection = frame.contentWindow.getSelection();
      if (places["|"]) {
        selection.collapse(...(places["^"] ?? places["|"]));
        selection.extend(...places["|"]);
      }
      return f(edited, selection);
    } finally {
      frame.remove();
    }
  };
  const nameOf = (target) => target.id || target.localName || target.nodeName;
  // The events that commands fire in `edited`, as they come.
  const listen = (edited) => {
    const seen = [];
    for (const type of ["beforeinput", "input", "change", "select", "textInput", "beforecopy", "copy", "beforecut",
      "cut", "beforepaste", "paste", "keydown", "invalid", "search"]) {
      edited.addEventListener(type, (e) => {
        const kind = "inputType" in e ? ` ${e.inputType} ${JSON.stringify(e.data)}` : "";
        const more = [e.isTrusted ? "" : " untrusted", e.cancelable ? " cancelable" : "", e.composed ? " composed" : "",
          e.bubbles ? "" : " stays", e.isComposing ? " composing" : "", e.dataTransfer ? " dataTransfer" : "",
          e.getTargetRanges?.().length ? ` ranges ${e.getTargetRanges().length}` : ""].join("");
        seen.push(type + kind + " at " + nameOf(e.target) + more);
      }, true);
    }
    return seen;
  };
  const execute = (edited, commands) => commands.map((command) => {
    if (typeof command === "function") return command(edited);
    const [name, ...value] = command;
    return value.length ? edited.execCommand(name, false, ...value) : edited.execCommand(name);
  });
  const joined = (parts) => parts.join("; ") || "none";

  // What the queries answer.
  const enabled = (edited) => COMMANDS.filter((name) => edited.queryCommandEnabled(name)).join(" ") || "none";
  run("the commands that are supported",
    () => COMMANDS.filter((name) => document.queryCommandSupported(name)).join(" "));
  run("the names that are not",
    () => OTHERS.filter((name) => document.queryCommandSupported(name)).join() || "none is");
  run("the case of a name", () => ["inserttext", "INSERTTEXT", "InsertText", "insertHtml"].map((name) =>
    document.queryCommandSupported(name)).join());
  for (const [name, markup] of [
    ["no selection", "<div contenteditable>ab</div>"],
    ["a caret in a text", "<div>a|b</div>"],
    ["a range in a text", "<div>^ab|</div>"],
    ["a caret in an editing host", "<div contenteditable>a|b</div>"],
    ["a range in an editing host", "<div contenteditable>^ab|</div>"],
    ["a range that runs back", "<div contenteditable>|ab^</div>"],
    ["an empty editing host", "<div contenteditable>|</div>"],
    ["an editing host of a br", "<div contenteditable>|<br></div>"],
    ["an editing host of a space", "<div contenteditable> |</div>"],
    ["an editing host of an image", "<div contenteditable>|<img></div>"],
    ["an editing host of an empty block", "<div contenteditable><p>|<br></p></div>"],
    ["an editing host without boxes", "<div contenteditable style='display: none'>a|b</div>"],
    ["a caret in a host of plain text", "<div contenteditable=plaintext-only>a|b</div>"],
    ["a range in a host of plain text", "<div contenteditable=plaintext-only>^ab|</div>"],
    ["-webkit-user-modify: read-write", "<div style='-webkit-user-modify: read-write'>a|b</div>"],
    ["-webkit-user-modify: read-write-plaintext-only",
      "<div style='-webkit-user-modify: read-write-plaintext-only'>^ab|</div>"],
    ["a part that cannot be edited", "<div contenteditable>a<b contenteditable=false>c|d</b>b</div>"],
    ["a range over a part that cannot be edited", "<div contenteditable>^a<b contenteditable=false>cd</b>b|</div>"],
    ["a host in a part that cannot be edited",
      "<div contenteditable>a<b contenteditable=false>c<i contenteditable>d|e</i></b></div>"],
    ["a range out of a host", "<p>a^b</p><div contenteditable>c|d</div>"],
    ["a range into a text", "<div contenteditable>a^b</div><p>c|d</p>"],
    ["a range over two hosts", "<div contenteditable>a^b</div><div contenteditable>c|d</div>"],
    ["user-select: none in a host", "<div contenteditable style='user-select: none'>^ab|</div>"],
    ["an inert host", "<div inert contenteditable>^ab|</div>"],
    ["a table cell", "<div contenteditable><table><tr><td>a|b</td></tr></table></div>"],
    ["a button in a host", "<div contenteditable><button>a|b</button></div>"],
  ]) {
    run(`enabled with ${name}`, () => inFrame(markup, enabled));
  }
  run("enabled with designMode", () => inFrame("a|b", enabled, true));
  run("enabled with designMode and no selection", () => inFrame("ab", enabled, true));
  run("enabled with designMode and a host that is none", () =>
    inFrame("<div contenteditable=false>a|b</div>", enabled, true));
  for (const [name, commands] of [
    ["an edit", [["insertText", "x"]]],
    ["an edit and an undo", [["insertText", "x"], ["undo"]]],
    ["an edit, an undo and a redo", [["insertText", "x"], ["undo"], ["redo"]]],
    ["an edit, an undo and an edit", [["insertText", "x"], ["undo"], ["insertText", "y"]]],
    ["an edit that did nothing", [["forwardDelete"], ["forwardDelete"], ["undo"], ["undo"]]],
    ["an edit whose host is gone", [["insertText", "x"], (edited) => edited.querySelector("div").remove()]],
  ]) {
    run(`undo and redo after ${name}`, () => inFrame("<div contenteditable>a|b</div>", (edited) => {
      execute(edited, commands);
      return `${edited.queryCommandEnabled("undo")} ${edited.queryCommandEnabled("redo")}`;
    }));
  }
  run("state, indeterminate and value without a style", () => inFrame("<div contenteditable>a|b</div>", (edited) =>
    WITH_NO_STYLE.map((name) => [name, edited.queryCommandState(name), edited.queryCommandIndeterm(name),
      JSON.stringify(edited.queryCommandValue(name))].join(" ")).join("; ")));
  run("state and value of no command", () => ["", "nothing"].map((name) => [document.queryCommandEnabled(name),
    document.queryCommandState(name), document.queryCommandIndeterm(name),
    JSON.stringify(document.queryCommandValue(name))].join(" ")).join("; "));
  for (const [command, values] of [
    ["styleWithCSS", ["true", "false", "", "FALSE", "0", undefined, true, false, null]],
    ["useCSS", ["true", "false", "", "FALSE", undefined, true, false]],
    ["defaultParagraphSeparator", ["p", "div", "P", "br", "", "h1", "p", "<div>", undefined]],
  ]) {
    run(`${command} and its state`, () => inFrame("", (edited) => values.map((value) => {
      const done = edited.execCommand(command, false, value);
      return [value, done, edited.queryCommandState("styleWithCSS"), edited.queryCommandValue("styleWithCSS"),
        edited.queryCommandValue("defaultParagraphSeparator")].join("/");
    }).join(" ")));
  }

  // What a command returns, which events it fires, and what it leaves.
  const edit = (name, markup, commands, design = false) => run(name, () => inFrame(markup, (edited, selection) => {
    const events = listen(edited);
    const returned = execute(edited, commands);
    return `${returned.join()} | ${joined(events)} | ${serialize(edited.body, selection)}`;
  }, design));
  const HOST = "<div contenteditable>a|b</div>";
  edit("insertText at a caret", HOST, [["insertText", "x"]]);
  edit("insertText over a range", "<div contenteditable>a^b|c</div>", [["insertText", "x"]]);
  edit("insertText over a range that runs back", "<div contenteditable>a|b^c</div>", [["insertText", "x"]]);
  edit("insertText of nothing", HOST, [["insertText", ""]]);
  edit("insertText of nothing over a range", "<div contenteditable>a^b|c</div>", [["insertText", ""]]);
  edit("insertText without a value", HOST, [["insertText"]]);
  edit("insertText of null", HOST, [["insertText", null]]);
  edit("insertText of a number", HOST, [["insertText", 12]]);
  edit("insertText of a line feed", HOST, [["insertText", "\n"]]);
  edit("insertText of two lines", HOST, [["insertText", "x\ny"]]);
  edit("insertText of Windows' line end", HOST, [["insertText", "x\r\ny"]]);
  edit("insertText of a tab", HOST, [["insertText", "x\ty"]]);
  edit("insertText of spaces", HOST, [["insertText", "  "], ["insertText", " "]]);
  edit("insertText of a no-break space", HOST, [["insertText", "\u00a0"]]);
  edit("insertText of an emoji", HOST, [["insertText", "\u{1f600}"], ["delete"]]);
  edit("insertText twice", HOST, [["insertText", "x"], ["insertText", "y"], ["undo"]]);
  edit("insertText in a text", "<div>a|b</div>", [["insertText", "x"]]);
  edit("insertText without a selection", "<div contenteditable>ab</div>", [["insertText", "x"]]);
  edit("insertText in an empty host", "<div contenteditable>|</div>", [["insertText", "x"]]);
  edit("insertText in a host of plain text", "<div contenteditable=plaintext-only>a|b</div>", [["insertText", "x\ny"]]);
  edit("insertText in designMode", "a|b", [["insertText", "x"]], true);
  edit("insertText in a host in a host", "<div id=o contenteditable>a<b id=i contenteditable>c|d</b></div>",
    [["insertText", "x"]]);
  edit("insertText in a host in a part that cannot be edited",
    "<div id=o contenteditable>a<p contenteditable=false>c<b id=i contenteditable>d|e</b></p></div>",
      [["insertText", "x"]]);
  edit("insertText over a part that cannot be edited",
    "<div contenteditable>^a<b contenteditable=false>c</b>|b</div>", [["insertText", "x"]]);
  edit("insertText out of a host", "<p>a^b</p><div contenteditable>c|d</div>", [["insertText", "x"]]);
  edit("insertText into a text", "<div contenteditable>a^b</div><p>c|d</p>", [["insertText", "x"]]);
  edit("insertText over two hosts", "<div contenteditable>a^b</div><div contenteditable>c|d</div>",
    [["insertText", "x"]]);
  edit("insertText beside a link", "<div contenteditable><a href=#>ab|</a></div>", [["insertText", "x"]]);
  edit("insertText before a link", "<div contenteditable><a href=#>|ab</a></div>", [["insertText", "x"]]);
  edit("insertText in a button in a host", "<div contenteditable><button>a|b</button></div>", [["insertText", "x"]]);
  edit("insertParagraph", HOST, [["insertParagraph"]]);
  edit("insertParagraph over a range", "<div contenteditable>a^b|c</div>", [["insertParagraph"]]);
  edit("insertParagraph after another separator", HOST, [["defaultParagraphSeparator", "p"], ["insertParagraph"]]);
  edit("insertParagraph in a host of plain text", "<div contenteditable=plaintext-only>a|b</div>",
    [["insertParagraph"]]);
  edit("insertParagraph in an inline host", "<span contenteditable>a|b</span>", [["insertParagraph"]]);
  edit("insertParagraph in a text", "<div>a|b</div>", [["insertParagraph"]]);
  edit("insertLineBreak", HOST, [["insertLineBreak"]]);
  edit("insertLineBreak at the end", "<div contenteditable>ab|</div>", [["insertLineBreak"], ["insertText", "x"]]);
  edit("insertLineBreak in a host of plain text", "<div contenteditable=plaintext-only>ab|</div>",
    [["insertLineBreak"]]);
  edit("insertLineBreak in a pre", "<pre contenteditable>ab|</pre>", [["insertLineBreak"]]);
  edit("insertNewlineInQuotedContent in a quote", "<div contenteditable><blockquote type=cite>a|b</blockquote></div>",
    [["insertNewlineInQuotedContent"]]);
  edit("insertNewlineInQuotedContent in no quote", HOST, [["insertNewlineInQuotedContent"]]);
  edit("insertNewlineInQuotedContent in a host of plain text",
    "<div contenteditable=plaintext-only>a|b</div>", [["insertNewlineInQuotedContent"]]);
  edit("delete at a caret", HOST, [["delete"]]);
  edit("delete at the start", "<div contenteditable>|ab</div>", [["delete"]]);
  edit("delete in an empty host", "<div contenteditable>|</div>", [["delete"]]);
  edit("delete in a host of a br", "<div contenteditable>|<br></div>", [["delete"]]);
  edit("delete of all", "<div contenteditable>^ab|</div>", [["delete"]]);
  edit("delete of the last character", "<div contenteditable>a|</div>", [["delete"]]);
  edit("delete over a range", "<div contenteditable>a^b|c</div>", [["delete"]]);
  edit("delete of a text", "<div>^ab|</div>", [["delete"]]);
  edit("delete of an image", "<div contenteditable>a<img>|b</div>", [["delete"]]);
  edit("delete of a part that cannot be edited", "<div contenteditable>a<b contenteditable=false>c</b>|b</div>",
    [["delete"]]);
  edit("delete between two blocks", "<div contenteditable><p>a</p><p>|b</p></div>", [["delete"]]);
  edit("delete at the start of a list", "<div contenteditable><ul><li>|a</li></ul></div>", [["delete"], ["delete"]]);
  edit("delete after a table", "<div contenteditable><table><tbody><tr><td>a</td></tr></tbody></table>|b</div>",
    [["delete"], ["delete"]]);
  edit("delete at the start of an inner host", "<div id=o contenteditable>a<p id=i contenteditable>|b</p></div>",
    [["delete"]]);
  edit("forwardDelete at a caret", HOST, [["forwardDelete"]]);
  edit("forwardDelete at the end", "<div contenteditable>ab|</div>", [["forwardDelete"]]);
  edit("forwardDelete in an empty host", "<div contenteditable>|</div>", [["forwardDelete"]]);
  edit("forwardDelete over a range", "<div contenteditable>a^b|c</div>", [["forwardDelete"]]);
  edit("forwardDelete between two blocks", "<div contenteditable><p>a|</p><p>b</p></div>", [["forwardDelete"]]);
  edit("forwardDelete of a text", "<div>^ab|</div>", [["forwardDelete"]]);
  edit("selectAll in a host", "<p>c</p><div contenteditable>a|b</div>", [["selectAll"]]);
  edit("selectAll in a text", "<p>c</p><div>a|b</div>", [["selectAll"]]);
  edit("selectAll without a selection", "<p>c</p><div contenteditable>ab</div>", [["selectAll"]]);
  edit("selectAll in an empty host", "<p>c</p><div contenteditable>|</div>", [["selectAll"]]);
  edit("unselect in a host", HOST, [["unselect"]]);
  edit("unselect of a text", "<div>^ab|</div>", [["unselect"]]);
  edit("undo with nothing to undo", HOST, [["undo"], ["redo"]]);
  edit("undo and redo", HOST, [["insertText", "x"], ["undo"], ["redo"], ["undo"]]);
  edit("undo of what was typed after a caret moved", HOST, [["insertText", "x"], (edited) => {
    edited.getSelection().modify("move", "forward", "character");
  }, ["insertText", "y"], ["undo"], ["undo"]]);
  edit("undo of a text and a paragraph", HOST,
    [["insertText", "x"], ["insertParagraph"], ["insertText", "y"], ["undo"], ["undo"]]);
  edit("undo of deletions", "<div contenteditable>abc|</div>", [["delete"], ["delete"], ["undo"]]);
  edit("undo of a deleted range", "<div contenteditable>a^bc|</div>", [["delete"], ["undo"]]);
  edit("undo of a deletion after a text", HOST, [["insertText", "xy"], ["delete"], ["undo"], ["undo"]]);
  edit("undo with the selection in another host",
    "<div id=a contenteditable>a|b</div><div id=b contenteditable>c</div>",
    [["insertText", "x"], (edited) => { edited.getSelection().collapse(edited.getElementById("b"), 0); }, ["undo"]]);
  edit("undo after a script changed the text", HOST,
    [["insertText", "x"], (edited) => { edited.querySelector("div").textContent = "new"; }, ["undo"]]);
  edit("copy, cut and paste without activation", "<div contenteditable>^ab|</div>",
    [["copy"], ["cut"], ["paste"], ["pasteAndMatchStyle"]]);
  edit("insertHTML of a text", HOST, [["insertHTML", "x y"]]);
  edit("insertHTML of nothing", HOST, [["insertHTML", ""]]);
  edit("insertHTML of nothing over a range", "<div contenteditable>a^b|c</div>", [["insertHTML", ""]]);
  edit("insertHTML in a host of plain text", "<div contenteditable=plaintext-only>a|b</div>",
    [["insertHTML", "<b>x</b><br>y"]]);
  edit("insertHTML in a text", "<div>a|b</div>", [["insertHTML", "x"]]);
  edit("no command", HOST, [["nothing"], [""], ["MoveLeft"], ["insertNewline"]]);

  // Listeners.
  const during = (name, type, listener, commands = [["insertText", "x"]]) => run(name, () =>
    inFrame("<div contenteditable>a|b</div><p>c</p>", (edited, selection) => {
      const events = listen(edited);
      edited.addEventListener(type, (e) => events.push(`listener ${listener(e, edited)}`));
      const returned = execute(edited, commands);
      return `${returned.join()} | ${joined(events)} | ${serialize(edited.body, selection)}`;
    }));
  during("a listener that cancels input", "input", (e) => { e.preventDefault(); return e.defaultPrevented; });
  during("a listener of beforeinput", "beforeinput", (e) => { e.preventDefault(); return "cancels"; });
  during("a command in a listener of input", "input", (e, edited) => edited.execCommand("insertText", false, "y"));
  during("a query in a listener of input", "input", (e, edited) =>
    ["insertText", "undo", "redo"].map((name) => edited.queryCommandEnabled(name)).join());
  during("an undo in a listener of input", "input", (e, edited) => edited.execCommand("undo"));
  during("a listener of input that removes the host", "input",
    (e, edited) => { edited.querySelector("div").remove(); return "removes"; });
  during("a listener of input that moves the caret", "input", (e, edited) => {
    edited.getSelection().collapse(edited.querySelector("p"), 0);
    return "moves";
  }, [["insertText", "x"], ["insertText", "y"]]);
  during("a listener of selectionchange", "selectionchange", () => "at once");
  during("a listener of DOMNodeInserted", "DOMNodeInserted", () => "runs");
  run("a command in another document's listener", () => inFrame(HOST, (edited) => {
    const input = document.createElement("input");
    document.body.append(input);
    try {
      let inner;
      edited.addEventListener("input", () => {
        input.focus();
        inner = document.execCommand("insertText", false, "z");
      });
      const outer = edited.execCommand("insertText", false, "x");
      return `${outer} ${inner} ${input.value} ${edited.body.innerHTML}`;
    } finally {
      input.remove();
    }
  }));

  // Errors, and documents that no frame shows.
  const xml = new DOMParser().parseFromString("<a/>", "application/xml");
  const xhtml = new DOMParser().parseFromString('<html xmlns="http://www.w3.org/1999/xhtml"/>',
    "application/xhtml+xml");
  for (const [name, target] of [["an XML document", xml], ["an XHTML document", xhtml]]) {
    run(`execCommand of ${name}`, () => target.execCommand("insertText", false, "x"));
    for (const query of ["Supported", "Enabled", "State", "Indeterm", "Value"]) {
      run(`queryCommand${query} of ${name}`, () => JSON.stringify(target[`queryCommand${query}`]("insertText")));
    }
  }
  run("a document without a frame", () => {
    const other = document.implementation.createHTMLDocument("");
    return [other.execCommand("insertText", false, "x"), other.queryCommandSupported("insertText"),
      other.queryCommandEnabled("insertText"), other.queryCommandState("bold"),
      JSON.stringify(other.queryCommandValue("defaultParagraphSeparator"))].join();
  });
  run("no argument", () => document.execCommand());
  run("the methods' lengths", () => ["execCommand", "queryCommandSupported", "queryCommandEnabled", "queryCommandState",
    "queryCommandIndeterm", "queryCommandValue"].map((name) => document[name].length).join());

  // Text fields.
  const field = (name, markup, commands, [start, end, direction] = [], after = () => "") => run(name, () => {
    const div = document.createElement("div");
    div.innerHTML = markup;
    document.body.append(div);
    try {
      const control = div.firstElementChild;
      control.focus();
      if (start !== undefined) control.setSelectionRange(start, end ?? start, direction);
      const events = listen(div);
      const returned = commands.map((command) => typeof command === "function" ? command(control, div)
        : command.length > 1 ? document.execCommand(command[0], false, command[1]) : document.execCommand(command[0]));
      let selected = "";
      try {
        selected = `${control.selectionStart},${control.selectionEnd},${control.selectionDirection}`;
      } catch (e) {
        selected = e.name;
      }
      const invalid = [];
      for (const key in control.validity) if (key !== "valid" && control.validity[key]) invalid.push(key);
      return [returned.join(), joined(events), JSON.stringify(control.value), selected, invalid.join() || "valid",
        after(control, div)].join(" | ");
    } finally {
      div.remove();
    }
  });
  const blur = (control) => { control.blur(); return "blur"; };
  const enabledIn = (control) => enabled(document);
  field("a field, a text at the caret", "<input value=ab>", [["insertText", "x"]], [1]);
  field("a field, a text over a range", "<input value=abc>", [["insertText", "x"]], [1, 2]);
  field("a field, a text over a range that runs back", "<input value=abc>", [["insertText", "x"]], [1, 2, "backward"]);
  field("a field, nothing over a range", "<input value=abc>", [["insertText", ""]], [1, 2]);
  field("a field, nothing at the caret", "<input value=abc>", [["insertText", ""]], [1]);
  field("a field, two lines", "<input value=ab>", [["insertText", "x\ny"]], [1]);
  field("a field, line ends of each kind", "<input value=ab>", [["insertText", "1\r2\r\n3\n\n4"]], [1]);
  field("a field, a tab", "<input value=ab>", [["insertText", "x\ty"]], [1]);
  field("a field, spaces", "<input value=ab>", [["insertText", "  "]], [2]);
  field("a field without focus", "<input value=ab>",
    [(control) => { control.blur(); return ""; }, ["insertText", "x"]], [1]);
  field("a field, maxlength", "<input value=ab maxlength=3>", [["insertText", "xyz"]], [1]);
  field("a field, maxlength reached", "<input value=abc maxlength=3>", [["insertText", "x"]], [1]);
  field("a field, maxlength over a range", "<input value=abc maxlength=3>", [["insertText", "xyz"]], [1, 3]);
  field("a field, maxlength exceeded before", "<input value=abcdef maxlength=3>", [["insertText", "xyz"]], [1, 2]);
  field("a field, maxlength and an emoji", "<input value=ab maxlength=3>", [["insertText", "\u{1f600}"]], [1]);
  field("a field, maxlength=0", "<input maxlength=0>", [["insertText", "x"]], [0]);
  field("a field, minlength", "<input minlength=3>", [["insertText", "x"]], [0]);
  field("a field, minlength after a deletion", "<input value=abcd minlength=4>", [["delete"]], [4]);
  field("a field, pattern and required", "<input pattern=b+ required>", [["insertText", "a"], ["delete"]], [0]);
  field("a field, insertParagraph", "<input value=ab>", [["insertParagraph"]], [1]);
  field("a field, insertLineBreak", "<input value=ab>", [["insertLineBreak"]], [1]);
  field("a field, insertParagraph over a range", "<input value=abc>", [["insertParagraph"]], [1, 2]);
  field("a field, delete", "<input value=ab>", [["delete"]], [1]);
  field("a field, delete at the start", "<input value=ab>", [["delete"]], [0]);
  field("a field, delete of all", "<input value=ab>", [["delete"]], [0, 2]);
  field("an empty field, delete", "<input>", [["delete"], ["forwardDelete"]], [0]);
  field("a field, delete of an accent", "<input value='ae\u0301'>", [["delete"]], [3]);
  field("a field, delete of an emoji", "<input value='a\u{1f469}\u200d\u{1f469}\u200d\u{1f467}'>", [["delete"]], [9]);
  field("a field, forwardDelete", "<input value=ab>", [["forwardDelete"]], [1]);
  field("a field, forwardDelete at the end", "<input value=ab>", [["forwardDelete"]], [2]);
  field("a field, forwardDelete of an accent", "<input value='ae\u0301b'>", [["forwardDelete"]], [1]);
  field("a field, selectAll", "<input value=ab>", [["selectAll"]], [1]);
  field("an empty field, selectAll", "<input>", [["selectAll"]], [0]);
  field("a field, unselect", "<input value=ab>", [["unselect"]], [0, 2]);
  field("a field, insertHTML", "<input value=ab>", [["insertHTML", "<b>x</b><br>y"]], [1]);
  field("a field, copy, cut and paste", "<input value=ab>", [["copy"], ["cut"], ["paste"]], [0, 2]);
  field("a field, undo and redo", "<input value=ab>", [["insertText", "x"], ["undo"], ["redo"]], [1]);
  field("a field, undo of all", "<input value=ab>",
    [["insertText", "x"], ["insertText", "y"], ["delete"], ["undo"], ["undo"]], [1]);
  field("a field, undo after a script set its value", "<input value=ab>",
    [["insertText", "x"], (control) => { control.value = "new"; return ""; }, ["undo"]], [1]);
  field("a field, undo after a script set the same value", "<input value=ab>",
    [["insertText", "x"], (control) => { control.value = "axb"; return ""; }, ["undo"]], [1]);
  field("two fields, undo", "<input value=ab><input id=second value=cd>", [["insertText", "x"], (control, div) => {
    div.lastElementChild.focus();
    div.lastElementChild.setSelectionRange(1, 1);
    return "";
  }, ["insertText", "y"], ["undo"], ["undo"]], [1],
    (control, div) => `${div.lastElementChild.value} ${nameOf(document.activeElement)}`);
  field("a field, change", "<input value=ab>", [["insertText", "x"], blur], [1]);
  field("a field, change to the same", "<input value=ab>", [["insertText", "x"], ["delete"], blur], [1]);
  field("a field, change after an undo", "<input value=ab>", [["insertText", "x"], ["undo"], blur], [1]);
  field("a field, change after a script set the value", "<input value=ab>",
    [["insertText", "x"], (control) => { control.value = "new"; return ""; }, blur], [1]);
  field("a field, its attribute", "<input value=ab>", [["insertText", "x"]], [1],
    (control) => control.getAttribute("value"));
  field("a read-only field", "<input value=ab readonly>", [["insertText", "x"], ["delete"], ["selectAll"]], [1],
    enabledIn);
  field("a disabled field", "<input value=ab disabled>", [["insertText", "x"]], [1], enabledIn);
  field("a field, what is enabled at a caret", "<input value=ab>", [], [1], enabledIn);
  field("a field, what is enabled over a range", "<input value=ab>", [], [0, 2], enabledIn);
  field("an empty field, what is enabled", "<input>", [], [0], enabledIn);
  field("a password, what is enabled", "<input type=password value=ab>", [], [0, 2], enabledIn);
  field("a password", "<input type=password value=ab>", [["insertText", "x y"], ["delete"]], [1]);
  field("a search field", "<input type=search value=ab>", [["insertText", "x"], ["insertParagraph"]], [1]);
  field("a telephone number", "<input type=tel value=12>", [["insertText", "a\nb"]], [1]);
  field("a URL", "<input type=url>", [["insertText", " a b "]]);
  field("an e-mail address", "<input type=email>", [["insertText", " a@b "]]);
  field("e-mail addresses", "<input type=email multiple>", [["insertText", " a@b , c "]]);
  for (const text of ["12", "1a2", "-1.5e3", "--1", "1.2.3", "+5", "\uff11\uff12", " 7 ", "e", "1e"]) {
    field(`a number, ${JSON.stringify(text)}`, "<input type=number>", [["insertText", text]]);
  }
  field("a number, a minus after it", "<input type=number value=12>", [["insertText", "-"]]);
  field("a number, a letter", "<input type=number value=12>", [["insertText", "x"], ["delete"]]);
  field("a number, step and range", "<input type=number min=3 max=9 step=2>", [["insertText", "10"]]);
  for (const type of ["date", "time", "color", "range", "checkbox", "button", "file"]) {
    field(`an input of the type ${type}`, `<input type=${type}>`, [["insertText", "1"], ["delete"], ["selectAll"]]);
  }
  field("a select", "<select><option>a<option>b</select>", [["insertText", "b"]]);
  field("a textarea, a text", "<textarea>ab</textarea>", [["insertText", "x"]], [1]);
  field("a textarea, two lines", "<textarea>ab</textarea>", [["insertText", "x\ny"]], [1]);
  field("a textarea, line ends of each kind", "<textarea>ab</textarea>", [["insertText", "1\r2\r\n3\n\n4"]], [1]);
  field("a textarea, a tab", "<textarea>ab</textarea>", [["insertText", "\t"]], [1]);
  field("a textarea, insertParagraph", "<textarea>ab</textarea>", [["insertParagraph"]], [1]);
  field("a textarea, insertParagraph at the end", "<textarea>ab</textarea>",
    [["insertParagraph"], ["insertText", "x"]], [2]);
  field("a textarea, insertLineBreak", "<textarea>ab</textarea>", [["insertLineBreak"]], [2]);
  field("a textarea, delete of a line feed", "<textarea>a\nb</textarea>", [["delete"]], [2]);
  field("a textarea, delete of the last line feed", "<textarea>a\n</textarea>", [["delete"]], [2]);
  field("a textarea, forwardDelete of a line feed", "<textarea>a\nb</textarea>", [["forwardDelete"]], [1]);
  field("a textarea, delete of two lines", "<textarea>a\nb\nc</textarea>", [["delete"]], [1, 4]);
  field("a textarea, maxlength", "<textarea maxlength=4>ab</textarea>", [["insertText", "x\nyz"]], [1]);
  field("a textarea, maxlength and line feeds", "<textarea maxlength=4>a\nb</textarea>",
    [["insertParagraph"], ["insertParagraph"]], [3]);
  field("a textarea, undo", "<textarea>ab</textarea>",
    [["insertText", "x"], ["insertParagraph"], ["insertText", "y"], ["undo"], ["undo"]], [1]);
  field("a textarea, insertHTML", "<textarea>ab</textarea>", [["insertHTML", "<p>x</p><p>y</p>"]], [1]);
  field("a textarea, selectAll", "<textarea>a\nb</textarea>", [["selectAll"]], [1]);
  field("a textarea, change", "<textarea>ab</textarea>", [["insertText", "x"], blur], [1]);
  field("a textarea, wrap=hard", "<textarea wrap=hard cols=2>ab</textarea>", [["insertText", "x\ny"]], [1]);
  run("the default value after an edit", () => {
    const area = document.createElement("textarea");
    area.defaultValue = "ab";
    document.body.append(area);
    try {
      area.focus();
      document.execCommand("insertText", false, "x");
      const edited = [area.value, area.defaultValue, area.textLength].join();
      area.defaultValue = "new";
      return edited + " " + area.value;
    } finally {
      area.remove();
    }
  });

  return JSON.stringify(cases);
})()
