// What a page keeps apart at the edges of its frames. The page's path says which section runs:
// /workers: the workers of blob:null URLs that a sandboxed frame and a data: frame start, and what other contexts make of
// those URLs;
// /history: what a sandboxed frame's history.back(), go() and navigation.back() traverse of the page's session history;
// /coi/ports?PORT: what a MessagePort hears of a message that it took while its other end sat in a frame of another site,
// of another origin of the page's site, the second server's at PORT, or of the page's origin, of one that waited for a
// port that a message carried, and what a data: worker hears of a WebAssembly.Module, in a cross-origin isolated page.
// A frame's document of /child or /coi/child, tests/frame_boundaries_child.html, runs what the page sends it.
// The value is a promise for a record, which tests/data/frame_boundaries_cases.json holds as Chrome gave it.
(async () => {
  const settle = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const plain = (text) => String(text)
    .replace(/blob:null\/[0-9a-f-]+/g, 'BLOB_NULL')
    .replaceAll(location.origin, 'ORIGIN');
  // A frame of `src`, sandboxed as `sandbox` says, once its document has said that it loaded.
  const add = (src, sandbox) => new Promise((resolve) => {
    const element = document.createElement('iframe');
    if (sandbox !== undefined) element.sandbox = sandbox;
    element.src = src;
    const listener = (event) => {
      if (event.source !== element.contentWindow || event.data?.loaded !== true) return;
      removeEventListener('message', listener);
      resolve(element);
    };
    addEventListener('message', listener);
    document.body.appendChild(element);
  });
  // What `element`'s document gives for `script`.
  let replies = 0;
  const run = (element, script) => new Promise((resolve) => {
    const reply = ++replies;
    const listener = (event) => {
      if (event.source !== element.contentWindow || event.data?.reply !== reply) return;
      removeEventListener('message', listener);
      resolve(event.data.value);
    };
    addEventListener('message', listener);
    element.contentWindow.postMessage({run: script, reply}, '*');
  });

  // A worker's script: what it is, and what it reaches of its creator's blob: URL and blob, of a blob: URL of its own,
  // and of a BroadcastChannel that its creator answers on.
  const workerMain = async (event) => {
    const {url, blob, channel} = event.data;
    const text = (promise) => promise.then((response) => response.text()).catch((error) => error.name);
    postMessage({
      origin: self.origin,
      location: location.href,
      fetch: await text(fetch(url)),
      xhr: await new Promise((resolve) => {
        const request = new XMLHttpRequest();
        request.open('GET', url);
        request.onload = () => resolve(request.responseText);
        request.onerror = () => resolve('error');
        request.send();
      }),
      read: await new Promise((resolve) => {
        const reader = new FileReader();
        reader.onloadend = () => resolve(reader.result);
        reader.readAsText(blob);
      }),
      own: await text(fetch(URL.createObjectURL(new Blob(['its own'])))),
      channel: await new Promise((resolve) => {
        const broadcast = new BroadcastChannel(channel);
        broadcast.onmessage = (message) => resolve(message.data + ' from ' + message.origin);
        broadcast.postMessage('ping');
        setTimeout(() => resolve('nothing'), 5000);
      }),
    });
  };
  // A frame's script that starts a worker of a blob: URL of its own, answers on BroadcastChannel `channel`, and gives
  // what the worker said, with the worker's URL and that of a blob that it handed the worker.
  const startWorker = (channel) => `(async () => {
    const echo = new BroadcastChannel(${JSON.stringify(channel)});
    echo.onmessage = (event) => echo.postMessage(event.data === 'ping' ? 'pong' : 'other');
    const blob = new Blob(['from its creator']);
    const url = URL.createObjectURL(blob);
    const script = URL.createObjectURL(new Blob([${JSON.stringify(`onmessage = ${workerMain};`)}]));
    const worker = new Worker(script);
    const said = await new Promise((resolve) => {
      worker.onmessage = (event) => resolve(event.data);
      worker.onerror = () => resolve('error');
      setTimeout(() => resolve('nothing'), 15000);
      worker.postMessage({url, blob, channel: ${JSON.stringify(channel)}});
    });
    echo.close();
    return {script, url, said};
  })()`;
  const tried = (script) => `try { new Worker(${JSON.stringify(script)}); 'made' } catch (error) {
    error.name + ': ' + error.message }`;
  const workers = async () => {
    const record = {};
    // A worker of a blob:null URL has its creator's opaque origin, and reaches what its creator does.
    const sandboxed = await add('/child', 'allow-scripts');
    const fromSandboxed = await run(sandboxed, startWorker('sandboxed'));
    record['a sandboxed frame\'s'] = JSON.parse(plain(JSON.stringify(fromSandboxed)));
    const child = await (await fetch('/child')).text();
    const data = await add(`data:text/html,${encodeURIComponent(child)}`);
    const fromData = await run(data, startWorker('data'));
    record['a data: frame\'s'] = JSON.parse(plain(JSON.stringify(fromData)));
    // Another context reads no blob:null URL, the page's origin as well as another opaque one.
    record['the page\'s, of the sandboxed frame\'s URL'] = plain((0, eval)(tried(fromSandboxed.script)));
    record['the data: frame\'s, of the sandboxed frame\'s URL'] = plain(await run(data, tried(fromSandboxed.script)));
    record['the sandboxed frame\'s, of the data: frame\'s URL'] = plain(await run(sandboxed, tried(fromData.script)));
    return record;
  };

  // What the page hears of popstate events, and where it is.
  const traversals = async () => {
    const record = {};
    let popstates = [];
    addEventListener('popstate', () => popstates.push(location.search));
    const heard = () => {
      const result = {search: location.search, popstates};
      popstates = [];
      return result;
    };
    // A frame sandboxed with no allow-top-navigation traverses none of the page's entries.
    const sandboxed = await add('/child', 'allow-scripts');
    history.pushState(null, '', '?one');
    record['back to the page\'s entry'] = await run(sandboxed, `history.back(); 'asked'`);
    await settle(1000);
    record['back to the page\'s entry, then'] = heard();
    // But it traverses its own.
    record['back to its own entry'] = await run(sandboxed, `new Promise((resolve) => {
      location.hash = 'one';
      setTimeout(() => {
        addEventListener('hashchange', () => resolve('hashchange to ' + JSON.stringify(location.hash)), {once: true});
        history.back();
        setTimeout(() => resolve('nothing'), 3000);
      }, 100);
    })`);
    await settle(100);
    record['back to its own entry, then'] = heard();
    // One that its sandbox keeps it from leaves the next to count from where the history was.
    record['go(-2) to the page\'s first entry, then back() to its own'] = await run(sandboxed, `new Promise((resolve) => {
      location.hash = 'two';
      setTimeout(() => {
        addEventListener('hashchange', () => resolve('hashchange to ' + JSON.stringify(location.hash)), {once: true});
        history.go(-2);
        history.back();
        setTimeout(() => resolve('nothing'), 3000);
      }, 100);
    })`);
    await settle(100);
    record['go(-2) to the page\'s first entry, then back() to its own, then'] = heard();
    // A sandboxed frame of the page's origin, whose entries the navigation API gives, is held to the same when it
    // traverses to an entry of its own that the page's entry changed after.
    const same = await add('/child', 'allow-scripts allow-same-origin');
    await run(same, `location.hash = 'a'; 'moved'`);
    await settle(100);
    history.pushState(null, '', '?two');
    await settle(100);
    record['navigation.back() to an entry before the page\'s'] = await run(same, `(async () => {
      const keys = navigation.entries().map((entry) => entry.key);
      const plainKey = (text) => String(text).replaceAll(keys[0], 'KEY');
      const events = [];
      navigation.addEventListener('navigateerror', (event) => events.push('navigateerror ' + event.error?.name));
      addEventListener('hashchange', () => events.push('hashchange'));
      const result = navigation.back();
      const settled = (promise) =>
        promise.then(() => 'fulfilled', (error) => plainKey(error.name + ': ' + error.message));
      const committed = await settled(result.committed);
      const finished = await settled(result.finished);
      await new Promise((resolve) => setTimeout(resolve, 200));
      return {entries: keys.length, index: navigation.currentEntry.index, hash: location.hash, committed, finished,
              events};
    })()`);
    record['history.back() to the page\'s entry'] = await run(same, `history.back(); 'asked'`);
    await settle(1000);
    record['history.back() to the page\'s entry, then'] = {...heard(), hash: await run(same, 'location.hash')};
    // One with allow-top-navigation does.
    const allowed = await add('/child', 'allow-scripts allow-same-origin allow-top-navigation');
    record['allow-top-navigation, back to the page\'s entry'] = await run(allowed, `history.back(); 'asked'`);
    await settle(1000);
    record['allow-top-navigation, back to the page\'s entry, then'] = heard();
    // A traversal that its sandbox keeps a frame from still discards the pending entry of the one that the page asked
    // for before it, so the page's next back() counts from the current entry.
    history.pushState(null, '', '?three');
    history.pushState(null, '', '?four');
    await settle(100);
    heard();
    history.back();
    same.contentWindow.history.go(-2);
    history.back();
    record['the page\'s back(), the frame\'s go(-2), the page\'s back()'] = 'asked';
    await settle(1000);
    record['the page\'s back(), the frame\'s go(-2), the page\'s back(), then'] = heard();
    return record;
  };

  // What a port's message says: a value of what kind, or of what JSON.
  const describe = (data) => {
    if (data instanceof SharedArrayBuffer) return `SharedArrayBuffer ${data.byteLength}`;
    if (data instanceof WebAssembly.Module) return 'WebAssembly.Module';
    if (Array.isArray(data)) return `[${data.map(describe).join(', ')}]`;
    if (data !== null && typeof data === 'object') return `object ${JSON.stringify(data)}`;
    return String(data);
  };
  const ports = async () => {
    const values = {
      'a SharedArrayBuffer': () => new SharedArrayBuffer(10),
      'one in an array': () => [1, new SharedArrayBuffer(4)],
      'a WebAssembly.Module': () => new WebAssembly.Module(new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0])),
      'an object': () => ({a: 1}),
    };
    const record = {crossOriginIsolated};
    const frames = {
      'another site': `http://localhost:${location.port}/coi/child`,
      'the same site': `http://127.0.0.1:${location.search.slice(1)}/coi/child`,
      'the same origin': '/coi/child',
    };
    for (const [where, src] of Object.entries(frames)) {
      const element = await add(src);
      for (const [name, value] of Object.entries(values)) {
        for (const when of ['while away', 'once back']) {
          // The frame makes a channel and hands the page one end; the page posts to the other, before or after the
          // frame hands that end over too.
          const near = await run(element, 'self.channel = new MessageChannel(); channel.port1');
          if (when === 'while away') near.postMessage(value());
          const far = await run(element, 'channel.port2');
          const heard = new Promise((resolve) => {
            far.onmessage = (event) => resolve(`message: ${describe(event.data)}`);
            far.onmessageerror = (event) => resolve(`messageerror: ${describe(event.data)}`);
            setTimeout(() => resolve('nothing'), 5000);
          });
          if (when === 'once back') near.postMessage(value());
          record[`${where}, ${name}, ${when}`] = await heard;
          near.close();
          far.close();
        }
      }
      element.remove();
    }
    // A port that a message carries goes where the message goes, with what waits for it: it hears null of a
    // SharedArrayBuffer that waited for it while the message went to a frame of another site, sent to an end there or
    // taken there by the end that it waited at.
    const away = await add(frames['another site']);
    const carried = (far) => new Promise((resolve) => {
      far.onmessage = (event) => {
        event.ports[0].onmessage = (inner) => resolve(`message: ${describe(inner.data)}`);
        event.ports[0].onmessageerror = (inner) => resolve(`messageerror: ${describe(inner.data)}`);
      };
      setTimeout(() => resolve('nothing'), 5000);
    });
    {
      const inner = new MessageChannel();
      inner.port1.postMessage(new SharedArrayBuffer(10));
      const near = await run(away, 'self.channel = new MessageChannel(); channel.port1');
      near.postMessage('carrier', [inner.port2]);
      const far = await run(away, 'channel.port2');
      record['another site, a port that a message sent there carries'] = await carried(far);
      near.close();
      far.close();
    }
    await run(away, `addEventListener('message', (event) => {
      if (event.data === 'hold') self.held = event.ports[0];
    }); 'listening'`);
    {
      const inner = new MessageChannel();
      inner.port1.postMessage(new SharedArrayBuffer(10));
      const outer = new MessageChannel();
      outer.port1.postMessage('carrier', [inner.port2]);
      away.contentWindow.postMessage('hold', '*', [outer.port2]);
      const far = await run(away, 'held');
      record['another site, a port that a message carries, its end taken there'] = await carried(far);
      outer.port1.close();
      far.close();
    }
    // A WebAssembly.Module that left its process holds no module where it comes, so that a context of another origin
    // in the sender's agent cluster, a data: worker, reads it as null, where it fires messageerror for one that stayed.
    const worker = new Worker('data:text/javascript,' + encodeURIComponent(`onmessage = (event) => {
      event.ports[0].onmessage = (inner) =>
        postMessage('message: ' + (inner.data === null ? 'null' : Object.prototype.toString.call(inner.data)));
      event.ports[0].onmessageerror = () => postMessage('messageerror');
    };`));
    const workerHears = (port) => new Promise((resolve) => {
      worker.onmessage = (event) => resolve(event.data);
      worker.onerror = (event) => resolve(`error: ${event.message}`);
      worker.postMessage(null, [port]);
      setTimeout(() => resolve('nothing'), 5000);
    });
    {
      const channel = new MessageChannel();
      channel.port1.postMessage(values['a WebAssembly.Module']());
      record['a data: worker, a WebAssembly.Module of the page'] = await workerHears(channel.port2);
      channel.port1.close();
    }
    {
      const near = await run(away, 'self.channel = new MessageChannel(); channel.port1');
      near.postMessage(values['a WebAssembly.Module']());
      const far = await run(away, 'channel.port2');
      record['a data: worker, a WebAssembly.Module of the page, while away'] = await workerHears(far);
      near.close();
    }
    worker.terminate();
    away.remove();
    return record;
  };

  return {'/workers': workers, '/history': traversals, '/coi/ports': ports}[location.pathname]();
})()
