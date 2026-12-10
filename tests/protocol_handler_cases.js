// What navigator.registerProtocolHandler() and unregisterProtocolHandler() give a page: each scheme and URL that
// web-platform-tests' protocol.https.html tries and more, in each pair of the order the checks go in, the conversion of
// the arguments, base URLs, and the navigators of frames: borrowed, removed, navigated away from, sandboxed, of another
// origin, initial about:blank and srcdoc. The page is at http://127.0.0.1:A/app/page?B, a secure context, where B is
// the port of a second server; /echo?HTML of either gives the decoded HTML as a document, and any other path an empty
// one. Each call gives "ok" or what it threw, with the server's ports written as {A} and {B}. The value is a promise for
// a record of sections, which tests/data/protocol_handler_cases.json holds as Chrome gave it.
(async () => {
  const A = location.port;
  const B = location.search.slice(1);
  const plain = (text) => String(text).replaceAll(A, '{A}').replaceAll(B, '{B}');
  const realms = (frames) => [['top', window], ...frames];
  // What a call gave, and for an error the realm of its constructor among `frames`, [name, window] pairs.
  const outcome = (thunk, frames = []) => {
    try {
      const value = thunk();
      return value === undefined ? 'ok' : `returned ${plain(value)}`;
    } catch (error) {
      const realm = realms(frames).find(([, global]) => global && error instanceof global[error.constructor.name]);
      const code = typeof error.code === 'number' ? ` (${error.code})` : '';
      return `${error.constructor.name}${code} ${error.name}: ${plain(error.message)}` +
        (frames.length ? ` [${realm ? realm[0] : 'no realm'}]` : '');
    }
  };
  const both = (scheme, url) => [
    outcome(() => navigator.registerProtocolHandler(scheme, url)),
    outcome(() => navigator.unregisterProtocolHandler(scheme, url)),
  ];
  const loaded = (frame) => new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}));
  const frameAt = async (url, attributes = {}) => {
    const frame = document.createElement('iframe');
    for (const [name, value] of Object.entries(attributes)) {
      frame.setAttribute(name, value);
    }
    frame.src = url;
    document.body.append(frame);
    await loaded(frame);
    return frame;
  };
  const echo = (origin, html) => `${origin}/echo?${encodeURIComponent(html)}`;
  const record = {};

  record.interface = {
    'register in navigator': 'registerProtocolHandler' in navigator,
    'unregister in navigator': 'unregisterProtocolHandler' in navigator,
    'register.length': Navigator.prototype.registerProtocolHandler.length,
    'unregister.length': Navigator.prototype.unregisterProtocolHandler.length,
  };

  // Each scheme with a URL that does not parse, so that the scheme decides: a scheme that passes gets the URL's
  // SyntaxError. The list is protocol.https.html's and protocol.tentative.https.html's, then UTF-16 units whose low byte
  // is an ASCII letter or digit, which Blink's scheme check reads as that byte, and other safelist corners.
  const schemes = [
    'about', 'attachment', 'blob', 'chrome', 'cid', 'data', 'file', 'http', 'https', 'javascript', 'livescript', 'mid',
    'mocha', 'moz-icon', 'opera', 'operamail', 'res', 'resource', 'shttp', 'tcl', 'vbscript', 'view-source', 'ws',
    'wss', 'wyciwyg', 'unrecognized', 'mаilto', 'mailto:', 'mailto://', 'mailto\u0000', 'mailtoo\u0008',
    'mailto\n', 'http://', 'ssh:/', 'magnet:+', 'tel:sip', 'foo', 'fweb+oo', 'web+', 'web+1', 'web+namewithid123',
    'web+namewithtrailingspace ', 'web+préfixewithaccent', 'web+Kelvinsign', 'web+latinsmallletterlongſ',
    'web+dots.are.forbidden', 'web+dashes-are-forbidden', 'web+underscores_are_forbidden', 'web+spaces are forbidden',
    'web+non*alpha*are*forbidden', 'web+digits123areforbidden', '',
    'bitcoin', 'ftp', 'ftps', 'geo', 'im', 'irc', 'ircs', 'magnet', 'mailto', 'matrix', 'mms', 'news', 'nntp',
    'openpgp4fpr', 'sftp', 'sip', 'sms', 'smsto', 'ssh', 'tel', 'urn', 'webcal', 'wtai', 'xmpp', 'BitcoIn', 'Irc',
    'MagneT', 'Matrix', 'SmsTo', 'TEL', 'teL', 'WebCAL', 'WTAI', 'web+myprotocol',
    'web+abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ', 'web+UpperCasedIsLowercased', 'WEB+seeabove',
    'WeB+SeEaBoVe', 'cabal', 'dat', 'did', 'dweb', 'ethereum', 'hyper', 'ipfs', 'ipns', 'ssb',
    'doi', 'payto', 'ext+foo', 'EXT+foo', ' tel', 'tel ', 'š', 'xš', 'teŬ', 'Łtel', 'web+š',
    'šeb+abc', 'webīabc', 'tİl',
  ];
  record.schemes = schemes.map((scheme) => [JSON.stringify(scheme), ...both(scheme, 'https://test:test/')]);

  // Each URL with a safelisted scheme and with one that is refused, as protocol.https.html tries them, so that a
  // refused scheme throws first; the base URL in a message is the page's.
  const href = location.href;
  const urls = [
    '%s', 'foo/%s', `%s${href}`,
    href.replace(location.protocol, `${location.protocol[0]}%s${location.protocol.substring(1)}`),
    href.replace(location.protocol, `${location.protocol}%s`), `${href}/%s`, `${href}#%s`, `${href}?foo=%s`,
    `${href}?foo=%s&bar`, `${href}/%s/bar/baz/`, `${href}/%s/bar/baz/?foo=1337&bar#baz`, `${href}/%s/foo/%s/`,
    '', '%S', 'http://%s.com', 'http://%s.example.com', href.replace(location.hostname, `%s${location.hostname}`),
    href.replace(`:${A}`, `:%s${A}`), `${href}/%`, `${href}/%a`, 'http://example.com', 'http://[v8.:::]//url=%s',
    'https://test:test/',
    'http://example.com/%s', 'https://example.com/%s', 'http://foobar.example.com/%s', 'mailto:%s@example.com',
    'mailto:%s', `chrome://${location.host}/%s`, `foo://${location.host}/%s`, 'about:blank#%s', 'javascript:%s',
    'data:text/html,%s', `ftp://${location.host}/%s`, `https://${location.host}/%s`, `http://localhost:${A}/%s`,
    `http://127.0.0.1:${B}/%s`, `HTTP://127.0.0.1:${A}/%s`, `http://user:pass@127.0.0.1:${A}/%s`, '%%s', '\t%s ',
    '%\ns', 'x\uD800', 'x\uD800%s', '%sé', '/%s?é',
  ];
  record.urls = urls.map((url) => [plain(JSON.stringify(url)), ...both('mailto', url), ...both('x', url)]);
  const blob = URL.createObjectURL(new Blob());
  record.urls.push(['a blob: URL with #%s', ...both('mailto', `${blob}#%s`), ...both('x', `${blob}#%s`)]);
  URL.revokeObjectURL(blob);

  // The base URL that a message names keeps the document's fragment.
  const before = location.href;
  history.replaceState(null, '', `${location.pathname}${location.search}#fragment`);
  record.fragment = both('mailto', 'http://%s.com');
  history.replaceState(null, '', before);

  const order = [];
  const logged = (name, value) => ({toString: () => (order.push(name), value)});
  record.conversion = {
    'order': [outcome(() => navigator.registerProtocolHandler(logged('scheme', 'x'), logged('url', ''))), ...order],
    'no arguments': outcome(() => navigator.registerProtocolHandler()),
    'one argument': outcome(() => navigator.registerProtocolHandler('mailto')),
    'unregister, one argument': outcome(() => navigator.unregisterProtocolHandler('mailto')),
    'a Symbol scheme': outcome(() => navigator.registerProtocolHandler(Symbol('s'), '%s')),
    'a Symbol URL': outcome(() => navigator.registerProtocolHandler('mailto', Symbol('u'))),
    'a scheme that throws': outcome(() => navigator.registerProtocolHandler(
      {toString: () => { throw new RangeError('scheme'); }}, logged('never', '%s'))),
    'null and undefined': both(null, undefined),
    'a number scheme': both(1, '%s'),
    'another receiver': outcome(() => Navigator.prototype.registerProtocolHandler.call({}, 'mailto', '%s')),
    'unregister, another receiver': outcome(() => Navigator.prototype.unregisterProtocolHandler.call({}, 'x', '')),
  };
  let third = false;
  record.conversion['a third argument'] = [
    outcome(() => navigator.registerProtocolHandler('web+test', '%s', {toString: () => { third = true; }})),
    outcome(() => navigator.unregisterProtocolHandler('web+test', '%s', {toString: () => { third = true; }})),
    third,
  ];
  record.conversion['the order after'] = order;

  // A same-origin frame at another path, with a fragment: a call borrowed from the page checks against the frame's
  // document, and so does the frame's own.
  const frame = await frameAt('/blank/frame?q#here');
  const frames = [['frame', frame.contentWindow]];
  const own = frame.contentWindow.navigator;
  record.frame = {
    'borrowed, %s': outcome(() => Navigator.prototype.registerProtocolHandler.call(own, 'mailto', '%s'), frames),
    'borrowed, bad URL': outcome(
      () => Navigator.prototype.registerProtocolHandler.call(own, 'mailto', 'http://%s.com'), frames),
    'borrowed, bad scheme': outcome(() => Navigator.prototype.unregisterProtocolHandler.call(own, 'x', '%s'), frames),
    'its own, bad URL': outcome(() => own.registerProtocolHandler('mailto', 'http://%s.com'), frames),
    'its own, missing %s': outcome(() => own.unregisterProtocolHandler('mailto', ''), frames),
    'its own, no arguments': outcome(() => own.registerProtocolHandler(), frames),
  };

  // Frames whose base URL a base element sets, to another origin and to another path of the page's.
  const elsewhere = await frameAt(echo('', `<!doctype html><base href="http://127.0.0.1:${B}/base/"><body>`));
  const sameBase = await frameAt(echo('', '<!doctype html><base href="/elsewhere/dir/"><body>'));
  record.base = {
    'other origin, %s': outcome(() => elsewhere.contentWindow.navigator.registerProtocolHandler('mailto', '%s')),
    'other origin, bad URL': outcome(
      () => elsewhere.contentWindow.navigator.registerProtocolHandler('mailto', 'http://%s.com')),
    'other origin, absolute': outcome(
      () => elsewhere.contentWindow.navigator.registerProtocolHandler('mailto', `http://127.0.0.1:${A}/%s`)),
    'same origin, %s': outcome(() => sameBase.contentWindow.navigator.registerProtocolHandler('mailto', '%s')),
    'same origin, bad URL': outcome(
      () => sameBase.contentWindow.navigator.unregisterProtocolHandler('mailto', 'http://%s.com')),
  };

  // The initial about:blank of a frame, and a srcdoc document, take the page's base URL.
  const initial = document.createElement('iframe');
  document.body.append(initial);
  const srcdoc = document.createElement('iframe');
  srcdoc.srcdoc = '<!doctype html><body>';
  document.body.append(srcdoc);
  await loaded(srcdoc);
  record.initial = {
    'about:blank, %s': outcome(() => initial.contentWindow.navigator.registerProtocolHandler('mailto', '%s')),
    'about:blank, bad URL': outcome(
      () => initial.contentWindow.navigator.registerProtocolHandler('mailto', 'http://%s.com')),
    'srcdoc, %s': outcome(() => srcdoc.contentWindow.navigator.registerProtocolHandler('mailto', '%s')),
    'srcdoc, bad URL': outcome(() => srcdoc.contentWindow.navigator.unregisterProtocolHandler('mailto', 'http://%s.com')),
  };

  // The navigator of a removed frame, and that of a window that a navigation replaced, check nothing.
  const removed = await frameAt('/blank/removed');
  const removedWindow = removed.contentWindow;
  const removedNavigator = removedWindow.navigator;
  removed.remove();
  const gone = [['removed', removedWindow]];
  const replaced = await frameAt('/blank/replaced');
  const replacedNavigator = replaced.contentWindow.navigator;
  replaced.src = '/blank/next';
  await loaded(replaced);
  record.gone = {
    'removed, bad scheme': outcome(() => removedNavigator.registerProtocolHandler('x', ''), gone),
    'removed, bad URL': outcome(() => removedNavigator.unregisterProtocolHandler('mailto', 'http://%s.com'), gone),
    'removed, borrowed': outcome(() => Navigator.prototype.registerProtocolHandler.call(removedNavigator, 'x', ''), gone),
    'removed, no arguments': outcome(() => removedNavigator.registerProtocolHandler(), gone),
    'removed, a Symbol': outcome(() => removedNavigator.registerProtocolHandler(Symbol('s'), ''), gone),
    'replaced, bad scheme': outcome(() => replacedNavigator.registerProtocolHandler('x', '')),
    'replaced, other origin': outcome(
      () => replacedNavigator.unregisterProtocolHandler('mailto', 'https://example.com/%s')),
    'replaced, borrowed': outcome(
      () => Navigator.prototype.unregisterProtocolHandler.call(replacedNavigator, 'web+1', '')),
  };

  // Frames that run the calls themselves and post what they gave: sandboxed (an opaque origin), sandboxed with its
  // origin, and of another origin.
  const PROBE = `<!doctype html><script>
    const outcome = (thunk) => {
      try {
        return thunk() === undefined ? 'ok' : 'returned';
      } catch (error) {
        return error.constructor.name + ' ' + error.name + ': ' + error.message;
      }
    };
    parent.postMessage({probe: {
      'register in navigator': 'registerProtocolHandler' in navigator,
      'isSecureContext': isSecureContext,
      '%s': outcome(() => navigator.registerProtocolHandler('mailto', '%s')),
      'its URL\\'s origin': outcome(() => navigator.registerProtocolHandler('mailto', location.origin + '/%s')),
      'unregister %s': outcome(() => navigator.unregisterProtocolHandler('mailto', '%s')),
      'bad scheme': outcome(() => navigator.registerProtocolHandler('x', '%s')),
    }}, '*');
  <\/script>`;
  const probe = async (url, attributes) => {
    const posted = new Promise((resolve) => {
      const listener = (event) => {
        if (event.data && event.data.probe) {
          removeEventListener('message', listener);
          resolve(event.data.probe);
        }
      };
      addEventListener('message', listener);
    });
    await frameAt(url, attributes);
    return Object.fromEntries(Object.entries(await posted).map(([key, value]) => [key, plain(value)]));
  };
  record.probes = {
    'sandboxed': await probe(echo('', PROBE), {sandbox: 'allow-scripts'}),
    'sandboxed with its origin': await probe(echo('', PROBE), {sandbox: 'allow-scripts allow-same-origin'}),
    'another origin': await probe(echo(`http://localhost:${A}`, PROBE)),
  };
  return record;
})()
