// What a worker or another frame has of the geometry interfaces, which tests/test_page_geometry_interfaces.py runs in a
// Page of a Session, whose workers and frames work as Chrome's do, and compares with what Chrome 157 gave for the same script on the same markup, in
// tests/data/geometry_interface_cases.json. Its value is the record as JSON, each case's value or error by name.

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
  const runAsync = async (name, f) => {
    try {
      cases[name] = show(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };

  // A matrix's typed arrays are of its own realm, whichever realm's method gives them.
  await runAsync("matrix: the typed arrays of another realm's matrix", async () => {
    const frame = document.body.appendChild(document.createElement("iframe"));
    const other = frame.contentWindow;
    const m = new other.DOMMatrix([1, 2, 3, 4, 5, 6]);
    const arrays = [
      DOMMatrixReadOnly.prototype.toFloat32Array.call(m) instanceof other.Float32Array,
      DOMMatrixReadOnly.prototype.toFloat64Array.call(m) instanceof other.Float64Array,
      DOMMatrixReadOnly.prototype.toFloat64Array.call(m) instanceof Float64Array,
    ];
    return arrays.join(",");
  });

  // A worker has the interfaces, but a matrix of a string is the window's alone.
  await runAsync("worker: geometry", async () => {
    const source = `
      const results = [];
      for (const f of [
        () => new DOMMatrix([1, 2, 3, 4, 5, 6]).translate(1).toString(),
        () => new DOMPoint(1, 2).matrixTransform({ a: 2 }).x,
        () => new DOMMatrix("translate(1px)").toString(),
        () => typeof WebKitCSSMatrix,
        () => typeof DOMMatrix.prototype.setMatrixValue,
        () => new DOMMatrix().setMatrixValue("none"),
      ]) {
        try {
          results.push(String(f()));
        } catch (e) {
          results.push("threw " + e.name + ": " + e.message);
        }
      }
      postMessage(results.join(" | "));
    `;
    const url = URL.createObjectURL(new Blob([source], { type: "text/javascript" }));
    const worker = new Worker(url);
    const data = await new Promise((resolve, reject) => {
      worker.onmessage = (e) => resolve(e.data);
      worker.onerror = (e) => reject(new Error(e.message));
    });
    worker.terminate();
    URL.revokeObjectURL(url);
    return data;
  });
  await runAsync("worker: a clone from the window", async () => {
    const source = `onmessage = (e) =>
      postMessage([Object.prototype.toString.call(e.data.m), e.data.m.toString(), e.data.p.y].join(","));`;
    const url = URL.createObjectURL(new Blob([source], { type: "text/javascript" }));
    const worker = new Worker(url);
    const data = new Promise((resolve) => (worker.onmessage = (e) => resolve(e.data)));
    worker.postMessage({ m: new DOMMatrixReadOnly([1, 2, 3, 4, 5, 6]), p: new DOMPoint(0, 7) });
    const result = await data;
    worker.terminate();
    URL.revokeObjectURL(url);
    return result;
  });

  return JSON.stringify(cases);
})();
