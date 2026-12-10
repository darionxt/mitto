// What document.domain does in a page at http://dd.test, whose query names two more ports, with frames of
// tests/document_domain_frame.js's documents: what its setter throws, of a document of no window, of one whose frame
// went, of a data: URL, under a sandbox, and for a domain that does not parse, is empty, is no suffix of the host or is
// a top-level domain, what it sets, canonicalized, and what it ignores in an origin-keyed agent cluster; then what the
// page and its frames of its site, at a.dd.test and at b.dd.test on another port, and of its own origin, reach of each
// other as they set it, alike or not, or one alone, what touching a document they may not reach says, what the named
// getter gives of a frame named by its window's name, and what a document that the page's document.open() aliased
// reaches; then the domain that frames which take the page's origin share with it, an initial empty document and a
// srcdoc made before it set its own, a srcdoc made after, an about:blank that it navigated a frame to and a sandboxed
// srcdoc, and what each reaches of a frame of the page's origin that set none; and what commits: whether a frame's
// document of the page's origin keeps the window of its initial one before and after the page set its domain, whether a
// javascript: URL's result keeps the domain that its frame set, whether a fragment navigation of a frame that set the
// same domain commits at once, and whether the frame's element hears load after a fragment navigation of a frame whose
// popstate listener sets a domain that lets the page reach it, or one that parts them; and what the named getter gives
// of a frame of another site's frame, both of which set their site's domain, to the page, whose process has neither, by
// a name that its window took, and by one that is also its element's; and which listeners at a frame's window hear its
// event once the frame's domain parts it from the page: the page's function, which the page added, and the frame's
// object, which the page added too, whether the frame's setTimeout, which the page took before and calls then, runs its
// function, and what a resolver of a frame does whose first lookup parts it from the page as the page evaluates an
// expression of two prefixes by it; and which element a frame's navigate event names as its source as a link of the
// page navigates the frame, one of the page's origin that set no domain and one of A that set the page's. A read that
// fails is also made where nothing catches it, for the console's message of it. Origins are named PAGE for the page's,
// A and B for the frames of its site, and IP for http://127.0.0.1 at the second port of the query.
(async () => {
  const [port1, port2] = location.search.slice(1).split(",");
  const at = (host, port = location.port) => `http://${host}:${port}`;
  const names = [
    [at("dd.test"), "PAGE"],
    [at("a.dd.test"), "A"],
    [at("b.dd.test", port1), "B"],
    [at("127.0.0.1", port2), "IP"],
  ].sort(([a], [b]) => b.length - a.length);
  const named = (text) => names.reduce((result, [origin, name]) => result.replaceAll(origin, name), String(text));
  const attempt = (action) => {
    try {
      return named(action());
    } catch (error) {
      return named(`${error.name}: ${error.message}`);
    }
  };
  const set = (doc, value) =>
    attempt(() => {
      doc.domain = value;
      return `set ${doc.domain}`;
    });
  // Each read that fails is made again where nothing catches it, so that the console has the message that names what
  // parted the windows, which the SecurityError itself does not.
  const uncaught = (action) => {
    const target = new EventTarget();
    target.addEventListener("read", action);
    target.dispatchEvent(new Event("read"));
  };
  const touch = (frame) => {
    const result = attempt(() => `reached ${frame.contentWindow.document.title}`);
    if (!result.startsWith("reached")) {
      uncaught(() => frame.contentWindow.document);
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
  const askWindow = async (target, request) => {
    const reply = replies++;
    const answer = wait(`reply ${reply}`);
    target.postMessage({ ...request, reply }, "*");
    return named(await answer);
  };
  const ask = (frame, request) => askWindow(frame.contentWindow, request);
  const open = async (origin, id, sandbox, marked = false) => {
    const frame = document.createElement("iframe");
    if (sandbox) {
      frame.sandbox = sandbox;
    }
    frame.src = `${origin}/frame?id=${id}`;
    const loaded = wait(`${id} loaded`);
    document.body.append(frame);
    // A global of the initial empty document's window, which its next document has if it keeps the window.
    if (marked) {
      frame.contentWindow.marker = "kept";
    }
    await loaded;
    return frame;
  };
  const indexOf = (frame) => [...Array(length).keys()].find((n) => window[n] === frame.contentWindow);
  const loaded = (frame) => new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
  const srcdoc = async (html, sandbox) => {
    const frame = document.createElement("iframe");
    if (sandbox !== undefined) {
      frame.sandbox = sandbox;
    }
    frame.srcdoc = html;
    const load = loaded(frame);
    document.body.append(frame);
    await load;
    return frame;
  };
  // What a script of `from`'s window reaches of `to`'s document.
  const reach = (from, to) =>
    named(
      from.contentWindow.Function(
        "frame",
        "try { return 'reached ' + frame.document.title; } catch (error) { return error.name + ': ' + error.message; }",
      )(to.contentWindow),
    );

  const record = {};
  const removed = document.createElement("iframe");
  document.body.append(removed);
  const removedDocument = removed.contentDocument;
  removed.remove();
  record.setter = {
    "new Document": set(new Document(), "dd.test"),
    createHTMLDocument: set(document.implementation.createHTMLDocument(), "dd.test"),
    createDocument: set(document.implementation.createDocument(null, ""), "dd.test"),
    template: set(document.createElement("template").content.ownerDocument, "dd.test"),
    "removed frame": set(removedDocument, "dd.test"),
    "removed frame's domain": removedDocument.domain,
    space: set(document, "a b"),
    empty: set(document, ""),
    "not a suffix": set(document, "x.test"),
    "longer than the host": set(document, "z.dd.test"),
    "trailing dot": set(document, "dd.test."),
    "top-level domain": set(document, "test"),
    "page's domain": document.domain,
  };

  const dataFrame = document.createElement("iframe");
  const dataSet = new Promise((resolve) =>
    addEventListener("message", function listener(event) {
      if (event.source === dataFrame.contentWindow) {
        removeEventListener("message", listener);
        resolve(event.data);
      }
    }),
  );
  dataFrame.src = `data:text/html,${encodeURIComponent(`<script>
    let set;
    try { document.domain = "dd.test"; set = "set"; } catch (error) { set = error.name + ": " + error.message; }
    parent.postMessage({ set, domain: document.domain }, "*");
  <\/script>`)}`;
  document.body.append(dataFrame);
  record.setter["data: URL"] = await dataSet;
  const sandboxed = await open(at("dd.test"), "s", "allow-scripts allow-same-origin");
  record.setter.sandboxed = await ask(sandboxed, { do: "set", value: "dd.test" });
  const ip = await open(at("127.0.0.1", port2), "ip");
  record.setter["IP address, no suffix"] = await ask(ip, { do: "set", value: "0.0.1" });
  record.setter["origin-keyed"] = await ask(ip, { do: "set", value: "127.0.0.1" });
  record.setter["origin-keyed's domain"] = await ask(ip, { do: "domain" });

  const a = await open(at("a.dd.test"), "a");
  const b = await open(at("b.dd.test", port1), "b");
  const c = await open(at("dd.test"), "c");
  const d = await open(at("dd.test"), "d");
  const early = document.createElement("iframe");
  document.body.append(early);
  const earlySrcdoc = await srcdoc("<title>early srcdoc</title>");
  const keptBefore = await open(at("dd.test"), "kept-before", undefined, true);
  const access = {};
  access["page to A"] = touch(a);
  access["A names its window"] = await ask(a, { do: "name", value: "innerA" });
  access["named A"] = String(window.innerA === a.contentWindow);
  access["A sets DD.TEST"] = await ask(a, { do: "set", value: "DD.TEST" });
  access["page to A, A set"] = touch(a);
  access["A to page, A set"] = await ask(a, { do: "touch" });
  d.contentDocument.open();
  d.contentDocument.write("<title>d</title>");
  d.contentDocument.close();
  access["page sets %64d.test"] = set(document, "%64d.test");
  access["page to A, both set"] = touch(a);
  access["A to page, both set"] = await ask(a, { do: "touch" });
  access["A's frameElement"] = await ask(a, { do: "frameElement" });
  access["A's location"] = attempt(() => a.contentWindow.location.href);
  access["A's contentDocument"] = String(a.contentDocument !== null);
  access["named A, both set"] = String(window.innerA === a.contentWindow);
  access["page to C, page set"] = touch(c);
  access["C to page, page set"] = await ask(c, { do: "touch" });
  access["C's contentDocument"] = String(c.contentDocument !== null);
  access["page to D, aliased"] = touch(d);
  access["D's domain"] = d.contentDocument.domain;
  access["D to C"] = reach(d, c);
  access["page to B, page set"] = touch(b);
  access["B sets b.dd.test"] = await ask(b, { do: "set", value: "b.dd.test" });
  access["page to B, not alike"] = touch(b);
  access["B sets dd.test"] = await ask(b, { do: "set", value: "dd.test" });
  access["page to B, alike"] = touch(b);
  access["A to B"] = await ask(a, { do: "touch", frame: indexOf(b) });
  access["new Document's domain"] = new Document().domain;
  access["page's origin"] = named(self.origin);
  record.access = access;

  const inherited = {};
  inherited["initial empty's domain"] = early.contentDocument.domain;
  inherited["page to initial empty"] = touch(early);
  inherited["initial empty to C"] = reach(early, c);
  inherited["srcdoc's domain"] = earlySrcdoc.contentDocument.domain;
  inherited["page to srcdoc"] = touch(earlySrcdoc);
  inherited["srcdoc to C"] = reach(earlySrcdoc, c);
  const late = await srcdoc("<title>late srcdoc</title>");
  inherited["late srcdoc's domain"] = late.contentDocument.domain;
  inherited["page to late srcdoc"] = touch(late);
  inherited["late srcdoc to C"] = reach(late, c);
  const blank = document.createElement("iframe");
  blank.src = "data:text/html,<title>data</title>";
  const dataLoad = loaded(blank);
  document.body.append(blank);
  await dataLoad;
  const blankLoad = loaded(blank);
  blank.src = "about:blank";
  await blankLoad;
  inherited["about:blank's domain"] = blank.contentDocument.domain;
  inherited["page to about:blank"] = touch(blank);
  inherited["about:blank to C"] = reach(blank, c);
  const sandboxedSrcdoc = await srcdoc("<title>sandboxed srcdoc</title>", "allow-same-origin");
  inherited["sandboxed srcdoc's domain"] = sandboxedSrcdoc.contentDocument.domain;
  inherited["sandboxed srcdoc sets"] = set(sandboxedSrcdoc.contentDocument, "dd.test");
  record.inherited = inherited;

  const commits = {};
  commits["window kept, before the page set"] = await ask(keptBefore, { do: "marker" });
  const keptAfter = await open(at("dd.test"), "kept-after", undefined, true);
  commits["window kept, after the page set"] = await ask(keptAfter, { do: "marker" });
  const js = await open(at("a.dd.test"), "js");
  commits["js frame sets dd.test"] = await ask(js, { do: "set", value: "dd.test" });
  const jsLoad = loaded(js);
  commits["page navigates js frame to javascript:"] = attempt(() => {
    js.contentWindow.location.href = "javascript:'<title>js result</title>'";
    return "navigated";
  });
  await jsLoad;
  commits["page to js result"] = touch(js);
  commits["js result's domain"] = attempt(() => js.contentDocument.domain);
  commits["page navigates A to a fragment"] = attempt(() => {
    a.contentWindow.location.hash = "at-once";
    return a.contentWindow.location.hash;
  });
  // How often a frame's element hears load in the 500 ms after the page navigates the frame to `fragment`, once the
  // frame has loaded.
  const opened = async (origin, id) => {
    const frame = document.createElement("iframe");
    frame.src = `${origin}/frame?id=${id}`;
    const ready = Promise.all([wait(`${id} loaded`), loaded(frame)]);
    document.body.append(frame);
    await ready;
    return frame;
  };
  const loadsAfter = async (frame, fragment) => {
    let loads = 0;
    frame.addEventListener("load", () => loads++);
    frame.contentWindow.location.href = `${frame.src}#${fragment}`;
    await new Promise((resolve) => setTimeout(resolve, 500));
    return String(loads);
  };
  const joining = await opened(at("a.dd.test"), "joining");
  commits["joining frame arms popstate"] = await ask(joining, { do: "popstate", value: "dd.test" });
  commits["owner's loads, frame joins in popstate"] = await loadsAfter(joining, "joined");
  commits["joining frame's domain"] = await ask(joining, { do: "domain" });
  const leaving = await opened(at("x.a.dd.test"), "leaving");
  commits["leaving frame sets dd.test"] = await ask(leaving, { do: "set", value: "dd.test" });
  commits["leaving frame arms popstate"] = await ask(leaving, { do: "popstate", value: "a.dd.test" });
  commits["owner's loads, frame leaves in popstate"] = await loadsAfter(leaving, "left");
  commits["leaving frame's domain"] = await ask(leaving, { do: "domain" });
  record.commits = commits;

  const views = {};
  const outer = await open(at("a.other.test"), "outer");
  views["outer nests inner"] = await ask(outer, {
    do: "nest",
    src: `${at("b.other.test")}/frame?id=inner`,
    name: "element-name",
  });
  const inner = outer.contentWindow.frames[0];
  views["inner names its window"] = await askWindow(inner, { do: "name", value: "window-name" });
  views["inner sets other.test"] = await askWindow(inner, { do: "set", value: "other.test" });
  views["outer sets other.test"] = await ask(outer, { do: "set", value: "other.test" });
  views["outer finds inner by its window's name"] = await ask(outer, { do: "named", value: "window-name" });
  views["page finds inner by its window's name"] = attempt(() => String(outer.contentWindow["window-name"] === inner));
  views["inner takes its element's name"] = await askWindow(inner, { do: "name", value: "element-name" });
  views["page finds inner by its element's name"] = attempt(() =>
    String(outer.contentWindow["element-name"] === inner),
  );
  record.views = views;

  const callbacks = {};
  const parting = await open(at("a.dd.test"), "parting");
  callbacks["frame sets dd.test"] = await ask(parting, { do: "set", value: "dd.test" });
  callbacks["frame makes an object listener"] = await ask(parting, { do: "listener object" });
  let heard = 0;
  parting.contentWindow.addEventListener("ping", () => heard++);
  parting.contentWindow.addEventListener("ping", parting.contentWindow.listenerObject);
  const frameSetTimeout = parting.contentWindow.setTimeout;
  callbacks["frame fires"] = `${await ask(parting, { do: "fire", type: "ping" })}, page heard ${heard}`;
  callbacks["frame sets a.dd.test"] = await ask(parting, { do: "set", value: "a.dd.test" });
  const firedOnceParted = await ask(parting, { do: "fire", type: "ping" });
  callbacks["frame fires once parted"] = `${firedOnceParted}, page heard ${heard}`;
  let ticks = 0;
  const timer = frameSetTimeout.call(parting.contentWindow, () => ticks++, 0);
  await new Promise((resolve) => setTimeout(resolve, 200));
  callbacks["page calls the frame's setTimeout once parted"] = `${timer > 0 ? "a timer" : timer}, ran ${ticks}`;
  const resolving = await open(at("a.dd.test"), "resolving");
  callbacks["resolving frame sets dd.test"] = await ask(resolving, { do: "set", value: "dd.test" });
  callbacks["resolving frame makes a resolver that sets a.dd.test"] = await ask(resolving, {
    do: "parting resolver",
    value: "a.dd.test",
  });
  const resolver = resolving.contentWindow.partingResolver;
  callbacks["page evaluates two prefixes by it"] = attempt(() => {
    const result = document.evaluate("//a:x | //b:y", document, resolver, XPathResult.ANY_TYPE, null);
    return `evaluated, type ${result.resultType}`;
  });
  callbacks["resolver's lookups"] = String(resolver.lookups);
  record.callbacks = callbacks;

  const navigate = {};
  const sourceOf = async (frame, name) => {
    await ask(frame, { do: "arm navigate" });
    const link = document.createElement("a");
    link.id = "link";
    link.href = `${frame.src}#source`;
    link.target = name;
    document.body.append(link);
    link.click();
    link.remove();
    return ask(frame, { do: "navigate source" });
  };
  const own = await open(at("dd.test"), "own");
  navigate["frame of the page's origin takes a name"] = await ask(own, { do: "name", value: "own" });
  navigate["page's link navigates it"] = await sourceOf(own, "own");
  const joined = await open(at("a.dd.test"), "joined");
  navigate["frame of A sets dd.test"] = await ask(joined, { do: "set", value: "dd.test" });
  navigate["frame of A takes a name"] = await ask(joined, { do: "name", value: "joined" });
  navigate["page's link navigates frame of A"] = await sourceOf(joined, "joined");
  record.navigate = navigate;
  return record;
})()
