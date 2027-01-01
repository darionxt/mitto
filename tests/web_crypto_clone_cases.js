// What becomes of a CryptoKey that is cloned: in the page, over ports, to a
// worker, in the history and in a database, and where it comes to a context that
// is not secure, which has no CryptoKey. tests/test_page_web_crypto_clones.py
// runs it in a Page that a Session opened, at / of a server on 127.0.0.1 that
// answers each path of each name, and compares it with what Chrome 157 gave for
// the same script, in tests/data/web_crypto_clone_cases.json. Its value is a
// promise of the record.
//
// /frame has a frame of 127.0.0.1's /blank, and says what messages it gets.
// Under insecure.test that frame is of the page's origin and not secure, and
// under localhost it is secure, and both have the same storage: a frame of
// 127.0.0.1 below another site.

(async () => {
  const out = {};
  const { subtle } = crypto;
  const hex = (buffer) => Array.from(new Uint8Array(buffer), (byte) => byte.toString(16).padStart(2, "0")).join("");
  const bytes = (length) => new Uint8Array(length).map((_, i) => i);
  const shown = (key) =>
    `${key.type} ${key.extractable} ${JSON.stringify(key.algorithm)} ${JSON.stringify(key.usages)}`;
  const outcome = async (call) => {
    try {
      return await call();
    } catch (e) {
      return `${e?.name}: ${e?.message}`;
    }
  };
  // Of any realm: what came, as the name of its class with what it holds.
  const kind = (value) => {
    if (value === null || typeof value !== "object") {
      return String(value);
    }
    const tag = Object.prototype.toString.call(value).slice(8, -1);
    return tag === "Object" ? `{${Object.entries(value).map(([name, of]) => `${name}: ${kind(of)}`).join()}}` : tag;
  };
  // The next message or messageerror of a target, or "nothing" after a while.
  const heard = (target) => new Promise((resolve) => {
    const hear = (e) => resolve(`${e.type} ${outcomeOf(() => kind(e.data))}`);
    target.addEventListener("message", hear, { once: true });
    target.addEventListener("messageerror", hear, { once: true });
    setTimeout(resolve, 2000, "nothing");
  });
  const outcomeOf = (call) => {
    try {
      return call();
    } catch (e) {
      return `${e.name}: ${e.message}`;
    }
  };
  const done = (request) => new Promise((resolve, reject) => {
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
  const committed = (transaction) => new Promise((resolve, reject) => {
    transaction.oncomplete = () => resolve("complete");
    transaction.onabort = () => reject(transaction.error);
  });
  const open = (factory, name) => {
    const request = factory.open(name, 1);
    request.onupgradeneeded = () => request.result.createObjectStore("keys");
    return done(request);
  };

  const keys = {};
  for (const [name, data, algorithm, extractable, usages, format = "raw"] of [
    ["AES-CBC", bytes(16), "AES-CBC", true, ["encrypt", "decrypt"]],
    ["AES-CTR of 192 bits", bytes(24), "AES-CTR", true, ["wrapKey"]],
    ["AES-GCM, hidden", bytes(32), "AES-GCM", false, ["encrypt", "unwrapKey"]],
    ["AES-KW", bytes(16), "AES-KW", true, ["wrapKey", "unwrapKey"]],
    ["HMAC", bytes(20), { name: "HMAC", hash: "SHA-512" }, true, ["sign", "verify"]],
    ["HMAC of 12 bits", bytes(2), { name: "HMAC", hash: "SHA-1", length: 12 }, true, ["sign"]],
    ["HKDF", bytes(22), "HKDF", false, ["deriveBits"]],
    ["PBKDF2", bytes(3), "PBKDF2", false, ["deriveKey", "deriveBits"]],
    ["PBKDF2 of nothing", bytes(0), "PBKDF2", false, ["deriveBits"]],
    ["ChaCha20-Poly1305", bytes(32), "ChaCha20-Poly1305", true, ["decrypt"], "raw-secret"],
  ]) {
    keys[name] = await subtle.importKey(format, data, algorithm, extractable, usages).catch(() => null);
  }
  const key = keys["AES-CBC"];

  // What a clone is, and that it holds the same bytes.
  const inspect = async (original, clone) => [
    clone !== original,
    clone instanceof CryptoKey && shown(clone) === shown(original) ? shown(clone) : kind(clone),
    clone instanceof CryptoKey && clone.extractable ? hex(await subtle.exportKey("raw-secret", clone)) : "",
  ];
  const cloned = async (value) => outcome(async () => inspect(value, structuredClone(value)));
  out.clones = {};
  for (const [name, value] of Object.entries(keys)) {
    out.clones[name] = value === null ? "none" : await cloned(value);
  }
  const changed = await subtle.importKey("raw", bytes(16), "AES-CBC", true, ["encrypt"]);
  changed.algorithm.name = "x";
  changed.usages.push("x");
  changed.more = 5;
  const twice = structuredClone({ a: key, b: [key], c: keys.HMAC });
  out.values = {
    "a key that a script changed": shown(structuredClone(changed)),
    "its own members": Object.keys(structuredClone(changed)).join(),
    "a key twice": [twice.a === twice.b[0], twice.a === twice.c, kind(twice)],
    "in a Map": kind(structuredClone(new Map([[key, key]])).keys().next().value),
    "transferred": await outcome(() => kind(structuredClone(key, { transfer: [key] }))),
    "a prototype": await outcome(() => kind(structuredClone(CryptoKey.prototype))),
    "signs the same": await outcome(async () => {
      const [first, second] = [await subtle.sign("HMAC", keys.HMAC, bytes(3)),
        await subtle.sign("HMAC", structuredClone(keys.HMAC), bytes(3))];
      return hex(first) === hex(second);
    }),
  };

  // Over a port, to a worker and back, through a BroadcastChannel.
  const { port1, port2 } = new MessageChannel();
  port2.start();
  const overPort = new Promise((resolve) => port2.addEventListener("message", (e) => resolve(e.data), { once: true }));
  port1.postMessage(key);
  out.port = await inspect(key, await overPort);
  const work = async (e) => {
    const { data } = e;
    postMessage([isSecureContext, data instanceof CryptoKey, data, await crypto.subtle.exportKey("raw", data)]);
  };
  const workerUrl = URL.createObjectURL(new Blob([`onmessage = ${work}`]));
  const worker = new Worker(workerUrl);
  const back = new Promise((resolve) => worker.addEventListener("message", (e) => resolve(e.data), { once: true }));
  worker.postMessage(key);
  const [secure, instance, again, raw] = await back;
  out.worker = [secure, instance, await inspect(key, again), hex(raw)];
  worker.terminate();
  const channels = [new BroadcastChannel("keys"), new BroadcastChannel("keys")];
  const broadcast = heard(channels[1]);
  channels[0].postMessage({ key });
  out.broadcast = await broadcast;
  channels.forEach((channel) => channel.close());

  // In the history's state and in a database.
  history.replaceState({ key }, "");
  out.history = [kind(history.state), history.state.key === key, shown(history.state.key)];
  history.replaceState(null, "");
  const database = await open(indexedDB, "own");
  const writing = database.transaction("keys", "readwrite");
  for (const [name, value] of Object.entries(keys)) {
    writing.objectStore("keys").put(value, name);
  }
  out.database = { put: await outcome(() => committed(writing)) };
  const store = () => database.transaction("keys", "readwrite").objectStore("keys");
  for (const [name, value] of Object.entries(keys)) {
    out.database[name] = await outcome(async () => inspect(value, await done(store().get(name))));
  }
  out.database["a key as the key"] = await outcome(() => done(store().put(1, key)));
  out.database["a key as a range"] = await outcome(() => indexedDB.cmp(key, 1));
  database.close();

  // What gets to a context that is not secure.
  const frameOf = async (name) => {
    const frame = document.createElement("iframe");
    frame.src = `http://${name}:${location.port}/frame`;
    const ready = new Promise((resolve) => addEventListener("message", function hear(e) {
      if (e.source === frame.contentWindow && e.data === "ready") {
        removeEventListener("message", hear);
        resolve();
      }
    }));
    document.body.append(frame);
    await ready;
    return frame;
  };
  const refused = await frameOf("insecure.test");
  const allowed = await frameOf("localhost");
  const [inner, trusted] = [refused.contentWindow[0], allowed.contentWindow[0]];
  const toFrame = async (value) => {
    const answer = heard(inner);
    inner.postMessage(value, "*");
    return answer;
  };
  const other = async (frame, value) => {
    const answer = new Promise((resolve) => addEventListener("message", (e) => resolve(e.data), { once: true }));
    frame.contentWindow.postMessage(value, "*");
    return answer;
  };
  out["not secure"] = {
    "the contexts": [inner, trusted].map((window) =>
      [window.isSecureContext, typeof window.CryptoKey, "subtle" in window.crypto]),
    "a message to it": [await toFrame(key), await toFrame({ a: 1, key }), await toFrame({ a: 1 })],
    "a message to one of another origin": [await other(refused, key), await other(refused, { a: 1 }),
      await other(allowed, key)],
    "over a port of its own": await (async () => {
      const channel = new inner.MessageChannel();
      const answer = heard(channel.port2);
      channel.port2.start();
      channel.port1.postMessage(key);
      return answer;
    })(),
    "structuredClone()": [
      await outcome(() => kind(inner.structuredClone(key))),
      await outcome(() => kind(inner.structuredClone({ a: 1, key }))),
      await outcome(() => kind(trusted.structuredClone(key))),
      await outcome(() => kind(structuredClone.call(inner, key))),
    ],
    "to its worker": await (async () => {
      const url = inner.URL.createObjectURL(new inner.Blob([`
        const say = (e) => postMessage([isSecureContext, e.type, String(e.data)]);
        onmessage = say;
        onmessageerror = say;`]));
      const own = new inner.Worker(url);
      const answers = [];
      for (const value of [key, { a: 1 }]) {
        const answer = new Promise((resolve) => own.addEventListener("message", (e) => resolve(e.data), { once: true }));
        own.postMessage(value);
        answers.push(await answer);
      }
      own.terminate();
      return answers;
    })(),
    "the history's state": await outcome(() => {
      inner.history.replaceState({ a: 1, key }, "");
      return kind(inner.history.state);
    }),
    "a broadcast of a secure frame of its storage": await (async () => {
      const [from, to] = [new trusted.BroadcastChannel("keys"), new inner.BroadcastChannel("keys")];
      const answers = [];
      for (const value of [key, { a: 1 }]) {
        const answer = heard(to);
        from.postMessage(value);
        answers.push(await answer);
      }
      from.close();
      to.close();
      return answers;
    })(),
  };

  // What the secure frame stores, as the frame of the same storage that is not secure reads it.
  out["not secure"].database = await outcome(async () => {
    const stores = await open(trusted.indexedDB, "shared");
    const transaction = stores.transaction("keys", "readwrite");
    transaction.objectStore("keys").put(key, "alone");
    transaction.objectStore("keys").put({ a: 1, key }, "beside");
    await committed(transaction);
    stores.close();
    const read = async (window) => {
      const reads = await open(window.indexedDB, "shared");
      const from = () => reads.transaction("keys").objectStore("keys");
      const found = {
        names: (await done(from().getAllKeys())).join(),
        alone: await outcome(async () => kind(await done(from().get("alone")))),
        beside: await outcome(async () => kind(await done(from().get("beside")))),
        all: await outcome(async () => (await done(from().getAll())).map(kind).join()),
        cursor: await outcome(async () => kind((await done(from().openCursor())).value)),
      };
      const put = reads.transaction("keys", "readwrite");
      found.put = await outcome(async () => {
        put.objectStore("keys").put({ b: 2, key }, "its own");
        return committed(put);
      });
      reads.close();
      return found;
    };
    return { "not secure": await read(inner), secure: await read(trusted) };
  });
  return out;
})()
