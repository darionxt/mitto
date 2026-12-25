// The focusing steps of dialogs, popovers and constraint validation in a Page that a Session opened at an empty page,
// which tests/test_page_focus_steps.py runs and compares with what Chrome 157 gave for the same script on the same
// page, in tests/data/focus_steps_cases.json: what show(), showModal() and close() of a dialog focus, the inertness of
// a modal dialog, what showPopover() and hidePopover() focus, and the focus that reportValidity() and a form's
// submission give the first invalid control. Its value is a promise of the record as JSON, each case's value or
// error by name. Its cases run once the page has loaded and has the focus, so they keep the focus events whose target
// is the window. The autofocus pages of tests/test_page_focus_steps.py keep none: Chrome fires the window's own focus
// as the tab takes the focus at load, which comes before the page's steps or after them.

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
  const run = async (name, f) => {
    try {
      cases[name] = show(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const named = (target) => {
    if (target === null) return "null";
    if (target === undefined) return "undefined";
    if (target === window) return "window";
    if (target.nodeType === Node.DOCUMENT_NODE) return "document";
    if (target.nodeType === Node.DOCUMENT_FRAGMENT_NODE) return "root:" + named(target.host);
    return target.id || target.nodeName;
  };
  const TYPES = ["focus", "blur", "focusin", "focusout"];
  // Writes each focus event at `target` into `events`, capturing, until the returned function stops it.
  const watch = (events, target) => {
    const listener = (e) => events.push(e.type + ">" + named(e.target));
    for (const type of TYPES) target.addEventListener(type, listener, true);
    return () => {
      for (const type of TYPES) target.removeEventListener(type, listener, true);
    };
  };
  const frames = () =>
    new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(resolve, 0))));
  // The element that has the focus, followed into the shadow roots that hold it.
  const active = () => {
    const chain = [];
    for (let root = document; root; ) {
      const element = root.activeElement;
      chain.push(named(element));
      root = element && element.shadowRoot && element.shadowRoot.activeElement ? element.shadowRoot : null;
    }
    return chain.join("/");
  };
  // A fixture of `markup` in the document, whose focus events `f` sees in `events` until it goes. The focus leaves
  // first, unseen, and an open dialog or popover closes.
  const holding = async (markup, f) => {
    const div = document.createElement("div");
    div.id = "fixture";
    div.innerHTML = markup;
    document.body.appendChild(div);
    const $ = (id) => div.querySelector("#" + id);
    const events = [];
    const stop = watch(events, window);
    try {
      return await f($, events, div);
    } finally {
      stop();
      for (const dialog of div.querySelectorAll("dialog[open]")) dialog.close();
      for (const popover of div.querySelectorAll(":popover-open")) {
        if (popover.matches(":popover-open")) popover.hidePopover();
      }
      if (document.activeElement && document.activeElement !== document.body) document.activeElement.blur();
      div.remove();
      await frames();
    }
  };

  await run("show() focuses the first element that can have the focus", () =>
    holding("<dialog id=d><span>t</span><div id=n tabindex=-1></div><input id=a><button id=b>b</button></dialog>",
      ($, events) => {
        $("d").show();
        const shown = active();
        $("d").close();
        return [shown, active(), ...events];
      }));

  await run("show() prefers an element with autofocus", () =>
    holding("<dialog id=d><input id=a><button id=b autofocus>b</button></dialog>", ($, events) => {
      $("d").show();
      return [active(), ...events];
    }));

  await run("show() of a dialog with nothing to focus takes the focus away", () =>
    holding("<button id=o>o</button><dialog id=d><span>t</span></dialog>", ($, events) => {
      $("o").focus();
      $("d").show();
      const shown = active();
      $("d").close();
      return [shown, active(), ...events];
    }));

  await run("show() of a dialog with a tabindex and nothing inside focuses the dialog", () =>
    holding("<dialog id=d tabindex=-1><span>t</span></dialog>", ($, events) => {
      $("d").show();
      return [active(), ...events];
    }));

  await run("show() skips what a dialog inside holds", () =>
    holding("<dialog id=d><dialog id=inner open><button id=x>x</button></dialog><button id=y>y</button></dialog>",
      ($) => {
        $("d").show();
        return active();
      }));

  await run("show() looks into a shadow tree in the flat tree", () =>
    holding("<dialog id=d><div id=host><span id=light>l</span></div><button id=after>a</button></dialog>", ($) => {
      const root = $("host").attachShadow({ mode: "open" });
      root.innerHTML = "<button id=inner>i</button><slot></slot>";
      $("d").show();
      return active();
    }));

  await run("show() of a dialog that is not in the document focuses nothing", () =>
    holding("<button id=o>o</button>", ($, events) => {
      $("o").focus();
      const dialog = document.createElement("dialog");
      dialog.innerHTML = "<button>b</button>";
      dialog.show();
      return [dialog.open, active(), ...events];
    }));

  await run("showModal() and close() give the focus back", () =>
    holding("<button id=o>o</button><dialog id=d><input id=a></dialog>", ($, events) => {
      $("o").focus();
      events.length = 0;
      $("d").showModal();
      const shown = active();
      $("d").close();
      return [shown, active(), ...events];
    }));

  await run("close() of a dialog gives the focus back only if it was modal or holds the focus", () =>
    holding("<button id=o>o</button><button id=p>p</button><dialog id=d><input id=a></dialog>", ($) => {
      $("o").focus();
      $("d").show();
      const shown = active();
      $("p").focus();
      $("d").close();
      const outside = active();
      $("o").focus();
      $("d").show();
      $("d").close();
      return [shown, outside, active()];
    }));

  await run("a listener of the focus that close() gives back", () =>
    holding("<button id=o>o</button><button id=p>p</button><dialog id=d><input id=a></dialog>", ($, events) => {
      $("o").focus();
      $("d").showModal();
      $("o").addEventListener("focus", () => $("p").focus(), { once: true });
      events.length = 0;
      $("d").close();
      return [active(), $("d").open, ...events];
    }));

  await run("showModal() makes the rest of the document inert", () =>
    holding(
      "<button id=o>o</button><dialog id=d><input id=a><div inert><button id=i>i</button></div></dialog>",
      ($) => {
        $("d").showModal();
        const results = [active(), $("d").matches(":modal")];
        for (const id of ["o", "i", "a"]) {
          $(id).focus();
          results.push(id + ":" + active());
        }
        $("d").close();
        $("o").focus();
        results.push(active());
        return results;
      }));

  await run("a modal dialog escapes the inertness of its parent, but not its own", () =>
    holding(
      "<div inert><dialog id=d1><input id=a1></dialog><dialog id=d2 inert><input id=a2></dialog>" +
        "<dialog id=d3 style=interactivity:inherit><input id=a3></dialog></div>",
      ($) => {
        const results = [];
        for (const n of [1, 2, 3]) {
          $("d" + n).showModal();
          results.push(active());
          $("a" + n).focus();
          results.push(active());
          $("d" + n).close();
        }
        return results;
      }));

  await run("the modal dialog that opened last is the one that is not inert", () =>
    holding("<dialog id=d1><input id=a1></dialog><dialog id=d2><input id=a2></dialog>", ($) => {
      $("d1").showModal();
      $("d2").showModal();
      const results = [active()];
      $("a1").focus();
      results.push(active());
      $("d2").close();
      results.push(active());
      $("a1").focus();
      results.push(active());
      return results;
    }));

  await run("a modal dialog that leaves the document", () =>
    holding("<button id=o>o</button><dialog id=d><input id=a></dialog>", ($, events) => {
      const dialog = $("d");
      $("o").focus();
      dialog.showModal();
      events.length = 0;
      dialog.remove();
      const removed = [active(), dialog.open, document.querySelector(":modal")];
      $("o").focus();
      return [...removed, active(), ...events];
    }));

  await run("a modal dialog in a frame makes nothing outside its document inert", () =>
    holding("<button id=o>o</button><iframe id=f></iframe>", ($) => {
      const inner = $("f").contentDocument;
      inner.body.innerHTML = "<button id=i>i</button><dialog id=d><input id=a></dialog>";
      inner.getElementById("d").showModal();
      const results = [active(), named(inner.activeElement)];
      for (const element of [$("o"), inner.getElementById("i"), inner.getElementById("a")]) {
        element.focus();
        results.push(active(), named(inner.activeElement));
      }
      return results;
    }));

  await run("a frame beside a modal dialog", () =>
    holding("<iframe id=f></iframe><dialog id=d><input id=a></dialog>", ($) => {
      const inner = $("f").contentDocument;
      inner.body.innerHTML = "<button id=i>i</button>";
      $("d").showModal();
      const results = [active()];
      $("f").focus();
      results.push(active());
      inner.getElementById("i").focus();
      return [...results, active(), named(inner.activeElement)];
    }));

  await run("showPopover() focuses its autofocus element and hidePopover() gives the focus back", () =>
    holding("<button id=o>o</button><div id=p popover><input id=a><input id=b autofocus></div>", ($, events) => {
      $("o").focus();
      events.length = 0;
      $("p").showPopover();
      const shown = active();
      $("p").hidePopover();
      return [shown, active(), ...events];
    }));

  await run("showPopover() without autofocus leaves the focus", () =>
    holding("<button id=o>o</button><div id=p popover><input id=a></div>", ($, events) => {
      $("o").focus();
      events.length = 0;
      $("p").showPopover();
      return [active(), ...events];
    }));

  await run("a popover with autofocus takes the focus itself", () =>
    holding("<div id=p popover tabindex=0 autofocus><input id=a autofocus></div>", ($) => {
      $("p").showPopover();
      return active();
    }));

  await run("hidePopover() gives the focus back only if it is in the popover", () =>
    holding("<button id=o>o</button><button id=q>q</button><div id=p popover><input id=a autofocus></div>", ($) => {
      $("o").focus();
      $("p").showPopover();
      $("q").focus();
      $("p").hidePopover();
      return active();
    }));

  await run("only the first popover of the stack gives the focus back", () =>
    holding(
      "<button id=o>o</button><div id=p1 popover><input id=a1 autofocus>" +
        "<div id=p2 popover><input id=a2 autofocus></div></div>",
      ($) => {
        $("o").focus();
        $("p1").showPopover();
        const first = active();
        $("p2").showPopover();
        const second = active();
        $("p1").hidePopover();
        return [first, second, active()];
      }));

  await run("a manual popover gives no focus back", () =>
    holding("<button id=o>o</button><div id=p popover=manual><input id=a autofocus></div>", ($) => {
      $("o").focus();
      $("p").showPopover();
      const shown = active();
      $("p").hidePopover();
      return [shown, active()];
    }));

  await run("a popover whose type changes gives the focus back", () =>
    holding("<button id=o>o</button><div id=p popover><input id=a autofocus></div>", ($) => {
      $("o").focus();
      $("p").showPopover();
      const shown = active();
      $("p").setAttribute("popover", "manual");
      return [shown, active(), $("p").matches(":popover-open")];
    }));

  await run("a popover that leaves the document gives no focus back", () =>
    holding("<button id=o>o</button><div id=p popover><input id=a autofocus></div>", ($) => {
      $("o").focus();
      $("p").showPopover();
      $("p").remove();
      return active();
    }));

  await run("a listener of the focus that hides the popover as it shows", () =>
    holding("<button id=o>o</button><div id=p popover><input id=a autofocus></div>", async ($, events) => {
      const toggles = [];
      for (const type of ["beforetoggle", "toggle"]) {
        $("p").addEventListener(type, (e) => toggles.push(`${type}:${e.oldState}>${e.newState}`));
      }
      $("a").addEventListener("focus", () => $("p").hidePopover(), { once: true });
      $("o").focus();
      events.length = 0;
      $("p").showPopover();
      const shown = [active(), $("p").matches(":popover-open")];
      await frames();
      return [...shown, active(), ...toggles, ...events];
    }));

  await run("a listener of the focus that moves the popover to a frame, which then goes", () =>
    holding("<div id=p popover=manual><input id=a autofocus></div><iframe id=f></iframe>", async ($, events, div) => {
      const popover = $("p");
      const frame = $("f");
      const toggles = [];
      popover.addEventListener("toggle", (e) => toggles.push(`${e.oldState}>${e.newState}`));
      $("a").addEventListener("focus", () => frame.contentDocument.body.append(popover), { once: true });
      popover.showPopover();
      const moved = popover.ownerDocument !== document;
      div.append(popover);
      frame.remove();
      await frames();
      return [moved, popover.matches(":popover-open"), ...toggles];
    }));

  await run("a dialog that shows as a popover runs the dialog focusing steps", () =>
    holding(
      "<button id=o>o</button><dialog id=d popover><div id=n tabindex=-1></div><button id=b>b</button></dialog>",
      ($) => {
        $("o").focus();
        $("d").showPopover();
        const shown = active();
        $("d").hidePopover();
        return [shown, active()];
      }));

  await run("a command that shows and hides a popover", () =>
    holding(
      "<button id=c commandfor=p command=toggle-popover>c</button><div id=p popover><input id=a autofocus></div>",
      ($) => {
        $("c").focus();
        $("c").click();
        const shown = active();
        $("c").click();
        return [shown, active()];
      }));

  await run("reportValidity() of a control focuses it", () =>
    holding("<button id=o>o</button><input id=a required><input id=b>", ($, events) => {
      $("o").focus();
      events.length = 0;
      return [$("b").reportValidity(), active(), $("a").reportValidity(), active(), ...events];
    }));

  await run("reportValidity() of a control whose invalid event is canceled focuses nothing", () =>
    holding("<button id=o>o</button><input id=a required>", ($) => {
      $("o").focus();
      $("a").addEventListener("invalid", (e) => e.preventDefault());
      return [$("a").reportValidity(), active()];
    }));

  await run("reportValidity() of a form focuses its first invalid control that can have the focus", () =>
    holding(
      "<form id=f><input id=h name=hidden-control required style=display:none>" +
        "<input id=c name=canceled required><input id=a name=first required><input id=b required></form>",
      ($) => {
        const invalid = [];
        $("f").addEventListener("invalid", (e) => invalid.push(named(e.target)), true);
        $("c").addEventListener("invalid", (e) => e.preventDefault());
        return [$("f").reportValidity(), active(), ...invalid];
      }));

  await run("requestSubmit() focuses the first invalid control and submits nothing", () =>
    holding("<form id=f><input id=a name=only required><button id=s>s</button></form>", ($) => {
      let submitted = false;
      $("f").addEventListener("submit", (e) => {
        submitted = true;
        e.preventDefault();
      });
      $("f").requestSubmit();
      return [submitted, active()];
    }));

  await run("a form whose invalid controls can't have the focus", () =>
    holding(
      "<form id=f><input id=h1 name=first-hidden required hidden><select id=h2 name=second-hidden required " +
        "style=visibility:hidden><option value=''></option></select></form>",
      ($) => [$("f").reportValidity(), active()]));

  await run("a listener of the focus that moves the form to a document without a window", () =>
    holding(
      "<form id=f><input id=a name=focused required></form>" +
        "<input id=h name=left-behind form=f required style=display:none>",
      ($) => {
        const form = $("f");
        const other = document.implementation.createHTMLDocument();
        $("a").addEventListener("focus", () => other.body.append(form), { once: true });
        return [form.reportValidity(), form.ownerDocument === other, active()];
      }));

  await run("the validation anchor of a form-associated custom element", () => {
    if (!customElements.get("anchored-control")) {
      customElements.define(
        "anchored-control",
        class extends HTMLElement {
          static formAssociated = true;
          constructor() {
            super();
            this.internals = this.attachInternals();
            this.attachShadow({ mode: "open" }).innerHTML = "<input id=inner>";
          }
        });
    }
    return holding("<form id=f><anchored-control id=c name=anchored></anchored-control></form>", ($) => {
      const control = $("c");
      control.internals.setValidity({ valueMissing: true }, "Fill it", control.shadowRoot.getElementById("inner"));
      return [$("f").reportValidity(), active()];
    });
  });

  await run("an invalid custom element that delegates its focus", () => {
    if (!customElements.get("delegating-control")) {
      customElements.define(
        "delegating-control",
        class extends HTMLElement {
          static formAssociated = true;
          constructor() {
            super();
            this.internals = this.attachInternals();
            this.attachShadow({ mode: "open", delegatesFocus: true }).innerHTML = "<span>s</span><input id=inner>";
          }
        });
    }
    return holding("<delegating-control id=c name=delegating></delegating-control>", ($) => {
      const control = $("c");
      control.internals.setValidity({ customError: true }, "Wrong");
      return [control.internals.reportValidity(), active()];
    });
  });

  return JSON.stringify(cases);
})()
