// What Chrome's error page of a frame's navigation that fails gives the origin that it comes of, in a page at
// http://127.0.0.1 whose query names the ports of more servers of tests/origin_agent_cluster_frame.js's documents, and
// whose policy lets frames go to them at 127.0.0.1 and to /oac at a.localhost: the walk of the frames at an origin's
// first request counts a frame whose opaque origin comes of the origin, as a frame that asks for ?0 then says, and the
// console's message of a read of the error page's document names its protocol only where it is in the page's process.
// IP<n> is http://127.0.0.1 and A<n> http://a.localhost at the nth port of the query, whose first is the page's.
(async () => {
  const ports = location.search.slice(1).split(",");
  const ip = (n) => `http://127.0.0.1:${ports[n]}`;
  const a = (n) => `http://a.localhost:${ports[n]}`;

  const waiting = new Map();
  addEventListener("message", (event) => {
    const resolve = waiting.get(event.data.id);
    if (event.data.oac !== undefined && resolve) {
      waiting.delete(event.data.id);
      resolve(event.data.oac);
    }
  });
  let frames = 0;
  // The originAgentCluster of a frame of `origin` whose response asks for ?0.
  function asking(origin) {
    const id = `f${frames++}`;
    const frame = document.createElement("iframe");
    frame.src = `${origin}/oac?${new URLSearchParams({ id, h: "?0" })}`;
    const oac = new Promise((resolve) => waiting.set(id, resolve));
    document.body.append(frame);
    return oac;
  }
  // A frame at `url`, whose navigation fails, once its error page has loaded; then a read of the error page's document
  // from a task of its own, whose SecurityError goes to the console uncaught, in the order of the reads.
  async function failed(url) {
    const frame = document.createElement("iframe");
    frame.src = url;
    const loaded = new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
    document.body.append(frame);
    await loaded;
    await new Promise((resolve) =>
      setTimeout(() => {
        setTimeout(resolve);
        void frame.contentWindow.document;
      }),
    );
  }

  const record = {};
  // Each error page's opaque origin comes of the URL that failed, so the walk counts it and the frame that asks for ?0
  // gets an origin-keyed agent cluster, and it is in a process of error pages, another than the page's, even of the
  // page's site: of a download that fails, which asks for nothing, of the page's site and of another.
  for (const [name, origin] of [
    ["of the page's site", ip(1)],
    ["of another site", a(2)],
  ]) {
    await failed(`${origin}/oac?${new URLSearchParams({ cd: "attachment", s: 404 })}`);
    record[`failed download ${name}, then ?0`] = await asking(origin);
  }
  // And of a navigation that the page's frame-src refuses, whose request was blocked, all the same.
  await failed(`${a(3)}/refused`);
  record["refused by frame-src, of another site, then ?0"] = await asking(a(3));
  return record;
})()
