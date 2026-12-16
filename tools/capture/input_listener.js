// The listener of a Recording Case of input: what a page sees of the input that
// a person, or a caller of a Page, gives it. It runs unchanged in real Chrome,
// for a Baseline, and in a Page, for a Parity Check. docs/capture.md,
// "Recording Cases of input", says what it records.
//
// It listens on the window, in the capture phase, for every event of input,
// focus and editing, and on each element of the page that input aims at, so the
// order in which an event reaches its target shows too. An entry on the window
// holds the event's attributes and the page's state as the event starts; an
// entry on an element holds only where and in which phase it got the event.
//
// The page posts the address it calls `ready` once it has loaded and two frames
// have passed, with its window and where its elements and words are, which the
// box's driver aims at. Its record holds the entries from the first trusted
// event of input on, and it posts it to `record` once nothing has happened for
// two seconds since, or after fifteen seconds with no input at all. Nothing
// reaches into the page from outside.
(() => {
  "use strict";

  const TYPES = [
    "pointerover", "pointerenter", "pointerdown", "pointermove", "pointerrawupdate", "pointerup", "pointercancel",
    "pointerout", "pointerleave", "gotpointercapture", "lostpointercapture",
    "mouseover", "mouseenter", "mousedown", "mousemove", "mouseup", "mouseout", "mouseleave",
    "click", "dblclick", "auxclick", "contextmenu", "wheel", "scroll", "scrollend",
    "keydown", "keypress", "keyup", "beforeinput", "textInput", "input", "change",
    "compositionstart", "compositionupdate", "compositionend",
    "focus", "blur", "focusin", "focusout", "select", "selectstart", "selectionchange",
    "dragstart", "drag", "dragenter", "dragover", "dragleave", "drop", "dragend",
    "copy", "cut", "paste",
  ];
  // The elements that input aims at, each of which also listens for itself.
  const ELEMENTS = ["target", "inner", "button", "text", "drag", "drop", "field", "edit"];
  const QUIET_MS = 2000;
  const NOTHING_MS = 15000;
  const SETTLED_MS = 1000;
  const UNSETTLED_MS = 5000;
  const base = location.pathname;
  const before = [];
  const events = [];
  let started = false;
  let posted = false;
  let quiet = 0;

  // A part of the record that throws gives its error's name, so that a page
  // that lacks something still posts the rest.
  function safe(read) {
    try {
      return read();
    } catch (error) {
      return "threw " + (error && error.name);
    }
  }

  function nameOf(node) {
    if (node === null || node === undefined) return null;
    if (node === window) return "window";
    if (node === document) return "document";
    if (node.nodeType === Node.TEXT_NODE) return "text in " + nameOf(node.parentNode);
    if (node.id) return "#" + node.id;
    return node.nodeName.toLowerCase();
  }

  function names(selector) {
    return Array.from(document.querySelectorAll(selector), nameOf);
  }

  function selection() {
    const s = getSelection();
    if (s === null) return null;
    return {
      type: s.type,
      anchor: [nameOf(s.anchorNode), s.anchorOffset],
      focus: [nameOf(s.focusNode), s.focusOffset],
      text: s.toString(),
    };
  }

  function state() {
    const field = document.getElementById("field");
    const edit = document.getElementById("edit");
    return {
      focus: safe(() => nameOf(document.activeElement)),
      hasFocus: safe(() => document.hasFocus()),
      hover: safe(() => names(":hover")),
      active: safe(() => names(":active")),
      selection: safe(selection),
      field: safe(() => [field.value, field.selectionStart, field.selectionEnd, field.selectionDirection]),
      edit: safe(() => edit.innerHTML),
      scrollY,
      activation: safe(() => [navigator.userActivation.isActive, navigator.userActivation.hasBeenActive]),
    };
  }

  function point(e) {
    return [e.clientX, e.clientY, e.screenX, e.screenY, e.movementX, e.movementY, e.buttons, e.pressure];
  }

  function modifiers(e) {
    return (e.altKey ? "Alt " : "") + (e.ctrlKey ? "Control " : "") + (e.metaKey ? "Meta " : "") +
      (e.shiftKey ? "Shift" : "");
  }

  function entry(e) {
    const r = {
      type: e.type, class: e.constructor.name, target: nameOf(e.target), listener: "window", phase: e.eventPhase,
      time: e.timeStamp, handled: performance.now(), trusted: e.isTrusted, bubbles: e.bubbles, cancelable: e.cancelable, composed: e.composed,
    };
    if (e instanceof UIEvent) {
      r.detail = e.detail;
      r.which = e.which;
      r.firesTouchEvents = e.sourceCapabilities ? e.sourceCapabilities.firesTouchEvents : null;
    }
    if (e instanceof MouseEvent) {
      Object.assign(r, {
        client: [e.clientX, e.clientY], screen: [e.screenX, e.screenY], page: [e.pageX, e.pageY],
        offset: [e.offsetX, e.offsetY], layer: [e.layerX, e.layerY], movement: [e.movementX, e.movementY],
        button: e.button, buttons: e.buttons, modifiers: modifiers(e).trim(), related: nameOf(e.relatedTarget),
      });
    }
    if (typeof PointerEvent !== "undefined" && e instanceof PointerEvent) {
      Object.assign(r, {
        pointerId: e.pointerId, pointerType: e.pointerType, isPrimary: e.isPrimary, size: [e.width, e.height],
        pressure: e.pressure, tangentialPressure: e.tangentialPressure, tilt: [e.tiltX, e.tiltY], twist: e.twist,
        angles: [e.altitudeAngle, e.azimuthAngle], persistentDeviceId: e.persistentDeviceId,
      });
      try {
        r.coalesced = e.getCoalescedEvents().map(point);
        r.predicted = e.getPredictedEvents().map(point);
      } catch (error) {
        r.coalesced = String(error);
      }
    }
    if (e instanceof WheelEvent) {
      Object.assign(r, {
        delta: [e.deltaX, e.deltaY, e.deltaZ], deltaMode: e.deltaMode,
        wheelDelta: [e.wheelDeltaX, e.wheelDeltaY, e.wheelDelta],
      });
    }
    if (e instanceof KeyboardEvent) {
      Object.assign(r, {
        key: e.key, code: e.code, keyCode: e.keyCode, charCode: e.charCode, location: e.location, repeat: e.repeat,
        isComposing: e.isComposing, modifiers: modifiers(e).trim(),
      });
    }
    if (e instanceof InputEvent) {
      Object.assign(r, {
        inputType: e.inputType, data: e.data, isComposing: e.isComposing,
        ranges: e.getTargetRanges ? e.getTargetRanges().length : null,
      });
    }
    if (e.type === "textInput") r.data = e.data;
    if (e instanceof FocusEvent) r.related = nameOf(e.relatedTarget);
    if (typeof DragEvent !== "undefined" && e instanceof DragEvent && e.dataTransfer) {
      r.dataTransfer = [Array.from(e.dataTransfer.types), e.dataTransfer.dropEffect, e.dataTransfer.effectAllowed];
    }
    if (typeof ClipboardEvent !== "undefined" && e instanceof ClipboardEvent && e.clipboardData) {
      r.clipboard = Array.from(e.clipboardData.types);
    }
    r.state = safe(state);
    return r;
  }

  function post(path, body) {
    return fetch(base + path, {method: "POST", body: JSON.stringify(body)});
  }

  function finish() {
    if (posted) return;
    posted = true;
    clearTimeout(quiet);
    post("/record", {format: 1, path: base, before, events, end: safe(state), window: measured()});
  }

  function heard() {
    clearTimeout(quiet);
    quiet = setTimeout(finish, QUIET_MS);
  }

  function isInput(e) {
    return e.isTrusted && (e instanceof MouseEvent || e instanceof KeyboardEvent);
  }

  function onWindow(e) {
    if (posted) return;
    if (!started && isInput(e)) started = true;
    (started ? events : before).push(safe(() => entry(e)));
    if (started) heard();
  }

  function onElement(e) {
    if (posted || !started) return;
    events.push({type: e.type, target: nameOf(e.target), listener: nameOf(e.currentTarget), phase: e.eventPhase});
  }

  for (const type of TYPES) addEventListener(type, onWindow, {capture: true});
  for (const id of ELEMENTS) {
    const element = document.getElementById(id);
    for (const type of TYPES) element.addEventListener(type, onElement);
  }

  // Keep the box's desktop quiet: no menu, and the drop zone takes the drop.
  addEventListener("contextmenu", (e) => e.preventDefault());
  const drop = document.getElementById("drop");
  for (const type of ["dragenter", "dragover", "drop"]) drop.addEventListener(type, (e) => e.preventDefault());
  document.getElementById("drag").addEventListener("dragstart", (e) => e.dataTransfer.setData("text/plain", "drag"));

  function rect(r) {
    return [r.left, r.top, r.width, r.height];
  }

  function words() {
    const text = document.getElementById("text").firstChild;
    const found = [];
    const range = document.createRange();
    let start = 0;
    for (const word of text.data.split(" ")) {
      range.setStart(text, start);
      range.setEnd(text, start + word.length);
      found.push([word, ...rect(range.getBoundingClientRect())]);
      start += word.length + 1;
    }
    return found;
  }

  function measured() {
    return {
      devicePixelRatio, screenX, screenY, outerWidth, outerHeight, innerWidth, innerHeight,
      screen: [screen.width, screen.height, screen.availWidth, screen.availHeight],
    };
  }

  // Chrome may still lay out its window when the page has loaded, such as for a bar above the page. So the page is ready
  // once its window has measured the same for SETTLED_MS, or after UNSETTLED_MS at most.
  function whenSettled(then) {
    const started = performance.now();
    let last = "";
    let since = started;
    (function look() {
      const now = performance.now();
      const size = JSON.stringify(measured());
      if (size !== last) {
        last = size;
        since = now;
      }
      if (now - since >= SETTLED_MS || now - started >= UNSETTLED_MS) then();
      else setTimeout(look, 50);
    })();
  }

  function ready() {
    const elements = {};
    for (const id of ELEMENTS) elements[id] = safe(() => rect(document.getElementById(id).getBoundingClientRect()));
    post("/ready", {
      ...measured(),
      hasFocus: safe(() => document.hasFocus()), isSecureContext, elements, words: safe(words),
    });
    quiet = setTimeout(finish, NOTHING_MS);
  }

  addEventListener("load", () => requestAnimationFrame(() => requestAnimationFrame(() => whenSettled(ready))));
})();
