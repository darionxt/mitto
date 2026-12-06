// What a page reaches of the Location of a window of another origin: the members that Web IDL's [CrossOrigin] lets it
// reach, `href`'s setter and replace(), the SecurityError for every other property, the functions it gets for them,
// the Location's keys and descriptors, what the page's own Location members do to it, and the navigations that it
// starts, also of a Location kept while its window navigates or after its frame has gone. The page is at
// /app/page?PORT, as for tests/frames_cross_origin_cases.js, and /echo?QUERY answers with QUERY, decoded.
// The value is a promise for a record of sections, which tests/data/frames_cross_origin_cases.json holds as Chrome gave
// it under `location`, with the page's origin as ORIGIN, the other site's as OTHER and the other origin of its site as
// SAME_SITE.
(async () => {
  const OTHER = `http://localhost:${location.port}`;
  const SAME_SITE = `http://127.0.0.1:${location.search.slice(1)}`;
  const settle = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
  // Waits for what a case expects, at most `limit` milliseconds.
  const until = async (done, limit = 15000) => {
    for (const end = performance.now() + limit; !done() && performance.now() < end;) await settle(10);
  };
  const origins = [[OTHER, 'OTHER'], [SAME_SITE, 'SAME_SITE'], [location.origin, 'ORIGIN']]
    .sort(([a], [b]) => b.length - a.length);
  const plain = (text) => origins.reduce((result, [origin, name]) => result.replaceAll(origin, name), String(text));
  const show = (value) => {
    if (value === undefined) return 'undefined';
    if (value === null || ['boolean', 'number'].includes(typeof value)) return value;
    if (typeof value === 'string') return plain(value);
    if (typeof value === 'symbol') return String(value);
    if (typeof value === 'function') return `function ${value.name}/${value.length}`;
    return 'object';
  };
  const failure = (error) => {
    const kind = error instanceof DOMException ? 'DOMException' : error instanceof Error ? error.constructor.name
      : 'foreign';
    return `threw ${kind} ${error.name} ${error.code ?? ''}: ${plain(error.message)}`;
  };
  const attempt = (run) => {
    try {
      return show(run());
    } catch (error) {
      return failure(error);
    }
  };
  const record = {};
  const section = async (name, run) => {
    try {
      record[name] = await run();
    } catch (error) {
      record[name] = `threw ${error.name}: ${plain(error.message)}`;
    }
  };
  const add = async (configure) => {
    const element = document.createElement('iframe');
    configure(element);
    document.body.appendChild(element);
    await loaded(element);
    return element;
  };
  const DATA = `data:text/html,<iframe name="inner"></iframe><script src="${location.origin}/child.js"></script>`;
  const KINDS = {
    site: (element) => { element.src = `${OTHER}/child`; },
    origin: (element) => { element.src = `${SAME_SITE}/child`; },
    sandboxed: (element) => { element.src = '/child'; element.sandbox = 'allow-scripts'; },
    data: (element) => { element.src = DATA; },
  };
  // A document that tells its parent its URL, without the query that holds the document.
  const ARRIVED = encodeURIComponent(
    "<!doctype html><title>at</title><script>parent.postMessage(['at', location.href.replace(location.search, '')], '*');"
    + '</script>');
  const target = (origin, name) => `${origin}/echo?${ARRIVED}#${name}`;
  const descriptor = (object, key) => Object.getOwnPropertyDescriptor(object, key);
  const own = (key) => descriptor(location, key);

  const READS = {
    href: (l) => l.href,
    host: (l) => l.host,
    origin: (l) => l.origin,
    hash: (l) => l.hash,
    ancestorOrigins: (l) => l.ancestorOrigins,
    replace: (l) => l.replace,
    assign: (l) => l.assign,
    reload: (l) => l.reload,
    toString: (l) => l.toString,
    valueOf: (l) => l.valueOf,
    then: (l) => l.then,
    '@@toStringTag': (l) => l[Symbol.toStringTag],
    '@@hasInstance': (l) => l[Symbol.hasInstance],
    '@@isConcatSpreadable': (l) => l[Symbol.isConcatSpreadable],
    '@@toPrimitive': (l) => l[Symbol.toPrimitive],
    ['__proto__']: (l) => l.__proto__,
    constructor: (l) => l.constructor,
    0: (l) => l[0],
  };
  const DESCRIBED = [
    'href', 'replace', 'then', Symbol.toStringTag, Symbol.hasInstance, Symbol.isConcatSpreadable, 'assign', 'host',
    'toString', 'valueOf', 0,
  ];
  const describe = (l, key) => {
    const found = descriptor(l, key);
    return found ? JSON.stringify(Object.fromEntries(Object.entries(found).map(([k, v]) => [k, show(v)]))) : 'none';
  };
  const OBJECT = {
    getPrototypeOf: (l) => Object.getPrototypeOf(l),
    isExtensible: (l) => Object.isExtensible(l),
    ownKeys: (l) => Reflect.ownKeys(l).map(String).join(','),
    getOwnPropertyNames: (l) => Object.getOwnPropertyNames(l).join(','),
    keys: (l) => Object.keys(l).join(','),
    'for in': (l) => {
      const seen = [];
      for (const key in l) seen.push(key);
      return seen.join(',');
    },
    'toString.call': (l) => Object.prototype.toString.call(l),
    String: (l) => String(l),
    concatenated: (l) => 'at ' + l,
    JSON: (l) => JSON.stringify(l),
    'instanceof Location': (l) => l instanceof Location,
    'instanceof Object': (l) => l instanceof Object,
    'in href': (l) => 'href' in l,
    'in replace': (l) => 'replace' in l,
    'in assign': (l) => 'assign' in l,
    'in then': (l) => 'then' in l,
    'hasOwn href': (l) => Object.hasOwn(l, 'href'),
    'hasOwn assign': (l) => Object.hasOwn(l, 'assign'),
  };
  const WRITES = {
    'host =': (l) => { l.host = 'x'; },
    'foo =': (l) => { l.foo = 1; },
    'replace =': (l) => { l.replace = 1; },
    'then =': (l) => { l.then = 1; },
    'delete foo': (l) => delete l.foo,
    'delete href': (l) => delete l.href,
    'delete replace': (l) => delete l.replace,
    'define foo': (l) => Reflect.defineProperty(l, 'foo', {value: 1}),
    'define href': (l) => Reflect.defineProperty(l, 'href', {value: 1}),
    'setPrototypeOf null': (l) => Reflect.setPrototypeOf(l, null),
    'setPrototypeOf {}': (l) => Reflect.setPrototypeOf(l, {}),
    'Object.setPrototypeOf null': (l) => Object.setPrototypeOf(l, null) === l,
    'Object.setPrototypeOf {}': (l) => Object.setPrototypeOf(l, {}) === l,
    '__proto__ = {}': (l) => { l.__proto__ = {}; },
    preventExtensions: (l) => Reflect.preventExtensions(l),
    'Object.preventExtensions': (l) => Object.preventExtensions(l) === l,
  };
  const FUNCTIONS = {
    'same location': (l, w) => w.location === l,
    'same replace': (l) => l.replace === l.replace,
    'same href setter': (l) => descriptor(l, 'href').set === descriptor(l, 'href').set,
    'same location getter': (l, w) => descriptor(w, 'location').get === descriptor(w, 'location').get,
    "page's replace": (l) => l.replace === location.replace,
    "page's href setter": (l) => descriptor(l, 'href').set === own('href').set,
    "of the page's realm": (l) => Object.getPrototypeOf(l.replace) === Function.prototype,
    "href setter of the page's realm": (l) => Object.getPrototypeOf(descriptor(l, 'href').set) === Function.prototype,
    'href setter': (l) => descriptor(l, 'href').set,
    'href getter': (l) => descriptor(l, 'href').get,
    'source': (l) => Function.prototype.toString.call(l.replace),
    'replace on an object': (l) => l.replace.call({}, '#x'),
    'href setter on an object': (l) => descriptor(l, 'href').set.call({}, '#x'),
    'replace with no argument': (l) => l.replace(),
    "page's location getter on it": (l, w) => descriptor(window, 'location').get.call(w) === l,
    "page's href getter on it": (l) => own('href').get.call(l),
    "page's assign on it": (l) => location.assign.call(l, '#x'),
    "page's toString on it": (l) => location.toString.call(l),
    "page's host setter on it": (l) => Location.prototype.hasOwnProperty('host')
      ? descriptor(Location.prototype, 'host').set.call(l, 'x') : own('host').set.call(l, 'x'),
  };
  const run = (l, w, probes) =>
    Object.fromEntries(Object.entries(probes).map(([name, probe]) => [name, attempt(() => probe(l, w))]));

  for (const [kind, configure] of Object.entries(KINDS)) {
    const element = await add(configure);
    const w = element.contentWindow;
    const l = w.location;
    await section(`${kind} reads`, () => run(l, w, READS));
    await section(`${kind} descriptors`, () => Object.fromEntries(DESCRIBED.map((key) => [String(key), attempt(() => describe(l, key))])));
    await section(`${kind} object`, () => run(l, w, OBJECT));
    await section(`${kind} writes`, () => run(l, w, WRITES));
    await section(`${kind} functions`, () => run(l, w, FUNCTIONS));
    element.remove();
    // What the page reaches of the Location, and of the window's, once its frame has gone.
    await section(`${kind} removed`, () => run(l, w, {
      location: (l, w) => w.location,
      'same location': (l, w) => w.location === l,
      href: READS.href,
      replace: READS.replace,
      ownKeys: OBJECT.ownKeys,
      getPrototypeOf: OBJECT.getPrototypeOf,
      'replace it': (l) => l.replace(target(OTHER, 'removed')),
      'href =': (l) => { l.href = target(OTHER, 'removed'); },
    }));
  }

  // Navigations of a frame of each kind that the page starts through its Location, each in a frame of its own: where
  // the frame arrives, or that it does not, and what the step gave.
  const NAVIGATIONS = {
    'location =': (w, name) => { w.location = target(OTHER, name); },
    'href =': (w, name) => { w.location.href = target(OTHER, name); },
    replace: (w, name) => w.location.replace(target(OTHER, name)),
    'same origin href =': (w, name) => { w.location.href = target(location.origin, name); },
    'relative href =': (w, name) => { w.location.href = target('', name); },
    'kept href setter': (w, name) => descriptor(w.location, 'href').set.call(w.location, target(OTHER, name)),
    'kept location setter': (w, name) => descriptor(w, 'location').set.call(w, target(OTHER, name)),
    "page's href setter on it": (w, name) => own('href').set.call(w.location, target(OTHER, name)),
    "page's replace on it": (w, name) => location.replace.call(w.location, target(OTHER, name)),
    "page's location setter on it": (w, name) => descriptor(window, 'location').set.call(w, target(OTHER, name)),
    'href = on an object of it': (w, name) => { Object.create(w.location).href = target(OTHER, name); },
    'invalid href =': (w) => { w.location.href = 'http://[x'; },
    'invalid replace': (w) => w.location.replace('http://[x'),
    'javascript: href =': (w) => { w.location.href = "javascript:parent.postMessage(['ran'], '*')"; },
    'javascript: location =': (w) => { w.location = "javascript:parent.postMessage(['ran'], '*')"; },
    'javascript: replace': (w) => w.location.replace("javascript:parent.postMessage(['ran'], '*')"),
  };
  for (const [kind, configure] of Object.entries(KINDS)) {
    await section(`${kind} navigates`, async () => {
      const results = {};
      for (const [name, navigate] of Object.entries(NAVIGATIONS)) {
        const element = await add(configure);
        const w = element.contentWindow;
        const arrived = [];
        const listener = (event) => {
          if (event.source === w && Array.isArray(event.data)) arrived.push(plain(event.data.join(' ')));
        };
        addEventListener('message', listener);
        const step = attempt(() => navigate(w, name));
        // A navigation that does not happen gives no message: a javascript: URL's runs at once, if at all.
        await until(() => arrived.length > 0, step.startsWith('threw') ? 300 : name.includes('javascript') ? 1000
          : name.startsWith('invalid') ? 1000 : 15000);
        await settle(50);
        removeEventListener('message', listener);
        results[name] = {step, arrived};
        element.remove();
      }
      return results;
    });
  }

  // A Location kept while its frame navigates from the page's origin to another site and back.
  await section('kept across navigations', async () => {
    const results = {};
    const element = await add((element) => { element.src = '/child'; });
    const w = element.contentWindow;
    const kept = w.location;
    results['same origin href'] = attempt(() => kept.href);
    element.src = `${OTHER}/child`;
    await loaded(element);
    results['same location'] = attempt(() => w.location === kept);
    results['kept href'] = attempt(() => kept.href);
    results['kept replace'] = attempt(() => kept.replace);
    results['kept ownKeys'] = attempt(() => Reflect.ownKeys(kept).map(String).join(','));
    results['other href'] = attempt(() => w.location.href);
    const other = w.location;
    element.src = '/child';
    await loaded(element);
    results['back same location'] = attempt(() => w.location === kept);
    results['back other location'] = attempt(() => w.location === other);
    results['back href'] = attempt(() => w.location.href);
    results['kept href back'] = attempt(() => kept.href);
    results['other href back'] = attempt(() => other.href);
    element.remove();
    return results;
  });

  return record;
})()
