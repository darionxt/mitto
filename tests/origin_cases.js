// What a page gets of the Origin interface: new opaque origins, the origins of strings that parse as URLs and of those
// that do not, of other Origins, of the objects that Origin.from() reads (links, URL objects, windows, a worker's global
// scope, message events of messages, of server-sent events and of scripts, blob:null URLs of a worker and of frames),
// and how each compares with others for the same origin and the same site. The page is at /app/page?PORT, where PORT is
// a second server's, of another origin but the same site; /blank is an empty document of either, /stream an event
// stream of one event that any origin may read, /redirect?to=URL redirects to URL, /report?r=TEXT keeps TEXT, which
// /reports gives as a JSON list, and /reset forgets what it kept. No origin is ever shown as text, since an Origin has none in Chrome 157.
// The value is a promise for a record of sections, which tests/data/origin_cases.json holds as Chrome gave it.
(async () => {
  const SAME_SITE = `http://127.0.0.1:${location.search.slice(1)}`;
  const OTHER = `http://localhost:${location.port}`;
  const settle = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
  const message = (target, filter = () => true) => new Promise((resolve) => {
    const listener = (event) => {
      if (filter(event)) {
        target.removeEventListener('message', listener);
        resolve(event);
      }
    };
    target.addEventListener('message', listener);
  });
  const plain = (text) => String(text).replaceAll(location.href, 'PAGE').replaceAll(location.origin, 'ORIGIN');
  const failure = (error) => `threw ${error.constructor.name} ${error.name}: ${plain(error.message)}`;
  const run = (thunk) => {
    try {
      const value = thunk();
      return value instanceof Origin ? `Origin ${value.opaque ? 'opaque' : 'tuple'}` : plain(value);
    } catch (error) {
      return failure(error);
    }
  };
  // Whether `value` gives an origin, and how that compares with the page's.
  const page = Origin.from(location.href);
  const of = (value) => {
    try {
      const origin = Origin.from(value);
      return `${origin.opaque ? 'opaque' : 'tuple'}${origin.isSameOrigin(page) ? ', the page\'s' : ''}` +
        `${origin.isSameSite(page) ? ', of its site' : ''}`;
    } catch (error) {
      return failure(error);
    }
  };
  const record = {};

  const fresh = new Origin();
  const copy = Origin.from(fresh);
  record.interface = {
    'typeof Origin': typeof Origin,
    'Origin.length': Origin.length,
    'Origin.from.length': Origin.from.length,
    'prototype': Object.getOwnPropertyNames(Origin.prototype).join(','),
    'statics': Object.getOwnPropertyNames(Origin).join(','),
    'toStringTag': Object.prototype.toString.call(fresh),
    'Origin()': run(() => Origin()),
    'new Origin()': run(() => new Origin()),
    'opaque': fresh.opaque,
    'same as itself': fresh.isSameOrigin(fresh),
    'same site as itself': fresh.isSameSite(fresh),
    'two new ones': new Origin().isSameOrigin(new Origin()),
    'two new ones, same site': new Origin().isSameSite(new Origin()),
    'a copy': copy.isSameOrigin(fresh),
    'a copy, same site': copy.isSameSite(fresh),
    'a copy is another object': copy !== fresh,
    'isSameOrigin()': run(() => fresh.isSameOrigin()),
    'isSameOrigin({})': run(() => fresh.isSameOrigin({})),
    'isSameOrigin(null)': run(() => fresh.isSameOrigin(null)),
    'isSameSite("x")': run(() => fresh.isSameSite('x')),
    'opaque on the prototype': run(() => Origin.prototype.opaque),
    'isSameOrigin on another receiver': run(() => Origin.prototype.isSameOrigin.call({}, fresh)),
    'structuredClone': run(() => structuredClone(fresh)),
    'from()': run(() => Origin.from()),
  };

  const tuples = [
    'https://example.com/a', 'https://example.com:443/b?c#d', 'https://example.com:8443/', 'http://example.com/',
    'https://sub.example.com/', 'https://a.b.example.com/', 'https://EXAMPLE.com./', 'https://example.co.uk/',
    'https://x.example.co.uk/', 'https://co.uk/', 'https://foo.github.io/', 'https://bar.github.io/',
    'https://github.io/', 'https://a.example.unknowntld/', 'https://b.example.unknowntld/', 'https://unknowntld/',
    'http://127.0.0.1/', 'http://127.0.0.1:8000/', 'http://127.0.0.2/', 'http://[::1]/', 'http://[::1]:81/',
    'http://localhost/', 'http://a.localhost/', 'https://βόλος.com/', 'https://xn--nxasmq6b.com/', 'ws://example.com/',
    'wss://example.com/', 'ftp://example.com/', 'file:///etc/hosts', 'file:///tmp/', 'file://host/x',
    'blob:https://example.com/0000', 'filesystem:https://example.com/temporary/x', 'http://1.1/', 'https://com/',
    'https://a.com/',
  ];
  const others = [
    'data:text/plain,x', 'about:blank', 'about:srcdoc', 'javascript:1', 'blob:null/0000', 'blob:weird:x',
    'blob:foo://host/path', 'foo://host/path', 'foo:bar', 'mailto:a@b.c', 'urn:x', 'view-source:https://a.com/',
    '', ' https://example.com ', 'not a url', 'https://', 'http://[::', '/relative', 'https://exa mple.com/',
    'https://a.com:99999/', 'http://%41.com/', 'https://\u{d800}.com/', location.href, `${location.origin}/x`,
    '//example.com/share', 'blob://http:80/x',
  ];
  record.strings = {};
  // Keyed by the URL with JSON's escapes, for the lone surrogate.
  for (const url of [...tuples, ...others]) record.strings[plain(JSON.stringify(url).slice(1, -1))] = of(url);
  // Each tuple's comparisons with every tuple, in the order above: S for the same origin, s for the same site alone,
  // . for neither.
  const origins = tuples.map((url) => Origin.from(url));
  record['tuple comparisons'] = Object.fromEntries(tuples.map((url, i) => [url, origins.map((other) =>
    origins[i].isSameOrigin(other) ? 'S' : origins[i].isSameSite(other) ? 's' : '.').join('')]));
  record['opaque comparisons'] = Object.fromEntries(others.slice(0, 11).map((url) => [url, run(() => {
    const a = Origin.from(url);
    const b = Origin.from(url);
    return `${a.isSameOrigin(b)} ${a.isSameSite(b)} ${Origin.from(a).isSameOrigin(a)}`;
  })]));

  const link = (namespace, name, attributes) => {
    const element = document.createElementNS(namespace, name);
    for (const [attribute, value] of Object.entries(attributes)) {
      if (attribute === 'xlink:href') element.setAttributeNS('http://www.w3.org/1999/xlink', attribute, value);
      else element.setAttribute(attribute, value);
    }
    return element;
  };
  const HTML = 'http://www.w3.org/1999/xhtml';
  const SVG = 'http://www.w3.org/2000/svg';
  const MATHML = 'http://www.w3.org/1998/Math/MathML';
  const hrefs = {
    'none': {}, 'empty': {href: ''}, 'relative': {href: '/x'}, 'absolute': {href: 'https://example.com/'},
    'spaces': {href: '  https://example.com/  '}, 'opaque': {href: 'data:text/plain,x'},
    'unresolvable': {href: 'http://['}, 'blob': {href: 'blob:https://example.com/0000'},
  };
  record.links = {};
  for (const [kind, attributes] of Object.entries(hrefs)) {
    record.links[`a ${kind}`] = of(link(HTML, 'a', attributes));
    record.links[`area ${kind}`] = of(link(HTML, 'area', attributes));
    record.links[`SVG a ${kind}`] = of(link(SVG, 'a', attributes));
    record.links[`MathML a ${kind}`] = of(link(MATHML, 'a', attributes));
    record.links[`link ${kind}`] = of(link(HTML, 'link', attributes));
  }
  record.links['SVG a xlink:href'] = of(link(SVG, 'a', {'xlink:href': 'https://example.com/'}));
  record.links['SVG a href before xlink:href'] =
    of(link(SVG, 'a', {'xlink:href': 'https://example.com/', href: '/x'}));
  record.links['SVG a href.baseVal'] = of((() => {
    const element = link(SVG, 'a', {});
    element.href.baseVal = 'https://example.com/';
    return element;
  })());
  record.links['a with a base'] = of((() => {
    const doc = document.implementation.createHTMLDocument('');
    const base = doc.createElement('base');
    base.href = 'https://example.com/';
    doc.head.append(base);
    const element = doc.createElement('a');
    element.setAttribute('href', 'x');
    return element;
  })());
  record.links['opaque links differ'] = run(() => {
    const element = link(HTML, 'a', {href: 'data:text/plain,x'});
    return Origin.from(element).isSameOrigin(Origin.from(element));
  });

  const blob = URL.createObjectURL(new Blob(['x']));
  record.objects = {
    'number': of(1), 'null': of(null), 'undefined': of(undefined), 'boolean': of(true), 'symbol': of(Symbol('x')),
    'bigint': of(1n), 'plain object': of({}), 'array': of([]), 'function': of(() => {}), 'document': of(document),
    'location': of(location), 'a URL': of(new URL('https://example.com/')), 'a URL of the page': of(new URL('/x', location)),
    'a blob URL object': of(new URL(blob)), 'a blob URL string': of(blob), 'a data: URL object': of(new URL('data:,x')),
    'an event': of(new Event('x')), 'a custom event': of(new CustomEvent('x')),
    'a made message event': of(new MessageEvent('message', {origin: location.origin})),
    'a made message event with no origin': of(new MessageEvent('message')),
    'createEvent MessageEvent': of(document.createEvent('MessageEvent')),
    'window': of(window), 'self': of(self), 'globalThis': of(globalThis), 'frames': of(frames), 'top': of(top),
    'an object with a window prototype': of(Object.create(window)),
    'a proxy of a window': of(new Proxy(window, {})),
  };
  URL.revokeObjectURL(blob);
  record.objects['a revoked blob URL string'] = of(blob);

  // The page's frames: of its origin, of another origin of its site, of another site, sandboxed, and removed.
  const frame = async (src, sandbox) => {
    const element = document.createElement('iframe');
    if (sandbox !== undefined) element.sandbox = sandbox;
    element.src = src;
    document.body.append(element);
    await loaded(element);
    return element;
  };
  const own = await frame('/blank');
  const sameSite = await frame(`${SAME_SITE}/blank`);
  const other = await frame(`${OTHER}/blank`);
  const sandboxed = await frame('/blank', 'allow-scripts');
  const sandboxedSameOrigin = await frame('/blank', 'allow-scripts allow-same-origin');
  const blank = document.createElement('iframe');
  document.body.append(blank);
  record.windows = {
    'own frame': of(own.contentWindow),
    'same-site frame': of(sameSite.contentWindow),
    'other site frame': of(other.contentWindow),
    'sandboxed frame': of(sandboxed.contentWindow),
    'sandboxed frame of its origin': of(sandboxedSameOrigin.contentWindow),
    'initial about:blank frame': of(blank.contentWindow),
    'own frame, from its realm': run(() => {
      const origin = own.contentWindow.Origin.from(window);
      return `${origin instanceof own.contentWindow.Origin} ${origin.isSameOrigin(page)}`;
    }),
    'own frame\'s Origin across realms': run(() => page.isSameOrigin(own.contentWindow.Origin.from(location.href))),
    'own frame\'s document': of(own.contentDocument),
  };
  const removedWindow = own.contentWindow;
  const removedFrom = removedWindow.Origin.from;
  own.remove();
  record.windows['removed frame'] = of(removedWindow);
  record.windows['removed frame\'s from, of the page'] = run(() => removedFrom(window).isSameOrigin(page));
  record.windows['removed frame\'s from, of a string'] = run(() => removedFrom(location.href).isSameOrigin(page));

  // Message events of messages, of the page's window, of a frame of its origin, of a port, of a BroadcastChannel, and
  // one that a script initialized after.
  record.messages = {};
  const posted = message(window, (event) => event.data === 'self');
  postMessage('self', '*');
  const selfEvent = await posted;
  record.messages['window to itself'] = of(selfEvent);
  record.messages['window to itself, data before'] = run(() => selfEvent.data);
  const fromFrame = message(window, (event) => event.data === 'frame');
  const child = await frame('/blank');
  child.contentWindow.eval("parent.postMessage('frame', '*')");
  record.messages['frame of its origin to the page'] = of(await fromFrame);
  const childEvent = message(child.contentWindow, (event) => event.data === 'down');
  child.contentWindow.postMessage('down', '*');
  record.messages['page to its frame'] = of(await childEvent);
  const fromSandboxed = message(window, (event) => event.data === 'sandboxed');
  const poster = document.createElement('iframe');
  poster.sandbox = 'allow-scripts';
  poster.srcdoc = `<script>parent.postMessage('sandboxed', '*'); parent.postMessage('sandboxed', '*');<\/script>`;
  document.body.append(poster);
  const sandboxedEvent = await fromSandboxed;
  const secondSandboxed = await message(window, (event) => event.data === 'sandboxed');
  record.messages['sandboxed frame to the page'] = of(sandboxedEvent);
  record.messages['sandboxed frame to the page, twice the same'] =
    run(() => Origin.from(sandboxedEvent).isSameOrigin(Origin.from(sandboxedEvent)));
  record.messages['sandboxed frame to the page, its next message the same'] =
    run(() => Origin.from(sandboxedEvent).isSameOrigin(Origin.from(secondSandboxed)));
  poster.remove();
  const channel = new MessageChannel();
  const portEvent = message(channel.port2);
  channel.port2.start();
  channel.port1.postMessage('port');
  record.messages['port'] = of(await portEvent);
  const name = `origin-cases-${Math.random()}`;
  const receiver = new BroadcastChannel(name);
  const broadcast = message(receiver);
  new BroadcastChannel(name).postMessage('broadcast');
  record.messages['broadcast channel'] = of(await broadcast);
  receiver.close();
  const streamed = async (url) => {
    const source = new EventSource(url);
    const event = await message(source);
    source.close();
    return event;
  };
  const ownStream = await streamed('/stream');
  record.messages['event stream of the page\'s origin'] = of(ownStream);
  const redirected = await streamed(`/redirect?to=${encodeURIComponent(`${SAME_SITE}/stream`)}`);
  record.messages['event stream redirected to another origin of its site'] = of(redirected);
  record.messages['event stream redirected, the second server\'s'] =
    run(() => Origin.from(redirected).isSameOrigin(Origin.from(SAME_SITE)));
  ownStream.initMessageEvent('message', false, false, 'x', location.origin);
  record.messages['event stream, initialized after'] = of(ownStream);
  selfEvent.initMessageEvent('message', false, false, 'x', location.origin);
  record.messages['window to itself, initialized after'] = of(selfEvent);
  const replay = new MessageEvent('message', {origin: location.origin, source: window});
  record.messages['made with the page as its source'] = of(replay);

  // A worker's global scope, of a blob: URL and of a data: URL, and what it reads of its own things.
  const workerScript = `
    const of = (value) => {
      try {
        const origin = Origin.from(value);
        return origin.opaque ? 'opaque' : 'tuple';
      } catch (error) {
        return \`threw \${error.name}: \${error.message}\`;
      }
    };
    const a = Origin.from(self);
    postMessage({
      self: of(self), globalThis: of(globalThis), location: of(location), 'location.href': of(location.href),
      'twice the same': a.isSameOrigin(Origin.from(self)), 'same site as itself': a.isSameSite(Origin.from(self)),
      'new Origin()': of(new Origin()), 'Origin.length': Origin.length,
    });`;
  const fromWorker = async (url) => {
    const worker = new Worker(url);
    const event = await message(worker);
    worker.terminate();
    return {...event.data, 'its message event': of(event)};
  };
  const workerBlob = URL.createObjectURL(new Blob([workerScript], {type: 'text/javascript'}));
  record.workers = {
    'blob worker': await fromWorker(workerBlob),
    'data: worker': await fromWorker(`data:text/javascript,${encodeURIComponent(workerScript)}`),
  };
  URL.revokeObjectURL(workerBlob);

  // A blob:null URL that a data: worker made, while the worker lives: its origin is the worker's on the worker's thread
  // alone, and a new opaque one elsewhere, as Blink keeps such a URL's origin for its thread.
  const nullBlobWorker = new Worker(`data:text/javascript,${encodeURIComponent(`
    const url = URL.createObjectURL(new Blob(['x']));
    postMessage({
      url, 'its own': Origin.from(url).isSameOrigin(Origin.from(self)),
      'twice the same': Origin.from(url).isSameOrigin(Origin.from(url)),
    });`)}`);
  const made = (await message(nullBlobWorker)).data;
  record['null blob URL'] = {
    'in the worker, its own': made['its own'],
    'in the worker, twice the same': made['twice the same'],
    'in the page': of(made.url),
    'in the page, twice the same': run(() => Origin.from(made.url).isSameOrigin(Origin.from(made.url))),
    'in the page, a URL object of it twice the same': run(() => {
      const url = new URL(made.url);
      return Origin.from(url).isSameOrigin(Origin.from(url));
    }),
  };
  nullBlobWorker.terminate();

  // blob:null URLs of the page's opaque frames, which report by requests to the page's server: a data: URL's document,
  // which Chrome keeps in the page's process, and a sandboxed one, which it gives a process of its own. A frame's URL
  // is of the frame's origin in the page only from the page's process. The data: document's credentialless frame, of
  // its origin in another partition, revokes one of the document's URLs, which leaves the blob but takes its origin.
  const opaqueFrameScript = (credentialless) => `
    const report = (name, value) => fetch(${JSON.stringify(location.origin)} + '/report?r=' +
      encodeURIComponent(JSON.stringify([name, value])), {mode: 'no-cors'});
    const same = (a, b) => Origin.from(a).isSameOrigin(Origin.from(b));
    (async () => {
      const kept = URL.createObjectURL(new Blob(['k']));
      await report('its own', same(kept, window));
      await report('twice the same', same(kept, kept));
      if (${credentialless}) {
        const child = document.createElement('iframe');
        child.credentialless = true;
        child.srcdoc = '<body>c';
        await new Promise((resolve) => { child.onload = resolve; document.body.append(child); });
        const revoked = URL.createObjectURL(new Blob(['v']));
        child.contentWindow.URL.revokeObjectURL(revoked);
        await report('revoked by its credentialless frame, its own', same(revoked, window));
        await report('revoked by its credentialless frame, twice the same', same(revoked, revoked));
        await report('revoked by its credentialless frame, opaque', Origin.from(revoked).opaque);
      }
      await report('url', kept);
      await report('done', 1);
    })()`;
  const opaqueFrame = async (name, attributes) => {
    await fetch('/reset');
    const element = document.createElement('iframe');
    for (const [attribute, value] of Object.entries(attributes)) element.setAttribute(attribute, value);
    document.body.append(element);
    let reports = [];
    for (let i = 0; i < 100 && !reports.some(([key]) => key === 'done'); i++) {
      await settle(50);
      reports = (await fetch('/reports').then((response) => response.json())).map((report) => JSON.parse(report));
    }
    const section = {};
    for (const [key, value] of reports) {
      if (key === 'url') {
        section['its URL in the page'] = of(value);
        section['its URL in the page, twice the same'] = run(() => Origin.from(value).isSameOrigin(Origin.from(value)));
      } else if (key !== 'done') {
        section[key] = value;
      }
    }
    record[`null blob URLs of a ${name}`] = section;
    element.remove();
  };
  const frameDocument = (credentialless) => `<body><script>${opaqueFrameScript(credentialless)}<\/script>`;
  await opaqueFrame('data: frame', {src: `data:text/html,${encodeURIComponent(frameDocument(true))}`});
  await opaqueFrame('sandboxed frame', {sandbox: 'allow-scripts', srcdoc: frameDocument(false)});
  return record;
})()
