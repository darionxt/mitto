// Selects and their options, which tests/test_page_select_options.py runs in the Page program and compares with what
// Chrome 157 gave for the same script on the same markup, in tests/data/select_option_cases.json: the selectedness
// that parsing and scripts give, selectedIndex, value, length, the option list with optgroups, hr and other elements
// inside, options, selectedOptions, add(), remove() and the indexed setter, an option's text, label, value, index,
// selected and form, and the pseudo-classes that read them. Its value is the record as JSON, each case's value or error
// by name.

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
  // A select's state: its selected index, value and each option's text, with * for a selected one.
  const state = (select) =>
    `${select.selectedIndex}|${select.value}|${Array.from(select.options, (o) => (o.selected ? "*" : "") + o.text).join(",")}`;
  const make = (html, attributes = "") => {
    const holder = document.createElement("div");
    holder.innerHTML = `<select ${attributes}>${html}</select>`;
    return holder.firstChild;
  };
  const option = (text, attributes = {}) => {
    const o = document.createElement("option");
    o.textContent = text;
    for (const [name, value] of Object.entries(attributes)) o.setAttribute(name, value);
    return o;
  };

  // What parsing gives.
  run("parsed: last selected wins", () => state($("s1")));
  run("parsed: first enabled option", () => state($("s2")));
  run("parsed: multiple keeps each selected", () => state($("s3")));
  run("parsed: a list box selects none", () => state($("s4")));
  run("parsed: a disabled optgroup's option is skipped", () => state($("s5")));
  run("parsed: options without end tags", () => state($("s10")));
  run("parsed: multiple size=1", () => state($("s12")));
  run("parsed: every option disabled", () => state($("s13")));
  run("parsed: a required select's placeholder", () =>
    [$("s8").matches(":invalid"), $("s8").matches(":required"), state($("s8"))].join(","));

  // An option's text, label and value.
  run("option: text collapses spaces but no-break spaces", () => JSON.stringify($("s6").options[0].text));
  run("option: text skips a script", () => JSON.stringify($("s6").options[1].text));
  run("option: value as written", () => JSON.stringify($("s6").options[1].value));
  run("option: value falls back to text", () => JSON.stringify($("s6").options[0].value));
  run("option: label falls back to text", () => {
    const o = option(" a  b ");
    const before = o.label;
    o.label = "";
    return JSON.stringify([before, o.label, o.text]);
  });
  run("option: text setter replaces children", () => {
    const o = option("x");
    o.appendChild(document.createElement("b")).textContent = "y";
    o.text = " new  text ";
    return [o.childNodes.length, JSON.stringify(o.text), JSON.stringify(o.textContent)].join(",");
  });
  run("option: text setter keeps the selected index", () => {
    const select = make("<option>a</option><option>b</option><option>c</option>");
    select.selectedIndex = 2;
    select.options[0].text = "z";
    return state(select);
  });
  run("option: nested element text", () => option("a").outerHTML + ":" + make("<option>a<i>b<b>c</b></i>d</option>").options[0].text);
  run("option: index", () => {
    const select = make("<option>a</option><optgroup><option>b</option><option>c</option></optgroup><option>d</option>");
    return Array.from(select.querySelectorAll("option"), (o) => o.index).join(",");
  });
  run("option: index without a select", () => [option("a").index, document.createElement("datalist").appendChild(option("b")).index].join(","));
  run("option: form through its select", () => {
    const o = $("s1").options[0];
    return [o.form === $("form1"), show(option("x").form), show($("s2").options[0].form)].join(",");
  });
  run("option: Option()", () => {
    const o = new Option("text", "value", true, false);
    return [o.text, o.value, o.defaultSelected, o.selected, o.hasAttribute("selected"), o.outerHTML].join(",");
  });
  run("option: Option() selected", () => {
    const a = new Option("a", undefined, false, true);
    const b = new Option();
    return [a.selected, a.defaultSelected, a.hasAttribute("value"), JSON.stringify(b.text), b.childNodes.length].join(",");
  });

  // An option's selectedness and dirtiness.
  run("selected: setting the attribute of a clean option", () => {
    const o = option("a");
    o.setAttribute("selected", "");
    const first = o.selected;
    o.removeAttribute("selected");
    return [first, o.selected].join(",");
  });
  run("selected: a dirty option ignores its attribute", () => {
    const o = option("a");
    o.selected = true;
    o.removeAttribute("selected");
    o.setAttribute("selected", "");
    o.removeAttribute("selected");
    return o.selected;
  });
  run("selected: a select's option stays clean when nothing changes", () => {
    const select = make("<option>a</option><option>b</option>");
    select.options[0].selected = true;
    select.options[1].setAttribute("selected", "");
    return state(select);
  });
  run("selected: false in a menu list resets", () => {
    const select = make("<option>a</option><option>b</option>");
    select.options[1].selected = true;
    select.options[1].selected = false;
    return state(select);
  });
  run("selected: false in a list box", () => {
    const select = make("<option>a</option><option selected>b</option>", "size=4");
    select.options[1].selected = false;
    return state(select);
  });
  run("selected: true in a menu list deselects the rest", () => {
    const select = make("<option>a</option><option>b</option><option>c</option>");
    select.options[2].selected = true;
    select.options[1].selected = true;
    return state(select);
  });
  run("selected: true in a multiple select", () => {
    const select = make("<option>a</option><option>b</option><option>c</option>", "multiple");
    select.options[2].selected = true;
    select.options[0].selected = true;
    return state(select);
  });

  // selectedIndex and value.
  run("selectedIndex: set", () => {
    const select = make("<option>a</option><option>b</option>");
    const log = [];
    select.selectedIndex = 1;
    log.push(state(select));
    select.selectedIndex = -1;
    log.push(state(select));
    select.selectedIndex = 7;
    log.push(state(select));
    return log.join(" ");
  });
  run("selectedIndex: set on a multiple select", () => {
    const select = make("<option selected>a</option><option selected>b</option><option>c</option>", "multiple");
    select.selectedIndex = 2;
    return state(select);
  });
  run("value: set", () => {
    const select = make("<option value=x>a</option><option>b</option>");
    const log = [];
    select.value = "b";
    log.push(state(select));
    select.value = "x";
    log.push(state(select));
    select.value = "nothing";
    log.push(state(select));
    return log.join(" ");
  });
  run("value: the first of equal values", () => {
    const select = make("<option>a</option><option value=a>b</option>");
    select.value = "a";
    return state(select);
  });
  run("type", () => [$("s1").type, $("s3").type, $("s12").type, document.createElement("select").type].join(","));
  run("size", () => [$("s1").size, $("s4").size, make("", "size=-1").size, make("", "size=x").size].join(","));

  // length and the option list.
  run("length: grows with empty options", () => {
    const select = make("<option>a</option>");
    select.length = 3;
    return [select.length, select.innerHTML, state(select)].join(" ");
  });
  run("length: shrinks", () => {
    const select = make("<option>a</option><optgroup><option>b</option></optgroup><option selected>c</option>");
    select.length = 1;
    return [select.length, select.innerHTML, state(select)].join(" ");
  });
  run("length: past the limit", () => {
    const select = make("<option>a</option>");
    select.length = 100001;
    return select.length;
  });
  run("list: options inside other elements", () => {
    const select = document.createElement("select");
    select.innerHTML = "<option>a</option>";
    const div = select.appendChild(document.createElement("div"));
    div.appendChild(option("in div"));
    select.appendChild(document.createElement("hr"));
    const datalist = select.appendChild(document.createElement("datalist"));
    datalist.appendChild(option("in datalist"));
    const outer = select.appendChild(document.createElement("optgroup"));
    outer.appendChild(option("in optgroup"));
    const inner = outer.appendChild(document.createElement("optgroup"));
    inner.appendChild(option("in nested optgroup"));
    const inOption = select.appendChild(option("parent"));
    inOption.appendChild(option("in option"));
    const nested = select.appendChild(document.createElement("select"));
    nested.appendChild(option("in nested select"));
    select.appendChild(option("last"));
    return [state(select), select.length, select.options.length, nested.length].join(" ");
  });
  run("list: an option in a div is selected by default", () => {
    const select = document.createElement("select");
    const div = select.appendChild(document.createElement("div"));
    div.appendChild(option("a"));
    return state(select);
  });

  // options.
  run("options: the same object", () => [$("s1").options === $("s1").options, show($("s1").options)].join(","));
  run("options: item, namedItem and named properties", () => {
    const options = $("s11").options;
    return [
      options.item(0).text,
      options.namedItem("o1").text,
      options.namedItem("n2").text,
      options.n1.text,
      options["n2"].text,
      show(options.namedItem("none")),
      show(options[5]),
      "o1" in options,
      Object.getOwnPropertyNames(options).join(" "),
    ].join(",");
  });
  run("options: add with a before index", () => {
    const select = make("<option>a</option><optgroup><option>b</option></optgroup>");
    select.options.add(option("x"), 1);
    select.add(option("y"), 0);
    select.add(option("z"), 99);
    return select.innerHTML;
  });
  run("options: add with a before element", () => {
    const select = make("<option>a</option><option>b</option>");
    select.add(option("x"), select.options[1]);
    return select.innerHTML;
  });
  run("options: add an optgroup", () => {
    const select = make("<option>a</option>");
    const group = document.createElement("optgroup");
    group.appendChild(option("g"));
    select.add(group, null);
    return [select.innerHTML, state(select)].join(" ");
  });
  run("options: add before an element not in it", () => {
    const select = make("<option>a</option>");
    select.add(option("x"), document.createElement("option"));
  });
  run("options: add a selected option", () => {
    const select = make("<option>a</option><option>b</option>");
    select.add(option("x", { selected: "" }));
    return state(select);
  });
  run("options: add its own ancestor", () => {
    const select = make("<option>a</option>");
    const group = document.createElement("optgroup");
    group.appendChild(select);
    select.add(group);
  });
  run("options: remove", () => {
    const select = make("<option>a</option><option>b</option><option>c</option>");
    select.remove(1);
    select.options.remove(-1);
    select.options.remove(9);
    return state(select);
  });
  run("options: remove() of ChildNode", () => {
    const holder = document.createElement("div");
    const select = holder.appendChild(make("<option>a</option>"));
    select.remove();
    return holder.childNodes.length;
  });
  run("options: indexed setter replaces", () => {
    const select = make("<option>a</option><option selected>b</option><option>c</option>");
    select.options[1] = option("x");
    return [select.innerHTML, state(select)].join(" ");
  });
  run("options: indexed setter pads", () => {
    const select = make("<option>a</option>");
    select[3] = option("x");
    return [select.innerHTML, select.length].join(" ");
  });
  run("options: indexed setter with a selected option", () => {
    const select = make("<option>a</option><option>b</option>");
    select[2] = option("x", { selected: "" });
    return state(select);
  });
  run("options: indexed setter with null removes", () => {
    const select = make("<option>a</option><option>b</option>");
    select.options[0] = null;
    select[5] = null;
    return state(select);
  });
  run("options: indexed setter with another type", () => {
    const select = make("<option>a</option>");
    select.options[0] = document.createElement("div");
  });
  run("options: indexed getter of the select", () => {
    const select = make("<option>a</option><option>b</option>");
    return [select[1].text, show(select[2]), 1 in select, 2 in select, select.item(0).text, show(select.item(2)), select.namedItem("x")].join(",");
  });
  run("options: selectedIndex", () => {
    const select = make("<option>a</option><option>b</option>");
    select.options.selectedIndex = 1;
    return [select.options.selectedIndex, state(select)].join(" ");
  });
  run("options: length setter", () => {
    const select = make("<option>a</option><option>b</option>");
    select.options.length = 1;
    const one = select.length;
    select.options.length = 2;
    return [one, select.length, select.innerHTML].join(" ");
  });
  run("options: live through textContent", () => {
    const select = make("<option>a</option><option>b</option>");
    const options = select.options;
    select.textContent = "";
    const empty = options.length;
    select.appendChild(option("c"));
    return [empty, options.length, state(select)].join(" ");
  });

  // selectedOptions.
  run("selectedOptions: live", () => {
    const select = make("<option>a</option><option>b</option><option>c</option>", "multiple");
    const selected = select.selectedOptions;
    const log = [selected.length];
    select.options[0].selected = true;
    select.options[2].selected = true;
    log.push(Array.from(selected, (o) => o.text).join(""));
    select.options[0].selected = false;
    log.push(Array.from(selected, (o) => o.text).join(""));
    return [log.join(" "), selected === select.selectedOptions, show(selected)].join(",");
  });
  run("selectedOptions: not of a nested select", () => {
    const select = make("<option>a</option>");
    const nested = select.appendChild(document.createElement("select"));
    nested.appendChild(option("b", { selected: "" }));
    return [select.selectedOptions.length, nested.selectedOptions.length].join(",");
  });

  // Inserting and removing options.
  run("insert: a selected option deselects the rest", () => {
    const select = make("<option>a</option><option selected>b</option>");
    select.appendChild(option("c", { selected: "" }));
    return state(select);
  });
  run("insert: into an empty select", () => {
    const select = document.createElement("select");
    select.appendChild(option("a"));
    select.appendChild(option("b"));
    return state(select);
  });
  run("insert: a disabled option first", () => {
    const select = document.createElement("select");
    select.appendChild(option("a", { disabled: "" }));
    const one = state(select);
    select.appendChild(option("b"));
    return [one, state(select)].join(" ");
  });
  run("insert: into a list box", () => {
    const select = document.createElement("select");
    select.size = 2;
    select.appendChild(option("a"));
    return state(select);
  });
  run("remove: the selected option", () => {
    const select = make("<option>a</option><option selected>b</option><option>c</option>");
    select.options[1].remove();
    return state(select);
  });
  run("remove: an optgroup with the selected option", () => {
    const select = make("<option>a</option><optgroup><option selected>b</option></optgroup>");
    select.querySelector("optgroup").remove();
    return state(select);
  });
  run("remove: the option from a div", () => {
    const select = make("<option>a</option><div><option selected>b</option></div>");
    select.querySelector("div option").remove();
    return state(select);
  });
  run("move: an option between selects", () => {
    const one = make("<option>a</option><option selected>b</option>");
    const two = make("<option>c</option>");
    two.appendChild(one.options[1]);
    return [state(one), state(two)].join(" ");
  });
  run("move: moveBefore within a select", () => {
    document.body.append(make("<option>a</option><option>b</option><option selected>c</option>"));
    const select = document.body.lastChild;
    select.moveBefore(select.options[2], select.options[0]);
    const result = state(select);
    select.remove();
    return result;
  });
  run("move: moveBefore into another select", () => {
    const one = make("<option>a</option><option selected>b</option>");
    const two = make("<option>c</option>");
    document.body.append(one, two);
    two.moveBefore(one.options[1], null);
    const result = [state(one), state(two)].join(" ");
    one.remove();
    two.remove();
    return result;
  });

  // multiple and size.
  run("multiple: on keeps the first selection", () => {
    const select = make("<option>a</option><option selected>b</option>");
    select.multiple = true;
    select.options[0].selected = true;
    return state(select);
  });
  run("multiple: off keeps the first selection", () => {
    const select = make("<option>a</option><option selected>b</option><option selected>c</option>", "multiple");
    select.multiple = false;
    return state(select);
  });
  run("multiple: off with nothing selected", () => {
    const select = make("<option>a</option><option>b</option>", "multiple");
    select.multiple = false;
    return state(select);
  });
  run("size: to a list box keeps the selection", () => {
    const select = make("<option>a</option><option>b</option>");
    select.size = 4;
    const one = state(select);
    select.options[0].selected = false;
    const two = state(select);
    select.size = 1;
    return [one, two, state(select)].join(" ");
  });

  // Disabled options and optgroups.
  run("disabled: an optgroup's option", () => {
    const o = $("s5").options[0];
    return [o.disabled, o.matches(":disabled"), o.matches(":enabled")].join(",");
  });
  run("disabled: a disabled select's options and optgroups", () =>
    Array.from($("s9").querySelectorAll("option, optgroup"), (e) => `${e.localName}:${e.matches(":disabled")}:${e.matches(":enabled")}:${e.disabled}`).join(","));
  run("disabled: setting selected on a disabled option", () => {
    const select = make("<option>a</option><option disabled>b</option>");
    select.options[1].selected = true;
    return state(select);
  });
  run("disabled: selectedIndex to a disabled option", () => {
    const select = make("<option>a</option><option disabled>b</option>");
    select.selectedIndex = 1;
    return state(select);
  });

  // Pseudo-classes.
  run(":checked and :default", () => {
    const select = make("<option>a</option><option selected>b</option><option>c</option>");
    select.selectedIndex = 2;
    return Array.from(select.options, (o) => `${o.matches(":checked")}${o.matches(":default")}`).join(",");
  });
  run(":checked of an option without a select", () => {
    const o = option("a");
    const one = o.matches(":checked");
    o.selected = true;
    return [one, o.matches(":checked")].join(",");
  });
  run(":invalid of a required select", () => {
    const select = make('<option value="">x</option><option>a</option>', "required");
    const log = [select.matches(":invalid")];
    select.selectedIndex = 1;
    log.push(select.matches(":invalid"));
    select.multiple = true;
    select.selectedIndex = 0;
    log.push(select.matches(":invalid"));
    select.selectedIndex = -1;
    log.push(select.matches(":invalid"));
    return log.join(",");
  });

  // A clone.
  run("clone: selectedness comes from attributes", () => {
    const select = make("<option>a</option><option>b</option>");
    select.selectedIndex = 1;
    const copy = select.cloneNode(true);
    return [state(select), state(copy)].join(" ");
  });
  run("clone: a multiple list box's attributes", () => {
    const copy = make("<option>a</option><option selected>b</option>", "multiple size=3").cloneNode(true);
    return [copy.type, copy.size, state(copy)].join(" ");
  });
  run("clone: an option's selected attribute", () => {
    const o = option("a", { selected: "" });
    o.selected = false;
    return [o.cloneNode().selected, option("b").cloneNode().selected].join(",");
  });

  // Attributes of another namespace.
  run("namespace: disabled, selected and required of another namespace", () => {
    const select = make("<option>a</option><option>b</option>");
    select.options[0].setAttributeNS("urn:x", "disabled", "");
    select.options[1].setAttributeNS("urn:x", "selected", "");
    select.setAttributeNS("urn:x", "required", "");
    const group = document.createElement("optgroup");
    group.setAttributeNS("urn:x", "disabled", "");
    const placeholder = make('<option value="">x</option><option>a</option>');
    placeholder.setAttributeNS("urn:x", "required", "");
    return [
      select.options[0].matches(":disabled"),
      select.options[1].matches(":default"),
      select.matches(":required"),
      group.matches(":disabled"),
      placeholder.matches(":invalid"),
      state(select),
    ].join(",");
  });

  // Removing all of a select's children at once.
  for (const [name, clear] of Object.entries({
    replaceChildren: (select) => select.replaceChildren(),
    textContent: (select) => {
      select.textContent = "";
    },
    innerHTML: (select) => {
      select.innerHTML = "<option>x</option>";
    },
    "removeChild one at a time": (select) => {
      while (select.firstChild) select.removeChild(select.firstChild);
    },
  })) {
    run(`remove all: ${name}`, () => {
      const select = make("<option>a</option><option>b</option><option>c</option>");
      const options = Array.from(select.options);
      const grouped = make("<optgroup><option>a</option></optgroup><optgroup><option>b</option></optgroup>");
      const groupedOptions = Array.from(grouped.options);
      const mixed = make("<option>a</option><optgroup><option>b</option><option>c</option></optgroup><option>d</option>");
      mixed.options[2].selected = true;
      const mixedOptions = Array.from(mixed.options);
      clear(select);
      clear(grouped);
      clear(mixed);
      const selected = (list) => list.map((o) => (o.selected ? "*" : "-")).join("");
      return [selected(options), state(select), selected(groupedOptions), selected(mixedOptions)].join(" ");
    });
  }

  return JSON.stringify(cases);
})();
