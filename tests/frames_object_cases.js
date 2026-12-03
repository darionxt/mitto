// How object and embed elements load what they name: when the frame of one
// that a script appends comes and loads, by the type that its attribute gives
// or its URL's, an HTML document, an image and an SVG document in a frame, a
// type that no frame takes, no URL, a javascript: URL, a URL that does not
// parse and a 404 with and without fallback content, their names, a page's
// object-src, a change of an object's data and an element that goes.
// It runs in a top-level page at an HTTP origin, on the server of
// tests/test_page_frames.py, and gives a promise of what each case saw, which
// that test compares with what Chrome 157 gave for it, with the page's origin
// taken out.
(async () => {
  const record = {};
  const caseOf = async (name, fn) => {
    try {
      record[name] = await fn();
    } catch (e) {
      record[name] = `threw ${e && e.name}: ${e && e.message}`;
    }
  };
  const settle = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const plain = (text) => String(text).split(location.origin).join('ORIGIN');
  // What an element's frame shows: its document's type and paragraph, or why
  // there is none.
  const shown = (element) => {
    const w = element.contentWindow;
    if (!w) {
      return 'no window';
    }
    let d;
    try {
      d = element.contentDocument;
    } catch (e) {
      return `threw ${e.name}`;
    }
    if (!d) {
      return 'no document';
    }
    const c = d.getElementById && d.getElementById('c');
    return `${d.contentType} ${plain(d.URL)}${c ? ' ' + c.textContent : ''}`;
  };
  // Makes `tag` with `attributes`, and fallback content for `fallback`,
  // appended to the body, logging its load and error events.
  const make = (tag, attributes, fallback = false) => {
    const element = document.createElement(tag);
    for (const [name, value] of Object.entries(attributes)) {
      element.setAttribute(name, value);
    }
    if (fallback) {
      element.append('fallback');
    }
    const events = [];
    element.addEventListener('load', () => events.push('load'));
    element.addEventListener('error', () => events.push('error'));
    document.body.appendChild(element);
    return {element, events};
  };

  // When the element's frame comes, by the window's frames, which count an
  // embed's too, though it has no contentWindow, and how many loads came.
  await caseOf('timing', async () => {
    const results = {};
    for (const tag of ['object', 'embed']) {
      const log = [];
      const attribute = tag == 'object' ? 'data' : 'src';
      const before = window.length;
      const {element, events} = make(tag, {[attribute]: `/child?${tag}-timing`, type: 'text/html'});
      const frames = () => window.length - before;
      log.push(`sync ${frames()}`);
      await Promise.resolve();
      log.push(`microtask ${frames()}`);
      await settle(0);
      log.push(`timeout ${frames()}`);
      await frame();
      log.push(`frame ${frames()}`);
      await settle(0);
      log.push(`after frame ${frames()}`);
      await settle(1500);
      results[tag] = {log, events, shown: shown(element)};
      element.remove();
    }
    return results;
  });

  // A script's look at a property that the element's named getter answers,
  // as HTMLPlugInElement::LayoutEmbeddedContentForJSBindings() lays out and
  // updates the plugin at once, makes its frame then; one that its prototype
  // answers does not.
  await caseOf('sync', async () => {
    const results = {};
    const looks = {
      none: () => undefined,
      contentWindow: (e) => e.contentWindow,
      data: (e) => e.getAttribute('data'),
      missing: (e) => e.mittoMissing,
      inOperator: (e) => 'mittoMissing' in e,
    };
    for (const [name, look] of Object.entries(looks)) {
      const before = window.length;
      const {element} = make('object', {data: `/child?sync-${name}`, type: 'text/html'});
      look(element);
      results[name] = window.length - before;
      await frame();
      element.remove();
    }
    return results;
  });

  // HTMLPlugInElement::GetObjectContentType(): the type attribute's, else
  // the URL's extension's, decides; none, or one that a frame shows, loads a
  // frame, an image type an image in one, and another type a plugin, which a
  // Page has none of.
  await caseOf('types', async () => {
    const results = {};
    const cases = {
      html: [{data: '/child?object-html', type: 'text/html'}],
      untyped: [{data: '/child?object-untyped'}],
      png: [{data: '/pixel.png?typed', type: 'image/png'}],
      pngUntyped: [{data: '/pixel.png'}],
      svg: [{data: '/doc.svg'}],
      unknownType: [{data: '/child?object-unknown', type: 'application/x-mitto-unknown'}],
      unknownTypeFallback: [{data: '/child?object-unknown-fallback', type: 'application/x-mitto-unknown'}, true],
      typeOnly: [{type: 'text/html'}],
      javascript: [{data: 'javascript:"x"', type: 'text/html'}],
      badUrl: [{data: 'http://:80/object', type: 'text/html'}],
      missing: [{data: '/missing?object', type: 'text/html'}],
      missingFallback: [{data: '/missing?object-fallback', type: 'text/html'}, true],
    };
    const made = Object.entries(cases).map(([name, [attributes, fallback]]) => [
      name,
      make('object', attributes, fallback),
    ]);
    await settle(2000);
    for (const [name, {element, events}] of made) {
      results[name] = {events, shown: shown(element)};
      element.remove();
    }
    return results;
  });

  // HTMLEmbedElement takes src and type as an object takes data and type, and
  // has no fallback content.
  await caseOf('embedTypes', async () => {
    const results = {};
    const cases = {
      html: {src: '/child?embed-html', type: 'text/html'},
      untyped: {src: '/child?embed-untyped'},
      png: {src: '/pixel.png?embed'},
      unknownType: {src: '/child?embed-unknown', type: 'application/x-mitto-unknown'},
      typeOnly: {type: 'text/html'},
      missing: {src: '/missing?embed', type: 'text/html'},
    };
    const made = Object.entries(cases).map(([name, attributes]) => [name, make('embed', attributes)]);
    await settle(2000);
    for (const [name, {element, events}] of made) {
      results[name] = {events, shown: shown(element)};
      element.remove();
    }
    return results;
  });

  // A frame of an object or an embed is one of the window's, named by the
  // element's name, which the document's named properties give too.
  await caseOf('named', async () => {
    const before = window.length;
    const object = make('object', {data: '/child?named-object', type: 'text/html', name: 'objectName'}).element;
    const embed = make('embed', {src: '/child?named-embed', type: 'text/html', name: 'embedName'}).element;
    await settle(1500);
    const result = {
      frames: window.length - before,
      objectWindow: window.objectName === object.contentWindow,
      embedWindow: window.embedName === embed.contentWindow,
      objectName: object.contentWindow ? object.contentWindow.name : 'none',
      documentObject: document.objectName === object,
      documentEmbed: document.embedName === embed,
      lastFrame: window[window.length - 1] === embed.contentWindow,
    };
    object.remove();
    embed.remove();
    return result;
  });

  // ContentSecurityPolicy::AllowObjectFromSource(): object-src 'none' blocks
  // each, with a securitypolicyviolation event, and nothing loads.
  await caseOf('objectSrc', async () => {
    const iframe = document.createElement('iframe');
    // The script's end tag is split, as this source runs inside one.
    iframe.srcdoc = `<meta http-equiv="Content-Security-Policy" content="object-src 'none'">
<body><script>
window.seen = [];
addEventListener('securitypolicyviolation', (e) => seen.push(e.violatedDirective + ' ' + e.blockedURI));
</scr` + `ipt></body>`;
    document.body.appendChild(iframe);
    await new Promise((resolve) => iframe.addEventListener('load', resolve, {once: true}));
    const d = iframe.contentDocument;
    const events = [];
    const add = (tag, attributes) => {
      const element = d.createElement(tag);
      for (const [name, value] of Object.entries(attributes)) {
        element.setAttribute(name, value);
      }
      element.addEventListener('load', () => events.push(`${tag} load`));
      element.addEventListener('error', () => events.push(`${tag} error`));
      d.body.appendChild(element);
      return element;
    };
    const elements = [
      add('object', {data: '/pixel.png?csp', type: 'image/png'}),
      add('object', {data: '/child?csp'}),
      add('object', {type: 'text/html'}),
      add('embed', {type: 'text/html'}),
      add('embed', {src: '/child?csp-embed'}),
    ];
    await settle(1500);
    const result = {
      seen: iframe.contentWindow.seen.map(plain),
      events,
      windows: elements.map((e) => (e.contentWindow ? 'window' : 'none')),
    };
    iframe.remove();
    return result;
  });

  // HTMLObjectElement::ReloadPluginOnAttributeChange(): a new data loads the
  // frame anew, and an element that goes takes its frame with it.
  await caseOf('changes', async () => {
    const {element, events} = make('object', {data: '/child?change-1', type: 'text/html'});
    await settle(1500);
    const first = shown(element);
    element.setAttribute('data', '/child?change-2');
    await settle(1500);
    const second = shown(element);
    const before = window.length;
    element.remove();
    const removed = {window: element.contentWindow ? 'window' : 'none', frames: before - window.length};
    document.body.appendChild(element);
    await settle(1500);
    const result = {first, second, removed, again: shown(element), events};
    element.remove();
    return result;
  });

  return record;
})()
