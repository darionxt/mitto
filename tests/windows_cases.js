// Windows that a page opens: what window.open(), a link and a form give, what the window they open sees, the messages
// between the two, and what close() does. /case?c=NAME runs case NAME in a page of origin A, whose windows load /popup or /p, and posts what it saw to
// /result once it is done. tests/data/windows_cases.json holds what Chrome gave for the same scripts, with the console.
const PORT = location.port || document.currentScript.src.split(':')[2].split('/')[0];
const A = `http://127.0.0.1:${PORT}`, B = `http://localhost:${PORT}`;
const query = new URLSearchParams(location.search);
const C = query.get('c');
const plain = (text) => String(text).replaceAll(A, 'A').replaceAll(B, 'B');
const told = ({name, message}) => plain(`${name}: ${message}`);
const task = () => new Promise((resolve) => setTimeout(resolve, 0));
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

// What the case saw, in order. A window of the page's origin that it opened adds to it too, through its opener.
const LOG = [];
const note = (...words) => LOG.push(words.map(plain).join(' '));
// What a window that the case's window opened calls, through its opener.
window.note = note;
// The messages that came to the case's window, and those that it waits for.
const inbox = [];
const waiting = [];
const take = (event) => {
  const index = waiting.findIndex(({kind}) => event.data?.kind === kind);
  if (index < 0) return inbox.push(event);
  waiting.splice(index, 1)[0].resolve(event);
};
const message = (kind) => {
  const index = inbox.findIndex((event) => event.data?.kind === kind);
  if (index >= 0) return Promise.resolve(inbox.splice(index, 1)[0]);
  return new Promise((resolve) => waiting.push({kind, resolve}));
};
// A channel of the page's origin, made only where a case needs one, which a window with no opener speaks by.
let opened;
const channel = () => (opened ??= new BroadcastChannel('cases'));
const said = (kind) => new Promise((resolve) => {
  const listen = (event) => {
    if (event.data?.kind !== kind) return;
    channel().removeEventListener('message', listen);
    resolve(event.data);
  };
  channel().addEventListener('message', listen);
});

// What a window sees of itself.
const facts = () => ({
  opener: opener === null ? 'null' : 'set',
  name: JSON.stringify(name),
  length: history.length,
  bars: ['locationbar', 'menubar', 'personalbar', 'scrollbars', 'statusbar', 'toolbar'].map((bar) => window[bar].visible).join(','),
  visibility: document.visibilityState,
  origin: plain(origin),
  referrer: plain(document.referrer) || '-',
  session: sessionStorage.getItem('x') ?? '-',
});
const noteFacts = (who, seen) => {
  for (const key of Object.keys(seen).sort()) note(who, key, seen[key]);
};

const popup = (origin = A, rest = '') => `${origin}/popup?c=${encodeURIComponent(C)}${rest}`;

// A credentialless frame of the case's origin opens a window, with the features that `opens` names, which tells the case's
// window what it sees through the origin's channel, and what the name of the case's window finds from there.
const credentialless = async (opens) => {
  name = 'main';
  sessionStorage.setItem('x', 'opener');
  const ready = said('ready');
  const frame = document.createElement('iframe');
  frame.credentialless = true;
  frame.src = `${A}/p?c=${encodeURIComponent(C)}&credentialless=${opens}`;
  document.body.append(frame);
  note('open gave', (await message('opened')).data.gave);
  const seen = await ready;
  noteFacts('popup', seen.facts);
  note('popup found', seen.found);
  channel().close();
};

