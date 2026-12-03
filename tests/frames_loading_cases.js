// How a frame loads where its URL, its response, its reload, its history or a
// link of SVG decides it: a URL that does not parse, from an iframe's src or a
// link, a response of type */* that is sniffed and one of MHTML, which Chrome
// downloads, a reload of a lazy frame's initial about:blank before its own URL
// loads, after replaceState() and after document.open(), and of the
// about:blank of a frame with no URL, SVG's a, which follows its href to its
// target, begins an animation element that its fragment names, and downloads
// with download, a redirect to a URL that does not parse, which a traversal
// asks for again, and a traversal within the document that stops a navigation
// to another.
// It runs in a top-level page at an HTTP origin, on the server of
// tests/test_page_frames.py, and gives a promise of what each case saw, which
// that test compares with what Chrome 157 gave for it, with the page's origin
// taken out.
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
  // Counts the frame's load events from now on.
  const countLoads = (frame) => {
    const counted = {loads: 0};
    frame.addEventListener('load', () => ++counted.loads);
    return counted;
  };
  const hrefOf = (frame) => {
    try {
      return plain(frame.contentWindow.location.href);
    } catch (e) {
      return `threw ${e.name}`;
    }
  };

  // FrameLoader::StartNavigation() hands a URL that does not parse to the
  // browser, whose RenderProcessHostImpl::FilterURL() commits
  // about:blank#blocked in its place, with a load event: a new iframe's src,
  // its src set again once it shows a document, and a link of that document.
  await caseOf('invalidSrc', async () => {
    const results = {};
    {
      const frame = document.createElement('iframe');
      const counted = countLoads(frame);
      frame.src = 'http://:80/invalid-url';
      document.body.appendChild(frame);
      await settle(1000);
      results.src = {loads: counted.loads, href: hrefOf(frame)};
      frame.remove();
    }
    const loaded = async () => {
      const frame = document.createElement('iframe');
      frame.src = '/child?invalid-host';
      document.body.appendChild(frame);
      await new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}));
      return frame;
    };
    const after = async (frame, navigate) => {
      const counted = countLoads(frame);
      navigate();
      await settle(1000);
      const result = {loads: counted.loads, href: hrefOf(frame)};
      frame.remove();
      return result;
    };
    {
      const frame = await loaded();
      results.srcAgain = await after(frame, () => {
        frame.src = 'http://:80/invalid-again';
      });
    }
    {
      const frame = await loaded();
      const a = frame.contentDocument.createElement('a');
      a.href = 'http://:80/invalid-link';
      frame.contentDocument.body.appendChild(a);
      results.link = await after(frame, () => a.click());
    }
    return results;
  });

  // The network service sniffs a response of type */*, and Blink makes the
  // document of the type that it sniffed; it downloads MHTML, which makes no
  // document.
  await caseOf('responseType', async () => {
    const results = {};
    for (const path of ['/star', '/mhtml', '/rfc822']) {
      const frame = document.createElement('iframe');
      const counted = countLoads(frame);
      frame.src = path;
      document.body.appendChild(frame);
      await settle(1000);
      let contentType;
      try {
        contentType = frame.contentDocument.contentType;
      } catch (e) {
        contentType = `threw ${e.name}`;
      }
      results[path] = {loads: counted.loads, href: hrefOf(frame), contentType};
      frame.remove();
    }
    return results;
  });

  // LocalFrame::Reload() does nothing for the initial about:blank, whose
  // DocumentLoader has no HistoryItem, so a lazy frame loads its own URL once
  // it shows; the about:blank that a frame with no URL commits reloads.
  await caseOf('reload', async () => {
    const lazy = document.createElement('iframe');
    lazy.loading = 'lazy';
    lazy.hidden = true;
    lazy.src = '/child?lazy';
    document.body.appendChild(lazy);
    const lazyLoads = countLoads(lazy);
    lazy.contentWindow.location.reload();
    lazy.hidden = false;
    const blank = document.createElement('iframe');
    document.body.appendChild(blank);
    const blankLoads = countLoads(blank);
    blank.contentWindow.location.reload();
    await settle(1500);
    const result = {
      lazy: {loads: lazyLoads.loads, href: hrefOf(lazy)},
      blank: {loads: blankLoads.loads, href: hrefOf(blank)},
    };
    lazy.remove();
    blank.remove();
    return result;
  });

  // A same-document commit gives the initial about:blank's loader a history
  // item, which a reload then has; document.open() gives it none.
  await caseOf('reloadAfterCommit', async () => {
    const results = {};
    for (const how of ['replaceState', 'pushState', 'fragment', 'open']) {
      const lazy = document.createElement('iframe');
      lazy.loading = 'lazy';
      lazy.hidden = true;
      lazy.src = `/child?lazy-${how}`;
      document.body.appendChild(lazy);
      const counted = countLoads(lazy);
      const w = lazy.contentWindow;
      if (how === 'replaceState') w.history.replaceState(null, '');
      if (how === 'pushState') w.history.pushState(null, '');
      if (how === 'fragment') w.location.hash = 'x';
      if (how === 'open') {
        lazy.contentDocument.open();
        lazy.contentDocument.close();
      }
      w.location.reload();
      lazy.hidden = false;
      await settle(1500);
      results[how] = {loads: counted.loads, href: hrefOf(lazy)};
      lazy.remove();
    }
    return results;
  });

  // SVGAElement::DefaultEventHandler(): a click follows href, or xlink:href,
  // to the frame that target names, or to the link's own frame for none.
  await caseOf('svgLink', async () => {
    const svg = 'http://www.w3.org/2000/svg';
    const xlink = 'http://www.w3.org/1999/xlink';
    const results = {};
    // A frame of the page's origin whose body holds an SVG a that a span
    // inside it clicks.
    const linkIn = async (attributes, name = '') => {
      const frame = document.createElement('iframe');
      frame.name = name;
      frame.src = '/child?host';
      document.body.appendChild(frame);
      await new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}));
      const doc = frame.contentDocument;
      const root = doc.createElementNS(svg, 'svg');
      const a = doc.createElementNS(svg, 'a');
      for (const [namespace, attribute, value] of attributes) {
        a.setAttributeNS(namespace, attribute, value);
      }
      const animate = doc.createElementNS(svg, 'animate');
      animate.id = 'anim';
      root.append(a, animate);
      const span = doc.createElement('span');
      a.appendChild(span);
      doc.body.appendChild(root);
      return {frame, span};
    };
    const after = async (frame, click) => {
      const counted = countLoads(frame);
      click();
      await settle(800);
      const result = {loads: counted.loads, href: hrefOf(frame)};
      frame.remove();
      return result;
    };
    {
      const {frame, span} = await linkIn([[null, 'href', '/child?svg-href']]);
      results.href = await after(frame, () => span.click());
    }
    {
      const {frame, span} = await linkIn([[xlink, 'xlink:href', '/child?svg-xlink']]);
      results.xlinkHref = await after(frame, () => span.click());
    }
    {
      const {frame, span} = await linkIn([
        [null, 'href', '/child?svg-both'],
        [xlink, 'xlink:href', '/child?svg-not'],
      ]);
      results.hrefOverXlink = await after(frame, () => span.click());
    }
    {
      const target = document.createElement('iframe');
      target.name = 'svg-target';
      document.body.appendChild(target);
      const {frame, span} = await linkIn([
        [null, 'href', '/child?svg-target'],
        [null, 'target', 'svg-target'],
      ]);
      const counted = countLoads(target);
      span.click();
      await settle(800);
      results.target = {loads: counted.loads, href: hrefOf(target), own: hrefOf(frame)};
      target.remove();
      frame.remove();
    }
    {
      const {frame, span} = await linkIn([
        [null, 'href', '/child?svg-show'],
        [xlink, 'xlink:show', 'new'],
      ]);
      results.showNew = await after(frame, () => span.click());
    }
    {
      const {frame, span} = await linkIn([[null, 'href', '#anim']]);
      results.animation = await after(frame, () => span.click());
    }
    {
      const {frame, span} = await linkIn([[null, 'href', '#nothing']]);
      results.fragment = await after(frame, () => span.click());
    }
    {
      const {frame, span} = await linkIn([
        [null, 'href', '/child?svg-download'],
        [null, 'download', ''],
      ]);
      results.download = await after(frame, () => span.click());
    }
    {
      const {frame, span} = await linkIn([]);
      results.noHref = await after(frame, () => span.click());
    }
    {
      const {frame, span} = await linkIn([[null, 'href', '/child?svg-canceled']]);
      span.addEventListener('click', (event) => event.preventDefault());
      results.canceled = await after(frame, () => span.click());
    }
    {
      // The descendant's DOMActivate comes before the link follows the click,
      // and canceling it handles the click.
      const {frame, span} = await linkIn([[null, 'href', '/child?svg-activate']]);
      const seen = [];
      span.addEventListener('DOMActivate', (event) => seen.push(event.type));
      results.domActivate = {...(await after(frame, () => span.click())), seen};
    }
    {
      const {frame, span} = await linkIn([[null, 'href', '/child?svg-activate-canceled']]);
      span.addEventListener('DOMActivate', (event) => event.preventDefault());
      results.domActivateCanceled = await after(frame, () => span.click());
    }
    {
      // A click at the link itself fires no DOMActivate there.
      const {frame} = await linkIn([[null, 'href', '/child?svg-self']]);
      const a = frame.contentDocument.querySelector('a');
      const seen = [];
      a.addEventListener('DOMActivate', (event) => seen.push(event.type));
      const event = new MouseEvent('click', {bubbles: true, cancelable: true});
      results.linkItself = {...(await after(frame, () => a.dispatchEvent(event))), seen};
    }
    return results;
  });

  // The error page of a redirect to a URL that does not parse keeps the URL
  // that redirected in its entry, which a traversal to it asks for again.
  await caseOf('unparseableRedirect', async () => {
    const frame = document.createElement('iframe');
    document.body.appendChild(frame);
    const loaded = () =>
      new Promise((resolve) => {
        frame.addEventListener('load', () => setTimeout(() => resolve('load'), 0), {once: true});
        setTimeout(() => resolve('no load'), 3000);
      });
    let next = loaded();
    frame.src = '/child?before-unparseable';
    await next;
    const before = history.length;
    next = loaded();
    frame.src = '/unparseable?1';
    const error = await next;
    const afterError = {
      load: error,
      entries: history.length - before,
      contentDocument: frame.contentDocument === null ? 'null' : 'document',
    };
    next = loaded();
    history.back();
    const back = await next;
    next = loaded();
    history.forward();
    const forward = await next;
    let text;
    try {
      text = frame.contentDocument.querySelector('#c').textContent;
    } catch (e) {
      text = `threw ${e.name}`;
    }
    const result = {afterError, back, forward, text, href: hrefOf(frame)};
    frame.remove();
    return result;
  });

  // A traversal within the frame's document stops its navigation to another
  // document that has not committed.
  await caseOf('sameDocumentTraversal', async () => {
    const frame = document.createElement('iframe');
    frame.src = '/child?traversed';
    document.body.appendChild(frame);
    await new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}));
    await settle(0);
    const w = frame.contentWindow;
    w.location.hash = '#1';
    await settle(0);
    w.location.hash = '#2';
    await settle(0);
    const counted = countLoads(frame);
    // The navigation's request has come, and its response waits until the
    // traversal has gone to #1, and then comes, which it may no longer commit.
    const key = `traversal-${Math.random()}`;
    w.location.href = `/held?${key}`;
    const asking = performance.now();
    let asked = '';
    while (performance.now() - asking < 3000 && (asked = await (await fetch(`/held-asked?${key}`)).text()) !== '1') {
      await settle(10);
    }
    if (asked !== '1') {
      await fetch(`/release?${key}`);
      frame.remove();
      return `the navigation asked ${asked} times`;
    }
    w.history.back();
    const sync = [w.location.search, w.location.hash];
    const start = performance.now();
    while (frame.contentWindow.location.hash !== '#1' && performance.now() - start < 3000) {
      await settle(50);
    }
    await fetch(`/release?${key}`);
    await settle(1000);
    const after = frame.contentWindow.location;
    const result = {sync, after: [after.search, after.hash], loads: counted.loads};
    frame.remove();
    return result;
  });

  return record;
})()
