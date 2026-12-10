// What document.domain does where a Page's settings or a header change it, in the case that the page's query names:
// "secure", a page at http://127.0.0.1 that asked for a site-keyed agent cluster, whose frame of its origin reads
// Notification.permission as it and the page set the domain; "origin isolation header off", a page at http://127.0.0.1
// in an origin-keyed agent cluster, which sets the domain with OriginIsolationHeader off, and touches a frame of its
// origin that set none; "document.open alias removal", a page at http://dd.test that opens a frame's document of its
// origin with DocumentOpenOriginAliasRemoval on, then sets its domain and touches that frame; "isolated frames", the
// "secure" page with two frames of its origin that Document-Isolation-Policy isolates, one of which navigates itself to
// about:blank once the page has set its domain, which the other then touches, and the load that the other's element
// hears as the page navigates it to a fragment; and "public suffix host", a page at http://s3.amazonaws.com, a public
// suffix itself, whose frame at foo.amazonaws.com, of another site, sets amazonaws.com as the page does. A read that
// fails is also made where nothing catches it, for the console's message of it. The page's origin is named PAGE.
(async () => {
  const name = new URLSearchParams(location.search).get("case");
  const named = (text) => String(text).replaceAll(self.origin, "PAGE");
  const attempt = (action) => {
    try {
      return named(action());
    } catch (error) {
      return named(`${error.name}: ${error.message}`);
    }
  };
  const set = (value) =>
    attempt(() => {
      document.domain = value;
      return `set ${document.domain}`;
    });
  const touch = (frame) => {
    const result = attempt(() => `reached ${frame.contentWindow.document.title}`);
    if (!result.startsWith("reached")) {
      const target = new EventTarget();
      target.addEventListener("read", () => frame.contentWindow.document);
      target.dispatchEvent(new Event("read"));
    }
    return result;
  };

  const waiting = new Map();
  const wait = (key) => new Promise((resolve) => waiting.set(key, resolve));
  addEventListener("message", (event) => {
    const key = event.data.reply !== undefined ? `reply ${event.data.reply}` : `${event.data.id} loaded`;
    const resolve = waiting.get(key);
    if (resolve) {
      waiting.delete(key);
      resolve(event.data.value);
    }
  });
  let replies = 0;
  const ask = async (frame, request) => {
    const reply = replies++;
    const answer = wait(`reply ${reply}`);
    frame.contentWindow.postMessage({ ...request, reply }, "*");
    return named(await answer);
  };
  const open = async (id, path = "frame", origin = "") => {
    const frame = document.createElement("iframe");
    frame.src = `${origin}/${path}?id=${id}`;
    const loaded = Promise.all([
      wait(`${id} loaded`),
      new Promise((resolve) => frame.addEventListener("load", resolve, { once: true })),
    ]);
    document.body.append(frame);
    await loaded;
    return frame;
  };

  const record = {};
  if (name === "isolated frames") {
    record["page sets 127.0.0.1"] = set("127.0.0.1");
    const navigating = await open("navigating", "isolated-frame");
    const other = await open("other", "isolated-frame");
    const blank = new Promise((resolve) => navigating.addEventListener("load", resolve, { once: true }));
    record["frame navigates itself to about:blank"] = await ask(navigating, { do: "go", url: "about:blank" });
    await blank;
    record["other frame to the about:blank"] = await ask(other, { do: "touch", frame: 0 });
    let loads = 0;
    other.addEventListener("load", () => loads++);
    other.contentWindow.location.href = `${other.src}#fragment`;
    await new Promise((resolve) => setTimeout(resolve, 500));
    record["owner's loads, page navigates other frame to a fragment"] = String(loads);
    return record;
  }
  if (name === "public suffix host") {
    const frame = await open("suffix", "frame", `${location.protocol}//foo.amazonaws.com:${location.port}`);
    record["page sets amazonaws.com"] = set("amazonaws.com");
    record["frame sets amazonaws.com"] = await ask(frame, { do: "set", value: "amazonaws.com" });
    record["page's contentDocument"] = String(frame.contentDocument !== null);
    record["page to frame"] = touch(frame);
    return record;
  }
  const frame = await open(name.replaceAll(" ", "-"));
  if (name === "secure") {
    record["page's permission"] = Notification.permission;
    record["frame's permission"] = await ask(frame, { do: "permission" });
    record["frame sets 127.0.0.1"] = await ask(frame, { do: "set", value: "127.0.0.1" });
    record["frame's permission, frame set"] = await ask(frame, { do: "permission" });
    record["page's permission, frame set"] = Notification.permission;
    record["page sets 127.0.0.1"] = set("127.0.0.1");
    record["frame's permission, both set"] = await ask(frame, { do: "permission" });
  } else if (name === "origin isolation header off") {
    record["page's originAgentCluster"] = String(self.originAgentCluster);
    record["page sets 127.0.0.1"] = set("127.0.0.1");
    record["page to frame"] = touch(frame);
  } else if (name === "document.open alias removal") {
    frame.contentDocument.open();
    frame.contentDocument.write("<title>opened</title>");
    frame.contentDocument.close();
    record["page sets dd.test"] = set("dd.test");
    record["page to frame"] = touch(frame);
    record["frame's contentDocument"] = String(frame.contentDocument !== null);
  }
  return record;
})()
