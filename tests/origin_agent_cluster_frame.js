// The script of each frame of tests/origin_agent_cluster_cases.js: it tells the page its originAgentCluster, whether a
// WebAssembly.Module that another frame posted to it arrived, and answers the page's requests: post such a module to
// another frame, touch another window's document, or make a local document under it and tell its originAgentCluster,
// or, of a data: URL, whether a module that it posts to itself arrives.
const id = new URLSearchParams(location.search).get("id");
const EMPTY_MODULE = new Uint8Array([0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00]);
// A document that posts a WebAssembly.Module to its own window and tells its parent what came.
const MODULE_TO_ITSELF = `<script>
addEventListener("message", (event) => parent.postMessage({ value: event.data instanceof WebAssembly.Module ? "module" : "other" }, "*"));
addEventListener("messageerror", () => parent.postMessage({ value: "messageerror" }, "*"));
postMessage(new WebAssembly.Module(new Uint8Array([${EMPTY_MODULE}])), "*");
<\/script>`;

function touch(target) {
  try {
    void target.document;
    return "reached";
  } catch (error) {
    return `${error.name}: ${error.message}`;
  }
}

function fromChild(frame) {
  return new Promise((resolve) => {
    addEventListener("message", function listener(event) {
      if (event.source === frame.contentWindow) {
        removeEventListener("message", listener);
        resolve(event.data.value);
      }
    });
  });
}

function loaded(frame) {
  return new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
}

async function local(kind) {
  const frame = document.createElement("iframe");
  const report = "<script>parent.postMessage({ value: originAgentCluster }, '*');<\/script>";
  if (kind === "initial about:blank") {
    document.body.append(frame);
    return frame.contentWindow.originAgentCluster;
  }
  if (kind === "data:" || kind === "data: module to itself" || kind === "sandboxed srcdoc") {
    const reported = fromChild(frame);
    if (kind === "data:") {
      frame.src = `data:text/html,${encodeURIComponent(report)}`;
    } else if (kind === "data: module to itself") {
      frame.src = `data:text/html,${encodeURIComponent(MODULE_TO_ITSELF)}`;
    } else {
      frame.sandbox = "allow-scripts";
      frame.srcdoc = report;
    }
    document.body.append(frame);
    return reported;
  }
  if (kind === "about:blank") {
    frame.src = "about:blank";
  } else if (kind === "srcdoc") {
    frame.srcdoc = "<!doctype html><body>";
  } else if (kind === "blob:") {
    frame.src = URL.createObjectURL(new Blob(["<!doctype html><body>"], { type: "text/html" }));
  } else if (kind === "javascript:") {
    frame.src = "javascript:'<!doctype html><body>'";
  }
  const done = loaded(frame);
  document.body.append(frame);
  await done;
  return frame.contentWindow.originAgentCluster;
}

addEventListener("messageerror", () => parent.postMessage({ id, got: "messageerror" }, "*"));
addEventListener("message", async (event) => {
  const data = event.data;
  if (data instanceof WebAssembly.Module) {
    parent.postMessage({ id, got: "module" }, "*");
    return;
  }
  if (event.source !== parent || !data || data.reply === undefined) {
    return;
  }
  let value;
  if (data.do === "module") {
    parent[data.to].postMessage(new WebAssembly.Module(EMPTY_MODULE), "*");
    value = "sent";
  } else if (data.do === "touch") {
    value = touch(data.to === "parent" ? parent : parent[data.to]);
  } else if (data.do === "local") {
    value = await local(data.kind);
  }
  parent.postMessage({ reply: data.reply, value }, "*");
});
parent.postMessage({ id, oac: originAgentCluster }, "*");
