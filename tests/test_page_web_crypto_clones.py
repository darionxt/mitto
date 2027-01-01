"""Tests of the clones of a CryptoKey in Pages that a Session opened, on a local server.

tests/web_crypto_clone_cases.js runs in a Page at an HTTP origin and gives what became of the keys that it cloned, sent
and stored, which tests/data/web_crypto_clone_cases.json holds as Chrome 157 gave it for the same script on the same
pages, headless on macOS (157.0.8103.79). native/test/dom/crypto_key_serialization_test.cc has the bytes of a clone, and
what is refused of bytes that no writer made.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._native import PrivateSettings
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).parent
_CASES = (_TESTS / "web_crypto_clone_cases.js").read_text()
_AS_CHROME = json.loads((_TESTS / "data" / "web_crypto_clone_cases.json").read_text())
# Says what messages it gets, and has a frame of 127.0.0.1's below it.
_FRAME = """<!doctype html><title>f</title><body><script>
onmessage = onmessageerror = (e) => parent.postMessage([isSecureContext, e.type, String(e.data)], '*');
const frame = document.createElement('iframe');
frame.src = `http://127.0.0.1:${location.port}/blank`;
frame.onload = () => parent.postMessage('ready', '*');
document.body.append(frame);
</script>"""


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def url() -> Iterator[str]:
    """Return the URL of a blank page on 127.0.0.1, which is a secure context, whose server has the frames' pages."""
    with RecordingServer() as server:
        server.page("/frame", _FRAME)
        server.page("/blank", "<!doctype html><title>b</title>")
        yield server.page("/", "<!doctype html><title>c</title><body>")


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


@pytest.mark.usefixtures("page_program")
def test_clones_of_keys_are_chrome_s(url: str) -> None:
    settings = PrivateSettings(host_resolver_rules="MAP insecure.test 127.0.0.1")
    with mitto.Session(_settings=settings) as session, _open_page(session, url) as page:
        record = page.evaluate(_CASES, timeout=TIMEOUT_SECONDS)
    as_chrome = _AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_a_stored_key_comes_back_in_another_session(tmp_path: Path) -> None:
    # The key cannot be exported, so what it encrypts says that it is the same.
    opened = """
      const opened = new Promise((resolve, reject) => {
        const request = indexedDB.open('keys', 1);
        request.onupgradeneeded = () => request.result.createObjectStore('keys');
        request.onsuccess = () => resolve(request.result);
        request.onerror = () => reject(request.error);
      });
      const encrypted = async (key) => new Uint8Array(await crypto.subtle.encrypt(
        {name: 'AES-GCM', iv: new Uint8Array(12)}, key, new Uint8Array(5))).join();
    """
    store = f"""(async () => {{{opened}
      const key = await crypto.subtle.generateKey({{name: 'AES-GCM', length: 256}}, false, ['encrypt']);
      const transaction = (await opened).transaction('keys', 'readwrite', {{durability: 'strict'}});
      transaction.objectStore('keys').put({{key}}, 1);
      await new Promise((resolve) => transaction.oncomplete = resolve);
      return encrypted(key);
    }})()"""
    read = f"""(async () => {{{opened}
      const request = (await opened).transaction('keys').objectStore('keys').get(1);
      const {{key}} = await new Promise((resolve) => request.onsuccess = () => resolve(request.result));
      return [key.extractable, key.usages.join(), JSON.stringify(key.algorithm), await encrypted(key)];
    }})()"""
    storage = tmp_path / "storage"
    with RecordingServer() as server:
        page_url = server.page("/", "<!doctype html><title>c</title>")
        with mitto.Session(_storage=storage) as session, _open_page(session, page_url) as page:
            stored = page.evaluate(store, timeout=TIMEOUT_SECONDS)
        with mitto.Session(_storage=storage) as session, _open_page(session, page_url) as page:
            assert page.evaluate(read, timeout=TIMEOUT_SECONDS) == [
                False,
                "encrypt",
                '{"name":"AES-GCM","length":256}',
                stored,
            ]
