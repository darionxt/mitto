"""Pages that ask for what lies on the caller's machine and network, and the local servers that they ask.

Every server listens on 127.0.0.1. What counts is the address space that a port is given: the two that answer for a page
of the internet, one of them over TLS, are public, one is of a local network, and the two that stand for a service of the
caller's own keep the space of 127.0.0.1. `Servers.address_space_overrides` says which, as Chrome's
`--ip-address-space-overrides` and mitto's private setting of that name take it.

Each page runs its script once it has loaded, logs what came of each thing it asked for in `said`, in order, and sets
`finished`. Each server keeps the requests that reached it, and whether any connection did, apart: Chrome connects before
it refuses, and sends nothing.
"""

import http.server
import json
import ssl
import threading
import time
import urllib.parse
from collections.abc import Mapping
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from tests.local_proxy import LocalProxy
from tests.local_server import QuietServer, refused_port

PRIVATE_CERTIFICATE = Path(__file__).parent / "data" / "private_certificate.pem"
PRIVATE_CERTIFICATE_SPKI_HASH = "nVtNMMWlVAx2QAb+AXEK53cS8Fm8sDeKSomcP5jydFk="
HOST_RESOLVER_RULES = "MAP *.test 127.0.0.1, MAP *.local 127.0.0.1"

