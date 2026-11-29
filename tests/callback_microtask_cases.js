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
  // A listener that a native task calls, not the script.
  out.listener = await new Promise((resolve) => {
    const channel = new MessageChannel();
    channel.port1.onmessage = () => resolve(filterRunsMicrotasks());
    channel.port2.postMessage(0);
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
  // What a filter sees in that getter: a filter object's acceptNode is looked up in a scope of its own, which runs
  // them before the call; a function filter has no lookup.
  const seenInGetter = (filter) => fetch('/r?b=hello').then((response) => new Promise((resolve) => {
    Object.prototype.__defineGetter__('then', () => {
      delete Object.prototype.then;
      let ran = false;
      Promise.resolve().then(() => { ran = true; });
      let seen = null;
      const check = () => { seen = ran; return NodeFilter.FILTER_ACCEPT; };
      document.createNodeIterator(document, -1, filter === 'object' ? {acceptNode: check} : check).nextNode();
      // What the filter saw, and what had run once its call returned.
      resolve(`${seen} ${ran}`);
      return undefined;
    });
    response.body.getReader().read();
  }));
  out['read object filter'] = await seenInGetter('object');
  // A filter object whose acceptNode cannot be called throws in its lookup's scope, which then runs nothing.
  out['read filter not callable'] = await fetch('/r?b=hello').then((response) => new Promise((resolve) => {
    Object.prototype.__defineGetter__('then', () => {
      delete Object.prototype.then;
      let ran = false;
      Promise.resolve().then(() => { ran = true; });
      try {
        document.createNodeIterator(document, -1, {acceptNode: 5}).nextNode();
        resolve('no error');
      } catch (error) {
        resolve(`${error.name} ${ran}`);
      }
      return undefined;
    });
    response.body.getReader().read();
  }));
  out['read function filter'] = await seenInGetter('function');
  // A precommit handler, whose call runs them once it returns and holds back those that a filter inside it would run.
  const precommit = (start) => new Promise((resolve) => {
    navigation.addEventListener('navigate', (event) => {
      try {
        event.intercept({precommitHandler() { resolve(filterRunsMicrotasks()); }});
      } catch (error) {
        resolve(`${error.name}: ${error.message}`);
      }
    }, {once: true});
    start();
  });
  history.pushState(null, '', '#a');
  out['precommit back'] = await precommit(() => history.back());
  await new Promise((resolve) => setTimeout(resolve, 50));
  out['precommit push'] = await precommit(() => navigation.navigate('#b'));
  return out;
})()
