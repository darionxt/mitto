// A form's entry list and its reset, which tests/test_page_form_data_set.py runs in the Page program and compares with
// what Chrome 157 gave for the same script on the same markup, in tests/data/form_data_set_cases.json: the entries of
// each control in `new FormData(form, submitter)`, the submitter's checks, the formdata event, reset() of each control
// with its reset event, formResetCallback, and reset buttons. Its value is the record as JSON, each case's value or
// error by name.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (Array.isArray(value)) return "[" + value.map(show).join(",") + "]";
    if (typeof value === "object" || typeof value === "function") {
      return Object.prototype.toString.call(value) + (value.id ? "#" + value.id : "");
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
  const entry = ([name, value]) =>
    JSON.stringify(name) + "=" +
    (typeof value === "string"
      ? JSON.stringify(value)
      : "File(" + JSON.stringify(value.name) + "," + JSON.stringify(value.type) + "," + value.size + ")");
  const entries = (formData) => [...formData].map(entry).join(" ");
  // A form of the document holding `markup`, which `f` reads before the form goes.
  const holding = (markup, f) => {
    const form = document.createElement("form");
    form.innerHTML = markup;
    document.body.appendChild(form);
    try {
      return f(form);
    } finally {
      form.remove();
    }
  };
  const log = [];
  const take = () => log.splice(0).join(" ");

  // The entry list.
  run("the markup's entries", () => entries(new FormData($("pf"))));
  run("each submitter's entries", () =>
    ["submit", "image", "btn"]
      .map((name) => {
        const all = [...new FormData($("pf"), $("pf").querySelector(`[name=${name}]`))].map(entry);
        const plain = [...new FormData($("pf"))].map(entry);
        return all.filter((item) => !plain.includes(item)).join(" ");
      })
      .join(" | "));
  run("unnamed and valueless submitters", () =>
    holding("<input name=a value=1><input type=submit id=s1><input type=image id=i1><button id=b1>b</button>" +
      "<input type=submit name=s2 id=s2><button name=b2 id=b2>b</button>", (form) =>
      ["s1", "i1", "b1", "s2", "b2"].map((id) => entries(new FormData(form, form.querySelector("#" + id)))).join(" | ")));
  run("submitters that are not submit buttons", () =>
    holding("<input type=reset id=r><input type=button id=b><button type=reset id=br><button type=button id=bb>" +
      "<input id=t><select><button id=sb>b</button></select>", (form) =>
      ["r", "b", "br", "bb", "t", "sb"].map((id) => {
        try {
          new FormData(form, form.querySelector("#" + id));
          return id + ":ok";
        } catch (e) {
          return id + ":" + e.name;
        }
      }).join(" ")));
  run("the message of a submitter that is no submit button", () => new FormData($("pf"), $("pf").querySelector("[name=text]")));
  run("the message of a submitter of another form", () => {
    const other = document.createElement("form");
    other.innerHTML = "<input type=submit>";
    return new FormData($("pf"), other.firstChild);
  });
  run("a null or undefined submitter", () =>
    [new FormData($("pf"), null), new FormData($("pf"), undefined), new FormData(undefined, null)]
      .map((formData) => [...formData].length).join(","));
  run("a non-form argument", () => new FormData(document.createElement("div")));
  run("files", () =>
    holding("<input type=file name=one><input type=file name=many multiple><input type=file name=none>", (form) => {
      const one = new DataTransfer();
      one.items.add(new File(["abc"], "a.txt", { type: "text/plain" }));
      form.querySelector("[name=one]").files = one.files;
      const many = new DataTransfer();
      many.items.add(new File(["1"], "1.bin"));
      many.items.add(new File([""], "2.bin", { type: "application/x" }));
      form.querySelector("[name=many]").files = many.files;
      const formData = new FormData(form);
      const empty = formData.get("none");
      return [entries(formData), empty instanceof File, empty.lastModified > 0].join(" ");
    }));
  run("checkboxes and radios", () =>
    holding("<input type=checkbox name=a><input type=checkbox name=b checked value=''><input type=radio name=c>" +
      "<input type=radio name=d value=dv checked>", (form) => {
      form.querySelector("[name=a]").checked = true;
      return entries(new FormData(form));
    }));
  run("hidden _charset_ in any case", () =>
    holding("<input type=hidden name=_charset_><input type=hidden name=_ChArSeT_ value=x><input name=_charset_ value=y>",
      (form) => entries(new FormData(form))));
  run("dirname", () =>
    holding("<input name=a dirname=a.d><input name=b dirname=b.d dir=rtl><input name=c dirname=c.d dir=auto value=א>" +
      "<div dir=rtl><input name=d dirname=d.d><input type=tel name=e dirname=e.d></div>" +
      "<input name=f dirname=f.d dir=RTL><textarea name=g dirname=g.d dir=auto>ا</textarea>" +
      "<div dir=bogus><input name=h dirname=h.d></div><input type=hidden name=i dirname=i.d value=x>" +
      "<input type=checkbox name=j dirname=j.d checked><input type=search name=k dirname=''>",
      (form) => entries(new FormData(form))));
  run("select options", () =>
    holding("<select name=a><option value=''>e<option>t</select><select name=b multiple></select>" +
      "<select name=c><optgroup label=g><option selected>g1</optgroup></select><select name=d size=2>" +
      "<option>x<option>y</select>", (form) => entries(new FormData(form))));
  run("textarea newlines and surrogates", () =>
    holding("<textarea name=a></textarea><input name=b>", (form) => {
      form.querySelector("[name=a]").value = "a\r\nb\rc\nd";
      form.querySelector("[name=b]").value = "x\ud800y";
      form.querySelector("[name=b]").name = "n\udc00";
      return entries(new FormData(form));
    }));
  run("newlines in names and values", () =>
    holding("<input name=a><input type=hidden name=b>", (form) => {
      form.querySelector("[name=a]").value = "1\r\n2";
      form.querySelector("[name=a]").name = "a\nb";
      form.querySelector("[name=b]").value = "x\ry";
      return entries(new FormData(form));
    }));
  run("disabled controls", () =>
    holding("<input name=a disabled><fieldset disabled><legend><input name=b></legend><input name=c></fieldset>" +
      "<select name=d disabled><option>x</select><textarea name=e disabled>t</textarea><button name=f disabled>b</button>" +
      "<input name=g>", (form) => entries(new FormData(form))));
  run("form attribute order", () => {
    const form = document.createElement("form");
    form.id = "fa";
    form.innerHTML = "<input name=b value=2>";
    const before = document.createElement("input");
    before.setAttribute("form", "fa");
    before.name = "a";
    before.value = "1";
    const after = before.cloneNode();
    after.name = "c";
    after.value = "3";
    document.body.append(before, form, after);
    const result = entries(new FormData(form));
    before.remove();
    form.remove();
    after.remove();
    return result;
  });

  // The formdata event.
  run("the formdata event", () =>
    holding("<input name=a value=1>", (form) => {
      const seen = [];
      let given = null;
      document.addEventListener("formdata", (e) => seen.push("document"), { once: true });
      form.addEventListener("formdata", (e) => {
        given = e.formData;
        seen.push([e.constructor.name, e.isTrusted, e.bubbles, e.cancelable, e.composed, e.target === form,
          [...e.formData].length].join(","));
        e.formData.append("added", "2");
        try {
          new FormData(form);
        } catch (x) {
          seen.push(x.name + ":" + x.message);
        }
      }, { once: true });
      const formData = new FormData(form);
      return [seen.join(" | "), entries(formData), formData !== given, entries(given)].join(" || ");
    }));
  run("a submitter moved to another form by a formdata listener", () =>
    holding("<button id=b name=n value=v>b</button>", (form) => {
      const other = document.createElement("form");
      other.innerHTML = "<input name=x value=y>";
      document.body.appendChild(other);
      const button = form.querySelector("#b");
      let nested = "";
      form.addEventListener("formdata", () => {
        other.appendChild(button);
        // Blink clears the submitter's flag only after the event, so its entry is still there.
        nested = entries(new FormData(other));
      }, { once: true });
      const outer = entries(new FormData(form, button));
      const after = entries(new FormData(other));
      other.remove();
      return [outer, nested, after].join(" | ");
    }));
  run("the FormDataEvent constructor", () => {
    const formData = new FormData();
    const event = new FormDataEvent("custom", { formData, bubbles: true });
    let missing;
    try {
      new FormDataEvent("custom", {});
    } catch (e) {
      missing = e.name;
    }
    let nullData;
    try {
      new FormDataEvent("custom", { formData: null });
    } catch (e) {
      nullData = e.name;
    }
    return [event.type, event.formData === formData, event.bubbles, event.isTrusted, missing, nullData].join(",");
  });

  // Form-associated custom elements.
  class FaceValue extends HTMLElement {
    static formAssociated = true;
    constructor() {
      super();
      this.i = this.attachInternals();
    }
    formResetCallback() {
      log.push("reset:" + (this.id || this.localName) + ":" + (this.form ? this.form.querySelector("input").value : ""));
    }
  }
  customElements.define("face-value", FaceValue);
  run("form-associated custom element values", () =>
    holding("<face-value name=s id=s></face-value><face-value name=f id=f></face-value><face-value id=d></face-value>" +
      "<face-value name=n id=n></face-value><face-value id=u></face-value><face-value name=x id=x disabled></face-value>",
      (form) => {
        const $f = (id) => form.querySelector("#" + id);
        $f("s").i.setFormValue("str\ud800");
        $f("f").i.setFormValue(new File(["z"], "z.txt"));
        const data = new FormData();
        data.append("k1", "v1");
        data.append("k2", new File(["q"], "q.txt"));
        $f("d").i.setFormValue(data);
        data.append("k3", "late");
        $f("n").i.setFormValue(null);
        $f("u").i.setFormValue("unnamed");
        $f("x").i.setFormValue("disabled");
        return entries(new FormData(form));
      }));

  // reset().
  run("reset of each control", () =>
    holding("<input name=a value=d><input type=checkbox name=b checked><input type=radio name=c value=1 checked>" +
      "<input type=radio name=c value=2><input type=number name=n value=5><input type=range name=r value=7>" +
      "<input type=color name=k value=#112233><input type=date name=dt value=2024-01-01><input type=file name=f>" +
      "<textarea name=t>dt</textarea><select name=s><option>1<option selected>2<option>3</select>" +
      "<select name=m multiple><option selected>x<option>y</select><output name=o>od</output><input type=hidden name=h value=hv>",
      (form) => {
        const $n = (name) => form.querySelector(`[name=${name}]`);
        $n("a").value = "changed";
        $n("b").checked = false;
        form.querySelectorAll("[name=c]")[1].checked = true;
        $n("n").value = "9";
        $n("r").value = "1";
        $n("k").value = "#ffffff";
        $n("dt").value = "2025-05-05";
        const files = new DataTransfer();
        files.items.add(new File(["x"], "x.txt"));
        $n("f").files = files.files;
        $n("t").value = "changed";
        $n("s").selectedIndex = 2;
        $n("m").options[1].selected = true;
        $n("o").value = "ov";
        $n("h").value = "changed";
        form.reset();
        return [$n("a").value, $n("b").checked, form.querySelectorAll("[name=c]")[0].checked, $n("n").value,
          $n("r").value, $n("k").value, $n("dt").value, $n("f").files.length, $n("t").value, $n("s").selectedIndex,
          [...$n("m").selectedOptions].map((o) => o.text).join("+"), $n("o").value, $n("o").defaultValue,
          $n("h").value].join(",");
      }));
  run("a dirty value stays clean after reset", () =>
    holding("<input name=a value=d><textarea>t</textarea>", (form) => {
      const input = form.querySelector("input");
      const area = form.querySelector("textarea");
      input.value = "x";
      area.value = "y";
      form.reset();
      input.setAttribute("value", "new");
      area.textContent = "new";
      return input.value + "," + area.value;
    }));
  run("a select of no selected option and a select's dirty options", () =>
    holding("<select id=a><option>1<option>2</select><select id=b size=3><option>1<option selected>2</select>",
      (form) => {
        const a = form.querySelector("#a");
        const b = form.querySelector("#b");
        a.selectedIndex = 1;
        b.options[0].selected = true;
        form.reset();
        b.options[1].removeAttribute("selected");
        return [a.selectedIndex, b.selectedIndex, b.options[1].selected].join(",");
      }));
  run("the reset event", () =>
    holding("<input value=d>", (form) => {
      const input = form.querySelector("input");
      const seen = [];
      form.addEventListener("reset", (e) => {
        seen.push([e.constructor.name, e.isTrusted, e.bubbles, e.cancelable, e.composed, input.value].join(","));
      });
      document.addEventListener("reset", () => seen.push("document"), { once: true });
      input.value = "x";
      form.reset();
      seen.push(input.value);
      return seen.join(" | ");
    }));
  run("a canceled reset", () =>
    holding("<input value=d>", (form) => {
      const input = form.querySelector("input");
      form.addEventListener("reset", (e) => e.preventDefault());
      input.value = "x";
      form.reset();
      return input.value;
    }));
  run("a reset inside a reset", () =>
    holding("<input value=d>", (form) => {
      const input = form.querySelector("input");
      let events = 0;
      form.addEventListener("reset", () => {
        ++events;
        form.reset();
      });
      input.value = "x";
      form.reset();
      return events + "," + input.value;
    }));
  run("reset of a form in a document of no window", () => {
    const other = document.implementation.createHTMLDocument("");
    const form = other.createElement("form");
    form.innerHTML = "<input value=d>";
    other.body.appendChild(form);
    let events = 0;
    form.addEventListener("reset", () => ++events);
    form.querySelector("input").value = "x";
    form.reset();
    return events + "," + form.querySelector("input").value;
  });
  run("reset of a form not in the document", () => {
    const form = document.createElement("form");
    form.innerHTML = "<input value=d>";
    let events = 0;
    form.addEventListener("reset", () => ++events);
    form.querySelector("input").value = "x";
    form.reset();
    return events + "," + form.querySelector("input").value;
  });
  run("formResetCallback", () =>
    holding("<input value=d><face-value id=fv></face-value><input value=e>", (form) => {
      form.querySelector("input").value = "x";
      form.addEventListener("reset", () => log.push("event"));
      form.reset();
      log.push("after");
      return take();
    }));
  run("formResetCallback of a reset button's click", () =>
    holding("<input value=d><face-value id=fc></face-value><input type=reset>", (form) => {
      form.querySelector("input").value = "x";
      form.querySelector("[type=reset]").click();
      log.push("after");
      const seen = log.splice(log.indexOf("after"), 1);
      return seen.join(" ") + " " + log.length;
    }));

  // Reset buttons.
  run("reset buttons", () =>
    holding("<input name=a value=d><input type=reset id=ir><button type=reset id=br>b</button>" +
      "<input type=reset id=dis disabled><button type=reset id=bdis disabled>b</button>", (form) => {
      const input = form.querySelector("[name=a]");
      const results = [];
      for (const id of ["ir", "br", "dis", "bdis"]) {
        input.value = "x";
        let events = 0;
        const count = () => ++events;
        form.addEventListener("reset", count);
        form.querySelector("#" + id).click();
        form.removeEventListener("reset", count);
        results.push(id + ":" + input.value + ":" + events);
      }
      return results.join(" ");
    }));
  run("a reset button and its form owner", () => {
    const form = document.createElement("form");
    form.id = "rb";
    form.innerHTML = "<input value=d>";
    const button = document.createElement("input");
    button.type = "reset";
    button.setAttribute("form", "rb");
    const loose = document.createElement("button");
    loose.type = "reset";
    document.body.append(form, button, loose);
    const input = form.querySelector("input");
    input.value = "x";
    loose.click();
    const looseResult = input.value;
    button.click();
    const result = [looseResult, input.value].join(",");
    form.remove();
    button.remove();
    loose.remove();
    return result;
  });
  run("a canceled click of a reset button", () =>
    holding("<input value=d><input type=reset>", (form) => {
      const input = form.querySelector("input");
      input.value = "x";
      form.querySelector("[type=reset]").addEventListener("click", (e) => e.preventDefault());
      form.querySelector("[type=reset]").click();
      return input.value;
    }));
  run("reset buttons with command attributes", () =>
    holding("<input value=d><button type=reset commandfor=x id=a>b</button><button commandfor=x id=b>b</button>" +
      "<button command=--c id=c>b</button><button type=button commandfor=x id=d>b</button>", (form) => {
      const input = form.querySelector("input");
      return ["a", "b", "c", "d"].map((id) => {
        input.value = "x";
        form.querySelector("#" + id).click();
        return id + ":" + input.value + ":" + form.querySelector("#" + id).type;
      }).join(" ");
    }));
  run("a reset button inside a link", () =>
    holding("<input value=d><a href=#rlink><input type=reset id=ri><button type=reset id=rb>b</button></a>", (form) => {
      const input = form.querySelector("input");
      const before = location.hash;
      input.value = "x";
      form.querySelector("#ri").click();
      const afterInput = input.value + ":" + (location.hash === before);
      input.value = "x";
      form.querySelector("#rb").click();
      return afterInput + " " + input.value + ":" + (location.hash === before);
    }));

  // Nested forms.
  run("the reset event of a form inside another", () => {
    const outer = document.createElement("form");
    outer.innerHTML = "<div></div><input type=reset>";
    const inner = document.createElement("form");
    inner.innerHTML = "<input value=d>";
    const nestedInInput = document.createElement("form");
    nestedInInput.innerHTML = "<button type=reset></button>";
    outer.firstChild.appendChild(inner);
    outer.lastChild.appendChild(nestedInInput);
    document.body.appendChild(outer);
    const seen = [];
    outer.addEventListener("reset", (e) => {
      seen.push("outer bubbling " + (e.target === outer ? "outer" : "inner"));
      e.preventDefault();
    });
    outer.addEventListener("reset", (e) => seen.push("outer capturing " + e.eventPhase), { capture: true });
    outer.firstChild.addEventListener("reset", () => seen.push("div"));
    document.addEventListener("reset", () => seen.push("document"), { once: true });
    const input = inner.querySelector("input");
    input.value = "x";
    inner.reset();
    const value = input.value;
    nestedInInput.querySelector("button").click();
    outer.remove();
    return seen.join(" | ") + " || " + value;
  });
  run("a submitter inside a reset button of another form", () => {
    const a = document.createElement("form");
    a.innerHTML = "<input value=d><button type=reset id=ra></button><input type=reset id=ri>";
    const b = document.createElement("form");
    b.innerHTML = "<input type=submit id=s><input type=image id=i><button id=bs></button>";
    document.body.append(a);
    const input = a.querySelector("input");
    const results = [];
    for (const [holder, id] of [["#ra", "s"], ["#ra", "i"], ["#ra", "bs"], ["#ri", "bs"]]) {
      const submitter = b.querySelector("#" + id).cloneNode();
      const owner = document.createElement("form");
      owner.appendChild(submitter);
      a.querySelector(holder).appendChild(owner);
      input.value = "x";
      submitter.click();
      results.push(id + ":" + input.value);
      owner.remove();
    }
    a.remove();
    return results.join(" ");
  });
  run("a submitter of the same form inside its reset button", () =>
    holding("<input value=d><button type=reset id=r></button>", (form) => {
      const loose = document.createElement("button");
      const container = document.createElement("div");
      container.appendChild(loose);
      form.querySelector("#r").appendChild(container);
      const input = form.querySelector("input");
      input.value = "x";
      loose.click();
      return input.value;
    }));

  // Reset of radio groups and checkboxes.
  run("reset of a radio group with several checked attributes", () =>
    holding("<input type=radio name=g value=1 checked><input type=radio name=g value=2>" +
      "<input type=radio name=g value=3 checked><input type=radio name=g value=4>" +
      "<input type=radio name=h value=a><input type=radio name=h value=b checked>", (form) => {
      const radios = [...form.querySelectorAll("input")];
      radios[3].checked = true;
      radios[4].checked = true;
      form.reset();
      return radios.map((radio) => (radio.checked ? 1 : 0)).join("") + " " + entries(new FormData(form));
    }));
  run("reset of a radio group that a reset changes", () => {
    const outside = document.createElement("input");
    outside.type = "radio";
    outside.name = "g";
    outside.defaultChecked = true;
    outside.setAttribute("form", "nested");
    const output = document.createElement("output");
    output.setAttribute("form", "nested");
    output.textContent = "od";
    const form = document.createElement("form");
    form.id = "nested";
    form.innerHTML = "<input type=radio name=g checked><input type=radio name=g>";
    output.appendChild(form);
    document.body.append(outside, output);
    const [inside, third] = form.children;
    // The third unchecks the other two, which the reset then checks in turn,
    // while the output's reset takes the form, and the two inside it, away.
    third.checked = true;
    output.value = "dirty";
    form.reset();
    const result = [outside.checked, inside.checked, third.checked, outside.form === null,
      output.contains(form)].join(",");
    outside.remove();
    output.remove();
    return result;
  });
  run("reset of a checkbox with a checked attribute in a namespace", () =>
    holding("<input type=checkbox name=c>", (form) => {
      const checkbox = form.querySelector("input");
      checkbox.setAttributeNS("urn:test", "checked", "");
      const before = checkbox.checked;
      checkbox.checked = false;
      form.reset();
      return [before, checkbox.checked, entries(new FormData(form))].join(",");
    }));

  // What a microtask checkpoint runs: the reactions that a reset button's
  // click queued with no CEReactions call around it.
  take();
  await null;
  run("formResetCallback of a reset button's click after a microtask", () => take());
  return JSON.stringify(cases);
})();
