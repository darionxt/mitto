// The classes of UI events in a Page that a Session opened at an empty page, which tests/test_page_ui_events.py runs
// and compares with what Chrome 157 gave for the same script on the same page, in tests/data/ui_event_cases.json:
// UIEvent, MouseEvent, PointerEvent, WheelEvent, DragEvent, KeyboardEvent, FocusEvent, InputEvent, CompositionEvent
// and TextEvent as a script makes them, with their init dictionaries, defaults, legacy init functions and errors;
// where a mouse event is from its target and its layer; what a dispatch does to them; and what a click that the
// browser fires for another event takes from it. Its value is the record as JSON, each case's value or error by name.

(() => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (Array.isArray(value)) return "[" + value.map(show).join(",") + "]";
    if (typeof value === "string") return JSON.stringify(value);
    if (value === window) return "window";
    if (value === document) return "document";
    if (typeof value === "object" || typeof value === "function") {
      return Object.prototype.toString.call(value) + (value.id ? "#" + value.id : "");
    }
    return Object.is(value, -0) ? "-0" : String(value);
  };
  const cases = {};
  const run = (name, f) => {
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const read = (object, names) => names.map((name) => name + "=" + show(object[name])).join(" ");
  // A fixture of `markup` in the document, which `f` reads before it goes.
  const holding = (markup, f) => {
    const div = document.createElement("div");
    div.id = "fixture";
    div.innerHTML = markup;
    document.body.appendChild(div);
    try {
      return f((id) => div.querySelector("#" + id), div);
    } finally {
      div.remove();
    }
  };
  // What `f` gives for `event` at each listener of its type on `targets`, while `target` dispatches it.
  const during = (target, event, targets, f) => {
    const seen = [];
    const listener = (e) => seen.push(f(e));
    for (const each of targets) each.addEventListener(event.type, listener);
    try {
      target.dispatchEvent(event);
    } finally {
      for (const each of targets) each.removeEventListener(event.type, listener);
    }
    return seen;
  };

  const EVENT = ["type", "bubbles", "cancelable", "composed", "isTrusted", "defaultPrevented", "eventPhase"];
  const UI = ["view", "detail", "sourceCapabilities", "which"];
  const KEYS = ["ctrlKey", "shiftKey", "altKey", "metaKey"];
  const MOUSE = [...UI, "screenX", "screenY", "clientX", "clientY", "pageX", "pageY", "x", "y", "offsetX", "offsetY",
    "layerX", "layerY", "movementX", "movementY", "button", "buttons", "relatedTarget", "fromElement", "toElement",
    ...KEYS];
  const POINTER = ["pointerId", "width", "height", "pressure", "tangentialPressure", "tiltX", "tiltY", "azimuthAngle",
    "altitudeAngle", "twist", "pointerType", "isPrimary", "persistentDeviceId"];
  const WHEEL = ["deltaX", "deltaY", "deltaZ", "deltaMode", "wheelDelta", "wheelDeltaX", "wheelDeltaY"];
  const KEYBOARD = [...UI, "key", "code", "location", "repeat", "isComposing", "charCode", "keyCode", ...KEYS];
  const INPUT = [...UI, "data", "isComposing", "inputType", "dataTransfer"];
  const MODIFIERS = ["Alt", "AltGraph", "CapsLock", "Control", "Fn", "Meta", "NumLock", "ScrollLock", "Shift",
    "Symbol", "Hyper", "Super", "FnLock", "SymbolLock", "OS", "shift", ""];
  const held = (e) => MODIFIERS.filter((key) => e.getModifierState(key)).join(" ");
  const ATTRIBUTES = {
    UIEvent: UI, MouseEvent: MOUSE, PointerEvent: [...MOUSE, ...POINTER], WheelEvent: [...MOUSE, ...WHEEL],
    DragEvent: [...MOUSE, "dataTransfer"], KeyboardEvent: KEYBOARD, FocusEvent: [...UI, "relatedTarget"],
    InputEvent: INPUT, CompositionEvent: [...UI, "data"], TextEvent: [...UI, "data"], TouchEvent: [...UI, ...KEYS],
  };

  // Each class alone.
  for (const [name, attributes] of Object.entries(ATTRIBUTES)) {
    run(name + "'s members", () =>
      Object.getOwnPropertyNames(window[name].prototype).join() + " " + window[name].length + " " +
        Object.getPrototypeOf(window[name]).name);
    if (name === "TextEvent") continue;
    run(name + "'s defaults", () => {
      const event = new window[name]("some");
      return read(event, [...EVENT, ...attributes]);
    });
  }
  run("a constructor without a type", () => new MouseEvent());
  run("TextEvent's constructor", () => new TextEvent("textInput"));
  run("a call without new", () => MouseEvent("click"));
  run("an init that is no object", () => new MouseEvent("click", 1));
  run("a null init", () => read(new MouseEvent("click", null), ["type", "detail", "view"]));

  // UIEvent.
  run("UIEvent from its init", () => {
    const capabilities = new InputDeviceCapabilities({firesTouchEvents: true});
    const event = new UIEvent("x", {view: window, detail: -4, sourceCapabilities: capabilities, bubbles: true,
      cancelable: true, composed: true, which: 5});
    return [read(event, [...EVENT, "view", "detail", "which"]), event.sourceCapabilities === capabilities,
      capabilities.firesTouchEvents];
  });
  run("InputDeviceCapabilities", () => [new InputDeviceCapabilities().firesTouchEvents,
    new InputDeviceCapabilities({}).firesTouchEvents, new InputDeviceCapabilities({firesTouchEvents: 1}).firesTouchEvents,
    Object.getOwnPropertyNames(InputDeviceCapabilities.prototype).join(), InputDeviceCapabilities.length]);
  run("a view that is no window", () => new UIEvent("x", {view: {}}));
  run("a view that is a document", () => new MouseEvent("x", {view: document}));
  run("a detail past a long", () => new UIEvent("x", {detail: 2 ** 31}).detail);
  run("sourceCapabilities that are none", () => new UIEvent("x", {sourceCapabilities: {}}));
  run("initUIEvent", () => {
    const event = new UIEvent("x", {sourceCapabilities: new InputDeviceCapabilities(), detail: 3});
    event.initUIEvent("y", true, true, window, 7);
    const first = read(event, [...EVENT, ...UI]);
    event.initUIEvent("z");
    return [first, read(event, [...EVENT, ...UI])];
  });
  run("initUIEvent without a type", () => new UIEvent("x").initUIEvent());
  run("initUIEvent with a view that is no window", () => new UIEvent("x").initUIEvent("y", true, true, {}));

  // MouseEvent.
  run("MouseEvent from its init", () => {
    const related = document.createElement("i");
    const event = new MouseEvent("mouseover", {screenX: 5.7, screenY: -6.2, clientX: 3.9, clientY: -0.5, movementX: 2,
      movementY: -3, button: 1, buttons: 4, relatedTarget: related, detail: 9, view: window, ctrlKey: true,
      altKey: true});
    return [read(event, MOUSE), event.relatedTarget === related, event.fromElement === related];
  });
  for (const type of ["click", "mousedown", "mousemove", "mouseover", "mouseout", "mouseenter", "mouseleave", "some"]) {
    run("the button of a " + type, () => {
      const buttons = [-1, 0, 1, 2, 3, 4, 5, 32767].map((button) => new MouseEvent(type, {button}));
      return buttons.map((event) => event.button + "/" + event.which).join();
    });
  }
  run("buttons past an unsigned short", () => [new MouseEvent("x", {buttons: 65536 + 3}).buttons,
    new MouseEvent("x", {buttons: -1}).buttons, new MouseEvent("x", {button: 32768}).button]);
  run("coordinates that are large", () => [2 ** 31, -(2 ** 31) - 0.5, 1e300, -1e300].map((at) => {
    const event = new MouseEvent("x", {clientX: at, screenX: at});
    return read(event, ["clientX", "pageX", "screenX", "offsetX", "layerX"]);
  }));
  run("a coordinate that is not finite", () => new MouseEvent("x", {clientX: NaN}));
  run("a coordinate that is infinite", () => new MouseEvent("x", {screenY: Infinity}));
  run("a related target that is none", () => new MouseEvent("x", {relatedTarget: {}}));
  run("a related target that is no node", () => {
    const target = new EventTarget();
    const event = new MouseEvent("mouseover", {relatedTarget: target});
    return [event.relatedTarget === target, event.fromElement, event.toElement];
  });
  run("fromElement and toElement", () => holding("<b id=from></b><b id=to></b>", ($) => {
    const result = [];
    for (const type of ["mouseover", "mouseout", "mouseenter", "mouseleave", "click"]) {
      const event = new MouseEvent(type, {relatedTarget: $("to")});
      result.push(type, read(event, ["fromElement", "toElement"]),
        during($("from"), event, [$("from")], (e) => read(e, ["fromElement", "toElement"])));
    }
    return result;
  }));
  run("initMouseEvent", () => {
    const related = document.createElement("u");
    const event = new MouseEvent("x", {clientX: 1.5, buttons: 7, movementX: 4, modifierCapsLock: true, metaKey: true,
      sourceCapabilities: new InputDeviceCapabilities()});
    event.initMouseEvent("y", true, true, window, 1, 2.9, 3, 4.9, 5, true, false, true, false, 2, related);
    const first = [read(event, [...EVENT, ...MOUSE]), held(event), event.relatedTarget === related];
    event.initMouseEvent("z");
    return [...first, read(event, [...EVENT, ...MOUSE]), held(event)];
  });
  run("initMouseEvent with a large button", () => {
    const event = new MouseEvent("x");
    event.initMouseEvent("click", true, true, null, 0, 0, 0, 0, 0, false, false, false, false, 65535, null);
    return [event.button, event.which];
  });
  run("the modifiers of an init", () => ["modifierAltGraph", "modifierCapsLock", "modifierFn", "modifierFnLock",
    "modifierHyper", "modifierNumLock", "modifierScrollLock", "modifierSuper", "modifierSymbol", "modifierSymbolLock",
    ...KEYS].map((member) => [MouseEvent, KeyboardEvent, PointerEvent, WheelEvent].map((type) =>
      held(new type("x", {[member]: true}))).join("/")).join());
  run("getModifierState without a key", () => new MouseEvent("x").getModifierState());

  // Where a mouse event is.
  const BOX = "<div id=box style='position: absolute; left: 30px; top: 40px; width: 100px; height: 100px;" +
    " border: 5px solid; padding: 7px'><b id=in style='display: block; margin: 3px; height: 20px'>b</b>" +
    "<i id=inline>inline</i><s id=none style='display: none'>s</s></div>";
  const PLACES = ["clientX", "clientY", "pageX", "pageY", "offsetX", "offsetY", "layerX", "layerY"];
  for (const id of ["box", "in", "none", "fixture"]) {
    run("the place in " + id, () => holding(BOX, ($, fixture) => {
      const target = $(id) || fixture;
      const init = {clientX: 50.75, clientY: 60.25, bubbles: true};
      const mouse = new MouseEvent("mousedown", init);
      const pointer = new PointerEvent("pointerdown", init);
      const click = new PointerEvent("click", init);
      return [mouse, pointer, click].map((event) => [read(event, PLACES),
        during(target, event, [target, document.body, window], (e) => read(e, PLACES)), read(event, PLACES)]);
    }));
  }
  run("the place in a transformed box", () => holding(
    "<div id=t style='position: absolute; left: 10px; top: 20px; width: 50px; height: 50px; transform: scale(2);" +
      " transform-origin: 0 0'><b id=in style='display: block; margin: 5px; height: 9px'></b></div>",
    ($) => ["t", "in"].map((id) => during($(id), new MouseEvent("mousedown", {clientX: 40, clientY: 60}), [$(id)],
      (e) => read(e, PLACES)))));
  run("the place in a zoomed box", () => holding(
    "<div id=z style='position: absolute; left: 10px; top: 20px; width: 50px; height: 50px; zoom: 2; border: 1px solid'>" +
      "</div>",
    ($) => during($("z"), new PointerEvent("pointerdown", {clientX: 41, clientY: 63}), [$("z")],
      (e) => read(e, PLACES))));
  run("the place once the box moves in a listener", () => holding(BOX, ($) => {
    const box = $("box");
    const move = (e) => {
      const before = read(e, PLACES);
      box.style.left = "0";
      return [before, read(e, PLACES)];
    };
    return during(box, new MouseEvent("mousedown", {clientX: 50, clientY: 60}), [box, window], move);
  }));
  run("the place in a scrolled document", () => holding(
    BOX + "<div style='position: absolute; left: 0; top: 0; width: 4000px; height: 4000px'></div>", ($) => {
      const box = $("box");
      const places = (event) => [read(event, PLACES), during(box, event, [box], (e) => read(e, PLACES))];
      try {
        scrollTo(20, 35);
        const events = [{view: window}, {}].map((init) =>
          new MouseEvent("mousedown", {clientX: 50, clientY: 60, ...init}));
        const before = events.map(places);
        scrollTo(0, 5);
        return [...before, ...events.map(places)];
      } finally {
        scrollTo(0, 0);
      }
    }));
  run("the place at a target that is no node", () => {
    const target = new EventTarget();
    return during(target, new MouseEvent("mousedown", {clientX: 5.5}), [target], (e) => read(e, PLACES));
  });
  run("the place for listeners outside a shadow tree", () => holding(
    "<div id=host style='position: absolute; left: 11px; top: 22px; width: 90px; height: 90px'></div>", ($) => {
      const host = $("host");
      const root = host.attachShadow({mode: "open"});
      root.innerHTML = "<p id=p style='margin: 13px; height: 30px'></p>";
      const event = new MouseEvent("mousedown", {clientX: 50, clientY: 60, bubbles: true, composed: true});
      return during(root.firstChild, event, [root.firstChild, root, host, window], (e) => read(e, PLACES));
    }));

  // PointerEvent.
  run("PointerEvent from its init", () => read(new PointerEvent("pointermove", {pointerId: 7, width: 3.5, height: 4.25,
    pressure: 0.3, tangentialPressure: -0.7, tiltX: 10, tiltY: -20, twist: 359, pointerType: "pen", isPrimary: true,
    persistentDeviceId: 6, clientX: 1.25, screenX: 2.75, button: -1, relatedTarget: document.body}),
  [...MOUSE, ...POINTER]));
  run("a pointer's coordinates by type", () => ["pointerdown", "click", "auxclick", "contextmenu", "mousedown"].map(
    (type) => type + " " + read(new PointerEvent(type, {clientX: 1.75, clientY: -1.75, screenX: 2.5}),
      ["clientX", "clientY", "screenX", "pageX", "x", "offsetX", "layerX"])));
  run("tilt gives angles", () => [[0, 0], [45, 0], [-45, 0], [0, 45], [0, -45], [45, 45], [-30, 60], [90, 0], [0, 90],
    [-90, 0], [0, -90], [90, 90], [-90, -90], [89, 1], [91, 0], [180, 0], [135, -135], [10, undefined]].map(
    ([tiltX, tiltY]) => read(new PointerEvent("x", {tiltX, tiltY}),
      ["tiltX", "tiltY", "azimuthAngle", "altitudeAngle"])));
  run("angles give tilt", () => [[0, 0], [0, Math.PI / 2], [Math.PI / 2, 0], [Math.PI, 0], [3 * Math.PI / 2, 0],
    [2 * Math.PI, 0], [0, Math.PI / 4], [Math.PI / 4, Math.PI / 4], [3 * Math.PI / 4, Math.PI / 3], [4, 1], [7, 1],
    [-1, 1], [1, 2], [1, -1], [1, undefined], [undefined, 1]].map(([azimuthAngle, altitudeAngle]) =>
    read(new PointerEvent("x", {azimuthAngle, altitudeAngle}), ["tiltX", "tiltY", "azimuthAngle", "altitudeAngle"])));
  run("tilt and an angle", () => read(new PointerEvent("x", {tiltX: 10, altitudeAngle: 1}),
    ["tiltX", "tiltY", "azimuthAngle", "altitudeAngle"]));
  run("coalesced and predicted events", () => {
    const one = new PointerEvent("pointermove", {clientX: 1});
    const two = new PointerEvent("pointermove", {clientX: 2});
    const event = new PointerEvent("pointermove", {coalescedEvents: [one, two], predictedEvents: [two]});
    const coalesced = event.getCoalescedEvents();
    const seen = during(document.body, event, [document.body], (e) => [e.getCoalescedEvents().length, one.target]);
    return [coalesced.length, coalesced[0] === one, coalesced[1] === two, coalesced === event.getCoalescedEvents(),
      Object.isFrozen(coalesced), event.getPredictedEvents()[0] === two, event.getPredictedEvents().length,
      new PointerEvent("x").getCoalescedEvents().length, seen, event.getCoalescedEvents().length];
  });
  run("a coalesced event that is none", () => new PointerEvent("x", {coalescedEvents: [new MouseEvent("x")]}));

  // WheelEvent and DragEvent.
  run("WheelEvent from its init", () => [{deltaX: 1.5, deltaY: -2.5, deltaZ: 3.5, deltaMode: 1},
    {wheelDeltaX: 120, wheelDeltaY: -240}, {deltaX: 5, wheelDeltaX: 7}, {deltaY: 1e10}, {deltaY: -0.5},
    {deltaMode: 2 ** 32 - 1}, {wheelDeltaY: -(2 ** 31)}].map((init) => read(new WheelEvent("wheel", init), WHEEL)));
  run("WheelEvent's constants", () => [WheelEvent.DOM_DELTA_PIXEL, WheelEvent.DOM_DELTA_LINE, WheelEvent.DOM_DELTA_PAGE,
    new WheelEvent("wheel").DOM_DELTA_PAGE]);
  run("the place of a WheelEvent", () => holding(BOX, ($) => during($("in"),
    new WheelEvent("wheel", {clientX: 50.5, clientY: 60.5, deltaY: 3}), [$("in")], (e) => read(e, PLACES))));
  run("DragEvent from its init", () => {
    const dataTransfer = new DataTransfer();
    return [new DragEvent("drop", {dataTransfer}).dataTransfer === dataTransfer,
      new DragEvent("drop", {dataTransfer: null}).dataTransfer, read(new DragEvent("drop", {clientX: 2.5}), PLACES)];
  });
  run("a dataTransfer that is none", () => new DragEvent("drop", {dataTransfer: {}}));

  // KeyboardEvent.
  run("KeyboardEvent from its init", () => read(new KeyboardEvent("keydown", {key: "\u00e9", code: "KeyE", location: 3,
    repeat: true, isComposing: true, charCode: 5, keyCode: 69, ctrlKey: true, metaKey: true, view: window, detail: 2}),
  KEYBOARD));
  run("KeyboardEvent's codes", () => [new KeyboardEvent("keypress", {charCode: 97, keyCode: 13}),
    new KeyboardEvent("keydown", {charCode: 97, keyCode: 13}), new KeyboardEvent("keydown", {keyCode: 4294967295}),
    new KeyboardEvent("keydown", {keyCode: -1, charCode: 2147483648})].map((e) =>
    read(e, ["charCode", "keyCode", "which"])));
  run("KeyboardEvent's constants", () => [KeyboardEvent.DOM_KEY_LOCATION_STANDARD,
    KeyboardEvent.DOM_KEY_LOCATION_LEFT, KeyboardEvent.DOM_KEY_LOCATION_RIGHT, KeyboardEvent.DOM_KEY_LOCATION_NUMPAD]);
  run("initKeyboardEvent", () => {
    const event = new KeyboardEvent("x", {key: "a", code: "KeyA", keyCode: 65, repeat: true, modifierCapsLock: true});
    event.initKeyboardEvent("y", true, true, window, "b", 2, true, false, true, false);
    const first = [read(event, [...EVENT, ...KEYBOARD]), held(event)];
    event.initKeyboardEvent("z");
    return [...first, read(event, [...EVENT, ...KEYBOARD]), held(event)];
  });

  // FocusEvent, InputEvent, CompositionEvent and TextEvent.
  run("FocusEvent from its init", () => read(new FocusEvent("focus", {relatedTarget: window, view: window, detail: 1}),
    [...UI, "relatedTarget"]));
  run("InputEvent from its init", () => {
    const dataTransfer = new DataTransfer();
    const event = new InputEvent("beforeinput", {data: "d", inputType: "insertText", isComposing: true, dataTransfer});
    return [read(event, INPUT), event.dataTransfer === dataTransfer,
      ...[{data: null}, {data: undefined}, {data: ""}, {data: 5}, {dataTransfer: null}].map((init) =>
        read(new InputEvent("input", init), ["data", "dataTransfer"]))];
  });
  run("inputType", () => ["", "insertText", "insertLineBreak", "insertParagraph", "insertOrderedList",
    "insertUnorderedList", "insertHorizontalRule", "insertFromPaste", "insertFromDrop", "insertFromYank",
    "insertTranspose", "insertReplacementText", "insertCompositionText", "insertLink", "deleteWordBackward",
    "deleteWordForward", "deleteSoftLineBackward", "deleteSoftLineForward", "deleteHardLineBackward",
    "deleteHardLineForward", "deleteContentBackward", "deleteContentForward", "deleteByCut", "deleteByDrag",
    "historyUndo", "historyRedo", "formatBold", "formatItalic", "formatUnderline", "formatStrikeThrough",
    "formatSuperscript", "formatSubscript", "formatJustifyCenter", "formatJustifyFull", "formatJustifyRight",
    "formatJustifyLeft", "formatIndent", "formatOutdent", "formatRemove", "formatSetBlockTextDirection",
    "formatFontName", "insertFromComposition", "deleteCompositionText", "deleteEntireSoftLine", "INSERTTEXT", "other"]
    .map((inputType) => new InputEvent("input", {inputType}).inputType).join());
  run("getTargetRanges", () => holding("<p id=p>text</p>", ($) => {
    const text = $("p").firstChild;
    const range = new StaticRange({startContainer: text, startOffset: 1, endContainer: text, endOffset: 3});
    const event = new InputEvent("beforeinput", {targetRanges: [range]});
    const describe = (ranges) => ranges.map((r) => [r.constructor.name, r === range, r.startContainer === text,
      r.startOffset, r.endOffset, r.collapsed].join("/")).join();
    const before = describe(event.getTargetRanges());
    const again = event.getTargetRanges()[0] === event.getTargetRanges()[0];
    const seen = during($("p"), event, [$("p")], (e) => {
      const first = describe(e.getTargetRanges());
      text.insertData(0, "more ");
      return [first, describe(e.getTargetRanges())];
    });
    return [before, again, seen, event.getTargetRanges().length, new InputEvent("input").getTargetRanges().length];
  }));
  run("a target range past its container", () => {
    const text = document.createTextNode("ab");
    new InputEvent("beforeinput", {targetRanges: [new StaticRange({startContainer: text, startOffset: 0,
      endContainer: text, endOffset: 9})]});
  });
  run("a target range that starts past its container", () => {
    const text = document.createTextNode("ab");
    new InputEvent("beforeinput", {targetRanges: [new StaticRange({startContainer: text, startOffset: 5,
      endContainer: text, endOffset: 1})]});
  });
  run("a target range that ends before it starts", () => {
    const text = document.createTextNode("ab");
    const [range] = new InputEvent("beforeinput", {targetRanges: [new StaticRange({startContainer: text, startOffset: 2,
      endContainer: text, endOffset: 1})]}).getTargetRanges();
    return [range.startOffset, range.endOffset];
  });
  run("a target range that is live", () => new InputEvent("beforeinput", {targetRanges: [new Range()]}));
  run("target ranges in a shadow tree", () => holding("<div id=host></div>", ($) => {
    const host = $("host");
    const root = host.attachShadow({mode: "open"});
    root.innerHTML = "<p>text</p>";
    const text = root.firstChild.firstChild;
    const inside = new StaticRange({startContainer: text, startOffset: 1, endContainer: text, endOffset: 3});
    const outside = new StaticRange({startContainer: host, startOffset: 0, endContainer: host, endOffset: 0});
    const event = new InputEvent("beforeinput", {targetRanges: [inside, outside], bubbles: true, composed: true});
    return during(root.firstChild, event, [root.firstChild, root, host, window], (e) =>
      e.getTargetRanges().map((r) => r.startContainer.nodeName).join("+"));
  }));
  run("CompositionEvent", () => {
    const event = new CompositionEvent("compositionupdate", {data: "k", detail: 4});
    const first = read(event, [...UI, "data"]);
    event.initCompositionEvent("compositionend", true, true, window, "l");
    const second = read(event, [...EVENT, ...UI, "data"]);
    event.initCompositionEvent("z");
    return [first, second, read(event, [...EVENT, ...UI, "data"])];
  });
  run("TextEvent", () => {
    const event = document.createEvent("TextEvent");
    const first = read(event, [...EVENT, ...UI, "data"]);
    event.initTextEvent("textInput", true, true, window, "t");
    const second = read(event, [...EVENT, ...UI, "data"]);
    event.initTextEvent("z");
    return [first, second, read(event, [...EVENT, ...UI, "data"])];
  });

  // createEvent() and dispatch.
  run("createEvent", () => ["UIEvent", "uievents", "MouseEvent", "MouseEvents", "KeyboardEvent", "KeyboardEvents",
    "CompositionEvent", "DragEvent", "FocusEvent", "TextEvent"].map((name) => {
    const event = document.createEvent(name);
    return [Object.prototype.toString.call(event), read(event, ["type", "view", "detail"])].join(" ");
  }));
  for (const name of ["PointerEvent", "WheelEvent", "InputEvent", "TouchEvent"]) {
    run("createEvent of " + name, () => document.createEvent(name));
  }
  run("a dispatch before an init", () => document.dispatchEvent(document.createEvent("MouseEvents")));
  run("the init functions while the event is dispatched", () => holding("<b id=b></b>", ($) => {
    const inits = {UIEvent: "initUIEvent", MouseEvent: "initMouseEvent", KeyboardEvent: "initKeyboardEvent",
      CompositionEvent: "initCompositionEvent"};
    return Object.entries(inits).map(([name, init]) => during($("b"),
      new window[name]("x", {detail: 3, ctrlKey: true, data: "d", clientX: 4}), [$("b")], (e) => {
        e[init]("y", true, true, window, 9);
        return name + " " + read(e, ["type", "bubbles", "detail", "view", "ctrlKey", "data", "clientX"]);
      }));
  }));
  run("related targets while the event is dispatched and after", () => holding("<b id=b></b><div id=host></div>",
    ($) => {
      const root = $("host").attachShadow({mode: "open"});
      root.innerHTML = "<u id=u></u>";
      const related = root.firstChild;
      return [["MouseEvent", {}], ["PointerEvent", {}], ["DragEvent", {}], ["FocusEvent", {}], ["WheelEvent", {}]].map(
        ([name, init]) => {
          const event = new window[name]("x", {...init, relatedTarget: related, composed: true, bubbles: true});
          const seen = during($("b"), event, [$("b"), window], (e) => show(e.relatedTarget));
          return [name, seen.join(), show(event.relatedTarget)].join(" ");
        });
    }));

  // The click that the browser fires for another, and DOMActivate.
  const CLICK = [...EVENT, ...UI.filter((name) => name !== "sourceCapabilities"), "screenX", "screenY", "clientX",
    "clientY", "pageX", "offsetX", "layerX", "button", "buttons", "pointerId", "pointerType", "isPrimary",
    "relatedTarget"];
  const capable = (e) => e.sourceCapabilities && e.sourceCapabilities.firesTouchEvents;
  // Its box is where no text moves it, whose width is the default font's.
  const LABEL = "<label id=l><input id=i style='position: absolute; left: 2px; top: 3px; margin: 0'></label>";
  const label = (event) => holding(LABEL, ($) => during($("l"), event, [$("i")],
    (e) => [read(e, CLICK), held(e), capable(e)]));
  const INIT = {bubbles: true, cancelable: true, view: window, detail: 3, clientX: 9.75, clientY: 8.25, screenX: 7.5,
    screenY: 6.5, buttons: 5, shiftKey: true, modifierCapsLock: true, modifierNumLock: true, pointerId: 4,
    pointerType: "pen", isPrimary: true, relatedTarget: null};
  run("a label's click for a MouseEvent", () => label(new MouseEvent("click", INIT)));
  run("a label's click for a PointerEvent", () => label(new PointerEvent("click", INIT)));
  run("a label's click for a KeyboardEvent", () => label(new KeyboardEvent("click", INIT)));
  run("a label's click for a WheelEvent", () => label(new WheelEvent("click", INIT)));
  run("a label's click for a DragEvent", () => label(new DragEvent("click", INIT)));
  run("a label's click for a UIEvent", () => label(new UIEvent("click", INIT)));
  run("a label's click for an Event", () => label(new Event("click", INIT)));
  run("the sourceCapabilities of a label's clicks", () => holding(LABEL, ($) => {
    const seen = [];
    $("i").addEventListener("click", (e) => seen.push(e.sourceCapabilities));
    $("l").dispatchEvent(new MouseEvent("click", INIT));
    $("l").dispatchEvent(new MouseEvent("click", INIT));
    $("i").click();
    return [seen[0] instanceof InputDeviceCapabilities, seen[0] === seen[1], seen[2]];
  }));
  run("click()", () => holding("<b id=b></b>", ($) => {
    const seen = [];
    $("b").addEventListener("click", (e) => seen.push(read(e, [...CLICK, "sourceCapabilities"]), held(e)));
    $("b").click();
    return seen;
  }));
  run("DOMActivate", () => holding("<b id=b></b>", ($) => {
    const seen = [];
    $("b").addEventListener("DOMActivate", (e) =>
      seen.push(Object.prototype.toString.call(e) + " " + read(e, [...EVENT, ...UI])));
    $("b").dispatchEvent(new MouseEvent("click", {detail: 5, bubbles: true, view: window}));
    $("b").dispatchEvent(new UIEvent("click", {detail: 6}));
    $("b").dispatchEvent(new Event("click", {composed: true}));
    $("b").click();
    return seen;
  }));

  // What each button does.
  run("a checkbox by button", () => holding("<input type=checkbox id=c>", ($) => [0, 1, 2, -1].map((button) => {
    $("c").checked = false;
    $("c").dispatchEvent(new MouseEvent("click", {button, bubbles: true, cancelable: true}));
    const mouse = $("c").checked;
    $("c").checked = false;
    $("c").dispatchEvent(new PointerEvent("click", {button, bubbles: true, cancelable: true}));
    return button + "/" + mouse + "/" + $("c").checked;
  }).join()));
  run("a link by button", () => holding("<a id=a href=#there>a</a>", ($) => {
    const result = [];
    for (const [name, button] of [["MouseEvent", 2], ["PointerEvent", 2], ["PointerEvent", -1], ["MouseEvent", 0]]) {
      history.replaceState(null, "", location.pathname);
      $("a").dispatchEvent(new window[name]("click", {button, bubbles: true, cancelable: true}));
      result.push([name, button, location.hash].join("/"));
    }
    history.replaceState(null, "", location.pathname);
    return result;
  }));

  return JSON.stringify(cases);
})()
