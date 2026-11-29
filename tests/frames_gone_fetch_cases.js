// What becomes of a frame's fetches, its body reads and its XMLHttpRequest when the frame goes with them in flight,
// which tests/test_page_frame_gone_fetches.py compares with what Chrome 157 did. A frame that is removed stops its
// loading while its window's context still runs, so a fetch() rejects, of a data: or blob: URL too, a text() rejects
// and a pending read() rejects, and a keepalive fetch() rejects while its request goes on, as does one that takes a
// preload in flight. A navigation that replaces the frame's window lets them go unanswered, and one that keeps it fails
// those that went to the network. The server holds /held?id=N, and the second half of /slow?id=N, until /release?id=N
// comes, and then redirects /held?id=N&redirect to /after?id=N.
(async () => {
  const out = {};
  const wait = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const show = (value) => typeof value === 'object' && value !== null && 'done' in value
    ? JSON.stringify([value.done, value.value && String.fromCharCode(...value.value)])
    : String(value);
  const settle = (promise) => Promise.race([
    Promise.resolve(promise).then(
      (value) => ['fulfilled', show(value)],
      (error) => ['rejected', error instanceof Error ? `${error.name}: ${error.message}` : String(error)]),
    wait(1000).then(() => ['pending']),
  ]);
  const frame = async (doc = document, src = '/blank') => {
    const element = doc.createElement('iframe');
    element.src = src;
    await new Promise((resolve) => { element.onload = resolve; doc.body.append(element); });
    return element;
  };
  const loaded = (element) => new Promise((resolve) => element.onload = resolve);
  const seen = () => fetch('/seen').then((response) => response.json());
  const came = async (path) => {
    for (let i = 0; i < 150; i++) {
      if ((await seen()).includes(path)) return;
      await wait(20);
    }
    throw new Error(`${path} never came`);
  };
  const release = (id) => fetch(`/release?id=${id}`);

  // Both requests redirect once let go: only the keepalive one, which goes on without its frame, gets there.
  {
    const element = await frame();
    const fetched = element.contentWindow.fetch('/held?id=1&redirect');
    await came('/held?id=1&redirect');
    element.remove();
    out['fetch() in flight, frame removed'] = [await settle(fetched)];
    await release(1);
    out['fetch() in flight, frame removed'].push(await settle(fetched));
  }
  {
    const element = await frame();
    const fetched = element.contentWindow.fetch('/held?id=2&redirect', {keepalive: true});
    await came('/held?id=2&redirect');
    element.remove();
    out['keepalive fetch() in flight, frame removed'] = [await settle(fetched)];
    await release(2);
    out['keepalive fetch() in flight, frame removed'].push(await settle(fetched));
    await came('/after?id=2');
    const paths = await seen();
    out['redirects followed after the frame went'] =
      ['/after?id=1', '/after?id=2'].filter((path) => paths.includes(path));
  }
  // A fetch() that takes what a link preload loads, which is still in flight.
  {
    const element = await frame();
    const link = element.contentDocument.createElement('link');
    link.rel = 'preload';
    link.as = 'fetch';
    link.crossOrigin = 'anonymous';
    link.href = '/held?id=11';
    element.contentDocument.head.append(link);
    await came('/held?id=11');
    const fetched = element.contentWindow.fetch('/held?id=11');
    await wait(100);
    element.remove();
    out['fetch() of an in-flight preload, frame removed'] = await settle(fetched);
    await release(11);
  }
  {
    const element = await frame();
    const realm = element.contentWindow;
    const blob = realm.URL.createObjectURL(new realm.Blob(['b']));
    const fetched = [realm.fetch('data:,d'), realm.fetch(blob)];
    element.remove();
    out['data: and blob: fetch() pending, frame removed'] = [await settle(fetched[0]), await settle(fetched[1])];
  }
  {
    const element = await frame();
    const inner = await frame(element.contentDocument, '/blank?inner');
    const fetched = inner.contentWindow.fetch('/held?id=3');
    await came('/held?id=3');
    element.remove();
    out['fetch() in flight, parent frame removed'] = await settle(fetched);
    await release(3);
  }
  {
    const element = await frame();
    const fetched = element.contentWindow.fetch('/held?id=4');
    await came('/held?id=4');
    const navigated = loaded(element);
    element.src = '/blank?next';
    await navigated;
    out['fetch() in flight, frame navigated'] = [await settle(fetched)];
    await release(4);
    out['fetch() in flight, frame navigated'].push(await settle(fetched));
  }
  // A frame appended with no URL commits about:blank at once, whose window a srcdoc then replaces.
  {
    const element = document.createElement('iframe');
    document.body.append(element);
    const array = element.contentWindow.Array;
    const fetched = element.contentWindow.fetch('/held?id=5');
    await came('/held?id=5');
    const navigated = loaded(element);
    element.srcdoc = '<body>s';
    await navigated;
    out['fetch() in flight, window replaced by a srcdoc'] =
      [element.contentWindow.Array === array, await settle(fetched)];
    await release(5);
  }
  // A fetch of the initial empty document, whose window its first srcdoc keeps, which may commit before the request
  // gets to the server.
  {
    const element = document.createElement('iframe');
    element.srcdoc = '<body>s';
    const navigated = loaded(element);
    document.body.append(element);
    const array = element.contentWindow.Array;
    const fetched = element.contentWindow.fetch('/held?id=10');
    await Promise.race([navigated, wait(3000)]);
    out['fetch() in flight, window kept by a srcdoc'] = [element.contentWindow.Array === array, await settle(fetched)];
    await release(10);
  }
  {
    const element = await frame();
    const response = await element.contentWindow.fetch('/slow?id=6');
    const text = response.text();
    element.remove();
    out['text() in flight, frame removed'] = [await settle(text)];
    await release(6);
    out['text() in flight, frame removed'].push(await settle(text));
  }
  {
    const element = await frame();
    const response = await element.contentWindow.fetch('/slow?id=7');
    const reader = response.body.getReader();
    const first = await settle(reader.read());
    const second = reader.read();
    element.remove();
    out['read() pending, frame removed'] = [first, await settle(second)];
    await release(7);
  }
  {
    const element = await frame();
    const response = await element.contentWindow.fetch('/slow?id=8');
    const bytes = response.arrayBuffer();
    const navigated = loaded(element);
    element.src = '/blank?next8';
    await navigated;
    out['arrayBuffer() in flight, frame navigated'] = await settle(bytes);
    await release(8);
  }
  // The loading stops before the frame's pagehide, its frames' first, so what pagehide does finds those fetches over:
  // an abort, a beacon that the keepalive quota now has room for, and a fetch it starts, which fails as the loading
  // stops again.
  {
    const element = await frame();
    element.contentWindow.eval(
      "addEventListener('pagehide', () => { parent.startedInPagehide = fetch('/held?id=12'); })");
    element.remove();
    out['fetch() that pagehide starts'] = await settle(window.startedInPagehide);
    await release(12);
  }
  {
    const element = await frame();
    const child = await frame(element.contentDocument, '/blank?child');
    const controller = new element.contentWindow.AbortController();
    const fetched = child.contentWindow.fetch('/held?id=13', {signal: controller.signal});
    await came('/held?id=13');
    element.contentWindow.addEventListener('pagehide', () => controller.abort('aborted in pagehide'));
    element.remove();
    out['child frame fetch() that its parent frame aborts in pagehide'] = await settle(fetched);
    await release(13);
  }
  {
    const element = await frame();
    const realm = element.contentWindow;
    const fetched = realm.fetch('/held?id=14', {method: 'POST', body: 'x'.repeat(40 * 1024), keepalive: true});
    await came('/held?id=14');
    realm.eval("addEventListener('pagehide', () => {"
      + " parent.beaconQueued = navigator.sendBeacon('/held?id=15', 'y'.repeat(40 * 1024)); })");
    element.remove();
    out['beacon in pagehide beside a keepalive POST in flight'] = [window.beaconQueued, await settle(fetched)];
    await release(14);
    await release(15);
  }
  {
    const element = await frame();
    const realm = element.contentWindow;
    const first = realm.navigator.sendBeacon('/held?id=17', 'x'.repeat(40 * 1024));
    await came('/held?id=17');
    realm.eval("addEventListener('pagehide', () => {"
      + " parent.secondBeaconQueued = navigator.sendBeacon('/held?id=18', 'y'.repeat(40 * 1024)); })");
    element.remove();
    out['beacon in pagehide beside a beacon in flight'] = [first, window.secondBeaconQueued];
    await release(17);
    await release(18);
  }
  {
    const element = await frame();
    const realm = element.contentWindow;
    const controller = new realm.AbortController();
    const fetched = realm.fetch('/slow?id=16', {
      integrity: 'sha256-nFbMUbN0w7oYkhDVttS/V3kNNRyWxHwCGQ7PHkMGNas=', signal: controller.signal});
    await came('/slow?id=16');
    await wait(200);
    realm.addEventListener('pagehide', () => controller.abort('aborted in pagehide'));
    element.remove();
    out['integrity check that pagehide aborts'] = await settle(fetched);
    await release(16);
  }
  // A preload that has loaded has nothing for the frame to stop, so its fetch() goes with the context.
  {
    const element = await frame();
    const link = element.contentDocument.createElement('link');
    link.rel = 'preload';
    link.as = 'fetch';
    link.crossOrigin = 'anonymous';
    link.href = '/blank?preloaded';
    const event = new Promise((resolve) => {
      link.onload = () => resolve('load');
      link.onerror = () => resolve('error');
    });
    element.contentDocument.head.append(link);
    const loaded = await event;
    const fetched = element.contentWindow.fetch('/blank?preloaded');
    element.remove();
    out['fetch() of a loaded preload, frame removed at once'] = [loaded, await settle(fetched)];
  }
  {
    const element = await frame();
    const request = new element.contentWindow.XMLHttpRequest();
    const events = [];
    for (const type of ['readystatechange', 'load', 'error', 'abort', 'loadend']) {
      request.addEventListener(type, () => events.push(`${type}:${request.readyState}`));
    }
    request.open('GET', '/held?id=9');
    request.send();
    await came('/held?id=9');
    element.remove();
    await wait(300);
    await release(9);
    await wait(300);
    out['XMLHttpRequest in flight, frame removed'] = [events, request.readyState, request.status];
  }
  return out;
})()
