// What document.open() does to a frame's document: the URL that it takes
// from the entry window's document, only while its window has its frame, so
// not for the document of a removed frame, of a window that a navigation
// replaced, or of a frame under a document that a navigation replaced; the
// entry of a timer's callback, which is the callback's own realm; and the
// fetches that it stops, while a navigation or a refresh due now waits, with
// the Navigation API's navigation, and those that it leaves otherwise, a
// traversal's among them, and the old load event of a document whose load
// waits only for its frame, which the stop of that frame fires. It runs in a top-level page at an HTTP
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

  // An XMLHttpRequest and a fetch() of the frame's window, which document.open() of its document stops or leaves.
  const requests = (w, heard, fetched = '/slow?open-fetch') => {
    const request = new w.XMLHttpRequest();
    for (const type of ['abort', 'error', 'load']) {
      request.addEventListener(type, () => heard.push(['xhr ' + type, request.readyState, request.status]));
    }
    request.open('GET', '/child?open-xhr');
    request.send();
    w.fetch(fetched).then((r) => r.text()).then(() => heard.push('fetch text'),
      (e) => heard.push('fetch ' + e.name));
  };

  await caseOf('fullyActive', async () => {
    // A new frame's document that the page opens takes the page's URL.
    const element = counted(null);
    document.body.append(element);
    const d = element.contentDocument;
    const same = d.open() === d;
    const seen = [same, named(d.URL), named(element.contentWindow.location.href)];
    d.close();
    element.remove();
    return seen;
  });

  await caseOf('removedFrame', async () => {
    // The document of a frame that the page removed keeps its URL.
    const element = counted(null);
    document.body.append(element);
    const d = element.contentDocument;
    element.remove();
    const same = d.open() === d;
    return [same, named(d.URL)];
  });

  await caseOf('navigatedAway', async () => {
    // The initial about:blank of a frame that navigated keeps its URL.
    const element = counted(null);
    document.body.append(element);
    const d = element.contentDocument;
    element.src = '/child?open-away';
    await loads(element, 2);
    await settle(100);
    const same = d.open() === d;
    const seen = [same, named(d.URL), named(element.contentDocument.URL), element.contentDocument === d];
    element.remove();
    return seen;
  });

  await caseOf('notFullyActive', async () => {
    // The document of a frame under a document that a navigation replaced keeps its URL.
    const element = counted('/child?open-outer');
    document.body.append(element);
    await loads(element, 1);
    const inner = element.contentDocument.createElement('iframe');
    const innerLoaded = new Promise((resolve) => inner.addEventListener('load', resolve, {once: true}));
    inner.src = '/child?open-inner';
    element.contentDocument.body.append(inner);
    await innerLoaded;
    const d = inner.contentDocument;
    const w = inner.contentWindow;
    element.src = '/child?open-outer-next';
    await loads(element, 2);
    await settle(100);
    const same = d.open() === d;
    const seen = [same, named(d.URL), named(w.location.href)];
    element.remove();
    return seen;
  });

  await caseOf('timerEntry', async () => {
    // A timer of the frame's window that calls a function of the page, and one of the page that calls a function of
    // the frame: each opens the frame's document as its own realm.
    const element = counted('/child?open-entry');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const seen = [];
    await new Promise((resolve) => {
      w.setTimeout(() => {
        const d = element.contentDocument;
        d.open();
        seen.push(named(d.URL));
        d.close();
        resolve();
      }, 10);
    });
    // The second document, whose load comes after the one that close() fired.
    await settle(100);
    const second = new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
    element.src = '/child?open-entry-2';
    await second;
    await settle(50);
    window.entrySeen = null;
    setTimeout(element.contentWindow.Function(
      'document.open(); parent.entrySeen = document.URL; document.close();'), 10);
    await settle(200);
    seen.push(named(window.entrySeen));
    element.remove();
    return seen;
  });

  await caseOf('openWhileNavigating', async () => {
    // A navigation of the frame whose response the server holds when its document is opened: it never commits, even
    // once the server lets the response go.
    const key = `open-nav-${Date.now()}`;
    const element = counted('/child?open-nav');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    w.location.href = `/held?${key}`;
    // The navigation's request has come, and its response waits, or the case fails.
    const asking = Date.now();
    let asked = '';
    while (Date.now() - asking < 3000 && (asked = await (await fetch(`/held-asked?${key}`)).text()) !== '1') {
      await settle(10);
    }
    if (asked !== '1') {
      await fetch(`/release?${key}`);
      element.remove();
      return `the navigation asked ${asked} times`;
    }
    requests(w, heard);
    element.contentDocument.open();
    heard.push('opened');
    const start = Date.now();
    while (Date.now() - start < 3000 && heard.length < 3) {
      await settle(10);
    }
    const ended = heard.slice();
    await fetch(`/release?${key}`);
    await settle(500);
    const seen = [ended, named(element.contentDocument.URL), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('openWithRefreshDue', async () => {
    // A document whose refresh of no delay is due when the page opens it from its frame's load listener.
    const element = counted(null);
    element.srcdoc = '<meta http-equiv=refresh content="0; url=/child?open-refreshed">';
    const heard = [];
    element.addEventListener('load', () => {
      const w = element.contentWindow;
      requests(w, heard);
      element.contentDocument.open();
      heard.push('opened');
    }, {once: true});
    document.body.append(element);
    await settle(1000);
    const seen = [heard, named(element.contentDocument.URL)];
    element.remove();
    return seen;
  });

  await caseOf('openDuringNavigateApi', async () => {
    // A navigation that navigation.navigate() started and that waits when the page opens the frame's document.
    const element = counted('/child?open-api');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    w.navigation.addEventListener('navigateerror', (e) => heard.push(['navigateerror', e.error && e.error.name]));
    const result = w.navigation.navigate('/slow?open-api-next');
    result.committed.then(() => heard.push('committed'), (e) => heard.push(['committed rejected', e.name]));
    result.finished.then(() => heard.push('finished'), (e) => heard.push(['finished rejected', e.name]));
    element.contentDocument.open();
    heard.push('opened');
    await settle(800);
    const seen = [heard, named(element.contentDocument.URL), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('openDuringTraversal', async () => {
    // A traversal of the frame whose response the server holds when the page opens the frame's document: it goes on,
    // and so do the document's requests.
    const key = `open-trav-${Date.now()}`;
    await fetch(`/release?${key}`);
    const element = counted(`/held?${key}`);
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = '/child?open-trav-b';
    await loads(element, 2);
    await settle(100);
    const heard = [];
    const w = element.contentWindow;
    w.history.back();
    // The traversal's request has come, and its response waits, or the case fails.
    const start = Date.now();
    let asked = '';
    while (Date.now() - start < 3000 && (asked = await (await fetch(`/held-asked?${key}`)).text()) !== '2') {
      await settle(10);
    }
    if (asked !== '2') {
      await fetch(`/release?${key}`);
      element.remove();
      return `the traversal asked ${asked} times`;
    }
    requests(w, heard, '/child?open-fetch');
    element.contentDocument.open();
    heard.push('opened');
    // Both requests end before the traversal's response comes, or the case fails.
    const ending = Date.now();
    while (Date.now() - ending < 3000 && heard.length < 3) {
      await settle(10);
    }
    const ended = heard.slice();
    const traversed = new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
    await fetch(`/release?${key}`);
    if (ended.length < 3) {
      element.remove();
      return `${ended.length - 1} requests ended`;
    }
    await Promise.race([traversed, settle(2000)]);
    await settle(100);
    const seen = [ended[0], ended.slice(1).map((item) => JSON.stringify(item)).sort(),
      named(element.contentWindow.location.href).replace(key, 'KEY')];
    element.remove();
    return seen;
  });

  await caseOf('openWithChildLoading', async () => {
    // A frame's document whose load waits only for its own frame, with a refresh of no delay due, which the page
    // opens: whether its old load event fires as the stop reaches its frame.
    window.openHeard = [];
    const key = `open-child-${Date.now()}`;
    const element = counted(null);
    element.srcdoc = '<meta http-equiv=refresh content="0; url=/child?open-child-refreshed">' +
      `<iframe src="/held?${key}"></iframe>` +
      '<script>addEventListener("load", () => parent.openHeard.push("old load"));<\/script>';
    document.body.append(element);
    const start = Date.now();
    while (Date.now() - start < 2000 && !(element.contentDocument && element.contentDocument.URL === 'about:srcdoc' &&
      element.contentDocument.readyState === 'interactive')) {
      await settle(5);
    }
    window.openHeard.push('before ' + element.contentDocument.readyState + ' ' + element.loads);
    const d = element.contentDocument;
    d.open();
    window.openHeard.push('opened ' + d.readyState + ' ' + element.loads);
    d.write('<p>reopened</p>');
    d.close();
    window.openHeard.push('closed ' + d.readyState + ' ' + element.loads);
    // The frame's response, which the server held until now, goes nowhere.
    await fetch(`/release?${key}`);
    await settle(300);
    const seen = [window.openHeard.slice(), element.loads, named(element.contentDocument.URL)];
    element.remove();
    return seen;
  });

  await caseOf('openNotNavigating', async () => {
    // A document that the page opens while nothing navigates its frame.
    const element = counted('/child?open-still');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    requests(w, heard);
    element.contentDocument.open();
    heard.push('opened');
    // Both requests end, in whichever order their responses come.
    const start = Date.now();
    while (Date.now() - start < 3000 && heard.length < 3) {
      await settle(10);
    }
    const seen = [heard[0], heard.slice(1).map((item) => JSON.stringify(item)).sort()];
    element.remove();
    return seen;
  });

  return record;
})()