// A link of the case's page, with `attributes`, that a click from a script follows.
const follow = (attributes, href = popup(A, '&channel=1')) => {
  const link = document.createElement('a');
  link.href = href;
  link.textContent = 'link';
  for (const [key, value] of Object.entries(attributes)) link.setAttribute(key, value);
  document.body.append(link);
  link.click();
};
// An SVG a of the case's page, with `attributes`, some of the xlink namespace, that a script's click follows.
const followSvg = (attributes) => {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  const link = document.createElementNS('http://www.w3.org/2000/svg', 'a');
  link.setAttribute('href', popup(A, '&channel=1'));
  for (const [key, value] of Object.entries(attributes)) {
    if (key.startsWith('xlink:')) link.setAttributeNS('http://www.w3.org/1999/xlink', key, value);
    else link.setAttribute(key, value);
  }
  svg.append(link);
  document.body.append(svg);
  link.dispatchEvent(new MouseEvent('click', {bubbles: true, cancelable: true}));
};
// A form of the case's page, with `attributes` and a hidden input for each of `fields`.
const makeForm = (attributes, fields) => {
  const form = document.createElement('form');
  for (const [key, value] of Object.entries(attributes)) form.setAttribute(key, value);
  for (const [key, value] of Object.entries(fields)) {
    const input = document.createElement('input');
    input.type = 'hidden';
    input.name = key;
    input.value = value;
    form.append(input);
  }
  document.body.append(form);
  return form;
};
// A form that POSTs q=1 to a window's page, which speaks by the origin's channel, with `attributes`.
const post = (attributes) => makeForm({method: 'post', action: popup(A, '&channel=1'), ...attributes}, {q: '1'});
// A frame of the case's page named f, once it has loaded, and its next load, which the case waits for.
const namedFrame = async () => {
  const frame = document.createElement('iframe');
  frame.name = 'f';
  frame.src = `${A}/p?c=${encodeURIComponent(C)}&frame=1`;
  await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });
  return {loaded: new Promise((resolve) => { frame.onload = resolve; })};
};
// What a window of the case posted to /told, as it can tell no opener, or null if none did in time.
const heard = async () => JSON.parse(await (await fetch(`${A}/told?c=${encodeURIComponent(C)}`)).text());
const tell = (seen) => fetch(`${A}/told?c=${encodeURIComponent(C)}`, {method: 'POST', mode: 'no-cors', body: JSON.stringify(seen)});
// What `read` gives once it holds, or once three seconds have passed.
const until = async (read) => {
  for (let tries = 0; tries < 60 && !read(); tries++) await wait(50);
  return read();
};
// A frame in a sandbox of `tokens` opens a window of `url`, and tells the case's window what open() gave and whether the
// window reads closed, at once and once it is closed or three seconds have passed.
const boxedOpen = (tokens, url) => {
  const frame = document.createElement('iframe');
  frame.sandbox = tokens;
  frame.srcdoc = `<script>(async () => {
    const w = open(${JSON.stringify(url)});
    const at = w === null ? 'null' : w.closed;
    for (let tries = 0; w && tries < 60 && !w.closed; tries++) await new Promise((resolve) => setTimeout(resolve, 50));
    parent.postMessage({kind: 'boxed', gave: w === null ? 'null' : 'a window', at, later: w === null ? 'null' : w.closed}, '*');
  })();<\/script>`;
  document.body.append(frame);
};
const noteBoxed = async () => {
  const boxed = (await message('boxed')).data;
  note('open gave', boxed.gave);
  note('closed at once', boxed.at);
  note('closed later', boxed.later);
};
// A window that the case opens and that a policy cuts from it: what open() gave, what the window sees, and its closed.
const cut = async (url, target = 'w') => {
  const w = open(url, target);
  note('open gave', w === null ? 'null' : 'a window');
  note('closed at once', w?.closed);
  noteFacts('popup', (await heard())?.facts ?? {told: 'nothing'});
  note('closed later', await until(() => w.closed));
  return w;
};
// A window that the case opens and keeps, which tells it what it sees.
const kept = async (url, target = 'w') => {
  const w = open(url, target);
  const ready = await message('ready');
  note('source is it', ready.source === w);
  noteFacts('popup', ready.data.facts);
  note('closed', w.closed);
  return w;
};
// A window of about:blank that the case's window opens, whose document it opens and writes to where `opens` says, and
// which it then sends to a page of no policy that tells what it sees.
const blankGoes = async (opens) => {
  const w = open('about:blank', 'w');
  if (opens) {
    w.document.open();
    w.document.write('<!doctype html><p>written</p>');
    w.document.close();
  }
  w.location.href = popup(A, '&tell=1');
  noteFacts('popup', (await heard())?.facts ?? {told: 'nothing'});
  return w;
};

