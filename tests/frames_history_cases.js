// Frames in the session history: the entries that a frame's navigations make
// or replace, history.length, history.back(), forward() and go() from the page
// and from a frame, entries within a frame's document, nested frames, two
// frames, and the Navigation API's entries in a frame. It runs in a top-level
// page at an HTTP origin, on the server of tests/test_page_frames.py, and
// gives a promise of what each case saw, which that test compares with what
// Chrome 157 gave for it. Each case removes its frames, whose entries stay in
// the session history, so each counts history.length from where it starts.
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
  const loads = (element, count, ms = 3000) => new Promise((resolve) => {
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
  // Where a frame's document is: its query and fragment.
  const at = (element) => {
    const d = element.contentDocument;
    return d ? new URL(d.URL).search + new URL(d.URL).hash : 'no document';
  };
  // What a frame's Navigation API says of its entries: each entry's query and fragment, and the current index.
  const entries = (element) => {
    const navigation = element.contentWindow.navigation;
    return [navigation.entries().map((e) => new URL(e.url).search + new URL(e.url).hash),
      navigation.currentEntry.index];
  };
  // Waits for a traversal that history.back(), forward() or go() asked for, which comes from a later task: the
  // frame's load, a frame's popstate or hashchange, or a while.
  const traversed = async (element, loadCount) => {
    await Promise.race([loads(element, loadCount, 2000), settle(2000)]);
    await settle(100);
  };

  await caseOf('entries', async () => {
    const start = history.length;
    const element = counted('/child?a');
    document.body.append(element);
    const seen = {};
    seen.inserted = history.length - start;
    await loads(element, 1);
    seen.first = [history.length - start, at(element), entries(element)];
    element.contentWindow.location.href = '/child?b';
    await loads(element, 2);
    seen.second = [history.length - start, at(element), entries(element)];
    element.src = '/child?c';
    await loads(element, 3);
    seen.third = [history.length - start, at(element), entries(element)];
    history.back();
    await traversed(element, 4);
    seen.back = [history.length - start, at(element), entries(element), location.search];
    element.contentWindow.history.back();
    await traversed(element, 5);
    seen.frameBack = [history.length - start, at(element), entries(element)];
    history.forward();
    await traversed(element, 6);
    seen.forward = [history.length - start, at(element), entries(element)];
    history.go(1);
    await traversed(element, 7);
    seen.go = [history.length - start, at(element), entries(element), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('replaced', async () => {
    // replace(), a navigation to the frame's own URL, and the first navigation from the initial about:blank make
    // no entry; a navigation before the frame's load event does.
    const start = history.length;
    const element = counted(null);
    document.body.append(element);
    const seen = {blank: history.length - start};
    element.src = '/child?first';
    await loads(element, 1);
    seen.first = history.length - start;
    element.contentWindow.location.replace('/child?replaced');
    await loads(element, 2);
    seen.replaced = [history.length - start, at(element)];
    element.contentWindow.location.href = '/child?replaced';
    await loads(element, 3);
    seen.sameUrl = [history.length - start, at(element)];
    element.srcdoc = '<script>location.href = "/child?before-load";<\/script>';
    await loads(element, 4);
    seen.srcdoc = history.length - start;
    await loads(element, 5);
    seen.beforeLoad = [history.length - start, at(element), entries(element)];
    element.remove();
    return seen;
  });

  await caseOf('withinDocument', async () => {
    // A fragment and pushState() make entries within the frame's document, replaceState() none, and back goes
    // through them with the frame's hashchange and popstate.
    const start = history.length;
    const element = counted('/child?doc');
    document.body.append(element);
    await loads(element, 1);
    const w = element.contentWindow;
    const heard = [];
    w.addEventListener('hashchange', () => heard.push('hashchange ' + w.location.hash));
    w.addEventListener('popstate', (e) => heard.push('popstate ' + JSON.stringify(e.state)));
    w.location.hash = 'one';
    await settle(50);
    w.history.pushState({n: 2}, '', '?doc#two');
    w.history.replaceState({n: 3}, '', '?doc#three');
    const seen = {added: [history.length - start, at(element), entries(element), w.history.state]};
    history.back();
    await settle(300);
    seen.back = [history.length - start, at(element), w.history.state];
    w.history.back();
    await settle(300);
    seen.backAgain = [history.length - start, at(element), w.history.state, entries(element)];
    history.go(2);
    await settle(300);
    seen.forward = [history.length - start, at(element), w.history.state, heard, element.loads];
    element.remove();
    return seen;
  });

  await caseOf('nested', async () => {
    // A frame's frame navigates, and back takes it back while its parent stays.
    const start = history.length;
    const outer = counted('/child?outer');
    document.body.append(outer);
    await loads(outer, 1);
    const inner = counted('/child?inner-a');
    outer.contentDocument.body.append(inner);
    await loads(inner, 1);
    const seen = {inserted: history.length - start};
    inner.contentWindow.location.href = '/child?inner-b';
    await loads(inner, 2);
    seen.navigated = [history.length - start, at(inner), entries(inner)];
    outer.contentWindow.history.back();
    await traversed(inner, 3);
    seen.back = [history.length - start, at(outer), at(inner), outer.loads, entries(inner)];
    outer.remove();
    return seen;
  });

  await caseOf('twoFrames', async () => {
    // Two frames navigate in turn, and back takes back the last one first.
    const start = history.length;
    const first = counted('/child?first-a');
    const second = counted('/child?second-a');
    document.body.append(first, second);
    await Promise.all([loads(first, 1), loads(second, 1)]);
    first.contentWindow.location.href = '/child?first-b';
    await loads(first, 2);
    second.contentWindow.location.href = '/child?second-b';
    await loads(second, 2);
    const seen = {navigated: [history.length - start, at(first), at(second)]};
    history.back();
    await traversed(second, 3);
    seen.back = [at(first), at(second)];
    history.back();
    await traversed(first, 3);
    seen.backAgain = [at(first), at(second), entries(first), entries(second)];
    history.go(2);
    await Promise.race([Promise.all([loads(first, 4, 2000), loads(second, 4, 2000)]), settle(2000)]);
    await settle(100);
    seen.go = [history.length - start, at(first), at(second), first.loads, second.loads];
    first.remove();
    second.remove();
    return seen;
  });

  await caseOf('navigationApi', async () => {
    // A frame's navigation.back() and traverseTo(), and a new entry that prunes the ones ahead.
    const start = history.length;
    const element = counted('/child?api-a');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = '/child?api-b';
    await loads(element, 2);
    element.contentWindow.location.href = '/child?api-c';
    await loads(element, 3);
    const seen = {navigated: [history.length - start, entries(element)]};
    const firstKey = element.contentWindow.navigation.entries()[0].key;
    element.contentWindow.navigation.back();
    await traversed(element, 4);
    seen.back = [history.length - start, at(element), entries(element)];
    element.contentWindow.navigation.traverseTo(firstKey);
    await traversed(element, 5);
    seen.traverseTo = [history.length - start, at(element), entries(element)];
    element.contentWindow.location.href = '/child?api-d';
    await loads(element, 6);
    seen.pruned = [history.length - start, at(element), entries(element), history.length];
    element.remove();
    return seen;
  });

  await caseOf('disposed', async () => {
    // A frame's new entry prunes the entries ahead, whose Navigation API entries leave each document that showed them,
    // with a dispose event: the page's, after two pushState() and a back(), and a sibling frame's, after its back().
    // It and the cases after it run last, as each leaves the page at a fragment of its own.
    const start = history.length;
    const page = () => [navigation.entries().map((e) => new URL(e.url).hash), navigation.currentEntry.index,
      navigation.canGoForward];
    const disposed = [];
    const watchAhead = (navigation, name) => {
      const ahead = navigation.entries()[navigation.currentEntry.index + 1];
      if (ahead) {
        ahead.addEventListener('dispose', () => disposed.push(name));
      }
    };
    const first = counted('/child?disposed-a');
    const second = counted('/child?disposed-x');
    document.body.append(first, second);
    await Promise.all([loads(first, 1), loads(second, 1)]);
    history.pushState(null, '', '#disposed-1');
    history.pushState(null, '', '#disposed-2');
    const popped = new Promise((resolve) => addEventListener('popstate', resolve, {once: true}));
    history.back();
    await Promise.race([popped, settle(2000)]);
    watchAhead(navigation, 'page');
    const seen = {pushed: [history.length - start, page()]};
    first.contentWindow.location.href = '/child?disposed-b';
    await loads(first, 2);
    await settle(200);
    seen.pageAhead = [history.length - start, page(), entries(first), disposed.slice()];
    history.back();
    await traversed(first, 3);
    watchAhead(first.contentWindow.navigation, 'first');
    seen.back = [history.length - start, at(first), entries(first), first.contentWindow.navigation.canGoForward];
    second.contentWindow.location.href = '/child?disposed-y';
    await loads(second, 2);
    await settle(200);
    seen.siblingAhead = [history.length - start, at(first), entries(first),
      first.contentWindow.navigation.canGoForward, entries(second), page(), disposed.slice()];
    first.remove();
    second.remove();
    return seen;
  });

  await caseOf('canceled', async () => {
    // A traversal of the page within its document and of a frame to another document, whose navigate event the page
    // cancels: the frame stays, and the history too, as Chrome's controller holds the frame's traversal until the
    // page's commits. Then the same traversal with no listener. It runs after disposed, at a fragment of its own.
    const start = history.length;
    const element = counted('/child?cancel-a');
    document.body.append(element);
    await loads(element, 1);
    history.pushState(null, '', '#cancel-1');
    element.contentWindow.location.href = '/child?cancel-b';
    await loads(element, 2);
    const events = [];
    const cancel = (e) => {
      events.push([e.navigationType, e.cancelable, new URL(e.destination.url).hash]);
      e.preventDefault();
    };
    navigation.addEventListener('navigate', cancel);
    const seen = {navigated: [history.length - start, location.hash, at(element), navigation.currentEntry.index]};
    history.go(-2);
    await traversed(element, 3);
    seen.canceled = [history.length - start, location.hash, at(element), element.loads,
      navigation.currentEntry.index, entries(element), events.slice()];
    navigation.removeEventListener('navigate', cancel);
    history.go(-2);
    await traversed(element, 3);
    seen.traversed = [history.length - start, location.hash, at(element), element.loads,
      navigation.currentEntry.index];
    element.remove();
    return seen;
  });

  await caseOf('precommit', async () => {
    // The same traversal, which the page's navigate listener intercepts with a precommit handler: the frame waits for
    // the page's commit, and goes nowhere where the handler rejects. It runs last, at a fragment of its own.
    const start = history.length;
    const element = counted('/child?pre-a');
    document.body.append(element);
    await loads(element, 1);
    history.pushState(null, '', '#pre-1');
    element.contentWindow.location.href = '/child?pre-b';
    await loads(element, 2);
    const events = [];
    let outcome = 'reject';
    const intercept = (e) => {
      const kind = outcome;
      events.push([kind, e.navigationType, new URL(e.destination.url).hash, at(element)]);
      e.intercept({
        precommitHandler: () => new Promise((resolve, reject) => setTimeout(() => {
          events.push([kind === 'reject' ? 'rejecting' : 'resolving', location.hash, at(element)]);
          if (kind === 'reject') {
            reject(new Error('held'));
          } else {
            resolve();
          }
        }, 300)),
      });
    };
    const failed = () => events.push(['navigateerror', location.hash, at(element)]);
    navigation.addEventListener('navigate', intercept);
    navigation.addEventListener('navigateerror', failed);
    history.go(-2);
    await traversed(element, 3);
    await settle(400);
    const seen = {rejected: [history.length - start, location.hash, at(element), element.loads,
      navigation.currentEntry.index, events.splice(0)]};
    outcome = 'resolve';
    history.go(-2);
    await traversed(element, 3);
    await settle(400);
    seen.resolved = [history.length - start, location.hash, at(element), element.loads,
      navigation.currentEntry.index, events.splice(0)];
    navigation.removeEventListener('navigate', intercept);
    navigation.removeEventListener('navigateerror', failed);
    element.remove();
    return seen;
  });

  await caseOf('childTraverse', async () => {
    // A frame's traversal within its document, whose navigate event a frame may neither cancel nor hold back with a
    // precommit handler, as only the top-level frame's may be, while it may still intercept it without one.
    const element = counted('/child?child-a');
    document.body.append(element);
    await loads(element, 1);
    const frame = element.contentWindow;
    frame.history.pushState(null, '', '/child?child-b');
    const events = [];
    const listener = (e) => {
      const seen = [e.navigationType, e.cancelable, new URL(e.destination.url).search];
      try {
        e.intercept({precommitHandler: () => Promise.resolve()});
        seen.push('held');
      } catch (error) {
        seen.push(`${error.name}: ${error.message}`);
      }
      e.preventDefault();
      seen.push(e.defaultPrevented);
      events.push(seen);
    };
    frame.navigation.addEventListener('navigate', listener);
    history.back();
    await settle(500);
    const result = {back: [at(element), entries(element), events.splice(0)]};
    frame.navigation.removeEventListener('navigate', listener);
    frame.navigation.addEventListener('navigate', (e) => {
      events.push([e.navigationType, e.cancelable]);
      e.intercept();
    }, {once: true});
    history.forward();
    await settle(500);
    result.intercepted = [at(element), entries(element), events.splice(0)];
    element.remove();
    return result;
  });

  await caseOf('reloadFailed', async () => {
    // A frame's reload whose request fails commits Chrome's error page in the frame's entry, which the page's entry
    // ahead shares, so forward() moves the page alone.
    const start = history.length;
    const element = counted(`/once?reload-${Date.now()}-${Math.random()}`);
    document.body.append(element);
    await loads(element, 1);
    history.pushState(null, '', '#reload-1');
    const popped = new Promise((resolve) => addEventListener('popstate', resolve, {once: true}));
    history.back();
    await Promise.race([popped, settle(2000)]);
    const page = () => [history.length - start, location.hash, navigation.canGoForward];
    const seen = {before: [page(), element.contentDocument !== null]};
    element.contentWindow.location.reload();
    await loads(element, 2);
    await settle(200);
    seen.failed = [page(), element.contentDocument !== null, element.loads];
    history.forward();
    await settle(500);
    seen.forward = [page(), element.contentDocument !== null, element.loads];
    element.remove();
    return seen;
  });

  // The page's popstate events, which the cases below count.
  let pops = 0;
  addEventListener('popstate', () => ++pops);
  // A pushState() of the page and a back() to the entry before it, which leaves an entry ahead that shares each
  // frame's entry with the current one.
  const pushAndBack = async (fragment) => {
    history.pushState(null, '', fragment);
    const popped = new Promise((resolve) => addEventListener('popstate', resolve, {once: true}));
    history.back();
    await Promise.race([popped, settle(2000)]);
  };

  await caseOf('sharedReload', async () => {
    // A frame's reload updates its entry where it is, which the entry ahead shares, so forward() moves the page alone.
    const start = history.length;
    const element = counted('/child?shared-reload');
    document.body.append(element);
    await loads(element, 1);
    await pushAndBack('#shared-reload');
    element.contentWindow.location.reload();
    await loads(element, 2);
    const seen = {reloaded: [history.length - start, location.hash, at(element), element.loads]};
    history.forward();
    await settle(500);
    seen.forward = [history.length - start, location.hash, at(element), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('sharedPageReplace', async () => {
    // The page's replaceState() updates its entry where it is, which the entry before it shares since a frame's
    // navigation made the entry, so back() moves the frame alone.
    const start = history.length;
    const element = counted('/child?page-replace-a');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = '/child?page-replace-b';
    await loads(element, 2);
    history.replaceState(null, '', '#page-replace');
    const before = pops;
    history.back();
    await traversed(element, 3);
    const seen = {back: [history.length - start, location.hash, pops - before, at(element), element.loads]};
    element.remove();
    return seen;
  });

  await caseOf('sharedFrameReplace', async () => {
    // A frame's replaceState() updates its entry where it is, which the page's entry ahead shares, so forward() and
    // back() move the page alone.
    const start = history.length;
    const element = counted('/child?frame-replace-a');
    document.body.append(element);
    await loads(element, 1);
    await pushAndBack('#frame-replace');
    let framePops = 0;
    element.contentWindow.addEventListener('popstate', () => ++framePops);
    element.contentWindow.history.replaceState(null, '', '/child?frame-replace-b');
    history.forward();
    await settle(500);
    const seen = {forward: [history.length - start, location.hash, at(element), framePops, element.loads]};
    // The entry ahead holds the replaced URL itself, which a traversal back to it from another document loads.
    element.contentWindow.location.href = '/child?frame-replace-c';
    await loads(element, 2);
    history.back();
    await traversed(element, 3);
    seen.restored = [history.length - start, location.hash, at(element), element.loads];
    history.back();
    await settle(500);
    seen.back = [history.length - start, location.hash, at(element), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('replaceUrls', async () => {
    // A frame's replace() to its own URL updates its entry where it is, as a reload does, while one to another URL
    // gives the current entry an entry of its own, which forward() leaves for the one ahead.
    const start = history.length;
    const element = counted('/child?replace-a');
    document.body.append(element);
    await loads(element, 1);
    await pushAndBack('#replace');
    element.contentWindow.location.replace('/child?replace-a');
    await loads(element, 2);
    history.forward();
    await settle(500);
    const seen = {same: [history.length - start, location.hash, at(element), element.loads]};
    history.back();
    await settle(500);
    element.contentWindow.location.replace('/child?replace-b');
    await loads(element, 3);
    seen.other = [history.length - start, location.hash, at(element), element.loads];
    history.forward();
    await traversed(element, 4);
    seen.forward = [history.length - start, location.hash, at(element), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('firstDocument', async () => {
    // A frame's first document after its initial about:blank updates the frame's entry where it is, which the page's
    // entry ahead shares.
    const start = history.length;
    const element = counted(null);
    document.body.append(element);
    await pushAndBack('#first');
    element.src = '/child?first';
    await loads(element, 1);
    history.forward();
    await settle(500);
    const seen = {forward: [history.length - start, location.hash, at(element), element.loads]};
    history.back();
    await settle(500);
    seen.back = [history.length - start, location.hash, at(element), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('traversalFailed', async () => {
    // A frame's traversal whose request fails commits Chrome's error page in the entry it goes to, which keeps the URL
    // that failed and asks for it again on the next traversal to it.
    const start = history.length;
    const element = counted(`/once?traversal-${Date.now()}-${Math.random()}`);
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = '/child?traversal-b';
    await loads(element, 2);
    const page = () => [history.length - start, navigation.canGoBack, navigation.canGoForward];
    const seen = {navigated: [page(), at(element)]};
    history.back();
    await traversed(element, 3);
    seen.failed = [page(), element.contentDocument !== null, element.loads];
    history.forward();
    await traversed(element, 4);
    seen.forward = [page(), at(element), element.loads];
    history.back();
    await traversed(element, 5);
    seen.again = [page(), element.contentDocument !== null, element.loads];
    element.remove();
    return seen;
  });

  await caseOf('blankFirst', async () => {
    // A frame's first document after its synchronous about:blank, which holds a frame, updates the frame's entry where
    // it is, which the page's entry ahead shares, as Chrome's browser takes that about:blank as the initial one.
    const start = history.length;
    const element = counted('about:blank');
    document.body.append(element);
    await loads(element, 1);
    const nested = element.contentDocument.createElement('iframe');
    const nestedLoaded = new Promise((resolve) => nested.addEventListener('load', resolve, {once: true}));
    nested.src = '/child?blank-nested';
    element.contentDocument.body.append(nested);
    await Promise.race([nestedLoaded, settle(2000)]);
    await pushAndBack('#blank');
    element.contentWindow.location.replace('/child?blank-first');
    await loads(element, 2);
    const seen = {replaced: [history.length - start, location.hash, at(element), entries(element)]};
    history.forward();
    await settle(500);
    seen.forward = [history.length - start, location.hash, at(element), element.loads];
    element.remove();
    return seen;
  });

  await caseOf('replaceFailed', async () => {
    // A frame's replace() to its own URL whose request fails commits Chrome's error page in the frame's entry where it
    // is, as the URL that failed is the entry's, so forward() moves the page alone.
    const start = history.length;
    const url = `/once?replace-fail-${Date.now()}-${Math.random()}`;
    const element = counted(url);
    document.body.append(element);
    await loads(element, 1);
    await pushAndBack('#replace-fail');
    element.contentWindow.location.replace(url);
    await loads(element, 2);
    await settle(200);
    const seen = {failed: [history.length - start, location.hash, element.contentDocument !== null, element.loads]};
    history.forward();
    await settle(800);
    seen.forward = [history.length - start, location.hash, element.contentDocument !== null, element.loads];
    element.remove();
    return seen;
  });

  await caseOf('traversalPruned', async () => {
    // A frame's traversal whose request fails after the page's pushState() pruned the entry it went to commits
    // Chrome's error page in the current entry, whose frame entry takes the URL that failed, which a traversal back
    // to it asks for again.
    const start = history.length;
    const element = counted('/child?pruned-a');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = `/once?pruned-slow-${Date.now()}-${Math.random()}`;
    await loads(element, 2, 4000);
    history.back();
    await traversed(element, 3);
    history.forward();
    await settle(200);
    history.pushState(null, '', '#pruned');
    await Promise.race([loads(element, 4, 3000), settle(3000)]);
    await settle(200);
    const seen = {failed: [history.length - start, location.hash, element.contentDocument !== null, element.loads]};
    element.src = '/child?pruned-c';
    await loads(element, 5);
    history.back();
    await Promise.race([loads(element, 6, 3000), settle(3000)]);
    await settle(200);
    seen.back = [history.length - start, location.hash, element.contentDocument !== null, element.loads];
    element.remove();
    return seen;
  });

  await caseOf('pagehidePrunes', async () => {
    // As a frame's traversal whose request failed commits Chrome's error page, the old document's pagehide listener
    // pushes an entry of the page, which prunes the entry that the traversal went to, so the current entry's frame
    // entry takes the URL that failed, which a traversal back to it asks for again. It reads no history.length, as
    // Chrome adds an entry here, a Known Gap.
    const element = counted('/child?pagehide-a');
    document.body.append(element);
    await loads(element, 1);
    element.contentWindow.location.href = `/once?pagehide-${Date.now()}-${Math.random()}`;
    await loads(element, 2);
    history.back();
    await traversed(element, 3);
    element.contentWindow.addEventListener('pagehide', () => history.pushState(null, '', '#pagehide'));
    history.forward();
    await traversed(element, 4);
    const seen = {failed: [location.hash, element.contentDocument !== null, element.loads]};
    element.src = '/child?pagehide-c';
    await loads(element, 5);
    history.back();
    await traversed(element, 6);
    seen.back = [location.hash, element.contentDocument !== null, element.loads];
    element.remove();
    return seen;
  });

  return record;
})()
