// Which realm a frame's objects, errors and callbacks belong to: a node that a
// walker of the page gives of a frame's document, a filter's argument and the
// errors of its lookup, a listener of a frame's realm whose lookup fails, the
// incumbent of a promise job that no script of the page runs and of a bound
// function that queueMicrotask() queued, a frame as a named item of its
// parent's document, reportError() called on a frame's window, the window,
// self and frames of a removed frame's window, the promises, chunks and
// errors of streams made with another realm's constructor or methods, and
// import.meta.resolve() once its frame has gone.
// It runs in a top-level page at an HTTP origin, on the server of
// tests/test_page_frames.py, and gives a promise of what each case saw, which
// that test compares with what Chrome 157 gave for it, with the page's origin
// and URL taken out.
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
  const plain = (text) => String(text).split(location.origin).join('ORIGIN');
  const named = (url) => (url === location.href ? 'PAGE' : plain(url));
  const loaded = (frame) =>
    new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}));
  // A frame of srcdoc markup, once it has loaded.
  const frameOf = async (markup = '<!doctype html><p>x') => {
    const frame = document.createElement('iframe');
    frame.srcdoc = markup;
    document.body.appendChild(frame);
    await loaded(frame);
    return frame;
  };
  // Which of the windows an object belongs to.
  const realmOf = (value, windows) => {
    if (value === null || (typeof value !== 'object' && typeof value !== 'function')) {
      return value === null ? 'null' : typeof value;
    }
    for (const [name, w] of Object.entries(windows)) {
      if (value instanceof w.Object) return name;
    }
    return 'other';
  };

  // A walker of the page over a frame's document gives its nodes in the
  // frame's realm, those that its parser made among them, and the page's own
  // in the page's; over a removed frame's document, in the page's realm.
  await caseOf('walkerNodes', async () => {
    const frame = await frameOf('<!doctype html><p>x</p>');
    const w = {top: window, frame: frame.contentWindow};
    const walker = document.createTreeWalker(frame.contentDocument, NodeFilter.SHOW_ELEMENT);
    const first = walker.nextNode();
    walker.nextNode();
    walker.nextNode();
    const p = walker.nextNode();
    const iterator = document.createNodeIterator(frame.contentDocument.body);
    const body = iterator.nextNode();
    const text = iterator.nextNode() && iterator.nextNode();
    const own = document.createTreeWalker(document.body).firstChild();
    const r = {
      first: [first.nodeName, realmOf(first, w)],
      current: realmOf(walker.currentNode, w),
      p: [p.nodeName, realmOf(p, w)],
      root: realmOf(walker.root, w),
      iterator: [body.nodeName, realmOf(body, w), realmOf(text, w), realmOf(iterator.referenceNode, w)],
      own: realmOf(own, w),
    };
    frame.remove();
    return r;
  });
  await caseOf('walkerOfRemovedFrame', async () => {
    const frame = await frameOf('<!doctype html><p>x</p>');
    const w = {top: window, frame: frame.contentWindow};
    const doc = frame.contentDocument;
    const walker = document.createTreeWalker(doc);
    const created = frame.contentDocument.implementation.createHTMLDocument('');
    created.body.appendChild(created.createElement('p'));
    const createdWalker = document.createTreeWalker(created.body);
    const createdFirst = createdWalker.firstChild();
    const laterWalker = document.createTreeWalker(created);
    let filterCalls = 0;
    const countingWalker = document.createTreeWalker(created, NodeFilter.SHOW_ELEMENT, {
      acceptNode() {
        ++filterCalls;
        return NodeFilter.FILTER_ACCEPT;
      },
    });
    frame.remove();
    const current = walker.currentNode;
    const next = walker.nextNode();
    const later = laterWalker.nextNode();
    const counted = countingWalker.nextNode();
    return {
      countingAfterRemoval: [
        counted === null ? 'null' : counted.nodeName,
        filterCalls,
        countingWalker.currentNode === null ? 'null' : countingWalker.currentNode.nodeName,
      ],
      current: [current.nodeName, realmOf(current, w)],
      next: [next.nodeName, realmOf(next, w)],
      createdBeforeRemoval: [createdFirst.nodeName, realmOf(createdFirst, w)],
      createdAfterRemoval: later === null ? 'null' : [later.nodeName, realmOf(later, w)],
    };
  });
  // A document that the page's cloneNode() copies of a frame's document
  // shares that document's realm.
  await caseOf('walkerOfClonedDocument', async () => {
    const frame = await frameOf('<!doctype html><p>x</p>');
    const f = frame.contentWindow;
    const w = {top: window, frame: f};
    const clone = Node.prototype.cloneNode.call(frame.contentDocument, true);
    const ofFrame = f.document.createTreeWalker(clone, NodeFilter.SHOW_ELEMENT).nextNode();
    const again = Node.prototype.cloneNode.call(frame.contentDocument, true);
    const ofPage = document.createTreeWalker(again, NodeFilter.SHOW_ELEMENT).nextNode();
    const r = {clone: realmOf(clone, w), ofFrame: realmOf(ofFrame, w), ofPage: realmOf(ofPage, w)};
    frame.remove();
    return r;
  });
  // The contents of a frame's template, which the page's getter reads first,
  // share the frame document's realm.
  await caseOf('walkerOfTemplateContents', async () => {
    const frame = await frameOf('<!doctype html><template><p>x</p></template>');
    const f = frame.contentWindow;
    const w = {top: window, frame: f};
    const content = Object.getOwnPropertyDescriptor(HTMLTemplateElement.prototype, 'content').get.call(
      frame.contentDocument.querySelector('template'),
    );
    const p = f.document.createTreeWalker(content, NodeFilter.SHOW_ELEMENT).nextNode();
    const r = {content: realmOf(content, w), p: [p.nodeName, realmOf(p, w)]};
    frame.remove();
    return r;
  });
  // A filter of the page gets the frame's nodes in the frame's realm.
  await caseOf('filterArgument', async () => {
    const frame = await frameOf('<!doctype html><p>x</p>');
    const w = {top: window, frame: frame.contentWindow};
    const seen = [];
    const walker = document.createTreeWalker(frame.contentDocument.body, NodeFilter.SHOW_ELEMENT, {
      acceptNode(node) {
        seen.push([node.nodeName, realmOf(node, w)]);
        return NodeFilter.FILTER_ACCEPT;
      },
    });
    walker.nextNode();
    frame.remove();
    return seen;
  });
  // A filter of a frame's realm whose call fails throws in the frame's realm,
  // as itself.
  await caseOf('filterOfFrameRealm', async () => {
    const frame = await frameOf();
    const f = frame.contentWindow;
    const w = {top: window, frame: f};
    const revoked = (target) => {
      const {proxy, revoke} = f.Proxy.revocable(target, {});
      revoke();
      return proxy;
    };
    const ownRevoked = () => {
      const {proxy, revoke} = Proxy.revocable(() => {}, {});
      revoke();
      return proxy;
    };
    const filters = {
      noAcceptNode: new f.Object(),
      notCallable: Object.assign(new f.Object(), {acceptNode: {}}),
      revokedAcceptNode: Object.assign(new f.Object(), {acceptNode: ownRevoked()}),
      revokedObject: revoked({}),
      revokedFunction: revoked(() => {}),
    };
    const r = {};
    for (const [name, filter] of Object.entries(filters)) {
      const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_ELEMENT, filter);
      try {
        walker.firstChild();
        r[name] = 'returned';
      } catch (e) {
        r[name] = [realmOf(e, w), e.name];
      }
    }
    frame.remove();
    return r;
  });
  // A listener of a frame's realm whose lookup or call fails: where its error
  // is reported, if anywhere.
  await caseOf('listenerOfFrameRealm', async () => {
    const frame = await frameOf();
    const f = frame.contentWindow;
    const w = {top: window, frame: f};
    const ownRevoked = () => {
      const {proxy, revoke} = Proxy.revocable(() => {}, {});
      revoke();
      return proxy;
    };
    const revoked = (target) => {
      const {proxy, revoke} = f.Proxy.revocable(target, {});
      revoke();
      return proxy;
    };
    const listeners = {
      noHandleEvent: new f.Object(),
      notCallable: Object.assign(new f.Object(), {handleEvent: {}}),
      revokedHandleEvent: Object.assign(new f.Object(), {handleEvent: ownRevoked()}),
      revokedObject: revoked({}),
      revokedFunction: revoked(() => {}),
    };
    const r = {};
    for (const [name, listener] of Object.entries(listeners)) {
      const reported = [];
      const onTop = (e) => {
        reported.push(['top', realmOf(e.error, w)]);
        e.preventDefault();
      };
      const onFrame = (e) => {
        reported.push(['frame', realmOf(e.error, w)]);
        e.preventDefault();
      };
      window.addEventListener('error', onTop);
      f.addEventListener('error', onFrame);
      const target = new EventTarget();
      target.addEventListener('foo', listener);
      const result = target.dispatchEvent(new Event('foo'));
      window.removeEventListener('error', onTop);
      f.removeEventListener('error', onFrame);
      r[name] = [result, reported];
    }
    frame.remove();
    return r;
  });
  // A promise job that calls a bound postMessage, with no script of the page
  // on the stack, takes the incumbent that the callback which ran before it
  // backed up: the page that set the timer, or that added the listener. A
  // bound postMessage that queueMicrotask() queued takes the incumbent of the
  // call that queued it: the frame whose timer or function queued it, or the
  // page.
  await caseOf('promiseJobIncumbent', async () => {
    const holder = await frameOf(
      '<!doctype html><iframe id=r srcdoc="<p>r"></iframe><iframe id=c srcdoc="<p>c"></iframe><script>' +
        "const r = document.querySelector('#r');" +
        "const c = document.querySelector('#c');" +
        'window.runBound = (promise) => promise.then(c.contentWindow.postMessage.bind(r.contentWindow, "bound", "*"));' +
        '<\/script>');
    await settle(100);
    const h = holder.contentWindow;
    const relevant = h.document.querySelector('#r').contentWindow;
    const current = h.document.querySelector('#c').contentWindow;
    const nameOf = (source) =>
      source === window ? 'top' : source === h ? 'holder' : source === current ? 'current' : source === relevant ? 'relevant' : String(source);
    const sourceOf = async (start) => {
      const got = new Promise((resolve) => relevant.addEventListener('message', (e) => resolve(nameOf(e.source)), {once: true}));
      start();
      return Promise.race([got, settle(1000).then(() => 'none')]);
    };
    const timer = await sourceOf(() => setTimeout(() => h.runBound(Promise.resolve())));
    const listener = await sourceOf(() => {
      const onMessage = (e) => {
        if (e.data !== 'go') return;
        removeEventListener('message', onMessage);
        h.runBound(Promise.resolve());
      };
      addEventListener('message', onMessage);
      postMessage('go', '*');
    });
    const dialogClose = await sourceOf(() => {
      const dialog = document.createElement('dialog');
      document.body.appendChild(dialog);
      h.eval('(d) => d.addEventListener("close", () => runBound(Promise.resolve()), {once: true})')(dialog);
      dialog.showModal();
      dialog.close();
      setTimeout(() => dialog.remove(), 500);
    });
    const microtaskOfFrameTimer = await sourceOf(() =>
      current.eval('(target) => setTimeout(() => queueMicrotask(target.postMessage.bind(target, "q", "*")))')(relevant));
    const microtaskOfFrame = await sourceOf(() =>
      current.eval('(target) => queueMicrotask(target.postMessage.bind(target, "q", "*"))')(relevant));
    const microtaskOfPage = await sourceOf(() => queueMicrotask(current.postMessage.bind(relevant, 'q', '*')));
    holder.remove();
    return {timer, listener, dialogClose, microtaskOfFrameTimer, microtaskOfFrame, microtaskOfPage};
  });
  // A bound postMessage that a timer calls takes the incumbent of the call
  // that set the timer, whichever window's timer it is.
  await caseOf('timerIncumbent', async () => {
    const frame = await frameOf();
    const w = frame.contentWindow;
    const sourceOf = (start) => {
      const got = new Promise((resolve) =>
        addEventListener('message', (e) => resolve(e.source === window ? 'top' : e.source === w ? 'frame' : String(e.source)), {once: true}));
      start();
      return Promise.race([got, settle(1000).then(() => 'none')]);
    };
    const pageSetsFramesTimer = await sourceOf(() => w.setTimeout(postMessage.bind(window, 't', '*')));
    const frameSetsPagesTimer = await sourceOf(() => w.eval('(t) => t.setTimeout(t.postMessage.bind(t, "t", "*"))')(window));
    frame.remove();
    return {pageSetsFramesTimer, frameSetsPagesTimer};
  });
  // A frame is a named item of its parent's document as its window.
  await caseOf('namedFrame', async () => {
    const frame = await frameOf();
    frame.name = 'realmNamedFrame';
    const r = {window: document.realmNamedFrame === frame.contentWindow};
    frame.name = '73';
    r.indexLike = document[73] === frame.contentWindow;
    r.renamed = typeof document.realmNamedFrame;
    frame.removeAttribute('name');
    r.removed = typeof document[73];
    const img = document.createElement('img');
    img.name = 'realmNamedFrame';
    document.body.appendChild(img);
    r.img = document.realmNamedFrame === img;
    frame.name = 'realmNamedFrame';
    r.both = String(document.realmNamedFrame);
    img.remove();
    frame.remove();
    return r;
  });
  // reportError() fires the error event of the window that it is called on.
  await caseOf('reportErrorOfFrame', async () => {
    const frame = await frameOf();
    const f = frame.contentWindow;
    const fired = [];
    const onTop = (e) => {
      fired.push('top');
      e.preventDefault();
    };
    const onFrame = (e) => {
      fired.push(['frame', e.error && e.error.message]);
      e.preventDefault();
    };
    window.addEventListener('error', onTop);
    f.addEventListener('error', onFrame);
    window.reportError.call(f, new TypeError('to frame'));
    f.reportError.call(window, new TypeError('to top'));
    frame.remove();
    window.reportError.call(f, new TypeError('to removed'));
    window.removeEventListener('error', onTop);
    return fired;
  });
  // A removed frame's window keeps its window, self and frames for a script
  // that reads them, which V8 reads from its global proxy, but its getters
  // give null.
  await caseOf('removedFrameWindow', async () => {
    const frame = await frameOf();
    const f = frame.contentWindow;
    const kind = (v) => (v === null ? 'null' : v === f ? 'itself' : typeof v);
    const getter = (name) => Object.getOwnPropertyDescriptor(f, name).get;
    const names = ['window', 'self', 'frames'];
    const before = names.map((name) => [kind(f[name]), kind(getter(name).call(f))]);
    frame.remove();
    const after = names.map((name) => [kind(f[name]), kind(Reflect.get(f, name)), kind(f.eval(name)), kind(getter(name).call(f))]);
    return {before, after, top: kind(f.top), parent: kind(f.parent), getterPrototype: 'prototype' in getter('window')};
  });
  // Streams of another realm's constructor, called with a third realm's
  // methods: their promises, chunks and errors.
  await caseOf('streams', async () => {
    const ctorFrame = await frameOf();
    const methodFrame = await frameOf();
    const ctor = ctorFrame.contentWindow;
    const method = methodFrame.contentWindow;
    const w = {top: window, ctor, method};
    const read = method.ReadableStream.prototype.getReader.call(new method.ReadableStream()).constructor.prototype.read;
    const write = method.WritableStream.prototype.getWriter.call(new method.WritableStream()).constructor.prototype.write;
    const r = {};
    {
      const s = new ctor.TextDecoderStream();
      const pending = read.call(s.readable.getReader());
      await settle(10);
      const written = write.call(s.writable.getWriter(), {});
      const out = {write: realmOf(written, w)};
      try {
        await written;
      } catch (e) {
        out.writeError = realmOf(e, w);
      }
      try {
        await pending;
      } catch (e) {
        out.readError = realmOf(e, w);
      }
      r.decoderWrongTypeWithRead = out;
    }
    {
      const s = new ctor.TextDecoderStream();
      const written = write.call(s.writable.getWriter(), {});
      const reading = read.call(s.readable.getReader());
      const out = {write: realmOf(written, w), read: realmOf(reading, w)};
      try {
        await written;
      } catch (e) {
        out.writeError = realmOf(e, w);
      }
      try {
        await reading;
      } catch (e) {
        out.readError = realmOf(e, w);
      }
      r.decoderWrongType = out;
    }
    {
      const s = new ctor.TextEncoderStream();
      const written = write.call(s.writable.getWriter(), 'A');
      const reading = read.call(s.readable.getReader());
      const result = await reading;
      await written;
      r.encoderOutput = {
        read: realmOf(reading, w),
        result: realmOf(result, w),
        chunk: result.value instanceof ctor.Uint8Array ? 'ctor' : result.value instanceof method.Uint8Array ? 'method' : 'other',
      };
    }
    {
      const s = new ctor.TextDecoderStream();
      const reading = read.call(s.readable.getReader());
      write.call(s.writable.getWriter(), new Uint8Array([65]));
      const result = await reading;
      r.decoderOutput = [realmOf(result, w), result.value];
    }
    {
      const reader = new ctor.ReadableStreamDefaultReader(new ReadableStream());
      r.cancel = realmOf(ReadableStreamDefaultReader.prototype.cancel.call(reader), w);
    }
    {
      const writer = method.WritableStream.prototype.getWriter.call(new ctor.WritableStream());
      r.writer = [realmOf(writer, w), realmOf(writer.ready, w), realmOf(writer.closed, w)];
    }
    {
      const response = new ctor.Response('{"a":1}');
      const promise = method.Response.prototype.json.call(response);
      r.json = [realmOf(promise, w), realmOf(await promise, w)];
    }
    {
      const writer = new ctor.WritableStream().getWriter();
      writer.releaseLock();
      const promise = write.call(writer, 1);
      let error;
      try {
        await promise;
      } catch (e) {
        error = e;
      }
      r.releasedWriter = [realmOf(promise, w), realmOf(error, w)];
    }
    ctorFrame.remove();
    methodFrame.remove();
    return r;
  });
  // A write that waits on a transformer whose realm has gone never settles,
  // and the read that would run it rejects, and a reader of another realm
  // gets results of its own realm, with chunks of the transformer's.
  await caseOf('streamRealms', async () => {
    const outcome = (promise) =>
      Promise.race([
        promise.then(
          () => 'fulfilled',
          (e) => `rejected ${e && e.name}: ${e && e.message}`,
        ),
        settle(500).then(() => 'pending'),
      ]);
    const r = {};
    {
      const frame = await frameOf();
      const s = new frame.contentWindow.TextEncoderStream();
      const writer = s.writable.getWriter();
      const reader = s.readable.getReader();
      const written = writer.write('a');
      frame.remove();
      const reading = reader.read();
      r.queuedWriteAfterRemoval = [await outcome(written), await outcome(reading)];
    }
    {
      const frame = await frameOf();
      const w = {top: window, frame: frame.contentWindow};
      const s = new frame.contentWindow.TextEncoderStream();
      const reader = new ReadableStreamDefaultReader(s.readable);
      const reading = reader.read();
      s.writable.getWriter().write('a');
      const result = await reading;
      r.readerOfPage = [realmOf(reading, w), realmOf(result, w), realmOf(result.value, w)];
      frame.remove();
    }
    return r;
  });
  // A read's result is of the reader's realm for a chunk, and of the realm of
  // the call that closes the stream for its end.
  await caseOf('readResultRealms', async () => {
    const frame = await frameOf();
    const f = frame.contentWindow;
    const w = {top: window, frame: f};
    let controller;
    const stream = new ReadableStream({start(c) { controller = c; }});
    const reader = f.ReadableStream.prototype.getReader.call(stream);
    const first = reader.read();
    f.ReadableStreamDefaultController.prototype.enqueue.call(controller, 1);
    const second = reader.read();
    f.ReadableStreamDefaultController.prototype.close.call(controller);
    const r = {reader: realmOf(reader, w), chunk: realmOf(await first, w), end: realmOf(await second, w)};
    frame.remove();
    return r;
  });
  // A constructor called while a member of another realm's receiver runs
  // makes its promises in its own realm.
  await caseOf('constructorWithinMember', async () => {
    const frame = await frameOf();
    const w = {top: window, frame: frame.contentWindow};
    let writer;
    Element.prototype.setAttribute.call(
      frame.contentDocument.body,
      {
        toString() {
          writer = new WritableStreamDefaultWriter(new WritableStream());
          return 'data-x';
        },
      },
      'v',
    );
    const r = [realmOf(writer, w), realmOf(writer.ready, w), realmOf(writer.closed, w)];
    frame.remove();
    return r;
  });
  // An async iterator's next() called while a member of another realm's
  // receiver runs gives a promise of the iterator's realm.
  await caseOf('asyncIteratorWithinMember', async () => {
    const frame = await frameOf();
    const w = {top: window, frame: frame.contentWindow};
    const iterator = new ReadableStream({start(c) { c.enqueue(1); }})[Symbol.asyncIterator]();
    let promise;
    Element.prototype.setAttribute.call(
      frame.contentDocument.body,
      {
        toString() {
          promise = iterator.next();
          return 'data-z';
        },
      },
      'v',
    );
    const f = frame.contentWindow;
    const borrowed = f.ReadableStream.prototype.values.call(new ReadableStream({start(c) { c.enqueue(2); }}));
    const ownNext = Object.getPrototypeOf(new ReadableStream()[Symbol.asyncIterator]()).next;
    const borrowedNext = ownNext.call(borrowed);
    const r = [realmOf(promise, w), realmOf(await promise, w), realmOf(borrowed, w), realmOf(borrowedNext, w)];
    frame.remove();
    return r;
  });
  // import.meta.resolve is of its module's realm, even where its module first
  // reads import.meta while a member of another realm's receiver runs.
  await caseOf('importMetaWithinMember', async () => {
    const frame = await frameOf();
    const w = {top: window, frame: frame.contentWindow};
    window.realmBody = frame.contentDocument.body;
    const evaluated = new Promise((resolve) => (window.realmModuleDone = resolve));
    const script = document.createElement('script');
    script.type = 'module';
    script.textContent =
      'Element.prototype.setAttribute.call(window.realmBody, {toString() { window.realmMetaResolve = import.meta.resolve; return "data-y"; }}, "v"); window.realmModuleDone();';
    document.body.appendChild(script);
    await Promise.race([evaluated, settle(5000)]);
    delete window.realmModuleDone;
    const resolve = window.realmMetaResolve;
    const r = resolve ? realmOf(resolve, w) : 'none';
    delete window.realmMetaResolve;
    delete window.realmBody;
    script.remove();
    frame.remove();
    return r;
  });
  // import.meta.resolve() still resolves once its frame has gone.
  await caseOf('importMetaResolve', async () => {
    const frame = await frameOf('<!doctype html><script type=module>parent.realmResolve = import.meta.resolve;<\/script>');
    await settle(50);
    const resolve = window.realmResolve;
    const before = named(resolve('./x'));
    frame.remove();
    let after;
    try {
      after = named(resolve('./y'));
    } catch (e) {
      after = `threw ${e.name}`;
    }
    delete window.realmResolve;
    return {before, after};
  });

  // An event that the browser fires at a frame's object is of the frame's
  // realm, and one at the page's of the page's, whichever realm's listener
  // hears it first, as a function's or a handler attribute's.
  await caseOf('eventsOfTheTargetsRealm', async () => {
    const frame = await frameOf();
    const w = frame.contentWindow;
    const windows = {top: window, frame: w};
    const heard = (target, type, listener, fire) =>
      new Promise((resolve) => {
        window.realmHeard = (event) => {
          target.removeEventListener(type, listener);
          resolve(realmOf(event, windows));
        };
        target.addEventListener(type, listener);
        fire();
      });
    const ours = (event) => window.realmHeard(event);
    const theirs = w.Function('event', 'parent.realmHeard(event)');
    const seen = {};
    for (const [name, listener] of Object.entries({ours, theirs})) {
      seen[`${name}, their window`] = await heard(w, 'message', listener, () => w.postMessage(1, '*'));
      seen[`${name}, our window`] = await heard(window, 'message', listener, () => postMessage(1, '*'));
      seen[`${name}, their form`] = await heard(w.document.body.appendChild(w.document.createElement('form')), 'reset',
        listener, () => w.document.querySelector('form:last-of-type').reset());
      seen[`${name}, our request`] = await new Promise((resolve) => {
        window.realmHeard = (event) => resolve(realmOf(event, windows));
        const request = new XMLHttpRequest();
        request.onloadend = listener;
        request.open('GET', '/child');
        request.send();
      });
    }
    delete window.realmHeard;
    return seen;
  });
  return record;
})()