const CASES = {
  async 'tab'() {
    sessionStorage.setItem('x', 'opener');
    const w = open(popup());
    note('open gave', w === null ? 'null' : 'a window');
    note('closed', w.closed);
    note('name', JSON.stringify(w.name));
    note('url at once', w.location.href);
    note('opener of it', w.opener === window);
    const ready = await message('ready');
    note('source is it', ready.source === w);
    note('from', ready.origin);
    noteFacts('popup', ready.data.facts);
    note('url', w.location.href);
    note('session here', sessionStorage.getItem('x'));
    w.postMessage({kind: 'ping'}, '*');
    const pong = await message('pong');
    note('pong', pong.data.origin, pong.data.source);
    w.close();
    note('closed after close()', w.closed);
    await task();
    note('closed a task later', w.closed);
    await wait(500);
    note('closed later', w.closed, w.opener === null, w.length, JSON.stringify(w.name));
    w.postMessage({kind: 'late'}, '*');
    note('posted to it');
  },
  async 'popup'() {
    const w = open(popup(), '', 'width=500,height=400');
    const ready = await message('ready');
    noteFacts('popup', ready.data.facts);
    note('name', JSON.stringify(w.name));
    w.close();
    await wait(300);
    note('closed', w.closed);
  },
  async 'popup=1'() {
    const w = open(popup(), '_blank', 'popup=1');
    noteFacts('popup', (await message('ready')).data.facts);
    w.close();
  },
  async 'popup=0'() {
    const w = open(popup(), '_blank', 'width=500, popup=0');
    noteFacts('popup', (await message('ready')).data.facts);
    w.close();
  },
  async 'cross'() {
    const w = open(popup(B));
    const ready = await message('ready');
    note('source is it', ready.source === w);
    note('from', ready.origin);
    noteFacts('popup', ready.data.facts);
    try {
      note('document', w.document.URL);
    } catch (error) {
      note('document', told(error));
    }
    note('closed', w.closed);
    // Of another origin than the window's: the window's console says so.
    w.postMessage({kind: 'ping'}, A);
    w.postMessage({kind: 'ping'}, B);
    const pong = await message('pong');
    note('pong', pong.data.origin, pong.data.source);
    w.close();
    note('closed after close()', w.closed);
    await wait(500);
    note('closed later', w.closed);
  },
  async 'noopener'() {
    sessionStorage.setItem('x', 'opener');
    const ready = said('ready');
    note('open gave', open(popup(A, '&channel=1'), '_blank', 'noopener'));
    noteFacts('popup', (await ready).facts);
  },
  async 'noopener named'() {
    const ready = said('ready');
    note('open gave', open(popup(A, '&channel=1'), 'named', 'noopener'));
    noteFacts('popup', (await ready).facts);
  },
  async 'noopener popup'() {
    const ready = said('ready');
    note('open gave', open(popup(A, '&channel=1'), '_blank', 'noopener,width=500'));
    noteFacts('popup', (await ready).facts);
  },
  async 'noreferrer'() {
    sessionStorage.setItem('x', 'opener');
    const ready = said('ready');
    note('open gave', open(popup(A, '&channel=1'), '_blank', 'noreferrer'));
    noteFacts('popup', (await ready).facts);
  },
  async 'session'() {
    sessionStorage.setItem('x', 'opener');
    const w = open(popup(A, '&set=popup'));
    noteFacts('popup', (await message('ready')).data.facts);
    note('session here', sessionStorage.getItem('x'));
    sessionStorage.setItem('x', 'later');
    w.postMessage({kind: 'read'}, '*');
    note('session there', (await message('read')).data.value);
    w.close();
  },
  async 'named'() {
    const first = open(popup(A, '&n=1'), 'w');
    noteFacts('first', (await message('ready')).data.facts);
    const second = open(popup(A, '&n=2'), 'w');
    note('same window', first === second);
    noteFacts('second', (await message('ready')).data.facts);
    const third = open('', 'w');
    note('found', third === first);
    note('url', third.location.href);
    window.name = 'main';
    third.postMessage({kind: 'find'}, '*');
    note('found the opener', (await message('found')).data.value);
    third.postMessage({kind: 'disown'}, '*');
    note('disowned', (await message('disowned')).data.value);
    note('found again', open('', 'w') === first);
    third.postMessage({kind: 'opener'}, '*');
    note('opener again', (await message('opener')).data.value);
    first.close();
  },
  async 'blank'() {
    const w = open();
    note('url', w.location.href);
    note('referrer', plain(w.document.referrer) || '-');
    note('ready state', w.document.readyState);
    note('same origin', w.origin === origin);
    note('loaded', w.document.body === null ? 'no body' : 'body');
    w.addEventListener('load', () => note('load'));
    await wait(200);
    note('ready state later', w.document.readyState);
    note('url later', w.location.href);
    w.close();
  },
  async 'about:blank'() {
    const w = open('about:blank', 'b');
    note('url', w.location.href);
    note('referrer', plain(w.document.referrer) || '-');
    note('ready state', w.document.readyState);
    note('name', w.name);
    w.addEventListener('load', () => note('load'));
    await wait(200);
    note('ready state later', w.document.readyState);
    w.close();
  },
  async 'data'() {
    const w = open('data:text/html,<p>data');
    note('open gave', w === null ? 'null' : 'a window');
    await wait(500);
    note('url', w.location.href);
    note('closed', w.closed);
    w.close();
  },
  async 'javascript'() {
    window.ran = (text) => note('ran', text);
    const w = open("javascript:opener.ran(String(location) + ' ' + (opener === null))");
    note('open gave', w === null ? 'null' : 'a window');
    await wait(500);
    note('url', w.location.href);
    w.close();
  },
  async 'navigated'() {
    const w = open(popup(A, '&hops=2'));
    noteFacts('popup', (await message('ready')).data.facts);
    w.postMessage({kind: 'close'}, '*');
    await wait(500);
    note('closed', w.closed);
  },
  async 'beforeunload'() {
    const w = open(popup(A, '&keep=1'));
    await message('ready');
    w.close();
    note('closed after close()', w.closed);
    await wait(500);
    note('closed later', w.closed);
  },
  async 'sandboxed'() {
    // A frame whose sandbox reaches the windows that it opens opens one, which tells the case's window what it sees.
    const frame = document.createElement('iframe');
    frame.sandbox = 'allow-scripts allow-popups';
    frame.srcdoc = `<script>open(${JSON.stringify(popup(A, '&sandboxed=1'))});<\/script>`;
    document.body.append(frame);
    const ready = await message('ready');
    note('from', ready.origin);
    for (const key of Object.keys(ready.data.seen).sort()) note('popup', key, ready.data.seen[key]);
  },
  async 'sandboxed download'() {
    // A window that a sandboxed frame opens keeps the frame's sandbox, which withholds its downloads, also of a navigation
    // that the case's window, in no sandbox, starts.
    const ready = said('ready');
    const frame = document.createElement('iframe');
    frame.sandbox = 'allow-scripts allow-popups allow-same-origin';
    frame.srcdoc = `<script>open(${JSON.stringify(popup(A, '&channel=1'))}, 'boxed');<\/script>`;
    document.body.append(frame);
    await ready;
    const w = open(`${A}/download?c=${encodeURIComponent(C)}`, 'boxed');
    await wait(1000);
    note('still at', w.location.pathname);
    channel().close();
    w.close();
  },
  async 'frame moves top'() {
    // A frame of another site in a window that the case's window opened navigates the window's top-level frame to its own
    // site, with no user activation, which the content setting that allows pop-ups lets it do, as it allows redirects.
    const w = open(popup(A, '&moves=1'));
    const moved = await Promise.race([message('moved'), wait(3000).then(() => null)]);
    note('moved to', moved ? moved.data.where : 'nowhere');
    w.close();
  },
  async 'credentialless'() {
    // A credentialless frame opens a window by name, which Chrome's browser opens with no opener and no name, though the
    // frame's renderer copied the sessionStorage of its tab for it, as it does for a window that it opens with an opener.
    await credentialless('1');
  },
  async 'credentialless noopener'() {
    // With noopener, the frame's renderer copies none.
    await credentialless('noopener');
  },
  async 'cluster'() {
    // A frame of B in a sandbox, whose opaque origin's precursor is B, is there as a window that the case's window opens
    // asks for a site-keyed agent cluster for B, which the browsing context group that the two share keeps at its default.
    const frame = document.createElement('iframe');
    frame.sandbox = 'allow-scripts';
    frame.src = `${B}/p?c=${encodeURIComponent(C)}&inner=1`;
    await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });
    open(popup(B, '&cluster=0'));
    note('popup cluster', (await message('ready')).data.cluster);
  },
  async 'cluster alone'() {
    // With no document of B there before, it has the site-keyed one that it asks for.
    open(popup(B, '&cluster=0'));
    note('popup cluster', (await message('ready')).data.cluster);
  },
  async 'frame'() {
    const frame = document.createElement('iframe');
    frame.src = `${A}/p`;
    const loaded = new Promise((resolve) => { frame.onload = resolve; });
    document.body.append(frame);
    await loaded;
    frame.contentWindow.close();
    await wait(300);
    note('frame there', frame.isConnected, frame.contentWindow !== null, frame.contentWindow.closed);
  },
  async 'opener closes'() {
    const listening = said('listening');
    const w = open(popup(A, '&opens=1'));
    const ready = await message('ready');
    note('it opened', ready.data.opened);
    w.postMessage({kind: 'close'}, '*');
    note('closed', await until(() => w.closed));
    await listening;
    channel().postMessage({kind: 'ask'});
    noteFacts('grandchild', (await said('answer')).facts);
  },
  async 'self'() {
    const w = open(popup(A, '&self=1'));
    await message('ready');
    await wait(500);
    note('closed', w.closed);
  },
  // Links and forms that target a window by name, a new one for _blank or a name of no frame, which takes no opener for
  // _blank unless rel has opener, and none for noopener or noreferrer.
  async 'link blank'() {
    sessionStorage.setItem('x', 'opener');
    const ready = said('ready');
    follow({target: '_blank'});
    noteFacts('popup', (await ready).facts);
  },
  async 'link blank opener'() {
    sessionStorage.setItem('x', 'opener');
    follow({target: '_blank', rel: 'opener'}, popup());
    const ready = await message('ready');
    note('from', ready.origin);
    noteFacts('popup', ready.data.facts);
    ready.source.close();
  },
  async 'link blank opener upper'() {
    // A link's rel in any case.
    follow({target: '_blank', rel: 'OPENER'}, popup());
    const ready = await message('ready');
    noteFacts('popup', ready.data.facts);
    ready.source.close();
  },
  async 'link blank noreferrer'() {
    const ready = said('ready');
    follow({target: '_blank', rel: 'noreferrer'});
    noteFacts('popup', (await ready).facts);
  },
  async 'link blank noreferrer opener'() {
    const ready = said('ready');
    follow({target: '_blank', rel: 'opener noreferrer'});
    noteFacts('popup', (await ready).facts);
  },
  async 'link named'() {
    follow({target: 'w'}, popup(A, '&k=1'));
    const first = await message('ready');
    noteFacts('first', first.data.facts);
    follow({target: 'w'}, popup(A, '&k=2'));
    const second = await message('ready');
    note('same window', second.source === first.source);
    noteFacts('second', second.data.facts);
    second.source.close();
  },
  async 'link named noopener'() {
    const ready = said('ready');
    follow({target: 'w', rel: 'noopener'});
    noteFacts('popup', (await ready).facts);
  },
  async 'link cross'() {
    follow({target: '_blank', rel: 'opener'}, popup(B));
    const ready = await message('ready');
    note('from', ready.origin);
    noteFacts('popup', ready.data.facts);
    ready.source.close();
  },
  async 'link base blank'() {
    const base = document.createElement('base');
    base.target = '_blank';
    document.head.append(base);
    const ready = said('ready');
    follow({});
    noteFacts('popup', (await ready).facts);
  },
  async 'link area'() {
    const ready = said('ready');
    const area = document.createElement('area');
    area.href = popup(A, '&channel=1');
    area.target = '_blank';
    document.body.append(area);
    area.click();
    noteFacts('popup', (await ready).facts);
  },
  async 'link svg'() {
    const ready = said('ready');
    followSvg({target: '_blank'});
    noteFacts('popup', (await ready).facts);
  },
  async 'link svg show new'() {
    const ready = said('ready');
    followSvg({'xlink:show': 'new'});
    noteFacts('popup', (await ready).facts);
  },
  async 'link svg opener'() {
    const ready = said('ready');
    followSvg({target: '_blank', rel: 'opener'});
    noteFacts('popup', (await ready).facts);
  },
  async 'link javascript'() {
    // A new window with no opener does not run a javascript: URL, which would ask for /p.
    follow({target: '_blank'}, `javascript:void fetch('${A}/p?c=${encodeURIComponent(C)}&ran=1')`);
    await wait(1000);
    note('done');
  },
  async 'open javascript noopener'() {
    open(`javascript:void fetch('${A}/p?c=${encodeURIComponent(C)}&ran=1')`, '_blank', 'noopener');
    await wait(1000);
    note('done');
  },
  async 'link noreferrer frame'() {
    // noreferrer holds for a frame that is there too.
    const {loaded} = await namedFrame();
    follow({target: 'f', rel: 'noreferrer'}, `${A}/p?c=${encodeURIComponent(C)}&into=1`);
    await loaded;
    note('loaded');
  },
  async 'form get'() {
    const ready = said('ready');
    makeForm({action: `${A}/popup`, target: '_blank'}, {c: C, channel: '1', q: '1'}).submit();
    noteFacts('popup', (await ready).facts);
  },
  async 'form post'() {
    sessionStorage.setItem('x', 'opener');
    const ready = said('ready');
    post({target: '_blank'}).submit();
    noteFacts('popup', (await ready).facts);
  },
  async 'form post opener'() {
    sessionStorage.setItem('x', 'opener');
    post({target: '_blank', rel: 'opener', action: popup()}).submit();
    const ready = await message('ready');
    noteFacts('popup', ready.data.facts);
    ready.source.close();
  },
  async 'form post opener upper'() {
    // A form's rel in its own case alone.
    const ready = said('ready');
    post({target: '_blank', rel: 'OPENER'}).submit();
    noteFacts('popup', (await ready).facts);
  },
  async 'form csp'() {
    // A form's new window with no opener whose load the form's form-action refuses, which Chrome's browser reports.
    const meta = document.createElement('meta');
    meta.httpEquiv = 'Content-Security-Policy';
    meta.content = "form-action 'none'";
    document.head.append(meta);
    const seen = new Promise((resolve) => addEventListener('securitypolicyviolation', resolve, {once: true}));
    post({target: '_blank'}).submit();
    const event = await Promise.race([seen, wait(2000)]);
    note('violation', event ? [event.violatedDirective, event.blockedURI, event.disposition, `"${event.sourceFile}"`,
                               event.lineNumber, event.columnNumber].join(' ') : 'none');
  },
  async 'form post noreferrer'() {
    const ready = said('ready');
    post({target: '_blank', rel: 'noreferrer'}).submit();
    noteFacts('popup', (await ready).facts);
  },
  async 'form post named'() {
    post({target: 'w', action: popup()}).submit();
    const ready = await message('ready');
    noteFacts('popup', ready.data.facts);
    ready.source.close();
  },
  async 'form formtarget'() {
    const ready = said('ready');
    const form = post({});
    const button = document.createElement('button');
    button.formTarget = '_blank';
    form.append(button);
    button.click();
    noteFacts('popup', (await ready).facts);
  },
  async 'form base blank'() {
    const base = document.createElement('base');
    base.target = '_blank';
    document.head.append(base);
    const ready = said('ready');
    post({}).submit();
    noteFacts('popup', (await ready).facts);
  },
  async 'form noreferrer frame'() {
    // A form's noreferrer leaves the referrer of a frame that is there.
    const {loaded} = await namedFrame();
    makeForm({method: 'post', action: `${A}/p?c=${encodeURIComponent(C)}&into=1`, target: 'f', rel: 'noreferrer'},
             {q: '1'}).submit();
    await loaded;
    note('loaded');
  },
  async 'form sandboxed'() {
    // A sandboxed frame that may open windows but not submit forms: its form's new window, with no opener, and one
    // that has one, which a name keeps.
    const frame = document.createElement('iframe');
    frame.sandbox = 'allow-scripts allow-popups';
    const form = (target, rel) => `<form method=post action="${popup(A, `&boxed=${target}`)}" target=${target} rel=${rel}>`
      + '<input type=hidden name=q value=1></form>';
    frame.srcdoc = `${form('_blank', 'noopener')}${form('w', 'opener')}<script>for (const f of document.forms) f.submit();`
      + `parent.postMessage({kind: 'submitted'}, '*');<\/script>`;
    document.body.append(frame);
    await message('submitted');
    await wait(1500);
    note('done');
  },
  // With Chrome's pop-up blocker on, as a Session has it by default: a link or a form that a script follows opens nothing.
  async 'blocked link'() {
    follow({target: '_blank'});
    await wait(1000);
    note('done');
  },
  async 'blocked form'() {
    post({target: '_blank'}).submit();
    await wait(1000);
    note('done');
  },
  // A case of steps: each but the last leaves for a page that goes back, and the next runs once the case's page shows
  // again, from the back/forward cache or loaded anew.
  'bfcache': [
    async () => {
      open(popup(A), 'kept');
      await message('ready');
    },
    async () => {
      open('', 'kept').close();
      await wait(300);
    },
    async () => {},
  ],
  'bfcache noopener': [
    async () => {
      const ready = said('ready');
      open(popup(A, '&channel=1'), '_blank', 'noopener');
      await ready;
      channel().close();
    },
    async () => {},
  ],
  // Cross-Origin-Opener-Policy: a case named "coop VALUE ..." runs in a page with that policy. A window whose first
  // document's response has a policy that its opener's does not allow loses its opener, its name and its handle, which
  // reads closed; one that a frame of another origin than a same-origin page opens has no opener from the start.
  async 'coop same-origin kept'() {
    await kept(popup(A, '&coop=same-origin'));
  },
  async 'coop same-origin cross'() {
    await cut(popup(B, '&tell=1'));
  },
  async 'coop same-origin unsafe-none'() {
    await cut(popup(A, '&tell=1'));
  },
  async 'coop same-origin coep kept'() {
    await kept(popup(A, '&coop=same-origin&coep=require-corp'));
  },
  async 'coop same-origin coep mismatch'() {
    await cut(popup(A, '&coop=same-origin&tell=1'));
  },
  async 'coop same-origin frame opens'() {
    // Whether the window, which Chrome's browser opens with no opener, has a copy of the sessionStorage all the same.
    sessionStorage.setItem('x', 'opener');
    const frame = document.createElement('iframe');
    frame.src = `${B}/p?c=${encodeURIComponent(C)}&coopopens=1`;
    document.body.append(frame);
    note('open gave', (await message('opened')).data.gave);
    noteFacts('popup', (await heard())?.facts ?? {told: 'nothing'});
  },
  async 'coop same-origin about:blank frame opens'() {
    // As the case before, from a frame of a window that the case's window opens at about:blank, which commits at once
    // and keeps the policy of its initial about:blank, its opener's.
    const w = open('about:blank', 'blank');
    const opened = new Promise((resolve) => w.addEventListener('message', (event) => {
      if (event.data?.kind === 'opened') resolve(event.data);
    }));
    const frame = w.document.createElement('iframe');
    frame.src = `${B}/p?c=${encodeURIComponent(C)}&coopopens=1`;
    w.document.body.append(frame);
    note('open gave', (await opened).gave);
    noteFacts('popup', (await heard())?.facts ?? {told: 'nothing'});
  },
  async 'coop same-origin-allow-popups kept'() {
    await kept(popup(A));
  },
  async 'coop same-origin-allow-popups strict'() {
    await cut(popup(A, '&coop=same-origin&tell=1'));
  },
  async 'coop same-origin-allow-popups blank goes'() {
    // Its window's first navigation from its initial empty document, which it stays in the group for. The case's
    // window, behind it, reads closed once, as Chrome's timers of a hidden page wait a second.
    const w = await blankGoes(false);
    note('closed', w.closed);
  },
  async 'coop same-origin-allow-popups opened blank goes'() {
    // document.open() ends the initial empty document's status, and the window leaves the group.
    const w = await blankGoes(true);
    note('closed later', await until(() => w.closed));
  },
  async 'coop noopener-allow-popups'() {
    // Kept on its first document, then cut as it goes to a page of the same policy, after its load event, which a
    // navigation before would replace the entry of.
    const w = await kept(popup(A));
    await until(() => w.document.readyState === 'complete');
    w.postMessage({kind: 'go', to: popup(A, '&coop=noopener-allow-popups&tell=1')}, '*');
    noteFacts('popup then', (await heard())?.facts ?? {told: 'nothing'});
    note('closed later', await until(() => w.closed));
  },
  async 'popup coop'() {
    await cut(popup(A, '&coop=same-origin&tell=1'));
  },
  async 'opener moves coop'() {
    // A window that the case's window opened opens one, then goes to a page whose policy cuts it from both, after its
    // load event, which a navigation before would replace the entry of.
    const listening = said('listening');
    const w = open(popup(A, '&opens=1'), 'w');
    note('it opened', (await message('ready')).data.opened);
    await until(() => w.document.readyState === 'complete');
    w.postMessage({kind: 'go', to: popup(A, '&coop=same-origin&tell=1')}, '*');
    noteFacts('popup then', (await heard())?.facts ?? {told: 'nothing'});
    note('closed later', await until(() => w.closed));
    await listening;
    channel().postMessage({kind: 'ask'});
    noteFacts('grandchild', (await said('answer')).facts);
  },
  async 'coop same-origin blob then coop'() {
    // A window of the policy that it keeps goes, after its load, to a blob: URL of its own, whose document takes the
    // window's policy with its initiator's policy container, and from there to a page of that policy, which keeps it.
    const w = await kept(popup(A, '&coop=same-origin'));
    await until(() => w.document.readyState === 'complete');
    w.postMessage({kind: 'blob', then: popup(A, '&coop=same-origin&tell=1')}, '*');
    noteFacts('popup then', (await heard())?.facts ?? {told: 'nothing'});
    note('closed later', w.closed);
  },
  async 'redirect coop'() {
    // Its redirect has the policy that its last response has not.
    await cut(`${A}/go?c=${encodeURIComponent(C)}&coop=same-origin&to=${encodeURIComponent(popup(A, '&tell=1'))}`);
  },
  async 'report-only coop'() {
    await kept(popup(A, '&coopro=same-origin'));
  },
  async 'sandboxed coop escape'() {
    boxedOpen('allow-scripts allow-popups allow-popups-to-escape-sandbox', popup(A, '&coop=same-origin&tell=1'));
    await noteBoxed();
    noteFacts('popup', (await heard())?.facts ?? {told: 'nothing'});
  },
  async 'coop same-origin noopener named'() {
    const ready = said('ready');
    note('open gave', open(popup(A, '&channel=1'), 'w', 'noopener'));
    noteFacts('popup', (await ready).facts);
  },
  async 'coop same-origin lookup'() {
    // The window that a policy cut takes its name again, which the case's window does not find.
    const w = await cut(popup(A, '&tell=1&rename=w'));
    const again = open('', 'w');
    note('found', again === w ? 'the cut window' : 'another window');
    try {
      note('found url', again.location.href);
    } catch (error) {
      note('found url', told(error));
    }
    again.close();
  },
  // The case's own window goes to a page of a policy and back.
  'own name coop': [
    async () => {
      // After the load event, which a navigation during it would replace the entry of.
      await task();
      name = 'x';
      return `${A}/p?c=${encodeURIComponent(C)}&coop=same-origin&report=1`;
    },
    async () => {
      noteFacts('there', (await heard())?.facts ?? {told: 'nothing'});
      note('name back', JSON.stringify(name));
    },
  ],
  'coop same-origin own name': [
    async () => {
      // After the load event, which a navigation during it would replace the entry of.
      await task();
      name = 'x';
      return `${A}/p?c=${encodeURIComponent(C)}&coop=same-origin&report=1`;
    },
    async () => {
      noteFacts('there', (await heard())?.facts ?? {told: 'nothing'});
      note('name back', JSON.stringify(name));
    },
  ],
  // The case's window, whose window a policy cut, goes away and back: the cache keeps it, as nothing related is open.
  'bfcache coop': [
    async () => {
      await cut(popup(A, '&coop=same-origin&tell=1'));
    },
    async () => {},
  ],
  // The case's window goes to a page of same-origin-allow-popups, whose policy cuts it, which opens a window of no
  // policy, kid, and goes back: the cache restores the case's window, which kid keeps as its opener, but neither finds
  // the other by name.
  'bfcache coop opens': [
    async () => {
      // After the load event, which a navigation during it would replace the entry of.
      await task();
      name = 'main';
      return `${A}/p?c=${encodeURIComponent(C)}&coop=same-origin-allow-popups&opensback=1`;
    },
    async () => {
      note('name back', JSON.stringify(name));
      const w = open('', 'kid');
      const found = w.location.pathname === '/p' ? 'kid' : 'a new window';
      note('found', found);
      if (found !== 'kid') w.close();
      const answer = said('answer');
      channel().postMessage({kind: 'ask'});
      noteFacts('kid', (await answer).facts);
      channel().close();
    },
  ],
};

