// Selectedcontent, datalist and showPicker(), which tests/test_page_selected_content.py runs in the Page program and
// compares with what Chrome 157 gave for the same script on the same markup, in tests/data/selected_content_cases.json:
// what parsing and scripts copy into a select's selectedcontent elements and when, the ones that copy nothing, a
// datalist's options, an input's list, showPicker()'s checks, and which options watch their descendants with a mutation
// observer of their own. Its value is the record as JSON, each case's value or error by name.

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
  const microtask = () => new Promise((resolve) => queueMicrotask(resolve));
  const settle = async () => {
    for (let i = 0; i < 4; i++) await microtask();
  };
  // A connected select made from markup, with a selectedcontent in its button, and that selectedcontent.
  const holder = document.createElement("div");
  document.body.append(holder);
  const make = (options, attributes = "") => {
    const div = document.createElement("div");
    holder.append(div);
    div.innerHTML = `<select ${attributes}><button><selectedcontent></selectedcontent></button>${options}</select>`;
    const select = div.firstChild;
    return [select, select.querySelector("selectedcontent")];
  };
  const option = (html, attributes = {}) => {
    const o = document.createElement("option");
    o.innerHTML = html;
    for (const [name, value] of Object.entries(attributes)) o.setAttribute(name, value);
    return o;
  };

  // What parsing copies.
  run("parsed: the selected option", () => $("sc1").innerHTML);
  run("parsed: the only option", () => $("sc2").innerHTML);
  run("parsed: a multiple select", () => $("sc3").innerHTML);
  run("parsed: after the options", () => $("sc4").innerHTML);
  run("parsed: two selectedcontents", () => `${$("sc5a").innerHTML}|${$("sc5b").innerHTML}`);
  run("parsed: one in an option", () => `${$("p6").innerHTML}|${$("sc6") && $("sc6").innerHTML}`);
  run("parsed: past a disabled option", () => $("sc7").innerHTML);
  run("parsed: no options", () => $("sc8").innerHTML);
  run("parsed: a disabled select", () => $("sc9").innerHTML);
  run("parsed: the copy is not the option's", () => $("sc1").querySelector("b") !== $("p1").options[1].querySelector("b"));

  // What scripts copy, at once.
  run("selectedIndex", () => {
    const [s, sc] = make("<option>a</option><option>b<b>!</b></option>");
    const before = sc.innerHTML;
    s.selectedIndex = 1;
    return `${before}|${sc.innerHTML}`;
  });
  run("selectedIndex -1", () => {
    const [s, sc] = make("<option>a</option>");
    s.selectedIndex = -1;
    return `${s.selectedIndex}|${sc.innerHTML}|${sc.childNodes.length}`;
  });
  run("value", () => {
    const [s, sc] = make("<option>a</option><option value=v>b</option>");
    s.value = "v";
    return sc.innerHTML;
  });
  run("value of none", () => {
    const [s, sc] = make("<option>a</option>");
    s.value = "none";
    return `${s.selectedIndex}|${sc.innerHTML}`;
  });
  run("option.selected", () => {
    const [s, sc] = make("<option>a</option><option>b</option>");
    s.options[1].selected = true;
    return sc.innerHTML;
  });
  run("option.selected false", () => {
    const [s, sc] = make("<option>a</option><option selected>b</option>");
    s.options[1].selected = false;
    return `${s.selectedIndex}|${sc.innerHTML}`;
  });
  run("selected attribute of a clean option", () => {
    const [s, sc] = make("<option>a</option><option>b</option>");
    s.options[1].setAttribute("selected", "");
    return sc.innerHTML;
  });
  run("selected attribute of a dirty option", () => {
    const [s, sc] = make("<option>a</option><option>b</option>");
    s.options[1].selected = true;
    s.options[0].selected = true;
    const before = sc.innerHTML;
    s.options[1].setAttribute("selected", "");
    const added = `${s.selectedIndex}|${sc.innerHTML}`;
    s.options[0].setAttribute("selected", "");
    s.options[0].removeAttribute("selected");
    return `${before}|${added}|${s.selectedIndex}|${sc.innerHTML}`;
  });
  run("selected attribute removed", () => {
    const [s, sc] = make("<option>a</option><option selected>b</option>");
    s.options[1].removeAttribute("selected");
    return `${s.selectedIndex}|${sc.innerHTML}`;
  });
  run("a selected option appended", () => {
    const [s, sc] = make("<option>a</option>");
    s.append(option("n<u>!</u>", { selected: "" }));
    return sc.innerHTML;
  });
  run("a selected option in an optgroup appended", () => {
    const [s, sc] = make("<option>a</option>");
    const group = document.createElement("optgroup");
    group.append(option("g", { selected: "" }));
    s.append(group);
    return sc.innerHTML;
  });
  run("an option appended", () => {
    const [s, sc] = make("<option>a</option>");
    s.append(option("n"));
    return `${s.selectedIndex}|${sc.innerHTML}`;
  });
  run("an option's text changed", () => {
    const [s, sc] = make("<option>a</option>");
    s.options[0].textContent = "changed";
    return sc.innerHTML;
  });
  run("a selectedcontent appended", () => {
    const [s] = make("<option>a</option><option selected>b</option>");
    const sc = document.createElement("selectedcontent");
    s.append(sc);
    return sc.innerHTML;
  });
  run("a selectedcontent with children appended", () => {
    const [s] = make("<option>a</option>");
    const sc = document.createElement("selectedcontent");
    sc.innerHTML = "<p>old</p>";
    s.querySelector("button").append(sc);
    return sc.innerHTML;
  });
  run("a selectedcontent removed", () => {
    const [s, sc] = make("<option>a</option><option>b</option>");
    sc.remove();
    s.selectedIndex = 1;
    return sc.innerHTML;
  });
  run("a detached select", () => {
    const s = document.createElement("select");
    s.innerHTML = "<button><selectedcontent></selectedcontent></button><option>a</option><option>b</option>";
    const sc = s.querySelector("selectedcontent");
    const before = sc.innerHTML;
    s.selectedIndex = 1;
    return `${before}|${sc.innerHTML}`;
  });
  run("a selectedcontent appended to a detached select", () => {
    const s = document.createElement("select");
    s.append(option("a"));
    const sc = document.createElement("selectedcontent");
    s.append(sc);
    const before = sc.innerHTML;
    holder.append(s);
    return `${before}|${sc.innerHTML}`;
  });
  run("a selected option appended to a detached select", () => {
    const s = document.createElement("select");
    const sc = document.createElement("selectedcontent");
    s.append(sc);
    s.append(option("x", { selected: "" }));
    return sc.innerHTML;
  });
  run("nested selects", () => {
    const outer = document.createElement("select");
    const inner = document.createElement("select");
    const sc = document.createElement("selectedcontent");
    inner.append(sc, option("i"));
    outer.append(inner, option("o"));
    holder.append(outer);
    inner.selectedIndex = 0;
    outer.selectedIndex = 0;
    return sc.innerHTML;
  });
  run("a selectedcontent in a selectedcontent", () => {
    const [s, sc] = make("<option>a</option><option>b</option>");
    const wrapper = document.createElement("selectedcontent");
    const inner = document.createElement("selectedcontent");
    inner.textContent = "x";
    wrapper.append(inner);
    s.querySelector("button").append(wrapper);
    const before = `${wrapper.innerHTML}|${inner.textContent}`;
    s.selectedIndex = 1;
    return `${before}|${sc.innerHTML}|${wrapper.innerHTML}|${show(inner.parentNode)}`;
  });
  run("a selectedcontent in an option", () => {
    const [s] = make("<option>a</option><option>b</option>");
    const sc = document.createElement("selectedcontent");
    s.options[0].append(sc);
    s.selectedIndex = 1;
    return `${sc.innerHTML}|${s.querySelector("button selectedcontent").innerHTML}`;
  });
  run("multiple set", () => {
    const [s, sc] = make("<option>a</option><option>b</option>");
    s.multiple = true;
    s.options[1].selected = true;
    return sc.innerHTML;
  });
  run("multiple removed", () => {
    const [s, sc] = make("<option>a</option><option>b</option>", "multiple");
    s.options[1].selected = true;
    const before = sc.innerHTML;
    s.multiple = false;
    return `${before}|${sc.innerHTML}`;
  });
  run("size set", () => {
    const [s, sc] = make("<option>a</option><option selected>b</option>");
    s.size = 4;
    const listbox = sc.innerHTML;
    s.selectedIndex = 0;
    return `${listbox}|${sc.innerHTML}`;
  });
  run("size back to 1", () => {
    const [s, sc] = make("<option>a</option><option>b</option>", "size=4");
    const before = sc.innerHTML;
    s.size = 1;
    return `${before}|${s.selectedIndex}|${sc.innerHTML}`;
  });
  run("the copy is deep", () => {
    const [s, sc] = make('<option>a</option><option><span id="dup" class="c" data-x="1">b<em>c</em></span></option>');
    s.selectedIndex = 1;
    return `${sc.innerHTML}|${document.querySelectorAll("#dup").length}`;
  });
  run("the option's label is not copied", () => {
    const [s, sc] = make('<option label="L">a</option><option label="M"></option>');
    s.selectedIndex = 1;
    return `${sc.innerHTML}|${sc.childNodes.length}`;
  });
  run("each selectedcontent", () => {
    const [s, sc] = make("<option>a</option><option>b</option>");
    const second = document.createElement("selectedcontent");
    s.querySelector("button").append(second);
    s.selectedIndex = 1;
    return `${sc.innerHTML}|${second.innerHTML}`;
  });
  run("mutation records", () => {
    const [s, sc] = make("<option>a<b>b</b></option><option>c</option>");
    const observer = new MutationObserver(() => {});
    observer.observe(sc, { childList: true, subtree: true });
    s.selectedIndex = 1;
    s.selectedIndex = 1;
    const records = observer.takeRecords();
    return records.map((r) => `${r.type}:${r.removedNodes.length}-${r.addedNodes.length}`).join(",");
  });
  run("a custom element copied", () => {
    const log = [];
    customElements.define(
      "x-copied",
      class extends HTMLElement {
        constructor() {
          super();
          log.push("constructor");
        }
        connectedCallback() {
          log.push("connected:" + (this.parentNode && this.parentNode.localName));
        }
      },
    );
    const [s] = make("<option>a</option><option><x-copied></x-copied></option>");
    log.length = 0;
    s.selectedIndex = 1;
    return log.join(",");
  });

  // Many children, whose copying tests/test_page_selected_content.py times by itself.
  run("an option of 200,000 children copied", () => {
    const [s, sc] = make("<option>a</option><option></option>");
    const fragment = document.createDocumentFragment();
    for (let i = 0; i < 200000; i++) fragment.append(document.createElement("i"));
    s.options[1].append(fragment);
    s.selectedIndex = 1;
    return `${sc.childNodes.length}|${sc.lastChild.localName}`;
  });
  run("replaceChildren() of 100,000 nodes", () => {
    const div = document.createElement("div");
    const nodes = Array.from({ length: 100000 }, (_, i) => document.createTextNode(String(i)));
    div.replaceChildren(...nodes);
    return `${div.childNodes.length}|${div.lastChild.data}`;
  });

  // What waits for a microtask.
  await runAsync("the selected option removed", async () => {
    const [s, sc] = make("<option>a</option><option selected>b</option>");
    s.options[1].remove();
    const before = sc.innerHTML;
    await microtask();
    return `${before}|${s.selectedIndex}|${sc.innerHTML}`;
  });
  await runAsync("an option removed", async () => {
    const [s, sc] = make("<option>a</option><option selected>b</option>");
    s.options[0].remove();
    await microtask();
    return sc.innerHTML;
  });
  await runAsync("the last option removed", async () => {
    const [s, sc] = make("<option>a</option>");
    s.options[0].remove();
    const before = sc.innerHTML;
    await microtask();
    return `${before}|${sc.innerHTML}|${sc.childNodes.length}`;
  });
  await runAsync("replaceChildren", async () => {
    const [s, sc] = make("<option>a</option>");
    const button = s.querySelector("button");
    s.replaceChildren(button, option("r"), option("q", { selected: "" }));
    const before = sc.innerHTML;
    await microtask();
    return `${before}|${sc.innerHTML}`;
  });
  await runAsync("moveBefore a selected option", async () => {
    const [s1, sc1] = make("<option>a</option>");
    const [s2] = make("<option>b</option><option>c</option>");
    s1.moveBefore(s2.options[0], null);
    const before = `${s1.value}|${s2.value}|${sc1.innerHTML}`;
    await microtask();
    return `${before}|${sc1.innerHTML}`;
  });
  await runAsync("moveBefore a selectedcontent", async () => {
    const [, sc1] = make("<option>a</option>");
    const [s2] = make("<option>b</option>");
    s2.querySelector("button").moveBefore(sc1, null);
    const before = sc1.innerHTML;
    await microtask();
    return `${before}|${sc1.innerHTML}`;
  });
  await runAsync("moveBefore within its select", async () => {
    const [s, sc] = make("<option>a</option><option selected>b</option>");
    s.moveBefore(s.options[1], s.options[0]);
    const before = sc.innerHTML;
    await microtask();
    return `${before}|${s.selectedIndex}|${sc.innerHTML}`;
  });
  await runAsync("moveBefore a selectedcontent: order with a mutation observer", async () => {
    const [, sc1] = make("<option>a</option>");
    const [s2] = make("<option>b</option>");
    // Chrome's own observer of a menu list's selected option has had records from the parse, so its delivery is
    // queued already; once it has run, the order is the move's own.
    await settle();
    const button = s2.querySelector("button");
    const log = [];
    const observer = new MutationObserver((records) => log.push(`observer:${records.length}:${sc1.innerHTML}`));
    observer.observe(button, { childList: true });
    button.moveBefore(sc1, null);
    queueMicrotask(() => log.push(`after:${sc1.innerHTML}`));
    await microtask();
    await microtask();
    observer.disconnect();
    return log.join(",");
  });
  await runAsync("moveBefore a selected option: order with a mutation observer", async () => {
    const [s1, sc1] = make("<option>a</option>");
    const [s2] = make("<option>b</option><option>c</option>");
    await settle();
    const log = [];
    const observer = new MutationObserver((records) => log.push(`observer:${records.length}:${sc1.innerHTML}`));
    observer.observe(s1, { childList: true });
    s1.moveBefore(s2.options[0], null);
    queueMicrotask(() => log.push(`after:${sc1.innerHTML}`));
    await microtask();
    await microtask();
    observer.disconnect();
    return log.join(",");
  });
  await runAsync("a custom element copied after removal", async () => {
    const log = [];
    customElements.define(
      "x-later",
      class extends HTMLElement {
        connectedCallback() {
          log.push("connected");
        }
      },
    );
    const [s] = make("<option><x-later></x-later></option><option selected>b</option>");
    log.length = 0;
    s.options[1].remove();
    const before = log.join(",");
    await microtask();
    await microtask();
    return `${before}|${log.join(",")}`;
  });

  // A datalist's options.
  run("datalist: options", () => {
    const options = $("dl1").options;
    return `${show(options)}|${options.length}|${Array.from(options, (o) => o.value).join(",")}|${options === $("dl1").options}`;
  });
  run("datalist: live", () => {
    const list = document.createElement("datalist");
    const options = list.options;
    list.append(option("x"));
    list.innerHTML += "<div><option>y</option></div>";
    return `${options.length}|${options[1].text}|${options.item(0).text}|${show(options.namedItem("n"))}`;
  });
  run("datalist: named items", () => {
    const list = document.createElement("datalist");
    list.innerHTML = '<option id="i">a</option><option name="n">b</option>';
    return `${list.options.namedItem("i").text}|${list.options.namedItem("n").text}|${show(list.options.i)}`;
  });
  run("datalist: interface", () => `${show($("dl1"))}|${"options" in HTMLDataListElement.prototype}`);
  run("selectedcontent: interface", () => `${show($("sc1"))}|${Object.getOwnPropertyNames(HTMLSelectedContentElement.prototype).join(",")}`);

  // An input's list.
  run("list: the datalist", () => $("in1").list === $("dl1"));
  run("list: by type", () =>
    ["text", "search", "url", "tel", "email", "password", "number", "range", "color", "date", "month", "week", "time",
      "datetime-local", "checkbox", "radio", "file", "hidden", "submit", "image", "reset", "button"].map((type) => {
      const input = document.createElement("input");
      input.type = type;
      input.setAttribute("list", "dl1");
      document.body.append(input);
      const result = `${type}:${input.list === $("dl1")}`;
      input.remove();
      return result;
    }).join(","),
  );
  run("list: no attribute, empty, missing, not a datalist", () => {
    const input = document.createElement("input");
    document.body.append(input);
    const results = [show(input.list)];
    for (const value of ["", "nothing", "fs1", "DL1"]) {
      input.setAttribute("list", value);
      results.push(show(input.list));
    }
    input.remove();
    return results.join(",");
  });
  run("list: detached", () => {
    const div = document.createElement("div");
    div.innerHTML = '<input list="d"><datalist id="d"></datalist>';
    return div.firstChild.list === div.lastChild;
  });
  run("list: a detached input finds no datalist of the document", () => {
    const input = document.createElement("input");
    input.setAttribute("list", "dl1");
    return show(input.list);
  });
  run("list: the first of an ID", () => {
    const div = document.createElement("div");
    div.innerHTML = '<input list="d"><span id="d"></span><datalist id="d"></datalist>';
    document.body.append(div);
    const result = show(div.firstChild.list);
    div.remove();
    return result;
  });
  run("list: follows the ID", () => {
    const div = document.createElement("div");
    div.innerHTML = '<input list="d"><datalist id="e"></datalist>';
    document.body.append(div);
    const before = show(div.firstChild.list);
    div.lastChild.id = "d";
    const result = `${before}|${div.firstChild.list === div.lastChild}`;
    div.remove();
    return result;
  });
  run("list: a reference target", () => {
    const host = document.createElement("div");
    host.id = "host";
    const root = host.attachShadow({ mode: "open", referenceTarget: "inner" });
    root.innerHTML = '<datalist id="inner"><option>s</option></datalist>';
    const input = document.createElement("input");
    input.setAttribute("list", "host");
    document.body.append(host, input);
    const result = `${input.list === host}|${root.referenceTarget}`;
    host.remove();
    input.remove();
    return result;
  });
  run("list: a host without a reference target", () => {
    const host = document.createElement("datalist");
    host.id = "host2";
    const input = document.createElement("input");
    input.setAttribute("list", "host2");
    document.body.append(host, input);
    const result = input.list === host;
    host.remove();
    input.remove();
    return result;
  });
  run("list: a reference target that is not a datalist", () => {
    const host = document.createElement("div");
    host.id = "host3";
    const root = host.attachShadow({ mode: "open", referenceTarget: "inner" });
    root.innerHTML = '<span id="inner"></span>';
    const input = document.createElement("input");
    input.setAttribute("list", "host3");
    document.body.append(host, input);
    const result = show(input.list);
    host.remove();
    input.remove();
    return result;
  });

  // showPicker().
  run("showPicker: select", () => $("p1").showPicker());
  // A menu list's selected option that has an element child watches its descendants with a mutation observer of its
  // own, Blink's OptionTextObserver, whose records queue the delivery of every observer. A microtask queued after
  // `change()` runs after a page's observer if `change()` gave that observer a record, and before it if not.
  const ownObserverOrder = async (change) => {
    await settle();
    const log = [];
    const observer = new MutationObserver(() => log.push("observer"));
    observer.observe(holder, { attributes: true });
    change();
    queueMicrotask(() => log.push("micro"));
    holder.toggleAttribute("data-own");
    await settle();
    observer.disconnect();
    return log.join(",");
  };
  await runAsync("own observer: a selected option with an element child", async () => {
    const [s] = make("<option><span>a</span></option>");
    return ownObserverOrder(() => (s.options[0].firstChild.firstChild.data = "b"));
  });
  await runAsync("own observer: a selected option of text only", async () => {
    const [s] = make("<option>a</option>");
    return ownObserverOrder(() => (s.options[0].firstChild.data = "b"));
  });
  await runAsync("own observer: an option with an element child, not selected", async () => {
    const [s] = make("<option>a</option><option><span>b</span></option>");
    return ownObserverOrder(() => (s.options[1].firstChild.firstChild.data = "c"));
  });
  await runAsync("own observer: once selected", async () => {
    const [s] = make("<option>a</option><option><span>b</span></option>");
    s.selectedIndex = 1;
    return ownObserverOrder(() => (s.options[1].firstChild.firstChild.data = "c"));
  });
  await runAsync("own observer: once deselected", async () => {
    const [s] = make("<option><span>a</span></option><option>b</option>");
    s.selectedIndex = 1;
    return ownObserverOrder(() => (s.options[0].firstChild.firstChild.data = "c"));
  });
  await runAsync("own observer: an element child that a script appends", async () => {
    const [s] = make("<option>a</option>");
    const b = document.createElement("b");
    s.options[0].append(b);
    return ownObserverOrder(() => b.append("c"));
  });
  await runAsync("own observer: a selected option's new text child", async () => {
    const [s] = make("<option><span>a</span></option>");
    return ownObserverOrder(() => s.options[0].append("b"));
  });
  await runAsync("own observer: a removed option keeps it", async () => {
    const [s] = make("<option><span>a</span></option><option>b</option>");
    const o = s.options[0];
    o.remove();
    return `${o.selected}|${await ownObserverOrder(() => (o.firstChild.firstChild.data = "c"))}`;
  });
  await runAsync("own observer: a menu list turned into a list box keeps it", async () => {
    const [s] = make("<option><span>a</span></option>");
    s.size = 3;
    return ownObserverOrder(() => (s.options[0].firstChild.firstChild.data = "b"));
  });
  await runAsync("own observer: a multiple select's option", async () => {
    const [s] = make("<option selected><span>a</span></option>", "multiple");
    return ownObserverOrder(() => (s.options[0].firstChild.firstChild.data = "b"));
  });
  await runAsync("own observer: a list box's option before style", async () => {
    const [s] = make("<option selected><span>a</span></option>", 'size="3"');
    return ownObserverOrder(() => (s.options[0].firstChild.firstChild.data = "b"));
  });
  await runAsync("own observer: an attribute of a descendant", async () => {
    const [s] = make("<option><span>a</span></option>");
    return ownObserverOrder(() => s.options[0].firstChild.setAttribute("class", "x"));
  });
  await runAsync("own observer: a change in the same turn as the parse", async () => {
    const log = [];
    const observer = new MutationObserver(() => log.push("observer"));
    observer.observe(holder, { attributes: true });
    make("<option><span>a</span></option>");
    queueMicrotask(() => log.push("micro"));
    holder.toggleAttribute("data-own");
    await settle();
    observer.disconnect();
    return log.join(",");
  });
  run("showPicker: disabled select", () => $("p9").showPicker());
  run("showPicker: select in a disabled fieldset", () => $("fsel").showPicker());
  run("showPicker: detached select", () => document.createElement("select").showPicker());
  run("showPicker: inputs", () =>
    [["text", ""], ["text", "readonly"], ["text", "disabled"], ["checkbox", "readonly"], ["checkbox", "disabled"],
      ["file", ""], ["file", "readonly"], ["color", "readonly"], ["date", "readonly"], ["range", "readonly"],
      ["hidden", ""], ["submit", "readonly"], ["number", "readonly"]].map(([type, attribute]) => {
      const input = document.createElement("input");
      input.type = type;
      if (attribute) input.setAttribute(attribute, "");
      document.body.append(input);
      let result;
      try {
        input.showPicker();
        result = "none";
      } catch (e) {
        result = `${e.name}: ${e.message}`;
      }
      input.remove();
      return `${type} ${attribute}:${result}`;
    }).join(";"),
  );
  run("showPicker: input in a disabled fieldset", () => $("finput").showPicker());
  run("showPicker: interfaces", () =>
    `${typeof HTMLSelectElement.prototype.showPicker}|${HTMLSelectElement.prototype.showPicker.length}|${typeof HTMLInputElement.prototype.showPicker}`,
  );

  holder.remove();
  return JSON.stringify(cases);
})();