_TREATED_AS_PUBLIC = (("Content-Security-Policy", "treat-as-public-address"),)
# What gives a top-level document an opaque origin.
_SANDBOXED = (("Content-Security-Policy", "sandbox allow-scripts allow-popups"),)
# What each page and each worker has: `tried()` logs what `what` came to, as a value or as the error that it threw.
_TRIED = """
const within = (promise) => Promise.race([promise, new Promise((r) => setTimeout(r, 20000, 'pending'))]);
const tried = async (name, what) => {
  let outcome;
  try { outcome = await within(what()); } catch (e) { outcome = e.name + ': ' + e.message; }
  log(name + ': ' + outcome);
};
const pause = (ms) => new Promise((r) => setTimeout(r, ms));
const fetches = async (at) => {
  await tried('cors', async () => (await fetch(at + '/cors')).status);
  await tried('silent', async () => (await fetch(at + '/silent')).status);
  await tried('no-cors', async () => (await fetch(at + '/no-cors', {mode: 'no-cors'})).type);
  await tried('form', async () => (await fetch(at + '/form', {mode: 'no-cors', method: 'POST',
    body: new URLSearchParams({reboot: '1'})})).type);
  await tried('json', async () => (await fetch(at + '/json', {method: 'POST', body: '{}',
    headers: {'Content-Type': 'application/json'}})).status);
  await tried('delete', async () => (await fetch(at + '/delete', {method: 'DELETE'})).status);
  await tried('keepalive', async () => (await fetch(at + '/keepalive', {mode: 'no-cors', keepalive: true})).type);
};
const streams = async (at) => {
  await tried('xhr', () => new Promise((r) => { const x = new XMLHttpRequest(); x.open('GET', at + '/cors');
    x.onload = () => r('load ' + x.status); x.onerror = () => r('error ' + x.status); x.send(); }));
  await tried('event source', () => new Promise((r) => { const s = new EventSource(at + '/events');
    s.onmessage = (e) => { r('message ' + e.data); s.close(); };
    s.onerror = () => { r('error ' + s.readyState); s.close(); }; }));
};
const states = async (when) => {
  const all = [];
  for (const name of ['loopback-network', 'local-network', 'local-network-access']) {
    all.push((await navigator.permissions.query({name})).state);
  }
  log('states ' + when + ': ' + all.join(', '));
};
"""
_HEAD = (
    """<!doctype html><link rel=icon href="data:,"><title>page</title><body><script>
const said = [];
const log = (text) => said.push(String(text));
"""
    + _TRIED
    + """
const added = (tag, properties) => new Promise((r) => {
  const element = Object.assign(document.createElement(tag), properties);
  element.onload = () => r('load');
  element.onerror = () => r('error');
  document.body.append(element);
});
const shown = (frame) => { try { return frame.contentWindow.location.href; } catch (e) { return e.name; } };
const elements = async (at) => {
  await tried('image', () => added('img', {src: at + '/image.svg'}));
  await tried('image not there', () => added('img', {src: at + '/missing.svg'}));
  await tried('script', async () => (await added('script', {src: at + '/config.js'})) + ' ' + typeof window.config);
  await tried('module script', () => added('script', {type: 'module', src: at + '/module.js'}));
  await tried('style sheet', () => added('link', {rel: 'stylesheet', href: at + '/style.css'}));
  await tried('font', async () => (await new FontFace('f', 'url(' + at + '/font.woff2)').load()).status);
  await tried('preload', () => added('link', {rel: 'preload', as: 'fetch', crossOrigin: '', href: at + '/preload'}));
  await tried('prefetch', () => added('link', {rel: 'prefetch', href: at + '/prefetch'}));
  await tried('beacon', async () => navigator.sendBeacon(at + '/beacon', 'x'));
  await tried('ping', async () => {
    const link = Object.assign(document.createElement('a'), {ping: at + '/ping', href: '#pinged'});
    document.body.append(link); link.click(); return 'clicked'; });
  await pause(500);
};
const frames_ = async (at) => {
  await tried('frame', async () => { const frame = document.createElement('iframe'); frame.src = at + '/frame';
    const load = new Promise((r) => { frame.onload = () => r('load'); }); document.body.append(frame);
    return await load + ' ' + shown(frame); });
  await tried('form into a frame', async () => { const frame = document.createElement('iframe');
    frame.name = 'into ' + at; document.body.append(frame);
    const form = Object.assign(document.createElement('form'), {method: 'post', action: at + '/form-in-frame',
      target: frame.name});
    const load = new Promise((r) => { frame.onload = () => r('load'); }); document.body.append(form); form.submit();
    return await load + ' ' + shown(frame); });
  await tried('object', () => added('object', {type: 'text/html', data: at + '/object'}));
  await tried('embed', () => added('embed', {type: 'text/html', src: at + '/embed'}));
};
const workers = (url) => new Promise((r) => { const worker = new Worker(url);
  worker.onmessage = ({data}) => { if (data === null) { worker.terminate(); r(); } else { log('worker ' + data); } };
  worker.onerror = () => { log('worker error'); r(); }; });
// A module worker that imports `module`, before it runs unless `more` says "dynamic", and tells of it.
const importing = (module, more = '') => within(new Promise((r) => {
  const worker = new Worker('/importing.js?module=' + encodeURIComponent(module) + more, {type: 'module'});
  worker.onmessage = ({data}) => r(data); worker.onerror = () => r('worker error'); })).then(log);
// What a frame's document, or a worker, that comes with its script inside it asks for, and tells its page.
const asking = (name, at) => "fetch('" + at + "/no-cors?by=" + name + "', {mode: 'no-cors'}).then((r) => tell('" + name
  + ": ' + r.type), (e) => tell('" + name + ": ' + e.name + ': ' + e.message));";
const document_ = (name, at) => '<!doctype html><body><script>const tell = (text) => parent.postMessage(text, "*");'
  + asking(name, at) + '</' + 'script>';
const told = (start) => within(new Promise((r) => { addEventListener('message', ({data}) => r(data), {once: true});
  start(); })).then(log);
const framed = (properties) => told(() => document.body.append(Object.assign(document.createElement('iframe'), properties)));
addEventListener('load', async () => {
  try { await (async () => { SCRIPT })(); } catch (e) { log('threw ' + e.name + ': ' + e.message); }
  await pause(300);
  window.finished = true;
});
</script>"""
)
_ENTRIES = """
  log('entries: ' + performance.getEntriesByType('resource')
    .map((e) => [e.name.replace(/.*[/]/, ''), e.initiatorType, e.responseStatus].join(' ')).sort().join(', '));
"""
# A frame of another site, which says what the permissions are for it before and after what it asks for.
_FRAME_OF_ANOTHER_SITE = (
    "<!doctype html><body><script>const said = []; const log = (text) => said.push(text);"
    + _TRIED
    + """(async () => { await states('before');
  await tried('fetch', async () => (await fetch('{OWN}/no-cors?by=frame', {mode: 'no-cors'})).type);
  await states('after'); parent.postMessage(said.join(' | '), '*'); })();</script>"""
)
# The same for a worker that such a frame starts, which tells what its own states are.
_FRAME_WITH_A_WORKER = (
    "<!doctype html><body><script>const said = []; const log = (text) => said.push(text);"
    + _TRIED
    + """(async () => { await states('before');
  await new Promise((r) => { const worker = new Worker('/worker.js?n=permission');
    worker.onmessage = ({data}) => { if (data === null) { worker.terminate(); r(); } else { log('worker ' + data); } };
  });
  await states('after'); parent.postMessage(said.join(' | '), '*'); })();</script>"""
)
_FRAMES: Mapping[str, str] = {
    "another-site": _FRAME_OF_ANOTHER_SITE,
    "another-site-worker": _FRAME_WITH_A_WORKER,
    # Its document asks by itself, so that one from the cache asks as the one from the server did.
    "asks": "<!doctype html><body><script>const tell = (text) => parent.postMessage(text, '*');"
    "fetch('{OWN}/no-cors?by=asks', {mode: 'no-cors'}).then((r) => tell('asks: ' + r.type),"
    " (e) => tell('asks: ' + e.name + ': ' + e.message));</script>",
    "asks-for-cached": "<!doctype html><body><script>fetch('{OWNNAME}/cached').then((r) => r.text()).then("
    "(t) => parent.postMessage('treated: ' + t, '*'),"
    " (e) => parent.postMessage('treated: ' + e.name + ': ' + e.message, '*'));</script>",
    # It goes to a loopback address by itself, once it has told its page that it is there.
    "goes": "<!doctype html><body><script>parent.postMessage('goes', '*');"
    "setTimeout(() => { location.href = '{OWN}/frame?by=goes'; }, 50);</script>",
}
_WORKERS: Mapping[str, str] = {
    "loopback": "await fetches('{OWN}'); await streams('{OWN}');"
    " try { importScripts('{OWN}/config.js'); log('import: done'); }"
    " catch (e) { log('import: ' + e.name + ': ' + e.message); }",
    "local": "await fetches('{NEAR}'); await streams('{NEAR}');"
    " try { importScripts('{NEAR}/config.js'); log('import: done'); }"
    " catch (e) { log('import: ' + e.name + ': ' + e.message); }",
    "permission": "await states('before');"
    " await tried('fetch', async () => (await fetch('{OWN}/no-cors', {mode: 'no-cors'})).type); await states('after');",
    "permission-change": "const status = await navigator.permissions.query({name: 'loopback-network'});"
    " const changed = new Promise((r) => { status.onchange = r; }); log('holds ' + status.state); await changed;"
    " log('hears ' + status.state);",
}


