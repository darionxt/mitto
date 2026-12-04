// What becomes of the realm of a frame that goes or navigates away: the
// promises of its APIs that a call started before its frame was removed, its
// objects once it has gone, a NodeFilter that is its WindowProxy,
// document.hasStorageAccess() of a document with and without a frame, and the
// interface objects of its window that no script had read; and the load event
// of a cloned iframe, which fires as the clone is inserted.
// It runs in a top-level page at an HTTP origin, on the server of
// tests/test_page_frames.py, and gives a promise of what each case saw, which
// that test compares with what Chrome 157 gave for it.
(async () => {
  const record = {};
  const settle = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  const addFrame = (src) => new Promise((resolve) => {
    const f = document.createElement('iframe');
    f.src = src;
    f.onload = () => resolve(f);
    document.body.append(f);
  });
  const navigate = (f, src) => new Promise((resolve) => {
    f.onload = resolve;
    f.src = src;
  });
  // How a promise ends, if it does: watched from this realm, with this
  // realm's then() and reactions, whose jobs are this realm's, so that no job
  // of the frame's realm, which may run no more, stands between.
  const then = Promise.prototype.then;
  const watch = (make) => {
    const box = {r: 'pending'};
    try {
      then.call(
          make(), () => { box.r = 'resolved'; },
          (e) => { box.r = `rejected ${e && e.name}`; });
    } catch (e) {
      box.r = `threw ${e && e.name}`;
    }
    return box;
  };

  // The load event of a cloned about:blank iframe, as the clone goes in.
  record.clones = {};
  const host = document.createElement('div');
  document.body.append(host);
  const clone = (name, insert) => {
    const log = [];
    window.cloneLog = (x) => log.push(x);
    log.push('before');
    try {
      insert();
    } catch (e) {
      log.push(`threw ${e.name}`);
    }
    log.push('after');
    record.clones[name] = log;
  };
  const withOnload = () => {
    const f = document.createElement('iframe');
    f.setAttribute('onload', 'cloneLog(\'load\')');
    return f;
  };
  clone('created', () => host.append(withOnload()));
  clone('cloneNode', () => host.append(withOnload().cloneNode()));
  {
    const shown = withOnload();
    window.cloneLog = () => {};
    host.append(shown);
    clone('cloneOfShown', () => host.append(shown.cloneNode()));
  }
  clone('deepClone', () => {
    const d = document.createElement('div');
    d.innerHTML = '<span><iframe onload="cloneLog(\'load\')"></iframe></span>';
    host.append(d.cloneNode(true));
  });
  clone('importNode', () => {
    const t = document.createElement('template');
    t.innerHTML = '<iframe onload="cloneLog(\'load\')"></iframe>';
    host.append(document.importNode(t.content, true));
  });
  clone('rangeClone', () => {
    const holder = document.createElement('div');
    holder.append(withOnload());
    const r = document.createRange();
    r.selectNodeContents(holder);
    host.append(r.cloneContents());
  });
  {
    const s = document.createElement('select');
    const button = document.createElement('button');
    button.append(document.createElement('selectedcontent'));
    const b = document.createElement('option');
    b.append('b');
    s.append(button, new Option('a'), b);
    host.append(s);
    const f = document.createElement('iframe');
    b.prepend(f);
    await settle(20);
    f.setAttribute(
        'onload',
        'if (this.parentNode.localName == \'selectedcontent\') cloneLog(\'load\')');
    clone('selectedcontent', () => { s.selectedIndex = 1; });
  }
  host.remove();

  // A call of the frame's API, and then its frame goes: whether the promise
  // ends.
  const calls = {
    fetch: (w) => w.fetch('/child?fetched'),
    responseText: (w) => new w.Response('x').text(),
    blobText: (w) => new w.Blob(['x']).text(),
    blobArrayBuffer: (w) => new w.Blob(['x']).arrayBuffer(),
    blobStreamRead: (w) => new w.Blob(['x']).stream().getReader().read(),
    storageEstimate: (w) => w.navigator.storage.estimate(),
    cachesOpen: (w) => w.caches.open('c'),
    locksRequest: (w) => w.navigator.locks.request('l', () => 1),
    locksQuery: (w) => w.navigator.locks.query(),
    permissions: (w) => w.navigator.permissions.query({name: 'geolocation'}),
    imgDecode: (w) => {
      const i = w.document.createElement('img');
      i.src = 'data:image/gif;base64,R0lGODlhAQABAAAAACw=';
      return i.decode();
    },
    postTask: (w) => w.scheduler.postTask(() => 1),
    schedulerYield: (w) => w.scheduler.yield(),
    dynamicImport: (w) => w.eval('import(\'/child?imported\')'),
    cookieGet: (w) => w.cookieStore.get('a'),
    whenDefined: (w) => w.customElements.whenDefined('x-a'),
    hasStorageAccess: (w) => w.document.hasStorageAccess(),
    writerClose: (w) => new w.TransformStream().writable.getWriter().close(),
    writerWrite: (w) => new w.WritableStream().getWriter().write(1),
    writerReady: (w) => new w.WritableStream().getWriter().ready,
    writerAbort: (w) => new w.WritableStream().getWriter().abort(),
    readerRead: (w) => new w.ReadableStream().getReader().read(),
    readerCancel: (w) => new w.ReadableStream().getReader().cancel(),
    readerClosed: (w) => new w.ReadableStream({
      start(c) { setTimeout(() => c.close(), 0); },
    }).getReader().closed,
    pipeTo: (w) => new w.ReadableStream({start(c) { c.close(); }})
        .pipeTo(new w.WritableStream()),
    pipeToThisRealm: (w) => new w.ReadableStream({start(c) { c.close(); }})
        .pipeTo(new WritableStream()),
    thisRealmPipeTo: (w) => new ReadableStream({start(c) { c.close(); }})
        .pipeTo(new w.WritableStream()),
    teeRead: (w) => new w.ReadableStream({start(c) { c.enqueue(1); }})
        .tee()[0].getReader().read(),
  };
  const removed = [];
  for (const [name, call] of Object.entries(calls)) {
    const f = await addFrame(`/child?${name}`);
    const box = watch(() => call(f.contentWindow));
    f.remove();
    removed.push([name, box]);
  }
  await settle(500);
  record.removedWhileWaiting = Object.fromEntries(
      removed.map(([name, box]) => [name, box.r]));

  // Objects of the frame, made before it went, called after.
  const made = (w) => ({
    writer: new w.WritableStream().getWriter(),
    stream: new w.ReadableStream(),
    reader: new w.ReadableStream().getReader(),
    blob: new w.Blob(['x']),
    response: new w.Response('x'),
    resolved: w.Promise.resolve(1),
  });
  const later = {
    // A promise of the frame's realm that has settled: the watch sees it.
    settledBefore: (o) => o.resolved,
    writerClose: (o) => o.writer.close(),
    writerWrite: (o) => o.writer.write(1),
    streamCancel: (o) => o.stream.cancel(),
    readerRead: (o) => o.reader.read(),
    blobText: (o) => o.blob.text(),
    responseText: (o) => o.response.text(),
  };
  for (const [key, leave] of [
    ['calledOnceRemoved', (f) => f.remove()],
    ['calledOnceNavigatedAway', (f) => navigate(f, '/child?next')],
  ]) {
    const boxes = [];
    for (const [name, call] of Object.entries(later)) {
      const f = await addFrame(`/child?${key}-${name}`);
      const objects = made(f.contentWindow);
      await leave(f);
      boxes.push([name, watch(() => call(objects))]);
      f.remove();
    }
    await settle(300);
    record[key] = Object.fromEntries(boxes.map(([name, box]) => [name, box.r]));
  }

  // A NodeFilter that is a frame's WindowProxy, or holds a function of the
  // frame's realm, once the frame has navigated away or gone: which realm
  // the "no longer runnable" Error is of.
  record.nodeFilter = {};
  const realmOf = (e, old, now) => e.constructor === old ? 'its realm then' :
      now && e.constructor === now ? 'its realm now' :
      e.constructor === Error ? 'this realm' : 'another realm';
  {
    const f = await addFrame('/child?filter');
    const w = f.contentWindow;
    const OldError = w.Error;
    w.acceptNode = () => NodeFilter.FILTER_ACCEPT;
    const proxy = document.createNodeIterator(
        document.body, NodeFilter.SHOW_ELEMENT, w);
    const holder = document.createNodeIterator(
        document.body, NodeFilter.SHOW_ELEMENT,
        {acceptNode: w.eval('(() => 1)')});
    await navigate(f, '/child?filter-next');
    const NewError = f.contentWindow.Error;
    for (const [name, iterator] of [
      ['windowProxyNavigated', proxy],
      ['functionOfNavigatedRealm', holder],
    ]) {
      try {
        iterator.nextNode();
        record.nodeFilter[name] = 'ran';
      } catch (e) {
        record.nodeFilter[name] =
            `${realmOf(e, OldError, NewError)}: ${e.message}`;
      }
    }
    f.remove();
  }
  {
    const f = await addFrame('/child?filter-removed');
    const w = f.contentWindow;
    const OldError = w.Error;
    w.acceptNode = () => NodeFilter.FILTER_ACCEPT;
    const proxy = document.createNodeIterator(
        document.body, NodeFilter.SHOW_ELEMENT, w);
    f.remove();
    try {
      proxy.nextNode();
      record.nodeFilter.windowProxyRemoved = 'ran';
    } catch (e) {
      record.nodeFilter.windowProxyRemoved =
          `${realmOf(e, OldError, null)}: ${e.message}`;
    }
  }

  // document.hasStorageAccess(): settled at once, or rejected for a document
  // with no frame, in the document's realm.
  record.hasStorageAccess = {};
  const access = async (name, make) => {
    let r = 'pending';
    try {
      make().then((v) => { r = `resolved ${v}`; }, (e) => {
        r = `rejected ${e.name}: ${e.message} (${
            e.constructor === DOMException ? 'this realm' : 'another realm'})`;
      });
    } catch (e) {
      r = `threw ${e.name}`;
    }
    await Promise.resolve();
    await Promise.resolve();
    record.hasStorageAccess[name] = r;
  };
  await access('top', () => document.hasStorageAccess());
  {
    const f = await addFrame('/child?access');
    await access('frame', () => f.contentDocument.hasStorageAccess());
    f.remove();
  }
  await access('createdDocument', () =>
      document.implementation.createHTMLDocument('').hasStorageAccess());
  await access('parsedDocument', () => new DOMParser()
      .parseFromString('<p>', 'text/html').hasStorageAccess());
  {
    const f = await addFrame('/child?access-removed');
    const d = f.contentDocument;
    f.remove();
    await access('removedFrame', () => d.hasStorageAccess());
  }
  {
    const f = await addFrame('/child?access-old');
    const d = f.contentDocument;
    await navigate(f, '/child?access-new');
    await access('navigatedAway', () => d.hasStorageAccess());
    f.remove();
  }

  // The constructs that a frame's window exposes, once its context has gone:
  // an interface object, an alias, a namespace or a factory function that no
  // script had read is undefined, and stays so, while one that a script read
  // before stays.
  record.interfaceObjects = {};
  const kind = (v) => v === undefined ? 'undefined' : typeof v;
  {
    const f = await addFrame('/child?interfaces-removed');
    const w = f.contentWindow;
    // Reads WritableStream and Blob, and makes the interface object of the
    // writer, which no script reads from the window.
    const writer = new w.WritableStream().getWriter();
    w.Blob;
    const bare = w.eval(
        '() => [typeof Headers, typeof DOMParser, typeof Option].join()');
    const hidden = [];
    w.addEventListener('pagehide', () => hidden.push(kind(w.TextDecoder)));
    f.remove();
    const r = record.interfaceObjects;
    r.pagehide = hidden.join();
    // The bare names of a script of the window's own realm.
    r.bareNames = bare();
    for (const name of [
      'Event', 'URL', 'TextEncoder', 'AbortController', 'TransformStream',
      'Node', 'Window', 'Document', 'webkitURL', 'CSS', 'Image', 'Audio',
      'WritableStreamDefaultWriter', 'WritableStream', 'Blob', 'Promise',
      'Intl', 'WebAssembly',
    ]) {
      r[name] = kind(w[name]);
    }
    r.readAgain = kind(w.Event);
    const d = Object.getOwnPropertyDescriptor(w, 'Request');
    r.descriptor = d ? [
      kind(d.value), d.writable, d.enumerable, d.configurable, 'get' in d,
    ].join() : 'none';
    r.inOperator = 'Response' in w;
    r.ownNames = Object.getOwnPropertyNames(w).includes('Element');
    r.writerConstructor = kind(Object.getPrototypeOf(writer).constructor);
  }
  {
    const f = await addFrame('/child?interfaces-old');
    const w = f.contentWindow;
    const bare = w.eval(
        '() => [typeof Event, typeof CSS, typeof Image, ' +
        'typeof TransformStream].join()');
    const readBefore = w.eval('URL; () => typeof URL');
    await navigate(f, '/child?interfaces-new');
    const r = record.interfaceObjects;
    r.navigatedBareNames = bare();
    r.navigatedReadBefore = readBefore();
    // The WindowProxy, which shows the frame's new window.
    r.navigatedProxy = kind(w.Event);
    f.remove();
  }
  return record;
})()
