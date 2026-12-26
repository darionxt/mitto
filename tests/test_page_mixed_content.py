"""Tests of mixed content and upgrade-insecure-requests on local servers.

Each case is a page of https://a.test, served over TLS with the private test certificate, which the Session and Chrome
both take by its key's hash, and its requests go to http: URLs of b.test and c.local, names that the host rules map to
127.0.0.1 as they map a.test. One server answers over TLS and one in the clear, so an http: URL of the TLS server's
port is reached only if its request was upgraded to https:, and one of the plain server's port only if nothing blocked
it. Five cases are pages of http://x.test instead, whose ports 80 and 443 the host rules map to the plain server and
the TLS one, so the https: URL that upgrade-insecure-requests makes of a URL of its origin reaches the TLS server, and a
frame of https: is the one that makes its frame's navigation mixed content. The page
logs what each request came to, and its securitypolicyviolation events, and the servers keep each request that reached
them, with whether it came over TLS and a ping's Ping-From. The expected values in tests/data/mixed_content_cases.json are what
headless Chrome for Testing 157.0.8103.79 gave for the same pages, with the same host rules and the same certificate
key, the same twice, with the console of the page and of its workers. Chrome's "Failed to load resource" lines are left
out: DevTools alone hears them, as FrameConsole::DidFailLoading() keeps them in the console's storage, no page's script
sees them, and a Page logs none.
"""

from __future__ import annotations

import base64
import contextlib
import hashlib
import http.server
import json
import re
import ssl
import threading
import time
import urllib.parse
from collections.abc import Generator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._native import PrivateSettings
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_TESTS = Path(__file__).parent
_AS_CHROME: dict[str, Any] = json.loads((_TESTS / "data" / "mixed_content_cases.json").read_text(encoding="utf-8"))[
    "record"
]
PRIVATE_CERTIFICATE = _TESTS / "data" / "private_certificate.pem"
PRIVATE_CERTIFICATE_SPKI_HASH = "nVtNMMWlVAx2QAb+AXEK53cS8Fm8sDeKSomcP5jydFk="
HOST_RESOLVER_RULES = "MAP *.test 127.0.0.1, MAP *.local 127.0.0.1"
_HEAD = """<!doctype html><link rel=icon href="data:,"><script>
const said = [];
const log = (text) => said.push(String(text));
const ask = (name, request) => request.then(
    (response) => log(name + ' ' + response.status), (e) => log(name + ' ' + e.name + ': ' + e.message));
document.addEventListener('securitypolicyviolation', (e) => log(
    'violation ' + e.effectiveDirective + ' ' + e.blockedURI + ' ' + e.disposition));
addEventListener('load', () => {
  log('load');
  setTimeout(() => { window.finished = true; }, WAIT);
});
</script>"""
_PIXEL = bytes.fromhex("47494638396101000100800000000000ffffff21f90401000000002c00000000010001000002024401003b")
_UIR = [("Content-Security-Policy", "upgrade-insecure-requests")]
_STRICT = [("Content-Security-Policy", "block-all-mixed-content")]


def _img(name: str, url: str, attribute: str = "src") -> str:
    """An image of the page whose `attribute` is `url`, which logs its load or its error as `name`."""
    return f'<img {attribute}="{url}" onload="log(\'{name} load\')" onerror="log(\'{name} error\')">'


def _xhr(name: str, url: str) -> str:
    """A script that asks for `url` with an XMLHttpRequest, which logs what came of it as `name`."""
    return (
        f"<script>{{ const x = new XMLHttpRequest(); x.open('GET', '{url}');"
        f" x.onload = () => log('{name} load ' + x.status); x.onerror = () => log('{name} error ' + x.status);"
        " x.send(); }</script>"
    )


def _event_source(name: str, url: str) -> str:
    """A script that opens an EventSource of `url`, which logs its first message or its error as `name`."""
    return (
        f"<script>{{ const s = new EventSource('{url}');"
        f" s.onmessage = ({{data}}) => {{ log('{name} message ' + data); s.close(); }};"
        f" s.onerror = () => {{ log('{name} error ' + s.readyState); s.close(); }}; }}</script>"
    )


def _script(name: str, url: str) -> str:
    return f'<script src="{url}" onload="log(\'{name} load\')" onerror="log(\'{name} error\')"></script>'


def _style(name: str, url: str) -> str:
    return f'<link rel=stylesheet href="{url}" onload="log(\'{name} load\')" onerror="log(\'{name} error\')">'


def _preload_track(name: str, url: str) -> str:
    return f'<link rel=preload as=track href="{url}" onload="log(\'{name} load\')" onerror="log(\'{name} error\')">'


def _worklet(name: str, url: str) -> str:
    """A script that adds the module at `url` to the page's paint worklet, which logs what came of it as `name`."""
    return (
        f"<script>CSS.paintWorklet.addModule('{url}').then(() => log('{name} added'),"
        f" (e) => log('{name} ' + e.name + ': ' + e.message));</script>"
    )


def _worker(name: str) -> str:
    """A script that starts the dedicated worker `name`, whose messages it logs."""
    return f"<script>new Worker('/worker.js?n={name}').onmessage = ({{data}}) => log('worker ' + data);</script>"