// The window that a case opens: it tells its opener, or the page's origin's channel, what it sees, and answers.
const POPUP = async () => {
  // A window that a sandboxed frame's form opened, which says nothing: its request is what the case keeps.
  if (query.get('boxed')) return;
  if (query.get('sandboxed')) {
    // A window in its opener's sandbox, of an opaque origin, with no storage, whose requests go as that origin.
    const seen = {origin: plain(origin), opener: opener === null ? 'null' : 'set'};
    try {
      seen.session = sessionStorage.getItem('x') ?? '-';
    } catch (error) {
      seen.session = told(error);
    }
    try {
      seen.fetched = (await fetch(`${A}/p?fetched=1&c=${encodeURIComponent(C)}`, {mode: 'no-cors'})).type;
    } catch (error) {
      seen.fetched = told(error);
    }
    opener.parent.postMessage({kind: 'ready', seen}, '*');
    return;
  }
  if (query.get('cluster')) {
    opener.postMessage({kind: 'ready', cluster: originAgentCluster}, '*');
    return;
  }
  // A window with a frame of B that navigates it, and where that takes it.
  if (query.get('moves')) {
    const frame = document.createElement('iframe');
    frame.src = `${B}/p?c=${encodeURIComponent(C)}&mover=1`;
    document.body.append(frame);
    return;
  }
  if (query.get('moved')) {
    opener.postMessage({kind: 'moved', where: plain(location.href)}, '*');
    return;
  }
  if (query.get('set')) sessionStorage.setItem('x', query.get('set'));
  const hops = Number(query.get('hops') || 0);
  if (hops > 0) {
    // After the load event, which a navigation before would replace the entry of.
    await new Promise((resolve) => addEventListener('load', resolve));
    await wait(50);
    location.href = `${location.pathname}?c=${encodeURIComponent(C)}&hops=${hops - 1}&from=${location.search.length}`;
    return;
  }
  if (query.get('keep')) addEventListener('beforeunload', (event) => { event.preventDefault(); event.returnValue = 'stay'; });
  const log = (...words) => { try { opener?.note?.(...words); } catch {} };
  addEventListener('beforeunload', () => log('popup beforeunload'));
  addEventListener('pagehide', (event) => log('popup pagehide', event.persisted));
  document.addEventListener('visibilitychange', () => log('popup visibilitychange', document.visibilityState));
  addEventListener('unload', () => log('popup unload'));
  addEventListener('message', (event) => {
    const reply = (data) => event.source.postMessage(data, '*');
    const kind = event.data?.kind;
    if (kind === 'ping') reply({kind: 'pong', origin: plain(event.origin), source: event.source === opener ? 'opener' : 'other'});
    else if (kind === 'read') reply({kind: 'read', value: sessionStorage.getItem('x')});
    else if (kind === 'find') {
      const frame = document.querySelector('iframe');
      reply({kind: 'found', value: frame.contentWindow.findMain()});
    } else if (kind === 'disown') {
      opener = null;
      reply({kind: 'disowned', value: String(opener)});
    } else if (kind === 'opener') reply({kind: 'opener', value: opener === null ? 'null' : 'set'});
    else if (kind === 'close') close();
    else if (kind === 'go') location.href = event.data.to;
    else if (kind === 'blob') {
      // A document of a blob: URL of the window's own, which goes to `then` after its load.
      const go = `onload = () => setTimeout(() => { location.href = ${JSON.stringify(event.data.then)}; });`;
      const html = `<!doctype html><script>${go}<\/script>`;
      location.href = URL.createObjectURL(new Blob([html], {type: 'text/html'}));
    }
  });
  let grandchild;
  if (query.get('opens')) grandchild = open(`${A}/p?grandchild=1&c=${encodeURIComponent(C)}`, '', 'popup') === null ? 'null' : 'a window';
  if (query.get('n') === '2' || C === 'named') {
    const frame = document.createElement('iframe');
    frame.src = `${A}/p?find=1&c=${encodeURIComponent(C)}`;
    await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });
  }
  // What the name of the case's window finds, which a window that it opens anew closes again.
  let found;
  if (query.get('lookup')) {
    const w = open('', 'main');
    found = w.location.pathname === '/case' ? 'the case window' : 'a new window';
    if (w.location.pathname !== '/case') w.close();
  }
  const seen = {kind: 'ready', facts: facts(), opened: grandchild, found};
  // A window whose opener a policy may have cut tells the server, and takes the name that its query asks for after.
  if (query.get('rename')) name = query.get('rename');
  if (query.get('tell')) tell(seen);
  else if (query.get('channel')) channel().postMessage(seen);
  else opener.postMessage(seen, '*');
  if (query.get('self')) close();
};

