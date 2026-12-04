// Constraint validation of form controls, which tests/test_page_constraint_validation.py runs in the Page program and
// compares with what Chrome 157 gave for the same script on the same markup, in
// tests/data/constraint_validation_cases.json: willValidate, the flags of validity, validationMessage,
// setCustomValidity(), checkValidity() and reportValidity() with their invalid events, a form's and a fieldset's
// validity, and :valid, :invalid, :in-range and :out-of-range. No case reads a message that formats a date, a time or
// a number for the locale beyond a whole or decimal number, which Chrome on macOS formats as its LocaleMac has it, and
// tests/constraint_validation_message_cases.js reads as Chrome on Windows formats it. Its value is the record as JSON,
// each case's value or error by name.

(() => {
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
  const $ = (id) => document.getElementById(id);
  const make = (tag, attributes = {}) => {
    const element = document.createElement(tag);
    for (const [name, value] of Object.entries(attributes)) element.setAttribute(name, value);
    return element;
  };
  const input = (type, attributes = {}) => make("input", { type, ...attributes });
  const flags = (element) => {
    const v = element.validity;
    return ["valueMissing", "typeMismatch", "patternMismatch", "tooLong", "tooShort", "rangeUnderflow",
      "rangeOverflow", "stepMismatch", "badInput", "customError", "valid"].filter((name) => v[name]).join(",") || "-";
  };
  const state = (element) =>
    `${element.willValidate}|${flags(element)}|${JSON.stringify(element.validationMessage)}`;
  const matches = (element) =>
    [":valid", ":invalid", ":in-range", ":out-of-range", ":required", ":optional"]
      .filter((selector) => element.matches(selector)).join(",") || "-";
  const types = ["button", "checkbox", "color", "date", "datetime-local", "email", "file", "hidden", "image", "month",
    "number", "password", "radio", "range", "reset", "search", "submit", "tel", "text", "time", "url", "week"];

  // willValidate.
  run("willValidate of each type", () => types.map((type) => `${type}:${input(type).willValidate}`).join(","));
  run("willValidate of each type, required", () =>
    types.map((type) => `${type}:${input(type, { required: "" }).willValidate}`).join(","));
  run("willValidate of each type, readonly", () =>
    types.map((type) => `${type}:${input(type, { readonly: "" }).willValidate}`).join(","));
  run("willValidate of each type, disabled", () =>
    types.map((type) => `${type}:${input(type, { disabled: "" }).willValidate}`).join(","));
  run("willValidate of other elements", () =>
    ["button", "select", "textarea", "output", "fieldset", "object"]
      .map((tag) => `${tag}:${make(tag).willValidate}`).join(","));
  run("willValidate of buttons of each type", () =>
    ["submit", "reset", "button", "", "bogus"].map((type) => {
      const button = make("button");
      if (type) button.type = type;
      return `${type || "none"}:${button.willValidate}`;
    }).join(","));
  run("willValidate of a button with commandfor", () => {
    const button = make("button", { commandfor: "x", command: "toggle-popover" });
    return `${button.type}|${button.willValidate}`;
  });
  run("willValidate of a button whose command went", () => {
    const results = [];
    const button = make("button");
    button.setAttribute("command", "toggle-popover");
    button.type = "bogus";
    button.removeAttribute("command");
    results.push(`${button.type}:${button.willValidate}`);
    const other = make("button", { type: "bogus" });
    other.setAttribute("commandfor", "x");
    other.removeAttribute("commandfor");
    results.push(`${other.type}:${other.willValidate}`);
    other.type = "also-bogus";
    results.push(`${other.type}:${other.willValidate}`);
    return results.join(",");
  });
  run("willValidate of readonly select, textarea, button", () =>
    ["select", "textarea", "button"].map((tag) => `${tag}:${make(tag, { readonly: "" }).willValidate}`).join(","));
  run("willValidate in a datalist", () => [$("indatalist"), $("sdl"), $("tadl")].map((e) => e.willValidate).join(","));
  run("willValidate in a disabled fieldset and its legend", () =>
    `${$("inlegend").willValidate}|${$("disabledbyfieldset").willValidate}`);
  run("willValidate once out of a datalist", () => {
    const datalist = make("datalist");
    const element = input("text");
    datalist.append(element);
    const before = element.willValidate;
    document.body.append(element);
    const after = element.willValidate;
    element.remove();
    return `${before}|${after}`;
  });
  run("willValidate as disabled changes", () => {
    const element = input("text", { required: "" });
    const results = [element.willValidate];
    element.disabled = true;
    results.push(element.willValidate, element.checkValidity(), element.validity.valueMissing);
    element.disabled = false;
    results.push(element.willValidate);
    return results.join(",");
  });

  // valueMissing.
  run("valueMissing of each type, required and empty", () =>
    types.map((type) => `${type}:${input(type, { required: "" }).validity.valueMissing}`).join(","));
  run("valueMissing of a required text field, readonly or disabled", () =>
    `${input("text", { required: "", readonly: "" }).validity.valueMissing}|` +
    `${input("text", { required: "", disabled: "" }).validity.valueMissing}|` +
    `${input("date", { required: "", readonly: "" }).validity.valueMissing}`);
  run("valueMissing of a checkbox", () => {
    const element = input("checkbox", { required: "" });
    const before = state(element);
    element.checked = true;
    return `${before}|${state(element)}`;
  });
  run("valueMissing of a file", () =>
    `${state(input("file", { required: "" }))}|${state(input("file", { required: "", multiple: "" }))}`);
  run("valueMissing of radios in a form", () => {
    const results = [state($("r1")), state($("r2"))];
    $("r2").checked = true;
    results.push(state($("r1")), state($("r2")));
    $("r2").checked = false;
    return results.join(";");
  });
  run("valueMissing of radios with no form", () => {
    const a = input("radio", { name: "loose", required: "" });
    const b = input("radio", { name: "loose" });
    document.body.append(a, b);
    const results = [state(a), state(b)];
    b.checked = true;
    results.push(state(a), state(b));
    a.remove();
    b.remove();
    return results.join(";");
  });
  run("valueMissing of radios in a tree that is not connected", () => {
    const div = make("div");
    const a = input("radio", { name: "d", required: "" });
    const b = input("radio", { name: "d" });
    const lone = input("radio", { name: "d", required: "" });
    div.append(a, b);
    const results = [a.validity.valueMissing, b.validity.valueMissing, lone.validity.valueMissing];
    b.checked = true;
    results.push(a.validity.valueMissing, b.validity.valueMissing);
    return results.join(",");
  });
  run("valueMissing of a required radio of no name", () => state(input("radio", { required: "" })));
  run("valueMissing of selects", () =>
    ["s1", "s2", "s3", "s4"].map((id) => `${id}:${flags($(id))}`).join(","));
  run("valueMissing of a select once its option is chosen", () => {
    const select = $("s1");
    select.selectedIndex = 1;
    const chosen = state(select);
    select.selectedIndex = 0;
    return `${chosen}|${state(select)}`;
  });
  run("valueMissing of a select whose placeholder gets a value", () => {
    const select = make("select", { required: "" });
    select.innerHTML = "<option>x</option><option>y</option>";
    const before = flags(select);
    select.options[0].value = "";
    return `${before}|${flags(select)}`;
  });
  run("valueMissing of a select of no option", () => flags(make("select", { required: "" })));
  run("namespaced required and multiple apply no constraint", () => {
    const results = [];
    for (const type of ["text", "date", "checkbox", "file", "radio"]) {
      const element = input(type, { name: "ns" });
      element.setAttributeNS("urn:test", "required", "");
      results.push(`${type}:${element.required}:${flags(element)}`);
    }
    const email = input("email");
    email.setAttributeNS("urn:test", "multiple", "");
    email.value = "a@b,c@d";
    results.push(`email:${email.multiple}:${flags(email)}:${email.validationMessage}`);
    const spaced = input("email", { pattern: "a@b,c@d" });
    spaced.setAttributeNS("urn:test", "multiple", "");
    spaced.value = "a@b ,c@d";
    results.push(`spaced:${JSON.stringify(spaced.value)}:${flags(spaced)}`);
    const file = input("file", { required: "" });
    file.setAttributeNS("urn:test", "multiple", "");
    results.push(`file:${file.validationMessage}`);
    return results.join(",");
  });
  run("valueMissing of a textarea", () => {
    const element = make("textarea", { required: "" });
    const results = [state(element)];
    element.value = "x";
    results.push(state(element));
    element.value = "";
    element.readOnly = true;
    results.push(state(element));
    return results.join(";");
  });

  // typeMismatch.
  run("typeMismatch of email values", () =>
    ["a@b", "a@b.c", "a", "@b", "a@", "a b@c", "a@b..c", "a@-b", "a@b_c", "a.b+c@d-e.f", "ä@b", "a@ä"]
      .map((value) => {
        const element = input("email");
        element.value = value;
        return `${JSON.stringify(element.value)}:${element.validity.typeMismatch}`;
      }).join(","));
  run("typeMismatch of multiple email values", () =>
    ["a@b,c@d", "a@b, c@d", "a@b,", ",a@b", "a@b,c", ""].map((value) => {
      const element = input("email", { multiple: "" });
      element.value = value;
      return `${JSON.stringify(element.value)}:${element.validity.typeMismatch}`;
    }).join(","));
  run("typeMismatch of url values", () =>
    ["http://a", "a", "mailto:x", "http://[", "//a", "javascript:x", ""].map((value) => {
      const element = input("url");
      element.value = value;
      return `${JSON.stringify(element.value)}:${element.validity.typeMismatch}`;
    }).join(","));
  run("typeMismatch of a date that a script set", () => {
    const element = input("date");
    element.value = "nope";
    return `${JSON.stringify(element.value)}|${element.validity.typeMismatch}`;
  });

  // patternMismatch.
  run("patternMismatch of values", () =>
    [["[0-9]+", "123"], ["[0-9]+", "12a"], ["a|b", "ab"], ["a|b", "b"], ["", "x"], ["", ""], ["x*", ""],
      ["\\p{L}+", "abc"], ["[\\p{L}--[a-z]]", "A"], ["[\\p{L}--[a-z]]", "a"], ["\\q{ab}", "x"], ["[\\q{ab}]", "ab"],
      [".", "\u{1F600}"], ["(", "x"], ["[", "["]]
      .map(([pattern, value]) => {
        const element = input("text", { pattern });
        element.value = value;
        return element.validity.patternMismatch;
      }).join(","));
  run("patternMismatch of each text type", () =>
    ["text", "search", "tel", "url", "email", "password", "number", "date"].map((type) => {
      const element = input(type, { pattern: "x" });
      element.value = type === "number" ? "1" : type === "date" ? "2026-12-04" : "http://a";
      return `${type}:${element.validity.patternMismatch}`;
    }).join(","));
  run("patternMismatch of multiple emails", () => {
    const element = input("email", { multiple: "", pattern: "a@.*" });
    element.value = "a@b,a@c";
    const all = element.validity.patternMismatch;
    element.value = "a@b,b@c";
    return `${all}|${element.validity.patternMismatch}`;
  });
  run("patternMismatch leaves the page's RegExp alone", () => {
    /(z)/.exec("z");
    const element = input("text", { pattern: "(a)(b)" });
    element.value = "ab";
    const mismatch = element.validity.patternMismatch;
    return `${mismatch}|${RegExp.$1}|${RegExp.lastMatch}`;
  });
  run("patternMismatch ignores a page's RegExp.prototype.exec", () => {
    const original = RegExp.prototype.exec;
    let called = 0;
    RegExp.prototype.exec = function (...args) {
      called++;
      return original.apply(this, args);
    };
    const element = input("text", { pattern: "a" });
    element.value = "b";
    const mismatch = element.validity.patternMismatch;
    RegExp.prototype.exec = original;
    return `${mismatch}|${called}`;
  });
  run("patternMismatch of a pattern that backtracks too long", () => {
    const element = input("text", { pattern: "(a+)+b" });
    element.value = "a".repeat(40);
    return element.validity.patternMismatch;
  });
  run("patternMismatch as the pattern changes", () => {
    const element = input("text", { pattern: "a" });
    element.value = "b";
    const results = [element.validity.patternMismatch];
    element.pattern = "b";
    results.push(element.validity.patternMismatch);
    element.removeAttribute("pattern");
    results.push(element.validity.patternMismatch);
    return results.join(",");
  });

  // Ranges and steps.
  run("range of numbers", () =>
    [["", "", "5"], ["1", "10", "0"], ["1", "10", "11"], ["1", "10", "5"], ["10", "1", "5"], ["5", "5", "5"],
      ["5", "5", "6"]].map(([min, max, value]) => {
      const element = input("number");
      if (min) element.min = min;
      if (max) element.max = max;
      element.value = value;
      return `${flags(element)}/${matches(element)}`;
    }).join(","));
  run("steps of numbers", () =>
    [["", "", "1.5"], ["0.5", "", "1.5"], ["2", "1", "4"], ["2", "1", "5"], ["any", "", "1.234"], ["0", "", "1.5"],
      ["-1", "", "1.5"]].map(([step, min, value]) => {
      const element = input("number");
      if (step) element.step = step;
      if (min) element.min = min;
      element.value = value;
      return flags(element);
    }).join(","));
  run("range of a range input", () => {
    const element = input("range", { min: "10", max: "20", step: "5" });
    const results = [`${element.value}:${flags(element)}/${matches(element)}`];
    element.value = "100";
    results.push(`${element.value}:${flags(element)}`);
    return results.join(",");
  });
  run("range of dates", () =>
    [["2026-01-01", "2026-12-31", "2025-12-31"], ["2026-01-01", "2026-12-31", "2027-01-01"],
      ["2026-01-01", "2026-12-31", "2026-06-15"], ["", "", "2026-06-15"]].map(([min, max, value]) => {
      const element = input("date");
      if (min) element.min = min;
      if (max) element.max = max;
      element.value = value;
      return `${flags(element)}/${matches(element)}`;
    }).join(","));
  run("steps of dates, months, weeks, times", () =>
    [["date", "2", "2026-01-01", "2026-01-02"], ["month", "2", "2026-01", "2026-02"], ["week", "2", "2026-W01", "2026-W02"],
      ["time", "120", "00:00", "00:01"], ["datetime-local", "120", "2026-01-01T00:00", "2026-01-01T00:01"]]
      .map(([type, step, min, value]) => {
        const element = input(type, { step, min });
        element.value = value;
        return `${type}:${flags(element)}`;
      }).join(","));
  run("range of times across midnight", () =>
    ["22:00", "02:00", "12:00", "23:00"].map((value) => {
      const element = input("time", { min: "21:00", max: "03:00" });
      element.value = value;
      return `${value}:${flags(element)}/${matches(element)}`;
    }).join(","));
  run("in-range and out-of-range of a readonly or disabled number", () =>
    [{ readonly: "" }, { disabled: "" }, {}].map((attributes) => {
      const element = input("number", { min: "5", ...attributes });
      element.value = "1";
      return matches(element);
    }).join(","));
  run("in-range of a number with no range", () => matches(input("number")));

  // validationMessage.
  run("validationMessage of value missing", () =>
    ["text", "email", "number", "password", "checkbox", "radio", "file"].map((type) => {
      const element = input(type, { required: "", name: "n" });
      return `${type}:${element.validationMessage}`;
    }).join("|"));
  run("validationMessage of a select and a textarea", () =>
    `${$("s1").validationMessage}|${$("ta1").validationMessage}`);
  run("validationMessage of email type mismatches", () =>
    ["abc", "@b.c", "a@", "a,b@c", "a@b,c", "a@b..c", "a@.b", "a@b.", "a@-b", "\u{1F600}@b", "a@\u{1F600}"]
      .map((value) => {
        const element = input("email");
        element.value = value;
        return element.validationMessage;
      }).join("|"));
  run("validationMessage of multiple email type mismatches", () =>
    ["a@b,,c@d", "a@b,c", "a@b, x@-y"].map((value) => {
      const element = input("email", { multiple: "" });
      element.value = value;
      return element.validationMessage;
    }).join("|"));
  run("validationMessage of a url type mismatch", () => {
    const element = input("url");
    element.value = "nope";
    return element.validationMessage;
  });
  run("validationMessage of a pattern mismatch", () => {
    const element = input("text", { pattern: "[0-9]+", title: "digits" });
    element.value = "x";
    return element.validationMessage;
  });
  run("validationMessage of number ranges", () =>
    [["1", "10", "0"], ["1", "10", "11"], ["5", "5", "6"], ["10", "1", "5"], ["0.5", "2.5", "3"]]
      .map(([min, max, value]) => {
        const element = input("number", { min, max });
        element.value = value;
        return element.validationMessage;
      }).join("|"));
  run("validationMessage of number steps", () =>
    [["2", "1", "4"], ["2", "1", "", "6"], ["0.5", "", "", "1.2"], ["3", "0", "5", "4"]].map(([step, min, max, value]) => {
      const element = input("number", { step });
      if (min) element.min = min;
      if (max) element.max = max;
      element.value = value ?? "4";
      return element.validationMessage;
    }).join("|"));
  run("validationMessage of range input steps", () => {
    const element = input("range", { min: "0", max: "10", step: "3" });
    element.value = "10";
    return `${element.value}|${JSON.stringify(element.validationMessage)}`;
  });
  run("validationMessage of a valid control", () => JSON.stringify(input("text").validationMessage));
  run("validationMessage of a control that is no candidate", () =>
    [input("text", { required: "", disabled: "" }), input("hidden"), make("output")]
      .map((element) => JSON.stringify(element.validationMessage)).join(","));
  run("validationMessage picks the first flag", () => {
    const element = input("email", { required: "", pattern: "x" });
    const empty = element.validationMessage;
    element.value = "abc";
    return `${empty}|${element.validationMessage}`;
  });

  // setCustomValidity() and customError.
  run("setCustomValidity on each element", () =>
    ["input", "button", "select", "textarea", "output", "fieldset", "object"].map((tag) => {
      const element = make(tag);
      element.setCustomValidity("bad");
      return `${tag}:${state(element)}:${matches(element)}`;
    }).join(";"));
  run("setCustomValidity normalizes newlines", () => {
    const element = input("text");
    element.setCustomValidity("a\r\nb\rc\n\rd");
    return JSON.stringify(element.validationMessage);
  });
  run("setCustomValidity of an empty string clears it", () => {
    const element = input("text");
    element.setCustomValidity("x");
    element.setCustomValidity("");
    return state(element);
  });
  run("setCustomValidity with no argument", () => {
    const element = input("text");
    element.setCustomValidity();
    return state(element);
  });
  run("setCustomValidity of a type that is no candidate", () => {
    const element = input("hidden");
    element.setCustomValidity("x");
    return `${state(element)}|${element.checkValidity()}`;
  });
  run("custom error survives a change of type", () => {
    const element = input("text");
    element.setCustomValidity("x");
    element.type = "number";
    return state(element);
  });
  run("custom error of a copy", () => {
    const element = input("text");
    element.setCustomValidity("x");
    return state(element.cloneNode());
  });
  run("custom error of an object", () => {
    const element = make("object");
    element.setCustomValidity("x");
    return `${element.validity.customError}|${element.validity.valid}|${element.checkValidity()}|${element.reportValidity()}`;
  });

  // checkValidity(), reportValidity() and the invalid event.
  run("invalid event of checkValidity()", () => {
    const element = input("text", { required: "" });
    document.body.append(element);
    const seen = [];
    document.addEventListener("invalid", (e) => seen.push(`document:${e.eventPhase}`), { capture: true, once: true });
    element.addEventListener("invalid", (e) =>
      seen.push(`${e.type}:${e.bubbles}:${e.cancelable}:${e.composed}:${e.isTrusted}:${e.constructor.name}`));
    const result = element.checkValidity();
    element.remove();
    return `${result}|${seen.join(",")}`;
  });
  run("checkValidity() of a valid control fires nothing", () => {
    const element = input("text");
    let fired = 0;
    element.addEventListener("invalid", () => fired++);
    return `${element.checkValidity()}|${fired}`;
  });
  run("reportValidity() of an element", () => {
    const element = input("text", { required: "" });
    let fired = 0;
    element.addEventListener("invalid", () => fired++);
    const unhandled = element.reportValidity();
    element.addEventListener("invalid", (e) => e.preventDefault());
    const handled = element.reportValidity();
    return `${unhandled}|${handled}|${fired}`;
  });
  run("checkValidity() of a disconnected control", () => {
    const element = input("text", { required: "" });
    let fired = 0;
    element.addEventListener("invalid", () => fired++);
    return `${element.checkValidity()}|${fired}`;
  });
  run("oninvalid of a content attribute", () => {
    window.invalidSeen = [];
    const element = input("text", { required: "", oninvalid: "invalidSeen.push(event.type)" });
    element.checkValidity();
    return window.invalidSeen.join(",");
  });

  // A form's checkValidity() and reportValidity().
  run("form checkValidity() fires in tree order", () => {
    const seen = [];
    const listener = (e) => seen.push(e.target.id || e.target.tagName);
    document.addEventListener("invalid", listener, true);
    const form = $("f1");
    const result = form.checkValidity();
    const report = form.reportValidity();
    document.removeEventListener("invalid", listener, true);
    return `${result}|${report}|${seen.join(",")}`;
  });
  run("form checkValidity() once valid", () => {
    const form = make("form");
    form.append(input("text"), make("output"), make("fieldset"));
    return `${form.checkValidity()}|${form.reportValidity()}|${matches(form)}`;
  });
  run("form checkValidity() with a listener that removes the next control", () => {
    const form = make("form");
    const a = input("text", { id: "a", required: "" });
    const b = input("text", { id: "b", required: "" });
    const c = input("text", { id: "c", required: "" });
    form.append(a, b, c);
    document.body.append(form);
    const seen = [];
    form.addEventListener("invalid", (e) => {
      seen.push(e.target.id);
      if (e.target === a) b.remove();
    }, true);
    const result = form.checkValidity();
    form.remove();
    return `${result}|${seen.join(",")}`;
  });
  run("form checkValidity() with a listener that moves a control out", () => {
    const form = make("form");
    const a = input("text", { id: "a", required: "" });
    form.append(a);
    document.body.append(form);
    const seen = [];
    a.addEventListener("invalid", () => {
      seen.push("a");
      document.body.append(a);
    });
    const result = form.checkValidity();
    a.remove();
    form.remove();
    return `${result}|${seen.join(",")}`;
  });
  run("form checkValidity() with a listener that changes a radio group", () => {
    const form = make("form");
    const radios = ["a", "b", "c", "d"].map((id) => input("radio", { id, name: "g", required: "" }));
    const others = ["e", "f"].map((id) => input("radio", { id, name: "h" }));
    form.append(...radios, ...others);
    const seen = [];
    form.addEventListener("invalid", (e) => {
      seen.push(e.target.id);
      if (e.target.id === "a") radios[2].checked = true;
    }, true);
    const first = form.checkValidity();
    others[0].required = true;
    const second = form.checkValidity();
    radios[2].checked = false;
    radios[3].removeAttribute("required");
    radios[0].removeAttribute("required");
    radios[1].removeAttribute("required");
    radios[2].name = "moved";
    const third = form.checkValidity();
    return `${first}|${second}|${third}|${seen.join(",")}`;
  });
  run("form checkValidity() skips fieldsets and outputs", () => {
    const form = make("form");
    const fieldset = make("fieldset");
    const output = make("output");
    fieldset.setCustomValidity("x");
    output.setCustomValidity("x");
    form.append(fieldset, output);
    const seen = [];
    form.addEventListener("invalid", (e) => seen.push(e.target.tagName), true);
    return `${form.checkValidity()}|${seen.join(",")}|${matches(form)}`;
  });

  // :valid and :invalid of forms and fieldsets.
  run("valid and invalid of the page's forms and fieldsets", () =>
    ["f1", "fs1", "fs2"].map((id) => `${id}:${matches($(id))}`).join(","));
  run("valid and invalid of a fieldset as its control changes", () => {
    const fieldset = make("fieldset");
    const inner = make("fieldset");
    const element = input("text", { required: "" });
    inner.append(element);
    fieldset.append(inner);
    const results = [matches(fieldset), matches(inner)];
    element.value = "x";
    results.push(matches(fieldset), matches(inner));
    return results.join(",");
  });
  run("valid and invalid of a fieldset with a disabled control", () => {
    const fieldset = make("fieldset");
    fieldset.append(input("text", { required: "", disabled: "" }));
    return matches(fieldset);
  });
  run("valid and invalid of each control", () =>
    [input("text"), input("text", { required: "" }), input("hidden", { required: "" }), make("button"),
      make("button", { type: "reset" }), make("output"), make("select", { required: "" }), make("object")]
      .map(matches).join(","));

  // ValidityState.
  run("ValidityState is the same object", () => {
    const element = input("text");
    return `${element.validity === element.validity}|${Object.prototype.toString.call(element.validity)}`;
  });
  run("ValidityState is live", () => {
    const element = input("text", { required: "" });
    const validity = element.validity;
    const before = validity.valid;
    element.value = "x";
    return `${before}|${validity.valid}`;
  });
  run("ValidityState of a moved control", () => {
    const element = input("text", { required: "" });
    const validity = element.validity;
    const other = document.implementation.createHTMLDocument("");
    other.body.append(element);
    return `${validity === element.validity}|${validity.valueMissing}|${element.willValidate}`;
  });
  run("ValidityState interface", () => {
    const names = Object.getOwnPropertyNames(ValidityState.prototype).sort().join(",");
    let constructed;
    try {
      new ValidityState();
      constructed = "constructed";
    } catch (e) {
      constructed = e.name;
    }
    return `${names}|${constructed}`;
  });
  run("validity of a fieldset", () => {
    const fieldset = make("fieldset");
    fieldset.append(input("text", { required: "" }));
    return `${state(fieldset)}|${fieldset.checkValidity()}|${fieldset.validity === fieldset.validity}`;
  });
  run("validity members on the prototypes", () =>
    ["HTMLInputElement", "HTMLButtonElement", "HTMLSelectElement", "HTMLTextAreaElement", "HTMLOutputElement",
      "HTMLFieldSetElement", "HTMLObjectElement", "HTMLFormElement"].map((name) =>
      `${name}:${["willValidate", "validity", "validationMessage", "checkValidity", "reportValidity",
        "setCustomValidity"].filter((member) => member in window[name].prototype).join("+")}`).join(";"));
  run("validity getter on another element", () => {
    const get = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "validity").get;
    try {
      get.call(make("select"));
      return "no throw";
    } catch (e) {
      return e.name;
    }
  });

  // Type changes and copies.
  run("validity follows a change of type", () => {
    const element = input("text", { required: "", min: "5" });
    element.value = "3";
    const results = [flags(element)];
    element.type = "number";
    results.push(flags(element));
    element.type = "checkbox";
    results.push(flags(element));
    element.type = "hidden";
    results.push(`${flags(element)}:${element.willValidate}`);
    return results.join(",");
  });
  run("validity of a copied textarea", () => {
    const element = make("textarea", { required: "" });
    element.value = "x";
    const copy = element.cloneNode(true);
    return `${copy.value}|${flags(copy)}`;
  });

  return JSON.stringify(cases);
})();