@dataclass(frozen=True, slots=True)
class PageCase:
    """A page and where it comes from.

    Attributes:
        origin: The page's origin, by its place's name, such as "PUBLICTLS".
        script: What the page runs once it has loaded.
        lines: The lines of its response besides its type and length.
        proxied: Whether it is opened through a SOCKS proxy on loopback.
        permission: Whether it is about the state of the permissions.
    """

    origin: str
    script: str
    lines: tuple[tuple[str, str], ...] = ()
    proxied: bool = False
    permission: bool = False


def _held_cases() -> dict[str, PageCase]:
    """Each kind of request, from a secure and from an http: page, in a window and a worker, to either address space."""
    cases: dict[str, PageCase] = {}
    for scheme, origin in (("secure", "PUBLICTLS"), ("http", "PUBLIC")):
        for space, at in (("loopback", "{OWN}"), ("local", "{NEAR}")):
            prefix = f"{scheme}-{space}"
            cases[f"{prefix}-fetches"] = PageCase(origin, f"await fetches('{at}');{_ENTRIES}")
            cases[f"{prefix}-streams"] = PageCase(origin, f"await streams('{at}');{_ENTRIES}")
            cases[f"{prefix}-elements"] = PageCase(origin, f"await elements('{at}');{_ENTRIES}")
            cases[f"{prefix}-frames"] = PageCase(origin, f"await frames_('{at}');{_ENTRIES}")
            cases[f"{prefix}-worker"] = PageCase(origin, f"await workers('/worker.js?n={space}');")
        cases[f"{scheme}-redirects"] = PageCase(
            origin,
            """
  const to = (path) => '/redirect?to=' + encodeURIComponent('{OWN}' + path);
  await tried('cors', async () => (await fetch(to('/cors'))).status);
  await tried('no-cors', async () => (await fetch(to('/no-cors'), {mode: 'no-cors'})).type);
  await tried('image', () => added('img', {src: to('/image.svg')}));
  await tried('script', () => added('script', {src: to('/config.js')}));
  await tried('frame', async () => { const frame = document.createElement('iframe'); frame.src = to('/frame');
    const load = new Promise((r) => { frame.onload = () => r('load'); }); document.body.append(frame);
    return await load + ' ' + shown(frame); });
  await workers(to('/worker.js'));
""",
        )
        # The name says nothing of the address, which only the connection shows.
        named = "{OWNTLS}" if scheme == "secure" else "{OWNNAME}"
        cases[f"{scheme}-name"] = PageCase(
            origin,
            f"await tried('no-cors', async () => (await fetch('{named}/no-cors', {{mode: 'no-cors'}})).type);"
            f" await tried('json', async () => (await fetch('{named}/json', {{method: 'POST', body: '{{}}',"
            " headers: {'Content-Type': 'application/json'}})).status);",
        )
        cases[f"{scheme}-documents"] = PageCase(
            origin,
            """
  const at = '{OWN}';
  const blank = document.createElement('iframe'); document.body.append(blank);
  await tried('blank', async () => (await blank.contentWindow.fetch(at + '/no-cors?by=blank', {mode: 'no-cors'})).type);
  await framed({srcdoc: document_('srcdoc', at)});
  await framed({srcdoc: document_('sandboxed', at), sandbox: 'allow-scripts'});
  await framed({src: URL.createObjectURL(new Blob([document_('blob', at)], {type: 'text/html'}))});
  await framed({src: 'data:text/html,' + encodeURIComponent(document_('data', at))});
  await new Promise((r) => { const worker = new Worker(URL.createObjectURL(new Blob(
    ['const tell = (text) => postMessage(text);' + asking('blob worker', at)])));
    worker.onmessage = ({data}) => { log(data); r(); }; });
  const popup = open('about:blank');
  await tried('popup', async () => (await popup.fetch(at + '/no-cors?by=popup', {mode: 'no-cors'})).type);
  await pause(500);
  popup.close();
""",
        )
        # A document that the cache brings keeps the space of the address that it first came from.
        cases[f"{scheme}-cached-document"] = PageCase(
            origin,
            "await framed({src: '/frame-of?n=asks&cached'}); await framed({src: '/frame-of?n=asks&cached'});",
        )
        cases[f"{scheme}-proxied"] = PageCase(
            origin,
            """
  await tried('loopback', async () => (await fetch('{OWN}/cors')).status);
  await tried('localhost', async () => (await fetch('{OWNHOST}/cors')).status);
  await tried('frame', async () => { const frame = document.createElement('iframe'); frame.src = '{OWN}/frame';
    const load = new Promise((r) => { frame.onload = () => r('load'); }); document.body.append(frame);
    return await load + ' ' + shown(frame); });
""",
            proxied=True,
        )
    return cases


