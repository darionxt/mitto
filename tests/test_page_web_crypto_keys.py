"""Tests of the members of crypto.subtle that work with secret keys, in Pages that a Session opened, on a local server.

tests/web_crypto_key_cases.js runs in a Page at an HTTP origin and in a worker of it, and gives what the members did,
which tests/data/web_crypto_key_cases.json holds as Chrome 157 gave it for the same script on the same kind of page,
headless on macOS (157.0.8103.79). native/test/webcrypto has the algorithms themselves, with their vectors.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._errors import PageTimeoutError
from mitto._page import Page
from tests.page_processes import process_is_gone
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_SHORT_TIMEOUT = 0.3
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "web_crypto_key_cases.js").read_text()
_AS_CHROME = json.loads((_TESTS / "data" / "web_crypto_key_cases.json").read_text())
# A page that derives bits as it goes, so that nothing else of its own runs before the back/forward cache keeps it.
_KEPT = """<!doctype html><title>k</title><body><script>
window.log = [];
let password;
crypto.subtle.importKey('raw', new Uint8Array(8), 'PBKDF2', false, ['deriveBits']).then((key) => {
  password = key;
  window.ready = true;
});
const algorithm = {name: 'PBKDF2', hash: 'SHA-256', salt: new Uint8Array(8), iterations: 50000};
addEventListener('pagehide', (e) => {
  log.push('pagehide:' + e.persisted);
  crypto.subtle.deriveBits(algorithm, password, 128).then((bits) => log.push('bits:' + bits.byteLength));
  crypto.subtle.exportKey('raw', password).catch((e) => log.push(e.name));
});
addEventListener('pageshow', (e) => log.push('pageshow:' + e.persisted));
document.addEventListener('freeze', () => log.push('freeze'));
document.addEventListener('resume', () => log.push('resume'));
</script>"""


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    """Return a server on 127.0.0.1, whose pages are secure contexts."""
    with RecordingServer() as page_server:
        yield page_server


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def test_keys_their_order_of_checks_and_their_errors_are_chrome_s(
    session: mitto.Session, server: RecordingServer
) -> None:
    with _open_page(session, server.page("/", "<title>c</title>")) as page:
        record = page.evaluate(_CASES, timeout=TIMEOUT_SECONDS)
    as_chrome = _AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for place in ("page", "worker"):
        assert set(record[place]) == set(as_chrome[place])
        for section, expected in as_chrome[place].items():
            assert record[place][section] == expected, f"{section} in a {place}"
    assert record["realms"] == as_chrome["realms"]
    assert record["gone"] == as_chrome["gone"]


def test_a_getter_that_removes_the_frame_of_an_export_leaves_the_page_whole(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The key's text becomes an object of the frame's, whose missing members are looked up on its Object.prototype, and
    # the promise looks there for a `then`.
    script = """
      (async () => {
        const removes = async (member, throws) => {
          const frame = document.body.appendChild(document.createElement('iframe'));
          const {crypto: {subtle}, Object} = frame.contentWindow;
          const key = await subtle.importKey('raw', new Uint8Array(16), 'AES-GCM', true, ['encrypt']);
          let calls = 0;
          Object.defineProperty(Object.prototype, member, {get() {
            ++calls;
            frame.remove();
            if (throws) throw new Error('thrown');
          }});
          const exported = subtle.exportKey('jwk', key).then(() => 'settled', () => 'settled');
          const state = await Promise.race([exported, new Promise((resolve) => setTimeout(resolve, 100, 'pending'))]);
          return [calls, frame.isConnected, state];
        };
        const record = [await removes('crv', false), await removes('crv', true)];
        record.push((await removes('then', false)).slice(0, 2));
        const key = await crypto.subtle.importKey('raw', new Uint8Array(16), 'AES-GCM', true, ['encrypt']);
        return [...record, (await crypto.subtle.exportKey('jwk', key)).kty];
      })()
    """
    with _open_page(session, server.page("/", "<title>c</title>")) as page:
        assert page.evaluate(script, timeout=TIMEOUT_SECONDS) == [
            [1, False, "pending"],
            [1, False, "pending"],
            [1, False],
            "oct",
        ]


def test_a_kept_window_has_its_derived_bits_once_it_comes_back(session: mitto.Session, server: RecordingServer) -> None:
    kept = server.page("/kept", _KEPT)
    server.page("/", "<title>c</title>")

    with _open_page(session, kept) as page:
        page.evaluate(
            "new Promise((resolve) => { (function wait() { window.ready ? resolve() : setTimeout(wait); })(); })"
        )
        page.evaluate("location.href = '/'; 0")
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        # The thread that derives them ends its work while the window is frozen.
        page.evaluate("new Promise((resolve) => setTimeout(resolve, 1000))")
        page.evaluate("history.back(); 0")
        assert page.wait_for_navigation(timeout=TIMEOUT_SECONDS).restored
        page.evaluate(
            "new Promise((resolve) => { (function wait() { log.at(-1).startsWith('bits') ? resolve() : setTimeout(wait); })(); })",
            timeout=TIMEOUT_SECONDS,
        )
        assert page.evaluate("log") == _AS_CHROME["kept"]


def test_a_page_runs_and_ends_while_its_bits_are_derived(session: mitto.Session, server: RecordingServer) -> None:
    # Four billion iterations take many minutes on a thread of their own, which the Page's end does not wait for.
    script = (
        "crypto.subtle.importKey('raw', new Uint8Array(8), 'PBKDF2', false, ['deriveBits']).then((key) =>"
        " crypto.subtle.deriveBits({name: 'PBKDF2', hash: 'SHA-512', salt: new Uint8Array(8), iterations: 0xffffffff},"
        " key, 512))"
    )
    page = _open_page(session, server.page("/", "<title>c</title>"))
    with pytest.raises(PageTimeoutError):
        page.evaluate(script, timeout=_SHORT_TIMEOUT)
    assert page.evaluate("1 + 1", timeout=TIMEOUT_SECONDS) == 2

    page.close()

    assert process_is_gone(page.process_id)


@pytest.mark.usefixtures("exposed_gc")
def test_a_derivation_keeps_no_removed_frame(session: mitto.Session, server: RecordingServer) -> None:
    # The first frame derives nothing. The second leaves a derivation that runs for minutes, and one that waits for it.
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        const algorithm = {name: 'PBKDF2', hash: 'SHA-512', salt: new Uint8Array(8), iterations: 0xffffffff};
        const removed = async (derivations) => {
          const frame = document.body.appendChild(document.createElement('iframe'));
          const {crypto: {subtle}, document: inner} = frame.contentWindow;
          const key = await subtle.importKey('raw', new Uint8Array(8), 'PBKDF2', false, ['deriveBits']);
          for (let i = 0; i < derivations; i++) subtle.deriveBits(algorithm, key, 512);
          await wait(10);
          frame.remove();
          return new WeakRef(inner);
        };
        const refs = [await removed(0), await removed(2)];
        for (let i = 0; i < 5; i++) { await wait(50); gc(); }
        return refs.map((ref) => ref.deref() === undefined);
      })()
    """
    with _open_page(session, server.page("/", "<title>c</title>")) as page:
        assert page.evaluate(script, timeout=TIMEOUT_SECONDS) == [True, True]


