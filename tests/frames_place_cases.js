// What a frame's window says of its viewport and of its place in the tree: its
// viewport, which an iframe's size by default gives, viewport segments, which
// only the top-level window has, location.ancestorOrigins, and the Navigation
// API's entries of a srcdoc and an about:blank. It runs in a top-level page at
// an HTTP origin and gives a promise of what each case saw, which
// tests/test_page_frames.py compares with what Chrome 157 gave for it.
(async () => {
  const record = {};
  // A load that does not come within 5 seconds is recorded as missing.
  const loaded = (element) => new Promise((resolve) => {
    element.addEventListener('load', () => resolve('load'), {once: true});
    setTimeout(() => resolve('no load'), 5000);
  });
  const frame = (attributes = {}) => {
    const element = document.createElement('iframe');
    for (const [name, value] of Object.entries(attributes)) {
      element.setAttribute(name, value);
    }
    return element;
  };
  const viewportOf = (w) => ({
    innerWidth: w.innerWidth,
    innerHeight: w.innerHeight,
    visualViewport: [w.visualViewport.width, w.visualViewport.height],
    width300: w.matchMedia('(width: 300px)').matches,
    height150: w.matchMedia('(height: 150px)').matches,
    landscape: w.matchMedia('(orientation: landscape)').matches,
    outerIsTop: w.outerWidth === top.outerWidth && w.outerHeight === top.outerHeight,
    screenIsTop: w.screen.width === top.screen.width,
    devicePixelRatioIsTop: w.devicePixelRatio === top.devicePixelRatio,
    segments: w.viewport.segments === null ? null : w.viewport.segments.length,
  });

  record.top = {
    segments: Array.isArray(viewport.segments) ? viewport.segments.length : viewport.segments,
    segmentIsTheViewport: viewport.segments[0].width === innerWidth && viewport.segments[0].height === innerHeight,
    ancestorOrigins: [...location.ancestorOrigins],
  };

  {
    const element = frame();
    document.body.appendChild(element);
    record.initial = viewportOf(element.contentWindow);
    element.remove();
  }

  {
    const element = frame({src: '/child?place'});
    const load = loaded(element);
    document.body.appendChild(element);
    const loadResult = await load;
    const w = element.contentWindow;
    const list = w.location.ancestorOrigins;
    record.frame = {
      load: loadResult,
      viewport: viewportOf(w),
      ancestorOrigins: [...list],
      sameList: w.location.ancestorOrigins === list,
      contains: list.contains(location.origin),
      item: list.item(0),
    };
    // A frame under it lists both ancestors, its parent's first.
    const inner = w.document.createElement('iframe');
    w.document.body.appendChild(inner);
    record.nested = {
      ancestorOrigins: [...inner.contentWindow.location.ancestorOrigins],
      viewport: viewportOf(inner.contentWindow),
    };
    // Once the frame goes, its Location gives an empty list, a new one.
    const location0 = w.location;
    element.remove();
    const after = location0.ancestorOrigins;
    record.gone = {
      ancestorOrigins: [...after],
      sameList: after === list,
      sameEmptyList: location0.ancestorOrigins === after,
      segments: w.viewport.segments,
    };
  }

  {
    const element = frame({srcdoc: '<p>srcdoc</p>'});
    const load = loaded(element);
    document.body.appendChild(element);
    const loadResult = await load;
    const w = element.contentWindow;
    const entry = w.navigation.currentEntry;
    record.srcdoc = {
      load: loadResult,
      entry: entry && [entry.url, entry.index, entry.sameDocument],
      entries: w.navigation.entries().length,
      activation: w.navigation.activation &&
          [w.navigation.activation.navigationType,
           w.navigation.activation.entry === entry,
           w.navigation.activation.from && w.navigation.activation.from.url],
      canGoBack: w.navigation.canGoBack,
      ancestorOrigins: [...w.location.ancestorOrigins],
      viewport: viewportOf(w),
    };
    element.remove();
  }

  {
    // Entries read on the initial about:blank, before the srcdoc commits in
    // the same window, and again after it.
    const element = frame({srcdoc: '<p>early</p>'});
    const load = loaded(element);
    document.body.appendChild(element);
    const w = element.contentWindow;
    const n = w.navigation;
    const before = n.currentEntry;
    const beforeEntries = n.entries().length;
    const loadResult = await load;
    const entry = n.currentEntry;
    record.srcdocReadEarly = {
      load: loadResult,
      sameNavigation: element.contentWindow.navigation === n,
      before: before && before.url,
      beforeEntries,
      after: entry && entry.url,
      afterEntries: n.entries().length,
    };
    element.remove();
  }

  {
    // A srcdoc that reloads keeps its entry's key, ID and state.
    const element = frame({srcdoc: '<p>reloads</p>'});
    const first = loaded(element);
    document.body.appendChild(element);
    await first;
    const w = element.contentWindow;
    const old = w.navigation;
    old.updateCurrentEntry({state: 'kept'});
    // A pagehide listener's state comes after the reload took the entry's.
    w.addEventListener('pagehide', () => old.updateCurrentEntry({state: 'pagehide'}));
    const {key, id} = old.currentEntry;
    const second = loaded(element);
    w.location.reload();
    const loadResult = await second;
    const n = element.contentWindow.navigation;
    const from = n.activation && n.activation.from;
    record.srcdocReload = {
      load: loadResult,
      newNavigation: n !== old,
      state: n.currentEntry && n.currentEntry.getState(),
      sameKey: n.currentEntry && n.currentEntry.key === key,
      sameId: n.currentEntry && n.currentEntry.id === id,
      activation: n.activation && n.activation.navigationType,
      from: from && [from.url, from.key === key, from.id === id,
                     from === n.currentEntry, from.index, from.getState(),
                     from.sameDocument],
      entries: n.entries().length,
    };
    element.remove();
  }

  {
    // A srcdoc whose pagehide listener changes its fragment as it reloads.
    const element = frame({srcdoc: '<p>fragment</p>'});
    const first = loaded(element);
    document.body.appendChild(element);
    await first;
    const w = element.contentWindow;
    w.addEventListener('pagehide', () => w.history.replaceState(null, '', '#leaving'));
    const second = loaded(element);
    w.location.reload();
    const loadResult = await second;
    const n = element.contentWindow.navigation;
    const from = n.activation && n.activation.from;
    record.srcdocReloadFragment = {
      load: loadResult,
      url: element.contentDocument.URL,
      entry: n.currentEntry && n.currentEntry.url,
      from: from && [from.url, from.sameDocument],
    };
    element.remove();
  }

  {
    // A frame that reloads its about:blank that commits at once.
    const element = frame();
    document.body.appendChild(element);
    const w = element.contentWindow;
    const load = loaded(element);
    w.location.reload();
    const loadResult = await load;
    const n = element.contentWindow.navigation;
    const from = n.activation && n.activation.from;
    record.aboutBlankReload = {
      load: loadResult,
      entry: n.currentEntry && [n.currentEntry.url, n.currentEntry.index],
      activation: n.activation && n.activation.navigationType,
      from: from && [from.url, from.index],
    };
    element.remove();
  }

  {
    // The initial about:blank, and the one that its first navigation commits
    // at once.
    const element = frame();
    document.body.appendChild(element);
    const w = element.contentWindow;
    const initialEntry = w.navigation.currentEntry;
    element.src = 'about:blank';
    const entry = w.navigation.currentEntry;
    record.aboutBlank = {
      initial: initialEntry && initialEntry.url,
      atOnce: entry && entry.url,
      entries: w.navigation.entries().length,
    };
    element.remove();
  }

  {
    // An about:blank that a frame goes to after another document.
    const element = frame({srcdoc: '<p>first</p>'});
    const first = loaded(element);
    document.body.appendChild(element);
    await first;
    const second = loaded(element);
    element.contentWindow.location.href = 'about:blank';
    const loadResult = await second;
    const w = element.contentWindow;
    const entry = w.navigation.currentEntry;
    record.aboutBlankLater = {
      load: loadResult,
      url: w.document.URL,
      entry: entry && [entry.url, entry.index],
      entries: w.navigation.entries().length,
      ancestorOrigins: [...w.location.ancestorOrigins],
    };
    element.remove();
  }

  return record;
})()
