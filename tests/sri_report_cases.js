// What a page's scripts, modules, sheets and preloads do with the integrity report of a resource that they share or
// that was redirected, which tests/test_page_sri_reports.py compares with what Chrome 157 did. The server's /r answers
// with the body and status that its query names, and /go redirects to it.
(async () => {
  const out = {};
  const wait = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const run = async (name, act) => {
    try {
      out[name] = await Promise.race([act(), wait(5000).then(() => 'none')]);
    } catch (error) {
      out[name] = `${error.name}: ${error.message}`;
    }
  };
  // The integrity of a body that none of the responses has.
  const BAD = 'sha256-2SmKENGwc1g33EvYXaxkGw887yekfl1TpU8vP1svz/o=';
  const script = (src, b) => `/r?type=js&b=${encodeURIComponent(b)}&n=${src}`;
  const made = (tag, properties) => {
    const element = Object.assign(document.createElement(tag), properties);
    const event = new Promise((resolve) => {
      element.onload = () => resolve('load');
      element.onerror = () => resolve('error');
    });
    document.head.append(element);
    return event;
  };
  window.ran = [];

  // A module and a classic script of mode cors that share one request, the classic one with metadata that fails.
  await run('module shares a failing script', async () => {
    const src = script('shared-module', "ran.push('shared')");
    const classic = made('script', {src, crossOrigin: 'anonymous', integrity: BAD});
    const module = made('script', {src, type: 'module'});
    return `${await classic} ${await module}`;
  });
  // Two classic scripts that share one request, the second with no metadata.
  await run('script shares a failing script', async () => {
    const src = script('shared-classic', "ran.push('second')");
    const first = made('script', {src, integrity: BAD});
    const second = made('script', {src});
    return `${await first} ${await second}`;
  });
  await run('script 300', () => made('script', {src: `${script('three-hundred', '0')}&status=300`, integrity: BAD}));
  await run('script redirected', () =>
    made('script', {src: `/go?type=js&b=0&n=redirected-script`, integrity: BAD}));
  await run('module redirected', () =>
    made('script', {src: `/go?type=js&b=0&n=redirected-module`, type: 'module', integrity: BAD}));
  await run('sheet redirected', () =>
    made('link', {rel: 'stylesheet', href: `/go?type=css&b=a{}&n=redirected-sheet`, integrity: BAD}));
  // A link preload whose metadata fails, then a script with the same metadata that takes it.
  await run('preload', async () => {
    const href = script('preload', "ran.push('preload')");
    const preload = await made('link', {rel: 'preload', as: 'script', href, integrity: BAD});
    const taken = await made('script', {src: href, integrity: BAD});
    return `${preload} ${taken}`;
  });
  // A preload as fetch, which Blink streams to no resource, with metadata that its body matches: "hello"'s.
  await run('preload fetch right', () => made('link', {rel: 'preload', as: 'fetch', crossOrigin: 'anonymous',
    href: '/r?n=preload-fetch', integrity: 'sha256-LPJNul+wow4m6DsqxbninhsWHlwfp0JecwQzYpOLmCQ='}));
  await run('preload fetch wrong', () => made('link', {rel: 'preload', as: 'fetch', crossOrigin: 'anonymous',
    href: '/r?n=preload-fetch-wrong', integrity: BAD}));
  // A link preload that takes the preload scanner's request for a script: in a frame whose parser waits for a
  // script, the scanner preloads the next script, which has metadata that fails, and the script that the parser waits
  // for then inserts a link preload of it with the same metadata.
  await run('scanned preload', () => new Promise((resolve) => {
    window.got = resolve;
    const scanned = script('scanned', "parent.ran.push('scanned')");
    const insert = `document.head.append(Object.assign(document.createElement('link'), {rel: 'preload', as: 'script', ` +
      `href: ${JSON.stringify(scanned)}, integrity: '${BAD}', onload() { parent.got('load'); }, ` +
      `onerror() { parent.got('error'); }}));`;
    const frame = document.createElement('iframe');
    frame.srcdoc = `<script src="${script('blocking', insert)}"></script><script src="${scanned}" integrity="${BAD}">` +
      '</script>';
    document.body.append(frame);
  }));
  // The scanner's own request for a link preload takes its request for a script before it, and makes nothing a link
  // preload's: the script that the parser waits for inserts a script of no metadata, which takes the resource and
  // runs, before the parser reaches the script and the link.
  await run('scanned link', () => new Promise((resolve) => {
    window.got = resolve;
    const scanned = script('scanned-link', "parent.ran.push('scanned link')");
    const insert = `document.head.append(Object.assign(document.createElement('script'), {src: ` +
      `${JSON.stringify(scanned)}, onload() { parent.got('load'); }, onerror() { parent.got('error'); }}));`;
    const frame = document.createElement('iframe');
    frame.srcdoc = `<script src="${script('blocking-link', insert)}"></script>` +
      `<script src="${scanned}" integrity="${BAD}"></script>` +
      `<link rel=preload as=script href="${scanned}" integrity="${BAD}">`;
    document.body.append(frame);
  }));
  // An @import of a sheet that a link preloaded with metadata that fails, and the import inside it.
  await run('import of a failed preload', async () => {
    const href = `/r?type=css&b=${encodeURIComponent('@import url("/r?type=css&b=p{}&n=nested-import");')}&n=imported`;
    const preload = await made('link', {rel: 'preload', as: 'style', href, integrity: BAD});
    const style = made('style', {textContent: `@import url("${href}");`});
    const outcome = await style;
    await wait(300);
    return `${preload} ${outcome} ${await (await fetch('/hits?n=nested-import')).text()}`;
  });
  // A sheet that takes a link preload whose fetch failed.
  await run('sheet of a failed preload', async () => {
    const href = '/r?type=css&b=a{}&status=404&n=failed-preload';
    const preload = await made('link', {rel: 'preload', as: 'style', href});
    const sheet = await made('link', {rel: 'stylesheet', href});
    return `${preload} ${sheet} ${await (await fetch('/hits?n=failed-preload')).text()}`;
  });
  // A cacheable sheet whose metadata fails, an @import that takes it, and then a sheet of no metadata.
  await run('sheet after a failed import', async () => {
    const href = '/r?type=css&b=a{}&cache=1&n=after-import';
    const first = await made('link', {rel: 'stylesheet', href, integrity: BAD});
    const imported = await made('style', {textContent: `@import url("${href}");`});
    const last = await made('link', {rel: 'stylesheet', href});
    return `${first} ${imported} ${last} ${await (await fetch('/hits?n=after-import')).text()}`;
  });
  // The same in a frame's markup, while it loads, when each takes the first's resource.
  await run('sheet after a failed import while loading', () => new Promise((resolve) => {
    const seen = [];
    window.sheetDone = async (outcome) => {
      seen.push(outcome);
      // Chrome's order of the first two varies.
      if (seen.length === 3) {
        resolve(`${seen.sort().join(' ')} ${await (await fetch('/hits?n=after-import-loading')).text()}`);
      }
    };
    const href = '/r?type=css&b=a{}&cache=1&n=after-import-loading';
    const frame = document.createElement('iframe');
    frame.srcdoc = `<link rel=stylesheet href="${href}" integrity="${BAD}" onload="parent.sheetDone('first load')"` +
      ` onerror="parent.sheetDone('first error')">` +
      `<style onload="parent.sheetDone('import load')" onerror="parent.sheetDone('import error')">` +
      `@import url("${href}");</style>` +
      `<link rel=stylesheet href="${href}" onload="parent.sheetDone('last load')"` +
      ` onerror="parent.sheetDone('last error')">`;
    document.body.append(frame);
  }));
  out.ran = window.ran;
  return out;
})()
