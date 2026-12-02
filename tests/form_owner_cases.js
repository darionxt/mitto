// Form owners and what reads them, which tests/test_page_form_owners.py runs in the Page program and compares with what
// Chrome 157 gave for the same script on the same markup, in tests/data/form_owner_cases.json: the parser's form
// element pointer, the form attribute, a form's elements and named properties, RadioNodeList, fieldsets and legends,
// labels, output, a button's command and autocorrect. Its value is the record as JSON, each case's value or error by
// name.

(() => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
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
  const ids = (list) => Array.from(list, (node) => node.id || node.nodeName).join(",");
  const formOf = (element) => (element.form ? element.form.id || element.form.nodeName : "null");
  // A div of the document holding `markup`, which `f` reads before the div goes.
  const holding = (markup, f) => {
    const div = document.createElement("div");
    div.innerHTML = markup;
    document.body.appendChild(div);
    try {
      return f(div);
    } finally {
      div.remove();
    }
  };

  // The same with markup whose declarative shadow roots attach, as setHTMLUnsafe() parses it.
  const holdingShadows = (markup, f) => {
    const div = document.createElement("div");
    div.setHTMLUnsafe(markup);
    document.body.appendChild(div);
    try {
      return f(div);
    } finally {
      div.remove();
    }
  };

  // What the parser associated, in the page's own markup.
  run("parser: a control in its form", () => formOf($("p1i")));
  run("parser: a control in a table's form", () => formOf($("p2i")));
  run("parser: the table form's elements", () => ids($("p2").elements));
  run("parser: a control after the form's div closed", () => formOf($("p3i")));
  run("parser: the elements of that form", () => ids($("p3").elements));
  run("parser: its length", () => $("p3").length);
  run("parser: an image after the form's div closed", () => show($("p3").p3img));
  run("parser: a form attribute beats the pointer", () => formOf($("p4i")));
  run("parser: the form left its tree", () => {
    const form = $("p5");
    const parent = form.parentNode;
    const next = form.nextSibling;
    form.remove();
    const away = formOf($("p5i")) + "," + ids(form.elements);
    parent.insertBefore(form, next);
    return away + "/" + formOf($("p5i"));
  });
  run("parser: two checked radio buttons", () => $("p7a").checked + "," + $("p7b").checked);
  run("parser: a checked radio button whose form attribute comes last", () =>
    ["p8i", "p8j"].map((id) => $(id).checked + "/" + formOf($(id))).join(","));
  run("parser: the control moved within the tree", () => {
    const input = $("p6i");
    document.body.appendChild(input);
    return formOf(input);
  });

  // The nearest form ancestor.
  run("a new control in a form", () => holding("<form id=a1><p></p></form>", (div) => {
    const input = document.createElement("input");
    div.querySelector("p").appendChild(input);
    return formOf(input);
  }));
  run("a control out of its form", () => holding("<form id=a2><input id=a2i></form>", (div) => {
    const input = div.querySelector("#a2i");
    div.appendChild(input);
    return formOf(input);
  }));
  run("a control in a detached form", () => {
    const form = document.createElement("form");
    form.id = "detached";
    const input = document.createElement("input");
    form.appendChild(input);
    return formOf(input) + "," + form.length;
  });
  run("nested forms in a fragment", () => {
    const outer = document.createElement("form");
    outer.id = "outer";
    const inner = document.createElement("form");
    inner.id = "inner";
    const input = document.createElement("input");
    outer.appendChild(inner);
    inner.appendChild(input);
    return formOf(input) + "," + outer.length + "," + inner.length;
  });

  // The form attribute.
  run("form attribute: another form", () =>
    holding("<form id=b1></form><form id=b2><input id=b2i form=b1></form>", (div) => formOf(div.querySelector("#b2i"))));
  run("form attribute: no such ID", () =>
    holding("<form id=b3><input id=b3i form=nothing></form>", (div) => formOf(div.querySelector("#b3i"))));
  run("form attribute: an ID of no form", () =>
    holding("<div id=b4></div><form><input id=b4i form=b4></form>", (div) => formOf(div.querySelector("#b4i"))));
  run("form attribute: the form's ID changes", () =>
    holding("<form id=b5></form><input id=b5i form=b5>", (div) => {
      const input = div.querySelector("#b5i");
      const before = formOf(input);
      div.querySelector("#b5").id = "b5x";
      const gone = formOf(input);
      div.querySelector("#b5x").id = "b5";
      return before + "," + gone + "," + formOf(input);
    }));
  run("form attribute: a form of the ID comes first", () =>
    holding("<form id=b6 class=late></form><input id=b6i form=b6>", (div) => {
      const early = document.createElement("form");
      early.id = "b6";
      early.className = "early";
      div.insertBefore(early, div.firstChild);
      const input = div.querySelector("#b6i");
      return input.form.className;
    }));
  run("form attribute: set and removed", () =>
    holding("<form id=b7></form><form id=b8><input id=b8i></form>", (div) => {
      const input = div.querySelector("#b8i");
      input.setAttribute("form", "b7");
      const set = formOf(input);
      input.removeAttribute("form");
      return set + "," + formOf(input);
    }));
  run("form attribute: a disconnected control", () => {
    const form = document.createElement("form");
    form.id = "b9";
    const input = document.createElement("input");
    input.setAttribute("form", "p1");
    form.appendChild(input);
    return formOf(input);
  });
  run("form attribute: the elements in tree order", () =>
    holding("<input id=c0 form=c1><form id=c1><input id=c2></form><input id=c3 form=c1>", (div) =>
      ids(div.querySelector("#c1").elements)));
  run("form attribute: the form removed", () =>
    holding("<form id=c4></form><input id=c4i form=c4>", (div) => {
      const form = div.querySelector("#c4");
      form.remove();
      return formOf(div.querySelector("#c4i"));
    }));
  run("form attribute: in a shadow tree", () =>
    holding("<form id=s1></form><div id=host></div>", (div) => {
      const root = div.querySelector("#host").attachShadow({ mode: "open" });
      root.innerHTML = "<form id=s1 class=inner></form><input form=s1>";
      return root.querySelector("input").form.className;
    }));
  run("a control in a shadow tree in a form", () =>
    holding("<form id=s2><div id=host2></div></form>", (div) => {
      const root = div.querySelector("#host2").attachShadow({ mode: "open" });
      root.innerHTML = "<input>";
      return formOf(root.querySelector("input")) + "," + div.querySelector("#s2").length;
    }));
  run("form attribute: through a reference target", () =>
    holdingShadows(
      "<div id=rt><template shadowrootmode=open shadowrootreferencetarget=real><form id=real></form></template></div>" +
        "<input id=rti form=rt>",
      (div) => show(div.querySelector("#rti").form),
    ));
  run("form attribute: a reference target's form comes later", () =>
    holding("<div id=rt2></div><input id=rt2i form=rt2>", (div) => {
      const root = div.querySelector("#rt2").attachShadow({ mode: "open" });
      root.referenceTarget = "late";
      const input = div.querySelector("#rt2i");
      const before = show(input.form);
      root.innerHTML = "<form id=late></form>";
      const after = show(input.form);
      root.referenceTarget = null;
      return before + "," + after + "," + show(input.form);
    }));
  run("a reference target form's elements", () =>
    holdingShadows(
      "<input id=out1 form=rt3><div id=rt3><template shadowrootmode=open shadowrootreferencetarget=f3>" +
        "<form id=f3><input id=in3></form></template></div><input id=out2 form=rt3>",
      (div) => {
        const form = div.querySelector("#rt3").shadowRoot.querySelector("form");
        return ids(form.elements) + "," + form.length + "," + show(div.querySelector("#out2").form);
      },
    ));

  // A form's elements and named properties.
  const controls =
    "<form id=e1><input id=i1 name=same><input type=image id=img1 name=same><button id=b name=same></button>" +
    "<fieldset id=fs1><select id=sel></select></fieldset><textarea id=ta></textarea><output id=out1></output>" +
    "<object id=obj name=o></object><img id=pic name=picture><input type=radio name=r id=r1 value=one>" +
    "<input type=radio name=r id=r2 value=two checked><input type=radio name=r id=r3 value=''></form>";
  run("elements: what they are", () => holding(controls, (div) => ids(div.querySelector("form").elements)));
  run("elements: the same object", () => holding(controls, (div) => {
    const form = div.querySelector("form");
    return form.elements === form.elements;
  }));
  run("elements: their class", () => holding(controls, (div) => show(div.querySelector("form").elements)));
  run("elements: length and length of the form", () => holding(controls, (div) => {
    const form = div.querySelector("form");
    return form.elements.length + "," + form.length;
  }));
  run("elements: indexed", () => holding(controls, (div) => {
    const form = div.querySelector("form");
    return show(form[1]) + "," + show(form.elements[2]) + "," + show(form[99]);
  }));
  run("elements: namedItem of one", () => holding(controls, (div) =>
    show(div.querySelector("form").elements.namedItem("ta"))));
  run("elements: namedItem of several", () => holding(controls, (div) => {
    const list = div.querySelector("form").elements.namedItem("same");
    return show(list) + "," + ids(list);
  }));
  run("elements: namedItem of an image", () => holding(controls, (div) =>
    show(div.querySelector("form").elements.namedItem("picture"))));
  run("elements: namedItem of none", () => holding(controls, (div) =>
    show(div.querySelector("form").elements.namedItem("none"))));
  run("elements: property names", () => holding(controls, (div) =>
    Object.getOwnPropertyNames(div.querySelector("form").elements).join(",")));
  run("form: a named property", () => holding(controls, (div) => show(div.querySelector("form").ta)));
  run("form: several of a name", () => holding(controls, (div) => {
    const list = div.querySelector("form").same;
    return show(list) + "," + ids(list);
  }));
  run("form: an image by name", () => holding(controls, (div) => show(div.querySelector("form").picture)));
  run("form: an image by ID", () => holding(controls, (div) => show(div.querySelector("form").pic)));
  run("form: the object by name", () => holding(controls, (div) => show(div.querySelector("form").o)));
  run("form: in and keys", () => holding(controls, (div) => {
    const form = div.querySelector("form");
    return ("ta" in form) + "," + ("none" in form) + "," + Object.keys(form).join(",");
  }));
  run("form: a descriptor", () => holding(controls, (div) => {
    const descriptor = Object.getOwnPropertyDescriptor(div.querySelector("form"), "ta");
    return [descriptor.enumerable, descriptor.writable, descriptor.configurable].join(",");
  }));
  run("form: delete", () => holding(controls, (div) => {
    const form = div.querySelector("form");
    return delete form.ta;
  }));
  run("form: a name shadows the prototype", () =>
    holding("<form><input name=submit><input name=elements id=el></form>", (div) => {
      const form = div.querySelector("form");
      return show(form.submit) + "," + show(form.elements);
    }));
  run("form: the past names map", () =>
    holding("<form id=pn><input id=old></form>", (div) => {
      const form = div.querySelector("form");
      const input = form.old;
      input.id = "renamed";
      const kept = show(form.old);
      input.remove();
      return kept + "," + show(form.old);
    }));
  run("form: two images", () =>
    holding("<form><img name=twice id=t1><img name=twice id=t2></form>", (div) => {
      const list = div.querySelector("form").twice;
      return show(list) + "," + list.length + "," + list.value;
    }));
  run("RadioNodeList: value", () => holding(controls, (div) => div.querySelector("form").r.value));
  run("RadioNodeList: value set", () => holding(controls, (div) => {
    const form = div.querySelector("form");
    form.r.value = "one";
    return form.querySelector("#r1").checked + "," + form.querySelector("#r2").checked + "," + form.r.value;
  }));
  run("RadioNodeList: an empty value", () => holding(controls, (div) => {
    const form = div.querySelector("form");
    form.r.value = "";
    return form.querySelector("#r3").checked + "," + form.r.value;
  }));
  run("RadioNodeList: live", () => holding(controls, (div) => {
    const form = div.querySelector("form");
    const list = form.r;
    const before = list.length;
    form.querySelector("#r3").remove();
    return before + "," + list.length + "," + (list === form.r);
  }));
  run("RadioNodeList: none checked", () =>
    holding("<form><input type=radio name=n value=a><input type=radio name=n value=b></form>", (div) =>
      show(div.querySelector("form").n.value)));

  run("a reference target form's radio buttons", () =>
    holdingShadows(
      "<div id=rr><template shadowrootmode=open shadowrootreferencetarget=rf>" +
        "<form id=rf><input type=radio name=g id=rin checked></form></template></div>" +
        "<input type=radio name=g id=rout form=rr>",
      (div) => {
        const inner = div.querySelector("#rr").shadowRoot.querySelector("#rin");
        const outer = div.querySelector("#rout");
        outer.checked = true;
        return inner.checked + "," + outer.checked;
      },
    ));
  run("a reference target form's radio group in selectors", () =>
    holdingShadows(
      "<div id=rs><template shadowrootmode=open shadowrootreferencetarget=sf>" +
        "<form id=sf><input type=radio name=s id=sin required></form></template></div>" +
        "<input type=radio name=s id=sout form=rs>",
      (div) => {
        const form = div.querySelector("#rs").shadowRoot.querySelector("#sf");
        const inner = form.querySelector("#sin");
        const outer = div.querySelector("#sout");
        const state = () =>
          [":indeterminate", ":invalid"].map((s) => inner.matches(s) + "/" + outer.matches(s)).join(",") +
          "," + form.matches(":invalid");
        const before = state();
        outer.checked = true;
        return before + ";" + state();
      },
    ));
  run("a reference target form's radio group once its host leaves", () =>
    holdingShadows(
      "<div id=rl><template shadowrootmode=open shadowrootreferencetarget=lf>" +
        "<form id=lf><input type=radio name=l id=l1 checked><input type=radio name=l id=l2 required></form>" +
        "</template></div><input type=radio name=l id=l3 form=rl>",
      (div) => {
        const host = div.querySelector("#rl");
        const form = host.shadowRoot.querySelector("#lf");
        const radios = [form.querySelector("#l1"), form.querySelector("#l2"), div.querySelector("#l3")];
        const state = () =>
          radios.map((r) => r.matches(":indeterminate") + "/" + r.checked).join(",") +
          "," + form.matches(":invalid") + "," + form.elements.length;
        const before = state();
        host.remove();
        const left = state();
        radios[1].checked = true;
        return before + ";" + left + ";" + state();
      },
    ));
  run("a radio button's name of a namespace", () =>
    ["", "<form>"].map((open) =>
      holding(open + "<input type=radio id=ns1 checked><input type=radio name=g id=ns2>", (div) => {
        const [one, two] = [div.querySelector("#ns1"), div.querySelector("#ns2")];
        one.setAttributeNS("urn:test", "name", "g");
        const before = two.matches(":indeterminate");
        two.checked = true;
        return before + "/" + one.checked + "/" + two.checked;
      }),
    ).join(","));
  run("a canceled click restores the radio of its name of no namespace", () =>
    holding("<input type=radio name=g id=cr1 checked><input type=radio id=cr2>", (div) => {
      const [one, two] = [div.querySelector("#cr1"), div.querySelector("#cr2")];
      two.setAttributeNS("urn:test", "name", "other");
      two.setAttributeNS(null, "name", "g");
      two.addEventListener("click", (event) => event.preventDefault());
      two.click();
      return one.checked + "/" + two.checked;
    }));
  run("a reference target form's default button", () =>
    holdingShadows(
      "<button id=dout form=rd></button><div id=rd><template shadowrootmode=open shadowrootreferencetarget=df>" +
        "<form id=df><button id=din></button></form></template></div>",
      (div) => {
        const inner = div.querySelector("#rd").shadowRoot.querySelector("#din");
        return div.querySelector("#dout").matches(":default") + "," + inner.matches(":default");
      },
    ));

  // Fieldsets and legends.
  const sets =
    "<form id=f1><fieldset id=fsa disabled name=fsn><legend id=lg1><input id=in1></legend>" +
    "<legend id=lg2><input id=in2></legend><input id=in3><fieldset id=fsb><input id=in4></fieldset>" +
    "<input type=image id=in5></fieldset></form><legend id=lg3></legend>";
  run("fieldset: elements", () => holding(sets, (div) => ids(div.querySelector("#fsa").elements)));
  run("fieldset: elements' class", () => holding(sets, (div) => show(div.querySelector("#fsa").elements)));
  run("fieldset: type, name and form", () => holding(sets, (div) => {
    const fieldset = div.querySelector("#fsa");
    return fieldset.type + "," + fieldset.name + "," + formOf(fieldset);
  }));
  run("fieldset: disabled controls", () => holding(sets, (div) =>
    ["in1", "in2", "in3", "in4", "in5"].map((id) => div.querySelector("#" + id).matches(":disabled")).join(",")));
  run("fieldset: :disabled of fieldsets", () => holding(sets, (div) =>
    ["fsa", "fsb"].map((id) => div.querySelector("#" + id).matches(":disabled")).join(",")));
  run("fieldset: enabled again", () => holding(sets, (div) => {
    div.querySelector("#fsa").disabled = false;
    return div.querySelector("#in3").matches(":enabled");
  }));
  run("fieldset: the first legend goes", () => holding(sets, (div) => {
    div.querySelector("#lg1").remove();
    return div.querySelector("#in2").matches(":disabled");
  }));
  run("fieldset: a click of a disabled checkbox", () =>
    holding("<fieldset disabled><input type=checkbox id=fcb></fieldset>", (div) => {
      const checkbox = div.querySelector("#fcb");
      let clicks = 0;
      checkbox.addEventListener("click", () => ++clicks);
      checkbox.click();
      return checkbox.checked + "," + clicks;
    }));
  run("legend: form", () => holding(sets, (div) =>
    ["lg1", "lg2", "lg3"].map((id) => formOf(div.querySelector("#" + id))).join(",")));

  // Labels.
  const labels =
    "<form id=lf><label id=la for=lin>a</label><input id=lin><label id=lb><input type=hidden id=lh>" +
    "<span><input id=lc></span></label><label id=ld for=ldiv></label><div id=ldiv></div>" +
    "<label id=le><meter id=lm></meter></label><label id=lff for=lin></label></form>" +
    "<label id=lout for=lo></label><output id=lo></output><progress id=lp></progress>";
  run("label: control by for", () => holding(labels, (div) => show(div.querySelector("#la").control)));
  run("label: control by descendant", () => holding(labels, (div) => show(div.querySelector("#lb").control)));
  run("label: control of no labelable element", () => holding(labels, (div) => show(div.querySelector("#ld").control)));
  run("label: control of a meter", () => holding(labels, (div) => show(div.querySelector("#le").control)));
  run("label: form", () => holding(labels, (div) =>
    ["la", "lb", "ld", "le", "lout"].map((id) => formOf(div.querySelector("#" + id))).join(",")));
  run("labels: of an input", () => holding(labels, (div) => ids(div.querySelector("#lin").labels)));
  run("labels: of a hidden input", () => holding(labels, (div) => show(div.querySelector("#lh").labels)));
  run("labels: of other elements", () => holding(labels, (div) =>
    ["lc", "lm", "lo", "lp"].map((id) => ids(div.querySelector("#" + id).labels)).join("|")));
  run("labels: live", () => holding(labels, (div) => {
    const input = div.querySelector("#lin");
    const list = input.labels;
    div.querySelector("#la").htmlFor = "nothing";
    const fewer = list.length;
    input.type = "hidden";
    return fewer + "," + show(input.labels) + "," + list.length;
  }));
  run("labels: the same object", () => holding(labels, (div) => {
    const input = div.querySelector("#lin");
    return input.labels === input.labels;
  }));
  run("labels: of a detached control", () => {
    const label = document.createElement("label");
    const input = document.createElement("input");
    label.appendChild(input);
    return ids(input.labels);
  });
  run("labels: in a shadow tree", () => holding("<div id=lhost></div>", (div) => {
    const root = div.querySelector("#lhost").attachShadow({ mode: "open" });
    root.innerHTML = "<label for=x id=sl></label><input id=x>";
    return ids(root.querySelector("input").labels);
  }));
  run("labels: through a reference target", () =>
    holdingShadows(
      "<label for=lrt id=lrl>t</label><div id=lrt><template shadowrootmode=open shadowrootreferencetarget=inner>" +
        "<input id=inner></template></div>",
      (div) => {
        const inner = div.querySelector("#lrt").shadowRoot.querySelector("input");
        return ids(inner.labels) + "," + show(div.querySelector("#lrl").control) + "," + formOf(div.querySelector("#lrl"));
      },
    ));
  run("labels: through nested reference targets", () =>
    holdingShadows(
      "<label for=outer id=lnl>t</label><div id=outer><template shadowrootmode=open shadowrootreferencetarget=mid>" +
        "<label for=mid id=lml>m</label><div id=mid><template shadowrootmode=open shadowrootreferencetarget=deep>" +
        "<input id=deep></template></div></template></div>",
      (div) => {
        const mid = div.querySelector("#outer").shadowRoot.querySelector("#mid");
        const deep = mid.shadowRoot.querySelector("input");
        return ids(deep.labels) + "," + show(div.querySelector("#lnl").control);
      },
    ));
  run("labels: after the reference target changes", () =>
    holdingShadows(
      "<label for=lch id=lcl>t</label><div id=lch><template shadowrootmode=open shadowrootreferencetarget=one>" +
        "<input id=one><input id=two></template></div>",
      (div) => {
        const root = div.querySelector("#lch").shadowRoot;
        const one = root.querySelector("#one");
        const two = root.querySelector("#two");
        const list = one.labels;
        const before = list.length;
        root.referenceTarget = "two";
        return before + "," + list.length + "," + one.labels.length + "," + two.labels.length + "," + (list === one.labels);
      },
    ));

  // Output.
  run("output: type and value", () => holding("<output id=o1>text</output>", (div) => {
    const output = div.querySelector("output");
    return output.type + "," + output.value + "," + output.defaultValue;
  }));
  run("output: value set", () => holding("<output id=o2>text</output>", (div) => {
    const output = div.querySelector("output");
    output.value = "new";
    return output.value + "," + output.defaultValue + "," + output.textContent;
  }));
  run("output: defaultValue set", () => holding("<output id=o3>text</output>", (div) => {
    const output = div.querySelector("output");
    output.defaultValue = "def";
    const first = output.value;
    output.value = "v";
    output.defaultValue = "other";
    return first + "," + output.value + "," + output.defaultValue;
  }));
  run("output: the same default keeps its text", () => holding("<output>abc</output>", (div) => {
    const output = div.querySelector("output");
    const text = output.firstChild;
    output.defaultValue = "abc";
    output.defaultValue = "";
    const kept = text.parentNode === output;
    output.value = "abc";
    return kept + "," + (text.parentNode === output) + "," + output.defaultValue;
  }));
  // In documents of their own, as the page's is observed already in Chrome: the same text keeps its node while no
  // observer has observed a node of the output's document, ever, including one that came with a node.
  run("output: the same default and the document's observers", () => {
    const keeps = (setUp) => {
      const doc = document.implementation.createHTMLDocument("");
      doc.body.innerHTML = "<output>abc</output>";
      const output = doc.querySelector("output");
      const text = output.firstChild;
      setUp(doc);
      output.defaultValue = "abc";
      return output.firstChild === text;
    };
    return [
      keeps(() => {}),
      keeps(() => new MutationObserver(() => {}).observe(document.implementation.createHTMLDocument(""), { childList: true })),
      keeps((doc) => {
        const observer = new MutationObserver(() => {});
        observer.observe(doc.body, { childList: true });
        observer.disconnect();
      }),
      keeps((doc) => {
        const node = document.implementation.createHTMLDocument("").createElement("div");
        new MutationObserver(() => {}).observe(node, { childList: true });
        doc.body.appendChild(node);
      }),
      // An attribute that left an element of a shadow tree takes the document that its host moves to, with nothing
      // of its own moving, and observing it anew marks that document.
      keeps((doc) => {
        const other = document.implementation.createHTMLDocument("");
        const host = other.createElement("div");
        const inner = other.createElement("span");
        inner.setAttribute("a", "1");
        host.attachShadow({ mode: "open" }).appendChild(inner);
        const attr = inner.getAttributeNode("a");
        const observer = new MutationObserver(() => {});
        observer.observe(attr, { characterData: true });
        inner.removeAttributeNode(attr);
        doc.body.appendChild(host);
        observer.observe(attr, { characterData: true });
      }),
    ].join(",");
  });
  run("output: textContent in the default mode", () => holding("<output>a</output>", (div) => {
    const output = div.querySelector("output");
    output.textContent = "b";
    return output.defaultValue;
  }));
  run("output: htmlFor", () => holding("<output for='a b'></output>", (div) => {
    const output = div.querySelector("output");
    output.htmlFor.add("c");
    return output.htmlFor.length + "," + output.getAttribute("for");
  }));
  run("output: :disabled", () => holding("<fieldset disabled><output></output></fieldset>", (div) =>
    div.querySelector("output").matches(":disabled") + "," + div.querySelector("output").matches(":enabled")));

  run("option: form", () =>
    holding(
      "<form id=opf><select><option id=op1></option><optgroup><option id=op2></option></optgroup>" +
        "<hr><div><option id=op3></option></div></select></form>",
      (div) => {
        const detached = document.createElement("option");
        return ["op1", "op2", "op3"].map((id) => formOf(div.querySelector("#" + id))).join(",") + "," + formOf(detached);
      },
    ));

  // Objects, buttons, autocorrect and handler scopes.
  run("object: form", () => holding("<form id=of><object id=oo></object></form>", (div) =>
    formOf(div.querySelector("object"))));
  run("button: a submit button's command", () =>
    holding(
      "<dialog id=dlg></dialog><form><button type=submit command=show-modal commandfor=dlg id=bs></button>" +
        "<button command=show-modal commandfor=dlg id=bn></button></form>" +
        "<button type=submit command=show-modal commandfor=dlg id=bo></button>",
      (div) => ["bs", "bn", "bo"].map((id) => div.querySelector("#" + id).command || "-").join(","),
    ));
  run("autocorrect", () =>
    holding(
      "<form autocorrect=off><input id=ac1><input type=url id=ac2 autocorrect=on><textarea id=ac3></textarea>" +
        "<div id=ac4></div><input id=ac5 autocorrect=yes></form><input id=ac6 form=nothing>",
      (div) => ["ac1", "ac2", "ac3", "ac4", "ac5", "ac6"].map((id) => div.querySelector("#" + id).autocorrect).join(","),
    ));
  run("autocorrect set", () => holding("<input>", (div) => {
    const input = div.querySelector("input");
    input.autocorrect = false;
    return input.getAttribute("autocorrect");
  }));
  run("a handler's scope has the form owner", () =>
    holding(
      "<form id=hf><input name=hfield></form>" +
        "<button type=button id=hb form=hf onclick='window.handlerSaw = typeof hfield + \",\" + typeof elements'></button>",
      (div) => {
        div.querySelector("#hb").click();
        return window.handlerSaw;
      },
    ));

  // Last, as it opens the document anew: the parser associates radio buttons with a form whose open element a script
  // moved their container out of, which form.elements does not find but their group holds.
  run("parser: radio buttons a script moved out of their open form", () => {
    document.open();
    document.write(
      "<!DOCTYPE html><body><form id=wf><div id=wd><script>document.body.appendChild(document.getElementById('wd'))" +
        "</scr" + "ipt><input type=radio name=w id=w1 checked><input type=radio name=w id=w2 checked></div></form>",
    );
    document.close();
    return (
      ["w1", "w2"].map((id) => $(id).checked + "/" + formOf($(id))).join(",") +
      "," + $("wd").parentNode.nodeName + "," + $("wf").elements.length
    );
  });

  return JSON.stringify(cases);
})();
