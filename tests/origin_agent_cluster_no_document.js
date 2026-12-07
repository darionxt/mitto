// What the Origin-Agent-Cluster header of a frame's response that makes no document leaves to the later documents of its
// origin, in a page at http://127.0.0.1 whose query names the ports of more servers of
// tests/origin_agent_cluster_frame.js's documents: a 204, a 205, a download and one that fails, which the browser takes
// in before it decides that the response makes no document, an MHTML archive's download that fails, which no frame
// takes, and one that X-Frame-Options or frame-ancestors refuses, which it refuses after it picked the frame's process.
// Each at an origin of its own, IP<n> for http://127.0.0.1 at the nth port of the query, whose first is the page's.
(async () => {
  const ports = location.search.slice(1).split(",");
  const ip = (n) => `http://127.0.0.1:${ports[n]}`;

  const waiting = new Map();
  const wait = (key) => new Promise((resolve) => waiting.set(key, resolve));
  addEventListener("message", (event) => {
    const resolve = waiting.get(`${event.data.id} oac`);
    if (event.data.oac !== undefined && resolve) {
      waiting.delete(`${event.data.id} oac`);
      resolve(event.data.oac);
    }
  });
  const sleep = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));

  let frames = 0;
  function frameOf(origin, params) {
    const id = `f${frames++}`;
    const frame = document.createElement("iframe");
    frame.src = `${origin}/oac?${new URLSearchParams({ id, ...params })}`;
    return { frame, id };
  }
  // A frame, under the iframe's sandbox if `sandbox`, and its originAgentCluster, of a response that asks for
  // `header`, if any.
  async function open(origin, header, { sandbox = false } = {}) {
    const { frame, id } = frameOf(origin, header === undefined ? {} : { h: header });
    if (sandbox) {
      frame.sandbox = "allow-scripts";
    }
    const oac = wait(`${id} oac`);
    document.body.append(frame);
    return { frame, oac: await oac };
  }
  // A frame whose response makes no document, or that the browser refuses: once its server has answered, the browser
  // takes a while to take the response in, as nothing tells the page when it has.
  async function answered(origin, params) {
    const { frame, id } = frameOf(origin, params);
    document.body.append(frame);
    while ((await (await fetch(`/served?${id}`)).text()) !== "yes") {
      await sleep(20);
    }
    await sleep(1000);
  }

  const record = {};
  let port = 1;
  const noDocument = [
    ["204", { s: 204 }],
    ["205", { s: 205 }],
    ["download", { cd: "attachment" }],
  ];
  for (const [name, params] of [
    ...noDocument,
    ["failed download", { cd: "attachment", s: 404 }],
    ["failed MHTML download", { ct: "multipart/related", s: 404 }],
  ]) {
    const origin = ip(port++);
    await answered(origin, { h: "?0", ...params });
    record[`${name} ?0 then none, ?0`] = [(await open(origin)).oac, (await open(origin, "?0")).oac];
  }
  for (const [name, params] of [
    ["X-Frame-Options", { x: "DENY" }],
    ["frame-ancestors", { csp: "frame-ancestors 'none'" }],
  ]) {
    const origin = ip(port++);
    await answered(origin, { h: "?0", ...params });
    record[`${name} ?0 then none`] = (await open(origin)).oac;
  }

  // A sandboxed frame counts for the origin that its opaque one comes from while it is there, as the walk of the frames
  // at the origin's first request compares precursors, but leaves no entry of the origin in the session history. Once
  // it has gone, a frame that asks for ?0 is the first to ask, and finds nothing, unless a response that made no
  // document asked while the sandboxed frame was there.
  const sandboxedThenRemoved = async (origin, between) => {
    const sandboxed = await open(origin, undefined, { sandbox: true });
    await between(origin);
    sandboxed.frame.remove();
    return [sandboxed.oac, (await open(origin, "?0")).oac];
  };
  record["sandboxed none removed then ?0"] = await sandboxedThenRemoved(ip(port++), async () => {});
  for (const [name, params] of noDocument) {
    record[`sandboxed none, ${name} ?0, removed then ?0`] = await sandboxedThenRemoved(ip(port++), (origin) =>
      answered(origin, { h: "?0", ...params }),
    );
  }

  // The page's report-only policy reports a frame's request, then its response, which the browser checks after it
  // took in what the response asks for. A listener that removes a sandboxed frame of the origin on the response's
  // report is too late for the walk of the frames at the origin's first request: the frame that asks for ?0 gets the
  // default isolation that the walk gave the origin. The record holds the reports that came of the frame by its
  // originAgentCluster, and that.
  {
    const origin = ip(port++);
    const sandboxed = await open(origin, undefined, { sandbox: true });
    let reports = 0;
    const removeOnResponse = (event) => {
      // Of another origin, whose URL the report cuts to its origin.
      if (event.blockedURI === origin && ++reports === 2) {
        sandboxed.frame.remove();
      }
    };
    addEventListener("securitypolicyviolation", removeOnResponse);
    const asking = await open(origin, "?0");
    removeEventListener("securitypolicyviolation", removeOnResponse);
    record["sandboxed none, reported ?0 removes it on the response's report"] = [reports, asking.oac];
  }
  return record;
})()
