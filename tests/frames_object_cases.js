// How object and embed elements load what they name: when the frame of one
// that a script appends comes and loads, by the type that its attribute gives
// or its URL's, an HTML document and an SVG document in a frame, a type that
// no frame takes, no URL, a javascript: URL, a URL that does not parse and a
// 404 with and without fallback content, what a document's parse and load
// event do for them, an embed inside an object, their names, a change of an
// object's data and an element that goes. An image's type, which Chrome's
// image loader loads, and a page's object-src are left out: a Known Gap and
// #503's.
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
  // embed's too, though it has no contentWindow, and how many loads came:
  // none before a rendering opportunity's layout gives the element its layout
  // object, and one by the next rendering opportunity's animation frame
  // callbacks. Those of the first may come before or after the plugin update,
  // which runs from tasks after the layout, so they are not looked at. It
  // starts in a task of its own, as the layout after the load event, whose
  // listener runs these cases in Chrome, would give it one at once.
  await caseOf('timing', async () => {
    await settle(0);
    const results = {};
    for (const tag of ['object', 'embed']) {
      const log = [];
      const attribute = tag == 'object' ? 'data' : 'src';
      const before = window.length;
      const {element, events} = make(tag, {[attribute]: `/child?${tag}-timing`, type: 'text/html'});
      const frames = () => window.length - before;
      log.push(`sync ${frames()}`);
      const first = frame();
      await Promise.resolve();
      log.push(`microtask ${frames()}`);
      await first;
      await frame();
      log.push(`second frame ${frames()}`);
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
      assignment: (e) => {
        e.width = '10';
      },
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
  // frame, and another type a plugin, which a Page has none of. An object
  // whose navigation fails, or whose response's status is not a success,
  // fires error and shows its fallback content, with no frame.
  await caseOf('types', async () => {
    const results = {};
    const cases = {
      html: [{data: '/child?object-html', type: 'text/html'}],
      untyped: [{data: '/child?object-untyped'}],
      svg: [{data: '/doc.svg'}],
      unknownType: [{data: '/child?object-unknown', type: 'application/x-mitto-unknown'}],
      unknownTypeFallback: [{data: '/child?object-unknown-fallback', type: 'application/x-mitto-unknown'}, true],
      typeOnly: [{type: 'text/html'}],
      javascript: [{data: 'javascript:"x"', type: 'text/html'}],
      javascriptWithATab: [{data: 'java\tscript:"x"', type: 'text/html'}],
      badUrl: [{data: 'http://:80/object', type: 'text/html'}],
      missing: [{data: '/missing?object', type: 'text/html'}],
      missingFallback: [{data: '/missing?object-fallback', type: 'text/html'}, true],
      missingDownload: [{data: '/missing?object-download', type: 'text/html'}],
      fileUrl: [{data: 'file:///mitto-object', type: 'text/html'}, true],
      dataOfUnknownType: [{data: 'data:application/x-mitto-unknown,x'}],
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

  // Document::FinishedParsing() updates the layout tree of a document that
  // the parser has finished, so that an object that it made starts to load
  // before the document's load event, which waits for the object's frame;
  // Document::DispatchLoadEventAndFinalize() lays the document out after its
  // load event, so that an object that a load listener appends gets its
  // layout object then, whose plugin update follows.
  await caseOf('documentSteps', async () => {
    const iframe = document.createElement('iframe');
    // The script's end tag is split, as this source runs inside one.
    iframe.srcdoc = `<body><object data="/child?parsed" type="text/html"></object><script>
window.seen = {};
document.addEventListener('DOMContentLoaded', () => { seen.domContentLoaded = window.length; });
addEventListener('load', () => {
  const parsed = document.querySelector('object');
  seen.load = window.length + ' ' + (parsed.contentDocument ? parsed.contentDocument.URL : 'none');
  const late = document.createElement('object');
  late.setAttribute('data', '/child?after-load');
  late.setAttribute('type', 'text/html');
  late.addEventListener('load', () => { seen.lateLoad = window.length; });
  document.body.appendChild(late);
  seen.appended = window.length;
});
</scr` + `ipt></body>`;
    document.body.appendChild(iframe);
    await new Promise((resolve) => iframe.addEventListener('load', resolve, {once: true}));
    await settle(1500);
    const seen = iframe.contentWindow.seen;
    const result = {...seen, load: plain(seen.load)};
    iframe.remove();
    return result;
  });

  // An embed inside an object loads nothing while the object shows what it
  // loaded, and loads once the object shows its fallback content; one inside
  // a video loads nothing, as a video lays out none of its children, and nor
  // does a shadow host's child that no slot takes.
  await caseOf('nested', async () => {
    const results = {};
    for (const [name, data] of [['shown', '/child?nested-outer'], ['fallback', '/missing?nested-outer']]) {
      const before = window.length;
      const events = [];
      const object = document.createElement('object');
      object.setAttribute('data', data);
      object.setAttribute('type', 'text/html');
      object.addEventListener('load', () => events.push('object load'));
      object.addEventListener('error', () => events.push('object error'));
      const embed = document.createElement('embed');
      embed.setAttribute('src', `/child?nested-${name}`);
      embed.setAttribute('type', 'text/html');
      embed.addEventListener('load', () => events.push('embed load'));
      object.appendChild(embed);
      document.body.appendChild(object);
      await settle(2000);
      results[name] = {frames: window.length - before, events, object: shown(object)};
      object.remove();
    }
    const before = window.length;
    const video = document.createElement('video');
    const embed = document.createElement('embed');
    embed.setAttribute('src', '/child?nested-video');
    embed.setAttribute('type', 'text/html');
    video.appendChild(embed);
    document.body.appendChild(video);
    await settle(2000);
    results.video = {frames: window.length - before};
    video.remove();
    const beforeHost = window.length;
    const host = document.createElement('div');
    host.attachShadow({mode: 'open'}).append('no slot');
    const unslotted = document.createElement('embed');
    unslotted.setAttribute('src', '/child?nested-unslotted');
    unslotted.setAttribute('type', 'text/html');
    host.appendChild(unslotted);
    document.body.appendChild(host);
    await settle(2000);
    results.unslotted = {frames: window.length - beforeHost};
    host.remove();
    // A canvas lays out its children only where its content is drawable.
    for (const content of [null, 'drawable']) {
      const beforeCanvas = window.length;
      const canvas = document.createElement('canvas');
      if (content) {
        canvas.setAttribute('content', content);
      }
      const inCanvas = document.createElement('embed');
      inCanvas.setAttribute('src', `/child?nested-canvas-${content}`);
      inCanvas.setAttribute('type', 'text/html');
      canvas.appendChild(inCanvas);
      document.body.appendChild(canvas);
      await settle(2000);
      results[content ? 'drawableCanvas' : 'canvas'] = {frames: window.length - beforeCanvas};
      if (!content) {
        canvas.setAttribute('content', 'drawable');
        await settle(2000);
        results.canvasMadeDrawable = {frames: window.length - beforeCanvas};
      }
      canvas.remove();
    }
    // A slot takes each embed of the host into the flat tree, in either
    // order, as Chrome makes their frames in either.
    const slotHost = document.createElement('div');
    const slotRoot = slotHost.attachShadow({mode: 'open'});
    for (const name of ['second', 'first']) {
      const slot = document.createElement('slot');
      slot.name = name;
      slotRoot.appendChild(slot);
    }
    for (const name of ['first', 'second']) {
      const slotted = document.createElement('embed');
      slotted.setAttribute('slot', name);
      slotted.setAttribute('name', name);
      slotted.setAttribute('src', `/child?nested-slot-${name}`);
      slotted.setAttribute('type', 'text/html');
      slotHost.appendChild(slotted);
    }
    const beforeSlots = window.length;
    document.body.appendChild(slotHost);
    await settle(2000);
    const slottedNames = [];
    for (let i = beforeSlots; i < window.length; ++i) {
      slottedNames.push(window[i].name);
    }
    results.slotted = slottedNames.sort();
    slotHost.remove();
    // A vertical tab is white space, which is no fallback content, so an
    // object that loads nothing does not take to it, and loads what a later
    // type and data name.
    const beforeTab = window.length;
    const tabbed = make('object', {data: '/child?nested-tab', type: 'application/x-mitto-unknown'});
    tabbed.element.append('\v');
    await settle(1500);
    tabbed.element.setAttribute('type', 'text/html');
    tabbed.element.setAttribute('data', '/child?nested-tab-again');
    await settle(1500);
    results.verticalTab = {frames: window.length - beforeTab, events: tabbed.events, shown: shown(tabbed.element)};
    tabbed.element.remove();
    return results;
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
