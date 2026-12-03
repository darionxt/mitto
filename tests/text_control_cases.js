// A textarea's value, the selection of a text field and a textarea, setRangeText(), select(), their select and
// selectionchange events, and OpaqueRange, which tests/test_page_text_controls.py runs in the Page program and compares
// with what Chrome 157 gave for the same script on the same markup, in tests/data/text_control_cases.json. No control
// is focused, so each reads the selection that it keeps while it has no focus. Its value is the record as JSON, each
// case's value or error by name.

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
  const run = (name, f) => {
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const runAsync = async (name, f) => {
    try {
      cases[name] = show(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const $ = (id) => document.getElementById(id);
  const textarea = (value) => {
    const element = document.createElement("textarea");
    if (value !== undefined) element.value = value;
    return element;
  };
  const input = (type, value) => {
    const element = document.createElement("input");
    element.type = type;
    if (value !== undefined) element.value = value;
    return element;
  };
  // The selection of a control: start, end and direction.
  const selection = (element) =>
    `${element.selectionStart},${element.selectionEnd},${element.selectionDirection}`;
  const attempt = (f) => {
    try {
      const result = f();
      return result === undefined ? "ok" : show(result);
    } catch (e) {
      return `${e.name}: ${e.message}`;
    }
  };
  const range = (r) => `${r.startOffset},${r.endOffset},${r.collapsed}`;
  // Waits for the next animation frame and a task after it, by which time a select event that the selection
  // scheduled and a selectionchange event in a task have fired.
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));

  // A textarea's value.
  run("textarea: from markup", () => {
    const element = $("ta1");
    return `${JSON.stringify(element.value)}|${JSON.stringify(element.defaultValue)}|${element.textLength}|${element.type}`;
  });
  run("textarea: markup is text", () => `${JSON.stringify($("ta2").value)}|${$("ta2").childNodes.length}`);
  run("textarea: a leading newline", () => JSON.stringify($("ta3").value));
  run("textarea: line endings", () => {
    const element = textarea("a\r\nb\rc\n\r\r\n");
    return `${JSON.stringify(element.value)}|${element.textLength}`;
  });
  run("textarea: code units", () => {
    const element = textarea("\u{1F600}a");
    return `${element.value.length}|${element.textLength}`;
  });
  run("textarea: null", () => {
    const element = textarea("x");
    element.value = null;
    const value = JSON.stringify(element.value);
    element.defaultValue = null;
    return `${value}|${JSON.stringify(element.defaultValue)}|${JSON.stringify(element.value)}`;
  });
  run("textarea: default value from text children", () => {
    const element = textarea();
    element.append("a", document.createComment("no"), document.createElement("b"), "c");
    element.querySelector("b").textContent = "skipped";
    return `${JSON.stringify(element.defaultValue)}|${JSON.stringify(element.value)}|${element.textContent}`;
  });
  run("textarea: default value until dirty", () => {
    const element = textarea();
    element.textContent = "abc";
    const before = element.value;
    element.value = "x";
    element.append("d");
    const after = `${element.defaultValue}/${element.value}`;
    element.defaultValue = "z";
    return `${before}|${after}|${element.defaultValue}/${element.value}`;
  });
  run("textarea: setting the same value keeps it dirty", () => {
    const element = textarea();
    element.textContent = "abc";
    element.value = "abc";
    element.textContent = "def";
    return element.value;
  });
  run("textarea: default value with CR", () => {
    const element = textarea();
    element.textContent = "a\r\nb\rc";
    return `${JSON.stringify(element.defaultValue)}|${JSON.stringify(element.value)}|${element.textLength}`;
  });
  run("textarea: a copy's value", () => {
    const element = textarea();
    element.textContent = "abc";
    element.value = "dirty";
    const shallow = element.cloneNode();
    shallow.append("ignored");
    const deep = element.cloneNode(true);
    const clean = textarea();
    clean.textContent = "abc";
    const copy = clean.cloneNode(true);
    copy.append("d");
    return `${shallow.value}|${deep.value}/${deep.defaultValue}|${copy.value}`;
  });
  run("textarea: a copy's selection", () => {
    const element = textarea("hello");
    element.setSelectionRange(1, 3, "backward");
    const copy = element.cloneNode();
    const empty = textarea();
    empty.setSelectionRange(0, 0, "backward");
    return `${selection(copy)}|${selection(empty.cloneNode())}`;
  });
  run("textarea: reflection", () => {
    const element = textarea();
    const values = [];
    for (const wrap of ["HARD", "soft", "off", "bogus"]) {
      element.wrap = wrap;
      values.push(element.getAttribute("wrap"));
    }
    element.setAttribute("cols", "0");
    element.setAttribute("rows", "-3");
    values.push(element.cols, element.rows);
    element.cols = 0;
    values.push(element.getAttribute("cols"));
    return values.join(",");
  });
  run("textarea: value in another document", () => {
    const doc = document.implementation.createHTMLDocument();
    const element = doc.createElement("textarea");
    element.textContent = "abc";
    element.setSelectionRange(1, 2);
    return `${element.value}|${element.textLength}|${element.selectionStart},${element.selectionEnd}`;
  });

  run("textarea: a split text node", () => {
    const element = textarea();
    element.textContent = "abcdef";
    element.setSelectionRange(5, 5, "backward");
    const r = element.createValueRange(3, 6);
    element.firstChild.splitText(2);
    return `${JSON.stringify(element.value)}|${element.selectionStart},${element.selectionEnd}|${range(r)}|${element.childNodes.length}`;
  });
  run("textarea: what selectors read", () => {
    const element = textarea();
    element.textContent = "abc";
    element.placeholder = "p";
    element.required = true;
    element.dir = "auto";
    document.body.append(element);
    const read = () =>
      ["placeholder-shown", "valid", "invalid", "dir(rtl)", "dir(ltr)"].map((p) => element.matches(":" + p)).join(",");
    const values = [read()];
    element.value = "";
    values.push(read());
    element.value = "א";
    values.push(read());
    element.textContent = "";
    values.push(read());
    element.remove();
    return values.join("|");
  });

  // The selection of a textarea.
  run("selection: default", () => `${selection(textarea())}|${selection(textarea("abc"))}`);
  run("selection: a value moves it to the end", () => {
    const element = textarea();
    element.value = "hello";
    const set = selection(element);
    element.setSelectionRange(1, 2);
    element.value = "hello";
    const same = selection(element);
    element.value = "hi";
    return `${set}|${same}|${selection(element)}`;
  });
  run("selection: a default value clamps it", () => {
    const element = textarea();
    element.textContent = "hello";
    element.setSelectionRange(2, 5);
    element.textContent = "hi";
    const clamped = selection(element);
    element.textContent = "hello there";
    return `${clamped}|${selection(element)}`;
  });
  run("selection: a default value of a dirty value", () => {
    const element = textarea("hello");
    element.setSelectionRange(1, 4);
    element.textContent = "x";
    return selection(element);
  });
  run("selection: setSelectionRange clamps", () => {
    const element = textarea("hello");
    const values = [];
    for (const [start, end] of [[1, 3], [10, 3], [3, 1], [2, 99], [99, 99], [4294967295, 4294967295], [-1, 2]]) {
      element.setSelectionRange(start, end);
      values.push(`${element.selectionStart}-${element.selectionEnd}`);
    }
    return values.join(",");
  });
  run("selection: directions", () => {
    const element = textarea("hello");
    const values = [];
    for (const direction of ["backward", "forward", "none", "BACKWARD", "", undefined, null, "back"]) {
      element.setSelectionRange(1, 3, direction);
      values.push(element.selectionDirection);
    }
    element.setSelectionRange(1, 3, "backward");
    element.setSelectionRange(2, 2);
    values.push(element.selectionDirection);
    return values.join(",");
  });
  run("selection: selectionStart and selectionEnd", () => {
    const element = textarea("hello world");
    const values = [];
    element.setSelectionRange(2, 4, "backward");
    element.selectionStart = 6;
    values.push(selection(element));
    element.selectionEnd = 3;
    values.push(selection(element));
    element.selectionStart = 1;
    element.selectionEnd = 100;
    values.push(selection(element));
    element.selectionStart = null;
    values.push(selection(element));
    element.selectionEnd = "3";
    values.push(selection(element));
    return values.join("|");
  });
  run("selection: selectionDirection", () => {
    const element = textarea("hello");
    element.setSelectionRange(1, 3);
    const values = [];
    for (const direction of ["backward", "nonsense", "forward", "none"]) {
      element.selectionDirection = direction;
      values.push(selection(element));
    }
    return values.join("|");
  });
  run("selection: select()", () => {
    const element = textarea("hello");
    element.setSelectionRange(1, 2, "backward");
    element.select();
    const values = [selection(element)];
    const empty = textarea();
    empty.select();
    values.push(selection(empty));
    return values.join("|");
  });
  run("selection: in another document", () => {
    const doc = document.implementation.createHTMLDocument();
    const element = doc.createElement("textarea");
    const values = [selection(element)];
    element.value = "hello";
    element.setSelectionRange(1, 3);
    values.push(selection(element));
    element.setSelectionRange(1, 3, "backward");
    values.push(selection(element));
    return values.join("|");
  });
  run("selection: adopted into another document", () => {
    const doc = document.implementation.createHTMLDocument();
    const element = doc.createElement("textarea");
    document.adoptNode(element);
    return selection(element);
  });

  // setRangeText().
  const rangeText = (value, start, end, direction, args) => {
    const element = textarea(value);
    element.setSelectionRange(start, end, direction);
    const result = attempt(() => element.setRangeText(...args));
    return `${result}|${JSON.stringify(element.value)}|${selection(element)}`;
  };
  run("setRangeText: replaces the selection", () => rangeText("hello world", 0, 5, "backward", ["HELLO"]));
  run("setRangeText: preserve after", () => rangeText("hello world", 8, 10, "none", ["XY", 0, 2]));
  run("setRangeText: preserve inside", () => rangeText("hello world", 1, 4, "none", ["XYZW", 0, 6]));
  run("setRangeText: preserve around", () => rangeText("hello world", 2, 9, "none", ["Z", 4, 6]));
  run("setRangeText: preserve before", () => rangeText("hello world", 0, 1, "none", ["Z", 4, 6, "preserve"]));
  run("setRangeText: select", () => rangeText("hello world", 0, 0, "none", ["XYZ", 2, 5, "select"]));
  run("setRangeText: start", () => rangeText("hello world", 0, 0, "none", ["XYZ", 2, 5, "start"]));
  run("setRangeText: end", () => rangeText("hello world", 0, 0, "none", ["XYZ", 2, 5, "end"]));
  run("setRangeText: past the end", () => rangeText("hello", 0, 0, "none", ["!", 10, 20, "select"]));
  run("setRangeText: start after end", () => rangeText("hello", 0, 0, "none", ["!", 3, 2]));
  run("setRangeText: a bad mode", () => rangeText("hello", 0, 0, "none", ["!", 1, 2, "bogus"]));
  run("setRangeText: arguments", () => {
    const element = textarea("hello");
    const field = input("text", "hello");
    return [
      attempt(() => element.setRangeText()),
      attempt(() => element.setRangeText("a", 1)),
      attempt(() => field.setRangeText("a", 1)),
      attempt(() => input("number").setRangeText("a", 1)),
      attempt(() => element.setRangeText("a", 0, 0, "end", 9)),
      attempt(() => element.setRangeText("b", 1, 1, undefined)),
      attempt(() => element.setSelectionRange(1)),
      JSON.stringify(element.value),
    ].join("|");
  });
  run("setRangeText: line endings", () => {
    const element = textarea("ab");
    element.setRangeText("x\r\ny\rz", 1, 1, "end");
    return `${JSON.stringify(element.value)}|${element.textLength}|${selection(element)}`;
  });
  run("setRangeText: makes the value dirty", () => {
    const element = textarea();
    element.textContent = "abc";
    element.setRangeText("X", 0, 1);
    element.textContent = "def";
    return `${element.value}|${element.defaultValue}`;
  });
  run("setRangeText: fires no input event", () => {
    const element = textarea("abc");
    const fired = [];
    for (const type of ["input", "change", "beforeinput"]) element.addEventListener(type, () => fired.push(type));
    element.setRangeText("X", 0, 1);
    element.value = "y";
    return fired.join(",") || "none";
  });

  // The selection API of the input types.
  const types = ["text", "search", "url", "tel", "password", "email", "number", "hidden", "checkbox", "radio",
    "date", "time", "month", "week", "datetime-local", "color", "range", "file", "submit", "image", "reset",
    "button"];
  run("input: selection by type", () =>
    types.map((type) => {
      const element = input(type);
      return `${type}=${element.selectionStart}/${element.selectionEnd}/${element.selectionDirection}`;
    }).join(";"));
  run("input: setting by type", () =>
    ["text", "email", "number", "checkbox", "date"].map((type) => {
      const element = input(type);
      return `${type}=` + [
        attempt(() => { element.selectionStart = 0; }),
        attempt(() => { element.selectionEnd = 0; }),
        attempt(() => { element.selectionDirection = "none"; }),
        attempt(() => element.setSelectionRange(0, 0)),
        attempt(() => element.setRangeText("x")),
        attempt(() => element.setRangeText("x", 0, 0)),
        attempt(() => element.select()),
        attempt(() => element.createValueRange(0, 0)),
      ].join(",");
    }).join(";"));
  run("input: a value moves the selection to the end", () => {
    const element = input("text");
    element.value = "hello";
    const set = selection(element);
    element.setSelectionRange(1, 2);
    element.value = "hello";
    return `${set}|${selection(element)}`;
  });
  run("input: sanitization", () => {
    const element = input("text");
    element.value = "a\nb\rc";
    const url = input("url");
    url.value = "  http://example.com/  ";
    return `${JSON.stringify(element.value)}|${selection(element)}|${JSON.stringify(url.value)}|${selection(url)}`;
  });
  run("input: setRangeText", () => {
    const element = input("text", "hello");
    element.setSelectionRange(1, 4, "backward");
    element.setRangeText("ABC", 0, 2);
    const first = `${element.value}|${selection(element)}`;
    element.maxLength = 2;
    element.setRangeText("long text", 0, 0, "end");
    return `${first}|${element.value}|${selection(element)}`;
  });
  run("input: the value attribute", () => {
    const element = input("text");
    element.setAttribute("value", "hello");
    const attribute = selection(element);
    element.setSelectionRange(1, 3);
    element.setAttribute("value", "hi");
    return `${attribute}|${element.value}|${selection(element)}`;
  });
  run("input: a type that loses the selection API", () => {
    const element = input("text", "hello");
    element.setSelectionRange(1, 3, "backward");
    element.type = "number";
    const number = selection(element);
    element.type = "text";
    return `${number}|${JSON.stringify(element.value)}|${selection(element)}`;
  });
  run("input: a type that keeps the selection API", () => {
    const element = input("text", "hello");
    element.setSelectionRange(1, 3, "backward");
    element.type = "password";
    const password = selection(element);
    element.type = "search";
    return `${password}|${selection(element)}`;
  });
  run("input: email and back", () => {
    const element = input("email", "a@b.c");
    element.type = "text";
    const text = selection(element);
    element.setSelectionRange(1, 2);
    element.type = "email";
    element.value = "x@y.z";
    element.type = "url";
    return `${text}|${selection(element)}`;
  });
  run("input: from checkbox", () => {
    const element = input("checkbox");
    element.value = "on value";
    element.type = "text";
    return `${JSON.stringify(element.value)}|${selection(element)}`;
  });
  run("input: a copy's selection", () => {
    const element = input("text", "hello");
    element.setSelectionRange(1, 3, "backward");
    return selection(element.cloneNode());
  });
  run("input: from markup", () => selection($("in1")));

  // OpaqueRange.
  run("OpaqueRange: the interface", () => {
    const r = textarea("hello").createValueRange(1, 3);
    return [
      r instanceof OpaqueRange,
      r instanceof AbstractRange,
      "startContainer" in r,
      Object.getOwnPropertyNames(OpaqueRange.prototype).sort().join(" "),
      Object.getOwnPropertyNames(AbstractRange.prototype).sort().join(" "),
      range(r),
      attempt(() => new OpaqueRange()),
    ].join("|");
  });
  run("OpaqueRange: bounds", () => {
    const element = textarea("hello");
    return [
      range(element.createValueRange(4, 2)),
      range(element.createValueRange(5, 5)),
      attempt(() => element.createValueRange(1, 6)),
      attempt(() => element.createValueRange(6, 1)),
      range(textarea().createValueRange(0, 0)),
      range(input("text", "abc").createValueRange(0, 3)),
    ].join("|");
  });
  run("OpaqueRange: setRangeText", () => {
    const element = textarea("hello world");
    const r = element.createValueRange(2, 7);
    const values = [];
    for (const [text, start, end] of [["XY", 0, 1], ["", 3, 5], ["Q", 12, 12], ["W", 8, 8], ["ZZ", 4, 4]]) {
      element.setRangeText(text, start, end);
      values.push(`${element.value}=${range(r)}`);
    }
    return values.join("|");
  });
  run("OpaqueRange: collapsed ranges", () => {
    const element = textarea("abcdef");
    const caret = element.createValueRange(3, 3);
    const end = element.createValueRange(6, 6);
    element.setRangeText("XY", 3, 3);
    const inserted = `${range(caret)}/${range(end)}`;
    element.setRangeText("", 2, 4);
    return `${inserted}|${range(caret)}/${range(end)}`;
  });
  run("OpaqueRange: value", () => {
    const element = textarea("hello world");
    const r = element.createValueRange(6, 11);
    element.value = "hello world!";
    const longer = range(r);
    const second = element.createValueRange(1, 2);
    element.value = "x";
    return `${longer}|${range(r)}|${range(second)}`;
  });
  run("OpaqueRange: default value", () => {
    const element = textarea();
    element.textContent = "hello world";
    const r = element.createValueRange(6, 9);
    element.textContent = "hello world and more";
    const longer = range(r);
    element.value = element.value;
    element.textContent = "ignored";
    return `${longer}|${range(r)}|${element.value}`;
  });
  run("OpaqueRange: input value", () => {
    const element = input("text", "hello world");
    const r = element.createValueRange(0, 5);
    element.value = "hello";
    const shorter = range(r);
    element.setRangeText("Hi ", 0, 0);
    return `${shorter}|${range(r)}`;
  });
  run("OpaqueRange: disconnect", () => {
    const element = textarea("hello");
    const r = element.createValueRange(1, 4);
    r.disconnect();
    const disconnected = range(r);
    element.setRangeText("abc", 0, 0);
    r.disconnect();
    return `${disconnected}|${range(r)}`;
  });
  run("OpaqueRange: removal", () => {
    const holder = document.createElement("div");
    document.body.append(holder);
    const element = textarea("hello");
    holder.append(element);
    const r = element.createValueRange(1, 4);
    const unconnected = textarea("hello");
    const detached = document.createElement("div");
    detached.append(unconnected);
    const kept = unconnected.createValueRange(1, 4);
    element.remove();
    unconnected.remove();
    const values = `${range(r)}|${range(kept)}`;
    holder.append(element);
    element.setRangeText("ab", 0, 0);
    holder.remove();
    return `${values}|${range(r)}`;
  });
  run("OpaqueRange: removal with an ancestor", () => {
    const holder = document.createElement("div");
    document.body.append(holder);
    const element = textarea("hello");
    holder.append(element);
    const r = element.createValueRange(2, 3);
    holder.remove();
    return range(r);
  });
  run("OpaqueRange: a type change", () => {
    const element = input("text", "hello");
    const r = element.createValueRange(1, 4);
    element.type = "search";
    const search = range(r);
    const s = element.createValueRange(1, 4);
    element.type = "number";
    return `${search}|${range(s)}`;
  });
  run("OpaqueRange: moved to another document", () => {
    const element = textarea("hello");
    const r = element.createValueRange(1, 4);
    const doc = document.implementation.createHTMLDocument();
    doc.body.append(element);
    element.setRangeText("ab", 0, 0);
    return range(r);
  });

  // The select and selectionchange events.
  const listen = (targets, types, log) => {
    for (const [name, target] of targets) {
      for (const type of types) {
        target.addEventListener(type, (e) => {
          const self = e.target === target ? "self" : e.target.nodeName || "?";
          log.push(`${name}:${type}:${self}:${e.bubbles}${e.cancelable}${e.composed}${e.isTrusted}`);
        });
      }
    }
  };
  // Each case with events waits for the events of the case before.
  await frame();
  await runAsync("events: setSelectionRange", async () => {
    const element = textarea("hello");
    const log = [];
    listen([["ta", element]], ["select", "selectionchange"], log);
    element.setSelectionRange(1, 2);
    element.setSelectionRange(1, 2);
    element.setSelectionRange(0, 3);
    log.push("sync");
    queueMicrotask(() => log.push("microtask"));
    requestAnimationFrame(() => log.push("frame"));
    await frame();
    return log.join(" ");
  });
  await runAsync("events: each kind of change", async () => {
    const element = textarea("hello");
    const log = [];
    listen([["ta", element]], ["select", "selectionchange"], log);
    element.value = "hello!";
    log.push("value");
    await frame();
    element.setRangeText("X", 0, 1);
    log.push("setRangeText");
    await frame();
    element.select();
    log.push("select()");
    await frame();
    element.selectionStart = 2;
    log.push("selectionStart");
    await frame();
    element.selectionDirection = "backward";
    log.push("selectionDirection");
    await frame();
    element.textContent = "a";
    log.push("default value");
    await frame();
    element.setSelectionRange(0, 0);
    element.value = "";
    log.push("no change");
    await frame();
    return log.join(" ");
  });
  await runAsync("events: connected and bubbling", async () => {
    const holder = document.createElement("div");
    document.body.append(holder);
    const element = textarea("hello");
    holder.append(element);
    const log = [];
    listen([["ta", element], ["div", holder], ["doc", document]], ["select", "selectionchange"], log);
    element.setSelectionRange(1, 2);
    await frame();
    holder.remove();
    return log.join(" ");
  });
  await runAsync("events: in a shadow tree", async () => {
    const host = document.createElement("div");
    document.body.append(host);
    const root = host.attachShadow({ mode: "open" });
    const element = textarea("hello");
    root.append(element);
    const log = [];
    listen([["ta", element], ["host", host], ["doc", document]], ["select", "selectionchange"], log);
    element.setSelectionRange(1, 2);
    element.setSelectionRange(2, 3);
    await frame();
    host.remove();
    return log.join(" ");
  });
  await runAsync("events: a disconnected shadow tree", async () => {
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "open" });
    const element = input("text", "hello");
    root.append(element);
    const log = [];
    listen([["in", element], ["doc", document]], ["select", "selectionchange"], log);
    element.setSelectionRange(1, 2);
    await frame();
    return log.join(" ");
  });
  await runAsync("events: a type change", async () => {
    const element = input("text", "hello");
    const log = [];
    listen([["in", element]], ["select", "selectionchange"], log);
    element.type = "number";
    log.push("number");
    await frame();
    element.type = "text";
    log.push(`text=${selection(element)}`);
    await frame();
    element.type = "password";
    log.push("password");
    await frame();
    return log.join(" ");
  });
  await runAsync("events: another document", async () => {
    const doc = document.implementation.createHTMLDocument();
    const element = doc.createElement("textarea");
    element.value = "hello";
    const log = [];
    listen([["ta", element]], ["select", "selectionchange"], log);
    element.setSelectionRange(1, 2);
    await frame();
    await frame();
    return log.join(" ") || "none";
  });
  await runAsync("events: a task that its frame drops", async () => {
    const holder = document.createElement("iframe");
    document.body.append(holder);
    const element = holder.contentDocument.createElement("textarea");
    element.value = "hello";
    document.body.append(element);
    holder.remove();
    const log = [];
    listen([["ta", element]], ["select", "selectionchange"], log);
    await frame();
    element.setSelectionRange(1, 2);
    await frame();
    element.remove();
    return log.join(" ") || "none";
  });
  await runAsync("events: a round trip through a removed frame", async () => {
    const element = textarea("hello");
    const log = [];
    element.addEventListener("selectionchange", () => log.push(`selectionchange@${element.selectionStart}`));
    await frame();
    log.push("fired");
    const holder = document.createElement("iframe");
    document.body.append(holder);
    holder.contentDocument.body.append(element);
    holder.remove();
    element.setSelectionRange(1, 2);
    log.push("changed");
    await frame();
    document.body.append(element);
    log.push("back");
    await frame();
    element.setSelectionRange(2, 3);
    log.push("changed again");
    await frame();
    element.remove();
    return log.join(" ");
  });
  await runAsync("events: a control that loses its window before the event", async () => {
    const element = textarea("hello");
    const log = [];
    element.addEventListener("selectionchange", () => log.push(`selectionchange@${element.selectionStart}`));
    await frame();
    log.push("fired");
    element.setSelectionRange(1, 2);
    const holder = document.createElement("iframe");
    document.body.append(holder);
    holder.contentDocument.body.append(element);
    holder.remove();
    log.push("moved");
    await frame();
    document.body.append(element);
    log.push("back");
    element.setSelectionRange(2, 3);
    await frame();
    log.push("changed again");
    element.remove();
    return log.join(" ");
  });
  await runAsync("events: coalesced until dispatched", async () => {
    const element = textarea("hello");
    const log = [];
    element.addEventListener("selectionchange", () => {
      log.push(`selectionchange@${selection(element)}`);
      if (log.length === 1) element.setSelectionRange(0, 1);
    });
    element.addEventListener("select", () => log.push(`select@${selection(element)}`));
    element.setSelectionRange(1, 2);
    element.setSelectionRange(2, 3);
    await frame();
    await frame();
    return log.join(" ");
  });

  return JSON.stringify(cases);
})();
