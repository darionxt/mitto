// Frames whose window.stop() stops their loading, as Blink's
// LocalDOMWindow::stop() runs FrameLoader::StopAllLoaders(): a navigation that
// waits, at the frame or at one of its frames, a document whose parse a script
// stops, one whose load waits for an image, an XMLHttpRequest, a fetch() and an
// EventSource that wait, the Navigation API's navigations, to another document
// and intercepted, a javascript: URL and an about:blank that wait, a
// document.open() after a stop, a stop with nothing to stop, a frame whose
// src is about:blank with a fragment, a frame of another site, a keepalive
// fetch(), XMLHttpRequests of a data: and a blob: URL, a traversal whose
// response waits, a parent whose load waits only for the frame that stops, an
// XMLHttpRequest that stops its window as its response comes, fetches that an
// EventSource's error listener starts as the stop runs, and the timing of a
// keepalive fetch(). It runs in a top-level page at an HTTP
// origin, on the server of tests/test_page_frames.py, and gives a promise of
// what each case saw, which that test compares with what Chrome 157 gave for
// it, with the page's origin and URL taken out.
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
  // A URL, the page's own as PAGE, whose path differs between servers.
  const named = (url) => (url === location.href ? 'PAGE' : plain(url));
  // A frame that counts its load events, which the caller appends.
  const counted = (src) => {
    const element = document.createElement('iframe');
    element.loads = 0;
    element.addEventListener('load', () => ++element.loads);
    if (src !== null) {
      element.src = src;
    }
    return element;
  };
  // Resolves once the frame has had `count` load events, or with how many it had after `ms`.
  const loads = (element, count = 1, ms = 3000) => new Promise((resolve) => {
    const start = Date.now();
    const check = () => {
      if (element.loads >= count) {
        resolve('loaded');
      } else if (Date.now() - start > ms) {
        resolve(`${element.loads} loads`);
      } else {
        setTimeout(check, 20);
      }
    };
    check();
  });
  // What a frame's document is: its URL, origin, body, character set and state, and whether its window keeps the
  // marker that a case set on the window before.
  const state = (element) => {
    const w = element.contentWindow;
    const d = element.contentDocument;
    if (!d) {
      return 'no document';
    }
    return [named(d.URL), plain(w.origin), d.body ? d.body.innerHTML : null, d.characterSet, d.readyState,
      w.marker === 1, element.loads];
  };
  // The frame's entries in its Navigation API and the tab's history length.
  const entries = (element) => {
    const navigation = element.contentWindow.navigation;
    return [navigation.entries().map((e) => plain(e.url)), navigation.currentEntry.index, history.length];
  };

  await caseOf('navigation', async () => {
    // A navigation of the frame that waits for its response.
    const element = counted('/child?stop-nav');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    w.location.href = '/slow?stop-nav';
    w.stop();
    await settle(800);
    const seen = [state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('childNavigation', async () => {
    // A navigation of a frame of the frame, which the frame's stop() stops too.
    const element = counted('/child?stop-outer');
    document.body.append(element);
    await loads(element, 1);
    const d = element.contentDocument;
    const inner = d.createElement('iframe');
    inner.src = '/child?stop-inner';
    const innerLoaded = new Promise((resolve) => inner.addEventListener('load', resolve, {once: true}));
    d.body.append(inner);
    await innerLoaded;
    inner.contentWindow.location.href = '/slow?stop-inner-next';
    element.contentWindow.stop();
    await settle(800);
    const seen = [named(inner.contentWindow.location.href), state(element)];
    element.remove();
    return seen;
  });

  await caseOf('parse', async () => {
    // A document whose script stops it as it parses: the rest of its markup, its DOMContentLoaded, its load and its
    // pageshow.
    window.stopHeard = [];
    const element = counted(null);
    element.srcdoc = '<p>before</p><script>' +
      'for (const type of ["DOMContentLoaded", "load", "pageshow"]) addEventListener(type, () => parent.stopHeard.push(type));' +
      ' document.addEventListener("readystatechange", () => parent.stopHeard.push(document.readyState));' +
      ' parent.stopHeard.push("before " + document.readyState); window.stop();' +
      ' parent.stopHeard.push("after " + document.readyState);<\/script><p>after</p>';
    document.body.append(element);
    await settle(800);
    const seen = [window.stopHeard.slice(), state(element), element.contentDocument.body ?
      element.contentDocument.body.innerHTML : null];
    element.remove();
    return seen;
  });

  await caseOf('image', async () => {
    // A document whose load waits for an image when its parent stops it.
    window.stopHeard = [];
    const element = counted(null);
    element.srcdoc = '<img src="/slow?stop-img" onload="parent.stopHeard.push(\'img load\')"' +
      ' onerror="parent.stopHeard.push(\'img error\')"><script>' +
      'for (const type of ["load", "pageshow"]) addEventListener(type, () => parent.stopHeard.push(type));' +
      ' document.addEventListener("readystatechange", () => parent.stopHeard.push(document.readyState));<\/script>';
    document.body.append(element);
    const start = Date.now();
    while (Date.now() - start < 2000 && !(element.contentDocument && element.contentDocument.URL === 'about:srcdoc' &&
      element.contentDocument.readyState === 'interactive')) {
      await settle(5);
    }
    window.stopHeard.push('stop');
    element.contentWindow.stop();
    window.stopHeard.push('stopped ' + element.contentDocument.readyState);
    await settle(800);
    const seen = [window.stopHeard.slice(), state(element)];
    element.remove();
    return seen;
  });

  await caseOf('xhr', async () => {
    // An XMLHttpRequest of the frame's window that waits for its response.
    const element = counted('/child?stop-xhr');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    const request = new w.XMLHttpRequest();
    for (const type of ['readystatechange', 'abort', 'error', 'load', 'loadend', 'timeout']) {
      request.addEventListener(type, () => heard.push([type, request.readyState, request.status]));
    }
    request.open('GET', '/slow?stop-xhr');
    request.send();
    heard.push('stop');
    w.stop();
    heard.push('stopped');
    await settle(800);
    const seen = [heard, request.readyState, request.status, request.responseText];
    element.remove();
    return seen;
  });

  await caseOf('fetch', async () => {
    // A fetch() of the frame's window that waits for its response.
    const element = counted('/child?stop-fetch');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const fetched = w.fetch('/slow?stop-fetch').then((r) => r.text()).then((t) => `text ${t.length > 0}`,
      (e) => `rejected ${e.name}: ${e.message}`);
    w.stop();
    const seen = await Promise.race([fetched, settle(1500).then(() => 'pending')]);
    element.remove();
    return seen;
  });

  await caseOf('eventSource', async () => {
    // An EventSource of the frame's window whose request waits for its response.
    const element = counted('/child?stop-es');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    const source = new w.EventSource('/events?stop-es');
    for (const type of ['open', 'message', 'error']) {
      source.addEventListener(type, () => heard.push([type, source.readyState]));
    }
    await settle(50);
    heard.push(['before', source.readyState]);
    w.stop();
    heard.push(['stopped', source.readyState]);
    await settle(800);
    heard.push(['later', source.readyState]);
    source.close();
    element.remove();
    return heard;
  });

  await caseOf('navigationApi', async () => {
    // A navigation that navigation.navigate() started and that waits for its response.
    const element = counted('/child?stop-api');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    w.navigation.addEventListener('navigateerror', (e) => heard.push(['navigateerror', e.error && e.error.name]));
    w.navigation.addEventListener('navigatesuccess', () => heard.push('navigatesuccess'));
    const result = w.navigation.navigate('/slow?stop-api');
    result.committed.then(() => heard.push('committed'), (e) => heard.push(['committed rejected', e.name]));
    result.finished.then(() => heard.push('finished'), (e) => heard.push(['finished rejected', e.name]));
    heard.push('stop');
    w.stop();
    heard.push('stopped');
    await settle(800);
    const seen = [heard, state(element)];
    element.remove();
    return seen;
  });

  await caseOf('navigationApiIntercept', async () => {
    // A navigation within the document whose handler's promise waits.
    const element = counted('/child?stop-intercept');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    w.navigation.addEventListener('navigate', (e) => e.intercept({handler: () => new Promise((r) => setTimeout(r, 300))}));
    w.navigation.addEventListener('navigateerror', (e) => heard.push(['navigateerror', e.error && e.error.name]));
    w.navigation.addEventListener('navigatesuccess', () => heard.push('navigatesuccess'));
    const result = w.navigation.navigate('/child?stop-intercepted');
    result.committed.then(() => heard.push('committed'), (e) => heard.push(['committed rejected', e.name]));
    result.finished.then(() => heard.push('finished'), (e) => heard.push(['finished rejected', e.name]));
    await settle(20);
    heard.push('stop');
    w.stop();
    heard.push('stopped');
    await settle(600);
    const seen = [heard, named(w.location.href)];
    element.remove();
    return seen;
  });

  await caseOf('javascriptUrl', async () => {
    // A javascript: URL that waits.
    const element = counted('/child?stop-js');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    w.location.href = 'javascript:"<p>not stopped</p>"';
    w.stop();
    await settle(500);
    const seen = state(element);
    element.remove();
    return seen;
  });

  await caseOf('aboutBlank', async () => {
    // A navigation to about:blank that waits.
    const element = counted('/child?stop-blank');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    w.location.href = 'about:blank';
    w.stop();
    await settle(500);
    const seen = [state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('openAfterStop', async () => {
    // A document.open() after a stop that came as the document parsed does nothing, from a later task too.
    window.stopHeard = [];
    const element = counted(null);
    element.srcdoc = '<p>Text</p><script>window.stop(); document.open(); parent.stopHeard.push(document.childNodes.length);' +
      ' setTimeout(() => { document.open(); parent.stopHeard.push(document.childNodes.length,' +
      ' document.querySelector("p") && document.querySelector("p").textContent); }, 10);<\/script>';
    document.body.append(element);
    await settle(500);
    const seen = window.stopHeard.slice();
    element.remove();
    return seen;
  });

  await caseOf('nothing', async () => {
    // A stop with nothing to stop.
    window.stopHeard = [];
    const element = counted('/child?stop-nothing');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    for (const type of ['load', 'pageshow', 'pagehide', 'abort']) {
      w.addEventListener(type, () => window.stopHeard.push(type));
    }
    w.document.addEventListener('readystatechange', () => window.stopHeard.push(w.document.readyState));
    w.stop();
    await settle(300);
    const seen = [window.stopHeard.slice(), state(element)];
    element.remove();
    return seen;
  });

  await caseOf('aboutBlankFragment', async () => {
    // A new frame whose src is about:blank with a fragment.
    const element = counted('about:blank#foo');
    document.body.append(element);
    const sync = element.loads;
    await settle(500);
    const seen = [sync, element.loads, named(element.contentWindow.location.href), element.contentDocument.readyState];
    element.remove();
    return seen;
  });

  await caseOf('remoteChild', async () => {
    // A frame of another site under the frame, whose navigation the frame's stop() leaves, as it is in another process.
    const element = counted('/child?stop-remote-outer');
    document.body.append(element);
    await loads(element, 1);
    const other = `http://localhost:${location.port}`;
    const d = element.contentDocument;
    const inner = d.createElement('iframe');
    inner.loads = 0;
    inner.addEventListener('load', () => ++inner.loads);
    inner.src = `${other}/child?stop-remote-inner`;
    d.body.append(inner);
    await loads(inner, 1);
    inner.src = `${other}/slow?stop-remote-next`;
    element.contentWindow.stop();
    await loads(inner, 2, 1500);
    await settle(200);
    const seen = inner.loads;
    element.remove();
    return seen;
  });

  await caseOf('keepaliveFetch', async () => {
    // A keepalive fetch() that waits for its response.
    const element = counted('/child?stop-keepalive');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const fetched = w.fetch('/slow?stop-keepalive', {keepalive: true}).then((r) => r.text()).then(
      (t) => `text ${t.length > 0}`, (e) => `rejected ${e.name}: ${e.message}`);
    w.stop();
    const seen = await Promise.race([fetched, settle(1500).then(() => 'pending')]);
    element.remove();
    return seen;
  });

  await caseOf('localXhr', async () => {
    // XMLHttpRequests of a data: and a blob: URL that wait.
    const element = counted('/child?stop-local');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const blob = URL.createObjectURL(new w.Blob(['blob body']));
    const seen = [];
    for (const url of ['data:text/plain,data%20body', blob]) {
      const heard = [];
      const request = new w.XMLHttpRequest();
      for (const type of ['abort', 'error', 'load', 'loadend']) {
        request.addEventListener(type, () => heard.push([type, request.readyState, request.status]));
      }
      request.open('GET', url);
      request.send();
      w.stop();
      await settle(300);
      seen.push([url === blob ? 'BLOB' : url, heard, request.responseText]);
    }
    URL.revokeObjectURL(blob);
    element.remove();
    return seen;
  });

  await caseOf('traversal', async () => {
    // A traversal of the frame back to an entry whose response waits.
    const element = counted('/slow?stop-trav-a');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = '/child?stop-trav-b';
    await loads(element, 2);
    await settle(100);
    element.contentWindow.history.back();
    await settle(80);
    element.contentWindow.stop();
    await loads(element, 3, 1500);
    await settle(200);
    const seen = [named(element.contentWindow.location.href), element.loads, entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('parentCompletes', async () => {
    // A frame whose load waits only for its frame's navigation, which that frame's stop() ends: whether the frame has
    // loaded as the stop returns.
    window.stopHeard = [];
    const element = counted(null);
    element.srcdoc = '<script>addEventListener("load", () => parent.stopHeard.push("outer load"));<\/script>' +
      '<iframe src="/slow?stop-parent-inner"></iframe>';
    document.body.append(element);
    const start = Date.now();
    while (Date.now() - start < 2000 && !(element.contentDocument && element.contentDocument.URL === 'about:srcdoc' &&
      element.contentDocument.querySelector('iframe'))) {
      await settle(5);
    }
    const d = element.contentDocument;
    window.stopHeard.push('before ' + d.readyState);
    d.querySelector('iframe').contentWindow.stop();
    window.stopHeard.push('after ' + d.readyState);
    await settle(600);
    const seen = [window.stopHeard.slice(), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('localXhrStopsItself', async () => {
    // An XMLHttpRequest of a data: URL whose readystatechange listener stops the window as its response comes.
    const element = counted('/child?stop-local-self');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    const request = new w.XMLHttpRequest();
    request.addEventListener('readystatechange', () => {
      heard.push(['readystatechange', request.readyState]);
      if (request.readyState === 2) {
        w.stop();
        heard.push('stopped');
      }
    });
    for (const type of ['abort', 'error', 'load', 'loadend']) {
      request.addEventListener(type, () => heard.push([type, request.readyState, request.status]));
    }
    request.open('GET', 'data:text/plain,data%20body');
    request.send();
    await settle(400);
    const seen = [heard, request.readyState];
    element.remove();
    return seen;
  });

  await caseOf('startedOnError', async () => {
    // An EventSource whose error listener, which the stop runs, starts a fetch() of a data: URL and one of the
    // server.
    const element = counted('/child?stop-started');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const results = [];
    const source = new w.EventSource('/events?stop-started');
    source.addEventListener('error', () => {
      for (const url of ['data:text/plain,started', '/child?stop-started-later']) {
        results.push(w.fetch(url).then((r) => r.text()).then((t) => `text ${t.length > 0}`,
          (e) => `rejected ${e.name}`));
      }
    }, {once: true});
    await settle(50);
    w.stop();
    const seen = await Promise.race([Promise.all(results), settle(1500).then(() => 'pending')]);
    source.close();
    element.remove();
    return [results.length, seen];
  });

  await caseOf('keepaliveTiming', async () => {
    // The Performance Timeline's entry of a keepalive fetch() that the stop rejects.
    const element = counted('/child?stop-ka-timing');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const url = new URL('/slow?stop-ka-timing', location.href).href;
    w.fetch(url, {keepalive: true}).catch(() => {});
    await settle(50);
    w.stop();
    const now = w.performance.getEntriesByName(url).length;
    await settle(800);
    const seen = [now, w.performance.getEntriesByName(url).length];
    element.remove();
    return seen;
  });

  return record;
})()
