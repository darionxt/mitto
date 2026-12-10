// Navigations of frames, embeds and objects whose response would be a download
// but has a status of 404, on the DownloadsServer of tests/test_page_frames.py:
// whether the frame loads a document, Chrome's error page, which no script of
// the page reaches, or stays, and what the element fired, which
// test_failed_downloads_of_frames_are_chrome_s() puts beside what the server
// saw of each.
(async () => {
  const settle = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  const loaded = (element) => new Promise(
      (resolve) => element.addEventListener('load', resolve, {once: true}));
  const record = {frames: {}, elements: {}};

  // A frame at a document of its own, which then navigates to `path`: whether
  // it loads within the time or stays, and the document that it shows to the
  // page then.
  const frame = async (name, path, sandbox) => {
    const element = document.createElement('iframe');
    if (sandbox !== null) {
      element.setAttribute('sandbox', sandbox);
    }
    element.src = `/child?${name}`;
    const first = loaded(element);
    document.body.append(element);
    await first;
    const outcome = Promise.race([
      loaded(element).then(() => 'loads'),
      settle(2000).then(() => 'stays'),
    ]);
    element.src = path;
    const loads = await outcome;
    const shown = element.contentDocument;
    record.frames[name] = [loads, shown ? shown.URL : 'no document'];
  };
  await frame('attachment', '/failed-attachment?attachment', null);
  await frame('sniffed', '/failed-sniffed?sniffed', null);
  await frame('mhtml', '/failed-mhtml?mhtml', null);
  // A sandbox that withholds downloads withholds none that failed.
  await frame(
      'sandboxed', '/failed-attachment?sandboxed',
      'allow-scripts allow-same-origin');
  // A 304 aborts, before anything decides whether it is a download.
  await frame('notModified', '/not-modified?html', null);
  await frame('notModifiedAttachment', '/not-modified?attachment', null);

  // A 404 text/plain attachment fails only once the network service has
  // sniffed its body, which the server holds until the page releases it.
  {
    const held = document.createElement('iframe');
    held.src = '/child?held';
    const first = loaded(held);
    document.body.append(held);
    await first;
    let loads = false;
    const load = loaded(held).then(() => { loads = true; });
    held.src = '/held-failed?held';
    await settle(1000);
    const before = loads;
    await fetch('/release?held');
    await Promise.race([load, settle(3000)]);
    record.frames.heldAttachment = [
      before ? 'loads before its body' : 'waits for its body',
      loads ? 'loads' : 'stays',
    ];
  }

  // An embed and an object of a type that a frame shows, whose response is a
  // 404 attachment: the events that each fires within the time, and how many
  // frames the page has then.
  const element = async (name, make) => {
    const fired = [];
    const made = make();
    for (const type of ['load', 'error']) {
      made.addEventListener(type, () => fired.push(type));
    }
    const before = window.length;
    document.body.append(made);
    await settle(2000);
    record.elements[name] = {fired, frames: window.length - before};
  };
  await element('embed', () => {
    const embed = document.createElement('embed');
    embed.type = 'text/html';
    embed.src = '/failed-html-attachment?embed';
    return embed;
  });
  await element('object', () => {
    const object = document.createElement('object');
    object.type = 'text/html';
    object.data = '/failed-html-attachment?object';
    return object;
  });
  return record;
})()
