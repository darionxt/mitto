// What the members of crypto.subtle that work with secret keys do in a page at
// an HTTP origin that is a secure context, and in a worker of it, which
// tests/test_page_web_crypto_keys.py runs in a Page that a Session opened and
// compares with what Chrome 157 gave for the same script, in
// tests/data/web_crypto_key_cases.json. Its value is a promise of the record.
// The keys, the texts and the passwords are made for the test.

(async () => {
  // Runs in the page and, from its source, in a worker.
  const inEachGlobal = async () => {
    const out = {};
    const { subtle } = crypto;
    const hex = (buffer) => Array.from(new Uint8Array(buffer), (byte) => byte.toString(16).padStart(2, "0")).join("");
    const bytes = (length, first = 0) => new Uint8Array(length).map((_, i) => first + i);
    const text = (string) => new TextEncoder().encode(string);
    const shown = (key) =>
      `${key.type} ${key.extractable} ${JSON.stringify(key.algorithm)} ${JSON.stringify(key.usages)}`;
    const describe = (value) => {
      if (value instanceof ArrayBuffer) {
        return hex(value);
      }
      if (value instanceof CryptoKey) {
        return shown(value);
      }
      return typeof value === "object" ? JSON.stringify(value) : `gives ${String(value)}`;
    };
    // How a call ends: with a promise that settles, or with a throw.
    const outcome = async (call) => {
      let promise;
      try {
        promise = call();
      } catch (e) {
        return `throws ${e?.name}: ${e?.message}`;
      }
      try {
        return describe(await promise);
      } catch (e) {
        if (!(e instanceof Error)) {
          return `rejects with ${typeof e} ${String(e)}`;
        }
        return `${e instanceof DOMException ? `DOMException ${e.code} ` : ""}${e.name}: ${e.message}`;
      }
    };
    const each = async (cases, run) => {
      const results = {};
      for (const [name, value] of Object.entries(cases)) {
        results[name] = await outcome(() => run(value, name));
      }
      return results;
    };

    const FORMATS = ["raw", "raw-secret", "raw-public", "raw-seed", "jwk", "spki", "pkcs8", "RAW", ""];
    const USAGES = ["encrypt", "decrypt", "sign", "verify", "deriveKey", "deriveBits", "wrapKey", "unwrapKey",
      "encapsulateKey", "encapsulateBits", "decapsulateKey", "decapsulateBits"];
    // Each algorithm with what imports a key of it.
    const IMPORTS = {
      "AES-CBC": { algorithm: "AES-CBC", length: 16, usages: ["encrypt", "decrypt", "wrapKey", "unwrapKey"] },
      "AES-CTR": { algorithm: "AES-CTR", length: 16, usages: ["encrypt", "decrypt", "wrapKey", "unwrapKey"] },
      "AES-GCM": { algorithm: "AES-GCM", length: 32, usages: ["encrypt", "decrypt", "wrapKey", "unwrapKey"] },
      "AES-KW": { algorithm: "AES-KW", length: 16, usages: ["wrapKey", "unwrapKey"] },
      "HMAC": { algorithm: { name: "HMAC", hash: "SHA-256" }, length: 20, usages: ["sign", "verify"] },
      "HKDF": { algorithm: "HKDF", length: 22, usages: ["deriveKey", "deriveBits"], hidden: true },
      "PBKDF2": { algorithm: "PBKDF2", length: 8, usages: ["deriveKey", "deriveBits"], hidden: true },
      "ChaCha20-Poly1305": { algorithm: "ChaCha20-Poly1305", length: 32,
        usages: ["encrypt", "decrypt", "wrapKey", "unwrapKey"], format: "raw-secret" },
    };
    const importOf = (name, changes = {}) => {
      const from = { ...IMPORTS[name], ...changes };
      return subtle.importKey(from.format ?? "raw", from.data ?? bytes(from.length), from.algorithm,
        from.extractable ?? !from.hidden, from.usages);
    };
    const keys = {};
    for (const name of Object.keys(IMPORTS)) {
      keys[name] = await importOf(name).catch(() => null);
    }
    const gcm = { name: "AES-GCM", iv: bytes(12) };
    const cbc = { name: "AES-CBC", iv: bytes(16) };
    const ctr = { name: "AES-CTR", counter: bytes(16), length: 64 };
    const chacha = { name: "ChaCha20-Poly1305", iv: bytes(12) };
    const hkdf = { name: "HKDF", hash: "SHA-256", salt: bytes(13), info: bytes(10, 0xf0) };
    const pbkdf2 = { name: "PBKDF2", hash: "SHA-256", salt: bytes(8), iterations: 3 };
    const data = text("some data to work on");

    out.members = {};
    for (const name of ["encrypt", "decrypt", "sign", "verify", "digest", "generateKey", "deriveKey", "deriveBits",
      "importKey", "exportKey", "wrapKey", "unwrapKey"]) {
      const { value, enumerable, writable } = Object.getOwnPropertyDescriptor(SubtleCrypto.prototype, name);
      out.members[name] = [value.name, value.length, enumerable, writable, await outcome(() => subtle[name]())];
    }

    // What a key shows, and that it keeps the objects it gave.
    out.keys = {};
    for (const [name, key] of Object.entries(keys)) {
      if (key === null) {
        out.keys[name] = "none";
        continue;
      }
      const { algorithm, usages } = key;
      algorithm.name = "changed";
      usages.push("changed");
      out.keys[name] = [String(key), key.algorithm === algorithm, key.usages === usages, shown(key),
        Object.keys(CryptoKey.prototype).join(), await outcome(() => importOf(name))];
    }

    // The operations with fixed parameters.
    out.results = {};
    const both = async (name, algorithm) => {
      const encrypted = await outcome(() => subtle.encrypt(algorithm, keys[name], data));
      const again = await outcome(async () =>
        new TextDecoder().decode(await subtle.decrypt(algorithm, keys[name],
          await subtle.encrypt(algorithm, keys[name], data))));
      return [encrypted, again];
    };
    out.results["AES-CBC"] = await both("AES-CBC", cbc);
    out.results["AES-CTR"] = await both("AES-CTR", ctr);
    out.results["AES-GCM"] = await both("AES-GCM", gcm);
    out.results["AES-GCM with more"] = await both("AES-GCM", { ...gcm, additionalData: bytes(3), tagLength: 96 });
    out.results["ChaCha20-Poly1305"] = await both("ChaCha20-Poly1305", chacha);
    out.results["ChaCha20-Poly1305 with more"] =
      await both("ChaCha20-Poly1305", { ...chacha, additionalData: bytes(3), tagLength: 128 });
    out.results.HMAC = [
      await outcome(() => subtle.sign("HMAC", keys.HMAC, data)),
      await outcome(async () => subtle.verify("HMAC", keys.HMAC, await subtle.sign("hmac", keys.HMAC, data), data)),
      await outcome(() => subtle.verify("HMAC", keys.HMAC, bytes(32), data)),
      await outcome(() => subtle.verify("HMAC", keys.HMAC, bytes(0), data)),
    ];

    // A length is an unsigned long, so -8 is 4,294,967,288 bits, which PBKDF2 would compute.
    const lengths = { "256": 256, "0": 0, "8": 8, "12": 12, "null": null, "undefined": undefined, "a string": "16",
      "2 ** 32 + 8": 2 ** 32 + 8 };
    out.derived = {
      "HKDF": await each(lengths, (length) => subtle.deriveBits(hkdf, keys.HKDF, length)),
      "PBKDF2": await each(lengths, (length) => subtle.deriveBits(pbkdf2, keys.PBKDF2, length)),
      "without a length": [
        await outcome(() => subtle.deriveBits(hkdf, keys.HKDF)),
        await outcome(() => subtle.deriveBits(pbkdf2, keys.PBKDF2)),
      ],
      "too long for HKDF": await outcome(() => subtle.deriveBits(hkdf, keys.HKDF, 255 * 256 + 8)),
      "negative for HKDF": await outcome(() => subtle.deriveBits(hkdf, keys.HKDF, -8)),
      "no iterations": await outcome(() => subtle.deriveBits({ ...pbkdf2, iterations: 0 }, keys.PBKDF2, 128)),
      "SHA-512": await outcome(() => subtle.deriveBits({ ...pbkdf2, hash: "SHA-512" }, keys.PBKDF2, 128)),
      "no salt": await outcome(() => subtle.deriveBits({ ...hkdf, salt: undefined }, keys.HKDF, 128)),
    };
    const targets = {
      "AES-GCM": { name: "AES-GCM", length: 256 },
      "AES-CBC of 128 bits": { name: "AES-CBC", length: 128 },
      "AES-CBC of 192 bits": { name: "AES-CBC", length: 192 },
      "AES-CBC of 5 bits": { name: "AES-CBC", length: 5 },
      "AES-CBC of no length": { name: "AES-CBC" },
      "AES-CBC by its name": "AES-CBC",
      "HMAC": { name: "HMAC", hash: "SHA-1" },
      "HMAC of 19 bits": { name: "HMAC", hash: "SHA-1", length: 19 },
      "HMAC of 0 bits": { name: "HMAC", hash: "SHA-1", length: 0 },
      "HMAC of no hash": { name: "HMAC" },
      "HKDF": "HKDF",
      "PBKDF2": "PBKDF2",
      "ChaCha20-Poly1305": "ChaCha20-Poly1305",
      "SHA-1": "SHA-1",
      "ECDSA": { name: "ECDSA", namedCurve: "P-256" },
    };
    const usageFor = (name) => (name.startsWith("HMAC") ? ["sign"] : /^(HKDF|PBKDF2)/.test(name) ? ["deriveBits"] : ["encrypt"]);
    for (const [name, algorithm] of [["HKDF", hkdf], ["PBKDF2", pbkdf2]]) {
      out.derived[`keys of ${name}`] = await each(targets, async (target, to) => {
        const extractable = !/^(HKDF|PBKDF2)/.test(to);
        const key = await subtle.deriveKey(algorithm, keys[name], target, extractable, usageFor(to));
        return `${shown(key)} ${extractable ? hex(await subtle.exportKey("raw-secret", key)) : ""}`;
      });
    }

    // The parameters that are not right.
    const wrong = {
      "AES-CBC": {
        "no iv": "AES-CBC",
        "a null iv": { ...cbc, iv: null },
        "an array as iv": { ...cbc, iv: [1] },
        "a short iv": { ...cbc, iv: bytes(15) },
        "an iv that is a buffer": { ...cbc, iv: bytes(16).buffer },
      },
      "AES-CTR": {
        "no counter": { name: "AES-CTR", length: 64 },
        "a short counter": { ...ctr, counter: bytes(15) },
        "no length": { name: "AES-CTR", counter: bytes(16) },
        "a length of 0": { ...ctr, length: 0 },
        "a length of 129": { ...ctr, length: 129 },
        "a length of 256": { ...ctr, length: 256 },
        "a length that is no number": { ...ctr, length: "x" },
        "a counter that repeats": { ...ctr, length: 1, counter: bytes(16) },
      },
      "AES-GCM": {
        "no iv": { name: "AES-GCM" },
        "an empty iv": { ...gcm, iv: bytes(0) },
        "a tag of 0": { ...gcm, tagLength: 0 },
        "a tag of 8": { ...gcm, tagLength: 8 },
        "a tag of 33": { ...gcm, tagLength: 33 },
        "a tag of 256": { ...gcm, tagLength: 256 },
        "a null tag length": { ...gcm, tagLength: null },
        "additional data of a string": { ...gcm, additionalData: "x" },
        "null as additional data": { ...gcm, additionalData: null },
      },
      "ChaCha20-Poly1305": {
        "no iv": { name: "ChaCha20-Poly1305" },
        "a short iv": { ...chacha, iv: bytes(8) },
        "a tag of 96": { ...chacha, tagLength: 96 },
      },
    };
    out.parameters = {};
    for (const [name, cases] of Object.entries(wrong)) {
      out.parameters[name] = {
        encrypt: await each(cases, (algorithm) => subtle.encrypt(algorithm, keys[name], bytes(48))),
        decrypt: await each(cases, (algorithm) => subtle.decrypt(algorithm, keys[name], bytes(48))),
      };
    }
    out.parameters["data that decrypts to nothing"] = {
      "AES-CBC": await outcome(() => subtle.decrypt(cbc, keys["AES-CBC"], bytes(48))),
      "AES-CBC of a part of a block": await outcome(() => subtle.decrypt(cbc, keys["AES-CBC"], bytes(5))),
      "AES-CBC of no data": await outcome(() => subtle.decrypt(cbc, keys["AES-CBC"], bytes(0))),
      "AES-GCM shorter than its tag": await outcome(() => subtle.decrypt(gcm, keys["AES-GCM"], bytes(15))),
      "ChaCha20-Poly1305 shorter than its tag":
        await outcome(() => subtle.decrypt(chacha, keys["ChaCha20-Poly1305"], bytes(15))),
    };

    // Which key an operation takes, and which fault it names first.
    const noUse = await subtle.importKey("raw", bytes(16), "AES-CBC", false, ["wrapKey"]);
    out.faults = {
      "another algorithm's key": await outcome(() => subtle.encrypt(gcm, keys["AES-CBC"], data)),
      "a key without the usage": await outcome(() => subtle.encrypt(cbc, noUse, data)),
      "another's key without the usage": await outcome(() => subtle.encrypt(gcm, noUse, data)),
      "HMAC encrypts": await outcome(() => subtle.encrypt("HMAC", keys.HMAC, data)),
      "AES-KW encrypts": await outcome(() => subtle.encrypt("AES-KW", keys["AES-KW"], data)),
      "AES-CBC signs": await outcome(() => subtle.sign("AES-CBC", keys["AES-CBC"], data)),
      "no key": await outcome(() => subtle.encrypt(gcm, {}, data)),
      "null for the key": await outcome(() => subtle.encrypt(gcm, null, data)),
      "no data": await outcome(() => subtle.encrypt(gcm, keys["AES-GCM"], "data")),
      "an unknown algorithm and another's key": await outcome(() => subtle.encrypt("nothing", keys.HMAC, data)),
      "a wrong iv and another's key": await outcome(() => subtle.encrypt({ ...cbc, iv: bytes(1) }, keys.HMAC, data)),
      "verify with another's key": await outcome(() => subtle.verify("HMAC", keys["AES-CBC"], data, data)),
      "deriveBits with another's key": await outcome(() => subtle.deriveBits(hkdf, keys.PBKDF2, 128)),
      "deriveKey without the usage": await outcome(async () => subtle.deriveKey(hkdf,
        await importOf("HKDF", { usages: ["deriveBits"] }), "HKDF", false, ["deriveBits"])),
      "deriveKey for no usage": await outcome(() =>
        subtle.deriveKey(hkdf, keys.HKDF, { name: "AES-GCM", length: 128 }, true, [])),
    };

    // Each format and each usage of each algorithm.
    out.formats = {};
    out.usages = {};
    for (const [name, from] of Object.entries(IMPORTS)) {
      const jwk = { kty: "oct", k: "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8" };
      out.formats[name] = {};
      for (const format of FORMATS) {
        out.formats[name][format] = [
          await outcome(() => importOf(name, { format, data: format === "jwk" ? jwk : undefined })),
          await outcome(() => subtle.exportKey(format, keys[name])),
        ];
      }
      out.usages[name] = {
        "none": await outcome(() => importOf(name, { usages: [] })),
        "twice": await outcome(() => importOf(name, { usages: [from.usages[0], from.usages[0]] })),
        "in another order": await outcome(() => importOf(name, { usages: [...from.usages].reverse() })),
        "one that is none": await outcome(() => importOf(name, { usages: ["Encrypt"] })),
      };
      for (const usage of USAGES) {
        out.usages[name][usage] = await outcome(() => importOf(name, { usages: [usage] }));
      }
    }

    out.lengths = {};
    for (const [name, from] of Object.entries(IMPORTS)) {
      out.lengths[name] = {};
      for (const length of [0, 1, 15, 16, 24, 32, 33]) {
        out.lengths[name][length] = await outcome(() => importOf(name, { length }));
      }
      out.lengths[name].extractable = await outcome(() => importOf(name, { extractable: true }));
    }
    for (const length of [0, 1, 121, 128, 129, 2 ** 32, "x", undefined, null]) {
      out.lengths.HMAC[`${length} bits of 16 bytes`] = await outcome(() =>
        importOf("HMAC", { length: 16, algorithm: { name: "HMAC", hash: "SHA-256", length } }));
    }

    // JSON Web Keys.
    const k = "AAECAwQFBgcICQoLDA0ODw";
    const jwks = {
      "the least": { kty: "oct", k },
      "all of it": { kty: "oct", k, alg: "A128CBC", ext: true, key_ops: ["encrypt", "decrypt"], use: "enc" },
      "members that no one asks for": { kty: "oct", k, crv: "P-256", x: "x", more: 5 },
      "no kty": { k },
      "another kty": { kty: "RSA", k },
      "kty in upper case": { kty: "OCT", k },
      "no k": { kty: "oct" },
      "an empty k": { kty: "oct", k: "" },
      "k with padding": { kty: "oct", k: `${k}==` },
      "k in the other alphabet": { kty: "oct", k: "+/ECAwQFBgcICQoLDA0ODw" },
      "k with a space": { kty: "oct", k: ` ${k}` },
      "k with a lone surrogate": { kty: "oct", k: `${k}\ud800` },
      "k with a control character": { kty: "oct", k: `${k}\u0000` },
      "another alg": { kty: "oct", k, alg: "A128GCM" },
      "alg of another length": { kty: "oct", k, alg: "A256CBC" },
      "alg of 192 bits": { kty: "oct", k, alg: "A192CBC" },
      "alg with quotes": { kty: "oct", k, alg: "\"\\" },
      "alg with a lone surrogate": { kty: "oct", k, alg: "\udc00" },
      "ext false": { kty: "oct", k, ext: false },
      "ext null": { kty: "oct", k, ext: null },
      "ext a string": { kty: "oct", k, ext: "false" },
      "no key_ops": { kty: "oct", k, key_ops: [] },
      "too few key_ops": { kty: "oct", k, key_ops: ["encrypt"] },
      "key_ops twice": { kty: "oct", k, key_ops: ["encrypt", "decrypt", "encrypt"] },
      "unknown key_ops": { kty: "oct", k, key_ops: ["encrypt", "decrypt", "x", "\ud800"] },
      "unknown key_ops twice": { kty: "oct", k, key_ops: ["encrypt", "decrypt", "x", "x"] },
      "key_ops that are no list": { kty: "oct", k, key_ops: "encrypt" },
      "use sig": { kty: "oct", k, use: "sig" },
      "another use": { kty: "oct", k, use: "x" },
      "use against key_ops": { kty: "oct", k, use: "enc", key_ops: ["encrypt", "decrypt", "sign"] },
      "null members": { kty: null, k: null },
      "a number as k": { kty: "oct", k: 5 },
      "a getter that throws": { kty: "oct", get k() { throw new RangeError("k"); } },
      "an array": [],
      "a string": "x",
      "null": null,
      "a buffer": bytes(16),
    };
    out.jwk = await each(jwks, (jwk) => subtle.importKey("jwk", jwk, cbc, true, ["encrypt", "decrypt"]));
    out["a jwk as raw"] = await outcome(() => subtle.importKey("raw", jwks["the least"], cbc, true, ["encrypt"]));
    out["key_ops of another usage"] = await outcome(() =>
      subtle.importKey("jwk", { kty: "oct", k, key_ops: ["sign"] }, cbc, true, ["sign"]));
    const read = [];
    await subtle.importKey("jwk", new Proxy(jwks["all of it"], {
      get: (target, key) => (read.push(String(key)), target[key]),
    }), cbc, true, ["encrypt"]);
    out["the order of reads"] = {
      jwk: read,
      importKey: await (async () => {
        const reads = [];
        const seen = (name, value) => new Proxy(value, {
          get: (target, key) => {
            reads.push(`${name}.${String(key)}`);
            const got = target[key];
            return typeof got === "function" ? got.bind(target) : got;
          },
        });
        await outcome(() => subtle.importKey({ toString: () => (reads.push("format"), "raw") }, bytes(16),
          seen("algorithm", { name: "HMAC", hash: seen("hash", { name: "SHA-1" }), length: 128 }), true,
          seen("usages", ["sign"])));
        await outcome(() => subtle.deriveKey(seen("derive", hkdf), keys.HKDF,
          seen("target", { name: "AES-GCM", length: 128 }), true, seen("usages", ["encrypt"])));
        return reads;
      })(),
    };

    // Which fault importKey names first, with more than one.
    out.order = {
      "format and usages": await outcome(() => subtle.importKey("x", bytes(16), "x", true, ["x"])),
      "a wrong format alone": await outcome(() => subtle.importKey("x", bytes(16), "AES-CBC", true, ["encrypt"])),
      "usages and algorithm": await outcome(() => subtle.importKey("raw", bytes(1), "x", true, ["x"])),
      "usages that no list gives": await outcome(() => subtle.importKey("raw", bytes(16), cbc, true, "encrypt")),
      "algorithm and data": await outcome(() => subtle.importKey("raw", {}, "x", true, ["encrypt"])),
      "usages of another and data": await outcome(() => subtle.importKey("raw", bytes(1), cbc, true, ["sign"])),
      "no usages and data": await outcome(() => subtle.importKey("raw", bytes(1), cbc, true, [])),
      "jwk with bytes": await outcome(() => subtle.importKey("jwk", bytes(16), cbc, true, ["encrypt"])),
      "exportKey: format and no key": await outcome(() => subtle.exportKey("x", {})),
      "exportKey: format and hidden": await outcome(() => subtle.exportKey("x", keys.PBKDF2)),
    };
    const hidden = await importOf("AES-CBC", { extractable: false });
    out.exports = {
      "hidden": await outcome(() => subtle.exportKey("raw", hidden)),
      "hidden, as spki": await outcome(() => subtle.exportKey("spki", hidden)),
      "a jwk's members": Object.keys(await subtle.exportKey("jwk", keys["AES-CBC"])).join(),
      "a jwk's prototype": Object.getPrototypeOf(await subtle.exportKey("jwk", keys["AES-CBC"])) === Object.prototype,
      "HMAC of 12 bits": await outcome(async () => subtle.exportKey("jwk", await importOf("HMAC",
        { data: Uint8Array.from([0xb1, 0xff]), algorithm: { name: "HMAC", hash: "SHA-512", length: 12 } }))),
    };

    // Keys that Chrome draws: what they are, not their bytes.
    const generate = {
      "AES-CBC": [{ name: "AES-CBC", length: 128 }, ["encrypt"]],
      "AES-GCM": [{ name: "aes-gcm", length: 256 }, ["decrypt", "encrypt"]],
      "AES-CTR": [{ name: "AES-CTR", length: 256 }, ["wrapKey"]],
      "AES-KW": [{ name: "AES-KW", length: 128 }, ["unwrapKey"]],
      "AES of 192 bits": [{ name: "AES-CBC", length: 192 }, ["encrypt"]],
      "AES of 100 bits": [{ name: "AES-CBC", length: 100 }, ["encrypt"]],
      "AES of no length": [{ name: "AES-CBC" }, ["encrypt"]],
      "AES of 65536 bits": [{ name: "AES-CBC", length: 65536 }, ["encrypt"]],
      "AES by its name": ["AES-CBC", ["encrypt"]],
      "AES that signs": [{ name: "AES-CBC", length: 128 }, ["sign"]],
      "AES for nothing": [{ name: "AES-CBC", length: 128 }, []],
      "AES of a wrong length for nothing": [{ name: "AES-CBC", length: 1 }, []],
      "HMAC": [{ name: "HMAC", hash: "SHA-256" }, ["sign", "verify"]],
      "HMAC with SHA-384": [{ name: "HMAC", hash: { name: "sha-384" } }, ["verify"]],
      "HMAC of 5 bits": [{ name: "HMAC", hash: "SHA-1", length: 5 }, ["sign"]],
      "HMAC of 0 bits": [{ name: "HMAC", hash: "SHA-1", length: 0 }, ["sign"]],
      "HMAC of no hash": [{ name: "HMAC" }, ["sign"]],
      "HMAC of a hash that is none": [{ name: "HMAC", hash: "AES-CBC" }, ["sign"]],
      "ChaCha20-Poly1305": ["ChaCha20-Poly1305", ["encrypt"]],
      "HKDF": ["HKDF", ["deriveBits"]],
      "PBKDF2": ["PBKDF2", ["deriveBits"]],
      "SHA-1": ["SHA-1", ["sign"]],
      "a usage that is none": [{ name: "AES-CBC", length: 128 }, ["x"]],
    };
    out.generated = await each(generate, async ([algorithm, usages]) => {
      const [first, second] = [await subtle.generateKey(algorithm, true, usages),
        await subtle.generateKey(algorithm, true, usages)];
      const [one, two] = [await subtle.exportKey("raw-secret", first), await subtle.exportKey("raw-secret", second)];
      return `${shown(first)} of ${one.byteLength} bytes${one.byteLength > 1 ? `, ${hex(one) !== hex(two)}` : ""}`;
    });
    out.generated.hidden = await outcome(() => subtle.generateKey({ name: "AES-GCM", length: 128 }, false, ["encrypt"]));

    // Wrapped keys.
    const wrappers = { "AES-KW": "AES-KW", "AES-CBC": cbc, "AES-CTR": ctr, "AES-GCM": gcm, "ChaCha20-Poly1305": chacha };
    out.wrapped = {};
    for (const [name, algorithm] of Object.entries(wrappers)) {
      out.wrapped[name] = {};
      for (const [format, key] of [["raw", "AES-CBC"], ["raw", "HMAC"], ["jwk", "HMAC"], ["spki", "HMAC"], ["x", "HMAC"]]) {
        out.wrapped[name][`${key} as ${format}`] = await outcome(async () => {
          const wrapped = await subtle.wrapKey(format, keys[key], keys[name], algorithm);
          const again = await subtle.unwrapKey(format, wrapped, keys[name], algorithm, IMPORTS[key].algorithm, false,
            IMPORTS[key].usages);
          return `${hex(wrapped)} ${shown(again)}`;
        });
      }
    }
    const wrapped = await subtle.wrapKey("raw", keys["AES-CBC"], keys["AES-KW"], "AES-KW");
    const unwrap = (changes = {}) => {
      const from = { format: "raw", data: wrapped, key: keys["AES-KW"], algorithm: "AES-KW", of: "AES-CBC",
        usages: ["encrypt"], ...changes };
      return subtle.unwrapKey(from.format, from.data, from.key, from.algorithm, from.of, true, from.usages);
    };
    out.wrapping = {
      "a hidden key": await outcome(() => subtle.wrapKey("raw", hidden, keys["AES-KW"], "AES-KW")),
      "a hidden key and another's wrapping key": await outcome(() => subtle.wrapKey("raw", hidden, keys["AES-CBC"], "AES-KW")),
      "a key without an export": await outcome(() => subtle.wrapKey("raw", keys.HKDF, keys["AES-KW"], "AES-KW")),
      "a wrapping key without the usage": await outcome(async () => subtle.wrapKey("raw", keys["AES-CBC"],
        await importOf("AES-KW", { usages: ["unwrapKey"] }), "AES-KW")),
      "an algorithm that wraps nothing": await outcome(() => subtle.wrapKey("raw", keys["AES-CBC"], keys.HMAC, "HMAC")),
      "bytes that are not of 8": await outcome(() => unwrap({ data: bytes(25) })),
      "too few bytes": await outcome(() => unwrap({ data: bytes(16) })),
      "other bytes": await outcome(() => unwrap({ data: bytes(24) })),
      "for no usage": await outcome(() => unwrap({ usages: [] })),
      "for another usage": await outcome(() => unwrap({ usages: ["sign"] })),
      "as another algorithm": await outcome(() => unwrap({ of: { name: "HMAC", hash: "SHA-1" }, usages: ["sign"] })),
      "as a jwk that is none": await outcome(() => unwrap({ format: "jwk" })),
      "faults of all": await outcome(() => unwrap({ format: "x", usages: ["x"], algorithm: "x", of: "x", data: 5 })),
      "usages before the algorithm": await outcome(() => unwrap({ usages: ["x"], algorithm: "x" })),
      "the algorithm before the key's": await outcome(() => unwrap({ algorithm: "x", of: "y" })),
      "the key's algorithm before the data": await outcome(() => unwrap({ of: "y", data: 5 })),
    };

    // The bytes are copied once the algorithm is read.
    const changed = bytes(4);
    const late = bytes(4);
    out.copies = {
      "a getter changes the data": await outcome(() =>
        subtle.encrypt({ name: "AES-CBC", get iv() { changed.fill(9); return bytes(16); } }, keys["AES-CBC"], changed)),
      "the data changes after the call": await outcome(() => {
        const promise = subtle.encrypt(cbc, keys["AES-CBC"], late);
        late.fill(0);
        return promise;
      }),
      "a getter detaches the iv": await outcome(() => {
        const iv = bytes(12);
        return subtle.encrypt({ name: "AES-GCM", iv, get additionalData() {
          structuredClone(iv.buffer, { transfer: [iv.buffer] });
          return bytes(1);
        } }, keys["AES-GCM"], data);
      }),
    };

    // What has its result before the call returns, and what a thread of its own computes: that comes after every
    // microtask, one after the other.
    const log = [];
    const all = [];
    const track = (name, promise) => all.push(promise.then(() => log.push(name), () => log.push(`${name} fails`)));
    track("PBKDF2 of many iterations", subtle.deriveBits({ ...pbkdf2, iterations: 20000 }, keys.PBKDF2, 128));
    track("PBKDF2 of one", subtle.deriveBits({ ...pbkdf2, iterations: 1 }, keys.PBKDF2, 128));
    track("PBKDF2 to a key", subtle.deriveKey({ ...pbkdf2, iterations: 1 }, keys.PBKDF2, { name: "AES-GCM", length: 128 },
      false, ["encrypt"]));
    track("PBKDF2 of none", subtle.deriveBits({ ...pbkdf2, iterations: 0 }, keys.PBKDF2, 128));
    track("PBKDF2 with another's key", subtle.deriveBits(pbkdf2, keys.HKDF, 128));
    track("HKDF", subtle.deriveBits(hkdf, keys.HKDF, 128));
    track("importKey", importOf("AES-CBC"));
    track("generateKey", subtle.generateKey({ name: "HMAC", hash: "SHA-1" }, true, ["sign"]));
    track("exportKey", subtle.exportKey("jwk", keys.HMAC));
    track("encrypt", subtle.encrypt(cbc, keys["AES-CBC"], data));
    track("wrapKey", subtle.wrapKey("jwk", keys.HMAC, keys["AES-KW"], "AES-KW"));
    track("sign", subtle.sign("HMAC", keys.HMAC, data));
    track("a microtask", Promise.resolve());
    log.push("the end of the script");
    await Promise.all(all);
    out.settling = log;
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
  const derive = { name: "PBKDF2", hash: "SHA-1", salt: new Uint8Array(8), iterations: 1 };
  const realms = async (from, receiver) => {
    const key = await from.importKey.call(receiver, "raw", new Uint8Array(16), "AES-GCM", true, ["encrypt"]);
    const jwk = await from.exportKey.call(receiver, "jwk", key);
    const password = await from.importKey.call(receiver, "raw", new Uint8Array(1), "PBKDF2", false, ["deriveBits"]);
    const promise = from.deriveBits.call(receiver, derive, password, 8);
    const refused = await from.exportKey.call(receiver, "x", key).catch((e) => e);
    const failed = await from.exportKey.call(receiver, "spki", key).catch((e) => e);
    return [key, key.algorithm, key.usages, jwk, jwk.key_ops, promise, await promise, refused, failed].map(realm);
  };
  const own = SubtleCrypto.prototype;
  record.realms = {
    "the frame's own": await realms(subtle, subtle),
    "the page's functions on the frame's": await realms(own, subtle),
    "the frame's functions on the page's": await realms(subtle, crypto.subtle),
  };

  // A frame that goes while its derivation runs, and one that has gone.
  const password = await subtle.importKey("raw", new Uint8Array(1), "PBKDF2", false, ["deriveBits"]);
  const settles = (promise) => Promise.race([
    promise.then((value) => `gives ${value.byteLength ?? value.type}`, (e) => `${e.name}: ${e.message}`),
    new Promise((resolve) => setTimeout(resolve, 200, "is pending")),
  ]);
  const running = subtle.deriveBits(derive, password, 8);
  frame.remove();
  const gone = async (call) => {
    try {
      return await settles(call());
    } catch (e) {
      return `throws ${e.name}: ${e.message}`;
    }
  };
  record.gone = {
    "a derivation that runs": await settles(running),
    "a derivation": await gone(() => subtle.deriveBits(derive, password, 8)),
    "an import": await gone(() => subtle.importKey("raw", new Uint8Array(16), "AES-GCM", true, ["encrypt"])),
    "an import of the page's": await gone(() =>
      own.importKey.call(subtle, "raw", new Uint8Array(16), "AES-GCM", true, ["encrypt"])),
    "an unknown algorithm": await gone(() => subtle.importKey("raw", new Uint8Array(16), "x", true, ["encrypt"])),
  };
  return record;
})()
