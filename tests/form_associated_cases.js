// Form-associated custom elements, which tests/test_page_form_associated.py runs in the Page program and compares with
// what Chrome 157 gave for the same script on the same markup, in tests/data/form_associated_cases.json: the members of
// ElementInternals that throw for any other element, form owners through upgrades, the form attribute, insertion and
// removal, with formAssociatedCallback, the disabled state through the element's attribute, fieldsets and legends, with
// formDisabledCallback, setValidity() and what validation reads of it, labels, a form's and a fieldset's lists, and the
// form owner's scope of an event handler. Its value is the record as JSON, each case's value or error by name.

(() => {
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
    take();
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const attempt = (f) => {
    try {
      return show(f());
    } catch (e) {
      return "threw " + e.name;
    }
  };
  const $ = (id) => document.getElementById(id);
  const ids = (list) => Array.from(list, (node) => node.id || node.nodeName).join(",");
  const idOf = (node) => (node ? node.id || node.nodeName : "null");

  // Each element's callbacks, in order, by its id or its nodeName.
  const log = [];
  const take = () => log.splice(0).join(" ");
  const constructed = [];

  class FaceControl extends HTMLElement {
    static formAssociated = true;
    constructor() {
      super();
      this.i = this.attachInternals();
      if (this.hasAttribute("data-probe")) {
        constructed.push(
          [
            attempt(() => this.i.form),
            attempt(() => this.i.willValidate),
            attempt(() => this.i.validity.valid),
            attempt(() => this.i.checkValidity()),
            attempt(() => this.i.labels.length),
            attempt(() => this.i.setFormValue("x")),
            attempt(() => this.matches(":disabled")),
          ].join(" "),
        );
      }
    }
    connectedCallback() {
      log.push(idOf(this) + ":connected");
    }
    formAssociatedCallback(form) {
      log.push(idOf(this) + ":associated=" + idOf(form));
    }
    formDisabledCallback(disabled) {
      log.push(idOf(this) + ":disabled=" + disabled);
    }
  }

  // Records what the members give in its constructor, whatever runs it.
  class ProbeControl extends HTMLElement {
    static formAssociated = true;
    constructor() {
      super();
      const i = this.attachInternals();
      constructed.push(
        [
          attempt(() => i.form),
          attempt(() => i.willValidate),
          attempt(() => i.validity.valid),
          attempt(() => i.checkValidity()),
          attempt(() => i.labels.length),
          attempt(() => i.setFormValue("x")),
          attempt(() => this.matches(":disabled")),
        ].join(" "),
      );
      this.i = i;
    }
  }

  class PlainControl extends HTMLElement {
    constructor() {
      super();
      this.i = this.attachInternals();
    }
  }

  // The elements of the markup upgrade as these definitions come.
  customElements.define("x-plain", PlainControl);
  run("upgrade of the markup's elements", () => {
    customElements.define("face-control", FaceControl);
    return take();
  });
  const make = (attributes = {}) => {
    const element = document.createElement("face-control");
    for (const [name, value] of Object.entries(attributes)) element.setAttribute(name, value);
    return element;
  };

  // The members that throw for an element that is not form-associated.
  run("members of an element that is not form-associated", () => {
    const i = $("px1").i;
    return [
      attempt(() => i.setFormValue("")),
      attempt(() => i.form),
      attempt(() => i.setValidity({})),
      attempt(() => i.willValidate),
      attempt(() => i.validity),
      attempt(() => i.validationMessage),
      attempt(() => i.checkValidity()),
      attempt(() => i.reportValidity()),
      attempt(() => i.labels),
      attempt(() => i.states.size),
    ].join(" ");
  });
  run("the message of NotSupportedError", () => $("px1").i.form);
  run("members in a constructor of createElement()", () => {
    customElements.define("probe-control", ProbeControl);
    document.createElement("probe-control");
    new ProbeControl();
    return constructed.splice(0).join(" | ");
  });
  run("members in a constructor of a fragment's upgrade", () => {
    const probe = document.createElement("div");
    probe.innerHTML = "<face-control data-probe disabled></face-control>";
    document.body.appendChild(probe);
    probe.remove();
    take();
    return constructed.splice(0).join(" | ");
  });
  run("willValidate of a read-only element in its upgrade and after", () => {
    let during = "none";
    class ReadOnly extends HTMLElement {
      static formAssociated = true;
      constructor() {
        super();
        this.i = this.attachInternals();
        during = String(this.i.willValidate);
      }
    }
    const div = document.createElement("div");
    div.innerHTML = "<readonly-control readonly></readonly-control>";
    document.body.appendChild(div);
    customElements.define("readonly-control", ReadOnly);
    const result = during + " " + div.firstChild.i.willValidate;
    div.remove();
    return result;
  });
  run("members in a constructor of an upgrade", () => {
    class Late extends FaceControl {}
    const div = document.createElement("div");
    div.innerHTML = "<fieldset disabled><late-control data-probe></late-control></fieldset>";
    document.body.appendChild(div);
    customElements.define("late-control", Late);
    div.remove();
    take();
    return constructed.splice(0).join(" | ");
  });

  // Form owners of the markup's elements after their upgrade.
  run("form owner of an upgraded element in a form", () => [idOf($("pc1").i.form), ids($("pf1").elements)].join(" "));
  run("named items of a form with one", () => {
    const named = $("pf1").elements.namedItem("n1");
    return [show(named), ids(named), show($("pf1")["n1"])].join(" ");
  });
  run("form owner by the form attribute", () => [idOf($("pc8").i.form), ids($("pf2").elements)].join(" "));
  run("fieldset elements after upgrades", () =>
    [ids($("pfs1").elements), ids($("pfs2").elements), ids($("pfs3").elements)].join(" "));
  run("disabled states after upgrades", () =>
    ["pc2", "pc3", "pc4", "pc5", "pc6"].map((id) => id + "=" + $(id).matches(":disabled")).join(" "));
  run("label association", () =>
    [
      idOf($("pl1").control),
      idOf($("pl2").control),
      ids($("pc9").i.labels),
      show($("pc9").i.labels),
      show($("pc9").i.labels === $("pc9").i.labels),
      show($("pl1").form),
    ].join(" "));
  run("label of an element that is not form-associated", () => {
    const label = document.createElement("label");
    label.innerHTML = "<x-plain></x-plain>";
    return [idOf(label.control), show(label.firstChild.labels)].join(" ");
  });
  run("label form of a form-associated control", () => {
    const form = document.createElement("form");
    form.id = "lf";
    form.innerHTML = "<label for=lc>l</label><face-control id=lc></face-control>";
    document.body.appendChild(form);
    const result = [idOf(form.querySelector("label").form), idOf(form.querySelector("label").control)].join(" ");
    form.remove();
    take();
    return result;
  });
  run("event handler scope of a form owner", () => {
    const div = document.createElement("div");
    const handler =
      "window.scopeResult = typeof elements === 'object' ? 'form:' + (elements === this.closest('form').elements) : typeof elements";
    div.innerHTML = `<form><x-plain onclick="${handler}"></x-plain><face-control onclick="${handler}"></face-control></form>`;
    document.body.appendChild(div);
    const results = [];
    for (const element of div.querySelectorAll("x-plain, face-control")) {
      window.scopeResult = "none";
      element.click();
      results.push(element.localName + "=" + window.scopeResult);
    }
    div.remove();
    return results.join(" ");
  });
  run("willValidate in a datalist and when read-only", () =>
    [$("pc11").i.willValidate, $("pc12").i.willValidate, $("pc4").i.willValidate, $("pc1").i.willValidate].join(","));

  // formAssociatedCallback.
  run("insertion into a form and removal", () => {
    const form = document.createElement("form");
    form.id = "af";
    document.body.appendChild(form);
    const control = make({ id: "ac" });
    form.appendChild(control);
    const inserted = take();
    control.remove();
    const removed = take();
    form.remove();
    return inserted + " | " + removed;
  });
  run("insertion into a disconnected form", () => {
    const form = document.createElement("form");
    form.id = "df";
    const control = make({ id: "dc" });
    form.appendChild(control);
    const result = [take(), idOf(control.i.form), form.elements.length].join(" ");
    form.removeChild(control);
    return result + " | " + take();
  });
  run("moving between forms", () => {
    const a = document.createElement("form");
    a.id = "ma";
    const b = document.createElement("form");
    b.id = "mb";
    document.body.append(a, b);
    const control = make({ id: "mc" });
    a.appendChild(control);
    b.appendChild(control);
    const result = take();
    a.remove();
    b.remove();
    return result + " | " + take();
  });
  run("the form attribute and the form's id", () => {
    const control = make({ id: "fc", form: "target" });
    document.body.appendChild(control);
    const before = take();
    const form = document.createElement("form");
    document.body.appendChild(form);
    form.id = "target";
    const afterId = take() + " " + idOf(control.i.form);
    control.setAttribute("form", "other");
    const afterAttribute = take() + " " + idOf(control.i.form);
    form.id = "other";
    const afterOther = take();
    control.removeAttribute("form");
    const afterRemoval = take();
    form.remove();
    control.remove();
    take();
    return [before, afterId, afterAttribute, afterOther, afterRemoval].join(" | ");
  });
  run("a form ancestor in a shadow tree", () => {
    const form = document.createElement("form");
    form.id = "sf";
    document.body.appendChild(form);
    const host = document.createElement("div");
    form.appendChild(host);
    const shadow = host.attachShadow({ mode: "open" });
    const control = make({ id: "sc" });
    shadow.appendChild(control);
    const result = [take(), idOf(control.i.form)].join(" ");
    form.remove();
    return result;
  });
  run("adoption into another document", () => {
    const form = document.createElement("form");
    form.id = "of";
    document.body.appendChild(form);
    const control = make({ id: "oc" });
    form.appendChild(control);
    take();
    const other = document.implementation.createHTMLDocument("");
    other.adoptNode(form);
    const result = [take(), idOf(control.i.form), control.ownerDocument === other].join(" ");
    return result;
  });
  run("upgrade by customElements.upgrade()", () => {
    class Upgraded extends FaceControl {}
    customElements.define("upgraded-control", Upgraded);
    const form = document.createElement("form");
    form.id = "uf";
    form.innerHTML = "<fieldset id=ufs><upgraded-control id=uc disabled></upgraded-control></fieldset>";
    const before = [form.elements.length, form.querySelector("#ufs").elements.length].join(",");
    customElements.upgrade(form);
    return [before, take(), form.elements.length, form.querySelector("#ufs").elements.length].join(" ");
  });
  run("connected and associated order of an upgrade", () => {
    class Ordered extends FaceControl {}
    const form = document.createElement("form");
    form.id = "of2";
    form.innerHTML = "<ordered-control id=oc2></ordered-control>";
    document.body.appendChild(form);
    customElements.define("ordered-control", Ordered);
    const result = take();
    form.remove();
    take();
    return result;
  });
  run("elements not yet custom are not listed", () => {
    const form = document.createElement("form");
    form.innerHTML = "<pending-control></pending-control><face-control></face-control>";
    return [form.elements.length, ids(form.elements)].join(" ");
  });

  // formDisabledCallback and :disabled.
  run("the element's own disabled attribute", () => {
    const control = make({ id: "da" });
    const states = [control.matches(":enabled"), control.matches(":disabled")];
    control.setAttribute("disabled", "");
    states.push(control.matches(":enabled"), control.matches(":disabled"));
    control.setAttribute("disabled", "again");
    control.removeAttribute("disabled");
    states.push(control.matches(":enabled"), control.matches(":disabled"));
    return take() + " " + states.join(",");
  });
  run("nested fieldsets", () => {
    const outer = document.createElement("fieldset");
    outer.innerHTML = "<fieldset><fieldset><face-control id=nf></face-control></fieldset></fieldset>";
    const middle = outer.firstChild;
    const control = outer.querySelector("face-control");
    take();
    middle.disabled = true;
    middle.disabled = false;
    outer.disabled = true;
    control.remove();
    middle.appendChild(control);
    return take() + " " + control.matches(":disabled");
  });
  run("the element's attribute inside a disabled fieldset", () => {
    const div = document.createElement("div");
    div.innerHTML = "<fieldset disabled><face-control id=fa></face-control></fieldset>";
    const control = div.querySelector("face-control");
    control.setAttribute("disabled", "");
    control.removeAttribute("disabled");
    return take();
  });
  run("a fieldset around a disabled element", () => {
    const div = document.createElement("div");
    div.innerHTML = "<fieldset><face-control id=fd disabled></face-control></fieldset>";
    const fieldset = div.firstChild;
    fieldset.disabled = true;
    fieldset.disabled = false;
    return take();
  });
  run("legends of a disabled fieldset", () => {
    const fieldset = document.createElement("fieldset");
    fieldset.disabled = true;
    fieldset.innerHTML = "<legend><face-control id=lg1></face-control></legend><legend><face-control id=lg2></face-control></legend>";
    const first = fieldset.firstChild;
    const parsed = take();
    const states = () => ["lg1", "lg2"].map((id) => fieldset.querySelector("#" + id).matches(":disabled")).join(",");
    const before = states();
    const legend = document.createElement("legend");
    fieldset.insertBefore(legend, first);
    const inserted = take() + " " + states();
    legend.remove();
    const removed = take() + " " + states();
    first.remove();
    const firstRemoved = take() + " " + fieldset.querySelector("#lg2").matches(":disabled");
    return [parsed, before, inserted, removed, firstRemoved].join(" | ");
  });
  run("the legend of an inner fieldset", () => {
    const outer = document.createElement("fieldset");
    outer.disabled = true;
    outer.innerHTML = "<legend>o</legend><fieldset><legend><face-control id=il></face-control></legend></fieldset>";
    return take() + " " + outer.querySelector("#il").matches(":disabled") + " " + outer.elements.length;
  });
  run("clone into a disabled fieldset", () => {
    const template = document.createElement("template");
    template.innerHTML = "<face-control id=tc></face-control>";
    const fieldset = document.createElement("fieldset");
    document.body.appendChild(fieldset);
    fieldset.disabled = true;
    fieldset.appendChild(template.content.cloneNode(true));
    const result = take();
    fieldset.remove();
    take();
    return result;
  });
  run("clone of a disabled fieldset", () => {
    const div = document.createElement("div");
    div.innerHTML = "<fieldset disabled><face-control id=cc></face-control></fieldset>";
    take();
    const clone = div.cloneNode(true);
    return take() + " " + clone.querySelector("face-control").matches(":disabled");
  });
  run("click on a disabled element", () => {
    const control = make({ id: "ck", disabled: "" });
    document.body.appendChild(control);
    let clicks = 0;
    control.addEventListener("click", () => ++clicks);
    control.click();
    control.removeAttribute("disabled");
    control.click();
    control.remove();
    take();
    return clicks;
  });

  // setValidity() and validation.
  run("validity by default", () => {
    const i = make().i;
    return [i.willValidate, i.validity.valid, i.validity.customError, show(i.validationMessage), i.checkValidity()].join(
      ",",
    );
  });
  run("setValidity with each flag", () => {
    const i = make().i;
    const names = ["valueMissing", "typeMismatch", "patternMismatch", "tooLong", "tooShort", "rangeUnderflow",
      "rangeOverflow", "stepMismatch", "badInput", "customError"];
    return names
      .map((name) => {
        i.setValidity({ [name]: true }, "m-" + name);
        const v = i.validity;
        return name + "=" + names.filter((other) => v[other]).join("+") + ":" + v.valid + ":" + i.validationMessage;
      })
      .join(" ");
  });
  run("setValidity without a message", () => {
    const i = make().i;
    return [
      attempt(() => i.setValidity({ valueMissing: true })),
      attempt(() => i.setValidity({ valueMissing: true }, "")),
      attempt(() => i.setValidity({ valueMissing: false })),
      attempt(() => i.setValidity({})),
      attempt(() => i.validationMessage),
    ].join(" ");
  });
  run("the message of the TypeError", () => make().i.setValidity({ customError: true }));
  run("setValidity clears with no flags", () => {
    const i = make().i;
    i.setValidity({ customError: true }, "bad");
    i.setValidity({}, "kept");
    return [i.validity.valid, i.validity.customError, show(i.validationMessage)].join(",");
  });
  run("newlines of a message", () => {
    const i = make().i;
    i.setValidity({ customError: true }, "a\r\nb\rc\nd");
    return JSON.stringify(i.validationMessage);
  });
  run("the anchor of setValidity", () => {
    const control = make();
    document.body.appendChild(control);
    const shadow = control.attachShadow({ mode: "open" });
    shadow.innerHTML = "<span></span>";
    const child = document.createElement("span");
    control.appendChild(child);
    const results = [
      attempt(() => control.i.setValidity({ valueMissing: true }, "m", child)),
      attempt(() => control.i.setValidity({ valueMissing: true }, "m", control)),
      attempt(() => control.i.setValidity({ valueMissing: true }, "m", shadow.firstChild)),
      attempt(() => control.i.setValidity({ valueMissing: true }, "m", document.body)),
      attempt(() => control.i.setValidity({ valueMissing: true }, "m", null)),
      attempt(() => control.i.setValidity({ valueMissing: true }, "m", undefined)),
    ];
    control.remove();
    take();
    return results.join(" ");
  });
  run("the message of NotFoundError", () => make().i.setValidity({ valueMissing: true }, "m", document.body));
  run("validation of a disabled element", () => {
    const control = make({ disabled: "" });
    control.i.setValidity({ customError: true }, "message");
    return [
      control.i.willValidate,
      control.i.validity.valid,
      show(control.i.validationMessage),
      control.i.checkValidity(),
      control.matches(":invalid"),
      control.matches(":valid"),
    ].join(",");
  });
  run("checkValidity and reportValidity", () => {
    const control = make();
    const events = [];
    control.addEventListener("invalid", (e) => events.push(e.cancelable + ":" + e.bubbles + ":" + e.isTrusted));
    const valid = [control.i.checkValidity(), control.i.reportValidity()];
    control.i.setValidity({ customError: true }, "foo");
    const invalid = [control.i.checkValidity(), control.i.reportValidity()];
    return [valid, invalid, events].map(show).join(" ");
  });
  run(":valid and :invalid of a form and a fieldset", () => {
    const form = document.createElement("form");
    form.innerHTML = "<fieldset><face-control></face-control></fieldset>";
    document.body.appendChild(form);
    const fieldset = form.firstChild;
    const control = fieldset.firstChild;
    const state = () =>
      [form, fieldset, control].map((element) => element.matches(":valid") + "/" + element.matches(":invalid")).join(",");
    const before = state();
    control.i.setValidity({ customError: true }, "x");
    const invalid = state();
    control.setAttribute("disabled", "");
    const disabled = state();
    control.removeAttribute("disabled");
    control.i.setValidity({});
    const cleared = state();
    form.remove();
    take();
    return [before, invalid, disabled, cleared].join(" | ");
  });
  run("a form's checkValidity with one", () => {
    const form = document.createElement("form");
    form.innerHTML = "<face-control></face-control>";
    document.body.appendChild(form);
    const control = form.firstChild;
    let invalid = 0;
    control.addEventListener("invalid", () => ++invalid);
    const results = [form.checkValidity()];
    control.i.setValidity({ valueMissing: true }, "Please fill out this field");
    results.push(form.checkValidity(), form.reportValidity(), invalid);
    form.remove();
    take();
    return results.join(",");
  });
  run("willValidate of a read-only or disabled element", () => {
    const control = make();
    const results = [control.i.willValidate];
    control.setAttribute("readonly", "");
    results.push(control.i.willValidate);
    control.removeAttribute("readonly");
    control.setAttribute("disabled", "");
    results.push(control.i.willValidate);
    return results.join(",");
  });

  // setFormValue() takes what its type allows.
  run("setFormValue of each kind", () => {
    const i = make().i;
    const formData = new FormData();
    formData.append("a", "b");
    return [
      attempt(() => i.setFormValue("v")),
      attempt(() => i.setFormValue(null)),
      attempt(() => i.setFormValue(undefined)),
      attempt(() => i.setFormValue(new File(["x"], "f.txt"))),
      attempt(() => i.setFormValue(formData)),
      attempt(() => i.setFormValue("v", null)),
      attempt(() => i.setFormValue("v", formData)),
      attempt(() => i.setFormValue(12)),
      attempt(() => i.setFormValue()),
    ].join(" ");
  });

  // Customized built-in elements of form-associated definitions.
  run("a customized input's form attribute", () => {
    class FaceInput extends HTMLInputElement {
      static formAssociated = true;
      formAssociatedCallback(form) {
        log.push("input:associated=" + idOf(form));
      }
      formDisabledCallback(disabled) {
        log.push("input:disabled=" + disabled);
      }
    }
    customElements.define("face-input", FaceInput, { extends: "input" });
    const a = document.createElement("form");
    a.id = "ia";
    const b = document.createElement("form");
    b.id = "ib";
    document.body.append(a, b);
    const input = document.createElement("input", { is: "face-input" });
    input.setAttribute("form", "ia");
    document.body.appendChild(input);
    const inserted = take() + " " + idOf(input.form);
    input.setAttribute("form", "ib");
    const changed = take() + " " + idOf(input.form);
    const fieldset = document.createElement("fieldset");
    document.body.appendChild(fieldset);
    fieldset.appendChild(input);
    const moved = take();
    fieldset.disabled = true;
    const disabled = take() + " " + input.matches(":disabled");
    input.disabled = true;
    input.disabled = false;
    const own = take() + " " + input.matches(":disabled");
    fieldset.remove();
    const removed = take();
    input.disabled = true;
    input.disabled = false;
    const detached = take();
    a.remove();
    b.remove();
    // One disabled before it goes into an enabled fieldset.
    const second = document.createElement("input", { is: "face-input" });
    second.disabled = true;
    const enabled = document.createElement("fieldset");
    document.body.appendChild(enabled);
    enabled.appendChild(second);
    const insertedDisabled = take();
    enabled.disabled = true;
    second.disabled = false;
    const cleared = take() + " " + second.matches(":disabled");
    enabled.remove();
    take();
    return [inserted, changed, moved, disabled, own, removed, detached, insertedDisabled, cleared].join(" | ");
  });
  run("a customized output's :enabled and :disabled", () => {
    class FaceOutput extends HTMLOutputElement {
      static formAssociated = true;
    }
    customElements.define("face-output", FaceOutput, { extends: "output" });
    const output = document.createElement("output", { is: "face-output" });
    const fieldset = document.createElement("fieldset");
    fieldset.appendChild(output);
    const states = [output.matches(":enabled"), output.matches(":disabled")];
    fieldset.disabled = true;
    states.push(output.matches(":enabled"), output.matches(":disabled"));
    return states.join(",");
  });
  run("a customized div of a form-associated definition", () => {
    class FaceDiv extends HTMLDivElement {
      static formAssociated = true;
      formDisabledCallback(disabled) {
        log.push("div:disabled=" + disabled);
      }
    }
    customElements.define("face-div", FaceDiv, { extends: "div" });
    const form = document.createElement("form");
    form.innerHTML = "<fieldset disabled><div is=face-div name=d></div></fieldset>";
    const div = form.querySelector("div");
    return [take(), form.elements.length, div.matches(":disabled"), show(form.elements.namedItem("d"))].join(" ");
  });

  run("a late upgrade of a customized input with the disabled attribute", () => {
    class LateInput extends HTMLInputElement {
      static formAssociated = true;
      formDisabledCallback(disabled) {
        log.push("late:disabled=" + disabled);
      }
    }
    const div = document.createElement("div");
    div.innerHTML = "<input is=late-input disabled>";
    document.body.appendChild(div);
    customElements.define("late-input", LateInput, { extends: "input" });
    const result = take() + " " + div.firstChild.matches(":disabled");
    div.remove();
    return result;
  });
  run("a customized object's form attribute", () => {
    class FaceObject extends HTMLObjectElement {
      static formAssociated = true;
    }
    customElements.define("face-object", FaceObject, { extends: "object" });
    const a = document.createElement("form");
    a.id = "oa";
    const b = document.createElement("form");
    b.id = "ob";
    const label = document.createElement("label");
    label.htmlFor = "fo";
    document.body.append(a, b, label);
    const object = document.createElement("object", { is: "face-object" });
    object.id = "fo";
    object.setAttribute("form", "oa");
    document.body.appendChild(object);
    const before = [idOf(object.form), a.elements.length, b.elements.length, idOf(label.form)].join(",");
    object.setAttribute("form", "ob");
    const after = [idOf(object.form), a.elements.length, b.elements.length, idOf(label.form)].join(",");
    a.remove();
    b.remove();
    label.remove();
    object.remove();
    return before + " " + after;
  });
  run("a customized image in a RadioNodeList", () => {
    class FaceImage extends HTMLImageElement {
      static formAssociated = true;
    }
    customElements.define("face-image", FaceImage, { extends: "img" });
    const form = document.createElement("form");
    form.id = "rf";
    form.innerHTML = "<input id=ri name=m>";
    document.body.appendChild(form);
    const image = document.createElement("img", { is: "face-image" });
    image.id = "rimg";
    image.setAttribute("name", "m");
    image.setAttribute("form", "rf");
    document.body.appendChild(image);
    const named = form.elements.namedItem("m");
    const result = [show(named), named && named.length !== undefined ? ids(named) : idOf(named), form.elements.length].join(" ");
    form.remove();
    image.remove();
    return result;
  });
  run("removing all of a disabled fieldset's children", () => {
    const form = document.createElement("form");
    form.id = "bf";
    form.innerHTML = "<fieldset disabled><legend></legend><legend><face-control id=bc></face-control></legend></fieldset>";
    document.body.appendChild(form);
    take();
    form.firstChild.textContent = "";
    const result = take();
    form.remove();
    return result;
  });

  // Lists.
  run("RadioNodeList with one", () => {
    const form = document.createElement("form");
    form.innerHTML = "<face-control id=r1 name=r></face-control><input type=radio id=r2 name=r value=x checked>";
    const list = form.elements.namedItem("r");
    return [show(list), ids(list), list.value].join(" ");
  });
  run("form elements after a name change", () => {
    const form = document.createElement("form");
    form.innerHTML = "<face-control id=nc name=before></face-control>";
    const before = show(form.elements.namedItem("before"));
    form.firstChild.setAttribute("name", "after");
    return [before, show(form.elements.namedItem("before")), show(form.elements.namedItem("after"))].join(" ");
  });

  take();
  return JSON.stringify(cases);
})();