def _other_cases() -> dict[str, PageCase]:
    """Pages that count as public by their policy, and what goes through."""
    return {
        # A policy of its response makes a document public, whatever its address. A secure page reaches its own origin
        # all the same, and an http: page does not.
        "treated-secure": PageCase(
            "OWNTLS",
            "await tried('own origin', async () => (await fetch('/cors')).status);"
            " await tried('loopback', async () => (await fetch('{OWN}/cors')).status);",
            _TREATED_AS_PUBLIC,
        ),
        "treated-http": PageCase(
            "OWNNAME",
            "await tried('own origin', async () => (await fetch('/cors')).status);"
            " await tried('loopback', async () => (await fetch('{OWN}/cors')).status);",
            _TREATED_AS_PUBLIC,
        ),
        # A page of a loopback address puts an answer in the cache, which its public frame then asks for.
        "cached-answer": PageCase(
            "OWNNAME",
            "for (const time of ['first', 'second']) await tried(time, async () => (await fetch('/cached')).text());"
            " await framed({src: '/frame-of?n=asks-for-cached&treated'});",
        ),
        # Who starts a frame's navigation decides, not whose frame it is.
        "frames-of-loopback": PageCase(
            "OWN",
            "const frame = document.createElement('iframe'); let loads = 0; frame.onload = () => { ++loads; };"
            " const loaded = async (count) => { while (loads < count) await pause(10); return 'load ' + shown(frame); };"
            " await told(() => { frame.src = '{PUBLIC}/frame-of?n=goes'; document.body.append(frame); });"
            " await tried('went by itself', () => loaded(2));"
            " await tried('sent by its page', () => { frame.src = '{OWN}/frame?by=page'; return loaded(3); });",
        ),
        # A worker's own response says what its imports are held to, static ones too, and not its creator's.
        "imports-of-public-worker": PageCase(
            "OWNNAME",
            "for (const more of ['', '&treated', '&dynamic', '&dynamic&treated']) await importing('/module.js', more);",
        ),
        "imports-of-loopback-worker": PageCase(
            "OWNTLS",
            "for (const more of ['', '&treated', '&dynamic', '&dynamic&treated'])"
            " await importing('{OWN}/module.js', more);",
            _TREATED_AS_PUBLIC,
        ),
        # A refused image names its URL as the page wrote it. Its picture, which picks the same source again, loads none
        # whose own address was refused, and one again that a redirect led there.
        "refused-images": PageCase(
            "PUBLIC",
            """
  const to = (path) => '/redirect?to=' + encodeURIComponent('{OWN}' + path);
  const image = new Image();
  const ended = () => new Promise((r) => { image.onerror = () => r('error'); image.onload = () => r('load'); });
  await tried('relative', () => { image.src = to('/image.svg?relative'); return ended(); });
  log('current: ' + image.currentSrc);
  for (const [name, url, again] of [['own address', '{OWN}/image.svg', 1],
      ['redirected', '{PUBLIC}' + to('/image.svg'), 2]]) {
    const picture = document.createElement('picture');
    const source = Object.assign(document.createElement('source'), {srcset: url});
    const picked = document.createElement('img');
    let errors = 0;
    picked.onerror = () => { ++errors; };
    const failed = async (count) => { while (errors < count) await pause(10); };
    picture.append(source, picked);
    document.body.append(picture);
    await within(failed(1));
    log(name + ': ' + errors + ', current: ' + picked.currentSrc);
    source.media = 'all';
    await within(failed(again));
    await pause(500);
    log(name + ' again: ' + errors + ', current: ' + picked.currentSrc);
  }
""",
        ),
        # Frames that show an error page, of a server that is not there and of one of the internet that lets no page
        # frame it, hold no other frame's way back.
        "back-beside-error-pages": PageCase(
            "OWNNAME",
            "const frame = document.createElement('iframe'); let loads = 0; frame.onload = () => { ++loads; };"
            " const loaded = async (count) => { while (loads < count) await pause(10); return 'load ' + shown(frame); };"
            " frame.src = '/frame?n=1'; document.body.append(frame); await tried('first', () => loaded(1));"
            " await tried('second', () => { frame.contentWindow.location.href = '/frame?n=2'; return loaded(2); });"
            " await tried('not there', () => added('iframe', {src: '{CLOSED}/'}));"
            " await tried('denied', () => added('iframe', {src: '{PUBLIC}/frame?denied'}));"
            " await tried('back', () => { history.back(); return loaded(3); });",
        ),
        # An entry whose address was refused is refused again, each time that the page goes to it.
        "back-to-refused": PageCase(
            "PUBLIC",
            "const frame = document.createElement('iframe'); let loads = 0; frame.onload = () => { ++loads; };"
            " const loaded = async (count) => { while (loads < count) await pause(10); return 'load ' + shown(frame); };"
            " frame.src = '{OWN}/frame?n=1'; document.body.append(frame); await tried('first', () => loaded(1));"
            " await tried('second', () => { frame.src = '/frame?n=2'; return loaded(2); });"
            " await tried('third', () => { frame.src = '{OWN}/frame?n=3'; return loaded(3); });"
            " await tried('back', () => { history.back(); return loaded(4); });"
            " await tried('back again', () => { history.back(); return loaded(5); });"
            " await tried('forward', () => { history.go(2); return loaded(6); });",
        ),
        "unheld-loopback": PageCase(
            "OWN",
            "for (const at of ['{OWN}', '{NEAR}']) { await fetches(at); await elements(at); await frames_(at); }"
            " await workers('/worker.js?n=loopback'); await workers('/worker.js?n=local');",
        ),
        "unheld-local": PageCase(
            "NEAR",
            "for (const at of ['{OWN}', '{NEAR}']) { await fetches(at); await elements(at); await frames_(at); }"
            " await workers('/worker.js?n=loopback'); await workers('/worker.js?n=local');",
        ),
        "top-level": PageCase("PUBLICTLS", "location.href = '{OWN}/landing'; await pause(60000);"),
        "popup": PageCase("PUBLICTLS", "open('{OWN}/landing'); await pause(1500); log('opened');"),
        # Through a proxy, which alone knows where these addresses lead.
        "proxied-through": PageCase(
            "PUBLICTLS",
            "await tried('local', async () => (await fetch('{NEAR}/cors')).status);"
            " await tried('address', async () => (await fetch('{ADDRESS}/cors')).status);",
            proxied=True,
        ),
    }


