// Focus in a Page that a Session opened at an empty page, which tests/test_page_focus.py runs and compares with what
// Chrome 157 gave for the same script on the same page, in tests/data/focus_cases.json: focus(), blur(),
// activeElement and hasFocus(), the focus events and their order, which elements can have the focus, shadow trees and
// delegatesFocus, what removal, a move, an attribute and a style do to the focused element, :focus, :focus-visible
// and :focus-within, labels, select(), editing hosts and the focus of frames. Its value is a promise of the record as
// JSON, each case's value or error by name.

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
  const isWindow = (target) => Object.prototype.toString.call(target) === "[object Window]";
  const named = (target) => {
    if (target === null) return "null";
    if (target === undefined) return "undefined";
    if (target === window) return "window";
    if (isWindow(target)) return "frame-window";
    if (target.nodeType === Node.DOCUMENT_NODE) return target === document ? "document" : "frame-document";
    if (target.nodeType === Node.DOCUMENT_FRAGMENT_NODE) return "root:" + named(target.host);
    return target.id || target.nodeName;
  };
  const describe = (e) =>
    e.type + "@" + named(e.currentTarget) + ">" + named(e.target) + "(" +
    [named(e.relatedTarget), e.bubbles, e.cancelable, e.composed, e.isTrusted, e.eventPhase,
      Object.prototype.toString.call(e), named(e.view), e.detail, e.sourceCapabilities].join(",") + ")";
  const TYPES = ["focus", "blur", "focusin", "focusout", "DOMFocusIn", "DOMFocusOut"];
  // Writes each focus event at `targets` into `events`, capturing, until the returned function stops it.
  const watch = (events, ...targets) => {
    const listener = (e) => events.push(describe(e));
    for (const target of targets) for (const type of TYPES) target.addEventListener(type, listener, true);
    return () => {
      for (const target of targets) for (const type of TYPES) target.removeEventListener(type, listener, true);
    };
  };
  const frames = () =>
    new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(resolve, 0))));
  // A fixture of `markup` in the document, whose focus events `f` sees in `events` until it goes. The focus leaves
  // first, unseen.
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
      if (document.activeElement && document.activeElement !== document.body) document.activeElement.blur();
      div.remove();
    }
  };
  const active = () => named(document.activeElement);
  const matching = (div, selector) => [...div.querySelectorAll(selector)].map(named).join(" ") || "none";

  await run("nothing has the focus at first", () => [active(), document.hasFocus(), document.querySelector(":focus")]);

  await run("focus() and blur() of buttons", () =>
    holding("<button id=a>a</button><button id=b>b</button>", ($, events) => {
      $("a").focus();
      const first = active();
      $("b").focus();
      const second = active();
      $("b").blur();
      return [first, second, active(), document.hasFocus(), ...events];
    }));

  await run("focus() of the element that has it fires nothing", () =>
    holding("<input id=a>", ($, events) => {
      $("a").focus();
      events.length = 0;
      $("a").focus();
      $("a").focus({ preventScroll: true });
      return [active(), events.length];
    }));

  await run("blur() of an element without the focus does nothing", () =>
    holding("<button id=a>a</button><button id=b>b</button>", ($, events) => {
      $("a").focus();
      events.length = 0;
      $("b").blur();
      document.body.blur();
      window.blur();
      return [active(), events.length];
    }));

  await run("focus() of elements that can't have it", () =>
    holding(
      "<div id=div>d</div><button id=disabled disabled>b</button><div id=none style=display:none tabindex=0></div>" +
        "<input id=hidden type=hidden><a id=anchor>a</a><span id=invisible style=visibility:hidden tabindex=0>s</span>" +
        "<div id=inert inert><button id=in-inert>i</button></div><fieldset disabled><input id=in-fieldset></fieldset>" +
        "<select><option id=option>o</option></select>",
      ($, events) => {
        const results = [];
        for (const id of ["div", "disabled", "none", "hidden", "anchor", "invisible", "in-inert", "in-fieldset",
          "option"]) {
          $(id).focus();
          results.push(id + ":" + active());
        }
        return [...results, events.length];
      }));

  await run("focus() of elements that can have it", () =>
    holding(
      "<a id=link href=#x>l</a><div id=tabindex tabindex=-1>t</div><textarea id=textarea></textarea>" +
        "<select id=select></select><details open><summary id=summary>s</summary></details>" +
        "<video id=video controls></video><dialog id=dialog open>d</dialog><div id=editable contenteditable>e</div>" +
        "<iframe id=frame></iframe><output id=output tabindex=0>o</output>",
      ($) =>
        ["link", "tabindex", "textarea", "select", "summary", "video", "dialog", "editable", "frame", "output"].map(
          (id) => {
            $(id).focus();
            return id + ":" + active();
          })));

  // HTMLMediaElement::IsFocusableState() asks neither the style nor whether the element is inert.
  await run("focus() of media elements that are hidden or inert", () =>
    holding(
      "<video id=inert controls inert></video><video id=none controls style=display:none></video>" +
        "<video id=tabindex tabindex=0 inert></video><video id=bare></video><video id=shown controls></video>",
      async ($) => {
        const results = [];
        const look = async (id) => {
          const now = active();
          await frames();
          results.push(`${id}:${now}/${active()}`);
        };
        for (const id of ["inert", "none", "tabindex", "bare"]) {
          $(id).focus();
          await look(id);
        }
        $("shown").focus();
        $("shown").style.display = "none";
        $("shown").inert = true;
        await look("shown");
        return results;
      }));

  await run("focus() of an element outside the document", () => {
    const button = document.createElement("button");
    button.focus();
    const other = new DOMParser().parseFromString("<button id=b>b</button>", "text/html");
    other.getElementById("b").focus();
    return [active(), named(other.activeElement), other.hasFocus()];
  });

  await run("a blur listener that moves the focus", () =>
    holding("<button id=a>a</button><button id=b>b</button><button id=c>c</button>", ($, events) => {
      $("a").focus();
      $("a").addEventListener("blur", () => $("c").focus(), { once: true });
      $("b").focus();
      return [active(), ...events];
    }));

  await run("a focus listener that moves the focus", () =>
    holding("<button id=a>a</button><button id=b>b</button>", ($, events) => {
      $("a").addEventListener("focus", () => $("b").focus(), { once: true });
      $("a").focus();
      return [active(), ...events];
    }));

  await run("a focusout listener that blurs", () =>
    holding("<button id=a>a</button><button id=b>b</button>", ($, events) => {
      $("a").focus();
      $("a").addEventListener("focusout", () => $("a").blur(), { once: true });
      $("b").focus();
      return [active(), ...events];
    }));

  await run("legacy focus events have listeners", () =>
    holding("<button id=a>a</button><button id=b>b</button>", ($, events) => {
      const legacy = [];
      for (const type of ["DOMFocusIn", "DOMFocusOut"]) {
        $("a").addEventListener(type, (e) => legacy.push(describe(e)));
        $("b").addEventListener(type, (e) => legacy.push(describe(e)));
      }
      $("a").focus();
      $("b").focus();
      return [...legacy, events.length];
    }));

  await run("activeElement and :focus with shadow trees", () =>
    holding("<div id=open></div><div id=closed></div>", ($, events, div) => {
      const open = $("open").attachShadow({ mode: "open" });
      open.innerHTML = "<button id=inner>i</button><div id=nested></div>";
      const closed = $("closed").attachShadow({ mode: "closed" });
      closed.innerHTML = "<span><input id=deep></span>";
      const nested = open.getElementById("nested").attachShadow({ mode: "open" });
      nested.innerHTML = "<button id=deepest>d</button>";
      const results = [];
      for (const [name, element] of [["inner", open.getElementById("inner")], ["deep", closed.getElementById("deep")],
        ["deepest", nested.getElementById("deepest")]]) {
        element.focus();
        results.push(name + ":" + [active(), named(open.activeElement), named(closed.activeElement),
          named(nested.activeElement), matching(div, ":focus"), matching(div, ":focus-within"),
          element.matches(":focus"), open.querySelector(":focus-within") ? named(open.querySelector(":focus-within"))
            : "none"].join(","));
      }
      return [...results, ...events];
    }));

  await run("focus events across shadow boundaries", () =>
    holding("<div id=host></div><button id=outside>o</button>", ($, events) => {
      const root = $("host").attachShadow({ mode: "open" });
      root.innerHTML = "<button id=one>1</button><button id=two>2</button>";
      const stop = watch(events, root);
      root.getElementById("one").focus();
      root.getElementById("two").focus();
      $("outside").focus();
      stop();
      return events;
    }));

  await run("delegatesFocus", () =>
    holding("<div id=host></div><div id=empty></div><div id=auto></div>", ($, events, div) => {
      const root = $("host").attachShadow({ mode: "open", delegatesFocus: true });
      root.innerHTML = "<span>s</span><input id=first disabled><input id=second><input id=third>";
      $("empty").attachShadow({ mode: "open", delegatesFocus: true }).innerHTML = "<span>no</span>";
      const auto = $("auto").attachShadow({ mode: "open", delegatesFocus: true });
      auto.innerHTML = "<input id=plain><input id=chosen autofocus>";
      const results = [];
      $("host").focus();
      results.push(named(root.activeElement), active(), $("host").matches(":focus"),
        $("host").matches(":focus-visible"), root.getElementById("second").matches(":focus-visible"));
      root.getElementById("third").focus();
      $("host").focus();
      results.push(named(root.activeElement));
      $("empty").focus();
      results.push(active());
      $("auto").focus();
      results.push(named(auto.activeElement), matching(div, ":focus"));
      return [...results, ...events];
    }));

  await run("removal of the focused element", () =>
    holding("<div id=parent><button id=a>a</button></div><button id=b>b</button>", ($, events) => {
      $("a").focus();
      events.length = 0;
      const a = $("a");
      a.remove();
      return [active(), a.matches(":focus"), $("parent").matches(":focus-within"), ...events];
    }));

  await run("removal of an ancestor of the focused element", () =>
    holding("<div id=parent><span><input id=a></span></div><div id=other><input id=b></div>", ($, events, div) => {
      $("a").focus();
      events.length = 0;
      $("parent").remove();
      const after = [active(), matching(div, ":focus-within")];
      $("b").focus();
      events.length = 0;
      $("other").textContent = "";
      after.push(active());
      return [...after, ...events];
    }));

  await run("removal by innerHTML, replaceWith and replaceChildren", () =>
    holding("<div id=one><input id=a></div><div id=two><input id=b></div><div id=three><input id=c></div>",
      ($, events) => {
        const results = [];
        $("a").focus();
        $("one").innerHTML = "x";
        results.push(active());
        $("b").focus();
        $("b").replaceWith("y");
        results.push(active());
        $("c").focus();
        $("three").replaceChildren();
        results.push(active());
        return [...results, ...events];
      }));

  await run("insertion of the focused element elsewhere", () =>
    holding("<div id=from><input id=a></div><div id=to></div>", ($, events, div) => {
      $("a").focus();
      events.length = 0;
      $("to").appendChild($("a"));
      return [active(), matching(div, ":focus-within"), ...events];
    }));

  await run("a blur listener that moves the child that removeChild() removes", () =>
    holding("<div id=from><input id=a></div><div id=to></div>", ($, events) => {
      $("a").focus();
      $("a").addEventListener("blur", () => $("to").appendChild($("a")), { once: true });
      let thrown = "none";
      try {
        $("from").removeChild($("a"));
      } catch (e) {
        thrown = e.name + ": " + e.message;
      }
      return [thrown, named($("a").parentNode), active()];
    }));

  await run("a blur listener that removes the child that removeChild() removes", () =>
    holding("<div id=from><input id=a></div>", ($) => {
      const a = $("a");
      a.focus();
      a.addEventListener("blur", () => a.remove(), { once: true });
      let thrown = "none";
      try {
        $("from").removeChild(a);
      } catch (e) {
        thrown = e.name + ": " + e.message;
      }
      return [thrown, named(a.parentNode), active()];
    }));

  await run("insertion of the focused element with other nodes", () =>
    holding("<div id=from><input id=a></div><div id=to><input id=b></div>", ($, events, div) => {
      const results = [];
      $("a").focus();
      $("to").append($("a"), "x");
      results.push(active(), matching(div, ":focus-within"), $("to").childNodes.length);
      $("a").focus();
      $("from").replaceChildren("y", $("a"));
      results.push(active(), matching(div, ":focus-within"), $("from").childNodes.length);
      return [...results, ...events];
    }));

  await run("a blur listener that moves a node that append() takes with others", () =>
    holding("<div id=from><input id=a></div><div id=to></div><div id=other></div>", ($) => {
      $("a").focus();
      $("a").addEventListener("blur", () => $("other").append($("a")), { once: true });
      let thrown = "nothing";
      try {
        $("to").append($("a"), "x");
      } catch (e) {
        thrown = e.name + ": " + e.message;
      }
      return [thrown, named($("a").parentNode), $("to").childNodes.length, active()];
    }));

  await run("a blur listener that puts the parent into what replaceChildren() inserts", () =>
    holding("<div id=parent><input id=a></div><div id=new></div>", ($) => {
      const parent = $("parent");
      const replacement = $("new");
      $("a").focus();
      $("a").addEventListener("blur", () => replacement.append(parent), { once: true });
      let thrown = "nothing";
      try {
        parent.replaceChildren(replacement);
      } catch (e) {
        thrown = e.name + ": " + e.message;
      }
      return [thrown, parent.childNodes.length, named(parent.parentNode), named(replacement.parentNode), active()];
    }));

  await run("a blur listener that removes the frame that takes the focus", () =>
    holding("<input id=a><iframe id=f></iframe><iframe id=g></iframe>", ($) => {
      const results = [];
      const window_ = $("f").contentWindow;
      $("a").focus();
      $("a").addEventListener("blur", () => $("f").remove(), { once: true });
      window_.focus();
      results.push(active(), document.hasFocus());
      const inner = $("g").contentDocument;
      inner.body.innerHTML = "<button id=i>i</button>";
      const button = inner.getElementById("i");
      $("a").focus();
      $("a").addEventListener("blur", () => $("g").remove(), { once: true });
      button.focus();
      results.push(active(), document.hasFocus(), named(inner.activeElement));
      $("a").focus();
      results.push(active(), document.hasFocus());
      return results;
    }));

  await run("a blur listener that focuses an element of the subtree being removed", () =>
    holding("<div id=p><input id=a><input id=b></div>", async ($, events, div) => {
      const results = [];
      const [p, a, b] = [$("p"), $("a"), $("b")];
      a.focus();
      a.addEventListener("blur", () => b.focus(), { once: true });
      p.remove();
      results.push(active(), b.matches(":focus"), p.matches(":focus-within"));
      await frames();
      results.push(active(), b.matches(":focus"), p.matches(":focus-within"));
      div.append(p);
      results.push(active(), b.matches(":focus"), matching(div, ":focus-within"));
      return [...results, ...events];
    }));

  await run("a blur listener that disables the element that takes the focus", () =>
    holding("<style>#p:focus-within { opacity: 0.5 }</style><div id=p><button id=a>a</button><button id=b>b</button>" +
      "</div>", async ($, events, div) => {
      const results = [];
      const look = () =>
        results.push(active(), matching(div, ":focus-within"), div.matches(":focus-within"),
          getComputedStyle($("p")).opacity);
      $("a").focus();
      $("a").addEventListener("blur", () => ($("b").disabled = true), { once: true });
      $("b").focus();
      look();
      await frames();
      look();
      $("a").focus();
      $("a").blur();
      look();
      return results;
    }));

  await run("a blur listener that keeps the focus from a frame", () =>
    holding("<input id=a><input id=b><iframe id=f></iframe>", ($) => {
      const results = [];
      const inner = $("f").contentDocument;
      inner.body.innerHTML = "<button id=i>i</button>";
      $("a").focus();
      $("a").addEventListener("blur", () => $("b").focus(), { once: true });
      inner.getElementById("i").focus();
      results.push(active(), document.hasFocus(), inner.hasFocus(), named(inner.activeElement),
        $("b").matches(":focus"));
      $("a").focus();
      results.push(active(), inner.hasFocus(), named(inner.activeElement));
      return results;
    }));

  await run("moveBefore() of a shadow host and between shadow roots", () =>
    holding("<div id=from><div id=h></div></div><div id=to><div id=k></div></div>", ($, events, div) => {
      const results = [];
      const [h, k] = [$("h"), $("k")];
      const first = h.attachShadow({ mode: "open" });
      const second = k.attachShadow({ mode: "open" });
      first.innerHTML = "<input id=i>";
      const input = first.getElementById("i");
      const look = () =>
        results.push(active(), named(first.activeElement), named(second.activeElement), matching(div, ":focus"),
          matching(div, ":focus-within"));
      input.focus();
      look();
      $("to").moveBefore(h, null);
      look();
      input.blur();
      look();
      input.focus();
      events.length = 0;
      second.moveBefore(input, null);
      look();
      input.blur();
      look();
      return results;
    }));

  await run("window.focus() of a frame beside the one that has the focus", () =>
    holding("<input id=a><iframe id=f></iframe><iframe id=g></iframe>", ($) => {
      const results = [];
      const look = () =>
        results.push(active(), $("f").contentDocument.hasFocus(), $("g").contentDocument.hasFocus(),
          $("f").matches(":focus"), $("g").matches(":focus"));
      $("f").focus();
      look();
      $("g").contentWindow.focus();
      look();
      $("a").focus();
      look();
      return results;
    }));

  await run("a slot change of the focused element", () =>
    holding("<div id=h><input id=a slot=one></div>", async ($, events) => {
      const results = [];
      const root = $("h").attachShadow({ mode: "open" });
      root.innerHTML = "<div id=v><slot id=s name=one></slot></div><div id=w><slot id=t name=two></slot></div>";
      const look = () => results.push(active(), matching(root, ":focus-within"), $("h").matches(":focus-within"));
      $("a").focus();
      look();
      events.length = 0;
      $("a").slot = "two";
      look();
      await frames();
      look();
      $("a").blur();
      look();
      return [...results, ...events];
    }));

  // An embed's plugin comes after its layout, before its frame's load event.
  const embedding = async (policy, f) =>
    holding("<input id=a><iframe id=f></iframe>", async ($) => {
      const frame = $("f");
      await new Promise((resolve) => {
        frame.addEventListener("load", resolve, { once: true });
        frame.srcdoc = `<meta http-equiv="Content-Security-Policy" content="${policy}"><body>` +
          `<embed id=e type="application/x-unknown" src="/x">`;
      });
      const inner = frame.contentDocument;
      const result = await f(inner.getElementById("e"), () => named(inner.activeElement));
      $("a").focus();
      return result;
    });

  await run("an embed of a type that has no plugin", () =>
    embedding("img-src *", async (embed, focused) => {
      embed.focus();
      const results = [focused()];
      embed.blur();
      // The type becomes an image's, whose box is no plugin's.
      embed.type = "image/png";
      await frames();
      embed.focus();
      return [...results, focused()];
    }));

  await run("an embed that the policy blocks", () =>
    embedding("object-src 'none'", (embed, focused) => {
      embed.focus();
      return focused();
    }));

  await run("moveBefore() keeps the focus", () =>
    holding("<div id=from><div id=wrapper><input id=a></div></div><div id=to></div>", ($, events, div) => {
      $("a").focus();
      events.length = 0;
      $("to").moveBefore($("a"), null);
      const results = [active(), matching(div, ":focus-within")];
      $("from").moveBefore($("a"), null);
      results.push(matching(div, ":focus-within"));
      $("to").moveBefore($("from"), null);
      results.push(active(), matching(div, ":focus-within"));
      return [...results, ...events];
    }));

  await run("moveBefore() into an inert subtree", () =>
    holding("<div id=from><button id=a>a</button></div><div id=to inert></div>", async ($, events) => {
      $("a").focus();
      events.length = 0;
      $("to").moveBefore($("a"), null);
      const before = [active(), events.length];
      await frames();
      return [...before, active(), ...events];
    }));

  await run("attributes that leave the focused element without it", () =>
    holding("<div id=a tabindex=0>a</div><div id=b tabindex=0>b</div><button id=c>c</button><div id=d tabindex=0>d</div>",
      ($, events) => {
        const results = [];
        $("a").focus();
        $("a").removeAttribute("tabindex");
        results.push("tabindex removed:" + active());
        $("b").focus();
        $("b").tabIndex = -1;
        results.push("tabindex -1:" + active());
        $("c").focus();
        $("c").hidden = true;
        results.push("hidden:" + active());
        $("d").focus();
        $("d").setAttribute("tabindex", "x");
        results.push("tabindex x:" + active());
        return [...results, ...events];
      }));

  await run("a fieldset and an editing host that leave the focused element without it", () =>
    holding("<fieldset id=f><legend id=l><button id=a>a</button></legend><legend id=m>m</legend>" +
      "<button id=b>b</button></fieldset><div id=c contenteditable>c</div><div id=d contenteditable tabindex=0>d</div>",
      async ($, events) => {
        const results = [];
        const focusAndDo = (id, name, change) => {
          $(id).focus();
          change();
          results.push(name + ":" + active());
        };
        focusAndDo("b", "disabled", () => ($("f").disabled = true));
        focusAndDo("a", "text", () => $("f").append("text"));
        focusAndDo("a", "legend moved", () => $("f").moveBefore($("m"), $("l")));
        await frames();
        results.push("a frame after:" + active());
        $("m").remove();
        focusAndDo("a", "legend", () => $("f").prepend(document.createElement("legend")));
        $("l").previousSibling.remove();
        focusAndDo("a", "its own disabled", () => ($("a").disabled = true));
        $("f").append("text");
        results.push("text then:" + active());
        focusAndDo("c", "contenteditable", () => ($("c").contentEditable = "false"));
        focusAndDo("d", "contenteditable with tabindex", () => ($("d").contentEditable = "false"));
        return [...results, ...events];
      }));

  // Chrome's comes within each change, and a Page's within those that insert a node, else in the next frame.
  await run("a blur listener that takes a node out of the fieldset that changes", async () => {
    const isWhole = (parent) => {
      const nodes = [];
      for (let node = parent.firstChild; node; node = node.nextSibling) nodes.push(node);
      return nodes.length === parent.childNodes.length && (nodes.at(-1) ?? null) === parent.lastChild &&
        nodes.every((node, i) => node.parentNode === parent && node.previousSibling === (nodes[i - 1] ?? null));
    };
    const added = () => document.createElement("p");
    const results = [];
    for (const [name, change] of Object.entries({
      append: ($) => $("f").append(added()),
      insertBefore: ($) => $("f").insertBefore(added(), $("next")),
      replaceChild: ($) => $("f").replaceChild(added(), $("old")),
      replaceWith: ($) => $("old").replaceWith(added(), "text"),
      remove: ($) => $("old").remove(),
      normalize: ($) => $("f").normalize(),
      deleteContents: ($) => {
        const range = new Range();
        range.selectNode($("old"));
        range.deleteContents();
      },
    })) {
      await holding("<fieldset id=f><legend><button id=a>a</button></legend><i id=old>old</i><b id=next>next</b>" +
        "</fieldset><div id=elsewhere></div>", async ($) => {
          const next = $("next");
          if (name === "normalize") $("old").replaceWith("a", "b");
          $("a").focus();
          $("a").disabled = true;
          $("a").addEventListener("blur", () => $("elsewhere").append(next));
          try {
            change($);
          } catch (e) {
            // Chrome's replaceChild() finds that its next sibling has gone.
          }
          await frames();
          results.push([name, isWhole($("f")), isWhole($("elsewhere")), named(next.parentNode), active()].join(":"));
        });
    }
    return results;
  });

  await run("a link whose href goes", () =>
    holding("<a id=a href=#x>a</a><a id=b href=#y tabindex=0>b</a>", async ($, events) => {
      $("a").focus();
      $("a").removeAttribute("href");
      const results = [active()];
      await frames();
      results.push(active());
      $("b").focus();
      $("b").removeAttribute("href");
      await frames();
      results.push(active());
      return [...results, ...events];
    }));

  await run("styles that leave the focused element without it", () =>
    holding("<button id=a>a</button><button id=b>b</button><button id=c>c</button><div id=d><button id=e>e</button></div>",
      async ($, events) => {
        const results = [];
        for (const [id, change] of [["a", (e) => (e.style.display = "none")],
          ["b", (e) => (e.style.visibility = "hidden")], ["c", (e) => (e.disabled = true)],
          ["e", () => $("d").setAttribute("inert", "")]]) {
          $(id).focus();
          change($(id));
          const before = active();
          await frames();
          results.push(id + ":" + before + ":" + active());
        }
        return [...results, ...events];
      }));

  await run("a style change undone before the frame", () =>
    holding("<button id=a>a</button>", async ($, events) => {
      $("a").focus();
      $("a").style.display = "none";
      $("a").style.display = "";
      await frames();
      return [active(), events.length];
    }));

  await run(":focus-visible", () =>
    holding("<button id=a>a</button><input id=b><div id=c tabindex=0>c</div><textarea id=d></textarea>", ($) => {
      const results = [];
      for (const [id, options] of [["a", undefined], ["a", { focusVisible: false }], ["a", { focusVisible: true }],
        ["b", undefined], ["b", { focusVisible: false }], ["c", {}], ["d", undefined]]) {
        $(id).blur();
        $(id).focus(options);
        results.push(id + JSON.stringify(options ?? null) + ":" + $(id).matches(":focus-visible") + "," +
          $(id).matches(":focus"));
      }
      return results;
    }));

  await run("focus() of a label", () =>
    holding("<label id=a for=x>a</label><input id=x><label id=b><input id=y></label><label id=c tabindex=0>c</label>" +
      "<label id=d>d</label>", ($) =>
      ["a", "b", "c", "d"].map((id) => {
        $(id).focus();
        return id + ":" + active();
      })));

  await run("a label's click focuses its control", () =>
    holding("<label id=a for=x>a</label><input id=x><label id=b for=y>b</label><input id=y disabled>" +
      "<label id=c for=z>c</label><div id=z></div>", ($, events) => {
      const results = [];
      for (const [label, control] of [["a", "x"], ["b", "y"], ["c", "z"]]) {
        $(label).click();
        results.push(label + ":" + active() + "," + $(control).matches(":focus-visible"));
      }
      return [...results, ...events];
    }));

  await run("select() of a text field", () =>
    holding("<input id=a value=abc><textarea id=b>def</textarea>", async ($, events) => {
      const selects = [];
      for (const id of ["a", "b"]) $(id).addEventListener("select", (e) => selects.push(named(e.target)));
      $("a").select();
      const results = [active(), $("a").selectionStart, $("a").selectionEnd];
      $("b").setSelectionRange(1, 2);
      $("b").focus();
      results.push(active(), $("b").selectionStart, $("b").selectionEnd);
      await frames();
      return [...results, ...selects, ...events];
    }));

  await run("focus() of an editing host", () =>
    holding("<div id=a contenteditable>abc<b>d</b></div><div id=b tabindex=0>x</div>", ($) => {
      const selection = getSelection();
      selection.removeAllRanges();
      $("a").focus();
      const results = [active(), named(selection.anchorNode), selection.anchorOffset, selection.isCollapsed];
      selection.collapse($("a").lastChild, 1);
      $("b").focus();
      $("a").focus();
      results.push(named(selection.anchorNode), selection.anchorOffset);
      selection.removeAllRanges();
      return results;
    }));

  await run("the focus of frames", () =>
    holding("<iframe id=f></iframe><button id=b>b</button>", async ($, events) => {
      const frame = $("f");
      const inner = frame.contentDocument;
      inner.body.innerHTML = "<button id=i>i</button>";
      const stop = watch(events, frame.contentWindow);
      frame.contentWindow.focus();
      const results = [active(), named(inner.activeElement), document.hasFocus(), inner.hasFocus(),
        frame.matches(":focus"), frame.matches(":focus-within")];
      inner.getElementById("i").focus();
      results.push(active(), named(inner.activeElement), inner.getElementById("i").matches(":focus"));
      $("b").focus();
      results.push(active(), named(inner.activeElement), inner.hasFocus(),
        inner.getElementById("i").matches(":focus"));
      frame.focus();
      results.push(active(), inner.hasFocus());
      window.focus();
      results.push(active(), document.hasFocus(), inner.hasFocus());
      stop();
      return [...results, ...events];
    }));

  await run("the focus of a removed frame", () =>
    holding("<iframe id=f></iframe><button id=b>b</button>", ($, events) => {
      const frame = $("f");
      const inner = frame.contentDocument;
      inner.body.innerHTML = "<button id=i>i</button>";
      inner.getElementById("i").focus();
      const frameWindow = frame.contentWindow;
      frame.remove();
      const results = [active(), document.hasFocus()];
      frameWindow.focus();
      results.push(active(), document.hasFocus());
      $("b").focus();
      results.push(active());
      return [...results, ...events];
    }));

  return JSON.stringify(cases);
})()
