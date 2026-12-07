// What the Origin-Agent-Cluster header of a frame's response that makes no document leaves to the later documents of its
// origin, in a page at http://127.0.0.1 whose query names the ports of more servers of
// tests/origin_agent_cluster_frame.js's documents: a 204, a 205, a download and one that fails, which the browser takes
// in before it decides that the response makes no document, and one that X-Frame-Options or frame-ancestors refuses,
// which it refuses after it picked the frame's process. Each at an origin of its own, IP<n> for http://127.0.0.1 at the
// nth port of the query, whose first is the page's.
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
  // A frame's originAgentCluster, of a response that asks for `header`, if any.
  async function open(origin, header) {
    const { frame, id } = frameOf(origin, header === undefined ? {} : { h: header });
    const oac = wait(`${id} oac`);
    document.body.append(frame);
    return oac;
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
  const cases = [
    ["204", { s: 204 }],
    ["205", { s: 205 }],
    ["download", { cd: "attachment" }],
    ["failed download", { cd: "attachment", s: 404 }],
  ];
  let port = 1;
  for (const [name, params] of cases) {
    const origin = ip(port++);
    await answered(origin, { h: "?0", ...params });
    record[`${name} ?0 then none, ?0`] = [await open(origin), await open(origin, "?0")];
  }
  for (const [name, params] of [
    ["X-Frame-Options", { x: "DENY" }],
    ["frame-ancestors", { csp: "frame-ancestors 'none'" }],
  ]) {
    const origin = ip(port++);
    await answered(origin, { h: "?0", ...params });
    record[`${name} ?0 then none`] = await open(origin);
  }
  return record;
})()
