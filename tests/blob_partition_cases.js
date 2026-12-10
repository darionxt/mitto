// Which loads of a blob: URL reach its blob from a context of the same origin in another storage partition, which
// tests/test_page_blob_partitions.py compares with what Chrome 157 did: its browser's BlobURLStoreImpl blocks them, as
// kBlockCrossPartitionBlobUrlFetching has it, and a revoke from such a context does nothing.
(async () => {
  const out = {};
  const wait = (promise, milliseconds = 3000) =>
    Promise.race([promise, new Promise((resolve) => setTimeout(() => resolve('timeout'), milliseconds))]);
  const frame = async (src, credentialless = false) => {
    const element = document.createElement('iframe');
    element.credentialless = credentialless;
    element.src = src;
    const loaded = new Promise((resolve) => element.onload = resolve);
    document.body.append(element);
    await wait(loaded);
    return element;
  };
  const make = (realm, text, type = 'text/plain') => realm.URL.createObjectURL(new realm.Blob([text], {type}));
  // What each way of loading gets in `realm`, of `text`, a URL of text, and `script`, a URL of a script that sets
  // self.ran and posts 'ran' from a worker.
  const loads = async (realm, text, script) => {
    const result = {};
    result.fetch = await wait(realm.fetch(text).then((response) => response.text(), (error) => `${error.name}: ${error.message}`));
    result.request = await wait(realm.fetch(new realm.Request(text)).then((response) => response.text(), (error) => error.name));
    result.xhr = await wait(new Promise((resolve) => {
      const request = new realm.XMLHttpRequest();
      request.open('GET', text);
      request.onload = () => resolve(['load', request.status, request.responseText]);
      request.onerror = () => resolve(['error', request.status]);
      request.send();
    }));
    result.script = await wait(new Promise((resolve) => {
      realm.ran = 0;
      const element = realm.document.createElement('script');
      element.src = script;
      element.onload = () => resolve(['load', realm.ran]);
      element.onerror = () => resolve(['error', realm.ran]);
      realm.document.body.append(element);
    }));
    result.worker = await wait(new Promise((resolve) => {
      const worker = new realm.Worker(script);
      worker.onmessage = (message) => resolve(['message', message.data]);
      worker.onerror = () => resolve('error');
    }));
    result.module = await wait(realm.eval(`import(${JSON.stringify(script)}).then(() => 'loaded', (error) => error.name)`));
    return result;
  };
  const script = "self.ran = 1; if (typeof document === 'undefined') postMessage('ran');";
  const js = 'text/javascript';

  // A credentialless frame's partition has the nonce of its page's credentialless frames, which a plain frame's lacks.
  {
    const credentialless = await frame('/blank', true);
    const plain = await frame('/blank');
    const other = await frame('/blank', true);
    const realm = credentialless.contentWindow;
    out.credentialless = [realm.credentialless, other.contentWindow.credentialless, plain.contentWindow.credentialless];
    out['parent blob, credentialless frame loads'] = await loads(realm, make(window, 'p'), make(window, script, js));
    out['credentialless blob, parent loads'] = await loads(window, make(realm, 'c'), make(realm, script, js));
    out['credentialless blob, other credentialless loads'] = await loads(
      other.contentWindow, make(realm, 'c'), make(realm, script, js));
    out['parent blob, plain frame loads'] = await loads(plain.contentWindow, make(window, 'p'), make(window, script, js));
    const kept = make(window, 'kept');
    realm.URL.revokeObjectURL(kept);
    out['revoked from credentialless, parent fetches'] = await wait(
      fetch(kept).then((response) => response.text(), (error) => error.name));
    const gone = make(window, 'gone');
    plain.contentWindow.URL.revokeObjectURL(gone);
    out['revoked from plain, parent fetches'] = await wait(
      fetch(gone).then((response) => response.text(), (error) => error.name));
    // A Request made before a URL of this HTTP origin is revoked still fetches its blob, as its origin is in the URL.
    const saved = make(window, 'saved');
    const request = new Request(saved);
    URL.revokeObjectURL(saved);
    out['own revoke, Request made before'] = await wait(
      fetch(request).then((response) => response.text(), (error) => error.name));
  }
  // fetch() resolves in the partition of its receiver, as Blink gives it its receiver's ScriptState, though its error
  // and its promise are of the realm of the fetch() that was called. A removed frame's
  // Request constructor resolves nothing, as its PublicURLManager has stopped. A module worker of a data: URL, of an
  // opaque origin, imports its creator's and its creator's parent's alike, as no origin of theirs is its own.
  {
    const credentialless = await frame('/blank', true);
    const realm = credentialless.contentWindow;
    const get = (promise) => wait(promise.then((response) => response.text(), (error) => error.name));
    out['frame fetch() on parent, parent blob'] = await get(realm.fetch.call(window, make(window, 'p')));
    out['frame fetch() on parent, frame blob'] = await get(realm.fetch.call(window, make(realm, 'f')));
    out['parent fetch() on frame, parent blob'] = await get(fetch.call(realm, make(window, 'p')));
    out['parent fetch() on frame, frame blob'] = await get(fetch.call(realm, make(realm, 'f')));
    const invalid = fetch.call(realm, 'http://[');
    const error = await invalid.catch((caught) => caught);
    out['parent fetch() on frame, realms'] = [
      error instanceof TypeError, error instanceof realm.TypeError, invalid instanceof Promise, invalid instanceof realm.Promise];
    for (const credentialless of [true, false]) {
      const removed = await frame('/blank', credentialless);
      const RemovedRequest = removed.contentWindow.Request;
      const url = make(window, 'p');
      removed.remove();
      out[`removed ${credentialless ? 'credentialless' : 'plain'} frame's Request, parent fetches`] = await get(
        fetch(new RemovedRequest(url)));
    }
    const imports = (url) => wait(new Promise((resolve) => {
      const source = `import ${JSON.stringify(url)}; postMessage('ran');`;
      const worker = new realm.Worker(`data:text/javascript,${encodeURIComponent(source)}`, {type: 'module'});
      worker.onmessage = (message) => resolve(message.data);
      worker.onerror = () => resolve('error');
    }));
    out['data: module worker of frame imports'] = [
      await imports(make(window, 'export default 1;', js)),
      await imports(make(realm, 'export default 1;', js)),
    ];
  }
  // A data: URL's document and its credentialless srcdoc frame share an opaque origin in two partitions. A fetch or an
  // XMLHttpRequest of the document's blob:null URL from the frame fails at the browser's loader, so an abort right after
  // fetch() wins, and a timer set beside send() runs first. The frame's revoke of another leaves its blob but takes its
  // origin, which fetch() reads as it starts, so the document's own fetch of it fails, a Request made before included,
  // and its image leaves the memory cache.
  {
    await fetch('/reset');
    const script = `const reports = ${JSON.stringify(location.origin)};
      const report = (name, value) => fetch(reports + '/report?r=' + encodeURIComponent(JSON.stringify([name, value])),
        {mode: 'no-cors'});
      (async () => {
        const child = document.createElement('iframe');
        child.credentialless = true;
        child.srcdoc = '<body>c';
        await new Promise((resolve) => { child.onload = resolve; document.body.append(child); });
        const realm = child.contentWindow;
        await report('frame', [realm.credentialless, realm.origin]);
        const url = URL.createObjectURL(new Blob(['p']));
        const controller = new realm.AbortController();
        const aborted = realm.fetch(url, {mode: 'same-origin', signal: controller.signal});
        controller.abort();
        await report('frame fetch, aborted at once', await aborted.then(() => 'ok', (error) => error.name));
        await report('frame fetch', await realm.fetch(url).then((response) => response.text(), (error) => error.name));
        const order = [];
        await new Promise((resolve) => {
          const request = new realm.XMLHttpRequest();
          request.open('GET', url);
          request.onerror = () => { order.push('error'); resolve(); };
          request.onload = () => { order.push('load'); resolve(); };
          request.send();
          realm.setTimeout(() => order.push('timer'), 0);
        });
        await new Promise((resolve) => setTimeout(resolve, 50));
        await report('frame XMLHttpRequest, beside a timer', order);
        const revoked = URL.createObjectURL(new Blob(['v']));
        const saved = new Request(revoked);
        realm.URL.revokeObjectURL(revoked);
        await report('revoked by frame, document fetches',
          await fetch(revoked).then((response) => response.text(), (error) => error.name));
        await report('revoked by frame, document fetches a Request made before',
          await fetch(saved).then((response) => response.text(), (error) => error.name));
        const png = Uint8Array.from(atob(
          'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGNgAAAAAgABSK+kcQAAAABJRU5ErkJggg=='),
          (character) => character.charCodeAt(0));
        const image = (src) => new Promise((resolve) => {
          const element = document.createElement('img');
          element.onload = () => resolve('load');
          element.onerror = () => resolve('error');
          element.src = src;
          document.body.append(element);
        });
        const picture = URL.createObjectURL(new Blob([png], {type: 'image/png'}));
        const before = await image(picture);
        realm.URL.revokeObjectURL(picture);
        await report('image, then revoked by frame, then another image', [before, await image(picture)]);
        await report('done', 1);
      })()`;
    const element = document.createElement('iframe');
    element.src = 'data:text/html,' + encodeURIComponent(`<body><script>${script}<\/script>`);
    document.body.append(element);
    let reports = [];
    for (let i = 0; i < 100 && !reports.some((report) => JSON.parse(report)[0] === 'done'); i++) {
      await new Promise((resolve) => setTimeout(resolve, 50));
      reports = await fetch('/reports').then((response) => response.json());
    }
    for (const report of reports) {
      const [name, value] = JSON.parse(report);
      if (name !== 'done') out[`opaque: ${name}`] = value;
    }
  }
  // A frame of this origin under a frame of another site is third-party, so its partition is not this one. It fetches
  // this document's URL and reports what came, then reports a URL of its own, which this document fetches.
  {
    const url = make(window, 'top');
    const other = location.origin.replace('127.0.0.1', 'localhost');
    const inner = `${location.origin}/inner?u=${encodeURIComponent(url)}`;
    await fetch('/reset');
    await frame(`${other}/mid?inner=${encodeURIComponent(inner)}`);
    let reports = [];
    for (let i = 0; i < 100 && reports.length < 2; i++) {
      reports = await fetch('/reports').then((response) => response.json());
      if (reports.length < 2) await new Promise((resolve) => setTimeout(resolve, 50));
    }
    out['top blob, third-party frame of its origin fetches'] = reports[0] ?? 'no report';
    out['third-party blob, top fetches'] = reports[1]
      ? await wait(fetch(reports[1]).then((response) => response.text(), (error) => error.name))
      : 'no report';
  }
  return out;
})()