# What each worker runs, and the lines of its script's response.
_WORKERS: dict[str, tuple[str, list[tuple[str, str]]]] = {
    "plain": (
        "fetch('{INS}/x?n=worker-fetch').then((r) => postMessage('fetch ' + r.status),"
        " (e) => postMessage('fetch ' + e.name));"
        "try { importScripts('{INS}/w.js?n=worker-import'); } catch (e) {"
        " postMessage('import ' + e.name + ': ' + e.message); }",
        [],
    ),
    "upgrades": (
        "fetch('{UPG}/x?n=worker-fetch').then((r) => postMessage('fetch ' + r.status),"
        " (e) => postMessage('fetch ' + e.name));"
        "try { importScripts('{UPG}/w.js?n=worker-import'); } catch (e) {"
        " postMessage('import ' + e.name + ': ' + e.message); }",
        _UIR,
    ),
}
# The head of a frame under block-all-mixed-content, of a meta element, that tells its page of each violation it sees.
_CLIENT_REDIRECT_FRAME = (
    "<!doctype html><meta http-equiv='Content-Security-Policy' content='block-all-mixed-content'>"
    "<script>document.addEventListener('securitypolicyviolation', (e) => parent.postMessage("
    "'frame violation ' + e.effectiveDirective + ' ' + e.blockedURI + ' ' + e.disposition, '*'));</script>"
)
# What each frame's document holds, which tells its page what came of its requests. Its response has no policy.
_FRAMES: dict[str, str] = {
    "upgrades": (
        "<!doctype html><script>const tell = (text) => parent.postMessage(String(text), '*');"
        " fetch('{UPG}/x?n=frame-fetch').then((r) => tell('frame fetch ' + r.status),"
        " (e) => tell('frame fetch ' + e.name));</script>"
        '<img srcset="{UPG}/pixel?n=frame-srcset 1x" onload="tell(\'frame img load\')"'
        " onerror=\"tell('frame img error')\">"
    ),
    # A frame of another site whose own frame goes to an insecure URL.
    "nest": (
        "<!doctype html><script>const tell = (text) => parent.postMessage(String(text), '*');</script>"
        '<iframe id=i onload="let h; try { h = i.contentWindow.location.href; } catch (e) { h = e.name; }'
        " tell('inner load ' + h)\"></iframe>"
        "<script>setTimeout(() => { i.src = '{INS}/x?n=nested'; }, 100);</script>"
    ),
    # A frame whose keepalive fetch() is redirected to an insecure URL a second later, once a javascript: URL's string
    # has taken the place of its document.
    "keepalive-replaced": (
        "<!doctype html><script>fetch('{PAGE}/redirect?delay=1&to={INS}/x%3Fn%3Dreplaced',"
        " {keepalive: true, mode: 'no-cors'}).catch(() => {});"
        " setTimeout(() => { location.href = \"javascript:'replaced'\"; }, 100);</script>"
    ),
    # A frame whose document the next frame, of its origin, opens once its page says so, which gives it that frame's
    # URL, and writes a frame into that goes to an insecure URL.
    "opened": "<!doctype html><title>opened</title>",
    "opener": (
        "<!doctype html><script>addEventListener('message', () => { const d = parent.frames[0].document; d.open();"
        ' d.write(\'<!doctype html><script>parent.postMessage("url " + document.URL, "*");</\' + \'script>'
        '<iframe src="{INS}/x?n=opened"></iframe>\'); d.close(); });</script>'
    ),
    # The same, but a javascript: URL's string, which holds the frame, then takes the place of the opened document.
    "opener-replaces": (
        "<!doctype html><script>addEventListener('message', () => { const f = parent.frames[0]; const d = f.document;"
        " d.open(); d.write('opened'); d.close();"
        " f.location.href = 'javascript:\"<iframe src=\\'{INS}/x?n=replaced\\'></iframe>\"';"
        " setTimeout(() => parent.postMessage('url ' + f.document.URL, '*'), 500); });</script>"
    ),
    # A frame of the page's origin under block-all-mixed-content, of a meta element, that tells its page of each
    # violation that it sees, and goes to an insecure URL from its refresh, location.replace() or location.href after
    # its load: the first two are client redirects, whose redirect chain starts at the frame's own URL.
    "refresh": _CLIENT_REDIRECT_FRAME + "<meta http-equiv='refresh' content='0; url={INS}/x?n=refresh'>",
    "replace": _CLIENT_REDIRECT_FRAME
    + "<script>addEventListener('load', () => setTimeout(() => location.replace('{INS}/x?n=replace')));</script>",
    "assign": _CLIENT_REDIRECT_FRAME
    + "<script>addEventListener('load', () => setTimeout(() => { location.href = '{INS}/x?n=assign'; }));</script>",
    # The same frame of another site, which its page's location.replace() sends to an insecure URL.
    "remote": _CLIENT_REDIRECT_FRAME,
    # A sandboxed frame of HTTPS under an http: page, whose own frame is of another site, as is the process it goes to.
    "sandboxed": "<iframe src='{SEC}/frame?n=sandboxed-inner'></iframe>",
    "sandboxed-inner": "<p>inner</p>",
}
# A frame that the page makes, whose initial about:blank says what violations of its policies, which it takes from the
# page, it sees, and whose loads the page counts, with the URL that each shows it, or the error of one of another origin.
# NAVIGATE takes it elsewhere 100 ms after the page's load.
_FRAME = (
    "<body><script>let loads = 0; const i = document.createElement('iframe'); i.name = 't'; document.body.append(i);"
    " i.contentDocument.addEventListener('securitypolicyviolation', (e) => log("
    "'frame violation ' + e.effectiveDirective + ' ' + e.blockedURI + ' ' + e.disposition));"
    " i.onload = () => { let href; try { href = i.contentWindow.location.href; } catch (e) { href = e.name; }"
    " log('frame load ' + ++loads + ' ' + href); };"
    " addEventListener('load', () => setTimeout(() => { NAVIGATE }, 100));</script>"
)
# A frame of the page's own URL, NAME, whose own frame goes elsewhere after the page's load and back once there, where a
# redirect then takes it to TO, after which the page says where that frame is and ends: AFTER the traversal, or at the
# frame's load that it brings.
_TRAVERSAL = (
    "<script>if (window === top) document.write(\"<iframe src='{PAGE}/NAME'></iframe>\");"
    " else if (parent === top) document.write(\"<iframe src='{PAGE}/then-redirect?n=b1&to=TO'></iframe>\");"
    " if (window === top) addEventListener('load', () => {"
    " const i = frames[0].document.querySelector('iframe'); let loads = 0; let ended = false;"
    " const end = () => { if (ended) return; ended = true;"
    " log('inner ' + i.contentWindow.location.href); window.finished = true; };"
    " i.onload = () => { if (++loads === 1) { history.back(); AFTER } else { end(); } };"
    " i.contentWindow.location.href = '{PAGE}/x?n=b2'; });</script>"
)
_WEBSOCKET = (
    "<script>try {{ const ws = new WebSocket('{url}'); log('ws url ' + ws.url);"
    " ws.onopen = () => log('ws open'); ws.onmessage = ({{data}}) => log('ws message ' + data);"
    " ws.onerror = () => log('ws error');"
    " ws.onclose = (e) => log('ws close ' + e.code + ' ' + e.wasClean);"
    " }} catch (e) {{ log('ws threw ' + e.name + ': ' + e.message); }}</script>"
)
# Each case's markup of the page, with {INS} for an insecure origin that a request reaches in the clear, {UPG} for one
# that a request reaches only once upgraded, {SEC} for that one's https: origin, {LOCAL} for an insecure one of a local
# network, {PAGE} and {PAGEINS} for the page's own origin and its http: twin, and {WS}, {UWS} and {LWS} for the ws: URLs
# of the first two and the last, the lines of its response, whose values take the same, and how long it waits after
# its load event.
_CASES: dict[str, tuple[str, list[tuple[str, str]], int]] = {
    # Chrome upgrades an image of itself, but not one that a srcset or a picture element chose, which it blocks, and
    # whose preload, which the preload scanner makes of an image in a picture element, is an image's.
    "image": (_img("img", "{UPG}/pixel?n=img"), [], 600),
    "image-srcset": (_img("img", "{UPG}/pixel?n=srcset 1x", "srcset"), [], 600),
    "image-picture": ("<picture>" + _img("img", "{UPG}/pixel?n=picture") + "</picture>", [], 600),
    "image-script": (
        "<script>const i = new Image(); i.onload = () => log('img load'); i.onerror = () => log('img error');"
        " i.src = '{UPG}/pixel?n=script';</script>",
        [],
        600,
    ),
    # Nor one of a host of a local network, which it lets go.
    "image-local-network": (_img("img", "{LOCAL}/pixel?n=local"), [], 600),
    # block-all-mixed-content does not stop the upgrade.
    "image-strict": (_img("img", "{UPG}/pixel?n=strict"), _STRICT, 600),
    # The upgrade upgrades the image's redirects too.
    "image-redirect": (_img("img", "{UPG}/redirect?to={UPG}/pixel%3Fn%3Dafter"), [], 600),
    "fetch": ("<script>ask('fetch', fetch('{INS}/x?n=fetch'));</script>", [], 600),
    "fetch-strict": ("<script>ask('fetch', fetch('{INS}/x?n=fetch'));</script>", _STRICT, 600),
    "fetch-secure": ("<script>ask('fetch', fetch('{SEC}/x?n=fetch'));</script>", [], 600),
    "fetch-local-network": ("<script>ask('fetch', fetch('{LOCAL}/x?n=local'));</script>", [], 600),
    "fetch-redirect": ("<script>ask('fetch', fetch('{SEC}/redirect?to={INS}/x%3Fn%3Dafter'));</script>", [], 600),
    "xhr": (_xhr("xhr", "{INS}/x?n=xhr"), [], 600),
    "script": (_script("script", "{INS}/s.js?n=script"), [], 600),
    "style": (_style("style", "{INS}/s.css?n=style"), [], 600),
    # A text track's preload is mixed content that is blocked, and upgrade-insecure-requests upgrades it.
    "track": (_preload_track("track", "{INS}/t.vtt?n=track"), [], 600),
    "track-upgrades": (_preload_track("track", "{UPG}/t.vtt?n=track-upgrades"), _UIR, 600),
    # A paint worklet's module is blocked wherever its insecure URL is, a local network too, with no word of it but the
    # promise's: as it is added, as another imports it, and as a redirect goes there.
    "worklet": (_worklet("worklet", "{INS}/m.js?n=worklet"), [], 600),
    "worklet-strict": (_worklet("worklet", "{INS}/m.js?n=strict"), _STRICT, 600),
    "worklet-local-network": (_worklet("worklet", "{LOCAL}/m.js?n=local"), [], 600),
    "worklet-import": (_worklet("worklet", "{SEC}/import.js?of={LOCAL}/m.js%3Fn%3Dimported"), [], 600),
    "worklet-redirect": (_worklet("worklet", "{SEC}/redirect?to={LOCAL}/m.js%3Fn%3Dafter"), _STRICT, 600),
    # The page's policy upgrades its modules, those that a module imports too, but only in a graph that starts under it.
    "worklet-upgrades": (_worklet("worklet", "{UPG}/import.js?of={UPG}/m.js%3Fn%3Dimported"), _UIR, 600),
    "worklet-upgrades-later": (
        "<script>window.waits = (async () => {"
        " const added = CSS.paintWorklet.addModule('{SEC}/import.js?held&of={UPG}/m.js%3Fn%3Dimported');"
        " const told = added.then(() => log('worklet added'), (e) => log('worklet ' + e.name + ': ' + e.message));"
        " await fetch('{SEC}/import-asked'); const meta = document.createElement('meta');"
        " meta.httpEquiv = 'Content-Security-Policy'; meta.content = 'upgrade-insecure-requests';"
        " document.head.append(meta); await ask('fetch', fetch('{UPG}/x?n=fetch'));"
        " await fetch('{SEC}/import-release'); await told; })();</script>",
        [],
        1500,
    ),
    "beacon": ("<script>log('beacon ' + navigator.sendBeacon('{INS}/b?n=beacon', 'x'));</script>", [], 600),
    "event-source": (_event_source("es", "{INS}/es?n=es"), [], 600),
    "websocket": (_WEBSOCKET.format(url="{WS}/ws"), [], 600),
    "websocket-local-network": (_WEBSOCKET.format(url="{LWS}/ws"), [], 1000),
    "object": (
        "<object type=text/html data='{INS}/x?n=object' onload=\"log('object load')\""
        " onerror=\"log('object error')\">fallback</object>",
        [],
        600,
    ),
    "ping": (
        "<a id=a ping='{INS}/p?n=ping' href='#done'>a</a><script>addEventListener('load', () => a.click());</script>",
        [],
        600,
    ),
    # A form's insecure action, which it never blocks, says so as the parser sets it and as a script changes it.
    "form": (
        "<form id=f action='{INS}/f?n=form'></form><script>f.action = '{INS}/f?n=changed';</script>",
        [],
        300,
    ),
    "form-upgrades": (
        "<form id=f action='{INS}/f?n=form'></form><script>f.action = '{INS}/f?n=changed';"
        " log('action ' + f.action);</script>",
        _UIR,
        300,
    ),
    "upgrades": (
        "<script>ask('fetch', fetch('{UPG}/x?n=fetch'));"
        " log('beacon ' + navigator.sendBeacon('{UPG}/b?n=beacon', 'x'));</script>"
        + _xhr("xhr", "{UPG}/x?n=xhr")
        + _event_source("es", "{UPG}/es?n=es")
        + _script("script", "{UPG}/s.js?n=script")
        + _style("style", "{UPG}/s.css?n=style")
        + _img("img", "{UPG}/pixel?n=srcset 1x", "srcset"),
        _UIR,
        1000,
    ),
    "upgrades-redirect": (
        "<script>ask('fetch', fetch('{UPG}/redirect?to={UPG}/x%3Fn%3Dafter'));</script>",
        _UIR,
        600,
    ),
    "upgrades-websocket": (_WEBSOCKET.format(url="{UWS}/ws"), _UIR, 1000),
    "upgrades-form": (
        "<script>let loads = 0;</script><iframe name=t onload=\"log('frame load ' + ++loads)\"></iframe>"
        "<form target=t action='{UPG}/x'><input name=n value=form></form>"
        "<script>document.forms[0].submit();</script>",
        _UIR,
        1000,
    ),
    # A frame's document takes its parent's upgrade-insecure-requests, though its own response has none.
    "upgrades-frame": (
        "<script>addEventListener('message', ({data}) => log(data));</script>"
        "<iframe src='{SEC}/frame?n=upgrades'></iframe>",
        _UIR,
        600,
    ),
    # A preload that the policy upgraded serves the fetch() of its URL that the policy upgrades too.
    "upgrades-preload": (
        '<link rel=preload as=fetch href="{UPG}/x?n=preload" crossorigin>'
        "<script>ask('fetch', fetch('{UPG}/x?n=preload'));</script>",
        _UIR,
        600,
    ),
    # An XSLT import of the page's origin whose redirect goes to its http: twin, which the policy upgrades, recorded with
    # XSLT on, as every Persona's variations seed leaves it.
    "upgrades-xslt": (
        "<script>{ const p = new XSLTProcessor(); p.importStylesheet(new DOMParser().parseFromString("
        '\'<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">\''
        " + '<xsl:import href=\"{PAGE}/redirect?to={PAGEINS}/s.xsl\"/></xsl:stylesheet>', 'text/xml'));"
        " const out = p.transformToFragment(new DOMParser().parseFromString('<r/>', 'text/xml'), document);"
        " log('xslt ' + (out ? out.textContent : out)); }</script>",
        _UIR,
        300,
    ),
    # An XSLT import of the page's http: twin, which the policy upgrades before the fetcher asks whether its origin is
    # the page's.
    "upgrades-xslt-twin": (
        "<script>{ const p = new XSLTProcessor(); p.importStylesheet(new DOMParser().parseFromString("
        '\'<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">\''
        " + '<xsl:import href=\"{PAGEINS}/s.xsl?n=import\"/></xsl:stylesheet>', 'text/xml'));"
        " const out = p.transformToFragment(new DOMParser().parseFromString('<r/>', 'text/xml'), document);"
        " log('import ' + (out ? out.textContent : out)); }</script>",
        _UIR,
        300,
    ),
    # An XSLT import whose URL held a line break and a "<", as dangling markup makes one.
    "xslt-dangling": (
        "<script>{ const p = new XSLTProcessor(); p.importStylesheet(new DOMParser().parseFromString("
        '\'<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">\''
        " + '<xsl:import href=\"{PAGE}/s.xsl?n=dangling&#10;&lt;\"/></xsl:stylesheet>', 'text/xml'));"
        " const out = p.transformToFragment(new DOMParser().parseFromString('<r/>', 'text/xml'), document);"
        " log('dangling ' + (out ? out.textContent : out)); }"
        " setTimeout(() => log('entries ' + performance.getEntriesByType('resource')"
        ".filter((e) => e.initiatorType === 'xml').length), 100);</script>",
        [],
        300,
    ),
    # A worker's script whose redirect goes to the page's http: twin, which its creator's policy upgrades.
    "upgrades-worker-redirect": (
        "<script>const w = new Worker('{PAGE}/redirect?to={PAGEINS}/w.js%3Fn%3Dworker');"
        " w.onmessage = ({data}) => log('worker ' + data); w.onerror = () => log('worker error');</script>",
        _UIR,
        1000,
    ),
    # An image whose redirect goes to the page's http: twin, which the policy upgrades, and which the report-only policy
    # sees as it was before the upgrade.
    "upgrades-redirect-report-only": (
        _img("img", "{PAGE}/redirect?to={PAGEINS}/pixel%3Fn%3Dreport"),
        [*_UIR, ("Content-Security-Policy-Report-Only", "img-src https:")],
        600,
    ),
    # A ping to the page's http: twin, which the policy upgrades, says where it was followed from only as Chrome decides
    # it of the URL before the upgrade, and one to the page's own origin does.
    "upgrades-ping": (
        "<a id=a ping='{PAGEINS}/p?n=twin {PAGE}/p?n=own' href='#done'>a</a>"
        "<script>addEventListener('load', () => a.click());</script>",
        _UIR,
        600,
    ),
    # A ping to the page's own origin says where it was followed from until document.domain sets the domain of the
    # page's origin, which the ping URL's fresh origin lacks, as Chrome decides it.
    "ping-document-domain": (
        "<a id=a ping='{PAGE}/p?n=before' href='javascript:void 0'>a</a>"
        "<a id=b ping='{PAGE}/p?n=after' href='javascript:void 0'>b</a>"
        "<script>addEventListener('load', () => { a.click(); document.domain = 'a.test';"
        " log('domain ' + document.domain); b.click(); });</script>",
        [("Origin-Agent-Cluster", "?0")],
        600,
    ),
    # A ping from an about:srcdoc frame of an http: page, which has the page's origin and policy, to that origin, which
    # the policy upgrades, says where it was followed from, as Chrome decides it of the URL before the upgrade, and one
    # to another origin does not.
    "upgrades-ping-srcdoc": (
        "<iframe id=f srcdoc=\"<a id=a ping='/p?n=srcdoc {PAGE}/p?n=other' href='javascript:void 0'>a</a>\"></iframe>"
        "<script>addEventListener('load', () => f.contentDocument.getElementById('a').click());</script>",
        _UIR,
        600,
    ),
    # A fetch() and a beacon that connect-src lets go as they are, which the policy upgrades to URLs that it refuses, as
    # a source of an http: URL with a port of its own matches no https: URL.
    "upgrades-connect-src": (
        "<script>ask('fetch', fetch('{UPG}/x?n=fetch'));"
        " log('beacon ' + navigator.sendBeacon('{UPG}/b?n=beacon', 'x'));"
        " setTimeout(() => log('entries ' + performance.getEntriesByType('resource')"
        ".map((e) => e.initiatorType + ' ' + e.name).sort().join(', ')), 300);</script>",
        [*_UIR, ("Content-Security-Policy", "connect-src {UPG}")],
        600,
    ),
    # A fetch() of mode same-origin from an http: page to a URL of its origin, which the policy upgrades to another.
    "upgrades-same-origin": (
        "<script>ask('fetch', fetch('/x?n=same', {mode: 'same-origin'}));"
        " setTimeout(() => log('entries ' + performance.getEntriesByType('resource')"
        ".map((e) => e.initiatorType + ' ' + e.name).sort().join(', ')), 300);</script>",
        _UIR,
        600,
    ),
    # A script whose redirect goes to an insecure URL with a user and a password, which Chrome blocks for those before
    # it asks whether it is mixed content, so block-all-mixed-content reports nothing.
    "script-redirect-credentials": (
        _script("script", "{PAGE}/redirect?to=http://u:p@b.test:{H}/s.js%3Fn%3Dcredentials"),
        _STRICT,
        600,
    ),
    # A beacon and a keepalive fetch() whose redirects go so, which Chrome's browser, as it follows them, blocks as mixed
    # content without a word, before anything goes there.
    "keepalive-redirect-credentials": (
        "<script>log('beacon ' + navigator.sendBeacon('{PAGE}/redirect?to=http://u:p@b.test:{H}/b%3Fn%3Dbeacon', 'x'));"
        " ask('fetch', fetch('{PAGE}/redirect?to=http://u:p@b.test:{H}/x%3Fn%3Dfetch',"
        " {keepalive: true, mode: 'no-cors'}));</script>",
        _STRICT,
        600,
    ),
    # And ones whose redirects go to an insecure URL with no user or password.
    "keepalive-redirect": (
        "<script>log('beacon ' + navigator.sendBeacon('{PAGE}/redirect?to={INS}/b%3Fn%3Dbeacon', 'x'));"
        " ask('fetch', fetch('{PAGE}/redirect?to={INS}/x%3Fn%3Dfetch', {keepalive: true, mode: 'no-cors'}));</script>",
        [],
        600,
    ),
    # And a fetchLater() that goes while its page lives, whose redirect no renderer hears of.
    "fetch-later-redirect": (
        "<script>fetchLater('{PAGE}/redirect?to={INS}/x%3Fn%3Dlater', {activateAfter: 0});</script>",
        [],
        1000,
    ),
    # And a keepalive fetch() of a frame's document that a replacement took the place of, which Chrome's browser hears
    # of as no navigation, so it holds the redirect to the same document still.
    "keepalive-replaced": ("<iframe src='{PAGE}/frame?n=keepalive-replaced'></iframe>", [], 2500),
    # A fetch() that the policy upgraded keeps its own URL as its response's, until a redirect adds another.
    "upgrades-response-url": (
        "<script>fetch('{UPG}/x?n=url#f').then((r) => log('fetch ' + r.url + ' ' + r.redirected));"
        " fetch('{UPG}/redirect?to={UPG}/x%3Fn%3Dafter').then((r) => log('redirect ' + r.url + ' ' + r.redirected));"
        "</script>",
        _UIR,
        600,
    ),
    # A blocked fetch() fails from a task of its own, so an abort right after it gives the abort's reason.
    "fetch-blocked-abort": (
        "<script>const c = new AbortController(); const p = fetch('{INS}/x?n=abort', {signal: c.signal});"
        " c.abort('why'); p.then((r) => log('fetch ' + r.status), (e) => log('fetch ' + e));"
        " const d = new AbortController(); const q = fetch('{SEC}/x?n=dangling\\n<', {signal: d.signal});"
        " d.abort('also'); q.then((r) => log('dangling ' + r.status), (e) => log('dangling ' + e));"
        " setTimeout(() => log('entries ' + performance.getEntriesByType('resource')"
        ".filter((e) => e.initiatorType === 'fetch').length), 100);</script>",
        [],
        600,
    ),
    "worker": (_worker("plain"), [], 1000),
    "worker-upgrades": (_worker("upgrades"), [], 1000),
    # A data: worker of the page has an opaque origin, whose own blob: URLs are not potentially trustworthy.
    "worker-data-blob": (
        "<script>new Worker('data:text/javascript,' + encodeURIComponent("
        "\"const u = URL.createObjectURL(new Blob(['postMessage(\\\"import ran\\\");'], {type: 'text/javascript'}));\""
        " + \"const e = URL.createObjectURL(new Blob(['data: hi\\\\n\\\\n'], {type: 'text/event-stream'}));\""
        " + \"fetch(u).then((r) => postMessage('fetch ' + r.status), (x) => postMessage('fetch ' + x.name));\""
        " + \"const s = new EventSource(e); s.onmessage = ({data}) => { postMessage('es message ' + data); s.close(); };\""
        " + \"s.onerror = () => { postMessage('es error ' + s.readyState); s.close(); };\""
        " + \"try { importScripts(u); } catch (x) { postMessage('import ' + x.name + ': ' + x.message); }\""
        ")).onmessage = ({data}) => log('worker ' + data);</script>",
        [],
        1000,
    ),
    # And what the worker's Performance Timeline holds of those requests.
    "worker-data-blob-entries": (
        "<script>new Worker('data:text/javascript,' + encodeURIComponent("
        "\"const u = URL.createObjectURL(new Blob(['postMessage(1);'], {type: 'text/javascript'}));\""
        " + \"const e = URL.createObjectURL(new Blob(['data: hi\\\\n\\\\n'], {type: 'text/event-stream'}));\""
        ' + "fetch(u).catch(() => {}); const s = new EventSource(e); s.onerror = () => s.close();"'
        ' + "try { importScripts(u); } catch (x) {}"'
        " + \"setTimeout(() => postMessage('entries ' + performance.getEntriesByType('resource')"
        ".map((r) => r.initiatorType + ' ' + r.name).join(', ')), 300);\""
        ")).onmessage = ({data}) => log('worker ' + data);</script>",
        [],
        1000,
    ),
    # A URL whose line break or tab the parser took out, and that held a "<", may be dangling markup, which Chrome
    # blocks with no word of it in the console. A line break alone lets it go.
    "dangling-markup": (
        "<script>ask('fetch', fetch('{SEC}/x?n=dangling\\n<'));"
        " ask('fetch-newline', fetch('{SEC}/x?n=newline\\n'));"
        " fetchLater('{SEC}/x?n=later-dangling\\n<', {activateAfter: 0});"
        " fetchLater('{SEC}/x?n=later-newline\\n', {activateAfter: 0});</script>"
        + _img("img", "{SEC}/pixel?n=dangling\n<"),
        [],
        600,
    ),
    # Chrome's browser blocks a frame's navigation to an insecure URL from an https: page, as it starts and at a
    # redirect, the frame's own location's too, and the frame keeps its document, with no load: the console names a
    # frame, a link's resource or a form's action, and block-all-mixed-content reports it at the frame's document.
    "frame-src": (_FRAME.replace("NAVIGATE", "i.src = '{INS}/x?n=src';"), [], 1500),
    "frame-redirect": (_FRAME.replace("NAVIGATE", "i.src = '{PAGE}/redirect?to={INS}/x%3Fn%3Dredirect';"), [], 1500),
    "frame-strict": (_FRAME.replace("NAVIGATE", "i.src = '{INS}/x?n=strict';"), _STRICT, 1500),
    "frame-location": (_FRAME.replace("NAVIGATE", "i.contentWindow.location.href = '{INS}/x?n=location';"), [], 1500),
    "frame-link": (
        _FRAME.replace("NAVIGATE", "a.click();") + "<a id=a target=t href='{INS}/x?n=link'>a</a>",
        [],
        1500,
    ),
    "frame-form": (
        _FRAME.replace("NAVIGATE", "f.submit();")
        + "<form id=f target=t method=post action='{INS}/x?n=form'><input name=v value=1></form>",
        [],
        1500,
    ),
    # But not one to a host of a local network, with a warning, of a form's action, and of a resource as the browser
    # goes back to the form's entry, which it has no response of. The frame goes back from a document of the page's
    # process, whose console keeps the warning, where that of another site's process may go before it is read.
    "frame-local": (_FRAME.replace("NAVIGATE", "i.src = '{LOCAL}/x?n=local';"), [], 1500),
    "frame-local-form-back": (
        _FRAME.replace(
            "NAVIGATE",
            "f.submit(); setTimeout(() => { i.contentWindow.location = '{PAGE}/x?n=next';"
            " setTimeout(() => history.back(), 600); }, 600);",
        )
        + "<form id=f target=t method=post action='{LOCAL}/x?n=form'><input name=v value=1></form>",
        [],
        2500,
    ),
    # A frame of another site's frame, whose console names the page by its origin alone.
    "frame-nested": (
        "<iframe src='{SEC}/frame?n=nest' onload=\"log('outer load')\"></iframe>"
        "<script>addEventListener('message', (e) => log('message ' + e.data));</script>",
        [],
        2500,
    ),
    # Two frames of another site under a page of http:, whose second opens the first's document: the console names the
    # page of the first by the URL that the browser last committed for it, not the one that document.open() gave it.
    "frame-opened": (
        "<iframe src='{SEC}/frame?n=opened'></iframe><iframe src='{SEC}/frame?n=opener'></iframe>"
        "<script>addEventListener('message', (e) => log('message ' + e.data));"
        " addEventListener('load', () => frames[1].postMessage('go', '*'));</script>",
        [],
        2500,
    ),
    # And once a javascript: URL's string has then taken the place of the opened document, which the browser hears of
    # as no navigation.
    "frame-opened-replaced": (
        "<iframe src='{SEC}/frame?n=opened'></iframe><iframe src='{SEC}/frame?n=opener-replaces'></iframe>"
        "<script>addEventListener('message', (e) => log('message ' + e.data));"
        " addEventListener('load', () => frames[1].postMessage('go', '*'));</script>",
        [],
        2500,
    ),
    # A frame's client redirect to an insecure URL, which Chrome blocks: block-all-mixed-content reports the frame's
    # own URL, which heads the redirect chain, and a frame's location.href after its load, no client redirect, the URL.
    "frame-refresh": (
        "<iframe src='{PAGE}/frame?n=refresh'></iframe><script>addEventListener('message', (e) => log('message ' + e.data));</script>",
        [],
        1500,
    ),
    "frame-replace": (
        "<iframe src='{PAGE}/frame?n=replace'></iframe><script>addEventListener('message', (e) => log('message ' + e.data));</script>",
        [],
        1500,
    ),
    "frame-assign": (
        "<iframe src='{PAGE}/frame?n=assign'></iframe><script>addEventListener('message', (e) => log('message ' + e.data));</script>",
        [],
        1500,
    ),
    # No client redirect either: the page's location.replace() of a frame on its synchronous about:blank, and of a frame
    # of another site, whose page asks Chrome's browser for it.
    "frame-blank-replace": (
        _FRAME.replace("document.body.append(i);", "i.src = 'about:blank'; document.body.append(i);").replace(
            "NAVIGATE", "i.contentWindow.location.replace('{INS}/x?n=blank');"
        ),
        _STRICT,
        1500,
    ),
    # The page sends its sandboxed frame's own frame to an insecure URL: the sandboxed frame's document, of an opaque
    # origin, makes it mixed content, and Chrome's browser names it by that origin's URL, which is empty, where the two
    # frames' processes differ.
    "frame-sandboxed": (
        "<iframe sandbox='allow-scripts' src='{PAGE}/frame?n=sandboxed'></iframe><script>"
        "addEventListener('load', () => { frames[0][0].location.href = '{INS}/x?n=sandboxed'; });</script>",
        [],
        1500,
    ),
    "frame-remote-replace": (
        "<iframe src='{SEC}/frame?n=remote'></iframe><script>addEventListener('message', (e) => log('message ' + e.data));"
        " addEventListener('load', () => frames[0].location.replace('{INS}/x?n=remote'));</script>",
        [],
        1500,
    ),
    # The page's upgrade-insecure-requests upgrades a frame's navigation as it starts, and the Session the redirect of
    # one, whose report-only frame-src sees the http: URL each time. Neither sends a Referer, which the browser drops
    # for the http: URL before the upgrade.
    "frame-upgraded": (_FRAME.replace("NAVIGATE", "i.src = '{UPG}/x?n=upgraded&referer';"), _UIR, 1500),
    "frame-upgraded-redirect": (
        _FRAME.replace("NAVIGATE", "i.src = '{UPG}/redirect?referer&to={UPG}/x%3Fn%3Dafter%26referer';"),
        [*_UIR, ("Content-Security-Policy-Report-Only", "frame-src https:")],
        1500,
    ),
    # A frame of the page's http: twin, upgraded to the page's own URL, which its own frame of it then names a third
    # time: the browser finds that frame's navigation self-referential after the upgrade, so it ends before its request
    # and that frame keeps its first document, once a report-only frame-src has seen the http: URL at each level. The
    # page counts its frames of https: documents.
    "frame-upgraded-self": (
        "<iframe src='{PAGEINS}/frame-upgraded-self'></iframe><script>if (window === top) addEventListener('load', () => {"
        " let w = window, depth = 0;"
        " while (w.frames.length && w.frames[0].location.protocol === 'https:') { w = w.frames[0]; depth++; }"
        " log('depth ' + depth + ' ' + (w.frames.length ? w.frames[0].location.href : 'none')); });</script>",
        [*_UIR, ("Content-Security-Policy-Report-Only", "frame-src https:")],
        1500,
    ),
    # A frame started that traversal, so the browser holds it to the check of self-reference at its redirect: the frame
    # keeps its document where the redirect goes to the page's own URL, a second after the traversal, and follows one
    # that goes elsewhere. Each case ends itself, well before its wait.
    "frame-traversal-self": (
        _TRAVERSAL.replace("NAME", "frame-traversal-self")
        .replace("TO", "{PAGE}/frame-traversal-self")
        .replace("AFTER", "setTimeout(end, 1000);"),
        [],
        20000,
    ),
    "frame-traversal-other": (
        _TRAVERSAL.replace("NAME", "frame-traversal-other").replace("TO", "{PAGE}/x?n=b3").replace(" AFTER", ""),
        [],
        20000,
    ),
}
# Top-level form submissions from the page's load event, which leave the page, so each case says how the navigation
# ended, with the URL and the status of the document that it loaded or the net error that ended it. A form of an https:
# page that goes to an insecure URL, or that a 307 or a 308 keeps a POST of and takes there, never sends that request:
# Chrome shows its warning in the page's place, ERR_BLOCKED_BY_CLIENT, where a Page keeps the form's document. A 302
# that makes the POST a GET, and a GET that a 307 takes there, go.
_SUBMIT = "<script>addEventListener('load', () => document.getElementById('f').submit());</script>"
_FORMS: dict[str, tuple[str, list[tuple[str, str]], int]] = {
    "form-get": ("<form id=f action='{INS}/landing'><input name=n value=get></form>" + _SUBMIT, [], 0),
    "form-post": (
        "<form id=f method=post action='{INS}/landing?n=post'><input name=v value=1></form>" + _SUBMIT,
        [],
        0,
    ),
    "form-post-307": (
        "<form id=f method=post action='{PAGE}/redirect?status=307&to={INS}/landing%3Fn%3D307'>"
        "<input name=v value=1></form>" + _SUBMIT,
        [],
        0,
    ),
    "form-post-308": (
        "<form id=f method=post action='{PAGE}/redirect?status=308&to={INS}/landing%3Fn%3D308'>"
        "<input name=v value=1></form>" + _SUBMIT,
        [],
        0,
    ),
    "form-post-302": (
        "<form id=f method=post action='{PAGE}/redirect?to={INS}/landing%3Fn%3D302'><input name=v value=1></form>"
        + _SUBMIT,
        [],
        0,
    ),
    "form-get-307": (
        "<form id=f action='{PAGE}/redirect'><input name=status value=307>"
        "<input name=to value='{INS}/landing?n=get307'></form>" + _SUBMIT,
        [],
        0,
    ),
    # The page's policy upgrades the action, so the form goes to https:.
    "form-post-upgraded": (
        "<form id=f method=post action='{UPG}/landing?n=upgraded'><input name=v value=1></form>" + _SUBMIT,
        _UIR,
        0,
    ),
}
# The cases whose page is of http://x.test.
_HTTP_PAGES = frozenset(
    {"frame-opened", "frame-opened-replaced", "frame-sandboxed", "upgrades-ping-srcdoc", "upgrades-same-origin"}
)
_WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
_BLOB_UUID = re.compile(r"(?<=blob:null/)[0-9a-f-]{36}")
# What a socket that passes its checks says once it connects, which a Page's never does, a Known Gap (docs/runtime.md,
# "WebSocket and WebTransport"), so of such a socket only its URL is compared.
_CONNECTED = ("ws open", "ws message ", "ws error", "ws close ")


