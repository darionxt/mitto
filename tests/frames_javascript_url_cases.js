// Frames that navigate to javascript: URLs whose script gives a string, which
// takes the place of the frame's document at the same URL, of the same origin,
// in the same entry: a frame's src, a loaded frame's location, results that
// are not strings, a link that targets a frame, a fragment and a reload after
// one, document.open() before the script runs, one that an unload listener
// asks for, and a parent whose load waits for the result. It runs in a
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

  return record;
})()
