// Frames whose sandbox withholds downloads, or does not, on the DownloadsServer of tests/test_page_frames.py: what each
// frame did, which test_frames_downloads_are_chrome_s() puts beside what the server saw. Each page has one download that
// its frame's sandbox lets through, as Chrome's download limiter lets a page have one alone without the user; a page at
// ?removed-later has a frame's whose sandbox goes before its navigation starts, and one at ?while-loading has the
// top-level frame's, which starts while a frame loads.
(async () => {
  const settle = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
  const add = async (sandbox, set) => {
    const element = document.createElement('iframe');
    if (sandbox !== null) {
      element.setAttribute('sandbox', sandbox);
    }
    set(element);
    const load = loaded(element);
    document.body.append(element);
    await load;
    return element;
  };
  // Whether the frame loads a document within the time, or stays.
  const loadsOrStays = (element, ms) =>
    Promise.race([loaded(element).then(() => 'loads'), settle(ms).then(() => 'stays')]);
  if (location.search === '?removed-later') {
    const element = await add('allow-scripts', (element) => {
      element.src = '/child?removed-later';
    });
    element.removeAttribute('sandbox');
    const outcome = loadsOrStays(element, 2000);
    element.src = '/attachment?removedLater';
    return {attachment: await outcome};
  }
  if (location.search === '?while-loading') {
    const topFrame = await add('allow-scripts allow-same-origin allow-top-navigation', (element) => {
      element.src = '/navigate-top?whileLoading';
    });
    const outer = document.createElement('iframe');
    outer.srcdoc =
        '<iframe src=/child-after-attachment?whileLoading></iframe><script>parent.postMessage("", "*")</script>';
    const parsed = new Promise((resolve) => addEventListener('message', resolve, {once: true}));
    document.body.append(outer);
    await parsed;
    const nested = outer.contentDocument.querySelector('iframe');
    const outerLoads = loaded(outer).then(() => 'loads');
    const nestedLoads = loadsOrStays(nested, 20000);
    topFrame.contentWindow.postMessage('', '*');
    // The navigation fires beforeunload in each frame, after which Blink fires no load event at the documents that they
    // have then: none at the outer frame's, which waits for the nested frame, though it becomes complete.
    const record = {nested: await nestedLoads};
    record.outer = await Promise.race([outerLoads, settle(500).then(() => 'stays')]);
    record.readyStates = [nested, outer].map((element) => element.contentDocument.readyState);
    record.top = location.href;
    return record;
  }
  const record = {};

  // download, in a document whose sandbox keeps its origin but withholds downloads: Blink drops it.
  const keeps = await add('allow-scripts allow-same-origin', (element) => {
    element.srcdoc = '<a id=a download href=/child?kept-origin>a</a>';
  });
  const keepsOutcome = loadsOrStays(keeps, 1500);
  keeps.contentDocument.getElementById('a').click();
  record.downloadOfSandboxThatKeepsOrigin = [await keepsOutcome, keeps.contentDocument.URL];

  // download, in a document that its sandbox gives an opaque origin, which reads no URL of HTTP: the link that the
  // document follows once it has loaded navigates.
  const opaque = document.createElement('iframe');
  opaque.setAttribute('sandbox', 'allow-scripts');
  opaque.src = '/download-link';
  let opaqueLoads = 0;
  const followed = new Promise((resolve) => {
    opaque.addEventListener('load', () => {
      if (++opaqueLoads === 2) resolve('loads');
    });
  });
  document.body.append(opaque);
  record.downloadOfOpaqueOrigin = await Promise.race([followed, settle(5000).then(() => `stays after ${opaqueLoads}`)]);

  // download, in that document, of a blob: URL that it made, which its origin reads: its sandbox drops it, and the
  // document fires no beforeunload of its own, which it tells the server of, but for the one that the top-level
  // navigation below fires in each frame.
  const blob = document.createElement('iframe');
  blob.setAttribute('sandbox', 'allow-scripts');
  blob.src = '/blob-download-link';
  let blobLoads = 0;
  const blobFollowed = new Promise((resolve) => {
    blob.addEventListener('load', () => {
      if (++blobLoads === 2) resolve('loads');
    });
  });
  document.body.append(blob);
  record.downloadOfOwnBlob = await Promise.race([blobFollowed, settle(1500).then(() => `stays after ${blobLoads}`)]);

  // Documents whose sandbox withholds downloads, which start downloads themselves: one whose frame's sandbox goes
  // before it navigates itself, and one whose sandbox lets it navigate the top-level frame. Chrome's renderer holds a
  // navigation to the sandbox of the document that starts it too.
  const ownFrame = await add('allow-scripts', (element) => {
    element.src = '/navigate-self?ownFrame';
  });
  ownFrame.removeAttribute('sandbox');
  const startedOutcomes = {ownFrame: loadsOrStays(ownFrame, 2000)};
  // It navigates when told to, once every frame has loaded: one that still loads by then would fire no load event.
  const topFrame = await add('allow-scripts allow-same-origin allow-top-navigation', (element) => {
    element.src = '/navigate-top?topFrame';
  });

  // Responses that are downloads, to frames whose sandbox, or an ancestor's, withholds downloads or does not, as each
  // frame's navigation starts. The server tells which it read and which it saw closed before their end, and whether a
  // small one, which comes whole at once, left its connection to be used again.
  const frames = {
    sandboxed: await add('allow-scripts', (element) => {
      element.src = '/child?sandboxed';
    }),
    allowDownloads: await add('allow-scripts allow-downloads', (element) => {
      element.src = '/child?allow-downloads';
    }),
    sandboxedLater: await add(null, (element) => {
      element.src = '/child?sandboxed-later';
    }),
    sniffed: await add('allow-scripts', (element) => {
      element.src = '/child?sniffed';
    }),
    small: await add('allow-scripts', (element) => {
      element.src = '/child?small';
    }),
  };
  const outer = await add('allow-scripts allow-same-origin', (element) => {
    element.srcdoc = '<iframe src=/child?nested></iframe>';
  });
  // The outer frame's load waited for the nested frame's.
  frames.nested = outer.contentDocument.querySelector('iframe');
  frames.sandboxedLater.setAttribute('sandbox', 'allow-scripts allow-same-origin');
  const outcomes = {};
  for (const [name, element] of Object.entries(frames)) {
    outcomes[name] = loadsOrStays(element, 2000);
    element.src = {sniffed: '/sniffed', small: '/small-attachment?small'}[name] ?? '/attachment?' + name;
  }
  startedOutcomes.topFrame = loadsOrStays(topFrame, 2000);
  topFrame.contentWindow.postMessage('', '*');
  record.attachments = {};
  for (const [name, outcome] of Object.entries(outcomes)) {
    record.attachments[name] = await outcome;
  }
  record.startedBySandboxed = {};
  for (const [name, outcome] of Object.entries(startedOutcomes)) {
    record.startedBySandboxed[name] = await outcome;
  }
  record.top = location.href;
  record.documents = {
    sandboxedLater: frames.sandboxedLater.contentDocument.URL,
    nested: frames.nested.contentDocument.URL,
  };
  return record;
})()
