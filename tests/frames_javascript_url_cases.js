// Frames that navigate to javascript: URLs whose script gives a string, which
// takes the place of the frame's document at the same URL, of the same origin,
// in the same entry: a frame's src, a loaded frame's location, results that
// are not strings, a link that targets a frame, a fragment and a reload after
// one, document.open() before the script runs, one that an unload listener
// asks for, a parent whose load waits for the result, a navigation that waits
// for its response meanwhile, to about:blank or to a blob: URL too, what the
// old document hears, also as the result aborts it, a second URL that the
// first one's script asks for, an entry that pushState made, the result's
// cookies, also once its parent opens it, its pagereveal event, a
// credentialless frame's result, a frame that opens the document as it
// unloads, and an entry whose URL the referrer policy hides. It runs in a
// top-level page at an HTTP origin, on the server of tests/test_page_frames.py,
// and gives a promise of what each case saw, which that test compares with
// what Chrome 157 gave for it, with the page's origin and URL taken out.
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

  await caseOf('src', async () => {
    // A new frame whose src is a javascript: URL: its initial about:blank takes the result.
    const before = history.length;
    const element = counted('javascript:"<p id=r>from src</p><script>parent.srcRan = 1<\/script>"');
    document.body.append(element);
    element.contentWindow.marker = 1;
    await loads(element, 1);
    await settle(300);
    const seen = [state(element), window.srcRan === 1, history.length - before,
      element.contentWindow.navigation.entries().length];
    element.remove();
    return seen;
  });

  await caseOf('location', async () => {
    // A loaded frame's location set to a javascript: URL: the result takes the document's place at its URL, in its
    // entry, with its key.
    const element = counted('/child?js-location');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.marker = 1;
    const key = element.contentWindow.navigation.currentEntry.key;
    const seen = {before: [state(element), entries(element)]};
    element.contentWindow.location.href = 'javascript:"<p>from location</p>"';
    seen.sync = state(element);
    await loads(element, 2);
    await settle(200);
    const w = element.contentWindow;
    seen.after = [state(element), entries(element), w.navigation.currentEntry.key === key,
      named(element.contentDocument.referrer), w.performance.getEntriesByType('navigation').map((e) => e.type)];
    element.remove();
    return seen;
  });

  await caseOf('notStrings', async () => {
    // Results that are not strings take nothing's place.
    const element = counted('/child?js-not');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const seen = [];
    for (const url of ['javascript:1', 'javascript:undefined', 'javascript:null', 'javascript:new String("x")',
      'javascript:({toString() { return "y"; }})', 'javascript:void(0)']) {
      w.location.href = url;
      await settle(200);
      seen.push([url, state(element)]);
    }
    element.remove();
    return seen;
  });

  await caseOf('target', async () => {
    // A link of the page that targets the frame by its name.
    const element = counted('/child?js-target');
    element.name = 'js-target';
    document.body.append(element);
    await loads(element, 1);
    const link = document.createElement('a');
    link.target = 'js-target';
    link.href = 'javascript:"<b>from a link</b>"';
    document.body.append(link);
    link.click();
    await loads(element, 2);
    await settle(200);
    const seen = state(element);
    link.remove();
    element.remove();
    return seen;
  });

  await caseOf('fragmentThenReload', async () => {
    // A javascript: URL, then a fragment before its script runs: the result comes at the fragment's URL, which a
    // reload asks for again.
    const element = counted('/child?js-reload');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    w.location = 'javascript:"<p>before the fragment</p>"';
    w.location = '/child?js-reload#frag';
    await loads(element, 2);
    await settle(200);
    const seen = {result: state(element)};
    element.contentWindow.location.reload();
    await loads(element, 3);
    await settle(200);
    seen.reloaded = state(element);
    element.remove();
    return seen;
  });

  await caseOf('documentOpen', async () => {
    // document.open() before the script runs cancels the javascript: URL.
    const element = counted('/child?js-open');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    w.location.href = 'javascript:"<p>from the URL</p>"';
    w.document.open();
    w.document.write('<p>opened</p>');
    w.document.close();
    await settle(500);
    const seen = state(element);
    element.remove();
    return seen;
  });

  await caseOf('unload', async () => {
    // A javascript: URL that an unload listener asks for goes nowhere.
    const element = counted('/child?js-unload');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.addEventListener('unload', () => {
      element.contentWindow.location.href = 'javascript:"<p>from unload</p>"';
    });
    element.src = 'javascript:"<p>from src</p>"';
    await loads(element, 2);
    await settle(500);
    const seen = state(element);
    element.remove();
    return seen;
  });

  await caseOf('linkClickedAfterOnclick', async () => {
    // A link's click listener sets the frame's location to a javascript: URL, then the link navigates the frame to
    // its href, as 007.html of wpt has it: what the page hears from the URL's script and its result, and what the
    // frame shows.
    const element = counted('/child?js-link');
    element.name = 'js-link';
    document.body.append(element);
    await loads(element, 1);
    const heard = [];
    const listener = (e) => heard.push(String(e.data));
    addEventListener('message', listener);
    const link = document.createElement('a');
    link.target = 'js-link';
    link.href = '/child?js-href';
    const result = '<p>clicked</p><script>parent.postMessage(\'click\', \'*\')<\/script>';
    link.onclick = () => {
      element.contentWindow.location = `javascript:parent.postMessage("ran", "*"), "${result}"`;
    };
    document.body.append(link);
    link.click();
    await loads(element, 3, 2000);
    await settle(500);
    removeEventListener('message', listener);
    const seen = [heard, state(element)];
    link.remove();
    element.remove();
    return seen;
  });

  await caseOf('pagehide', async () => {
    // What the old document's pagehide listener does to its URL goes nowhere as the result takes its place.
    const element = counted('/child?js-pagehide');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.addEventListener('pagehide', () => {
      element.contentWindow.history.replaceState(null, '', '/child?js-pagehide-replaced');
    });
    element.contentWindow.location.href = 'javascript:"<p>after pagehide</p>"';
    await loads(element, 2);
    await settle(200);
    const seen = [state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('earlierEntry', async () => {
    // An entry that the old document made before the result keeps the old document's navigation, which a traversal
    // to it repeats.
    const element = counted('/child?js-earlier-a');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.history.pushState(null, '', '/child?js-earlier-b');
    element.contentWindow.location.href = 'javascript:"<p>replaced</p>"';
    await loads(element, 2);
    await settle(200);
    const seen = {result: state(element)};
    element.contentWindow.location.href = '/child?js-earlier-c';
    await loads(element, 3);
    history.go(-2);
    await loads(element, 4);
    await settle(200);
    seen.back = state(element);
    element.remove();
    return seen;
  });

  await caseOf('laterEntry', async () => {
    // An entry that the result makes repeats the old document's navigation at its own URL on a traversal to it.
    const element = counted('/child?js-later-a');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = 'javascript:"<p>replaced</p>"';
    await loads(element, 2);
    await settle(200);
    element.contentWindow.history.pushState(null, '', '/child?js-later-b');
    element.contentWindow.location.href = '/child?js-later-c';
    await loads(element, 3);
    history.back();
    await loads(element, 4);
    await settle(200);
    const seen = state(element);
    element.remove();
    return seen;
  });

  await caseOf('microtasks', async () => {
    // The URL's script's microtasks run before the result commits, and the result's scripts after.
    window.jsOrder = [];
    const element = counted('/child?js-microtasks');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = 'javascript:Promise.resolve().then(() => parent.jsOrder.push("microtask")),' +
      ' parent.jsOrder.push("script"), "<script>parent.jsOrder.push(\'result\')<\\/script>"';
    await loads(element, 2);
    await settle(200);
    const seen = [window.jsOrder, state(element)];
    element.remove();
    return seen;
  });

  await caseOf('ownLocation', async () => {
    // A srcdoc's script sets its own location to a javascript: URL as it parses: its load waits for the result, which
    // stays in no-quirks mode.
    window.ownLoads = [];
    const element = counted(null);
    element.srcdoc = '<script>addEventListener("load", () => parent.ownLoads.push("old"));' +
      ' location.href = "javascript:\'<p>own</p>\'";<\/script>';
    document.body.append(element);
    await loads(element, 1);
    await settle(300);
    const seen = [state(element), element.contentDocument.compatMode, window.ownLoads];
    element.remove();
    return seen;
  });

  await caseOf('storage', async () => {
    // A new frame's result keeps the cookies and storage of the origin that it inherits.
    const element = counted('javascript:"<script>' +
      'try { document.cookie = \'jsurl=1\'; parent.jsCookie = document.cookie.includes(\'jsurl=1\'); }' +
      ' catch (e) { parent.jsCookie = e.name; }' +
      ' try { localStorage.setItem(\'jsurl\', \'1\'); parent.jsStorage = localStorage.getItem(\'jsurl\'); }' +
      ' catch (e) { parent.jsStorage = e.name; }<\/script>"');
    document.body.append(element);
    await loads(element, 1);
    await settle(200);
    const seen = [window.jsCookie, window.jsStorage];
    document.cookie = 'jsurl=; max-age=0';
    localStorage.removeItem('jsurl');
    element.remove();
    return seen;
  });

  await caseOf('byteOrderMark', async () => {
    // A result that starts with a byte order mark loses it, as a response's decoder takes it away.
    const element = counted('javascript:"\\uFEFF<!doctype html><p>marked</p>"');
    document.body.append(element);
    await loads(element, 1);
    await settle(200);
    const d = element.contentDocument;
    const seen = [d.compatMode, d.childNodes.length, d.firstChild.nodeType, d.body.innerHTML];
    element.remove();
    return seen;
  });

  await caseOf('parentWaits', async () => {
    // A frame's load waits for the result of its own frame's javascript: src.
    const element = counted(null);
    element.srcdoc = '<iframe src="javascript:\'<p>inner</p>\'"></iframe><script>addEventListener("load", () => {' +
      ' const d = document.querySelector("iframe").contentDocument; parent.innerAtLoad = d.body && d.body.innerHTML;' +
      ' });<\/script>';
    document.body.append(element);
    await loads(element, 1);
    await settle(300);
    const seen = [window.innerAtLoad === undefined ? 'no load' : window.innerAtLoad, element.loads];
    element.remove();
    return seen;
  });

  await caseOf('inFlight', async () => {
    // A navigation of the frame that waits for its response, then a javascript: URL whose result comes first.
    const element = counted('/child?js-inflight');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    w.location.href = '/slow?js-inflight';
    w.location.href = 'javascript:"<p>while slow</p>"';
    const seen = {};
    await settle(100);
    seen.early = [state(element), entries(element)];
    await loads(element, 3, 2000);
    await settle(300);
    seen.late = [state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('inFlightSrc', async () => {
    // The parent sets the frame's src to a slow URL, then the frame's location to a javascript: URL.
    const element = counted('/child?js-inflight-src');
    document.body.append(element);
    await loads(element, 1);
    element.src = '/slow?js-inflight-src';
    element.contentWindow.location.href = 'javascript:"<p>while slow src</p>"';
    const seen = {};
    await settle(100);
    seen.early = state(element);
    await loads(element, 3, 2000);
    await settle(300);
    seen.late = [state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('inFlightSelf', async () => {
    // The frame's own script starts a slow navigation of it, then asks for a javascript: URL.
    const element = counted('/child?js-inflight-self');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.Function(
      'location.href = "/slow?js-inflight-self"; location.href = "javascript:\'<p>while slow self</p>\'";')();
    const seen = {};
    await settle(100);
    seen.early = state(element);
    await loads(element, 3, 2000);
    await settle(300);
    seen.late = [state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('initialEvents', async () => {
    // What the initial about:blank's window and document hear as a result takes the document's place.
    const element = counted(null);
    document.body.append(element);
    const w = element.contentWindow;
    const old = w.document;
    const heard = [];
    const body = () => (w.document === old ? 'old' : (w.document.body ? w.document.body.innerHTML : 'new'));
    for (const type of ['load', 'pagehide', 'unload', 'pageshow', 'DOMContentLoaded', 'beforeunload']) {
      w.addEventListener(type, (e) => heard.push([type, body(), e.persisted === undefined ? null : e.persisted]));
    }
    old.addEventListener('readystatechange', () => heard.push(['readystatechange', old.readyState]));
    old.addEventListener('visibilitychange', () => heard.push(['visibilitychange', old.visibilityState]));
    w.location.href = 'javascript:"<p>events</p>"';
    heard.push(['sync', old.readyState]);
    await loads(element, 2);
    await settle(300);
    return [heard, state(element), w === element.contentWindow];
  });

  await caseOf('loadedEvents', async () => {
    // What a loaded document's window hears as a result takes its place.
    const element = counted('/child?js-loaded-events');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    for (const type of ['load', 'pagehide', 'unload', 'pageshow', 'beforeunload']) {
      w.addEventListener(type, (e) => heard.push([type, e.persisted === undefined ? null : e.persisted]));
    }
    w.document.addEventListener('readystatechange', () => heard.push(['readystatechange', w.document.readyState]));
    w.location.href = 'javascript:"<p>loaded events</p>"';
    await loads(element, 2);
    await settle(300);
    return [heard, state(element), w === element.contentWindow];
  });

  await caseOf('queuedSecond', async () => {
    // The URL's script of an initial about:blank asks for a second javascript: URL, then gives a result.
    window.secondRan = 0;
    const element = counted(null);
    document.body.append(element);
    element.contentWindow.location.href =
      'javascript:location.href = "javascript:parent.secondRan = 1, \'<p>second</p>\'", "<p>first</p>"';
    await loads(element, 2);
    await settle(500);
    const seen = [state(element), window.secondRan];
    element.remove();
    return seen;
  });

  await caseOf('queuedSecondLoaded', async () => {
    // The same in a loaded document.
    window.secondRan = 0;
    const element = counted('/child?js-queued');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href =
      'javascript:location.href = "javascript:parent.secondRan = 1, \'<p>second</p>\'", "<p>first</p>"';
    await loads(element, 2);
    await settle(500);
    const seen = [state(element), window.secondRan];
    element.remove();
    return seen;
  });

  await caseOf('pushedBackOnce', async () => {
    // An entry that pushState made, which the result takes: a traversal back to it from a later document.
    const element = counted('/child?js-pushed-a');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.history.pushState(null, '', '/child?js-pushed-b');
    element.contentWindow.location.href = 'javascript:"<p>replaced</p>"';
    await loads(element, 2);
    await settle(200);
    const seen = {result: [state(element), entries(element)]};
    element.contentWindow.location.href = '/child?js-pushed-c';
    await loads(element, 3);
    history.back();
    await loads(element, 4);
    await settle(200);
    seen.back = [state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('cookiePath', async () => {
    // A result after pushState reads the cookies of its URL's path.
    document.cookie = 'jsdir=1; path=/dir';
    const element = counted('/child?js-cookie');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const seen = [w.document.cookie.includes('jsdir')];
    w.history.pushState(null, '', '/dir/child?js-cookie');
    seen.push(w.document.cookie.includes('jsdir'));
    w.location.href = 'javascript:"<p>cookies</p>"';
    await loads(element, 2);
    await settle(200);
    seen.push(element.contentDocument.cookie.includes('jsdir'));
    seen.push(state(element));
    document.cookie = 'jsdir=; path=/dir; max-age=0';
    element.remove();
    return seen;
  });

  await caseOf('innerCookie', async () => {
    // A frame of a new frame's result reads and writes cookies as its about:blank inherits them.
    window.innerCookie = 'none';
    const element = counted('javascript:"<iframe></iframe><script>' +
      'const d = document.querySelector(\'iframe\').contentDocument;' +
      ' try { d.cookie = \'jsinner=1\'; parent.innerCookie = [d.cookie, document.cookie]; }' +
      ' catch (e) { parent.innerCookie = e.name; }<\/script>"');
    document.body.append(element);
    await loads(element, 1);
    await settle(200);
    const seen = [window.innerCookie, document.cookie.includes('jsinner')];
    document.cookie = 'jsinner=; max-age=0';
    element.remove();
    return seen;
  });

  await caseOf('pagereveal', async () => {
    // A result's pagereveal listener hears the event.
    window.revealed = [];
    const script = '<script>addEventListener(\'pagereveal\', () => parent.revealed.push(document.body.textContent))<\/script>';
    const element = counted('/child?js-reveal');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = `javascript:"<p>loaded</p>${script}"`;
    await loads(element, 2);
    await settle(500);
    const fresh = counted(`javascript:"<p>fresh</p>${script}"`);
    document.body.append(fresh);
    await loads(fresh, 1);
    await settle(500);
    const seen = [window.revealed];
    element.remove();
    fresh.remove();
    return seen;
  });

  await caseOf('credentialless', async () => {
    // A credentialless frame's javascript: src.
    const element = counted(null);
    element.credentialless = true;
    element.src = 'javascript:"<p>credentialless</p>"';
    document.body.append(element);
    await loads(element, 1);
    await settle(300);
    const seen = [state(element), element.contentWindow.credentialless, window.credentialless];
    element.remove();
    return seen;
  });

  await caseOf('abortListener', async () => {
    // A srcdoc asks for a javascript: URL while a slow script holds its parse, and its readystatechange listener
    // changes its URL as the result aborts it.
    window.abortHeard = [];
    const element = counted(null);
    element.srcdoc = '<script>document.addEventListener("readystatechange", () => {' +
      ' parent.abortHeard.push(document.readyState); history.replaceState(null, "", "#replaced"); });' +
      ' location.href = "javascript:\'<p>aborted</p>\'";<\/script><script src="/hold.js"><\/script><p>after</p>';
    document.body.append(element);
    await loads(element, 1);
    await settle(600);
    const seen = [window.abortHeard, state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('blobInFlight', async () => {
    // A navigation of the frame to a blob: URL, then a javascript: URL.
    const element = counted('/child?js-blob');
    document.body.append(element);
    await loads(element, 1);
    const url = URL.createObjectURL(new Blob(['<p>from the blob</p>'], {type: 'text/html'}));
    const w = element.contentWindow;
    w.location.href = url;
    w.location.href = 'javascript:"<p>while blob</p>"';
    await loads(element, 3, 2000);
    await settle(300);
    const d = element.contentDocument;
    const seen = [d.URL === url ? 'BLOB' : named(d.URL), d.body.innerHTML, element.loads,
      element.contentWindow.navigation.entries().length];
    URL.revokeObjectURL(url);
    element.remove();
    return seen;
  });

  await caseOf('aboutBlankInFlight', async () => {
    // A navigation of the frame to about:blank, then a javascript: URL.
    const element = counted('/child?js-blank');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    w.location.href = 'about:blank';
    w.location.href = 'javascript:"<p>while blank</p>"';
    await loads(element, 3, 2000);
    await settle(300);
    const seen = [state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('openedResult', async () => {
    // The parent opens a new frame's result, which takes the parent's cookies then.
    document.cookie = 'jsopen=1';
    const element = counted('javascript:"<p>to open</p>"');
    document.body.append(element);
    await loads(element, 1);
    await settle(200);
    const d = element.contentDocument;
    const before = d.cookie;
    d.open();
    d.write('<p>opened</p>');
    d.close();
    const seen = [before, d.cookie.includes('jsopen'), named(d.URL)];
    document.cookie = 'jsopen=; max-age=0';
    element.remove();
    return seen;
  });

  await caseOf('childOpensParent', async () => {
    // A frame of the document opens that document from its pagehide listener as the result takes the document's
    // place, which opens nothing then.
    const element = counted('/child?js-child-opens');
    document.body.append(element);
    await loads(element, 1);
    const d = element.contentDocument;
    const inner = d.createElement('iframe');
    inner.src = '/child?js-inner';
    const innerLoaded = new Promise((resolve) => inner.addEventListener('load', resolve, {once: true}));
    d.body.append(inner);
    await innerLoaded;
    const heard = [];
    inner.contentWindow.addEventListener('pagehide', () => {
      heard.push(d.readyState);
      d.open();
      d.write('<p>opened in pagehide</p>');
      d.close();
      heard.push(d.body ? d.body.innerHTML : null);
    });
    element.contentWindow.location.href = 'javascript:"<p>after the child</p>"';
    await loads(element, 2);
    await settle(300);
    const seen = [heard, state(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('protectedEntry', async () => {
    // A document whose referrer policy keeps its entry's URL from other documents' Navigation API, which its
    // result's entry keeps too.
    const element = counted('/child?js-protected-a');
    document.body.append(element);
    await loads(element, 1);
    const meta = element.contentDocument.createElement('meta');
    meta.name = 'referrer';
    meta.content = 'no-referrer';
    element.contentDocument.head.append(meta);
    element.contentWindow.location.href = 'javascript:"<p>protected</p>"';
    await loads(element, 2);
    await settle(200);
    const replaced = element.contentDocument.body.innerHTML;
    element.contentWindow.location.href = '/child?js-protected-b';
    await loads(element, 3);
    await settle(200);
    const seen = [replaced,
      element.contentWindow.navigation.entries().map((e) => (e.url === null ? null : plain(e.url)))];
    element.remove();
    return seen;
  });

  return record;
})()
