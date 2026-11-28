// What a page's requests do with a response's Unencoded-Digest line, which tests/test_page_unencoded_digest.py compares
// with what Chrome 157 did. The server's /r answers with the body and the lines that its query names (see the test).
(async () => {
  const OTHER = new URL(location.href).searchParams.get('other');
  const out = {};
  const url = (query, host = location.host) => `http://${host}/r?${query}`;
  const wait = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const run = async (name, act) => {
    try {
      out[name] = await Promise.race([act(), wait(5000).then(() => 'none')]);
    } catch (error) {
      out[name] = `${error.name}: ${error.message}`;
    }
  };
  const fetched = (query, init, host) => fetch(url(query, host), init).then(async (response) =>
    `${response.type} ${response.status} ${response.type === 'opaque' ? '' : await response.text()}`);
  const element = (tag, properties) => new Promise((resolve) => {
    const made = Object.assign(document.createElement(tag), properties);
    made.onload = () => resolve('load');
    made.onerror = () => resolve('error');
    document.body.append(made);
  });

  // fetch(), of the same origin, by what the line asserts.
  for (const digest of ['none', 'right256', 'right512', 'both', 'wrong256', 'wrong512', 'rightwrong', 'unknown',
    'malformed', 'short', 'string', 'innerlist', 'params', 'upper', 'split', 'splitwrong']) {
    await run(`fetch ${digest}`, () => fetched(`d=${digest}`));
  }
  await run('fetch empty right', () => fetched('d=right256&b='));
  await run('fetch empty wrong', () => fetched('d=wrong256&b='));
  await run('fetch gzip decoded', () => fetched('d=right256&enc=gzip'));
  await run('fetch gzip encoded', () => fetched('d=encoded&enc=gzip'));
  await run('fetch 404 wrong', () => fetched('d=wrong256&status=404'));
  await run('fetch head wrong', () => fetched('d=wrong256', {method: 'HEAD'}));
  // The integrity of the body "hello", which its digest contradicts.
  await run('fetch integrity right digest wrong', () =>
    fetched('d=wrong256&b=hello', {integrity: 'sha256-LPJNul+wow4m6DsqxbninhsWHlwfp0JecwQzYpOLmCQ='}));
  await run('fetch cors wrong', () => fetched('d=wrong256&acao=1', {}, OTHER));
  await run('fetch cors right', () => fetched('d=right256&acao=1', {}, OTHER));
  await run('fetch no-cors wrong', () => fetched('d=wrong256', {mode: 'no-cors'}, OTHER));
  await run('fetch no-cors right', () => fetched('d=right256', {mode: 'no-cors'}, OTHER));
  await run('fetch read stream wrong', async () => {
    const response = await fetch(url('d=wrong256'));
    return `${response.status} ${await response.text()}`;
  });

  // XMLHttpRequest, which Blink does not check.
  await run('xhr wrong', () => new Promise((resolve) => {
    const xhr = new XMLHttpRequest();
    xhr.open('GET', url('d=wrong256'));
    xhr.onload = () => resolve(`load ${xhr.status} ${xhr.responseText}`);
    xhr.onerror = () => resolve('error');
    xhr.send();
  }));

  // A document's resources.
  window.ran = [];
  for (const digest of ['right256', 'wrong256']) {
    await run(`script ${digest}`, () => element('script', {src: url(`d=${digest}&type=js&b=ran.push('${digest}')`)}));
    await run(`module ${digest}`, () => element('script', {type: 'module',
      src: url(`d=${digest}&type=js&b=ran.push('module ${digest}')`)}));
    await run(`stylesheet ${digest}`, () => element('link', {rel: 'stylesheet', href: url(`d=${digest}&type=css&b=a{}`)}));
    await run(`preload ${digest}`, () => element('link', {rel: 'preload', as: 'script',
      href: url(`d=${digest}&type=js&b=0`)}));
    await run(`img ${digest}`, () => element('img', {src: url(`d=${digest}&type=png`)}));
    await run(`img naturalWidth ${digest}`, async () => {
      const img = document.createElement('img');
      img.src = url(`d=${digest}&type=png&n=1`);
      await new Promise((resolve) => { img.onload = img.onerror = resolve; document.body.append(img); });
      return img.naturalWidth;
    });
  }
  await run('script cors wrong', () => element('script', {crossOrigin: 'anonymous',
    src: url(`d=wrong256&type=js&acao=1&b=ran.push('cors')`, OTHER)}));
  await run('script no-cors wrong', () => element('script', {src: url(`d=wrong256&type=js&b=ran.push('no-cors')`,
    OTHER)}));
  // The integrity of the body "ran.push('integrity')", which its digest contradicts.
  await run('script integrity right digest wrong', () => element('script', {
    src: url(`d=wrong256&type=js&b=${encodeURIComponent("ran.push('integrity')")}`),
    integrity: 'sha256-gvLislNtq0nwr+M/CPIpO9QF826WlEX8a+pvlMWcFAA='}));
  for (const digest of ['right256', 'wrong256']) {
    await run(`fetch cacheable ${digest}`, () => fetched(`d=${digest}&cache=1`));
    await run(`preload image ${digest}`, () => element('link', {rel: 'preload', as: 'image',
      href: url(`d=${digest}&type=png&n=2`)}));
    await run(`preload fetch ${digest}`, () => element('link', {rel: 'preload', as: 'fetch', crossOrigin: 'anonymous',
      href: url(`d=${digest}&n=3`)}));
    await run(`image document ${digest}`, () => new Promise((resolve) => {
      const frame = document.createElement('iframe');
      frame.src = url(`d=${digest}&type=png&n=4`);
      frame.onload = () => {
        const image = frame.contentDocument && frame.contentDocument.images[0];
        image.decode().then(() => 'decoded', (error) => error.name).then((decoded) =>
          resolve(`${image.naturalWidth} ${image.complete} ${decoded}`));
      };
      document.body.append(frame);
    }));
  }
  for (const digest of ['right256', 'wrong256']) {
    await run(`prefetch ${digest}`, () => element('link', {rel: 'prefetch', href: url(`d=${digest}&n=5`)}));
  }
  // Two scripts of one request, inserted in one task: the first with integrity that its body does not match, the second
  // with none, while the response's digest matches and so forces a check.
  await run('scripts share a forced check', async () => {
    const src = url(`d=right256&type=js&b=${encodeURIComponent("ran.push('shared')")}&n=6`);
    const first = element('script', {src, integrity: 'sha256-2SmKENGwc1g33EvYXaxkGw887yekfl1TpU8vP1svz/o='});
    const second = element('script', {src});
    return `${await first} ${await second}`;
  });
  // A cross-origin image of mode cors, which passes the CORS check, whose body its digest contradicts, then another of the
  // same URL. Its source is scheme-relative, so its currentSrc tells the resolved URL from the source.
  await run('img cors wrong', async () => {
    const src = `//${OTHER}/r?d=wrong256&type=png&acao=1&n=7`;
    const first = document.createElement('img');
    first.crossOrigin = 'anonymous';
    first.src = src;
    const outcome = await new Promise((resolve) => {
      first.onload = () => resolve('load');
      first.onerror = () => resolve('error');
      document.body.append(first);
    });
    const second = await element('img', {crossOrigin: 'anonymous', src});
    const hits = await (await fetch('/hits?n=7')).text();
    return `${outcome} ${first.currentSrc.replace(OTHER, 'OTHER')} ${second} ${hits}`;
  });
  // A script of a status that is not ok, which its digest contradicts too.
  await run('script 300 wrong', () => element('script', {src: url('d=wrong256&type=js&b=0&status=300')}));
  // A redirect to a body that its digest contradicts: the console names the URL that the script asked for.
  await run('script redirected wrong', () => element('script', {src: `http://${location.host}/go?d=wrong256&type=js&b=0`}));
  out.ran = window.ran;

  // A frame's navigation and a worker's script, which Blink does not check.
  await run('iframe wrong', () => new Promise((resolve) => {
    const frame = document.createElement('iframe');
    frame.src = url('d=wrong256&type=html&b=<p>framed</p>');
    frame.onload = () => resolve(`load ${frame.contentDocument && frame.contentDocument.body.textContent}`);
    document.body.append(frame);
  }));
  await run('worker wrong', () => new Promise((resolve) => {
    const worker = new Worker(url(`d=wrong256&type=js&b=postMessage('worked')`));
    worker.onmessage = (event) => resolve(event.data);
    worker.onerror = () => resolve('error');
  }));
  return out;
})()
