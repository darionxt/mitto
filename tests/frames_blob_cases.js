// Frames that navigate to blob: URLs, which the Page answers from its Blobs:
// a frame's document of a Blob of the page's origin, with its window, storage,
// cookies and navigation entry, a fragment, a revoke after the navigation
// starts, or as its listeners run, a URL that names no Blob, a reload, a
// sandbox, a credentialless frame, a frame that navigates itself, a Blob that
// downloads, a parent whose load waits for the frame, and a navigation that
// takes the place of another. It runs in a top-level page at an HTTP origin,
// on the server of tests/test_page_frames.py, and gives a promise of what each
// case saw, which that test compares with what Chrome 157 gave for it, with
// each blob: URL's UUID taken out.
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
  const html = (body, type = 'text/html') => URL.createObjectURL(new Blob([body], {type}));
  const plain = (text) => String(text).replace(/[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}/g, 'UUID');
  // A frame that counts its load events, which the caller appends.
  const counted = (src, sandbox = null) => {
    const element = document.createElement('iframe');
    if (sandbox !== null) {
      element.setAttribute('sandbox', sandbox);
    }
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
  // What the parent reaches of the frame's document, none for a document of another origin, such as an error page's
  // or one that a sandbox gives an opaque origin, whose window the parent reaches nothing of (#286).
  const reach = (element) => {
    const d = element.contentDocument;
    return d ? [plain(d.URL), d.readyState, d.title] : 'no document';
  };
  // What the frame's script left on its window, if the parent reaches it.
  const ran = (element) => (element.contentDocument ? element.contentWindow.ran : 'unreachable');

  await caseOf('document', async () => {
    document.cookie = 'parentCookie=1; path=/';
    localStorage.blobCase = 'kept';
    const u = html(
        '<!doctype html><title>B</title><script>window.ran = (window.ran || 0) + 1;' +
        ' window.cookieAtParse = document.cookie; window.storageAtParse = localStorage.blobCase;<\/script><p>b');
    const element = counted(u);
    document.body.append(element);
    const initial = element.contentWindow;
    initial.marker = 'initial window';
    await loads(element);
    await settle(200);
    const w = element.contentWindow;
    const d = element.contentDocument;
    const entry = w.performance.getEntriesByType('navigation')[0];
    const result = {
      loads: element.loads,
      reach: reach(element),
      urlIsTheBlobs: d.URL === u,
      sameWindow: w === initial,
      marker: w.marker,
      ran: w.ran,
      origin: w.origin === origin,
      protocol: w.location.protocol,
      referrerIsParent: d.referrer === location.href,
      contentType: d.contentType,
      characterSet: d.characterSet,
      compatMode: d.compatMode,
      cookieAtParse: w.cookieAtParse,
      cookieThen: d.cookie,
      storageAtParse: w.storageAtParse,
      historyLength: history.length,
      entry: entry && [entry.name === u, entry.type, entry.initiatorType, entry.nextHopProtocol,
        entry.transferSize, entry.encodedBodySize, entry.decodedBodySize, entry.responseStatus],
      body: d.body.innerHTML,
    };
    element.remove();
    return result;
  });

  await caseOf('fragment', async () => {
    const u = html('<!doctype html><a id=b2></a>');
    const element = counted(u + '#b2');
    document.body.append(element);
    await loads(element);
    const result = [element.contentDocument.URL === u + '#b2', element.contentWindow.location.hash, reach(element)];
    element.remove();
    return result;
  });

  await caseOf('revokedAfterStart', async () => {
    // Revoked once the navigation has started, as the element's insertion starts it, and once its src changes.
    const first = html('<title>first</title>');
    const element = counted(first);
    document.body.append(element);
    URL.revokeObjectURL(first);
    const inserted = [await loads(element), reach(element)];
    const second = html('<title>second</title>');
    element.src = second;
    URL.revokeObjectURL(second);
    const changed = [await loads(element, 2), reach(element)];
    element.remove();
    return {inserted, changed};
  });

  await caseOf('revokedByListeners', async () => {
    // Revoked by a navigate listener and by a beforeunload listener of the frame's document, which run once the
    // navigation has started.
    const result = {};
    for (const kind of ['navigate', 'beforeunload']) {
      const element = counted(`/child?${kind}`);
      document.body.append(element);
      await loads(element);
      const u = html(`<title>${kind}</title>`);
      const target = kind === 'navigate' ? element.contentWindow.navigation : element.contentWindow;
      let heard = 0;
      target.addEventListener(kind, () => {
        ++heard;
        URL.revokeObjectURL(u);
      });
      element.src = u;
      result[kind] = [await loads(element, 2), heard, reach(element)];
      element.remove();
    }
    return result;
  });

  await caseOf('namesNoBlob', async () => {
    // A URL revoked before the navigation, and a made-up one of another origin.
    const revoked = html('<title>gone</title>');
    URL.revokeObjectURL(revoked);
    const result = {};
    for (const [name, u] of [['revoked', revoked],
      ['otherOrigin', 'blob:http://localhost:1/00000000-0000-4000-8000-000000000000']]) {
      const element = counted(u);
      document.body.append(element);
      result[name] = [await loads(element), element.contentDocument === null, reach(element)];
      element.remove();
    }
    return result;
  });

  await caseOf('reload', async () => {
    const result = {};
    for (const revoke of [false, true]) {
      const u = html('<title>R</title><script>window.ran = 1;<\/script>');
      const element = counted(u);
      document.body.append(element);
      await loads(element);
      if (revoke) {
        URL.revokeObjectURL(u);
      }
      element.contentWindow.ran = 0;
      element.contentWindow.location.reload();
      const outcome = await loads(element, 2);
      result[revoke ? 'revoked' : 'kept'] = [outcome, ran(element), reach(element)];
      element.remove();
    }
    return result;
  });

  await caseOf('sandboxed', async () => {
    const result = {};
    for (const sandbox of ['', 'allow-scripts', 'allow-scripts allow-same-origin']) {
      const u = html('<title>S</title><script>window.ran = 1;<\/script>');
      const element = counted(u, sandbox);
      document.body.append(element);
      const outcome = await loads(element);
      result[sandbox || 'none allowed'] = [outcome, ran(element), reach(element)];
      element.remove();
    }
    return result;
  });

  await caseOf('credentialless', async () => {
    // A credentialless frame's script navigates its frame to a Blob that the page made, of another storage partition,
    // and to one that it made itself, and the page navigates such a frame to a Blob of its own.
    const result = {};
    const make = (src) => {
      const element = counted(src);
      element.credentialless = true;
      document.body.append(element);
      return element;
    };
    const toPage = make('/child?credentialless-to-page');
    await loads(toPage);
    toPage.contentWindow.eval(`location.href = ${JSON.stringify(html('<title>page</title>'))};`);
    result.toPage = [await loads(toPage, 2), reach(toPage)];
    toPage.remove();
    const toOwn = make('/child?credentialless-to-own');
    await loads(toOwn);
    toOwn.contentWindow.eval(
        "location.href = URL.createObjectURL(new Blob(['<title>own</title>'], {type: 'text/html'}));");
    result.toOwn = [await loads(toOwn, 2), reach(toOwn), toOwn.contentWindow.credentialless];
    toOwn.remove();
    const byPage = make(html('<title>by page</title>'));
    result.byPage = [await loads(byPage), reach(byPage), byPage.contentWindow.credentialless];
    byPage.remove();
    return result;
  });

  await caseOf('navigatesItself', async () => {
    // A frame's script navigates its own frame to a blob: URL that it makes, and the parent navigates the frame to
    // one that the frame's realm made.
    const element = counted('/child?self');
    document.body.append(element);
    await loads(element);
    element.contentWindow.eval(
        "location.href = URL.createObjectURL(new Blob(['<title>own</title>'], {type: 'text/html'}));");
    const own = [await loads(element, 2), reach(element)];
    const made = element.contentWindow.URL.createObjectURL(
        new element.contentWindow.Blob(['<title>made</title>'], {type: 'text/html'}));
    element.contentWindow.location.href = made;
    const byParent = [await loads(element, 3), reach(element), element.contentDocument.URL === made];
    element.remove();
    return {own, byParent};
  });

  await caseOf('downloads', async () => {
    // A Blob that would download, and one of no type, which is text.
    const result = {};
    for (const [name, type] of [['octet', 'application/octet-stream'], ['noType', '']]) {
      const element = counted(html('<p>x', type));
      document.body.append(element);
      result[name] = [await loads(element, 1, 1500), reach(element)];
      element.remove();
    }
    return result;
  });

  await caseOf('parentLoadWaits', async () => {
    // A srcdoc whose markup holds a frame of a blob: URL: its load comes once that frame's document has loaded.
    const u = html('<title>inner</title>');
    const outer = counted(null);
    outer.srcdoc = `<iframe src="${u}"></iframe>`;
    document.body.append(outer);
    await loads(outer);
    const inner = outer.contentDocument.querySelector('iframe');
    const result = [reach(inner), inner.contentDocument.URL === u];
    outer.remove();
    return result;
  });

  await caseOf('replaced', async () => {
    // A blob: navigation that a later one takes the place of, and one that takes the place of a navigation that
    // waits.
    const element = counted(html('<title>never</title>'));
    document.body.append(element);
    element.src = '/child?after-blob';
    const first = [await loads(element), reach(element)];
    const last = html('<title>last</title>');
    element.src = '/slow?before-blob';
    element.src = last;
    const second = [await loads(element, 2), reach(element), element.contentDocument.URL === last];
    await settle(500);
    second.push(element.loads);
    element.remove();
    return {first, second};
  });

  return record;
})()
