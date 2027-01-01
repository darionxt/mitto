// What crypto.subtle does with the post-quantum algorithms, and what
// encapsulateKey(), encapsulateBits(), decapsulateKey(), decapsulateBits(),
// getPublicKey() and supports() do, in a page at an HTTP origin that is a secure
// context and in a worker of it, which tests/test_page_web_crypto_post_quantum.py
// runs in a Page that a Session opened and compares with what Chrome 157 gave
// for the same script, in tests/data/web_crypto_post_quantum_cases.json. Its
// value is a promise of the record. The seeds are bytes that count up, and
// nobody's.

(async () => {
  // Runs in the page and, from its source, in a worker.
  const inEachGlobal = async () => {
    const out = {};
    const { subtle } = crypto;
    const hex = (buffer) => Array.from(new Uint8Array(buffer), (byte) => byte.toString(16).padStart(2, "0")).join("");
    const bytes = (length, first = 0) => new Uint8Array(length).map((_, i) => first + i);
    const shown = (key) =>
      `${key.type} ${key.extractable} ${JSON.stringify(key.algorithm)} ${JSON.stringify(key.usages)}`;
    // Long bytes and strings are told by their length and their SHA-256.
    const brief = async (data) => {
      const long = typeof data === "string" ? new TextEncoder().encode(data) : new Uint8Array(data);
      return `${long.length} of ${hex(await subtle.digest("SHA-256", long))}`;
    };
    const describe = async (value) => {
      if (value instanceof ArrayBuffer) {
        return value.byteLength > 64 ? brief(value) : hex(value);
      }
      if (value instanceof CryptoKey) {
        return shown(value);
      }
      if (typeof value?.kty === "string") {
        return JSON.stringify({ ...value, pub: value.pub && await brief(value.pub) });
      }
      return value !== null && typeof value === "object" ? JSON.stringify(value) : `gives ${String(value)}`;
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
        return await describe(await promise);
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
    const named = (names) => Object.fromEntries(names.map((name) => [name, name]));

    const FORMATS = named(["raw", "raw-public", "raw-seed", "raw-private", "raw-secret", "spki", "pkcs8", "jwk"]);
    const USAGES = named(["encrypt", "sign", "verify", "deriveBits", "wrapKey", "encapsulateKey", "encapsulateBits",
      "decapsulateKey", "decapsulateBits"]);
    const SIGNERS = ["ML-DSA-44", "ML-DSA-65", "ML-DSA-87"];
    const KEMS = ["ML-KEM-768", "ML-KEM-1024", "MLKEM768-X25519"];
    const ALL = [...SIGNERS, ...KEMS];
    const SEEDS = { "ML-KEM-768": 64, "ML-KEM-1024": 64 };
    const CIPHERTEXTS = { "ML-KEM-768": 1088, "ML-KEM-1024": 1568, "MLKEM768-X25519": 1120 };
    const usesOf = (name) => (SIGNERS.includes(name) ? [["verify"], ["sign"]]
      : [["encapsulateKey", "encapsulateBits"], ["decapsulateKey", "decapsulateBits"]]);
    const keys = {};
    for (const name of ALL) {
      const [open, secret] = usesOf(name);
      const key = await subtle.importKey("raw-seed", bytes(SEEDS[name] ?? 32), name, true, secret).catch(() => null);
      keys[name] = [await subtle.getPublicKey(key, open).catch(() => null), key];
    }
    const data = new TextEncoder().encode("sample");
    const gcm = { name: "AES-GCM", iv: bytes(12) };

    // What a key shows, and how it goes out and comes in again in each format.
    out.formats = {};
    out.faults = {};
    out.usages = {};
    for (const name of ALL) {
      out.formats[name] = {};
      out.usages[name] = {};
      for (const [i, which] of ["open", "secret"].entries()) {
        const key = keys[name][i];
        out.formats[name][which] = await each(FORMATS, async (format) => {
          const exported = await subtle.exportKey(format, key);
          const again = await subtle.importKey(format, exported, name, false, usesOf(name)[i]);
          return [await describe(exported), shown(again)];
        });
        const from = which === "open" ? "raw-public" : "raw-seed";
        out.usages[name][which] = await each({ none: [], ...USAGES }, async (usage) =>
          subtle.importKey(from, await subtle.exportKey(from, key), name, true, [usage].flat()));
      }
      out.faults[name] = await each(FORMATS, (format) =>
        subtle.importKey(format, format === "jwk" ? { kty: "AKP" } : bytes(33), name, true, usesOf(name)[0]));
    }

    // JSON Web Keys.
    out.jwk = {};
    for (const name of ["ML-DSA-44", "ML-KEM-768", "MLKEM768-X25519"]) {
      const jwks = await Promise.all(keys[name].map((key) => subtle.exportKey("jwk", key))).catch(() => [{}, {}]);
      const other = SIGNERS.includes(name) ? "ML-DSA-65" : "ML-KEM-1024";
      out.jwk[name] = await each({
        "no alg": [0, { alg: undefined }],
        "another alg": [0, { alg: other }],
        "another kty": [0, { kty: "OKP" }],
        "no kty": [0, { kty: undefined }],
        "use sig": [0, { key_ops: undefined, use: "sig" }],
        "use enc": [0, { key_ops: undefined, use: "enc" }],
        "no key_ops": [0, { key_ops: undefined }],
        "other key_ops": [0, { key_ops: ["encrypt"] }],
        "not to be given out": [0, { ext: false }],
        "no pub": [1, { pub: undefined }],
        "a short pub": [0, { pub: jwks[0].pub?.slice(4) }],
        "a pub that is no base64url": [0, { pub: "+" }],
        "a short priv": [1, { priv: jwks[1].priv?.slice(4) }],
        "an empty priv": [1, { priv: "" }],
        "another priv": [1, { priv: `AAAA${jwks[1].priv?.slice(4)}` }],
      }, ([i, changes]) => subtle.importKey("jwk", { ...jwks[i], ...changes }, name, true, usesOf(name)[i]));
    }

    // Signatures, which differ each time.
    const contexts = { "none": {}, "undefined": { context: undefined }, "an empty one": { context: bytes(0) },
      "one": { context: bytes(3) }, "a buffer": { context: bytes(3).buffer }, "the longest": { context: bytes(255) },
      "longer": { context: bytes(256) }, "null": { context: null }, "a string": { context: "x" } };
    out.signatures = {};
    for (const name of SIGNERS) {
      const [open, secret] = keys[name];
      out.signatures[name] = await each(contexts, async (context) => {
        const algorithm = { name, ...context };
        const signature = await subtle.sign(algorithm, secret, data);
        const again = await subtle.sign(algorithm, secret, data);
        const verify = (changed, signed = signature) => subtle.verify(changed, open, signed, data);
        return [signature.byteLength, hex(signature) !== hex(again), await verify(algorithm), await verify(name),
          await verify({ name, context: bytes(4) }), await verify(algorithm, signature.slice(1)),
          await verify(algorithm, bytes(0))];
      });
    }
    out.signatures["a public key signs"] = await outcome(() => subtle.sign("ML-DSA-44", keys["ML-DSA-44"][0], data));
    out.signatures["a private key verifies"] = await outcome(() =>
      subtle.verify("ML-DSA-44", keys["ML-DSA-44"][1], bytes(1), data));
    out.signatures["another algorithm's key"] = await outcome(() =>
      subtle.sign("ML-DSA-44", keys["ML-DSA-65"][1], data));

    // Encapsulated bits and keys. Any ciphertext of the right length gives bits, always the same for one key.
    const shape = (result) => [Object.keys(result), Object.getPrototypeOf(result) === Object.prototype,
      JSON.stringify(Object.getOwnPropertyDescriptors(result), (key, value) =>
        (value instanceof ArrayBuffer ? value.byteLength : value instanceof CryptoKey ? shown(value) : value))];
    const targets = {
      "AES-GCM": ["AES-GCM", ["encrypt"]],
      "AES-KW": ["AES-KW", ["wrapKey"]],
      "HMAC": [{ name: "HMAC", hash: "SHA-256" }, ["sign"]],
      "HMAC of 250 bits": [{ name: "HMAC", hash: "SHA-256", length: 250 }, ["sign"]],
      "HMAC of 128 bits": [{ name: "HMAC", hash: "SHA-256", length: 128 }, ["sign"]],
      "HMAC of 512 bits": [{ name: "HMAC", hash: "SHA-256", length: 512 }, ["sign"]],
      "HKDF": ["HKDF", ["deriveBits"]],
      "PBKDF2": ["PBKDF2", ["deriveKey"]],
      "ChaCha20-Poly1305": ["ChaCha20-Poly1305", ["decrypt"]],
      "Ed25519": ["Ed25519", ["verify"]],
      "ML-KEM-768": ["ML-KEM-768", ["encapsulateKey"]],
      "another usage": ["AES-GCM", ["sign"]],
      "no usage": ["AES-GCM", []],
      "a usage that is none": ["AES-GCM", ["x"]],
      "no import": ["SHA-256", ["sign"]],
      "no algorithm": ["x", ["sign"]],
    };
    out.encapsulated = {};
    for (const name of KEMS) {
      const [open, secret] = keys[name];
      const known = bytes(CIPHERTEXTS[name]);
      out.encapsulated[name] = {
        "bits": await outcome(async () => {
          const result = await subtle.encapsulateBits(name, open);
          const again = await subtle.encapsulateBits({ name }, open);
          const bits = await subtle.decapsulateBits(name, secret, result.ciphertext);
          return [...shape(result), hex(result.ciphertext) !== hex(again.ciphertext),
            hex(bits) === hex(result.sharedKey)];
        }),
        "a known ciphertext": await outcome(() => subtle.decapsulateBits(name, secret, known)),
        "a shorter one": await outcome(() => subtle.decapsulateBits(name, secret, known.subarray(1))),
        "a longer one": await outcome(() => subtle.decapsulateBits(name, secret, bytes(known.length + 1))),
        "none": await outcome(() => subtle.decapsulateBits(name, secret, bytes(0))),
        "keys": await each(targets, async ([algorithm, usages]) => {
          const result = await subtle.encapsulateKey(name, open, algorithm, true, usages);
          const key = await subtle.decapsulateKey(name, secret, result.ciphertext, algorithm, false, usages);
          const shared = new Uint8Array(await subtle.decapsulateBits(name, secret, result.ciphertext));
          if (algorithm.length === 250) {
            shared[31] &= 0xc0;  // The key's last byte has 2 bits of it, and 6 that are 0.
          }
          const exported = await subtle.exportKey("raw-secret", result.sharedKey).catch(() => bytes(0));
          return [...shape(result), shown(key), hex(exported) === hex(shared)];
        }),
        "a known key": await outcome(async () => subtle.exportKey("raw-secret",
          await subtle.decapsulateKey(name, secret, known, "AES-CBC", true, ["decrypt"]))),
        "a key of a shorter one": await outcome(() =>
          subtle.decapsulateKey(name, secret, known.subarray(1), "AES-CBC", true, ["sign"])),
      };
    }

    // The order of the checks.
    const kem = "ML-KEM-768";
    const [open, secret] = keys[kem];
    const signer = keys["ML-DSA-44"][1];
    const log = [];
    const logged = (tag, name) => ({ get name() { log.push(tag); return name; } });
    const onlyBits = await subtle.getPublicKey(secret, ["encapsulateBits"]).catch(() => null);
    const onlyKeys = await subtle.getPublicKey(secret, ["encapsulateKey"]).catch(() => null);
    const changing = bytes(1088);
    out.order = {
      "a usage before an algorithm": await outcome(() => subtle.encapsulateKey("x", open, "y", true, ["z"])),
      "the algorithm before the key's": await outcome(() => subtle.encapsulateKey("x", open, "y", true, [])),
      "the key's before the key": await outcome(() => subtle.encapsulateKey(kem, signer, "y", true, [])),
      "the key before its usages": await outcome(() => subtle.encapsulateKey(kem, signer, "AES-GCM", true, [])),
      "a private key": await outcome(() => subtle.encapsulateBits(kem, secret)),
      "a public key": await outcome(() => subtle.decapsulateBits(kem, open, bytes(1088))),
      "a key for bits alone": await outcome(() => subtle.encapsulateKey(kem, onlyBits, "AES-GCM", true, ["encrypt"])),
      "a key for keys alone": await outcome(() => subtle.encapsulateBits(kem, onlyKeys)),
      "another algorithm of the two": await outcome(() => subtle.encapsulateBits("ML-KEM-1024", open)),
      "one without encapsulation": await outcome(() => subtle.encapsulateBits("AES-GCM", open)),
      "ML-KEM-512": await outcome(() => subtle.encapsulateBits("ML-KEM-512", open)),
      "a ciphertext that is none": await outcome(() => subtle.decapsulateBits("x", open, "y")),
      "a key that is none": await outcome(() => subtle.decapsulateBits("x", {}, "y")),
      "too few arguments": [await outcome(() => subtle.encapsulateBits(kem)),
        await outcome(() => subtle.encapsulateKey(kem, open, "AES-GCM", true)),
        await outcome(() => subtle.decapsulateBits(kem, secret)),
        await outcome(() => subtle.decapsulateKey(kem, secret, bytes(1), "AES-GCM", true)),
        await outcome(() => subtle.getPublicKey(secret))],
      "the getters": [await outcome(() => subtle.decapsulateKey(logged("kem", kem), secret, bytes(1088),
        logged("key", "AES-GCM"), false, ["encrypt"])), log],
      "a ciphertext that a getter changes": await outcome(() => subtle.decapsulateBits(
        { get name() { changing.fill(0); return kem; } }, secret, changing)),
      "a getter that throws": await outcome(() =>
        subtle.encapsulateBits({ get name() { throw new RangeError("mine"); } }, open)),
    };

    // The public keys of private ones, of each algorithm with pairs.
    const rsa = { name: "RSA-PSS", hash: "SHA-1", modulusLength: 1024, publicExponent: Uint8Array.of(1, 0, 1) };
    const pairs = { "RSASSA-PKCS1-v1_5": [{ ...rsa, name: "RSASSA-PKCS1-v1_5" }, ["sign", "verify"]],
      "RSA-PSS": [rsa, ["sign", "verify"]], "RSA-OAEP": [{ ...rsa, name: "RSA-OAEP" }, ["decrypt", "encrypt"]],
      "ECDSA": [{ name: "ECDSA", namedCurve: "P-256" }, ["sign", "verify"]],
      "ECDH": [{ name: "ECDH", namedCurve: "P-384" }, ["deriveBits"]], "Ed25519": ["Ed25519", ["sign", "verify"]],
      "X25519": ["X25519", ["deriveBits"]], ...Object.fromEntries(ALL.map((name) => [name, [name,
        usesOf(name).flat()]])) };
    const aes = await subtle.generateKey({ name: "AES-GCM", length: 128 }, true, ["encrypt"]);
    out.publicKeys = await each(pairs, async ([algorithm, usages]) => {
      const pair = await subtle.generateKey(algorithm, false, usages);
      const key = await subtle.getPublicKey(pair.privateKey, pair.publicKey.usages);
      const jwks = await Promise.all([key, pair.publicKey].map((one) => subtle.exportKey("jwk", one)));
      return [Object.keys(pair), shown(pair.publicKey), shown(pair.privateKey), shown(key) === shown(pair.publicKey),
        JSON.stringify(jwks[0]) === JSON.stringify(jwks[1]), shown(await subtle.getPublicKey(pair.privateKey, [])),
        await outcome(() => subtle.getPublicKey(pair.privateKey, pair.privateKey.usages)),
        await outcome(() => subtle.getPublicKey(pair.publicKey, []))];
    });
    out.publicKeys["a secret key"] = await outcome(() => subtle.getPublicKey(aes, ["x"]));
    out.publicKeys["a public key and no usage"] = await outcome(() => subtle.getPublicKey(open, ["x"]));
    out.publicKeys["no usage"] = await outcome(() => subtle.getPublicKey(secret, ["x"]));
    out.publicKeys["no key"] = await outcome(() => subtle.getPublicKey({}, []));

    // What generateKey() refuses.
    out.generated = await each({ "for nothing": ["ML-DSA-44", []], "only to verify": ["ML-DSA-44", ["verify"]],
      "for another usage": ["ML-DSA-44", ["encrypt"]], "only to encapsulate": [kem, ["encapsulateKey"]],
      "to sign": [kem, ["sign"]], "ML-KEM-512": ["ML-KEM-512", ["decapsulateBits"]],
      "in lower case": ["mlkem768-x25519", ["decapsulateBits"]] }, async ([algorithm, usages]) =>
      Object.values(await subtle.generateKey(algorithm, true, usages)).map(shown));

    // What is supported.
    const OPERATIONS = ["encrypt", "decrypt", "sign", "verify", "digest", "generateKey", "importKey", "exportKey",
      "deriveKey", "deriveBits", "wrapKey", "unwrapKey", "encapsulateKey", "encapsulateBits", "decapsulateKey",
      "decapsulateBits", "getPublicKey", "get key length", "Encrypt", ""];
    const supportsOf = (receiver, ...given) => {
      try {
        return SubtleCrypto.supports.apply(receiver, given);
      } catch (e) {
        return `throws ${e?.name}: ${e?.message}`;
      }
    };
    const supports = (...given) => supportsOf(SubtleCrypto, ...given);
    const supported = (...given) => OPERATIONS.filter((operation) => supports(operation, ...given) === true);
    const hash = "SHA-256";
    const info = { salt: bytes(1), info: bytes(1) };
    const exponent = Uint8Array.of(1, 0, 1);
    const ecdh = await subtle.generateKey({ name: "ECDH", namedCurve: "P-256" }, true, ["deriveBits"]);
    const x25519 = await subtle.generateKey("X25519", true, ["deriveBits"]);
    const algorithms = {
      ...named(["AES-CBC", "AES-CTR", "AES-GCM", "AES-KW", "HMAC", "SHA-1", "SHA-256", "SHA-384", "SHA-512", "SHA3-256",
        "cSHAKE128", "RSASSA-PKCS1-v1_5", "RSA-PSS", "RSA-OAEP", "ECDSA", "ECDH", "HKDF", "PBKDF2", "Ed25519", "X25519",
        "Ed448", "X448", "Argon2id", "ChaCha20-Poly1305", "AES-OCB", "ML-KEM-512", ...ALL, "ml-dsa-44", "x", ""]),
      "AES-GCM of 128 bits": { name: "AES-GCM", length: 128 },
      "AES-GCM of 129 bits": { name: "AES-GCM", length: 129 },
      "AES-GCM with an iv": gcm,
      "AES-GCM with no iv's bytes": { name: "AES-GCM", iv: bytes(0) },
      "AES-GCM with a short tag": { ...gcm, tagLength: 24 },
      "AES-GCM with a tag": { ...gcm, tagLength: 96 },
      "AES-CBC with an iv": { name: "AES-CBC", iv: bytes(16) },
      "AES-CBC with a short iv": { name: "AES-CBC", iv: bytes(15) },
      "AES-CTR with a counter": { name: "AES-CTR", counter: bytes(16), length: 64 },
      "AES-CTR with a counter of 0 bits": { name: "AES-CTR", counter: bytes(16), length: 0 },
      "AES-CTR with a short counter": { name: "AES-CTR", counter: bytes(15), length: 64 },
      "AES-KW of 192 bits": { name: "AES-KW", length: 192 },
      "ChaCha20-Poly1305 with an iv": { name: "ChaCha20-Poly1305", iv: bytes(12) },
      "ChaCha20-Poly1305 with a short iv": { name: "ChaCha20-Poly1305", iv: bytes(11) },
      "HMAC with a hash": { name: "HMAC", hash },
      "HMAC of 0 bits": { name: "HMAC", hash, length: 0 },
      "HMAC of 9 bits": { name: "HMAC", hash, length: 9 },
      "HMAC with a hash that is none": { name: "HMAC", hash: "AES-GCM" },
      "RSA-PSS with a hash": { name: "RSA-PSS", hash },
      "RSA-PSS with a salt": { name: "RSA-PSS", saltLength: 20 },
      "RSA-PSS of 1024 bits": { ...rsa },
      "RSA-PSS of 1025 bits": { ...rsa, modulusLength: 1025 },
      "RSA-PSS of 248 bits": { ...rsa, modulusLength: 248 },
      "RSA-PSS of 16392 bits": { ...rsa, modulusLength: 16392 },
      "RSA-PSS with the exponent 3": { ...rsa, publicExponent: Uint8Array.of(3) },
      "RSA-PSS with the exponent 5": { ...rsa, publicExponent: Uint8Array.of(5) },
      "RSA-OAEP with a label": { name: "RSA-OAEP", label: bytes(1) },
      "RSASSA-PKCS1-v1_5 of 2048 bits": { name: "RSASSA-PKCS1-v1_5", hash, modulusLength: 2048,
        publicExponent: exponent },
      "ECDSA with a hash": { name: "ECDSA", hash },
      "ECDSA with a curve": { name: "ECDSA", namedCurve: "P-256" },
      "ECDSA with a curve that is none": { name: "ECDSA", namedCurve: "K-256" },
      "ECDH with a curve": { name: "ECDH", namedCurve: "P-521" },
      "ECDH with a key": { name: "ECDH", public: ecdh.publicKey },
      "ECDH with a private key": { name: "ECDH", public: ecdh.privateKey },
      "ECDH with another's key": { name: "ECDH", public: x25519.publicKey },
      "X25519 with a key": { name: "X25519", public: x25519.publicKey },
      "X25519 with another's key": { name: "X25519", public: ecdh.publicKey },
      "HKDF with params": { name: "HKDF", hash, ...info },
      "PBKDF2 with params": { name: "PBKDF2", hash, salt: bytes(1), iterations: 1 },
      "PBKDF2 of no iterations": { name: "PBKDF2", hash, salt: bytes(1), iterations: 0 },
      "ML-DSA-44 with a context": { name: "ML-DSA-44", context: bytes(255) },
      "ML-DSA-44 with a long context": { name: "ML-DSA-44", context: bytes(256) },
      "ML-DSA-44 with a context that is none": { name: "ML-DSA-44", context: 1 },
      "no name": {},
    };
    out.supports = {};
    for (const [name, algorithm] of Object.entries(algorithms)) {
      out.supports[name] = supported(algorithm);
    }
    const derivers = named(["ECDH with a key", "X25519 with a key", "HKDF with params", "PBKDF2 with params", "HKDF"]);
    const lengths = { "0": 0, "7": 7, "8": 8, "256": 256, "257": 257, "264": 264, "65280": 65280, "65288": 65288,
      "2 ** 32 + 8": 2 ** 32 + 8, "-8": -8, "8.5": 8.5, "NaN": NaN, "null": null, "undefined": undefined };
    out.supportsLengths = {};
    for (const name of Object.keys(derivers)) {
      out.supportsLengths[name] = Object.fromEntries(Object.entries(lengths).map(([length, value]) =>
        [length, ["deriveBits", "deriveKey"].map((operation) => supports(operation, algorithms[name], value))]));
    }
    // With the algorithm of a key that comes of the operation.
    const others = ["AES-GCM", "AES-GCM of 128 bits", "AES-GCM of 129 bits", "AES-KW of 192 bits", "HMAC",
      "HMAC with a hash", "HMAC of 0 bits", "HMAC of 9 bits", "HKDF", "PBKDF2", "ChaCha20-Poly1305", "Ed25519",
      "ECDSA with a curve", "RSA-PSS with a hash", "RSA-PSS", "ML-KEM-768", "SHA-256", "x", "no name"];
    out.supportsWith = {};
    for (const name of ["ECDH with a key", "HKDF with params", "PBKDF2 with params", "AES-GCM with an iv", "AES-KW",
      "RSA-OAEP", "ML-KEM-768", "MLKEM768-X25519", "AES-CBC"]) {
      out.supportsWith[name] = Object.fromEntries(others.map((other) =>
        [other, supported(algorithms[name], algorithms[other])]));
    }
    // What the third argument is taken for, and what a getter does.
    const gets = [];
    const spied = (tag, target) => new Proxy(target, { get(object, member) {
      gets.push(`${tag}.${String(member)}`);
      return object[member];
    } });
    const throwing = (error) => ({ get name() { throw error; } });
    const hkdf = algorithms["HKDF with params"];
    out.supportsArguments = {
      "true": supports("deriveBits", hkdf, true),
      "a string of a number": supports("deriveBits", hkdf, "8"),
      "a list": supports("deriveBits", hkdf, [8]),
      "a Number object": supports("deriveBits", hkdf, new Number(8)),
      "a BigInt": supports("deriveBits", hkdf, 8n),
      "a symbol": supports("deriveBits", hkdf, Symbol("s")),
      "Infinity": supports("deriveBits", hkdf, Infinity),
      "a fourth": supports("deriveBits", hkdf, 8, "x"),
      "one": supports("digest"),
      "none": supports(),
      "no algorithm": [supports("digest", null), supports("digest", undefined), supports("digest", 1),
        supports("digest", Symbol("s"))],
      "a name that is a list": supports("digest", ["SHA-256"]),
      "an operation that is an object": supports({ toString: () => "digest" }, "SHA-256"),
      "an operation that throws": supports({ toString() { throw new RangeError("mine"); } }, "SHA-256"),
      "a getter that throws": [supports("digest", throwing(new RangeError("mine"))),
        supports("deriveKey", hkdf, throwing(new RangeError("mine"))),
        supports("x", throwing(new RangeError("mine")))],
      "a name that throws": supports("digest", { name: { toString() { throw new RangeError("mine"); } } }),
      "of another receiver": [supportsOf(null, "digest", "SHA-256"), supportsOf(subtle, "digest", "SHA-256")],
      "of an object": typeof subtle.supports,
      "its length": [SubtleCrypto.supports.length, SubtleCrypto.supports.name],
      "its reads": [supports("deriveKey", spied("hkdf", hkdf), spied("gcm", algorithms["AES-GCM of 128 bits"])),
        supports("wrapKey", spied("wrapper", gcm), spied("wrapped", { name: "HMAC", hash })),
        supports("unwrapKey", spied("unwrapper", { name: "AES-GCM" })), gets],
    };
    // What a member throws when it becomes a number or a string, in supports() and in an operation.
    const fail = () => { throw new RangeError("mine"); };
    const failing = { valueOf: fail, toString: fail };
    const failingAfter = (times) => ({ valueOf: () => (times-- > 0 ? 128 : fail()) });
    const gcmOf = (length) => ({ name: "AES-GCM", length });
    const ctr = { name: "AES-CTR", counter: bytes(16), length: failing };
    out.conversions = {
      "a length": [128n, Symbol("s"), failing, { valueOf: () => 128 }, {}, 2 ** 32].map((length) =>
        supports("generateKey", gcmOf(length))),
      "a length to derive": [0, 1, 2, 3].map((times) => supports("deriveKey", hkdf, gcmOf(failingAfter(times)))),
      "a length to wrap": [supports("wrapKey", ctr, "HMAC"), supports("unwrapKey", ctr, "HMAC")],
      "a tag's length": supports("encrypt", { ...gcm, tagLength: failing }),
      "a modulus": supports("generateKey", { ...rsa, modulusLength: failing }),
      "iterations": supports("deriveBits", { name: "PBKDF2", hash, salt: bytes(1), iterations: 1n }, 8),
      "a hash and a length": [supports("importKey", { name: "HMAC", hash, length: failing }),
        supports("importKey", { name: "HMAC", hash: failing, length: failing })],
      "a hash's name": supports("sign", { name: "ECDSA", hash: { name: failing } }),
      "a curve": [failing, Symbol("s")].map((namedCurve) =>
        supports("generateKey", { name: "ECDSA", namedCurve })),
      "in generateKey()": await Promise.all([128n, Symbol("s"), failing].map((length) =>
        outcome(() => subtle.generateKey(gcmOf(length), true, ["encrypt"])))),
      "in encrypt()": await outcome(() => subtle.encrypt({ ...gcm, tagLength: failing }, aes, bytes(1))),
    };

    // Wrapped and cloned keys.
    const wrapper = await subtle.importKey("raw", bytes(16), gcm, true, ["wrapKey", "unwrapKey"]);
    out.wrapped = {};
    out.clones = {};
    for (const name of ALL) {
      const [, key] = keys[name];
      out.wrapped[name] = await each(named(["raw-seed", "pkcs8", "jwk"]), async (format) => {
        const wrapped = await subtle.wrapKey(format, key, wrapper, gcm);
        return [wrapped.byteLength, shown(await subtle.unwrapKey(format, wrapped, wrapper, gcm, name, false,
          key.usages))];
      });
      out.clones[name] = [];
      for (const one of keys[name]) {
        out.clones[name].push(await outcome(async () => {
          const clone = structuredClone(one);
          const jwks = await Promise.all([clone, one].map((each) => each && subtle.exportKey("jwk", each)));
          return clone && [clone !== one, shown(clone) === shown(one),
            JSON.stringify(jwks[0]) === JSON.stringify(jwks[1])];
        }));
      }
    }

    // What has its result before the call returns.
    const settled = [];
    const all = [];
    const track = (name, promise) =>
      all.push(promise.then(() => settled.push(name), () => settled.push(`${name} fails`)));
    track("a pair", subtle.generateKey("ML-DSA-44", true, ["sign"]));
    track("a pair of two", subtle.generateKey("MLKEM768-X25519", true, ["decapsulateBits"]));
    track("a signature", subtle.sign("ML-DSA-44", signer, data));
    track("encapsulated bits", subtle.encapsulateBits(kem, open));
    track("an encapsulated key", subtle.encapsulateKey(kem, open, "HKDF", false, ["deriveBits"]));
    track("encapsulated bits of a wrong key", subtle.encapsulateBits(kem, secret));
    track("decapsulated bits", subtle.decapsulateBits(kem, secret, bytes(1088)));
    track("bits of no ciphertext", subtle.decapsulateBits(kem, secret, bytes(0)));
    track("a public key", subtle.getPublicKey(secret, []));
    track("a public key's", subtle.getPublicKey(open, []));
    track("a microtask", Promise.resolve());
    settled.push("the end of the script");
    await Promise.all(all);
    out.settling = settled;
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
  const realms = async (from, receiver) => {
    const { publicKey, privateKey } = await subtle.generateKey("ML-KEM-768", true, ["encapsulateBits",
      "encapsulateKey", "decapsulateBits"]);
    const promise = from.encapsulateBits.call(receiver, "ML-KEM-768", publicKey);
    const bits = await promise;
    const key = await from.encapsulateKey.call(receiver, "ML-KEM-768", publicKey, "HKDF", false, ["deriveBits"]);
    return [promise, bits, bits.ciphertext, bits.sharedKey, key, key.ciphertext, key.sharedKey,
      await from.decapsulateBits.call(receiver, "ML-KEM-768", privateKey, bits.ciphertext),
      await from.getPublicKey.call(receiver, privateKey, [])].map(realm);
  };
  record.realms = {
    "the frame's own": await realms(subtle, subtle),
    "the page's function on the frame's": await realms(SubtleCrypto.prototype, subtle),
    "the frame's function on the page's": await realms(subtle, crypto.subtle),
  };
  frame.remove();
  return record;
})()