_HELD_STATUS = """
  const changes = [];
  for (const name of ['loopback-network', 'local-network', 'local-network-access']) {
    const status = await navigator.permissions.query({name});
    status.onchange = (e) => changes.push(name + ' ' + e.type + ' ' + status.state);
  }
"""


def _permission_cases() -> dict[str, PageCase]:
    """What `permissions.query()` says before and after a refusal."""

    def asks(at: str, name: str = "fetch") -> str:
        return f"await tried('{name}', async () => (await fetch('{at}/no-cors', {{mode: 'no-cors'}})).type);"

    scripts = {
        "permission-loopback": (
            f"{_HELD_STATUS} await states('before'); {asks('{OWN}')} await states('at once'); await pause(300);"
            f" log('changes: ' + changes.join(', ')); {asks('{NEAR}')} await states('after both'); await pause(300);"
            " log('changes: ' + changes.join(', '));"
        ),
        "permission-local": (
            f"{_HELD_STATUS} await states('before'); {asks('{NEAR}')} await states('at once'); await pause(300);"
            " log('changes: ' + changes.join(', '));"
        ),
        # The second document of the same site hears what the first one's refusal left.
        "permission-again": (
            f"if (location.search === '') {{ {asks('{OWN}')} location.replace('?again'); await pause(60000); }}"
            " await states('again');"
        ),
        "permission-frames": (
            "await states('before'); await framed({src: '{OTHERTLS}/frame-of?n=another-site'}); await states('between');"
            " await framed({src: '{OTHERTLS}/frame-of?n=another-site',"
            " allow: 'loopback-network; local-network; local-network-access'}); await states('after');"
        ),
        "permission-worker": "await states('before'); await workers('/worker.js?n=permission'); await states('after');",
        "permission-workers-of-frames": (
            "await states('before'); await framed({src: '{OTHERTLS}/frame-of?n=another-site-worker'});"
            " await states('between'); await framed({src: '{OTHERTLS}/frame-of?n=another-site-worker',"
            " allow: 'loopback-network; local-network; local-network-access'}); await states('after');"
        ),
        # A refusal is that of the page's site, and another site knows nothing of it.
        "permission-other-site": (
            f"if (location.hostname === 'page.test') {{ {asks('{OWN}')} location.replace('{{OTHERTLS}}/');"
            " await pause(60000); } await states('at the other site');"
        ),
        # Another document and a worker of the site hear of it too.
        "permission-changes-elsewhere": """
  const frame = document.createElement('iframe'); frame.src = '/landing';
  await new Promise((r) => { frame.onload = r; document.body.append(frame); });
  const changes = [];
  for (const name of ['loopback-network', 'local-network', 'local-network-access']) {
    const status = await frame.contentWindow.navigator.permissions.query({name});
    status.onchange = () => changes.push(name + ' ' + status.state);
  }
  await new Promise((done) => { const worker = new Worker('/worker.js?n=permission-change');
    worker.onmessage = ({data}) => { if (data === null) { worker.terminate(); done(); return; } log('worker ' + data);
      if (data === 'holds prompt') fetch('{OWN}/no-cors', {mode: 'no-cors'}).catch(() => {}); }; });
  await pause(300);
  log('frame hears: ' + changes.join(', '));
""",
        # Its own policy lets the page have no frame, so nothing is asked for.
        "permission-blocked-frame": (
            "document.head.append(Object.assign(document.createElement('meta'),"
            " {httpEquiv: 'Content-Security-Policy', content: \"frame-src 'none'\"}));"
            " await tried('frame', () => added('iframe', {src: '{OWN}/frame'})); await states('after');"
        ),
        # Each ends before a request of it starts, so nothing is asked for.
        "permission-not-started": (
            "await tried('same-origin', async () => (await fetch('{OWN}/cors', {mode: 'same-origin'})).status);"
            " const frame = document.createElement('iframe'); frame.src = '{OWN}/frame'.replace('//', '//user:password@');"
            " document.body.append(frame); await pause(500); log('credentials: ' + shown(frame)); await states('after');"
        ),
        # A deferred request goes once it is sent, whose page hears nothing of its end.
        "permission-fetch-later": (
            "await states('before'); const later = fetchLater('{OWN}/no-cors', {activateAfter: 0});"
            " while (!later.activated) await pause(10); await pause(300); await states('after');"
        ),
        # A navigation from a frame's first about:blank keeps its window, but what the window held goes with the
        # document, and no later query brings its changes back.
        "permission-kept-window": f"""
  const frame = document.createElement('iframe'); frame.src = '/landing?late';
  const loaded = new Promise((r) => {{ frame.onload = () => r('load'); }}); document.body.append(frame);
  const first = frame.contentWindow.navigator.permissions; frame.contentWindow.mark = 'kept';
  const changes = []; const held = [];
  for (const name of ['loopback-network', 'local-network']) {{
    const status = await first.query({{name}}); status.onchange = () => changes.push(name + ' ' + status.state);
    held.push(status);
  }}
  const said = (when) => log(when + ': ' + held.map((status) => status.state).join(', ') + ', changes: '
    + changes.join(', '));
  said('held'); await tried('frame', () => loaded);
  log('window: ' + frame.contentWindow.mark + ', ' + (frame.contentWindow.navigator.permissions === first));
  {asks("{OWN}")} await pause(300); said('after loopback');
  for (const name of ['loopback-network', 'local-network']) log('asked again: ' + (await first.query({{name}})).state);
  said('after the queries'); {asks("{NEAR}")} await pause(300); said('after local');
""",
        # Nothing listens there, so nothing is refused, but the URL alone says that the address is loopback's.
        "permission-closed": f"await states('before'); {asks('{CLOSED}')} await states('after');",
        "permission-closed-name": f"await states('before'); {asks('{CLOSEDNAME}')} await states('after');",
        "permission-navigations": ("await states('before'); await frames_('{OWN}'); await states('after the frames');"),
    }
    cases = {name: PageCase("PUBLICTLS", script, permission=True) for name, script in scripts.items()}
    # A page that sandboxes itself has an opaque origin, and the permissions of the origin that it came from.
    sandboxed = {
        "permission-sandboxed": scripts["permission-loopback"],
        "permission-sandboxed-frames": (
            "await states('before'); await framed({src: '{OTHERTLS}/frame-of?n=another-site'}); await states('between');"
            " for (const to of ['', ' *']) { await framed({src: '{OTHERTLS}/frame-of?n=another-site', allow:"
            " ['loopback-network', 'local-network', 'local-network-access'].map((name) => name + to).join('; ')});"
            " await states('after'); }"
        ),
    }
    for name, script in sandboxed.items():
        cases[name] = PageCase("PUBLICTLS", script, _SANDBOXED, permission=True)
    cases["permission-after-sandboxed"] = PageCase(
        "PUBLICTLS",
        "if (location.search === '') { location.replace('?sandboxed'); await pause(60000); }"
        f" if (location.search === '?sandboxed') {{ {asks('{OWN}')} location.replace('?after'); await pause(60000); }}"
        " await states('in ' + origin);",
        permission=True,
    )
    cases["permission-sandboxed-after"] = PageCase(
        "PUBLICTLS",
        f"if (location.search === '') {{ {asks('{OWN}')} location.replace('?sandboxed'); await pause(60000); }}"
        " await states('in ' + origin);",
        permission=True,
    )
    # Each of the two hears what the other was refused. Nothing orders what two windows do, so each waits for the other.
    cases["permission-sandboxed-hears"] = PageCase(
        "PUBLICTLS",
        f"""
  if (location.search === '') {{
    {_HELD_STATUS}
    let popup;
    await told(() => {{ popup = open('?sandboxed'); }});
    {asks("{OWN}")} await told(() => popup.postMessage('say', '*'));
    await told(() => popup.postMessage('ask', '*')); while (changes.length < 3) await pause(10);
    log('page hears: ' + changes.join(', ')); popup.close();
  }} else {{
    {_HELD_STATUS}
    const answered = (text) => new Promise((r) => {{ onmessage = r; opener.postMessage(text, '*'); }});
    await answered('holds'); while (changes.length < 2) await pause(10);
    await answered('hears ' + changes.join(', '));
    {asks("{NEAR}")} while (changes.length < 3) await pause(10);
    opener.postMessage('hears ' + changes.join(', '), '*');
  }}
""",
        permission=True,
    )
    cases["permission-http"] = PageCase(
        "PUBLIC", f"await states('before'); {asks('{OWN}')} await states('after');", permission=True
    )
    cases["permission-unheld"] = PageCase(
        "OWNTLS", f"await states('before'); {asks('{OWN}')} await states('after');", permission=True
    )
    cases["permission-proxied"] = PageCase(
        "PUBLICTLS",
        f"await states('before'); {asks('{ADDRESS}', 'address')} await states('between'); {asks('{OWN}', 'loopback')}"
        " await states('after');",
        proxied=True,
        permission=True,
    )
    return cases


