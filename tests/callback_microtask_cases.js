// When a NodeFilter's call runs microtasks, which tests/test_page_callback_microtasks.py compares with what Chrome 157
// did: once it returns with nothing that runs them around it, as V8ScriptRunner::CallFunction() has it, and not
// inside a script or an event listener, which run them themselves once they return.
(async () => {
  const out = {};
  // Whether a microtask queued before a filter's call ran by the time the call returned.
  const filterRunsMicrotasks = () => {
    let ran = false;
    Promise.resolve().then(() => { ran = true; });
    document.createNodeIterator(document, -1, {acceptNode: () => NodeFilter.FILTER_ACCEPT}).nextNode();
    return ran;
  };
  out.script = filterRunsMicrotasks();
  out.listener = await new Promise((resolve) => {
    const target = new EventTarget();
    target.addEventListener('x', () => resolve(filterRunsMicrotasks()));
    target.dispatchEvent(new Event('x'));
  });
  // A body stream's read that resolves its promise from a networking task, where V8 calls a `then` getter.
  out.read = await fetch('/r?b=hello').then((response) => new Promise((resolve) => {
    Object.prototype.__defineGetter__('then', () => {
      delete Object.prototype.then;
      resolve(filterRunsMicrotasks());
      return undefined;
    });
    response.body.getReader().read();
  }));
  return out;
})()
