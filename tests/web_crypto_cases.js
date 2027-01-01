// What crypto.subtle does in a page at an HTTP origin that is a secure context,
// and in a worker of it, which tests/test_page_web_crypto.py runs in a Page that
// a Session opened and compares with what Chrome 157 gave for the same script,
// in tests/data/web_crypto_cases.json. Its value is a promise of the record.

(async () => {
  // Runs in the page and, from its source, in a worker.
  const inEachGlobal = async () => {
    const out = {};
    const { subtle } = crypto;
    const hex = (buffer) => Array.from(new Uint8Array(buffer), (byte) => byte.toString(16).padStart(2, "0")).join("");
    // How a call ends: with a promise that settles, or with a throw.
    const outcome = async (call) => {
      let promise;
      try {
        promise = call();
      } catch (e) {
        return `throws ${e?.name}: ${e?.message}`;
      }
      try {
        const value = await promise;
        return value instanceof ArrayBuffer ? hex(value) : `gives ${String(value)}`;
      } catch (e) {
        if (!(e instanceof Error)) {
          return `rejects with ${typeof e} ${String(e)}`;
        }
        return `${e instanceof DOMException ? `DOMException ${e.code} ` : ""}${e.name}: ${e.message}`;
      }
    };
    const abc = new Uint8Array([97, 98, 99]);

    out.interfaces = {
      tags: [String(subtle), Object.prototype.toString.call(CryptoKey.prototype)],
      digest: [typeof subtle.digest, subtle.digest.length, subtle.digest.name],
      construct: [await outcome(() => new SubtleCrypto()), await outcome(() => new CryptoKey())],
      same: [crypto.subtle === subtle, subtle instanceof SubtleCrypto],
    };

    // Each hash of nothing, of three bytes, and of more than its block.
    out.digests = {};
    for (const name of ["SHA-1", "SHA-256", "SHA-384", "SHA-512"]) {
      out.digests[name] = [];
      for (const data of [new Uint8Array(0), abc, new Uint8Array(1000).map((_, i) => i)]) {
        out.digests[name].push(await outcome(() => subtle.digest(name, data)));
      }
    }

    // What the bytes may come in.
    const bytes = Uint8Array.from([0, 97, 98, 99, 0, 0, 0, 0]);
    const sources = {
      "an ArrayBuffer": abc.buffer,
      "a part of a buffer": bytes.subarray(1, 4),
      "a DataView": new DataView(bytes.buffer, 1, 3),
      "a Uint16Array": new Uint16Array(bytes.buffer),
      "a detached buffer": (() => {
        const array = new Uint8Array(3);
        structuredClone(array.buffer, { transfer: [array.buffer] });
        return array;
      })(),
      "a resizable buffer": new ArrayBuffer(3, { maxByteLength: 4 }),
      "a view on a resizable buffer": new Uint8Array(new ArrayBuffer(3, { maxByteLength: 4 })),
      "a shared buffer": new WebAssembly.Memory({ initial: 0, maximum: 1, shared: true }).buffer,
      "a view on a shared buffer": new Uint8Array(new WebAssembly.Memory({ initial: 0, maximum: 1, shared: true }).buffer),
      "an array": [97, 98, 99],
      "a string": "abc",
      "null": null,
      "undefined": undefined,
    };
    out.sources = {};
    for (const [name, source] of Object.entries(sources)) {
      out.sources[name] = await outcome(() => subtle.digest("SHA-1", source));
    }

    // How an algorithm may be named.
    const algorithms = {
      "in lower case": "sha-1",
      "an object": { name: "SHA-1" },
      "an object in mixed case": { name: "Sha-1", length: 5 },
      "an inherited name": Object.create({ name: "SHA-1" }),
      "a String object": new String("SHA-1"),
      "a name that converts": { name: { toString: () => "SHA-1" } },
      "an array": ["SHA-1"],
      "a function with that name": { "SHA-1": () => {} }["SHA-1"],
      "a space after": "SHA-1 ",
      "no hyphen": "SHA1",
      "a long s": "\u017fHA-1",
      "SHA-224": "SHA-224",
      "SHA3-256": "SHA3-256",
      "the empty string": "",
      "a number": 5,
      "null": null,
      "undefined": undefined,
      "a symbol": Symbol("SHA-1"),
      "an empty object": {},
      "a null name": { name: null },
      "an undefined name": { name: undefined },
      "a symbol as the name": { name: Symbol("SHA-1") },
      "a name that throws": { get name() { throw new RangeError("the name"); } },
      "a name that throws a string": { get name() { throw "the name"; } },
      "a revoked proxy": (() => {
        const { proxy, revoke } = Proxy.revocable({}, {});
        revoke();
        return proxy;
      })(),
    };
    for (const name of ["AES-CBC", "AES-GCM", "AES-CTR", "AES-KW", "HMAC", "RSASSA-PKCS1-v1_5", "RSA-PSS", "RSA-OAEP",
      "ECDSA", "ECDH", "HKDF", "PBKDF2", "ed25519", "x25519", "chacha20-poly1305", "ml-dsa-44", "ml-dsa-65", "ml-dsa-87",
      "ml-kem-512", "ml-kem-768", "ml-kem-1024", "mlkem768-x25519"]) {
      algorithms[name] = name;
    }
    out.algorithms = {};
    for (const [name, algorithm] of Object.entries(algorithms)) {
      out.algorithms[name] = await outcome(() => subtle.digest(algorithm, abc));
    }

    out.arguments = {
      none: await outcome(() => subtle.digest()),
      one: await outcome(() => subtle.digest("SHA-1")),
      "both wrong": await outcome(() => subtle.digest("SHA-0", 5)),
      "another receiver": await outcome(() => SubtleCrypto.prototype.digest.call({}, "SHA-1", abc)),
      "no receiver": await outcome(() => (0, subtle.digest)("SHA-1", abc)),
    };

    // The algorithm is read, its name once, before the bytes are.
    const reads = [];
    const logging = new Proxy({ name: "SHA-1", hash: "SHA-1" }, {
      has: (target, key) => (reads.push(`has ${String(key)}`), key in target),
      get: (target, key) => (reads.push(`get ${String(key)}`), target[key]),
    });
    await subtle.digest(logging, abc);
    const changed = Uint8Array.from([1, 2, 3]);
    const detached = Uint8Array.from([97, 98, 99]);
    const after = Uint8Array.from([97, 98, 99]);
    out.order = {
      reads,
      "the name's getter changes the bytes": await outcome(() =>
        subtle.digest({ get name() { changed.set(abc); return "SHA-1"; } }, changed)),
      "the name's getter detaches the buffer": await outcome(() =>
        subtle.digest({
          get name() {
            structuredClone(detached.buffer, { transfer: [detached.buffer] });
            return "SHA-1";
          },
        }, detached)),
      "the bytes change after the call": await outcome(() => {
        const promise = subtle.digest("SHA-1", after);
        after.fill(0);
        return promise;
      }),
    };

    // When a digest settles among the microtasks and tasks around it.
    const log = [];
    const all = [];
    const track = (name, promise) => all.push(promise.then(() => log.push(name), () => log.push(name)));
    track("a microtask before", Promise.resolve());
    track("a digest of many bytes", subtle.digest("SHA-512", new Uint8Array(1 << 20)));
    track("a microtask between", Promise.resolve());
    track("a digest of none", subtle.digest("SHA-1", new Uint8Array(0)));
    track("an unknown algorithm", subtle.digest("SHA-0", abc));
    track("a microtask after", Promise.resolve());
    track("a task", new Promise((resolve) => {
      const channel = new MessageChannel();
      channel.port1.onmessage = () => {
        channel.port1.close();
        resolve();
      };
      channel.port2.postMessage(0);
    }));
    log.push("the end of the script");
    await Promise.all(all);
    out.settling = log;

    // The results are buffers of the caller's own.
    const promise = subtle.digest("SHA-1", abc);
    const [first, second] = [await promise, await subtle.digest("SHA-1", abc)];
    new Uint8Array(first).fill(0);
    out.results = [promise instanceof Promise, first instanceof ArrayBuffer, first.byteLength, first.resizable, hex(second)];
    return out;
  };

  const record = { page: await inEachGlobal() };

  const url = URL.createObjectURL(new Blob([`(${inEachGlobal})().then((out) => postMessage(out))`]));
  const worker = new Worker(url);
  record.worker = await new Promise((resolve, reject) => {
    worker.onmessage = (e) => resolve(e.data);
    worker.onerror = (e) => reject(new Error(e.message));
  });
  worker.terminate();
  URL.revokeObjectURL(url);

  // What is of which realm when a function of one is called on another's.
  const frame = document.body.appendChild(document.createElement("iframe"));
  const inner = frame.contentWindow;
  const { subtle } = inner.crypto;
  const realm = (value) => (value instanceof Object ? "page" : value instanceof inner.Object ? "frame" : "neither");
  const data = new Uint8Array(3);
  const realms = async (digest, receiver) => {
    const good = digest.call(receiver, "SHA-1", data);
    const refused = digest.call(receiver, "SHA-0", data);
    const mistyped = digest.call(receiver, "SHA-1", 5);
    const reason = (promise) => promise.then(() => "none", (e) => [realm(e), e.name]);
    return {
      promises: [realm(good), realm(refused), realm(mistyped)],
      buffer: realm(await good),
      reasons: [await reason(refused), await reason(mistyped)],
    };
  };
  const { digest } = SubtleCrypto.prototype;
  record.realms = {
    "the frame's own": await realms(subtle.digest, subtle),
    "the page's function on the frame's": await realms(digest, subtle),
    "the frame's function on the page's": await realms(subtle.digest, crypto.subtle),
  };

  // Of a frame that has gone.
  frame.remove();
  const settles = (promise) => Promise.race([
    promise.then((value) => `gives ${value.byteLength} bytes`, (e) => `${e.name}: ${e.message}`),
    new Promise((resolve) => setTimeout(resolve, 100, "is pending")),
  ]);
  const gone = async (call) => {
    try {
      const promise = call();
      return [realm(promise), await settles(promise)];
    } catch (e) {
      return `throws ${e.name}: ${e.message}`;
    }
  };
  record.gone = {
    "the frame's own": await gone(() => subtle.digest("SHA-1", data)),
    "the page's function on the frame's": await gone(() => digest.call(subtle, "SHA-1", data)),
    "an unknown algorithm": await gone(() => subtle.digest("SHA-0", data)),
  };
  return record;
})()
