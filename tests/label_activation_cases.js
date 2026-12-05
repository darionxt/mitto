// A label's activation of its control, which tests/test_page_label_activation.py runs in the Page program and compares
// with what Chrome 157 gave for the same script on the same markup, in tests/data/label_activation_cases.json, and
// again without CleanUpActivationBehavior: the click that a label's click fires at its control, the clicks that it
// leaves alone, and what it changes for links, summaries, buttons and form-associated custom elements. Its value is
// the record as JSON, each case's value or error by name.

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
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const named = (node) => (node === null ? "null" : node === undefined ? "undefined" : node.id || node.nodeName);
  // A fixture of `markup` in the document, which `f` reads before it goes.
  const holding = (markup, f) => {
    const div = document.createElement("div");
    div.innerHTML = markup;
    document.body.appendChild(div);
    const $ = (id) => div.querySelector("#" + id);
    try {
      return f($, div);
    } finally {
      div.remove();
    }
  };
  // Writes each click at `target` into `events`, with what the click was.
  const watchClicks = (events, target) =>
    target.addEventListener("click", (e) => {
      events.push("click@" + named(e.currentTarget) + "(" + [named(e.target), e.isTrusted, e.constructor.name,
        e.eventPhase, e.bubbles, e.cancelable, e.composed].join(",") + ")");
    });
  // What a click was made of, beyond where it went.
  const parts = (e) =>
    [e.constructor.name, e.isTrusted, e.detail, e.ctrlKey, e.shiftKey, e.altKey, e.metaKey, e.screenX, e.screenY,
      e.clientX, e.clientY, e.button, e.buttons, e.pointerId, JSON.stringify(e.pointerType), e.isPrimary,
      named(e.view === window ? {id: "window"} : e.view)].join(",");
  const count = (target) => {
    let clicks = 0;
    target.addEventListener("click", () => ++clicks);
    return () => clicks;
  };

  // The markup's own.
  run("the markup's labels", () => {
    const events = [];
    for (const id of ["mc", "md"]) watchClicks(events, document.getElementById(id));
    document.getElementById("ml").click();
    document.getElementById("mt").click();
    const result = [events.join(" "), document.getElementById("mc").checked,
      document.getElementById("md").checked].join(" ");
    document.getElementById("mc").checked = false;
    document.getElementById("md").checked = false;
    return result;
  });

  // What the control's click is.
  run("a label's click() clicks its control", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      const events = [];
      let made = "";
      $("c").addEventListener("click", (e) => {
        made = parts(e);
      });
      watchClicks(events, $("c"));
      watchClicks(events, $("l"));
      for (const type of ["input", "change"]) $("c").addEventListener(type, () => events.push(type));
      $("l").click();
      return [events.join(" "), made, $("c").checked].join(" | ");
    }));
  run("a label's click on its text clicks its descendant control", () =>
    holding("<label id=l><span id=s>text</span><input type=checkbox id=c></label>", ($) => {
      const events = [];
      watchClicks(events, $("c"));
      watchClicks(events, $("l"));
      $("s").click();
      return [events.join(" "), $("c").checked].join(" | ");
    }));
  run("a click on the control inside its label clicks it once", () =>
    holding("<label id=l><input type=checkbox id=c></label>", ($) => {
      const clicks = count($("c"));
      const labelClicks = count($("l"));
      $("c").click();
      return [clicks(), labelClicks(), $("c").checked].join(" ");
    }));
  run("a label's MouseEvent click passes on its keys and place", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      let made = "";
      $("c").addEventListener("click", (e) => {
        made = parts(e);
      });
      $("l").dispatchEvent(new MouseEvent("click", {bubbles: true, cancelable: true, ctrlKey: true, shiftKey: true,
        altKey: true, metaKey: true, screenX: 3, screenY: 4, clientX: 5, clientY: 6, detail: 2, button: 1,
        buttons: 4}));
      return [made, $("c").checked].join(" | ");
    }));
  run("a label's PointerEvent click passes on its pointer", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      let made = "";
      $("c").addEventListener("click", (e) => {
        made = parts(e);
      });
      $("l").dispatchEvent(new PointerEvent("click", {bubbles: true, cancelable: true, pointerId: 7,
        pointerType: "pen", isPrimary: true, detail: 3, clientX: 1, shiftKey: true, buttons: 35}));
      return [made, $("c").checked].join(" | ");
    }));
  run("a label's click at a fractional and negative place", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      let made = "";
      $("c").addEventListener("click", (e) => {
        made = [e.clientX, e.clientY, e.screenX, e.screenY].join(",");
      });
      $("l").dispatchEvent(new MouseEvent("click", {bubbles: true, clientX: 7.75, clientY: 2.5, screenX: -0.5,
        screenY: -3.25}));
      return made;
    }));
  run("a label's click with accessors on Object.prototype", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      const event = new MouseEvent("click", {bubbles: true, ctrlKey: true, clientX: 5});
      const made = [];
      $("c").addEventListener("click", (e) => {
        made.push([e.ctrlKey, e.shiftKey, e.pointerId, JSON.stringify(e.pointerType), e.buttons, e.clientX,
          e.screenY].join(","));
      });
      let sets = 0;
      const names = ["ctrlKey", "shiftKey", "pointerId", "pointerType", "buttons", "clientX", "screenY"];
      for (const name of names) {
        Object.defineProperty(Object.prototype, name, {configurable: true, get: () => 99, set: () => ++sets});
      }
      try {
        $("l").dispatchEvent(event);
        $("l").click();
      } finally {
        for (const name of names) delete Object.prototype[name];
      }
      return [made.join(" "), sets].join(" | ");
    }));
  run("the control's click has the label's click's time stamp", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      const stamps = [];
      $("l").addEventListener("click", (e) => stamps.push(e.timeStamp));
      $("c").addEventListener("click", (e) => stamps.push(e.timeStamp));
      const event = new MouseEvent("click", {bubbles: true});
      $("l").dispatchEvent(event);
      return [stamps.length, stamps[0] === stamps[1], stamps[0] === event.timeStamp].join(" ");
    }));
  run("a label's click that does not bubble", () =>
    holding("<label id=l for=c><span id=s>text</span></label><input type=checkbox id=c>", ($) => {
      const clicks = count($("c"));
      $("l").dispatchEvent(new MouseEvent("click", {bubbles: false}));
      const atLabel = clicks();
      $("s").dispatchEvent(new MouseEvent("click", {bubbles: false}));
      return [atLabel, clicks()].join(" ");
    }));
  run("clicks of other kinds at a label", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      const clicks = count($("c"));
      $("l").dispatchEvent(new Event("click", {bubbles: true}));
      $("l").dispatchEvent(new KeyboardEvent("click", {bubbles: true}));
      $("l").dispatchEvent(new MouseEvent("mouseup", {bubbles: true}));
      $("l").dispatchEvent(new MouseEvent("dblclick", {bubbles: true}));
      return clicks();
    }));

  // The clicks that a label leaves alone.
  run("clicks inside content inside a label", () => {
    const content = ["<button>b</button>", "<a href='#label-a'>a</a>", "<a>a</a>", "<a tabindex=''>a</a>",
      "<details><summary>s</summary></details>", "<embed>", "<iframe></iframe>", "<img usemap='#m'>", "<img>",
      "<img tabindex=''>", "<input>", "<input type=hidden>", "<input type=hidden tabindex=''>", "<select></select>",
      "<textarea></textarea>", "<audio controls></audio>", "<audio></audio>", "<audio tabindex=''></audio>",
      "<video controls></video>", "<video></video>", "<object></object>", "<object usemap='#m'></object>",
      "<object tabindex=''></object>", "<label>l</label>", "<div tabindex=''>d</div>", "<div>d</div>",
      "<svg></svg>", "<meter></meter>", "<output></output>", "<progress></progress>", "<area href='#label-b'>",
      "<span contenteditable>e</span>"];
    return content
      .map((markup) =>
        holding("<label id=l><button id=c type=button>c</button>" + markup + "</label>", ($, div) => {
          const clicks = count($("c"));
          const inner = $("l").lastElementChild;
          // An svg element has no click().
          if (inner.click) inner.click();
          else inner.dispatchEvent(new MouseEvent("click", {bubbles: true}));
          return clicks();
        }))
      .join("");
  });
  run("clicks inside content inside interactive content inside a label", () =>
    holding("<label id=l><button id=c type=button>c</button><a href='#label-c'><span id=s>s</span></a>" +
      "<details><summary><span id=t>t</span></summary></details><div><span id=u>u</span></div></label>", ($) => {
      const clicks = count($("c"));
      return ["s", "t", "u"]
        .map((id) => {
          const before = clicks();
          $(id).click();
          return clicks() - before;
        })
        .join("");
    }));
  run("disabled controls get no click", () =>
    holding("<label id=a><input type=checkbox id=c disabled></label><label id=b for=d>b</label>" +
      "<input id=d disabled><fieldset disabled><label id=e><input type=checkbox id=f></label></fieldset>", ($) => {
      const clicks = [count($("c")), count($("d")), count($("f"))];
      for (const id of ["a", "b", "e"]) $(id).click();
      const disabled = clicks.map((f) => f()).join("") + $("c").checked;
      $("c").disabled = false;
      $("a").click();
      return [disabled, clicks[0](), $("c").checked].join(" ");
    }));
  run("a label's click canceled by its listener", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      const clicks = count($("c"));
      $("l").addEventListener("click", (e) => e.preventDefault(), {once: true});
      $("l").click();
      const canceled = clicks();
      $("l").click();
      return [canceled, clicks(), $("c").checked].join(" ");
    }));
  run("labels that label nothing", () =>
    holding("<label id=a>no control</label><label id=b for=missing>b</label><label id=c for=d>c</label>" +
      "<div id=d></div><label id=e for=f>e</label><input id=f type=hidden>", ($) => {
      const clicks = [count($("d")), count($("f"))];
      for (const id of ["a", "b", "c", "e"]) $(id).click();
      return [clicks.map((f) => f()).join(""), named($("a").control), named($("e").control)].join(" ");
    }));
  run("a label outside the document", () => {
    const label = document.createElement("label");
    label.innerHTML = "<span>text</span><input type=checkbox>";
    const input = label.querySelector("input");
    const clicks = count(input);
    label.firstChild.click();
    return [clicks(), input.checked].join(" ");
  });

  // Activation.
  run("a label inside a link", () =>
    holding("<a href='#label-link-1' id=a><label id=l><span id=s>text</span><input type=checkbox id=c></label></a>",
      ($) => {
        const before = location.hash;
        $("s").click();
        return [location.hash === before, $("c").checked].join(" ");
      }));
  run("a label with no control inside a link", () =>
    holding("<a href='#label-link-2' id=a><label id=l><span id=s>text</span></label></a>", ($) => {
      $("s").click();
      return location.hash;
    }));
  run("a label that gains its control during the click", () =>
    holding("<a href='#label-link-3' id=a><label id=l><span id=s>text</span></label></a>", ($) => {
      const before = location.hash;
      let input = null;
      $("l").addEventListener("click", () => {
        if (input) return;
        input = document.createElement("input");
        input.type = "checkbox";
        $("l").append(input);
      });
      $("s").click();
      return [location.hash === before, input.checked].join(" ");
    }));
  run("a label that loses its control during the click", () =>
    holding("<a href='#label-link-4' id=a><label id=l><span id=s>text</span><input type=checkbox id=c></label></a>",
      ($) => {
        const input = $("c");
        $("l").addEventListener("click", () => input.remove(), {once: true});
        $("s").click();
        return [location.hash, input.checked].join(" ");
      }));
  run("a label inside a summary", () =>
    holding("<details id=d><summary><label id=l><span id=s>t</span><input type=checkbox id=c></label></summary>" +
      "</details><details id=e><summary><label><span id=t>t</span></label></summary></details>", ($) => {
      $("s").click();
      $("t").click();
      return [$("c").checked, $("d").open, $("e").open].join(" ");
    }));
  run("nested labels", () =>
    holding("<label id=o for=c1><label id=i for=c2><span id=s>s</span></label><span id=t>t</span></label>" +
      "<input type=checkbox id=c1><input type=checkbox id=c2>", ($) => {
      $("s").click();
      const inner = [$("c1").checked, $("c2").checked].join("/");
      $("t").click();
      const outer = [$("c1").checked, $("c2").checked].join("/");
      $("i").click();
      return [inner, outer, [$("c1").checked, $("c2").checked].join("/")].join(" ");
    }));
  run("a control that clicks its label again", () =>
    holding("<label id=l for=c>text</label><input type=checkbox id=c>", ($) => {
      const clicks = count($("c"));
      const labelClicks = count($("l"));
      $("c").addEventListener("click", () => $("l").click(), {once: true});
      $("l").click();
      return [clicks(), labelClicks(), $("c").checked].join(" ");
    }));
  run("labels of buttons and inputs that act", () =>
    holding("<form id=f><input id=v value=a><label id=lr for=r>r</label><input type=reset id=r>" +
      "<label id=lb for=b>b</label><button type=reset id=b>b</button></form>" +
      "<label id=lp for=p>p</label><button id=p popovertarget=q></button><div id=q popover></div>" +
      "<label id=lc for=cmd>c</label><button id=cmd commandfor=t command=--x></button><div id=t></div>" +
      "<label id=lx>x<input type=radio name=x id=x1></label><label id=ly>y<input type=radio name=x id=y1 checked>" +
      "</label>", ($) => {
      const results = [];
      for (const id of ["lr", "lb"]) {
        $("v").value = "changed";
        $(id).click();
        results.push($("v").value);
      }
      $("lp").click();
      results.push($("q").matches(":popover-open"));
      $("q").hidePopover();
      let command = "";
      $("t").addEventListener("command", (e) => {
        command = e.command + "," + named(e.source);
      });
      $("lc").click();
      results.push(command);
      $("lx").click();
      results.push($("x1").checked, $("y1").checked);
      return results.join(" ");
    }));
  run("a label of a form-associated custom element", () => {
    customElements.define("label-face", class extends HTMLElement {
      static formAssociated = true;
      constructor() {
        super();
        this.internals = this.attachInternals();
      }
    });
    return holding("<label id=l>text<label-face id=f></label-face></label>", ($) => {
      const clicks = count($("f"));
      $("l").click();
      return [clicks(), $("f").internals.labels.length].join(" ");
    });
  });
  run("a label of a control through a reference target", () =>
    holding("<label id=l for=host>text</label><div id=host></div>", ($) => {
      const root = $("host").attachShadow({mode: "open", referenceTarget: "in"});
      root.innerHTML = "<input type=checkbox id=in>";
      const events = [];
      watchClicks(events, root.getElementById("in"));
      watchClicks(events, $("host"));
      $("l").click();
      return [events.join(" "), root.getElementById("in").checked, named($("l").control)].join(" ");
    }));
  run("a label in a shadow tree", () =>
    holding("<div id=host></div>", ($) => {
      const root = $("host").attachShadow({mode: "open"});
      root.innerHTML = "<label id=l for=c><span id=s>s</span></label><input type=checkbox id=c>";
      root.getElementById("s").click();
      return root.getElementById("c").checked;
    }));
  run("events of a label's click in order", () =>
    holding("<label id=l for=c><span id=s>text</span></label><input type=checkbox id=c>", ($) => {
      const events = [];
      for (const type of ["click", "input", "change", "DOMActivate"]) {
        document.addEventListener(type, (e) => events.push(type + ":" + named(e.target)), {capture: true});
      }
      $("s").click();
      return events.join(" ");
    }));
  run("a label of a select and of a textarea", () =>
    holding("<label id=a>a<select id=s></select></label><label id=b for=t>b</label><textarea id=t></textarea>",
      ($) => {
        const clicks = [count($("s")), count($("t"))];
        $("a").click();
        $("b").click();
        return clicks.map((f) => f()).join("");
      }));

  return JSON.stringify(cases);
})();