// A plain window's page: a frame that finds the case's window by name, or a window that an opened window opened.
const PLAIN = async () => {
  if (query.get('coopopens')) {
    const w = open(popup(A, '&tell=1'), 'w');
    parent.postMessage({kind: 'opened', gave: w === null ? 'null' : 'a window'}, '*');
  }
  // The case's own window on a page of a policy, which tells the server what it sees and goes back.
  if (query.get('report')) {
    await tell({facts: facts()});
    setTimeout(() => history.back(), 100);
  }
  if (query.get('mover')) {
    try {
      top.location.href = `${B}/popup?c=${encodeURIComponent(C)}&moved=1`;
    } catch (error) {
      top.opener.postMessage({kind: 'moved', where: told(error)}, '*');
    }
  }
  if (query.get('credentialless')) {
    const w = open(popup(A, '&channel=1&lookup=1'), 'named', query.get('credentialless') === 'noopener' ? 'noopener' : '');
    parent.postMessage({kind: 'opened', gave: w === null ? 'null' : 'a window'}, '*');
  }
  if (query.get('find')) window.findMain = () => open('', 'main') === parent.opener ? 'its opener' : 'another window';
  // A page of a policy that opens a window, kid, and goes back once kid listens.
  if (query.get('opensback')) {
    const listening = said('listening');
    open(`${A}/p?c=${encodeURIComponent(C)}&kid=1`, 'kid');
    await listening;
    setTimeout(() => history.back(), 100);
  }
  // kid, which tells what it has of its opener, and what the name main finds, once the case's window asks, and closes.
  if (query.get('kid')) {
    channel().addEventListener('message', (event) => {
      if (event.data?.kind !== 'ask') return;
      const w = open('', 'main');
      const found = w === opener ? 'its opener' : w.location.pathname === '/case' ? 'the case window' : 'a new window';
      if (found === 'a new window') w.close();
      const seen = {opener: opener === null ? 'null' : 'set', closed: opener?.closed ?? '-', found};
      channel().postMessage({kind: 'answer', facts: seen});
      close();
    });
    channel().postMessage({kind: 'listening'});
  }
  if (query.get('grandchild')) {
    channel().addEventListener('message', (event) => {
      if (event.data?.kind === 'ask') channel().postMessage({kind: 'answer', facts: facts()});
    });
    // It says once it listens, which a case that asks as soon as its opener has gone waits for.
    channel().postMessage({kind: 'listening'});
  }
};

