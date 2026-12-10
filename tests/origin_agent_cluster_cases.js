// What the Origin-Agent-Cluster header gives the frames of a page at http://127.0.0.1, whose query names the ports of
// more servers of tests/origin_agent_cluster_frame.js's documents: originAgentCluster by header, host and scheme, as the
// first document of an origin in the browsing context group fixes it, one under a sandbox too, of local documents under
// a frame that asked for a site-keyed agent cluster, whether a WebAssembly.Module goes between frames, or from a data:
// URL's document to itself, and what touching another frame's document says, also from a function of a removed frame
// where nothing catches it, which a console reports with what tells a frame in the page's process from one in another.
// Origins are named as IP<n> for http://127.0.0.1 at the nth port of the query, whose first is the page's, PAGE for the
// page's, and by host for the others, at the page's port.
(async () => {
  const ports = location.search.slice(1).split(",");
  const ip = (n) => `http://127.0.0.1:${ports[n]}`;
  const at = (host) => `http://${host}:${location.port}`;
  const names = [[location.origin, "PAGE"]];
  ports.forEach((port, n) => n && names.push([ip(n), `IP${n}`]));
  for (const host of ["localhost", "a.localhost", "a.oac.test", "b.oac.test", "c.oac.test"]) {
    names.push([at(host), host.toUpperCase()]);
  }
  names.sort(([a], [b]) => b.length - a.length);
  const named = (text) => names.reduce((result, [origin, name]) => result.replaceAll(origin, name), String(text));

  const waiting = new Map();
  const wait = (key) => new Promise((resolve) => waiting.set(key, resolve));
  const pageGot = [];
  addEventListener("messageerror", () => pageGot.push("messageerror"));
  addEventListener("message", (event) => {
    const data = event.data;
    if (data instanceof WebAssembly.Module) {
      pageGot.push("module");
      return;
    }
    const key = data.reply !== undefined ? `reply ${data.reply}` : data.oac !== undefined ? `${data.id} oac` : `${data.id} got`;
    const resolve = waiting.get(key);
    if (resolve) {
      waiting.delete(key);
      resolve(data.oac !== undefined ? data.oac : data.got !== undefined ? data.got : data.value);
    }
  });

  let frames = 0;
  async function open(origin, header, { repeat = 1, sandbox = false } = {}) {
    const id = `f${frames++}`;
    const query = new URLSearchParams({ id });
    if (header !== undefined) {
      query.set("h", header);
      query.set("n", repeat);
    }
    const frame = document.createElement("iframe");
    if (sandbox) {
      frame.sandbox = "allow-scripts";
    }
    frame.src = `${origin}/oac?${query}`;
    const oac = wait(`${id} oac`);
    document.body.append(frame);
    return { frame, id, oac: await oac };
  }
  const indexOf = (frame) => {
    for (let n = 0; n < length; n++) {
      if (window[n] === frame.contentWindow) {
        return n;
      }
    }
    return -1;
  };
  let replies = 0;
  async function ask(frame, request) {
    const reply = replies++;
    const answer = wait(`reply ${reply}`);
    frame.contentWindow.postMessage({ ...request, reply }, "*");
    return answer;
  }
  async function moduleBetween(from, to) {
    const got = Promise.race([wait(`${to.id} got`), new Promise((resolve) => setTimeout(() => resolve("nothing"), 3000))]);
    await ask(from.frame, { do: "module", to: indexOf(to.frame) });
    return got;
  }
  const loaded = (frame) => new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
  const touch = (target) => {
    try {
      void target.document;
      return "reached";
    } catch (error) {
      return named(`${error.name}: ${error.message}`);
    }
  };

  const record = { header: {}, host: {}, first: {}, sandbox: {}, local: {}, module: {}, touch: {} };

  // Each by itself, of an origin that no other document has.
  const none = await open(ip(1));
  const siteKeyed = await open(ip(2), "?0");
  const originKeyed = await open(ip(3), "?1");
  record.header["none"] = none.oac;
  record.header["?0"] = siteKeyed.oac;
  record.header["?1"] = originKeyed.oac;
  record.header["?0 twice"] = (await open(ip(4), "?0", { repeat: 2 })).oac;
  record.header["0"] = (await open(ip(5), "0")).oac;
  record.header["?0;a=1"] = (await open(ip(6), "?0;a=1")).oac;
  record.header["?0;a=1."] = (await open(ip(19), "?0;a=1.")).oac;
  record.header["?0;a=:Zm9.:"] = (await open(ip(20), "?0;a=:Zm9.:")).oac;
  record.host["localhost ?0"] = (await open(at("localhost"), "?0")).oac;
  record.host["a.localhost ?0"] = (await open(at("a.localhost"), "?0")).oac;
  const insecureOriginKeyed = await open(at("a.oac.test"), "?1");
  const insecureNone = await open(at("b.oac.test"));
  record.host["insecure ?1"] = insecureOriginKeyed.oac;
  record.host["insecure none"] = insecureNone.oac;
  record.host["insecure ?0"] = (await open(at("c.oac.test"), "?0")).oac;

  // Two documents of one origin: the first fixes what the second gets.
  record.first["none then ?0"] = [(await open(ip(7))).oac, (await open(ip(7), "?0")).oac];
  record.first["?0 then none"] = [(await open(ip(8), "?0")).oac, (await open(ip(8))).oac];
  record.first["?1 then ?0"] = [(await open(ip(9), "?1")).oac, (await open(ip(9), "?0")).oac];
  record.first["?0 then ?1"] = [(await open(ip(10), "?0")).oac, (await open(ip(10), "?1")).oac];
  const removed = await open(ip(11));
  removed.frame.remove();
  record.first["none removed then ?0"] = [removed.oac, (await open(ip(11), "?0")).oac];
  const navigated = await open(ip(12));
  const next = wait(`${navigated.id} oac`);
  navigated.frame.src = `${ip(12)}/oac?id=${navigated.id}&h=%3F0&n=1`;
  record.first["none navigated to ?0"] = [navigated.oac, await next];

  // A frame under the iframe's sandbox, that asked for an origin-keyed agent cluster or for nothing, then a document of
  // its URL's origin that asks for a site-keyed one.
  record.sandbox["?1 then ?0"] = [(await open(ip(18), "?1", { sandbox: true })).oac, (await open(ip(18), "?0")).oac];
  record.sandbox["none then ?0"] = [(await open(ip(21), undefined, { sandbox: true })).oac, (await open(ip(21), "?0")).oac];

  // Local documents under a frame that asked for a site-keyed agent cluster, and under an insecure one.
  const parent = await open(ip(13), "?0");
  for (const kind of ["initial about:blank", "about:blank", "srcdoc", "blob:", "javascript:", "data:", "sandboxed srcdoc"]) {
    record.local[kind] = await ask(parent.frame, { do: "local", kind });
  }
  record.local["insecure about:blank"] = await ask(insecureNone.frame, { do: "local", kind: "about:blank" });

  // A WebAssembly.Module stays in its agent cluster.
  const sender = await open(ip(14), "?0");
  const receiver = await open(ip(15), "?0");
  const defaultSender = await open(ip(16));
  const defaultReceiver = await open(ip(17));
  record.module["?0 to ?0 of its site"] = await moduleBetween(sender, receiver);
  record.module["?0 to none of its site"] = await moduleBetween(sender, defaultReceiver);
  record.module["none to none of its site"] = await moduleBetween(defaultSender, defaultReceiver);
  record.module["insecure ?1 to insecure none of its site"] = await moduleBetween(insecureOriginKeyed, insecureNone);
  record.module["data: to itself"] = await ask(parent.frame, { do: "local", kind: "data: module to itself" });
  const toPageGot = new Promise((resolve) => setTimeout(resolve, 1000));
  receiver.frame.contentWindow.postMessage(new WebAssembly.Module(new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0])), "*");
  record.module["page to ?0"] = await Promise.race([wait(`${receiver.id} got`), toPageGot.then(() => "nothing")]);

  // Touching a frame's document says its origin only where the frame is in another process.
  record.touch["page to none"] = touch(none.frame.contentWindow);
  record.touch["page to ?0"] = touch(siteKeyed.frame.contentWindow);
  record.touch["page to ?1"] = touch(originKeyed.frame.contentWindow);
  record.touch["?1 to page"] = named(await ask(originKeyed.frame, { do: "touch", to: "parent" }));
  record.touch["?0 to ?0 of its site"] = named(await ask(sender.frame, { do: "touch", to: indexOf(receiver.frame) }));
  // A function kept from a removed frame of the page's origin reads the frames' documents where nothing catches it:
  // the console's message names the document-access policy only for a frame in the page's process, Blink's
  // "restricted" frame, and so tells the process of a frame that asked for an origin-keyed agent cluster.
  const holder = document.createElement("iframe");
  holder.srcdoc = "<!doctype html>";
  const held = loaded(holder);
  document.body.append(holder);
  await held;
  const read = holder.contentWindow.Function("w", "w.document;");
  holder.remove();
  // A data: URL's frame under the frame that asked for an origin-keyed agent cluster is in that frame's process.
  record.local["data: under ?1"] = await ask(originKeyed.frame, { do: "local", kind: "data:" });
  for (const target of [none, siteKeyed, originKeyed].map(({ frame }) => frame.contentWindow)) {
    setTimeout(() => read(target));
  }
  setTimeout(() => read(originKeyed.frame.contentWindow[0]));
  await new Promise((resolve) => setTimeout(resolve, 300));
  record.page = { originAgentCluster, got: pageGot };
  return record;
})()