def test_a_worker_that_ends_drops_its_derivations(session: mitto.Session, server: RecordingServer) -> None:
    # The page's own derivation comes after the worker's on the one thread, whose results then have no worker to go to.
    # The worker says so in the task that asks for them, so before any result could come to it.
    script = """
      new Promise((resolve, reject) => {
        const start = async (times) => {
          const key = await crypto.subtle.importKey('raw', new Uint8Array(8), 'PBKDF2', false, ['deriveBits']);
          const algorithm = {name: 'PBKDF2', hash: 'SHA-256', salt: new Uint8Array(8), iterations: 200000};
          return Array.from({length: times}, () => crypto.subtle.deriveBits(algorithm, key, 128));
        };
        const worker = new Worker(URL.createObjectURL(new Blob([`(${start})(3).then(() => postMessage('started'))`])));
        worker.onerror = (e) => reject(new Error(e.message));
        worker.onmessage = (e) => {
          worker.terminate();
          start(1).then(([bits]) => bits).then((bits) => resolve([e.data, bits.byteLength]), reject);
        };
      })
    """
    with _open_page(session, server.page("/", "<title>c</title>")) as page:
        assert page.evaluate(script, timeout=TIMEOUT_SECONDS) == ["started", 16]
        assert page.evaluate("1 + 1", timeout=TIMEOUT_SECONDS) == 2


def test_a_call_s_timeout_and_the_page_s_end_need_no_signature_to_finish(
    session: mitto.Session, server: RecordingServer
) -> None:
    # As in Chrome, sign() runs on the thread of the script that asked for it, which nothing can stop meanwhile.
    script = """
      crypto.subtle.generateKey({name: 'HMAC', hash: 'SHA-512'}, false, ['sign']).then((key) => {
        const data = new Uint8Array(1 << 26);
        for (;;) crypto.subtle.sign('HMAC', key, data);
      })
    """
    page = _open_page(session, server.page("/", "<title>c</title>"))
    with pytest.raises(PageTimeoutError):
        page.evaluate(script, timeout=_SHORT_TIMEOUT)
    with pytest.raises(PageTimeoutError):
        page.evaluate("1", timeout=_SHORT_TIMEOUT)

    page.close()

    assert process_is_gone(page.process_id)
