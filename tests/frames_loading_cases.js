// How a frame loads where its reload or a link of SVG decides it: a reload of
// a lazy frame's initial about:blank before its own URL loads and of the
// about:blank of a frame with no URL, and SVG's a, which follows its href to
// its target, begins an animation element that its fragment names, and
// downloads with download.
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

  return record;
})()
