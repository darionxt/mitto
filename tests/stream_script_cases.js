// What the scripts that a stream parses with runScripts do when they come from
// elsewhere, which tests/test_page_stream_html.py runs in a Page at an HTTP
// origin, on the server of tests/test_page_unencoded_digest.py, where a page's
// scripts can load, and compares with what Chrome 157 gave for the same script
// on the same kind of page, in tests/data/stream_script_cases.json: a script
// that blocks the parser pauses the stream until it has run, a deferred one
// runs once the stream has closed and it is ready, an async one once it is
// ready, an abort drops what waits, and a data: URL's script is ready at once.
// Its value is a promise for the record as JSON, each case's value or error by
// name. The scripts log into window.streamLog.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object") return JSON.stringify(value);
    return typeof value + ":" + String(value);
  };
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = show(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const settled = (promise) => promise.then(
      (value) => "fulfilled " + show(value),
      (e) => "rejected " + e.name + ": " + e.message);
  const tasks = (n) => new Promise((resolve) => {
    const next = (left) => left ? setTimeout(() => next(left - 1), 0) : resolve();
    next(n);
  });
  const script = (body, attributes = "") =>
      `<script ${attributes}>${body}<\/script>`;
  // A script from a blob: URL loads from a task, as Chrome loads one; a
  // data: URL's is ready at once.
  const external = (body, attributes = "") =>
      `<script ${attributes} src="${URL.createObjectURL(new Blob([body], {type: "text/javascript"}))}"><\/script>`;
  const dataScript = (body, attributes = "") =>
      `<script ${attributes} src="data:text/javascript,${encodeURIComponent(body)}"><\/script>`;
  // Lets tasks run until `done` says so, or a limit.
  const until = async (done) => {
    for (let i = 0; i < 500 && !done(); i++) await tasks(1);
    return done();
  };
  const connected = () => {
    const d = document.createElement("div");
    document.body.append(d);
    return d;
  };

  await run("runScripts parser-blocking", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write("<b>1</b>" + external("streamLog.push('external ' + document.querySelectorAll('i').length)") + "<i>2</i>");
    const paused = [streamLog.slice(), d.querySelectorAll("i").length];
    await writer.write("<i>3</i>");
    const stillPaused = [streamLog.slice(), d.querySelectorAll("i").length];
    const ran = await until(() => d.querySelectorAll("i").length === 2);
    const resumed = [ran, streamLog.slice(), d.querySelectorAll("i").length];
    await writer.close();
    d.remove();
    return [paused, stillPaused, resumed];
  });
  await run("runScripts close while paused", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write(external("streamLog.push('blocking')") + "<i>after</i>" + script("streamLog.push('inline')"));
    const closed = await settled(writer.close());
    const atClose = [streamLog.slice(), d.querySelectorAll("i").length];
    await until(() => streamLog.length === 2);
    d.remove();
    return [closed, atClose, streamLog, d.querySelectorAll("i").length];
  });
  await run("runScripts deferred", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write(external("streamLog.push('deferred')", "defer") + script("streamLog.push('inline')"));
    const beforeClose = streamLog.slice();
    await writer.close();
    const atClose = streamLog.slice();
    await until(() => streamLog.length === 2);
    d.remove();
    return [beforeClose, atClose, streamLog];
  });
  await run("runScripts async", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write(external("streamLog.push('async')", "async") + script("streamLog.push('inline')"));
    const afterWrite = streamLog.slice();
    await until(() => streamLog.length === 2);
    const later = streamLog.slice();
    await writer.close();
    d.remove();
    return [afterWrite, later];
  });
  await run("runScripts abort while paused", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write(external("streamLog.push('blocking')") + script("streamLog.push('after')"));
    await writer.abort();
    await tasks(50);
    d.remove();
    return [streamLog, d.querySelectorAll("script").length];
  });
  await run("runScripts data: script", async () => {
    window.streamLog = [];
    const d = connected();
    const writer = d.streamAppendHTMLUnsafe({runScripts: true}).getWriter();
    await writer.write(dataScript("streamLog.push('data ' + document.querySelectorAll('i').length)") + "<i>1</i>" +
                       dataScript("streamLog.push('deferred data')", "defer"));
    const afterWrite = [streamLog.slice(), d.querySelectorAll("i").length];
    await writer.close();
    const atClose = streamLog.slice();
    await until(() => streamLog.length === 2);
    d.remove();
    return [afterWrite, atClose, streamLog];
  });
  return JSON.stringify(cases);
})()
