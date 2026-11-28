// What a page's requests do with integrity metadata that names Ed25519 public keys, and with a response's message
// signatures, which tests/test_page_accept_signature.py compares with what Chrome 157 did. The server's /r answers with
// the body and the signature lines that its query names, and /seen tells which lines each request numbered n sent.
(async () => {
  const params = new URL(location.href).searchParams;
  const OTHER = params.get('other');
  const K1 = params.get('k1');
  const K2 = params.get('k2');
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
  // The lines of the requests numbered n, by name in lower case, as the server saw them, with Accept-Signature's
  // value and the place of each line that the network stack decides among them.
  const ORDERED = ['origin', 'sec-fetch-site', 'sec-fetch-mode', 'sec-fetch-dest', 'sec-fetch-storage-access',
    'accept-signature', 'referer', 'accept-encoding', 'accept-language', 'cookie', 'priority'];
  const seen = async (n) => {
    const requests = await (await fetch(`/seen?n=${n}`)).json();
    return requests.map(({method, lines}) => {
      const names = lines.map(([name]) => name.toLowerCase()).filter((name) => ORDERED.includes(name));
      const line = (wanted) => lines.find(([name]) => name.toLowerCase() === wanted);
      const signature = line('accept-signature');
      const asked = line('access-control-request-headers');
      return `${method} ${names.join(',')} | ${signature ? signature[1] : '-'}${asked ? ` | asks ${asked[1]}` : ''}`;
    });
  };
  const ed = (key) => `ed25519-${key}`;

  // fetch() with no integrity: every response is held to the signatures that it carries.
  for (const s of ['none', 'k1', 'k2', 'bad', 'expired', 'created', 'othertag', 'sritag', 'notag', 'nokeyid',
    'shortkey', 'alg', 'two', 'twobad', 'inputonly', 'nodigestcomponent', 'notinnerlist', 'parameterized']) {
    await run(`fetch ${s}`, () => fetched(`s=${s}`));
  }
  for (const c of ['method', 'path', 'query', 'queryparam', 'authority', 'scheme', 'target', 'status', 'ctype',
    'accept', 'bs', 'nonce', 'unknown', 'missingheader', 'reqheader']) {
    await run(`fetch component ${c}`, () => fetched(`s=k1&c=${c}&q=v1`));
  }
  await run('fetch digest none signed', () => fetched('s=k1&d=none'));
  await run('fetch digest wrong signed', () => fetched('s=k1&d=wrong'));
  await run('fetch 404 bad', () => fetched('s=bad&status=404'));
  await run('fetch head bad', () => fetched('s=bad', {method: 'HEAD'}));

  // fetch() with keys: a response must be signed with one of them.
  for (const s of ['none', 'k1', 'k2', 'bad', 'othertag', 'sritag', 'two', 'expired']) {
    await run(`fetch keys ${s}`, () => fetched(`s=${s}`, {integrity: ed(K1)}));
  }
  await run('fetch keys k2 of two', () => fetched('s=k2', {integrity: `${ed(K1)} ${ed(K2)}`}));
  await run('fetch keys digest none', () => fetched('s=k1&d=none', {integrity: ed(K1)}));
  await run('fetch keys digest unknown', () => fetched('s=k1&d=unknown', {integrity: ed(K1)}));
  await run('fetch keys digest wrong', () => fetched('s=k1&d=wrong', {integrity: ed(K1)}));
  await run('fetch keys short key', () => fetched('s=k1', {integrity: 'ed25519-AAAA'}));
  await run('fetch keys short and k1', () => fetched('s=k1', {integrity: `ed25519-AAAA ${ed(K1)}`}));
  // The integrity of the body "hello", and of another.
  await run('fetch keys hash right', () => fetched('s=k1',
    {integrity: `${ed(K1)} sha256-LPJNul+wow4m6DsqxbninhsWHlwfp0JecwQzYpOLmCQ=`}));
  await run('fetch keys hash wrong', () => fetched('s=k1',
    {integrity: `${ed(K1)} sha256-2SmKENGwc1g33EvYXaxkGw887yekfl1TpU8vP1svz/o=`}));
  await run('fetch keys cors', () => fetched('s=k1&acao=1', {integrity: ed(K1)}, OTHER));
  await run('fetch keys cors unsigned', () => fetched('s=none&acao=1', {integrity: ed(K1)}, OTHER));
  await run('fetch keys no-cors', () => fetched('s=k1', {integrity: ed(K1), mode: 'no-cors'}, OTHER));
  await run('fetch keys data', () => fetch('data:text/plain,hello', {integrity: ed(K1)}).then((r) => r.text()));
  // A preflight's response is held to its signatures, and `p` names them.
  await run('fetch preflight k1', () => fetched('s=k1&p=k1&acao=1', {headers: {'X-A': '1'}}, OTHER));
  await run('fetch preflight bad', () => fetched('s=k1&p=bad&acao=1', {headers: {'X-A': '1'}}, OTHER));

  // What each request sent.
  await run('lines fetch', async () => {
    await fetched('s=k1&n=1', {integrity: ed(K1)});
    return seen(1);
  });
  await run('lines fetch keys', async () => {
    // The hash fails the fetch, after its lines went.
    await fetched('s=k1&n=2', {integrity: `${ed(K1)} ed25519-AAAA ${ed(K2)} ${ed(K1)} sha256-abc`}).catch(() => null);
    return seen(2);
  });
  await run('lines fetch none', async () => {
    await fetched('s=none&n=3');
    return seen(3);
  });
  await run('lines fetch short key', async () => {
    await fetched('s=k1&n=4', {integrity: 'ed25519-AAAA'}).catch(() => null);
    return seen(4);
  });
  await run('lines fetch cors', async () => {
    await fetched('s=k1&acao=1&n=5', {integrity: ed(K1)}, OTHER);
    return seen(5);
  });
  await run('lines fetch header', async () => {
    await fetched('s=k1&n=6', {integrity: ed(K1), headers: {'X-A': '1'}});
    return seen(6);
  });
  await run('lines redirect', async () => {
    await fetch(`/go?s=k1&n=7`, {integrity: ed(K1)}).then((r) => r.text());
    return seen(7);
  });
  await run('lines script', async () => {
    await element('script', {src: url('s=k1&type=js&b=0&n=8'), integrity: ed(K1)});
    return seen(8);
  });
  await run('lines style', async () => {
    await element('link', {rel: 'stylesheet', href: url('s=k1&type=css&b=a{}&n=9'), integrity: ed(K1)});
    return seen(9);
  });
  await run('lines module', async () => {
    await element('script', {type: 'module', src: url('s=k1&type=js&b=0&n=10'), integrity: ed(K1)});
    return seen(10);
  });
  await run('lines preload', async () => {
    await element('link', {rel: 'preload', as: 'script', href: url('s=k1&type=js&b=0&n=11'), integrity: ed(K1)});
    return seen(11);
  });
  await run('lines xhr', async () => {
    await new Promise((resolve) => {
      const xhr = new XMLHttpRequest();
      xhr.open('GET', url('s=k1&n=12'));
      xhr.onloadend = resolve;
      xhr.send();
    });
    return seen(12);
  });
  // A script's own Accept-Signature, which the CORS checks count, and which the keys' line takes the place of.
  await run('lines own line keys', async () => {
    await fetched('s=k1&n=14', {integrity: ed(K1), headers: {'Accept-Signature': 'mine'}});
    return seen(14);
  });
  await run('lines own line', async () => {
    await fetched('s=none&n=15', {headers: {'Accept-Signature': 'mine'}});
    return seen(15);
  });
  await run('lines own line keys cors', async () => {
    await fetched('s=k1&acao=1&n=16', {integrity: ed(K1), headers: {'Accept-Signature': 'mine'}}, OTHER);
    return seen(16);
  });
  await run('lines own line cors', async () => {
    await fetched('s=none&acao=1&n=17', {headers: {'Accept-Signature': 'mine'}}, OTHER);
    return seen(17);
  });
  await run('lines script cross-site', async () => {
    await element('script', {src: url('s=k1&type=js&b=0&acao=1&n=13', OTHER), integrity: ed(K1),
      crossOrigin: 'anonymous'});
    return seen(13);
  });

  // A document's resources.
  window.ran = [];
  for (const s of ['k1', 'k2', 'bad', 'none']) {
    await run(`script keys ${s}`, () => element('script', {src: url(`s=${s}&type=js&b=ran.push('${s}')`),
      integrity: ed(K1)}));
    await run(`script ${s}`, () => element('script', {src: url(`s=${s}&type=js&b=ran.push('plain ${s}')`)}));
    await run(`module keys ${s}`, () => element('script', {type: 'module',
      src: url(`s=${s}&type=js&b=ran.push('module ${s}')`), integrity: ed(K1)}));
    await run(`style keys ${s}`, () => element('link', {rel: 'stylesheet', href: url(`s=${s}&type=css&b=a{}`),
      integrity: ed(K1)}));
    await run(`preload keys ${s}`, () => element('link', {rel: 'preload', as: 'script',
      href: url(`s=${s}&type=js&b=0`), integrity: ed(K1)}));
    await run(`img ${s}`, () => element('img', {src: url(`s=${s}&type=png`)}));
  }
  await run('script keys cors', () => element('script', {src: url(`s=k1&type=js&acao=1&b=ran.push('cors')`, OTHER),
    integrity: ed(K1), crossOrigin: 'anonymous'}));
  await run('script keys no-cors', () => element('script', {src: url(`s=k1&type=js&b=ran.push('no-cors')`, OTHER),
    integrity: ed(K1)}));
  out.ran = window.ran;

  // A navigation, an XMLHttpRequest and a worker's script are held to their signatures too.
  for (const s of ['k1', 'bad']) {
    await run(`iframe ${s}`, () => new Promise((resolve) => {
      const frame = document.createElement('iframe');
      frame.src = url(`s=${s}&type=html&b=<p>framed</p>`);
      frame.onload = () => {
        let text;
        try {
          text = frame.contentDocument ? frame.contentDocument.body.textContent : 'no document';
        } catch (error) {
          text = error.name;
        }
        resolve(`load ${text}`);
      };
      document.body.append(frame);
    }));
    await run(`xhr ${s}`, () => new Promise((resolve) => {
      const xhr = new XMLHttpRequest();
      xhr.open('GET', url(`s=${s}`));
      xhr.onload = () => resolve(`load ${xhr.status} ${xhr.responseText}`);
      xhr.onerror = () => resolve('error');
      xhr.send();
    }));
    await run(`worker ${s}`, () => new Promise((resolve) => {
      const worker = new Worker(url(`s=${s}&type=js&b=postMessage('worked')`));
      worker.onmessage = (event) => resolve(event.data);
      worker.onerror = () => resolve('error');
    }));
  }
  return out;
})()
