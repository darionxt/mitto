// Button commands, popover targets and the popover and dialog commands, which tests/test_page_button_commands.py runs
// in the Page program and compares with what Chrome 157 gave for the same script on the same markup, in
// tests/data/button_command_cases.json, and again without CleanUpActivationBehavior. Its value is the record as JSON,
// each case's value or error by name. The toggle events that a task fires are tested apart, in a Page that a Session
// opened.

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
  const record = (name, value) => {
    cases[name] = show(value);
  };
  const run = (name, f) => {
    try {
      record(name, f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const named = (node) => (node === null ? "null" : node === undefined ? "undefined" : node.id || node.nodeName);
  // Writes each event of `types` at `target` into `events`.
  const watch = (events, target, ...types) => {
    for (const type of types) {
      target.addEventListener(type, (e) => {
        let line = type + "@" + named(e.currentTarget);
        if (e instanceof CommandEvent) {
          line += "(" + [e.command, named(e.source), e.isTrusted, e.bubbles, e.cancelable, e.composed,
            named(e.target), e.eventPhase].join(",") + ")";
        } else if (e instanceof ToggleEvent) {
          line += "(" + [e.oldState, e.newState, named(e.source), e.isTrusted, e.cancelable, e.composed].join(",") +
            ")";
        }
        events.push(line);
      });
    }
  };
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
  const open = (element) => element.matches(":popover-open");

  // The markup's own.
  run("the markup's command and popover target", () => {
    const events = [];
    const [command, popover] = [document.getElementById("pc"), document.getElementById("pp")];
    watch(events, document.getElementById("pt"), "command");
    watch(events, popover, "beforetoggle");
    command.click();
    document.getElementById("pb").click();
    const result = [events.join(" "), open(popover)].join(" | ");
    popover.hidePopover();
    return result;
  });

  // command and commandForElement.
  run("command of each keyword", () => {
    const button = document.createElement("button");
    return ["--Foo", "--", "SHOW-MODAL", "Toggle-Popover", "hide-popover", "show-popover", "close", "request-close",
      "show-picker", "toggle", "open", "step-up", "step-down", "page-down", "toggle-fullscreen", "play-pause",
      "toggle-overscroll", "foo", "", " close", "close "]
      .map((value) => {
        button.setAttribute("command", value);
        return JSON.stringify(button.command);
      })
      .join(" ");
  });
  run("command of submit buttons", () =>
    holding("<form><button id=a type=submit command=close></button><button id=b command=close></button>" +
      "<button id=c type=SUBMIT command=--x></button></form><button id=d type=submit command=close></button>" +
      "<form id=f></form><button id=e form=f type=submit command=close></button>", ($) =>
      ["a", "b", "c", "d", "e"].map((id) => JSON.stringify($(id).command)).join(" ")));
  run("command set by the property", () => {
    const button = document.createElement("button");
    button.command = "Show-Modal";
    const first = [button.getAttribute("command"), button.command];
    button.command = "--A";
    return [...first, button.getAttribute("command"), button.command].join(" ");
  });
  run("commandForElement through a shadow root", () =>
    holding("<button id=b commandfor=h></button><div id=h></div>", ($) => {
      const root = $("h").attachShadow({mode: "open"});
      root.innerHTML = "<span id=in></span>";
      const before = named($("b").commandForElement);
      root.referenceTarget = "in";
      return [before, named($("b").commandForElement)].join(" ");
    }));

  // Custom commands.
  run("a custom command's event", () =>
    holding("<div id=wrap><button id=b commandfor=t command=--foo></button><div id=t></div></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      watch(events, $("wrap"), "command");
      document.addEventListener("command", (e) => events.push("capture@document:" + named(e.target)),
        {capture: true, once: true});
      $("b").click();
      return events.join(" ");
    }));
  run("a custom command keeps its case", () =>
    holding("<button id=b commandfor=t command=--cAsE-cArRiEs></button><div id=t></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      $("b").click();
      $("b").command = "--";
      $("b").click();
      return events.join(" ");
    }));
  run("commands that Chrome does not enable fire nothing", () =>
    holding("<button id=b></button><input id=i type=number><details id=d></details><video id=v></video>" +
      "<div id=t popover></div><select id=s></select>", ($) => {
      const events = [];
      for (const id of ["i", "d", "v", "t", "s"]) watch(events, $(id), "command");
      const tried = [["i", "show-picker"], ["i", "step-up"], ["d", "toggle"], ["d", "open"], ["v", "play-pause"],
        ["t", "toggle-fullscreen"], ["s", "show-picker"], ["t", "page-down"], ["t", "foo"], ["t", "toggle-overscroll"]];
      for (const [id, command] of tried) {
        $("b").setAttribute("commandfor", id);
        $("b").setAttribute("command", command);
        $("b").click();
      }
      return events.join(" ") || "none";
    }));
  run("a command with no target fires nothing", () =>
    holding("<button id=b commandfor=missing command=--x></button><div id=t></div>", ($) => {
      const events = [];
      watch(events, document, "command");
      $("b").click();
      $("b").removeAttribute("commandfor");
      $("b").click();
      return events.join(" ") || "none";
    }));
  run("a command at an element of another namespace", () =>
    holding("<button id=b commandfor=t command=--x></button><svg><g id=t></g></svg>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      $("b").click();
      $("b").command = "show-popover";
      $("b").click();
      $("b").command = "close";
      $("b").click();
      return events.join(" ");
    }));
  run("oncommand", () =>
    holding("<button id=b commandfor=t command=--x></button><div id=t></div>", ($) => {
      const events = [];
      $("t").oncommand = (e) => events.push("property:" + e.command);
      $("b").click();
      $("t").setAttribute("oncommand", "this.dataset.seen = event.command + ',' + event.source.id");
      $("b").click();
      return [events.join(" "), $("t").dataset.seen].join(" | ");
    }));
  run("a command changed during its event", () =>
    holding("<button id=b commandfor=p command=show-popover></button><div id=p popover></div>", ($) => {
      const events = [];
      $("p").addEventListener("command", (e) => {
        events.push(e.command);
        $("b").command = "hide-popover";
      });
      $("b").click();
      return [events.join(" "), open($("p"))].join(" ");
    }));
  run("a target removed during its command event", () =>
    holding("<button id=b commandfor=p command=show-popover></button><div id=p popover></div>" +
      "<button id=c commandfor=d command=show-modal></button><dialog id=d></dialog>", ($) => {
      const [popover, dialog] = [$("p"), $("d")];
      const events = [];
      for (const target of [popover, dialog]) {
        target.addEventListener("command", (e) => {
          events.push(e.command);
          e.target.remove();
        });
      }
      $("b").click();
      $("c").click();
      return [events.join(" "), open(popover), dialog.open, dialog.matches(":modal")].join(" ");
    }));
  run("a button removed during its click", () =>
    holding("<button id=b commandfor=t command=--x></button><div id=t></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      $("b").addEventListener("click", () => $("b").remove());
      $("b").click();
      return events.join(" ") || "none";
    }));
  run("disabled buttons run no command", () =>
    holding("<button id=a disabled commandfor=t command=--a></button>" +
      "<fieldset disabled><button id=b commandfor=t command=--b></button></fieldset>" +
      "<fieldset disabled><legend><button id=c commandfor=t command=--c></button></legend></fieldset>" +
      "<div id=t></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      for (const id of ["a", "b", "c"]) $(id).click();
      $("a").dispatchEvent(new MouseEvent("click", {bubbles: true}));
      return events.join(" ") || "none";
    }));
  run("a button outside the document runs no command", () => {
    const button = document.createElement("button");
    const target = document.createElement("div");
    const events = [];
    watch(events, target, "command");
    button.command = "--x";
    button.commandForElement = target;
    document.body.append(target);
    button.click();
    const div = document.createElement("div");
    div.append(button);
    button.click();
    target.remove();
    return [events.join(" ") || "none", named(button.commandForElement)].join(" ");
  });
  run("a command canceled in its event", () =>
    holding("<button id=b commandfor=p command=toggle-popover></button><div id=p popover></div>", ($) => {
      $("p").addEventListener("command", (e) => e.preventDefault(), {once: true});
      $("b").click();
      const canceled = open($("p"));
      $("b").click();
      return [canceled, open($("p"))].join(" ");
    }));

  // Buttons of forms.
  run("buttons of forms with commands", () =>
    holding("<form id=f><input id=i value=a><button id=a commandfor=t command=--a></button>" +
      "<button id=b type=button commandfor=t command=--b></button><button id=c type=reset commandfor=t command=--c>" +
      "</button><button id=d type=bogus commandfor=t command=--d></button></form>" +
      "<button id=e form=f commandfor=t command=--e></button><button id=g type=submit commandfor=t command=--g>" +
      "</button><button id=h type=reset commandfor=t command=--h></button><div id=t></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      const reset = [];
      $("f").addEventListener("reset", () => reset.push("reset"));
      for (const id of ["a", "b", "c", "d", "e", "g", "h"]) {
        $("i").value = "changed";
        $(id).click();
        events.push(id + ":" + $("i").value + ":" + $(id).type);
      }
      return [events.join(" "), reset.join(" ")].join(" | ");
    }));
  run("a form's button that gains type=button", () =>
    holding("<form><button id=b commandfor=t command=--x></button></form><div id=t></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      $("b").click();
      events.push($("b").type);
      $("b").type = "button";
      $("b").click();
      return events.join(" ");
    }));

  // Shadow trees.
  run("a command inside a shadow tree", () =>
    holding("<div id=host></div>", ($) => {
      const root = $("host").attachShadow({mode: "open"});
      root.innerHTML = "<button id=b commandfor=t command=--x></button><div id=t></div>";
      const events = [];
      watch(events, root.getElementById("t"), "command");
      watch(events, root, "command");
      watch(events, $("host"), "command");
      root.getElementById("b").click();
      return events.join(" ");
    }));
  run("a command at its own shadow host", () =>
    holding("<div id=host></div>", ($) => {
      const root = $("host").attachShadow({mode: "open"});
      root.innerHTML = "<button id=b command=--x></button>";
      const button = root.getElementById("b");
      button.commandForElement = $("host");
      const events = [];
      watch(events, $("host"), "command");
      button.click();
      button.command = "toggle-popover";
      $("host").popover = "manual";
      button.click();
      const shown = open($("host"));
      $("host").hidePopover();
      return [events.join(" "), shown, named(button.commandForElement)].join(" ");
    }));
  run("a command through a reference target", () =>
    holding("<button id=b commandfor=host command=--x></button><div id=host></div>", ($) => {
      const root = $("host").attachShadow({mode: "open", referenceTarget: "in"});
      root.innerHTML = "<div id=in popover></div>";
      const inner = root.getElementById("in");
      const events = [];
      watch(events, inner, "command", "beforetoggle");
      watch(events, $("host"), "command", "beforetoggle");
      $("b").click();
      $("b").command = "show-popover";
      $("b").click();
      const shown = open(inner);
      inner.hidePopover();
      return [events.join(" "), shown].join(" ");
    }));
  run("a command from a nested shadow tree at an outer host", () =>
    holding("<div id=outer></div>", ($) => {
      const outerRoot = $("outer").attachShadow({mode: "open"});
      outerRoot.innerHTML = "<div id=inner></div>";
      const inner = outerRoot.getElementById("inner");
      const innerRoot = inner.attachShadow({mode: "open"});
      innerRoot.innerHTML = "<button id=b command=--x></button>";
      const button = innerRoot.getElementById("b");
      const events = [];
      watch(events, $("outer"), "command");
      watch(events, inner, "command");
      button.commandForElement = $("outer");
      button.click();
      button.commandForElement = inner;
      button.click();
      return events.join(" ");
    }));

  // Popover commands.
  run("toggle-popover shows and hides", () =>
    holding("<button id=b commandfor=p command=toggle-popover></button><div id=p popover></div>", ($) => {
      const events = [];
      watch(events, $("p"), "command", "beforetoggle");
      $("b").click();
      events.push(open($("p")));
      $("b").click();
      events.push(open($("p")));
      return events.join(" ");
    }));
  run("show-popover and hide-popover", () =>
    holding("<button id=s commandfor=p command=SHOW-popover></button><button id=h commandfor=p command=hide-popover>" +
      "</button><div id=p popover=manual></div>", ($) => {
      const events = [];
      watch(events, $("p"), "beforetoggle");
      for (const id of ["h", "s", "s", "h", "h"]) {
        $(id).click();
        events.push(id + ":" + open($("p")));
      }
      return events.join(" ");
    }));
  run("popover commands at an element that is not a popover", () =>
    holding("<button id=b commandfor=t command=toggle-popover></button><div id=t></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command", "beforetoggle");
      for (const command of ["toggle-popover", "show-popover", "hide-popover"]) {
        $("b").command = command;
        $("b").click();
      }
      return events.join(" ");
    }));
  run("a popover command canceled in beforetoggle", () =>
    holding("<button id=b commandfor=p command=show-popover></button><div id=p popover></div>", ($) => {
      $("p").addEventListener("beforetoggle", (e) => e.preventDefault(), {once: true});
      $("b").click();
      const canceled = open($("p"));
      $("b").click();
      return [canceled, open($("p"))].join(" ");
    }));
  run("popover commands from inside open popovers", () =>
    holding("<div id=p1 popover><button id=in commandfor=p2 command=show-popover></button>" +
      "<button id=close commandfor=p1 command=hide-popover></button></div><div id=p2 popover></div>" +
      "<button id=out commandfor=p2 command=show-popover></button>", ($) => {
      const states = () => [open($("p1")), open($("p2"))].join("/");
      $("p1").showPopover();
      $("in").click();
      const nested = states();
      $("p2").hidePopover();
      $("out").click();
      const outside = states();
      $("p2").hidePopover();
      $("p1").showPopover();
      $("close").click();
      return [nested, outside, states()].join(" ");
    }));
  run("popover commands at a dialog that is a popover", () =>
    holding("<button id=b commandfor=d command=toggle-popover></button><dialog id=d popover></dialog>", ($) => {
      const events = [];
      watch(events, $("d"), "command", "beforetoggle");
      $("b").click();
      events.push(open($("d")) + "/" + $("d").open);
      for (const command of ["show-modal", "close", "request-close"]) {
        $("b").command = command;
        $("b").click();
        events.push(open($("d")) + "/" + $("d").open);
      }
      $("b").command = "hide-popover";
      $("b").click();
      events.push(open($("d")));
      return events.join(" ");
    }));

  // Dialog commands.
  run("show-modal", () =>
    holding("<button id=b commandfor=d command=show-modal></button><dialog id=d></dialog>", ($) => {
      const events = [];
      watch(events, $("d"), "command", "beforetoggle");
      $("b").click();
      events.push($("d").open, $("d").matches(":modal"));
      $("b").click();
      events.push($("d").open);
      return events.join(" ");
    }));
  run("show-modal of a dialog open as a dialog", () =>
    holding("<button id=b commandfor=d command=show-modal></button><dialog id=d></dialog>", ($) => {
      $("d").show();
      const events = [];
      watch(events, $("d"), "command", "beforetoggle");
      $("b").click();
      return [events.join(" "), $("d").open, $("d").matches(":modal")].join(" ");
    }));
  run("close keeps a button's value", () =>
    holding("<button id=v commandfor=d command=close value=chosen></button>" +
      "<button id=e commandfor=d command=close value></button><button id=n commandfor=d command=close></button>" +
      "<dialog id=d></dialog>", ($) => {
      const events = [];
      watch(events, $("d"), "beforetoggle");
      const values = [];
      for (const id of ["v", "n", "e", "n"]) {
        $("d").showModal();
        $(id).click();
        values.push(id + ":" + $("d").open + ":" + JSON.stringify($("d").returnValue));
      }
      $("v").click();
      values.push($("d").returnValue);
      return [values.join(" "), events.join(" ")].join(" | ");
    }));
  run("request-close", () =>
    holding("<button id=b commandfor=d command=request-close value=asked></button><dialog id=d></dialog>", ($) => {
      const events = [];
      watch(events, $("d"), "beforetoggle", "cancel");
      $("d").addEventListener("cancel", (e) => {
        events.push("cancelable:" + e.cancelable);
        if ($("d").dataset.keep) e.preventDefault();
      });
      $("b").click();
      events.push("closed:" + $("d").open);
      $("d").showModal();
      $("d").dataset.keep = "1";
      $("b").click();
      events.push("kept:" + $("d").open + ":" + JSON.stringify($("d").returnValue));
      delete $("d").dataset.keep;
      $("b").click();
      events.push("asked:" + $("d").open + ":" + JSON.stringify($("d").returnValue));
      $("d").show();
      $("b").click();
      events.push("non-modal:" + $("d").open);
      return events.join(" ");
    }));
  run("dialog commands at elements that are not dialogs", () =>
    holding("<button id=b commandfor=t command=show-modal></button><div id=t></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      for (const command of ["show-modal", "close", "request-close"]) {
        $("b").command = command;
        $("b").click();
      }
      return events.join(" ") || "none";
    }));
  run("show-modal of a dialog in a document with no window", () => {
    const doc = document.implementation.createHTMLDocument("");
    doc.body.innerHTML = "<button id=b commandfor=d command=show-modal></button><dialog id=d></dialog>";
    const events = [];
    watch(events, doc.getElementById("d"), "command", "beforetoggle");
    doc.getElementById("b").click();
    return [events.join(" "), doc.getElementById("d").open].join(" ");
  });

  // Popover targets.
  run("popoverTargetElement", () =>
    holding("<button id=b popovertarget=p></button><input id=i popovertarget=p><div id=p popover></div>" +
      "<div id=q></div>", ($) => {
      const results = [named($("b").popoverTargetElement), named($("i").popoverTargetElement)];
      $("b").popoverTargetElement = $("q");
      results.push(JSON.stringify($("b").getAttribute("popovertarget")), named($("b").popoverTargetElement));
      $("b").popoverTargetElement = null;
      results.push($("b").hasAttribute("popovertarget"), named($("b").popoverTargetElement));
      $("i").setAttribute("popovertarget", "missing");
      results.push(named($("i").popoverTargetElement));
      return results.join(" ");
    }));
  run("popoverTargetAction", () => {
    const button = document.createElement("button");
    return [null, "", "SHOW", "hide", "Toggle", "bogus"]
      .map((value) => {
        if (value === null) button.removeAttribute("popovertargetaction");
        else button.setAttribute("popovertargetaction", value);
        return button.popoverTargetAction;
      })
      .join(" ");
  });
  run("a button's popover target with each action", () =>
    holding("<button id=b popovertarget=p></button><div id=p popover></div>", ($) => {
      const events = [];
      watch(events, $("p"), "beforetoggle");
      for (const action of [null, null, "show", "SHOW", "hide", "hide", "bogus", "bogus", ""]) {
        if (action === null) $("b").removeAttribute("popovertargetaction");
        else $("b").setAttribute("popovertargetaction", action);
        $("b").click();
        events.push(String(action) + ":" + open($("p")));
      }
      return events.join(" ");
    }));
  run("inputs of each type with a popover target", () =>
    holding("<input id=i popovertarget=p><div id=p popover></div>", ($) => {
      const results = [];
      for (const type of ["button", "reset", "submit", "image", "text", "checkbox", "radio", "hidden", "file",
        "color", "range"]) {
        $("i").type = type;
        $("i").click();
        results.push(type + ":" + open($("p")));
        if (open($("p"))) $("p").hidePopover();
      }
      return results.join(" ");
    }));
  run("controls that show no popover", () =>
    holding("<button id=a disabled popovertarget=p></button>" +
      "<fieldset disabled><button id=b popovertarget=p></button></fieldset>" +
      "<button id=c popovertarget=q></button><div id=q></div>" +
      "<form id=f><input id=v value=a><input id=r type=reset popovertarget=p><button id=s type=reset popovertarget=p>" +
      "</button></form><div id=p popover></div>", ($) => {
      const results = [];
      for (const id of ["a", "b", "c", "r", "s"]) {
        $("v").value = "changed";
        $(id).click();
        results.push(id + ":" + open($("p")) + ":" + $("v").value);
      }
      return results.join(" ");
    }));
  run("a popover target that holds its own control", () =>
    holding("<button id=b popovertarget=p><div id=p popover><span id=s>in</span></div></button>", ($) => {
      $("p").showPopover();
      $("s").click();
      const inside = open($("p"));
      $("b").click();
      return [inside, open($("p"))].join(" ");
    }));
  run("a canceled click shows no popover", () =>
    holding("<button id=b popovertarget=p></button><div id=p popover></div>", ($) => {
      $("b").addEventListener("click", (e) => e.preventDefault(), {once: true});
      $("b").click();
      const canceled = open($("p"));
      $("b").click();
      return [canceled, open($("p"))].join(" ");
    }));
  run("commandfor and popovertarget together", () =>
    holding("<button id=b commandfor=t command=--x popovertarget=p></button><div id=t></div>" +
      "<div id=p popover></div>", ($) => {
      const events = [];
      watch(events, $("t"), "command");
      $("b").click();
      events.push(open($("p")));
      $("b").command = "foo";
      $("b").click();
      events.push(open($("p")));
      $("b").command = "show-modal";
      $("b").click();
      events.push(open($("p")));
      return events.join(" ");
    }));
  run("a popover target's events from a shadow tree", () =>
    holding("<div id=host></div><div id=p popover></div>", ($) => {
      const root = $("host").attachShadow({mode: "open"});
      root.innerHTML = "<button id=b></button>";
      const button = root.getElementById("b");
      button.popoverTargetElement = $("p");
      const events = [];
      watch(events, $("p"), "beforetoggle");
      button.click();
      events.push(open($("p")));
      button.click();
      events.push(open($("p")));
      return events.join(" ");
    }));
  run("a popover target through a reference target", () =>
    holding("<button id=b popovertarget=host></button><div id=host></div>", ($) => {
      const root = $("host").attachShadow({mode: "open", referenceTarget: "in"});
      root.innerHTML = "<div id=in popover></div>";
      $("b").click();
      const inner = root.getElementById("in");
      const shown = open(inner);
      inner.hidePopover();
      return [shown, named($("b").popoverTargetElement)].join(" ");
    }));
  run("a popover target's control removed during its click", () =>
    holding("<button id=b popovertarget=p></button><div id=p popover></div>", ($) => {
      $("b").addEventListener("click", () => $("b").remove());
      $("b").click();
      return open($("p"));
    }));
  run("popover targets from inside open popovers", () =>
    holding("<div id=p1 popover><button id=in popovertarget=p2></button></div><div id=p2 popover></div>" +
      "<button id=out popovertarget=p2 popovertargetaction=show></button>", ($) => {
      const states = () => [open($("p1")), open($("p2"))].join("/");
      $("p1").showPopover();
      $("in").click();
      const nested = states();
      $("in").click();
      const hidden = states();
      $("out").click();
      return [nested, hidden, states()].join(" ");
    }));

  return JSON.stringify(cases);
})();
