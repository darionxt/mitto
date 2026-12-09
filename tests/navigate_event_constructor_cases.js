// NavigateEvent's constructor, which tests/test_page_navigate_event_constructor.py runs in a Page that a Session
// opened and compares with what Chrome 157 gave for the same script on the same page, in
// tests/data/navigate_event_constructor_cases.json: its arguments and the required members of its dictionary, each
// member as the event gives it back, intercept() and scroll() of an event that no navigation fired, such an event
// dispatched at the window's navigation, and the constructor of a frame's window before and after the frame goes. A
// destination comes only from a navigate event that the window fires, here for a pushState(). Its value is a promise
// of the record, each case's value or error by name.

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

  run("length", () => NavigateEvent.length);
  run("one_argument", () => new NavigateEvent("navigate"));
  run("called_as_function", () => NavigateEvent("navigate", {}));
  run("init_undefined", () => new NavigateEvent("navigate", undefined));
  run("init_null", () => new NavigateEvent("navigate", null));
  run("init_number", () => new NavigateEvent("navigate", 1));
  run("init_empty", () => new NavigateEvent("navigate", {}));
  run("no_destination", () => new NavigateEvent("navigate", { signal: new AbortController().signal }));
  run("bad_destination_before_signal", () => new NavigateEvent("navigate", { destination: {} }));

  const trusted = await new Promise((resolve) => {
    navigation.addEventListener("navigate", resolve, { once: true });
    history.pushState(null, "", "#constructed");
  });
  const destination = trusted.destination;
  const controller = new AbortController();
  const signal = controller.signal;

  run("no_signal", () => new NavigateEvent("navigate", { destination }));
  run("bad_signal", () => new NavigateEvent("navigate", { destination, signal: {} }));
  run("bad_type", () => new NavigateEvent("navigate", { navigationType: "nope", destination, signal }));
  run("bad_form_data", () => new NavigateEvent("navigate", { destination, signal, formData: 1 }));
  run("bad_source_element", () => new NavigateEvent("navigate", { destination, signal, sourceElement: document }));
  run("download_request_number", () => new NavigateEvent("navigate", { destination, signal, downloadRequest: 1 }).downloadRequest);

  const plain = new NavigateEvent("plain", { destination, signal });
  run("defaults", () =>
    [
      plain.type,
      plain.navigationType,
      plain.destination === destination,
      plain.canIntercept,
      plain.userInitiated,
      plain.hashChange,
      plain.signal === signal,
      show(plain.formData),
      show(plain.downloadRequest),
      show(plain.info),
      plain.hasUAVisualTransition,
      show(plain.sourceElement),
      plain.isTrusted,
      plain.bubbles,
      plain.cancelable,
      plain.composed,
      plain.defaultPrevented,
      plain.eventPhase,
    ].join(","),
  );
  run("info_absent_is_own", () => "info" in plain && Object.prototype.hasOwnProperty.call(plain, "info"));

  const formData = new FormData();
  const info = { some: "object with identity" };
  const link = document.createElement("a");
  const full = new NavigateEvent("navigate", {
    navigationType: "traverse",
    destination,
    canIntercept: true,
    userInitiated: true,
    hashChange: true,
    signal,
    formData,
    downloadRequest: "file.txt",
    info,
    hasUAVisualTransition: true,
    sourceElement: link,
    bubbles: true,
    cancelable: true,
    composed: true,
  });
  run("every_member", () =>
    [
      full.navigationType,
      full.destination === destination,
      full.canIntercept,
      full.userInitiated,
      full.hashChange,
      full.signal === signal,
      full.formData === formData,
      full.downloadRequest,
      full.info === info,
      full.hasUAVisualTransition,
      full.sourceElement === link,
      full.isTrusted,
      full.bubbles,
      full.cancelable,
      full.composed,
    ].join(","),
  );
  run("info_null", () => new NavigateEvent("navigate", { destination, signal, info: null }).info);
  run("info_number", () => new NavigateEvent("navigate", { destination, signal, info: 3 }).info);
  run("download_request_empty", () => new NavigateEvent("navigate", { destination, signal, downloadRequest: "" }).downloadRequest);
  run("each_type", () =>
    ["push", "replace", "reload", "traverse"]
      .map((navigationType) => new NavigateEvent("navigate", { navigationType, destination, signal }).navigationType)
      .join(","),
  );
  run("signal_of_trusted_event", () => new NavigateEvent("navigate", { destination, signal: trusted.signal }).signal === trusted.signal);
  run("signal_follows_its_controller", () => {
    const own = new AbortController();
    const event = new NavigateEvent("navigate", { destination, signal: own.signal });
    own.abort();
    return [event.signal.aborted, show(event.signal.reason)].join(",");
  });

  run("intercept", () => full.intercept());
  run("intercept_with_handler", () => full.intercept({ handler: () => {} }));
  run("scroll", () => full.scroll());
  full.preventDefault();
  run("prevented", () => full.defaultPrevented);
  run("intercept_after_prevent_default", () => full.intercept());
  run("scroll_after_prevent_default", () => full.scroll());

  const heard = [];
  const listener = (event) => {
    heard.push([event.isTrusted, event.navigationType, event.canIntercept, event === dispatched].join(":"));
    try {
      event.intercept();
    } catch (e) {
      heard.push(e.name);
    }
    event.preventDefault();
  };
  const dispatched = new NavigateEvent("navigate", { destination, signal, cancelable: true, canIntercept: true });
  navigation.addEventListener("navigate", listener);
  run("dispatched_at_navigation", () => navigation.dispatchEvent(dispatched));
  navigation.removeEventListener("navigate", listener);
  run("heard", () => heard.join("|"));
  run("url_after_dispatch", () => location.hash);
  run("entries_after_dispatch", () => navigation.entries().length);

  const frame = document.createElement("iframe");
  document.body.append(frame);
  const frameWindow = frame.contentWindow;
  const FrameNavigateEvent = frameWindow.NavigateEvent;
  run("frame_constructor_is_its_own", () => FrameNavigateEvent !== NavigateEvent);
  const frameEvent = new FrameNavigateEvent("navigate", { destination, signal: new frameWindow.AbortController().signal });
  run("frame_prototype", () => Object.getPrototypeOf(frameEvent) === frameWindow.NavigateEvent.prototype);
  run("frame_intercept", () => frameEvent.intercept());
  frame.remove();
  run("detached_intercept", () => frameEvent.intercept());
  run("detached_scroll", () => frameEvent.scroll());
  run("detached_constructor", () => new FrameNavigateEvent("navigate", { destination, signal }).navigationType);
  run("detached_new_event_intercept", () => new FrameNavigateEvent("navigate", { destination, signal }).intercept());

  return cases;
})()