CASES: Mapping[str, PageCase] = {**_held_cases(), **_other_cases(), **_permission_cases()}


@dataclass(slots=True)
class Reached:
    """What reached a server.

    Attributes:
        connections: How many connections it took, whether or not a request came on them.
        requests: The method and the path of each request, but for those of the pages themselves.
    """

    connections: int = 0
    requests: list[str] = field(default_factory=list[str])


class Servers:
    """The servers that one page asks, and the proxy that it may come through.

    Attributes:
        reached: What reached each server, by its name: "public", "public tls", "near", "own" and "own tls".
        proxy: A SOCKS proxy on loopback, which takes each name to the port of this machine that goes with it.
    """

    def __init__(self, case: PageCase) -> None:
        self.case = case
        self.reached = {name: Reached() for name in ("public", "public tls", "near", "own", "own tls")}
        self._servers = {name: _Server(self, name) for name in self.reached}
        self.proxy = LocalProxy(socks=True)
        ports = {name: server.server_port for name, server in self._servers.items()}
        closed = refused_port()
        # A page's own name differs from that of each service, so no site holds two of them.
        self._places = {
            "PUBLIC": f"http://page.test:{ports['public']}",
            "PUBLICTLS": f"https://page.test:{ports['public tls']}",
            "OTHERTLS": f"https://other.test:{ports['public tls']}",
            "NEAR": f"http://near.local:{ports['near']}",
            "OWN": f"http://127.0.0.1:{ports['own']}",
            "OWNHOST": f"http://localhost:{ports['own']}",
            "OWNNAME": f"http://own.test:{ports['own']}",
            "OWNTLS": f"https://own.test:{ports['own tls']}",
            "ADDRESS": f"http://10.0.0.5:{ports['own']}",
            "CLOSED": f"http://127.0.0.1:{closed}",
            "CLOSEDNAME": f"https://own.test:{closed}",
        }
        self._port_names = {str(port): name.replace(" ", "-") for name, port in ports.items()} | {str(closed): "closed"}
        self.url = f"{self._places[case.origin]}/"
        for server in (*self._servers.values(), self.proxy):
            threading.Thread(target=server.serve_forever, daemon=True).start()

    @property
    def address_space_overrides(self) -> dict[str, str]:
        """The address space of each port whose space is not that of 127.0.0.1."""
        spaces = {"public": "public", "public tls": "public", "near": "local"}
        return {f"127.0.0.1:{self._servers[name].server_port}": space for name, space in spaces.items()}

    def fill(self, text: str) -> str:
        """`text` with each place's origin in place of its name in braces."""
        for name, origin in self._places.items():
            text = text.replace(f"{{{name}}}", origin)
        return text

    def clean(self, text: str) -> str:
        """`text` with each server's name in place of its port."""
        for port, name in self._port_names.items():
            text = text.replace(f":{port}", f":{name}").replace(f"%3A{port}", f"%3A{name}")
        return text

    def requests(self) -> dict[str, list[str]]:
        """The requests that reached each server, in order of their text, without the servers that none reached."""
        return {name: sorted(reached.requests) for name, reached in self.reached.items() if reached.requests}

    def connected(self) -> list[str]:
        """The names of the servers that took a connection."""
        return sorted(name for name, reached in self.reached.items() if reached.connections)

    def close(self) -> None:
        for server in (*self._servers.values(), self.proxy):
            server.shutdown()
            server.server_close()


