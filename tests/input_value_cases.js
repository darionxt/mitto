// Input values and their types, which tests/test_page_input_values.py runs in the Page program and compares with what
// Chrome 157 gave for the same script on the same markup, in tests/data/input_value_cases.json: the modes of the value
// IDL attribute, each type's value sanitization, the dirty value flag, a change of type, the parser's attributes in
// either order, a copy, and the pseudo-classes that read the value. Its value is the record as JSON, each case's value
// or error by name.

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
  const input = (type, attributes = {}) => {
    const element = document.createElement("input");
    if (type !== null) element.type = type;
    for (const [name, value] of Object.entries(attributes)) element.setAttribute(name, value);
    return element;
  };
  // What the value and the value attribute are, as one string.
  const state = (element) => JSON.stringify([element.value, element.getAttribute("value")]);
  const types = [
    "text", "search", "tel", "url", "email", "password", "number", "range", "color", "hidden", "button", "submit",
    "reset", "image", "checkbox", "radio", "file", "date", "month", "week", "time", "datetime-local", "bogus",
  ];

  // The modes: what the value is with and without a value attribute, and what setting it does.
  for (const type of types) {
    run(`mode: ${type} without a value attribute`, () => state(input(type)));
    run(`mode: ${type} with a value attribute`, () => state(input(type, { value: " foo\r\nbar " })));
    run(`mode: ${type} after setting the value`, () => {
      const element = input(type);
      element.value = " foo\r\nbar ";
      return state(element);
    });
    run(`mode: ${type} after setting the value to ""`, () => {
      const element = input(type, { value: "x" });
      element.value = "";
      return state(element);
    });
  }
  run("mode: null sets the empty string", () => {
    const element = input("text", { value: "x" });
    element.value = null;
    return state(element);
  });

  // Sanitization by type.
  const sanitized = (type, values, attributes = {}) =>
    values.map((value) => {
      const element = input(type, attributes);
      element.value = value;
      return element.value;
    });
  run("sanitize: text line breaks", () => JSON.stringify(sanitized("text", ["a\rb\nc\r\nd", "\n", " a "])));
  run("sanitize: url", () => JSON.stringify(sanitized("url", [" http://a.example/ \n", "\t x \f", "a b"])));
  run("sanitize: email", () => JSON.stringify(sanitized("email", [" a@b.example ", "a\n@b.example", " , "])));
  run("sanitize: email multiple", () =>
    JSON.stringify(sanitized("email", [" a@b.example , c@d.example ", ",,", " a ,", ""], { multiple: "" })),
  );
  run("sanitize: email of another script from a script", () =>
    JSON.stringify(sanitized("email", ["user@exämple.com", "üser@example.com"])),
  );
  run("sanitize: number", () =>
    JSON.stringify(
      sanitized("number", [
        "1", "-1", "+1", "1.", ".5", "-.5", "1e3", "1E-3", "1e", "0x10", " 1", "1 ", "Infinity", "NaN", "１２３",
        "1e400", "-0", "00.10", "1.e5", "",
      ]),
    ),
  );
  run("sanitize: range default and clamp", () =>
    JSON.stringify(sanitized("range", ["", "foo", "-5", "105", "50.5", "49.5", "1e1", " 7"])),
  );
  run("sanitize: range with min, max and step", () =>
    JSON.stringify([
      sanitized("range", ["", "3", "9.9"], { min: "2", max: "10", step: "3" }),
      sanitized("range", ["", "0.25", "0.35"], { min: "0", max: "1", step: "0.1" }),
      sanitized("range", ["", "5"], { min: "10", max: "0" }),
      sanitized("range", ["", "7.7"], { step: "any" }),
      sanitized("range", ["", "3"], { min: "1", max: "4", step: "10" }),
      sanitized("range", ["", "0.3"], { step: "0.1", max: "0.3" }),
    ]),
  );
  // Simple colors alone: Chrome 157 takes any CSS color, which the Page does not parse yet (docs/runtime.md, Forms).
  run("sanitize: color", () => JSON.stringify(sanitized("color", ["#ABCDEF", "#00ff7f", "", "#gggggg", "x"])));
  run("sanitize: date", () =>
    JSON.stringify(sanitized("date", ["2016-01-01", "2016-02-30", "2016-1-1", "275760-09-13", "x"])),
  );
  run("sanitize: month, week, time and datetime-local", () =>
    JSON.stringify([
      sanitized("month", ["2016-01", "2016-13"]),
      sanitized("week", ["2016-W01", "2016-W54"]),
      sanitized("time", ["12:00", "12:00:00.5", "24:00"]),
      // Chrome writes a valid local date and time in its normalized form, which comes with the temporal types.
      sanitized("datetime-local", ["2016-01-01T12:00", "2016-01-01T", "x"]),
    ]),
  );

  // The dirty value flag.
  run("dirty: the value attribute is the value until a script sets it", () => {
    const element = input("text", { value: "a" });
    const before = element.value;
    element.setAttribute("value", "b");
    const after = element.value;
    element.value = "c";
    element.setAttribute("value", "d");
    return JSON.stringify([before, after, element.value, element.defaultValue]);
  });
  run("dirty: defaultValue reflects the value attribute", () => {
    const element = input("text");
    element.defaultValue = "x\ny";
    return state(element) + element.defaultValue;
  });
  run("dirty: setting the value it has makes it dirty", () => {
    const element = input("text", { value: "a" });
    element.value = "a";
    element.setAttribute("value", "b");
    return element.value;
  });
  run("dirty: a range's value follows min and max until it is dirty", () => {
    const element = input("range", { value: "80" });
    const values = [element.value];
    element.max = "50";
    values.push(element.value);
    element.max = "100";
    values.push(element.value);
    element.value = "90";
    element.max = "50";
    values.push(element.value);
    element.max = "100";
    values.push(element.value);
    element.step = "7";
    values.push(element.value);
    return values.join(",");
  });
  run("dirty: a script's multiple makes an email input's value dirty", () => {
    const element = input("email", { value: " a@b.example " });
    element.multiple = true;
    element.setAttribute("value", "c@d.example");
    return JSON.stringify([element.value, element.getAttribute("value")]);
  });
  run("dirty: removing multiple sanitizes again", () => {
    const element = input("email", { multiple: "" });
    element.value = " a@b.example , c@d.example ";
    const before = element.value;
    element.multiple = false;
    return JSON.stringify([before, element.value]);
  });

  // A change of type.
  run("type change: a dirty value goes to the value attribute of a checkbox", () => {
    const element = input("text", { value: "a" });
    element.value = "b";
    element.type = "checkbox";
    return state(element);
  });
  run("type change: an empty dirty value leaves the value attribute", () => {
    const element = input("text", { value: "a" });
    element.value = "";
    element.type = "button";
    return state(element);
  });
  run("type change: a clean value leaves the value attribute", () => {
    const element = input("text", { value: "a" });
    element.type = "hidden";
    return state(element);
  });
  run("type change: a checkbox becomes text with its value attribute", () => {
    const element = input("checkbox", { value: " x\ny " });
    element.value = "z";
    element.type = "text";
    const dirty = element.value;
    element.setAttribute("value", "w");
    return JSON.stringify([dirty, element.value]);
  });
  run("type change: text to file and back", () => {
    const element = input("text", { value: "a" });
    element.value = "b";
    element.type = "file";
    const file = element.value;
    element.type = "text";
    return JSON.stringify([file, element.value, element.getAttribute("value")]);
  });
  run("type change: a dirty value sanitized for number", () => {
    const element = input("text");
    element.value = "12";
    element.type = "number";
    const kept = element.value;
    element.type = "text";
    element.value = "1x";
    element.type = "number";
    const lost = element.value;
    element.type = "text";
    return JSON.stringify([kept, lost, element.value]);
  });
  run("type change: a clean value sanitized for range", () => {
    const element = input("text", { value: "abc" });
    element.type = "range";
    const range = element.value;
    element.type = "text";
    return JSON.stringify([range, element.value]);
  });
  run("type change: a dirty value sanitized for color and back", () => {
    const element = input("text");
    element.value = "#ABCDEF";
    element.type = "color";
    const color = element.value;
    element.type = "text";
    return JSON.stringify([color, element.value]);
  });
  run("type change: a clean email value of another script", () => {
    const element = input("text", { value: "user@exämple.com" });
    element.type = "email";
    return element.value;
  });
  run("type change: the same type in another case", () => {
    const element = input("text");
    element.value = "a\nb";
    element.type = "TEXT";
    return state(element) + element.type;
  });

  // The file type.
  run("file: setting a value that is not empty throws", () => {
    const element = input("file");
    element.value = "C:\\x";
    return element.value;
  });
  run("file: setting the empty string", () => {
    const element = input("file");
    element.value = "";
    return state(element);
  });

  // The parser's attributes, in either order.
  run("parser: a value attribute before and after type=number", () =>
    JSON.stringify([$("p1").value, $("p2").value]),
  );
  run("parser: an email value before its type", () => $("p3").value);
  run("parser: an email input with multiple", () => {
    const values = [$("p4").value, $("p5").value];
    $("p4").setAttribute("value", "z@z.example");
    $("p5").setAttribute("value", "z@z.example");
    values.push($("p4").value, $("p5").value);
    return JSON.stringify(values);
  });
  run("parser: a range value before and after max", () =>
    JSON.stringify([$("p6").value, $("p7").value, $("p8").value]),
  );
  run("parser: an email value of another script", () => $("p9").value);
  run("parser: other modes and types", () =>
    JSON.stringify([$("p10").value, $("p11").value, $("p12").value]),
  );
  run("parser: innerHTML in either order", () => {
    const div = document.createElement("div");
    div.innerHTML =
      '<input value="1&#10;2" type="number"><input value="a&#10;b" type="text"><input value="x" type="email" multiple>';
    return JSON.stringify(Array.from(div.children, (child) => child.value));
  });
  run("parser: an XHTML document in either order", () => {
    const xml = new DOMParser().parseFromString(
      '<html xmlns="http://www.w3.org/1999/xhtml"><body><input value="1&#10;2" type="number"/>' +
        '<input type="number" value="3"/><input value="5" type="range" max="4"/></body></html>',
      "application/xhtml+xml",
    );
    return JSON.stringify(Array.from(xml.getElementsByTagName("input"), (child) => child.value));
  });
  run("parser: document.createElement then setAttribute in order", () => {
    const element = document.createElement("input");
    element.setAttribute("value", "1\n2");
    element.setAttribute("type", "number");
    return element.value;
  });

  // A copy.
  run("clone: a copy keeps a dirty value", () => {
    const element = input("text", { value: "a" });
    element.value = "b";
    const copy = element.cloneNode();
    copy.setAttribute("value", "c");
    return JSON.stringify([copy.value, copy.getAttribute("value")]);
  });
  run("clone: a copy keeps a clean value", () => {
    const element = input("range", { value: "30" });
    const copy = element.cloneNode();
    copy.setAttribute("value", "60");
    return copy.value;
  });
  run("clone: a copy of a number keeps a dirty value", () => {
    const element = input("number");
    element.value = "7";
    return element.cloneNode().value;
  });

  run("clone: a copy has its type", () => {
    const checkbox = input("checkbox").cloneNode();
    const file = input("file").cloneNode();
    let threw = "no";
    try {
      file.value = "x";
    } catch (e) {
      threw = e.name;
    }
    const number = input("number", { value: "abc" }).cloneNode();
    const range = input("range", { max: "10" }).cloneNode();
    return JSON.stringify([checkbox.value, threw, number.value, range.value]);
  });

  // The pseudo-classes that read the value.
  run("selectors: a step mismatch from the value attribute or 0", () => {
    const values = [];
    for (const attributes of [{ step: "2" }, { step: "2", value: "1" }, { step: "2", min: "1" }, { step: "any" }]) {
      const element = input("number", attributes);
      document.body.appendChild(element);
      element.value = "3";
      values.push(element.matches(":invalid"));
      element.remove();
    }
    const week = input("week", { step: "2" });
    document.body.appendChild(week);
    for (const value of ["1970-W01", "1970-W02", "1970-W03"]) {
      week.value = value;
      values.push(week.matches(":invalid"));
    }
    week.remove();
    const date = input("date", { step: "2", value: "2016-01-02" });
    document.body.appendChild(date);
    date.value = "2016-01-03";
    values.push(date.matches(":invalid"));
    date.remove();
    // A step of 0.5005 s is 501 ms in decimal arithmetic, where binary gives 500.
    const time = input("time", { step: "0.5005" });
    document.body.appendChild(time);
    for (const value of ["00:00:00.501", "00:00:00.500"]) {
      time.value = value;
      values.push(time.matches(":invalid"));
    }
    time.remove();
    // A step too large for a double once scaled to milliseconds still mismatches.
    const huge = input("week", { step: "2.97237621505012537e299" });
    document.body.appendChild(huge);
    for (const value of ["1970-W01", "1970-W02"]) {
      huge.value = value;
      values.push(huge.matches(":invalid"));
    }
    huge.remove();
    return values.join(",");
  });
  run("selectors: :placeholder-shown follows a script's value", () => {
    const element = $("p13");
    const before = element.matches(":placeholder-shown");
    element.value = "x";
    const after = element.matches(":placeholder-shown");
    element.value = "";
    return [before, after, element.matches(":placeholder-shown")].join(",");
  });
  run("selectors: :dir() follows a script's value", () => {
    const element = $("p14");
    const before = element.matches(":dir(rtl)");
    element.value = "abc";
    const after = element.matches(":dir(rtl)");
    return [before, after].join(",");
  });
  run("selectors: :in-range and :out-of-range follow a script's value", () => {
    const element = input("number", { min: "0", max: "10" });
    document.body.appendChild(element);
    try {
      const values = [];
      for (const value of ["5", "11", "", "x"]) {
        element.value = value;
        values.push(`${element.matches(":in-range")}/${element.matches(":out-of-range")}`);
      }
      return values.join(",");
    } finally {
      element.remove();
    }
  });
  run("selectors: :invalid follows a script's email value", () => {
    const element = input("email");
    document.body.appendChild(element);
    try {
      element.value = "nope";
      const invalid = element.matches(":invalid");
      element.value = "a@b.example";
      return [invalid, element.matches(":invalid")].join(",");
    } finally {
      element.remove();
    }
  });
  run("selectors: a checkbox's value does not change its checkedness", () => {
    const element = input("checkbox");
    element.value = "x";
    return [element.checked, element.value, element.matches(":checked")].join(",");
  });

  return JSON.stringify(cases);
})();
