// Listeners and callbacks of documents that are not fully active: event
// targets, nodes and windows of a frame that went or navigated away, listeners
// and callbacks whose realm went, a listener that a removed frame's script
// added, a listener that removes the frame during dispatch, and NodeFilters of
// a removed frame. It runs in a top-level page at an HTTP origin and gives a
// promise of what each case saw, which tests/test_page_frames.py compares with
// what Chrome 157 gave for it.
(async () => {
  const record = {};
  // A load that does not come within 5 seconds is recorded as missing.
  const loaded = (element) => new Promise((resolve) => {
    element.addEventListener('load', () => resolve('load'), {once: true});
    setTimeout(() => resolve('no load'), 5000);
  });
  // A frame on its about:blank, whose realm makes the objects of a case.
  const frame = () => {
    const element = document.createElement('iframe');
    document.body.appendChild(element);
    return element;
  };
  const caseOf = async (name, fn) => {
    try {
      record[name] = await fn();
    } catch (e) {
      record[name] = `threw ${e && e.name}: ${e && e.message}`;
    }
  };
  const after = (event, target) => ({
    target: event.target === target,
    currentTarget: event.currentTarget,
    phase: event.eventPhase,
    defaultPrevented: event.defaultPrevented,
  });

  await caseOf('targetOfRemovedFrame', () => {
    const element = frame();
    const target = new element.contentWindow.EventTarget();
    let count = 0;
    target.addEventListener('x', (e) => { count++; e.preventDefault(); });
    const before = target.dispatchEvent(new Event('x', {cancelable: true}));
    const countBefore = count;
    element.remove();
    const event = new Event('x', {cancelable: true});
    const returned = target.dispatchEvent(event);
    return {before, countBefore, returned, count, after: after(event, target)};
  });

  await caseOf('signalOfRemovedFrame', () => {
    const element = frame();
    const controller = new element.contentWindow.AbortController();
    let count = 0;
    controller.signal.addEventListener('abort', () => count++);
    controller.signal.onabort = () => count++;
    element.remove();
    controller.abort();
    return {aborted: controller.signal.aborted, count};
  });

  await caseOf('callbackOfRemovedFrame', () => {
    const element = frame();
    const counter = {function: 0, object: 0, handler: 0};
    const make = element.contentWindow.Function('counter', `return [
        () => { counter.function++; },
        {handleEvent() { counter.object++; }},
        () => { counter.handler++; },
      ];`);
    const [callback, callbackObject, handler] = make(counter);
    const target = new EventTarget();
    target.addEventListener('x', callback);
    target.addEventListener('x', callbackObject);
    const div = document.createElement('div');
    div.onclick = handler;
    target.dispatchEvent(new Event('x'));
    div.dispatchEvent(new Event('click'));
    const before = {...counter};
    element.remove();
    const returned = target.dispatchEvent(new Event('x'));
    div.dispatchEvent(new Event('click'));
    return {before, after: {...counter}, returned};
  });

  await caseOf('addedByRemovedFrame', () => {
    const element = frame();
    const add = element.contentWindow.Function(
        'target', 'callback', 'target.addEventListener("x", callback);');
    const set = element.contentWindow.Function(
        'target', 'callback', 'target.onclick = callback;');
    let listener = 0;
    let handler = 0;
    const target = new EventTarget();
    add(target, () => listener++);
    const div = document.createElement('div');
    set(div, () => handler++);
    target.dispatchEvent(new Event('x'));
    div.dispatchEvent(new Event('click'));
    const before = [listener, handler];
    element.remove();
    target.dispatchEvent(new Event('x'));
    div.dispatchEvent(new Event('click'));
    // A listener added again from this realm runs.
    target.addEventListener('x', () => listener++);
    target.dispatchEvent(new Event('x'));
    return {before, after: [listener, handler]};
  });

  await caseOf('removedDuringDispatch', () => {
    const element = frame();
    const w = element.contentWindow;
    const target = new w.EventTarget();
    const order = [];
    target.addEventListener('x', () => { order.push('first'); element.remove(); });
    target.addEventListener('x', () => order.push('second'));
    const event = new Event('x');
    const returned = target.dispatchEvent(event);
    // The capture phase through a removed frame's document.
    const element2 = frame();
    const doc = element2.contentWindow.document;
    const div = doc.createElement('div');
    doc.body.appendChild(div);
    const order2 = [];
    doc.addEventListener('y', () => { order2.push('capture'); element2.remove(); }, true);
    div.addEventListener('y', () => order2.push('target'));
    doc.addEventListener('y', () => order2.push('bubble'));
    div.dispatchEvent(new Event('y', {bubbles: true}));
    return {order, returned, order2};
  });

  await caseOf('nodesOfRemovedFrame', () => {
    const element = frame();
    const w = element.contentWindow;
    const doc = w.document;
    const div = doc.createElement('div');
    doc.body.appendChild(div);
    const counts = {doc: 0, div: 0, onclick: 0, window: 0};
    doc.addEventListener('click', () => counts.doc++);
    div.addEventListener('click', () => counts.div++);
    div.onclick = () => counts.onclick++;
    w.addEventListener('click', () => counts.window++);
    element.remove();
    const event = new Event('click', {bubbles: true, cancelable: true});
    const returned = div.dispatchEvent(event);
    const windowEvent = new Event('click', {cancelable: true});
    const windowReturned = w.dispatchEvent(windowEvent);
    return {
      counts,
      returned,
      after: after(event, div),
      windowReturned,
      windowAfter: after(windowEvent, w),
    };
  });

  await caseOf('documentNavigatedAway', async () => {
    const element = document.createElement('iframe');
    element.srcdoc = '<p id=a>first</p>';
    const first = loaded(element);
    document.body.appendChild(element);
    await first;
    const oldDocument = element.contentDocument;
    const oldWindow = element.contentWindow;
    const p = oldDocument.getElementById('a');
    const counts = {doc: 0, p: 0};
    oldDocument.addEventListener('x', () => counts.doc++);
    p.addEventListener('x', () => counts.p++);
    const second = loaded(element);
    element.srcdoc = '<p>second</p>';
    const loadResult = await second;
    const returned = p.dispatchEvent(new Event('x', {bubbles: true}));
    oldDocument.dispatchEvent(new Event('x'));
    const result = {load: loadResult, sameWindow: element.contentWindow === oldWindow, counts, returned};
    element.remove();
    return result;
  });

  await caseOf('adoptedDuringDispatch', () => {
    const element = frame();
    const doc = element.contentWindow.document;
    const div = document.createElement('div');
    document.body.appendChild(div);
    const order = [];
    div.addEventListener('x', () => {
      order.push('first');
      doc.body.appendChild(div);
      element.remove();
    });
    div.addEventListener('x', () => order.push('second'));
    const returned = div.dispatchEvent(new Event('x'));
    // Moved back to this document, it has no listeners left.
    document.body.appendChild(div);
    div.dispatchEvent(new Event('x'));
    div.remove();
    return {order, returned};
  });

  await caseOf('markupReplacesHandler', () => {
    const element = frame();
    const set = element.contentWindow.Function(
        'target', 'callback', 'target.onclick = callback;');
    const div = document.createElement('div');
    document.body.appendChild(div);
    window.markupHandlerRan = 0;
    let frameHandler = 0;
    set(div, () => frameHandler++);
    div.setAttribute('onclick', 'window.markupHandlerRan++');
    element.remove();
    div.dispatchEvent(new Event('click'));
    div.remove();
    return {frameHandler, markup: window.markupHandlerRan};
  });

  await caseOf('portMovedToRemovedFrame', async () => {
    const element = frame();
    const w = element.contentWindow;
    const channel = new MessageChannel();
    const port = await new Promise((resolve, reject) => {
      w.addEventListener('message', (e) => resolve(e.ports[0]));
      w.postMessage('port', '*', [channel.port1]);
      setTimeout(() => reject(new Error('no message')), 5000);
    });
    let count = 0;
    port.addEventListener('x', () => count++);
    port.dispatchEvent(new Event('x'));
    const before = count;
    element.remove();
    const returned = port.dispatchEvent(new Event('x'));
    return {before, count, returned};
  });

  await caseOf('documentOfReusedWindow', async () => {
    const element = document.createElement('iframe');
    document.body.appendChild(element);
    const initialDocument = element.contentDocument;
    const body = initialDocument.body;
    let count = 0;
    body.addEventListener('x', () => count++);
    body.dispatchEvent(new Event('x'));
    const before = count;
    const load = loaded(element);
    element.srcdoc = '<p>reuse</p>';
    const loadResult = await load;
    const returned = body.dispatchEvent(new Event('x'));
    const result = {load: loadResult, newDocument: element.contentDocument !== initialDocument, before, count, returned};
    element.remove();
    return result;
  });

  await caseOf('filterOfRemovedFrame', () => {
    const element = frame();
    const w = element.contentWindow;
    const FrameError = w.Error;
    const state = {calls: 0};
    const make = w.Function('state', `return [
        {acceptNode() { state.calls++; return 1; }},
        () => { state.calls++; return 1; },
      ];`);
    const [object, fn] = make(state);
    const iterator = w.document.createNodeIterator(w.document, 0xFFFFFFFF, object);
    const walker = w.document.createTreeWalker(w.document, 0xFFFFFFFF, fn);
    iterator.nextNode();
    walker.firstChild();
    const callsBefore = state.calls;
    element.remove();
    const tryIt = (f) => {
      try {
        const node = f();
        return ['returned', node && node.nodeName];
      } catch (e) {
        return ['threw', e.name, e.message, e instanceof Error,
                e.constructor === FrameError];
      }
    };
    return {
      callsBefore,
      iterator: tryIt(() => iterator.nextNode()),
      walker: tryIt(() => walker.firstChild()),
      calls: state.calls,
    };
  });

  await caseOf('filterGivenByRemovedFrame', () => {
    const element = frame();
    const create = element.contentWindow.Function(
        'doc', 'filter', 'return doc.createTreeWalker(doc.body, 0xFFFFFFFF, filter);');
    const host = document.createElement('div');
    host.innerHTML = '<b></b><i></i>';
    document.body.appendChild(host);
    let calls = 0;
    const walker = create(document, () => { calls++; return 1; });
    walker.firstChild();
    const before = calls;
    element.remove();
    let result;
    try {
      const node = walker.nextSibling();
      result = ['returned', node && node.nodeName];
    } catch (e) {
      result = ['threw', e.name, e.message, e instanceof Error];
    }
    host.remove();
    return {before, result, calls};
  });

  return record;
})()
