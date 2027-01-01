// What the members of crypto.subtle do with key pairs in a page at an HTTP
// origin that is a secure context, and in a worker of it, which
// tests/test_page_web_crypto_pairs.py runs in a Page that a Session opened and
// compares with what Chrome 157 gave for the same script, in
// tests/data/web_crypto_pair_cases.json. Its value is a promise of the record.
// The keys are those of Chromium's own tests and of RFC 6979, RFC 7748 and
// RFC 8032, and nobody's.

(async () => {
  // Runs in the page and, from its source, in a worker.
  const inEachGlobal = async () => {
    const out = {};
    const { subtle } = crypto;
    const hex = (buffer) => Array.from(new Uint8Array(buffer), (byte) => byte.toString(16).padStart(2, "0")).join("");
    const unhex = (string) => Uint8Array.from(string.match(/../g) ?? [], (byte) => parseInt(byte, 16));
    const bytes = (length, first = 0) => new Uint8Array(length).map((_, i) => first + i);
    const base64url = (string) => btoa(String.fromCharCode(...unhex(string)))
      .replaceAll("+", "-").replaceAll("/", "_").replaceAll("=", "");
    // JSON.stringify() of a publicExponent gives its indexes, in the order of the bytes.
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

    const FORMATS = ["raw", "raw-public", "raw-private", "raw-seed", "raw-secret", "spki", "pkcs8", "jwk"];
    const USAGES = ["encrypt", "decrypt", "sign", "verify", "deriveKey", "deriveBits", "wrapKey", "unwrapKey",
      "encapsulateKey", "decapsulateBits"];

    // The keys, each in the formats of its kind.
    const N = "a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ffedb162b4c0f283a12a88a394dff5" +
      "26ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280" +
      "e1386b6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137";
    const D = "33a5042a90b27d4f5451ca9bbbd0b44771a101af884340aef9885f2a4bbe92e894a724ac3c568c8f97853ad07c0266c8c6a3ca" +
      "0929f1e8f11231884429fc4d9ae55fee896a10ce707c3ed7e734e44727a39574501a532683109c2abacaba283c31b4bd2f53c3ee37e352" +
      "cee34f9e503bd80c0622ad79c6dcee883547c6a3b325";
    const P = "e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e86296b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9" +
      "b3cc34160b3b6dcd3eda8e6443";
    const Q = "b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa90479b6e48de8d67ed24f9f19d85ba275874f542cd20dc723e69" +
      "63364a1f9425452b269a6799fd";
    const DP = "28fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a556f36c4f6e19f554b34c077790427bbdd8dd3ede2448328f38" +
      "5d81b30e8e43b2fffa027861979";
    const DQ = "1a8b38f398fa712049898d7fb79ee0a77668791299cdfa09efc0e507acb21ed74301ef5bfd48be455eaeb6e1678255827580a" +
      "8e4e8e14151d1510a82a3f2e729";
    const QI = "27156aba4126d24a81f3a528cbfb27f56886f840a9f6e86e17a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb2" +
      "190acf832b847f13a3d24a79f4d";
    const rsaPublic = { kty: "RSA", n: base64url(N), e: "AQAB" };
    const rsaPrivate = { ...rsaPublic, d: base64url(D), p: base64url(P), q: base64url(Q), dp: base64url(DP),
      dq: base64url(DQ), qi: base64url(QI) };
    const X = "60fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb6";
    const Y = "7903fe1008b8bc99a41ae9e95628bc64f2f1b20c2d7e9f5177a3c294d4462299";
    const ecPublic = { kty: "EC", crv: "P-256", x: base64url(X), y: base64url(Y) };
    const ecPrivate = { ...ecPublic, d: base64url("c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721") };
    const okp = (crv, x, d) => ({ kty: "OKP", crv, x: base64url(x), ...(d && { d: base64url(d) }) });
    const ED = ["d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
      "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60"];
    const ALICE = ["8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a",
      "77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a"];
    const BOB = "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f";

    // Each algorithm with the keys it imports and what they are for.
    const IMPORTS = {
      "RSASSA-PKCS1-v1_5": { algorithm: { name: "RSASSA-PKCS1-v1_5", hash: "SHA-256" }, open: rsaPublic,
        secret: rsaPrivate, uses: [["verify"], ["sign"]] },
      "RSA-PSS": { algorithm: { name: "RSA-PSS", hash: "SHA-1" }, open: rsaPublic, secret: rsaPrivate,
        uses: [["verify"], ["sign"]] },
      "RSA-OAEP": { algorithm: { name: "RSA-OAEP", hash: "SHA-1" }, open: rsaPublic, secret: rsaPrivate,
        uses: [["encrypt", "wrapKey"], ["decrypt", "unwrapKey"]] },
      "ECDSA": { algorithm: { name: "ECDSA", namedCurve: "P-256" }, open: ecPublic, secret: ecPrivate,
        uses: [["verify"], ["sign"]] },
      "ECDH": { algorithm: { name: "ECDH", namedCurve: "P-256" }, open: ecPublic, secret: ecPrivate,
        uses: [[], ["deriveKey", "deriveBits"]] },
      "Ed25519": { algorithm: "Ed25519", open: okp("Ed25519", ED[0]), secret: okp("Ed25519", ...ED),
        uses: [["verify"], ["sign"]] },
      "X25519": { algorithm: "X25519", open: okp("X25519", ALICE[0]), secret: okp("X25519", ...ALICE),
        uses: [[], ["deriveKey", "deriveBits"]] },
    };
    const importOf = (name, which, changes = {}) => {
      const from = IMPORTS[name];
      return subtle.importKey(changes.format ?? "jwk", changes.data ?? { ...from[which], ...changes.jwk },
        changes.algorithm ?? from.algorithm, changes.extractable ?? true,
        changes.usages ?? from.uses[which === "open" ? 0 : 1]);
    };
    const keys = {};
    for (const name of Object.keys(IMPORTS)) {
      keys[name] = [await importOf(name, "open").catch(() => null), await importOf(name, "secret").catch(() => null)];
    }
    const data = new TextEncoder().encode("sample");

    // What a key shows, and how it goes out and comes in again in each format.
    out.keys = {};
    out.formats = {};
    for (const [name, pair] of Object.entries(keys)) {
      out.keys[name] = pair.map((key) => key && shown(key));
      out.formats[name] = {};
      for (const [which, key] of [["open", pair[0]], ["secret", pair[1]]]) {
        out.formats[name][which] = await each(Object.fromEntries(FORMATS.map((format) => [format, format])),
          async (format) => {
            const exported = await subtle.exportKey(format, key);
            const again = await importOf(name, which, { format, data: exported });
            return `${describe(exported)} ${shown(again)}`;
          });
      }
    }
    out.imports = {};
    for (const name of Object.keys(IMPORTS)) {
      out.imports[name] = await each(Object.fromEntries(FORMATS.map((format) => [format, format])), (format) =>
        importOf(name, "open", { format, data: format === "jwk" ? { kty: "oct" } : bytes(5) }));
    }

    // The public key of a key's exponent, which is a new array at each key and the same at each read.
    out.exponent = await outcome(async () => {
      const [key] = keys["RSA-PSS"];
      const { publicExponent } = key.algorithm;
      publicExponent[0] = 9;
      const clone = structuredClone(key);
      return [publicExponent === key.algorithm.publicExponent, publicExponent instanceof Uint8Array,
        Array.from(key.algorithm.publicExponent), Array.from(clone.algorithm.publicExponent),
        (await subtle.exportKey("jwk", key)).e, Object.keys(key.algorithm), Object.keys(keys.ECDSA[0].algorithm)];
    });

    // Each usage of each key.
    out.usages = {};
    for (const name of Object.keys(IMPORTS)) {
      out.usages[name] = {};
      for (const which of ["open", "secret"]) {
        const cases = { none: [], ...Object.fromEntries(USAGES.map((usage) => [usage, [usage]])) };
        out.usages[name][which] = await each(cases, (usages) => importOf(name, which, { usages }));
      }
    }

    // What signs the same each time, and what only verifies.
    const verifies = async (name, algorithm, signature) =>
      subtle.verify(algorithm, keys[name][0], signature, data);
    const pss = (saltLength) => ({ name: "RSA-PSS", saltLength });
    const ecdsa = { name: "ECDSA", hash: "SHA-256" };
    const known = unhex("efd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716" +
      "f7cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8");
    out.signatures = {
      "RSASSA-PKCS1-v1_5": await outcome(() => subtle.sign("RSASSA-PKCS1-v1_5", keys["RSASSA-PKCS1-v1_5"][1], data)),
      "RSA-PSS without a salt": await outcome(() => subtle.sign(pss(0), keys["RSA-PSS"][1], data)),
      "Ed25519": await outcome(() => subtle.sign("Ed25519", keys.Ed25519[1], data)),
      "RSA-PSS with a salt": await outcome(async () => {
        const [one, two] = [await subtle.sign(pss(20), keys["RSA-PSS"][1], data),
          await subtle.sign(pss(20), keys["RSA-PSS"][1], data)];
        return [hex(one) !== hex(two), one.byteLength, await verifies("RSA-PSS", pss(20), one),
          await verifies("RSA-PSS", pss(19), one)];
      }),
      "ECDSA": await outcome(async () => {
        const [one, two] = [await subtle.sign(ecdsa, keys.ECDSA[1], data),
          await subtle.sign(ecdsa, keys.ECDSA[1], data)];
        return [hex(one) !== hex(two), one.byteLength, await verifies("ECDSA", ecdsa, one)];
      }),
      "a known one of ECDSA": await outcome(() => verifies("ECDSA", ecdsa, known)),
      "it with another hash": await outcome(() => verifies("ECDSA", { ...ecdsa, hash: "SHA-1" }, known)),
      "it without its last byte": await outcome(() => verifies("ECDSA", ecdsa, known.slice(1))),
      "none at all": await each(Object.fromEntries(["RSASSA-PKCS1-v1_5", "Ed25519"].map((name) => [name, name])),
        (name) => verifies(name, name, bytes(0))),
      "a private key verifies": await outcome(() => subtle.verify(ecdsa, keys.ECDSA[1], known, data)),
      "a public key signs": await outcome(() => subtle.sign(ecdsa, keys.ECDSA[0], data)),
    };

    // The parameters that are not right.
    const tries = (cases, name, member) => each(cases, async (algorithm) => {
      const result = await subtle[member](algorithm, keys[name][1], data);
      return `${result.byteLength} bytes`;
    });
    out.parameters = {
      "RSA-PSS": await tries({ "no saltLength": "RSA-PSS", "null": pss(null), "negative": pss(-1),
        "the longest": pss(106), "longer": pss(107), "2 ** 31": pss(2 ** 31), "2 ** 32": pss(2 ** 32),
        "a string": pss("20"), "no number": pss("x") }, "RSA-PSS", "sign"),
      "ECDSA": await tries({ "no hash": "ECDSA", "an unknown hash": { ...ecdsa, hash: "MD5" },
        "a hash that is none": { ...ecdsa, hash: "ECDSA" }, "SHA-512": { ...ecdsa, hash: "SHA-512" } },
      "ECDSA", "sign"),
      "RSA-OAEP": await each({ "no label": "RSA-OAEP", "an empty one": { name: "RSA-OAEP", label: bytes(0) },
        "one": { name: "RSA-OAEP", label: bytes(3) }, "a string": { name: "RSA-OAEP", label: "x" },
        "null": { name: "RSA-OAEP", label: null } }, async (algorithm) => {
        const encrypted = await subtle.encrypt(algorithm, keys["RSA-OAEP"][0], data);
        return [encrypted.byteLength, hex(await subtle.decrypt(algorithm, keys["RSA-OAEP"][1], encrypted)),
          await outcome(() => subtle.decrypt({ name: "RSA-OAEP", label: bytes(1) }, keys["RSA-OAEP"][1], encrypted))];
      }),
      "the longest message of RSA-OAEP": await each({ "86": 86, "87": 87, "0": 0 }, async (length) =>
        (await subtle.encrypt("RSA-OAEP", keys["RSA-OAEP"][0], bytes(length))).byteLength),
      "no cipher text": await outcome(() => subtle.decrypt("RSA-OAEP", keys["RSA-OAEP"][1], bytes(0))),
    };

    // What two keys agree on.
    const bob = await subtle.importKey("raw", unhex(BOB), "X25519", true, []).catch(() => null);
    const p521 = { name: "ECDH", namedCurve: "P-521" };
    const large = await subtle.generateKey(p521, true, ["deriveBits", "deriveKey"]).catch(() => ({}));
    const lengths = { "256": 256, "0": 0, "8": 8, "12": 12, "253": 253, "257": 257, "264": 264, "null": null,
      "undefined": undefined, "a string": "16" };
    const ecdh = { name: "ECDH", public: keys.ECDH[0] };
    const x25519 = { name: "X25519", public: bob };
    out.derived = {
      "ECDH": await each(lengths, (length) => subtle.deriveBits(ecdh, keys.ECDH[1], length)),
      "X25519": await each(lengths, (length) => subtle.deriveBits(x25519, keys.X25519[1], length)),
      "without a length": [await outcome(() => subtle.deriveBits(ecdh, keys.ECDH[1])),
        await outcome(() => subtle.deriveBits(x25519, keys.X25519[1]))],
      "P-521": await each({ "528": 528, "529": 529, "null": null }, async (length) =>
        (await subtle.deriveBits({ ...p521, public: large.publicKey }, large.privateKey, length)).byteLength),
      "a point of a small order": await outcome(async () => subtle.deriveBits({ name: "X25519",
        public: await subtle.importKey("raw", new Uint8Array(32), "X25519", true, []) }, keys.X25519[1], 256)),
    };
    const targets = { "AES-GCM": { name: "AES-GCM", length: 128 }, "AES of 192 bits": { name: "AES-CBC", length: 192 },
      "HMAC": { name: "HMAC", hash: "SHA-256" }, "HMAC of 19 bits": { name: "HMAC", hash: "SHA-1", length: 19 },
      "HKDF": "HKDF", "ECDSA": { name: "ECDSA", namedCurve: "P-256" } };
    for (const [name, algorithm] of [["ECDH", ecdh], ["X25519", x25519]]) {
      out.derived[`keys of ${name}`] = await each(targets, async (target, to) => {
        const usages = to.startsWith("HMAC") ? ["sign"] : to === "HKDF" ? ["deriveBits"] : ["encrypt"];
        const key = await subtle.deriveKey(algorithm, keys[name][1], target, to !== "HKDF", usages);
        return `${shown(key)} ${to === "HKDF" ? "" : hex(await subtle.exportKey("raw-secret", key))}`;
      });
      out.derived[`publics of ${name}`] = await each({ "none": { name }, "a name": name, "null": { name, public: null },
        "a string": { name, public: "x" }, "a secret key": { name, public: keys[name][1] },
        "of ECDSA": { name, public: keys.ECDSA[0] }, "of RSA": { name, public: keys["RSA-PSS"][0] },
        "of Ed25519": { name, public: keys.Ed25519[0] }, "of P-521": { name, public: large.publicKey },
        "of the other": { name, public: keys[name === "ECDH" ? "X25519" : "ECDH"][0] } },
      (wrong) => subtle.deriveBits(wrong, keys[name][1], 128));
      out.derived[`${name} from a public key`] = await outcome(() => subtle.deriveBits(algorithm, keys[name][0], 128));
    }

    // JSON Web Keys.
    const alter = (jwk, member, text) => ({ [member]: text + jwk[member].slice(text.length) });
    const without = (...members) => Object.fromEntries(members.map((member) => [member, undefined]));
    const jwks = {
      "RSASSA-PKCS1-v1_5": {
        "all of it": [rsaPublic, { alg: "RS256", ext: true, key_ops: ["verify"], use: "sig" }],
        "another alg": [rsaPublic, { alg: "RS1" }],
        "another kty": [rsaPublic, { kty: "EC" }],
        "another use": [rsaPublic, { use: "enc" }],
        "other key_ops": [rsaPublic, { key_ops: ["sign"] }],
        "no n": [rsaPublic, without("n")],
        "an empty e": [rsaPublic, { e: "" }],
        "e with a leading zero": [rsaPublic, { e: "AAEAAQ" }],
        "an even e": [rsaPublic, { e: "AQAA" }],
        "e of 1": [rsaPublic, { e: "AQ" }],
        "n of 8 bits": [rsaPublic, { n: "_w" }],
        "no p": [rsaPrivate, without("p")],
        "only d": [rsaPrivate, without("p", "q", "dp", "dq", "qi")],
        "more primes": [rsaPrivate, { oth: [] }],
        "p and q changed": [rsaPrivate, { p: rsaPrivate.q, q: rsaPrivate.p }],
        "another d": [rsaPrivate, alter(rsaPrivate, "d", "AA")],
        "another qi": [rsaPrivate, alter(rsaPrivate, "qi", "JA")],
      },
      "ECDSA": {
        "all of it": [ecPublic, { alg: "ES256", ext: true, key_ops: ["verify"], use: "sig" }],
        "another alg": [ecPublic, { alg: "ES384" }],
        "another curve": [ecPublic, { crv: "P-384" }],
        "a curve that is none": [ecPublic, { crv: "secp256k1" }],
        "no y": [ecPublic, without("y")],
        "a short x": [ecPublic, { x: ecPublic.x.slice(0, -2) }],
        "no point of the curve": [ecPublic, { y: ecPublic.x }],
        "another d": [ecPrivate, alter(ecPrivate, "d", "AA")],
        "an empty d": [ecPrivate, { d: "" }],
      },
      "Ed25519": {
        "all of it": [IMPORTS.Ed25519.open, { alg: "Ed25519", ext: true, key_ops: ["verify"], use: "sig" }],
        "EdDSA": [IMPORTS.Ed25519.open, { alg: "EdDSA" }],
        "another alg": [IMPORTS.Ed25519.open, { alg: "ES256" }],
        "another curve": [IMPORTS.Ed25519.open, { crv: "X25519" }],
        "another kty": [IMPORTS.Ed25519.open, { kty: "EC" }],
        "no x": [IMPORTS.Ed25519.secret, without("x")],
        "a short x": [IMPORTS.Ed25519.open, { x: IMPORTS.Ed25519.open.x.slice(0, -2) }],
        "another d": [IMPORTS.Ed25519.secret, alter(IMPORTS.Ed25519.secret, "d", "AA")],
      },
      "X25519": {
        "an alg": [IMPORTS.X25519.open, { alg: "x" }],
        "another curve": [IMPORTS.X25519.open, { crv: "Ed25519" }],
        "another d": [IMPORTS.X25519.secret, alter(IMPORTS.X25519.secret, "d", "AAAA")],
        "use sig": [IMPORTS.X25519.open, { use: "sig" }],
      },
    };
    out.jwk = {};
    for (const [name, cases] of Object.entries(jwks)) {
      out.jwk[name] = await each(cases, ([jwk, changes]) => {
        const which = "d" in jwk ? "secret" : "open";
        return importOf(name, which, { data: { ...jwk, ...changes } });
      });
    }

    // Other faults of an import, and which comes first.
    const spki = await outcome(() => subtle.exportKey("spki", keys.ECDSA[0]));
    const from = (format, algorithm, data, usages = ["verify"]) =>
      subtle.importKey(format, data, algorithm, true, usages);
    const compressed = unhex(`03${X}`);
    out.faults = {
      "another curve's spki": await outcome(() => from("spki", { name: "ECDSA", namedCurve: "P-384" }, unhex(spki))),
      "another algorithm's spki": await outcome(() => from("spki", IMPORTS["RSA-PSS"].algorithm, unhex(spki))),
      "spki with a byte more": await outcome(() => from("spki", IMPORTS.ECDSA.algorithm, unhex(`${spki}00`))),
      "a compressed point": await outcome(() => from("raw", IMPORTS.ECDSA.algorithm, compressed)),
      "no curve": await outcome(() => from("raw", { name: "ECDSA" }, compressed)),
      "an unknown curve": await outcome(() => from("raw", { name: "ECDSA", namedCurve: "P-257" }, compressed)),
      "a curve in lower case": await outcome(() => from("raw", { name: "ECDSA", namedCurve: "p-256" }, compressed)),
      "no hash": await outcome(() => from("spki", { name: "RSA-PSS" }, bytes(1))),
      "ECDSA by its name": await outcome(() => from("raw", "ECDSA", compressed)),
      "usages and data": await outcome(() => from("raw", IMPORTS.ECDSA.algorithm, bytes(1), ["sign"])),
      "Ed25519 of 31 bytes": await outcome(() => from("raw", "Ed25519", bytes(31))),
      "X25519 of 33 bytes": await outcome(() => from("raw", "X25519", bytes(33), [])),
      "a hidden key": await outcome(async () =>
        subtle.exportKey("pkcs8", await importOf("ECDSA", "secret", { extractable: false }))),
      "a hidden key as spki": await outcome(async () =>
        subtle.exportKey("spki", await importOf("ECDSA", "secret", { extractable: false }))),
      "another algorithm's key": await outcome(() => subtle.sign(ecdsa, keys.Ed25519[1], data)),
    };

    // Pairs that Chrome draws: what they are, not their bytes.
    const rsa = (changes) => ({ name: "RSASSA-PKCS1-v1_5", hash: "SHA-256", modulusLength: 1024,
      publicExponent: Uint8Array.of(1, 0, 1), ...changes });
    const exponent = (...publicExponent) => [rsa({ publicExponent: Uint8Array.from(publicExponent) }), ["sign"]];
    const generate = {
      "RSASSA-PKCS1-v1_5": [rsa(), ["sign", "verify"]],
      "RSA-PSS": [rsa({ name: "rsa-pss", hash: "SHA-384" }), ["verify", "sign"]],
      "RSA-OAEP": [rsa({ name: "RSA-OAEP" }), ["encrypt", "decrypt", "wrapKey", "unwrapKey"]],
      "ECDSA": [{ name: "ECDSA", namedCurve: "P-384" }, ["sign", "verify"]],
      "ECDH": [{ name: "ECDH", namedCurve: "P-521" }, ["deriveBits", "deriveKey"]],
      "Ed25519": ["Ed25519", ["sign", "verify"]],
      "X25519": ["X25519", ["deriveKey", "deriveBits"]],
      "only to sign": [{ name: "ECDSA", namedCurve: "P-256" }, ["sign"]],
      "only to verify": [{ name: "ECDSA", namedCurve: "P-256" }, ["verify"]],
      "for nothing": ["Ed25519", []],
      "for another usage": ["Ed25519", ["encrypt"]],
      "an RSA one only to verify": [rsa(), ["verify"]],
      "an RSA one for another usage": [rsa(), ["encrypt"]],
      "no curve": [{ name: "ECDH" }, ["deriveBits"]],
      "an unknown curve": [{ name: "ECDH", namedCurve: "K-256" }, ["deriveBits"]],
      "no modulusLength": [{ ...rsa(), modulusLength: undefined }, ["sign"]],
      "a modulus of 0 bits": [rsa({ modulusLength: 0 }), ["sign"]],
      "a modulus of 248 bits": [rsa({ modulusLength: 248 }), ["sign"]],
      "a modulus of 1023 bits": [rsa({ modulusLength: 1023 }), ["sign"]],
      "a modulus of 8200 bits": [rsa({ modulusLength: 8200 }), ["sign"]],
      "a modulus of 2 ** 32 bits": [rsa({ modulusLength: 2 ** 32 }), ["sign"]],
      "no publicExponent": [rsa({ publicExponent: undefined }), ["sign"]],
      "a publicExponent that is a list": [rsa({ publicExponent: [1, 0, 1] }), ["sign"]],
      "a publicExponent of 16 bits each": [rsa({ publicExponent: Uint16Array.of(1, 0, 1) }), ["sign"]],
      "the exponent 3": exponent(3),
      "the exponent 65537 after zeros": exponent(0, 0, 0, 0, 0, 1, 0, 1),
      "the exponent 17": exponent(17),
      "the exponent 0": exponent(0),
      "the exponent 1": exponent(1),
      "an empty exponent": exponent(),
      "an exponent of 9 bytes": exponent(1, 1, 1, 1, 1, 1, 1, 1, 1),
      "no hash": [rsa({ hash: undefined }), ["sign"]],
      "a length before an exponent": [rsa({ modulusLength: 0, publicExponent: Uint8Array.of(0) }), ["sign"]],
      "usages before a length": [rsa({ modulusLength: 0 }), []],
    };
    const pairShown = (pair) => `${Object.keys(pair)} ${Object.getPrototypeOf(pair) === Object.prototype} ` +
      `${shown(pair.publicKey)} ${shown(pair.privateKey)}`;
    out.generated = await each(generate, async ([algorithm, usages]) => {
      const pair = await subtle.generateKey(algorithm, false, usages);
      return `${pairShown(pair)} ${JSON.stringify(Object.getOwnPropertyDescriptor(pair, "publicKey"))}`;
    });

    // Wrapped keys.
    const gcm = { name: "AES-GCM", iv: bytes(12) };
    const wrapper = await subtle.importKey("raw", bytes(16), gcm, true, ["wrapKey", "unwrapKey", "encrypt"]);
    out.wrapped = {
      "pairs with AES-GCM": await each(Object.fromEntries(Object.keys(IMPORTS).map((name) => [name, name])),
        async (name) => {
          const [, secret] = keys[name];
          const results = [];
          for (const format of ["pkcs8", "jwk"]) {
            const wrapped = await subtle.wrapKey(format, secret, wrapper, gcm);
            results.push(wrapped.byteLength, shown(await subtle.unwrapKey(format, wrapped, wrapper, gcm,
              IMPORTS[name].algorithm, false, secret.usages)));
          }
          return results;
        }),
      "a raw key with RSA-OAEP": await outcome(async () => {
        const wrapped = await subtle.wrapKey("raw", wrapper, keys["RSA-OAEP"][0], "RSA-OAEP");
        const again = await subtle.unwrapKey("raw", wrapped, keys["RSA-OAEP"][1], "RSA-OAEP", "AES-GCM", true,
          ["encrypt"]);
        return `${wrapped.byteLength} ${hex(await subtle.exportKey("raw", again))}`;
      }),
      "a key too long for RSA-OAEP": await outcome(() =>
        subtle.wrapKey("pkcs8", keys.ECDSA[1], keys["RSA-OAEP"][0], "RSA-OAEP")),
      "bytes that are none of RSA-OAEP's": await outcome(() =>
        subtle.unwrapKey("raw", bytes(128), keys["RSA-OAEP"][1], "RSA-OAEP", "AES-GCM", true, ["encrypt"])),
    };

    // What has its result before the call returns, and what the thread of PBKDF2 computes: an RSA pair is the only one.
    const password = await subtle.importKey("raw", bytes(8), "PBKDF2", false, ["deriveBits"]);
    const log = [];
    const all = [];
    const track = (name, promise) => all.push(promise.then(() => log.push(name), () => log.push(`${name} fails`)));
    track("an RSA pair", subtle.generateKey(rsa(), true, ["sign"]));
    track("PBKDF2", subtle.deriveBits({ name: "PBKDF2", hash: "SHA-1", salt: bytes(8), iterations: 1 }, password, 8));
    track("an RSA pair of no bits", subtle.generateKey(rsa({ modulusLength: 0 }), true, ["sign"]));
    track("an RSA pair for nothing", subtle.generateKey(rsa(), true, []));
    track("an RSA pair of no exponent", subtle.generateKey(rsa({ publicExponent: undefined }), true, ["sign"]));
    track("an EC pair", subtle.generateKey({ name: "ECDSA", namedCurve: "P-256" }, true, ["sign"]));
    track("an Ed25519 pair", subtle.generateKey("Ed25519", true, ["sign"]));
    track("an RSA signature", subtle.sign("RSASSA-PKCS1-v1_5", keys["RSASSA-PKCS1-v1_5"][1], data));
    track("an import", importOf("RSA-PSS", "secret"));
    track("a microtask", Promise.resolve());
    log.push("the end of the script");
    await Promise.all(all);
    out.settling = log;

    // The clones of each key.
    out.clones = {};
    for (const [name, pair] of Object.entries(keys)) {
      out.clones[name] = await outcome(async () => {
        const clones = structuredClone(pair);
        const same = [];
        for (const [i, format] of [[0, "spki"], [1, "pkcs8"]]) {
          same.push(clones[i] !== pair[i], shown(clones[i]) === shown(pair[i]),
            hex(await subtle.exportKey(format, clones[i])) === hex(await subtle.exportKey(format, pair[i])));
        }
        return same;
      });
    }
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
  const rsa = { name: "RSA-PSS", hash: "SHA-1", modulusLength: 1024, publicExponent: new Uint8Array([1, 0, 1]) };
  const realms = async (from, receiver, algorithm) => {
    const promise = from.generateKey.call(receiver, algorithm, true, ["sign"]);
    const pair = await promise;
    return [promise, pair, pair.publicKey, pair.privateKey, pair.privateKey.algorithm,
      pair.privateKey.algorithm.publicExponent].map(realm);
  };
  const own = SubtleCrypto.prototype;
  record.realms = {
    "the frame's own": [await realms(subtle, subtle, rsa), await realms(subtle, subtle, "Ed25519")],
    "the page's function on the frame's": [await realms(own, subtle, rsa), await realms(own, subtle, "Ed25519")],
    "the frame's function on the page's": [await realms(subtle, crypto.subtle, rsa),
      await realms(subtle, crypto.subtle, "Ed25519")],
  };

  // A frame that goes while its pair is drawn.
  const settles = (promise) => Promise.race([
    promise.then(() => "gives a pair", (e) => `${e.name}: ${e.message}`),
    new Promise((resolve) => setTimeout(resolve, 1000, "is pending")),
  ]);
  const running = subtle.generateKey(rsa, true, ["sign"]);
  frame.remove();
  record.gone = await settles(running);
  return record;
})()