class _Server(QuietServer):
    def __init__(self, servers: Servers, name: str) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.servers = servers
        self.name = name
        self.is_tls = name.endswith("tls")
        if self.is_tls:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(PRIVATE_CERTIFICATE)
            self.socket = context.wrap_socket(self.socket, server_side=True, do_handshake_on_connect=False)

    def process_request(self, request: Any, client_address: Any) -> None:
        self.servers.reached[self.name].connections += 1
        super().process_request(request, client_address)

    def finish_request(self, request: Any, client_address: Any) -> None:
        # Each handshake is on its own connection's thread, so that one that never comes holds up no other.
        if self.is_tls:
            request.do_handshake()
        super().finish_request(request, client_address)


_ANY_ORIGIN = ("Access-Control-Allow-Origin", "*")
_IMAGE = "<svg xmlns='http://www.w3.org/2000/svg' width='7' height='5'/>"
# What each path answers with, its type and its body, where that does not depend on the query or the method.
_ANSWERS: Mapping[str, tuple[str, str]] = {
    "/image.svg": ("image/svg+xml", _IMAGE),
    "/config.js": ("text/javascript", "self.config = {name: 'admin'};"),
    "/module.js": ("text/javascript", "export const name = 'admin';"),
    "/style.css": ("text/css", "p { color: red }"),
    "/events": ("text/event-stream", "data: hi\n\n"),
    "/landing": (
        "text/html",
        "<!doctype html><link rel=icon href='data:,'><title>landed</title><script>const said = ['landed'];"
        " const finished = true; window.finished = true;</script>",
    ),
}


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, format: str, *args: Any) -> None:
        pass

    def do_GET(self) -> None:
        self._answer()

    def do_POST(self) -> None:
        self.rfile.read(int(self.headers.get("Content-Length") or 0))
        self._answer()

    do_DELETE = do_POST  # noqa: N815
    do_OPTIONS = do_POST  # noqa: N815

    def _answer(self) -> None:
        assert isinstance(self.server, _Server)
        servers = self.server.servers
        path, _, query = self.path.partition("?")
        asked = {key: values[0] for key, values in urllib.parse.parse_qs(query, keep_blank_values=True).items()}
        lines: list[tuple[str, str]] = []
        status = 200
        content_type, body = _ANSWERS.get(path, ("text/html", "<!doctype html><title>service</title>a service"))
        if path == "/":
            lines += servers.case.lines
            body = _HEAD.replace("SCRIPT", servers.fill(servers.case.script))
        else:
            servers.reached[self.server.name].requests.append(f"{self.command} {servers.clean(self.path)}")
        if "sandboxed" in asked:
            lines += _SANDBOXED
        if "late" in asked:
            time.sleep(1)
        if path == "/worker.js" and "n" in asked:
            content_type = "text/javascript"
            source = servers.fill(_WORKERS[asked["n"]])
            body = f"const log = (text) => postMessage(text);{_TRIED}(async () => {{ {source} postMessage(null); }})();"
        elif path == "/frame-of":
            body = servers.fill(_FRAMES[asked["n"]])
            lines += [("Cache-Control", "max-age=3600")] if "cached" in asked else []
            lines += _TREATED_AS_PUBLIC if "treated" in asked else ()
        elif path == "/importing.js":
            content_type = "text/javascript"
            module = json.dumps(asked["module"])
            body = f"import {{name}} from {module}; postMessage('imported ' + name);"
            if "dynamic" in asked:
                body = f"import({module}).then((m) => postMessage('imported ' + m.name),"
                body += " (e) => postMessage(e.name + ': ' + e.message));"
            lines += _TREATED_AS_PUBLIC if "treated" in asked else ()
        elif path == "/frame" and "denied" in asked:
            lines.append(("X-Frame-Options", "DENY"))
        elif path == "/redirect":
            status = 302
            lines.append(("Location", asked["to"]))
        elif path == "/missing.svg":
            status = 404
        elif path in {"/json", "/delete"}:
            lines += [("Access-Control-Allow-Methods", "DELETE"), ("Access-Control-Allow-Headers", "content-type")]
        elif path == "/cached":
            lines.append(("Cache-Control", "max-age=3600"))
        if path not in {"/", "/silent", "/frame"}:
            lines.append(_ANY_ORIGIN)
        data = body.encode()
        self.send_response(status)
        for name, value in [*lines, ("Content-Type", content_type), ("Content-Length", str(len(data)))]:
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(data)


def read_cases(path: Path) -> dict[str, Any]:
    """The recorded cases in the file at `path`."""
    return json.loads(path.read_text(encoding="utf-8"))["record"]
