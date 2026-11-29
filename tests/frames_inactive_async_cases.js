// Callbacks of a removed frame, or that a removed frame's script gave, which
// this page's timers, animation frames, idle callbacks, microtasks, tasks,
// mutation observers, locks and iterables call later: which run, and what a
// call that is refused gives, and what a removed frame's streams give. It runs
// in a top-level page at an HTTP origin and gives a promise of what each case
// saw, which tests/test_page_frames.py compares with what Chrome 157 gave for
// it.
(async () => {
  const record = {};
  const frame = () => {
    const element = document.createElement('iframe');
    document.body.appendChild(element);
    return element;
  };
  const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  // What a promise gives within 2 seconds, or that it is still pending.
  const settled = (promise, FrameError) => Promise.race([
    promise.then((value) => ({resolved: value}),
                 (e) => ({rejected: errorOf(e, FrameError)})),
    wait(2000).then(() => ({pending: true})),
  ]);
  const caseOf = async (name, fn) => {
    try {
      record[name] = await fn();
    } catch (e) {
      record[name] = `threw ${e && e.name}: ${e && e.message}`;
    }
  };
  const errorOf = (e, FrameError) => e && [e.name, e.message, e instanceof Error,
                                            !!FrameError && e.constructor === FrameError];
  // A callback of a removed frame's realm that counts its calls in `counter`.
  const frameCallback = (element, counter, key) =>
      element.contentWindow.Function('counter', 'key',
          'return function() { counter[key]++; return 1; };')(counter, key);

  await caseOf('timersOfThisPage', async () => {
    const element = frame();
    const counter = {timeout: 0, interval: 0, raf: 0, idle: 0, microtask: 0};
    setTimeout(frameCallback(element, counter, 'timeout'), 0);
    const interval = setInterval(frameCallback(element, counter, 'interval'), 10);
    requestAnimationFrame(frameCallback(element, counter, 'raf'));
    requestIdleCallback(frameCallback(element, counter, 'idle'));
    queueMicrotask(frameCallback(element, counter, 'microtask'));
    element.remove();
    await wait(300);
    clearInterval(interval);
    return counter;
  });

  await caseOf('timersGivenByRemovedFrame', async () => {
    const element = frame();
    const counter = {timeout: 0, raf: 0, idle: 0, microtask: 0};
    const give = element.contentWindow.Function('w', 'counter', `
        w.setTimeout(() => counter.timeout++, 50);
        w.requestAnimationFrame(() => counter.raf++);
        w.requestIdleCallback(() => counter.idle++);
        w.queueMicrotask(() => counter.microtask++);`);
    give(window, counter);
    element.remove();
    await wait(300);
    return counter;
  });

  await caseOf('ownCallbacksGivenByRemovedFrame', async () => {
    const element = frame();
    const counter = {timeout: 0, raf: 0, idle: 0, microtask: 0};
    const callbacks = {
      timeout: () => counter.timeout++,
      raf: () => counter.raf++,
      idle: () => counter.idle++,
      microtask: () => counter.microtask++,
    };
    const give = element.contentWindow.Function('w', 'c', `
        w.setTimeout(c.timeout, 50);
        w.requestAnimationFrame(c.raf);
        w.requestIdleCallback(c.idle);
        w.queueMicrotask(c.microtask);`);
    give(window, callbacks);
    element.remove();
    await wait(300);
    return counter;
  });

  await caseOf('postTaskGivenByRemovedFrame', async () => {
    const element = frame();
    const counter = {task: 0};
    const post = element.contentWindow.Function('s', 'callback', 'return s.postTask(callback);');
    const promise = post(scheduler, () => { counter.task++; return 1; });
    element.remove();
    return {...await settled(promise), counter};
  });

  await caseOf('observerOfRemovedFrame', async () => {
    const element = frame();
    const w = element.contentWindow;
    const counter = {records: 0};
    const make = w.Function('counter', 'return new MutationObserver(() => { counter.records++; });');
    const observer = make(counter);
    const target = document.createElement('div');
    observer.observe(target, {attributes: true});
    element.remove();
    target.setAttribute('a', '1');
    await wait(0);
    return {records: counter.records, taken: observer.takeRecords().length};
  });

  await caseOf('postTask', async () => {
    const element = frame();
    const FrameError = element.contentWindow.Error;
    const counter = {task: 0};
    const promise = scheduler.postTask(frameCallback(element, counter, 'task'));
    element.remove();
    return {...await settled(promise, FrameError), counter};
  });

  await caseOf('mutationObserver', async () => {
    const element = frame();
    const counter = {records: 0};
    const observer = new MutationObserver(frameCallback(element, counter, 'records'));
    const target = document.createElement('div');
    observer.observe(target, {attributes: true});
    target.setAttribute('a', '1');
    await wait(0);
    const before = counter.records;
    element.remove();
    target.setAttribute('a', '2');
    await wait(0);
    return {before, after: counter.records, pending: observer.takeRecords().length};
  });

  await caseOf('lock', async () => {
    const element = frame();
    const FrameError = element.contentWindow.Error;
    const counter = {granted: 0};
    const callback = frameCallback(element, counter, 'granted');
    element.remove();
    const result = await settled(navigator.locks.request('f1b', callback), FrameError);
    // Whether the lock is free again.
    const free = await settled(navigator.locks.request('f1b', {ifAvailable: true}, (lock) => !!lock));
    return {...result, free, counter};
  });

  await caseOf('forEach', () => {
    const element = frame();
    const FrameError = element.contentWindow.Error;
    const counter = {headers: 0, params: 0};
    const headers = new Headers({a: '1'});
    const params = new URLSearchParams('a=1');
    const callbacks = {
      headers: frameCallback(element, counter, 'headers'),
      params: frameCallback(element, counter, 'params'),
    };
    element.remove();
    const tryIt = (f) => {
      try {
        f();
        return 'returned';
      } catch (e) {
        return errorOf(e, FrameError);
      }
    };
    const result = {
      headers: tryIt(() => headers.forEach(callbacks.headers)),
      params: tryIt(() => params.forEach(callbacks.params)),
    };
    result.counter = counter;
    return result;
  });

  await caseOf('xpathResolver', () => {
    const element = frame();
    const counter = {function: 0, object: 0};
    const make = element.contentWindow.Function('counter', `return [
        () => { counter.function++; return 'urn:x'; },
        {lookupNamespaceURI() { counter.object++; return 'urn:x'; }},
      ];`);
    const [resolverFunction, resolverObject] = make(counter);
    const give = element.contentWindow.Function(
        'doc', 'resolver', 'return doc.createExpression("//x:a", resolver);');
    element.remove();
    const tryIt = (f) => {
      try {
        const result = f();
        return ['returned', result && result.resultType];
      } catch (e) {
        return ['threw', e.name, e.message];
      }
    };
    return {
      function: tryIt(() => document.evaluate('//x:a', document, resolverFunction)),
      object: tryIt(() => document.evaluate('//x:a', document, resolverObject)),
      // This page's resolver, which the removed frame's script gave.
      given: tryIt(() => give(document, () => 'urn:x')),
      counter,
    };
  });

  await caseOf('promiseThen', async () => {
    const element = frame();
    const counter = {then: 0};
    const callback = frameCallback(element, counter, 'then');
    element.remove();
    const result = await settled(Promise.resolve().then(callback));
    return {...result, counter};
  });

  // A removed frame's stream reader and writer, as Blink's streams check their
  // realm's context: what read(), the writer's write() and the stream's own
  // close() give.
  await caseOf('streamsOfRemovedFrame', async () => {
    const element = frame();
    const FrameTypeError = element.contentWindow.TypeError;
    const reader = new element.contentWindow.ReadableStream().getReader();
    const writer = new element.contentWindow.WritableStream().getWriter();
    const stream = new element.contentWindow.WritableStream();
    element.remove();
    const call = (f) => {
      try {
        return settled(f(), FrameTypeError);
      } catch (e) {
        return {threw: errorOf(e, FrameTypeError)};
      }
    };
    return {
      read: await call(() => reader.read()),
      write: await call(() => writer.write('x')),
      streamClose: await call(() => stream.close()),
    };
  });

  return record;
})()
