// What keys do to a text control: key_case_harness.js says what a case is. What is left is the value with the
// selection's marks in it, and what the control says of it.
keyCases.add((() => {
  "use strict";
  const { find } = keyCases;
  const KEYS = ["keydown", "keypress", "keyup", "selectstart", "select"];
  const describe = (event) => (event.type !== "beforeinput" && event.type !== "input" ? ""
    : `${event.inputType}${event.data === null ? "" : `:${event.data}`}`);
  const FLAGS = ["badInput", "tooLong", "tooShort", "patternMismatch", "typeMismatch", "valueMissing", "stepMismatch",
    "rangeOverflow", "rangeUnderflow", "customError"];
  const say = () => {
    const field = find("a");
    const { value, selectionStart: start, selectionEnd: end, selectionDirection } = field;
    const marked = start === null || start === undefined ? value
      : start === end ? `${value.slice(0, start)}|${value.slice(start)}`
        : `${value.slice(0, start)}${selectionDirection === "backward" ? "|" : "^"}${value.slice(start, end)}` +
          `${selectionDirection === "backward" ? "^" : "|"}${value.slice(end)}`;
    const user = field.matches(":user-valid") ? " user-valid" : field.matches(":user-invalid") ? " user-invalid" : "";
    const flags = FLAGS.filter((flag) => field.validity[flag]).map((flag) => ` ${flag}`).join("");
    return `${JSON.stringify(marked)}${flags}${user}`;
  };
  // The caret is at `at` of the value, or at its end.
  const one = (html, keys, { at, ...more } = {}) => ({
    html: `${html}<button id="b">b</button>`, focus: "a", keys, skip: KEYS, describe, report: say,
    last: () => {
      const field = find("a");
      if (field.selectionStart !== null && field.setSelectionRange) {
        field.setSelectionRange(...(at ?? [field.value.length, field.value.length]));
      }
    },
    ...more,
  });
  const input = (attributes, keys, more) => one(`<input id="a" ${attributes}>`, keys, more);
  const area = (inside, keys, more) => one(`<textarea id="a">${inside}</textarea>`, keys, more);
  // What has become of ranges of the value, and the lines that their rects are on, one with no width in brackets.
  const ranges = (inside, keys, more) => {
    let made = [];
    const lines = (range) => [...range.getClientRects()].map(({ top, width }) => {
      const line = Math.round((top - find("a").getBoundingClientRect().top) / 20);
      return width > 0 ? line : `[${line}]`;
    });
    return area(inside, keys, {
      ...more,
      last: () => {
        find("a").style = "font: 20px/20px Arial; border: 0; padding: 0; width: 200px; height: 200px";
        find("a").setSelectionRange(...more.at);
        made = [[0, 0], [0, 1], [1, 1], [0, 2], [1, 3]].map(([from, to]) => find("a").createValueRange(from, to));
      },
      report: () =>
        [say(), ...made.map((range) => `${range.startOffset}-${range.endOffset}:${lines(range)}`)].join(" "),
    });
  };
  // A script gives the control `value`, or the one that it has, behind each key.
  const given = (html, value) =>
    one(html, ["a", "b"], { still: () => { find("a").value = value ?? find("a").value; } });
  // What has become of a range of the middle of "abc" behind a script's command over all of the value and the keys.
  const commanded = (html, keys, ...command) => {
    let range = null;
    return one(html, keys, {
      last: () => {
        find("a").value = "abc";
        find("a").select();
        range = find("a").createValueRange(1, 2);
        if (command.length > 0) document.execCommand(...command);
      },
      report: () => `${say()} ${range.startOffset}-${range.endOffset}`,
    });
  };
  // Longer than a search field waits for the next letter.
  const later = () => new Promise((resolve) => setTimeout(resolve, 700));
  const become = (...types) => () => { for (const type of types) find("a").type = type; };

  return {
    "typing in a field": input("", ["x", "y"]),
    "typing in the middle of a field": input(`value="ab"`, ["x"], { at: [1, 1] }),
    "typing over a range of a field": input(`value="abcd"`, ["x"], { at: [1, 3] }),
    "typing in a field and leaving it": input("", ["x", "Tab"]),
    "typing in a field what was there and leaving it": input(`value="a"`, ["x", "Backspace", "Tab"]),
    "leaving a field that a script gives a value": input("", ["Tab"], { last: () => { find("a").value = "b"; } }),
    "a script gives a field a value behind the typing": input("", ["x", "Tab"],
      { on: { input: () => { find("a").value = "b"; } } }),
    "typing in a field that has to have a value": input("required", ["x", "Backspace", "Tab"]),
    "Enter in a field that was typed in": input("", ["x", "Enter", "Tab"]),
    "Enter in a field of a form": one(`<form><input id="a"></form>`, ["x", "Enter"]),
    "typing in a field of a length": input(`maxlength="3" value="ab"`, ["x", "y"]),
    "typing over a range in a field of a length": input(`maxlength="3" value="abc"`, ["x"], { at: [1, 2] }),
    "typing in a field whose value is too long": input(`maxlength="3" value="abcd"`, ["x"]),
    "Backspace in a field whose value is too long": input(`maxlength="2" value="abcd"`, ["Backspace"]),
    "typing in a field of a least length": input(`minlength="3"`, ["x", "Tab"]),
    "typing in a readonly field": input(`readonly value="ab"`, ["x", "Backspace", "ArrowLeft"]),
    "typing in a disabled field": { ...input(`disabled value="ab"`, ["x"]), focus: undefined },
    "a canceled beforeinput in a field": input("", ["x"], { cancel: ["beforeinput"] }),
    "the events of a letter in a field": input("", ["x"], { skip: [] }),
    "the events of Enter in a field": input("", ["Enter"], { skip: [] }),
    "Backspace and Delete in a field": input(`value="abcd"`, ["Backspace", "Delete"], { at: [2, 2] }),
    "Control and Backspace in a field": input(`value="one two"`, ["Control+Backspace"]),
    "Control and Delete in a field": input(`value="one two"`, ["Control+Delete"], { at: [0, 0] }),
    "a space at the end of a field": input(`value="a"`, ["Space", "b"]),
    "the arrows in a field": input(`value="abc"`, ["ArrowLeft", "ArrowLeft", "ArrowRight"]),
    "the arrows up and down in a field": input(`value="abc"`, ["ArrowUp", "ArrowDown"], { at: [1, 1] }),
    "Home and End in a field": input(`value="abc"`, ["Home", "x", "End", "y"]),
    "Shift and the arrows in a field": input(`value="abc"`, ["Shift+ArrowLeft", "Shift+ArrowLeft"],
      { skip: KEYS.slice(0, 3) }),
    "Shift and Home in a field": input(`value="abc"`, ["Shift+Home"], { skip: KEYS.slice(0, 3) }),
    "Control and A in a field": input(`value="abc"`, ["Control+a"], { skip: KEYS.slice(0, 3) }),
    "Control and A in an empty field": input("", ["Control+a"], { skip: KEYS.slice(0, 3) }),
    "Tab into a field selects its text": {
      ...input(`value="abc"`, ["Shift+Tab"]), last: () => find("b").focus(),
    },
    "Control and Z in a field": input("", ["x", "y", "Control+z"]),
    // Only on Windows an undone deletion selects nothing, and Alt and Backspace undo.
    "undo of a deleted word in a field": input(`value="one two"`, ["Control+Backspace", "Control+z"]),
    "Alt and Backspace in a field": input(`value="ab"`, ["Backspace", "Alt+Backspace"]),
    "Control and Z behind a script's value": input("", ["x", "Control+z"],
      { on: { input: () => { find("a").value = "b"; } } }),
    "Control and C, Control and V in a field": input(`value="abc"`, ["Control+c", "End", "Control+v"],
      { at: [1, 3] }),
    "Control and V of a longer text than fits": input(`value="abc" maxlength="4"`, ["Control+c", "End", "Control+v"], { at: [0, 3] }),
    "Control and X in a password": input(`type="password" value="abc"`, ["Control+x"], { at: [0, 3] }),
    "typing in a password": input(`type="password"`, ["x"]),

    // Types with values of their own.
    "typing in a number": input(`type="number"`, ["1", "a", "-", "2", "e", "3", "Tab"]),
    "typing a number": input(`type="number"`, ["1", ".", "5", "Tab"]),
    "typing half a number": input(`type="number"`, ["1", "e"]),
    "typing a letter that no number has": input(`type="number"`, ["x"]),
    "the arrows of a number": input(`type="number" value="1"`, ["ArrowUp", "ArrowUp", "ArrowDown", "Tab"]),
    "the arrows of a number in its range": input(`type="number" value="9" max="10" step="2"`, ["ArrowUp", "ArrowUp"]),
    "the arrows of a readonly number": input(`type="number" value="1" readonly`, ["ArrowUp"]),
    "the arrows of a slider": input(`type="range"`, ["ArrowRight", "ArrowUp", "ArrowLeft", "ArrowDown"]),
    "the page keys of a slider": input(`type="range"`, ["PageUp", "PageUp", "PageDown", "Home", "End"]),
    "the arrows of a slider of steps": input(`type="range" min="0" max="10" step="3"`, ["ArrowRight", "ArrowRight"]),
    "the arrows of a slider from right to left": input(`type="range" dir="rtl"`, ["ArrowRight"]),
    "typing an address": input(`type="email"`, ["a", "Tab"]),
    "typing an address with a space": input(`type="email"`, ["a", "Space", "Tab"]),
    "Escape in a search field": input(`type="search" value="abc"`, ["Escape"]),
    "Enter in a search field": input(`type="search" incremental value="abc"`, ["Enter"]),
    "typing in a search field": input(`type="search" incremental`, ["x"]),
    // Chrome for Testing 157 on a Mac played these three, which go by a timer alone. That of the first search field asks
    // the element, whatever it is by then.
    "typing in a search field until it searches": input(`type="search" incremental`, ["x"], { still: later }),
    "a search field that becomes a text field": input(`type="search" incremental`, ["x"],
      { still: later, on: { input: become("text") } }),
    "a search field that becomes a text field and one again": input(`type="search" incremental`, ["x"],
      { still: later, on: { input: become("text", "search") } }),
    "typing a time": input(`type="time"`, ["0", "1", "0", "2", "a", "Tab"]),

    // Text areas.
    "typing in a text area": area("ab", ["x", "Enter", "y"]),
    "Enter at the start of a text area": area("ab", ["Enter"], { at: [0, 0] }),
    "Backspace over the line break of a text area": area("a\nb", ["Backspace"], { at: [2, 2] }),
    "the arrows up and down in a text area": area("abc\na\nabc", ["ArrowDown", "ArrowDown"],
      { at: [3, 3] }),
    "Shift and an arrow down in a text area": area("abc\na", ["Shift+ArrowDown"], { at: [1, 1] }),
    "Home and End in a text area": area("abc\ndef", ["Home", "x", "Control+Home", "y"]),
    "Tab leaves a text area": area("ab", ["x", "Tab"]),
    // The parser drops the first of two line breaks. Chrome for Testing 157 on a Mac played these fourteen.
    "typing before the line break that begins a text area": area("\n\nab", ["x", "y"], { at: [0, 0] }),
    "typing behind the line break that begins a text area": area("\n\nab", ["x"], { at: [1, 1] }),
    "Enter before the line break that begins a text area": area("\n\nab", ["Enter", "x"], { at: [0, 0] }),
    "Backspace over the line break that begins a text area": area("\n\nab", ["Backspace", "x"], { at: [1, 1] }),
    "Delete of the line break that begins a text area": area("\n\nab", ["Delete", "x"], { at: [0, 0] }),
    "typing over the line break that begins a text area": area("\n\nab", ["x"], { at: [0, 1] }),
    "Shift and an arrow down over the line break that begins a text area":
      area("\n\nab", ["Shift+ArrowDown", "Control+z"], { at: [0, 0] }),
    "typing before a line break alone": area("\n\n", ["x"], { at: [0, 0] }),
    "typing behind a line break alone": area("\n\n", ["x"], { at: [1, 1] }),
    "the ranges of a value that begins with a line break": ranges("\n\nab", ["Shift"], { at: [0, 0] }),
    "the ranges of a value behind typing before its first line break": ranges("\n\nab", ["x"], { at: [0, 0] }),
    "the ranges of a value behind typing behind its first line break": ranges("\n\nab", ["x"], { at: [1, 1] }),
    "the ranges of a value behind Enter before its first line break": ranges("\n\nab", ["Enter"], { at: [0, 0] }),
    "the ranges of a value behind Backspace over its first line break":
      ranges("\n\nab", ["Backspace"], { at: [1, 1] }),
    // A script's own change. Chrome for Testing 157 on a Mac played these nine.
    "a script gives a text area the value it has": given(`<textarea id="a" minlength="5"></textarea>`),
    "a script gives a field the value it has": given(`<input id="a" minlength="5">`),
    "a script gives a text area another value": given(`<textarea id="a" minlength="5"></textarea>`, "cd"),
    "a range behind a script's deletion in a text area":
      commanded(`<textarea id="a"></textarea>`, ["Shift"], "delete"),
    "a range behind a script's deletion in a field": commanded(`<input id="a">`, ["Shift"], "delete"),
    "a range behind a script's text in a text area":
      commanded(`<textarea id="a"></textarea>`, ["Shift"], "insertText", false, "wxyz"),
    "a range behind Delete in a text area": commanded(`<textarea id="a"></textarea>`, ["Delete"]),
    "a range behind Delete in a field": commanded(`<input id="a">`, ["Delete"]),
    "a range behind a script's deletion and typing": commanded(`<textarea id="a"></textarea>`, ["x"], "delete"),
    "a text area of a length": one(`<textarea id="a" maxlength="3">ab</textarea>`, ["Enter", "x"]),
    "Control and Z in a text area": area("ab", ["Enter", "x", "Control+z"]),
    "Control and V of two lines in a text area": area("a\nb", ["Control+c", "Control+End", "Control+v"],
      { at: [0, 3] }),
    "Control and V of two lines in a field": {
      ...one(`<textarea id="c">a\nb</textarea><input id="a">`, ["Control+c", "Tab", "Control+v"]),
      focus: "c", last: () => find("c").select(),
    },
  };
})());
