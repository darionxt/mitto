// What a page reaches of the windows of its frames of other origins: the members that Web IDL's [CrossOrigin] lets it
// read, the SecurityError for every other property, the functions it gets for those members, the keys and descriptors
// of such a window, its indexed and named children, and what a frame of another origin reaches of its parent. The page
// is at /app/page?PORT, where PORT is a second server's, of another origin but the same site; a frame of /child has
// tests/frames_cross_origin_child.js, with a child frame named `inner`, and one of /named has child frames named
// `location`, `close`, `then` and `document`, in that order.
// The value is a promise for a record of sections, which tests/data/frames_cross_origin_cases.json holds as Chrome gave
// it, with the page's origin as ORIGIN, the other site's as OTHER and the other origin of its site as SAME_SITE.
(async () => {
  const OTHER = `http://localhost:${location.port}`;
  const SAME_SITE = `http://127.0.0.1:${location.search.slice(1)}`;
  const settle = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
  // Waits for what a case expects, long enough for a slow machine.
  const until = async (done) => {
    for (const end = performance.now() + 15000; !done() && performance.now() < end;) await settle(10);
  };
  const origins = [[OTHER, 'OTHER'], [SAME_SITE, 'SAME_SITE'], [location.origin, 'ORIGIN']]
    .sort(([a], [b]) => b.length - a.length);
  const plain = (text) => origins.reduce((result, [origin, name]) => result.replaceAll(origin, name), String(text));
  const plainAll = (value) => typeof value === 'string' ? plain(value) : Array.isArray(value) ? value.map(plainAll)
    : value && typeof value === 'object' ? Object.fromEntries(Object.entries(value).map(([k, v]) => [k, plainAll(v)]))
    : value;
  // The windows a case knows by name, which show() names.
  const windows = new Map([[window, 'page']]);
  const show = (value) => {
    if (value === undefined) return 'undefined';
    if (value === null || ['boolean', 'number'].includes(typeof value)) return value;
    if (typeof value === 'string') return plain(value);
    if (typeof value === 'symbol') return String(value);
    if (windows.has(value)) return windows.get(value);
    if (typeof value === 'function') return `function ${value.name}/${value.length}`;
    return 'object';
  };
  // An error's kind, `foreign` for one of another realm than the page's, its name, code and message.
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

  const READS = {
    document: (w) => w.document,
    name: (w) => w.name,
    origin: (w) => w.origin,
    localStorage: (w) => w.localStorage,
    alert: (w) => w.alert,
    location: (w) => w.location,
    'location.href': (w) => w.location.href,
    window: (w) => w.window,
    self: (w) => w.self,
    frames: (w) => w.frames,
    closed: (w) => w.closed,
    length: (w) => w.length,
    top: (w) => w.top,
    parent: (w) => w.parent,
    opener: (w) => w.opener,
    postMessage: (w) => w.postMessage,
    close: (w) => w.close,
    focus: (w) => w.focus,
    blur: (w) => w.blur,
    then: (w) => w.then,
    '@@toStringTag': (w) => w[Symbol.toStringTag],
    '@@hasInstance': (w) => w[Symbol.hasInstance],
    '@@isConcatSpreadable': (w) => w[Symbol.isConcatSpreadable],
    '@@iterator': (w) => w[Symbol.iterator],
    '@@toPrimitive': (w) => w[Symbol.toPrimitive],
    toString: (w) => w.toString,
    ['__proto__']: (w) => w.__proto__,
    constructor: (w) => w.constructor,
    0: (w) => w[0],
    1: (w) => w[1],
    '-1': (w) => w[-1],
    4294967295: (w) => w[4294967295],
    inner: (w) => w.inner,
    'inner is 0': (w) => w.inner === w[0],
    "inner's parent": (w) => w[0].parent,
  };
  const WRITES = {
    'name =': (w) => { w.name = 'x'; },
    'foo =': (w) => { w.foo = 1; },
    'closed =': (w) => { w.closed = 1; },
    'opener =': (w) => { w.opener = null; },
    'postMessage =': (w) => { w.postMessage = 1; },
    'then =': (w) => { w.then = 1; },
    '0 =': (w) => { w[0] = 1; },
    'delete foo': (w) => delete w.foo,
    'delete postMessage': (w) => delete w.postMessage,
    'delete then': (w) => delete w.then,
    'delete 0': (w) => delete w[0],
    'define foo': (w) => Object.defineProperty(w, 'foo', {value: 1}) === w,
    'Reflect.define foo': (w) => Reflect.defineProperty(w, 'foo', {value: 1}),
    'define postMessage': (w) => Reflect.defineProperty(w, 'postMessage', {value: 1}),
    'define 0': (w) => Reflect.defineProperty(w, 0, {value: 1}),
    'setPrototypeOf null': (w) => Reflect.setPrototypeOf(w, null),
    'setPrototypeOf {}': (w) => Reflect.setPrototypeOf(w, {}),
    'Object.setPrototypeOf {}': (w) => Object.setPrototypeOf(w, {}) === w,
    '__proto__ =': (w) => { w.__proto__ = {}; },
    preventExtensions: (w) => Reflect.preventExtensions(w),
    'Object.preventExtensions': (w) => Object.preventExtensions(w) === w,
  };
  const describe = (w, key) => {
    const found = Object.getOwnPropertyDescriptor(w, key);
    return found ? JSON.stringify(Object.fromEntries(Object.entries(found).map(([k, v]) => [k, show(v)]))) : 'none';
  };
  const DESCRIBED = [
    'window', 'self', 'location', 'closed', 'frames', 'length', 'top', 'opener', 'parent', 'close', 'focus', 'blur',
    'postMessage', 'then', Symbol.toStringTag, Symbol.hasInstance, Symbol.isConcatSpreadable, Symbol.iterator, 'document',
    'name', 0, 1, 'inner',
  ];
  const OBJECT = {
    getPrototypeOf: (w) => Object.getPrototypeOf(w),
    isExtensible: (w) => Object.isExtensible(w),
    ownKeys: (w) => Reflect.ownKeys(w).map(String).join(','),
    getOwnPropertyNames: (w) => Object.getOwnPropertyNames(w).join(','),
    keys: (w) => Object.keys(w).join(','),
    'for in': (w) => {
      const seen = [];
      for (const key in w) seen.push(key);
      return seen.join(',');
    },
    spread: (w) => Object.keys({...w}).join(','),
    'toString.call': (w) => Object.prototype.toString.call(w),
    String: (w) => String(w),
    JSON: (w) => JSON.stringify(w),
    'instanceof Window': (w) => w instanceof Window,
    'instanceof Object': (w) => w instanceof Object,
    'in postMessage': (w) => 'postMessage' in w,
    'in document': (w) => 'document' in w,
    'in then': (w) => 'then' in w,
    'in 0': (w) => 0 in w,
    'in 1': (w) => 1 in w,
    'in inner': (w) => 'inner' in w,
    'hasOwn document': (w) => Object.hasOwn(w, 'document'),
    'hasOwn postMessage': (w) => Object.hasOwn(w, 'postMessage'),
  };
  const getter = (w, key) => Object.getOwnPropertyDescriptor(w, key).get;
  const FUNCTIONS = {
    'same postMessage': (w) => w.postMessage === w.postMessage,
    'same focus': (w) => w.focus === w.focus,
    'same getter': (w) => getter(w, 'parent') === getter(w, 'parent'),
    "page's postMessage": (w) => w.postMessage === window.postMessage,
    "page's getter": (w) => getter(w, 'parent') === getter(window, 'parent'),
    "of the page's realm": (w) => Object.getPrototypeOf(w.postMessage) === Function.prototype,
    "getter of the page's realm": (w) => Object.getPrototypeOf(getter(w, 'closed')) === Function.prototype,
    'getter': (w) => getter(w, 'parent'),
    'location setter': (w) => Object.getOwnPropertyDescriptor(w, 'location').set,
    'source': (w) => Function.prototype.toString.call(w.postMessage),
    'getter on it': (w) => getter(w, 'closed').call(w),
    'getter on the page': (w) => getter(w, 'closed').call(window),
    'getter on an object': (w) => getter(w, 'closed').call({}),
    'postMessage on an object': (w) => w.postMessage.call({}, 'x', '*'),
    "page's closed getter on it": (w) => getter(window, 'closed').call(w),
    "page's length getter on it": (w) => getter(window, 'length').call(w),
    "page's document getter on it": (w) => getter(window, 'document').call(w),
    "page's name getter on it": (w) => getter(window, 'name').call(w),
    "page's name setter on it": (w) => Object.getOwnPropertyDescriptor(window, 'name').set.call(w, 'x'),
    "page's addEventListener on it": (w) => EventTarget.prototype.addEventListener.call(w, 'x', () => {}),
    "page's setTimeout on it": (w) => typeof setTimeout.call(w, () => {}, 0),
  };
  const run = (w, probes) => Object.fromEntries(Object.entries(probes).map(([name, probe]) => [name, attempt(() => probe(w))]));

  await section('page', () => ({originAgentCluster: window.originAgentCluster, ...run(window, {length: (w) => w.length})}));

  // A frame of the page's own origin, whose window the page reaches as its own.
  await section('same origin', async () => {
    const element = await add((element) => { element.src = '/child'; });
    windows.set(element.contentWindow, 'frame');
    const results = run(element.contentWindow, READS);
    element.remove();
    return results;
  });

  // Frames of other origins: another site, another origin of the page's site, a sandboxed frame of the page's own URL
  // and a data: URL, whose origins are opaque.
  for (const [kind, configure] of Object.entries(KINDS)) {
    const element = await add(configure);
    const w = element.contentWindow;
    windows.set(w, 'frame');
    await section(`${kind} reads`, () => run(w, READS));
    await section(`${kind} writes`, () => run(w, WRITES));
    await section(`${kind} descriptors`, () => Object.fromEntries(DESCRIBED.map((key) => [String(key), attempt(() => describe(w, key))])));
    await section(`${kind} object`, () => run(w, OBJECT));
    await section(`${kind} functions`, () => run(w, FUNCTIONS));
    // What the frame reaches of the page, and whether its call of the page's postMessage() reaches it.
    await section(`${kind} of its parent`, async () => {
      const events = [];
      const listener = (event) => { if (event.source === w) events.push(event.data); };
      addEventListener('message', listener);
      postMessage.call(w, 'probe', '*');
      await until(() => events.some((data) => typeof data === 'object'));
      await settle(50);
      removeEventListener('message', listener);
      return plainAll(events);
    });
    // Messages the page posts with the frame's own postMessage(), which the frame answers.
    await section(`${kind} answers`, async () => {
      const events = [];
      const listener = (event) => { if (event.source === w) events.push([plainAll(event.data), plain(event.origin)]); };
      addEventListener('message', listener);
      const sent = attempt(() => w.postMessage('echo', '*'));
      await until(() => events.length > 0);
      await settle(50);
      removeEventListener('message', listener);
      return {sent, events};
    });
    element.remove();
    windows.delete(w);
    // What the page reaches of the window once its frame has gone.
    await section(`${kind} removed`, () => {
      windows.set(w, 'frame');
      const results = run(w, {
        closed: READS.closed, length: READS.length, top: READS.top, parent: READS.parent, window: READS.window,
        document: READS.document, postMessage: READS.postMessage, then: READS.then, 0: READS[0],
        ownKeys: OBJECT.ownKeys, 'name =': WRITES['name ='], 'postMessage to it': (w) => w.postMessage('x', '*'),
      });
      windows.delete(w);
      return results;
    });
  }

  // A frame of another site whose children are named as properties of a window: a [CrossOrigin] member stands before a
  // child of its name, and a child before the fallback's `then` and in place of a property that the page may not reach.
  await section('named children', async () => {
    const element = await add((element) => { element.src = `${OTHER}/named`; });
    const w = element.contentWindow;
    windows.set(w, 'frame');
    const children = Array.from({length: w.length}, (_, index) => w[index]);
    children.forEach((child, index) => windows.set(child, `child ${index}`));
    const results = {length: children.length};
    for (const key of ['location', 'close', 'then', 'document']) {
      results[key] = attempt(() => w[key]);
      results[`${key} descriptor`] = attempt(() => describe(w, key));
    }
    children.forEach((child) => windows.delete(child));
    element.remove();
    windows.delete(w);
    return results;
  });

  // A function kept from a removed frame of the page's origin, which reads each kind of frame's document: Blink's
  // "restricted" frame, whose window has lost its frame, for a window in its process.
  await section('detached caller', async () => {
    const holder = await add((element) => { element.src = '/blank'; });
    const read = holder.contentWindow.Function('w', 'return w.document;');
    const elements = {};
    for (const [kind, configure] of Object.entries(KINDS)) elements[kind] = await add(configure);
    holder.remove();
    const results = {};
    for (const [kind, element] of Object.entries(elements)) {
      results[kind] = attempt(() => read(element.contentWindow));
      element.remove();
    }
    return results;
  });

  // A frame's window as its frame navigates from the page's origin to another site and back: the same WindowProxy,
  // and a function taken across origins keeps working.
  await section('navigates', async () => {
    const results = {};
    const element = await add((element) => { element.src = '/child'; });
    const w = element.contentWindow;
    windows.set(w, 'frame');
    results['same document'] = attempt(() => w.document);
    element.src = `${OTHER}/child`;
    await loaded(element);
    results['same proxy'] = element.contentWindow === w;
    results['other document'] = attempt(() => w.document);
    results['other closed'] = attempt(() => w.closed);
    const closed = getter(w, 'closed');
    const post = w.postMessage;
    element.src = '/child';
    await loaded(element);
    results['back document'] = attempt(() => w.document.title);
    results['kept getter'] = attempt(() => closed.call(w));
    results['kept postMessage'] = attempt(() => post.call(w, 'x', '*'));
    results['back keys'] = attempt(() => Reflect.ownKeys(w).includes('document'));
    element.remove();
    windows.delete(w);
    return results;
  });

  return record;
})()