class Servers:
    """A server over TLS and one in the clear, which share what each request that reached them asked."""

    def __init__(self) -> None:
        self.asked: list[list[str]] = []
        # Whether a held /import.js has been asked for, and may be answered.
        self.import_asked = threading.Event()
        self.import_released = threading.Event()
        # How many times each name of /then-redirect was asked for.
        self.then_redirect: dict[str, int] = {}
        self.tls = _Server(self, tls=True)
        self.plain = _Server(self, tls=False)
        self.s = str(self.tls.server_port)
        self.h = str(self.plain.server_port)
        for server in (self.tls, self.plain):
            threading.Thread(target=server.serve_forever, daemon=True).start()

    def url(self, name: str) -> str:
        return f"http://x.test/{name}" if name in _HTTP_PAGES else f"https://a.test:{self.s}/{name}"

    @property
    def host_resolver_rules(self) -> str:
        """The host rules, with x.test's port 80 mapped to the plain server and its port 443 to the TLS one."""
        return f"MAP x.test:80 127.0.0.1:{self.h}, MAP x.test:443 127.0.0.1:{self.s}, {HOST_RESOLVER_RULES}"

    def fill(self, text: str) -> str:
        return (
            text.replace("{INS}", "http://b.test:{H}")
            .replace("{UPG}", "http://b.test:{S}")
            .replace("{SEC}", "https://b.test:{S}")
            .replace("{LOCAL}", "http://c.local:{H}")
            .replace("{PAGEINS}", "http://a.test:{S}")
            .replace("{PAGE}", "https://a.test:{S}")
            .replace("{WS}", "ws://b.test:{H}")
            .replace("{UWS}", "ws://b.test:{S}")
            .replace("{LWS}", "ws://c.local:{H}")
            .replace("{S}", self.s)
            .replace("{H}", self.h)
        )

    def clean(self, text: str) -> str:
        """`text` with each server's port as S or H, a form's encoded one too, and a blob: URL's random UUID as UUID."""
        text = text.replace(f":{self.s}", ":S").replace(f":{self.h}", ":H")
        text = text.replace(f"%3A{self.s}", "%3AS").replace(f"%3A{self.h}", "%3AH")
        return _BLOB_UUID.sub("UUID", text)

    def close(self) -> None:
        for server in (self.tls, self.plain):
            server.shutdown()
            server.server_close()