// Runs the steps of a case from `step` on, and leaves for /back, or the URL that the step gives, after each but the last,
// with what the case saw kept in sessionStorage, which the page has again whether the cache restores it or it loads anew.
const runSteps = async (steps, step) => {
  for (; step < steps.length; step++) {
    const away = await steps[step]();
    if (step === steps.length - 1) break;
    sessionStorage.setItem('log', JSON.stringify(LOG));
    sessionStorage.setItem('step', String(step + 1));
    const back = new Promise((resolve) => addEventListener('pageshow', (event) => event.persisted && resolve(), {once: true}));
    location.href = away ?? `${A}/back`;
    await back;
    note('back', 'restored');
  }
  return true;
};
const finish = () => fetch(`${A}/result?c=${encodeURIComponent(C)}`, {method: 'POST', body: JSON.stringify(LOG)});

const run = async () => {
  if (location.pathname === '/popup') return POPUP();
  if (location.pathname === '/p') return PLAIN();
  if (location.pathname === '/back') return setTimeout(() => history.back(), 100);
  addEventListener('message', take);
  await new Promise((resolve) => (document.readyState === 'complete' ? resolve() : addEventListener('load', resolve)));
  const steps = CASES[C];
  const step = Number(sessionStorage.getItem('step') || 0);
  try {
    if (Array.isArray(steps)) {
      if (step > 0) {
        LOG.push(...JSON.parse(sessionStorage.getItem('log')));
        note('back', 'loaded');
      }
      await runSteps(steps, step);
    } else {
      await steps();
    }
  } catch (error) {
    note('threw', told(error));
  }
  await finish();
};