class _Server(QuietServer):
    def __init__(self, servers: Servers, *, tls: bool) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.servers = servers
        self.is_tls = tls
        if tls:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(PRIVATE_CERTIFICATE)
            self.socket = context.wrap_socket(self.socket, server_side=True, do_handshake_on_connect=False)

    def finish_request(self, request: Any, client_address: Any) -> None:
        # Each connection's TLS handshake is on its own thread, so that one that never starts it, as a connection that
        # Chrome makes ahead to the http: URL of this port that a policy upgrades, holds up no other.
        if self.is_tls:
            request.do_handshake()
        super().finish_request(request, client_address)


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        self._answer()

    def do_POST(self) -> None:
        self.rfile.read(int(self.headers.get("Content-Length") or 0))
        self._answer()

    def _answer(self) -> None:
        assert isinstance(self.server, _Server)
        servers = self.server.servers
        path, _, query = self.path.partition("?")
        q = {key: values[0] for key, values in urllib.parse.parse_qs(query, keep_blank_values=True).items()}
        page = _CASES.get(path[1:]) or _FORMS.get(path[1:])
        if page is None:
            asked = [
                "tls" if self.server.is_tls else "plain",
                self.command,
                servers.clean(self.headers["Host"]),
                servers.clean(self.path),
            ]
            # Where a ping says that its link was followed from.
            if (ping_from := self.headers["Ping-From"]) is not None:
                asked.append("Ping-From " + servers.clean(ping_from))
            # The Referer that came, where a case asks for it.
            if "referer" in q:
                asked.append("Referer " + servers.clean(self.headers["Referer"] or "none"))
            servers.asked.append(asked)
        lines: list[tuple[str, str]] = [("Access-Control-Allow-Origin", "*")]
        status = 200
        content_type = "text/plain"
        body = b"ok"
        if page is not None:
            markup, case_lines, wait = page
            lines += [(name, servers.fill(value)) for name, value in case_lines]
            content_type = "text/html; charset=utf-8"
            body = (_HEAD.replace("WAIT", str(wait)) + servers.fill(markup)).encode()
        elif path == "/worker.js":
            source, worker_lines = _WORKERS[q["n"]]
            lines += worker_lines
            content_type = "text/javascript"
            body = servers.fill(source).encode()
        elif path == "/frame":
            content_type = "text/html; charset=utf-8"
            body = servers.fill(_FRAMES[q["n"]]).encode()
        elif path == "/pixel":
            content_type = "image/gif"
            body = _PIXEL
        elif path == "/redirect":
            time.sleep(float(q.get("delay", "0")))
            status = int(q.get("status", "302"))
            lines.append(("Location", q["to"]))
            body = b""
        elif path == "/then-redirect":
            # The first request of a name is answered, and each later one redirected, as a traversal asks again.
            count = servers.then_redirect.get(q["n"], 0)
            servers.then_redirect[q["n"]] = count + 1
            lines.append(("Cache-Control", "no-store"))
            if count:
                status = 302
                lines.append(("Location", q["to"]))
                body = b""
        elif path == "/landing":
            content_type = "text/html; charset=utf-8"
            body = b'<!doctype html><link rel=icon href="data:,"><title>landed</title>'
        elif path == "/s.js":
            content_type = "text/javascript"
            body = b"log('script ran');"
        elif path == "/w.js":
            content_type = "text/javascript"
            body = b"postMessage('import ran');"
        elif path == "/m.js":
            content_type = "text/javascript"
            body = b""
        elif path == "/import.js":
            if "held" in q:
                servers.import_asked.set()
                servers.import_released.wait(_TIMEOUT_SECONDS)
            content_type = "text/javascript"
            body = f"import '{q['of']}';".encode()
        elif path == "/import-asked":
            servers.import_asked.wait(_TIMEOUT_SECONDS)
        elif path == "/import-release":
            servers.import_released.set()
        elif path == "/s.xsl":
            content_type = "text/xsl"
            body = (
                b'<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">'
                b'<xsl:template match="/">imported</xsl:template></xsl:stylesheet>'
            )
        elif path == "/s.css":
            content_type = "text/css"
            body = b"body { color: green; }"
        elif path == "/es":
            content_type = "text/event-stream"
            body = b"data: hi\n\n"
        elif path == "/ws":
            self._accept_websocket()
            return
        self.send_response(status)
        for name, value in lines:
            self.send_header(name, value)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _accept_websocket(self) -> None:
        """Take the WebSocket handshake, send one message, and close."""
        accept = base64.b64encode(hashlib.sha1((self.headers["Sec-WebSocket-Key"] + _WS_GUID).encode()).digest())
        self.send_response(101)
        self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", accept.decode())
        self.end_headers()
        # A text frame of "hi", and a close frame of 1000.
        self.wfile.write(b"\x81\x02hi\x88\x02\x03\xe8")
        self.wfile.flush()
        self.connection.settimeout(5)
        with contextlib.suppress(OSError):
            while self.connection.recv(4096):
                pass
        self.close_connection = True

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@contextlib.contextmanager
def _page_of(name: str) -> Generator[tuple[Any, Servers]]:
    """Open the case `name` and give its Page and the servers."""
    servers = Servers()
    settings = PrivateSettings(
        host_resolver_rules=servers.host_resolver_rules,
        ignore_certificate_errors_spki_list=[PRIVATE_CERTIFICATE_SPKI_HASH],
    )
    try:
        with (
            mitto.Session(_settings=settings) as session,
            session._open_page(servers.url(name), timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            yield page, servers
    finally:
        servers.close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_mixed_content_is_held_to_as_chrome_holds_it(name: str) -> None:
    expected = _AS_CHROME[name]
    with _page_of(name) as (page, servers):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while not page.evaluate("window.finished === true", timeout=_TIMEOUT_SECONDS):
            assert time.monotonic() < deadline
            time.sleep(0.05)
        said = sorted(servers.clean(line) for line in page.evaluate("said", timeout=_TIMEOUT_SECONDS))
        console = sorted(servers.clean(message.text) for message in page.console_messages)
        asked = sorted(servers.asked)
    assert said == [line for line in expected["said"] if not line.startswith(_CONNECTED)]
    assert asked == [line for line in expected["asked"] if line[3] != "/ws"]
    assert console == expected["console"]


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_FORMS))
def test_a_top_level_form_to_an_insecure_url_goes_as_in_chrome(name: str) -> None:
    expected = _AS_CHROME[name]
    with _page_of(name) as (page, servers):
        try:
            navigation = page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
            ended: dict[str, Any] = {"url": servers.clean(navigation.url), "status": navigation.status}
        except mitto.RequestError as error:
            ended = {"net_error": error.net_error}
        console = sorted(servers.clean(message.text) for message in page.console_messages)
        asked = sorted(servers.asked)
    assert ended == expected["ended"]
    assert asked == expected["asked"]
    assert console == expected["console"]
