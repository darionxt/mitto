"""Tests of IndexedDB in a Page that a Session opened, on a local server.

It needs an origin that is not opaque, and so a Page that a Session opened on 127.0.0.1, with a native library and the
Page program beside it. The expected values of tests/indexed_db_cases.js are what Chrome 157 gave for the same script
on the same kind of page, headless on macOS (157.0.8103.51), which tests/data/indexed_db_cases.json keeps, and so are
those of tests/indexed_db_blob_cases.js (157.0.8103.79), which gave the same in a page and in a dedicated worker.
"""

import contextlib
import http.server
import json
import sqlite3
import subprocess
import sys
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_BLANK = b"<!doctype html><title>i</title><body>"
_TESTS = Path(__file__).parent
_SAVED_STORAGE_CLIENT = _TESTS / "saved_storage_client.py"
# The entries of a storage key with a value of each kind, as the Runtime before clones of a CryptoKey wrote them.
_STORED_ENTRIES = json.loads((_TESTS / "data" / "indexed_db_stored_entries.json").read_text())["entries"]
# The blob cases, whose value is a promise, and a worker that posts what they settle with.
_BLOB_CASES = (_TESTS / "indexed_db_blob_cases.js").read_text(encoding="utf-8").strip().removesuffix(";")
_BLOB_WORKER_PATH = "/blob-cases.js"
_BLOB_WORKER = f"{_BLOB_CASES}.then(postMessage);".encode()

# Writes a database of two versions, with a store, an index and a key generator, and gives what IndexedDB's part of
# navigator.storage.estimate() says.
_WRITE = """
new Promise((resolve, reject) => {
  const r = indexedDB.open('kept', 2);
  r.onupgradeneeded = () => {
    const s = r.result.createObjectStore('s', {autoIncrement: true});
    s.createIndex('by_name', 'name');
  };
  r.onsuccess = () => {
    const tx = r.result.transaction('s', 'readwrite');
    const s = tx.objectStore('s');
    s.put({name: 'é and 日本', bytes: new Uint8Array([1, 2, 3]),
      file: new File(['of é'], 'kept.txt', {type: 'a/b', lastModified: 9})});
    for (let i = 0; i < 100; ++i) s.put({name: `n${i}`, i});
    tx.oncomplete = async () => {
      r.result.close();
      resolve((await navigator.storage.estimate()).usageDetails.indexedDB);
    };
    tx.onabort = () => reject(tx.error);
  };
  r.onerror = () => reject(r.error);
})
"""
# What a later Session reads of it: what estimate() says before any open, then the database.
_READ = """
(async () => {
  const usage = (await navigator.storage.estimate()).usageDetails.indexedDB;
  const databases = await indexedDB.databases();
  const db = await new Promise((resolve, reject) => {
    const r = indexedDB.open('kept');
    r.onsuccess = () => resolve(r.result);
    r.onerror = () => reject(r.error);
  });
  const read = await new Promise((resolve) => {
    const s = db.transaction('s').objectStore('s');
    const first = s.index('by_name').get('é and 日本');
    const count = s.count();
    const last = s.get(101);
    last.onsuccess = () => resolve([count.result, first.result.name, [...first.result.bytes], first.result.file,
      last.result.i]);
  });
  const file = read[3];
  read[3] = [file.name, file.type, file.lastModified, file.size, await file.text()];
  // The key generator goes on from where it was.
  const next = await new Promise((resolve) => {
    const put = db.transaction('s', 'readwrite').objectStore('s').put({name: 'next'});
    put.onsuccess = () => resolve(put.result);
  });
  return [usage, databases, db.version, [...db.objectStoreNames], ...read, next];
})()
"""


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server_origin() -> Iterator[str]:
    """The origin of a local server on 127.0.0.1 with a blank page at every path, but for the blob cases' worker."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            is_worker = self.path == _BLOB_WORKER_PATH
            body = _BLOB_WORKER if is_worker else _BLANK
            self.send_response(200)
            self.send_header("Content-Type", "text/javascript; charset=utf-8" if is_worker else "text/html")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    yield f"http://127.0.0.1:{server.server_port}"
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_indexed_db_stores_reads_and_fails_as_chrome_s(server_origin: str) -> None:
    script = (_TESTS / "indexed_db_cases.js").read_text(encoding="utf-8")
    expected = json.loads((_TESTS / "data" / "indexed_db_cases.json").read_text(encoding="utf-8"))

    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        outcome = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    assert outcome == expected


# A put whose key passes Blink's 127 MiB between a put before it and one after it in the same task, under a listener of
# the transaction's that cancels its error, and what Chrome for Testing 157 (157.0.8103.79) gave for it, headless on
# macOS: IDBTransaction::Put() fails it at once, so its error event fires inside put(), a request.onerror set after put()
# hears nothing, and the transaction is no longer active after it. The commit aborts, as Chrome's browser counts no
# error that it sent.
_TOO_LARGE_PUT = """
(async () => {
  const log = [];
  const db = await new Promise((resolve, reject) => {
    const o = indexedDB.open('too-large', 1);
    o.onupgradeneeded = () => o.result.createObjectStore('s');
    o.onsuccess = () => resolve(o.result);
    o.onerror = () => reject(o.error);
  });
  const tx = db.transaction('s', 'readwrite');
  tx.addEventListener('error', (e) => {
    log.push(`tx error ${e.target.error.name} ${e.target.readyState}`);
    e.preventDefault();
  });
  const s = tx.objectStore('s');
  const before = s.put(1, 'before');
  before.onsuccess = () => log.push('before success');
  before.onerror = () => log.push(`before error ${before.error.name}`);
  const big = s.put(2, 'x'.repeat(66 * 1024 * 1024));
  log.push(`after put: readyState ${big.readyState}, error ${big.readyState === 'done' ? `${big.error.name} ${big.error.message}` : '-'}`);
  big.onerror = () => log.push('request onerror');
  big.onsuccess = () => log.push('request onsuccess');
  try {
    const after = s.put(3, 'after');
    log.push('put after: asked');
    after.onsuccess = () => log.push('after success');
    after.onerror = () => log.push(`after error ${after.error.name}`);
  } catch (e) {
    log.push(`put after: ${e.name}`);
  }
  await new Promise((done) => {
    tx.oncomplete = () => { log.push('complete'); done(); };
    tx.onabort = () => { log.push(`abort ${tx.error && tx.error.name}`); done(); };
  });
  const keys = db.transaction('s').objectStore('s').getAllKeys();
  await new Promise((done) => { keys.onsuccess = done; });
  log.push(`kept ${JSON.stringify(keys.result)}`);
  return log;
})()
"""
_TOO_LARGE_PUT_AS_CHROME = [
    "tx error UnknownError done",
    "after put: readyState done, error UnknownError The serialized keys and/or value are too large"
    " (size=138412067 bytes, max=133169152 bytes).",
    "put after: TransactionInactiveError",
    "before success",
    "abort UnknownError",
    "kept []",
]


@pytest.mark.usefixtures("page_program")
def test_a_put_too_large_by_its_key_fails_inside_put_as_chrome_s(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(_TOO_LARGE_PUT, timeout=_TIMEOUT_SECONDS) == _TOO_LARGE_PUT_AS_CHROME


# The same put in an upgradeneeded listener, whose dispatch made the transaction active and ends after the put's error has
# made it inactive, and what the same Chrome gave for it, headless on macOS.
_TOO_LARGE_PUT_IN_UPGRADE = """
new Promise((done) => {
  const log = [];
  const o = indexedDB.open('too-large-upgrade', 1);
  o.onupgradeneeded = () => {
    const tx = o.transaction;
    tx.addEventListener('error', (e) => {
      log.push(`tx error ${e.target.error.name} ${e.target.readyState}`);
      e.preventDefault();
    });
    tx.oncomplete = () => log.push('complete');
    tx.onabort = () => log.push(`abort ${tx.error && tx.error.name}`);
    const s = o.result.createObjectStore('s');
    s.put(1, 'before').onsuccess = () => log.push('before success');
    const big = s.put(2, 'x'.repeat(66 * 1024 * 1024));
    log.push(`after put: readyState ${big.readyState}`);
    try {
      s.put(3, 'after');
      log.push('put after: asked');
    } catch (e) {
      log.push(`put after: ${e.name}`);
    }
  };
  o.onsuccess = () => { log.push('open success'); done(log); };
  o.onerror = () => { log.push(`open error ${o.error.name}`); done(log); };
})
"""
_TOO_LARGE_PUT_IN_UPGRADE_AS_CHROME = [
    "tx error UnknownError done",
    "after put: readyState done",
    "put after: TransactionInactiveError",
    "before success",
    "abort UnknownError",
    "open error AbortError",
]


@pytest.mark.usefixtures("page_program")
def test_a_put_too_large_by_its_key_fails_inside_an_upgrade_as_chrome_s(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        outcome = page.evaluate(_TOO_LARGE_PUT_IN_UPGRADE, timeout=_TIMEOUT_SECONDS)

    assert outcome == _TOO_LARGE_PUT_IN_UPGRADE_AS_CHROME


@pytest.mark.parametrize(
    "script",
    [
        pytest.param(_BLOB_CASES, id="page"),
        pytest.param(
            f"new Promise((resolve, reject) => {{ const worker = new Worker('{_BLOB_WORKER_PATH}');"
            " worker.onmessage = (e) => resolve(e.data); worker.onerror = (e) => reject(e.message); })",
            id="worker",
        ),
    ],
)
@pytest.mark.usefixtures("page_program")
def test_indexed_db_keeps_blobs_as_chrome_s(server_origin: str, script: str) -> None:
    expected = json.loads((_TESTS / "data" / "indexed_db_blob_cases.json").read_text(encoding="utf-8"))

    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        outcome = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    assert outcome == expected


@pytest.mark.usefixtures("page_program")
def test_the_pages_of_a_session_share_its_databases(server_origin: str) -> None:
    with mitto.Session() as session:
        with session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as writer:  # pyright: ignore[reportPrivateUsage]
            writer.evaluate(
                "new Promise((resolve, reject) => {"
                " const r = indexedDB.open('shared', 3);"
                " r.onupgradeneeded = () => { const s = r.result.createObjectStore('s'); s.put({kept: true}, 'k');"
                " s.put(new File(['of another'], 'f', {type: 'a/b', lastModified: 1}), 'f'); };"
                " r.onsuccess = () => { r.result.close(); resolve(); }; r.onerror = () => reject(r.error); })",
                timeout=_TIMEOUT_SECONDS,
            )
        with session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as reader:  # pyright: ignore[reportPrivateUsage]
            outcome = reader.evaluate(
                "new Promise((resolve, reject) => {"
                " const r = indexedDB.open('shared');"
                " r.onsuccess = () => { const s = r.result.transaction('s').objectStore('s');"
                " const g = s.get('k'); const f = s.get('f');"
                " f.onsuccess = async () => resolve([r.result.version, g.result, f.result.name, f.result.type,"
                " f.result.lastModified, await f.result.text()]); };"
                " r.onerror = () => reject(r.error); })",
                timeout=_TIMEOUT_SECONDS,
            )

    assert outcome == [3, {"kept": True}, "f", "a/b", 1, "of another"]


@pytest.mark.usefixtures("page_program")
def test_an_upgrade_in_one_page_asks_another_page_s_connection_to_close(server_origin: str) -> None:
    with (
        mitto.Session() as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as holder,  # pyright: ignore[reportPrivateUsage]
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as upgrader,  # pyright: ignore[reportPrivateUsage]
    ):
        holder.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('v', 1);"
            " r.onsuccess = () => { window.heard = [];"
            " r.result.onversionchange = (e) => { window.heard.push([e.oldVersion, e.newVersion]);"
            " r.result.close(); }; resolve(); }; })",
            timeout=_TIMEOUT_SECONDS,
        )
        upgraded = upgrader.evaluate(
            "new Promise((resolve) => { const log = []; const r = indexedDB.open('v', 2);"
            " r.onblocked = () => log.push('blocked'); r.onupgradeneeded = (e) => log.push(['upgrade', e.oldVersion]);"
            " r.onsuccess = () => { log.push(['success', r.result.version]); resolve(log); }; })",
            timeout=_TIMEOUT_SECONDS,
        )
        heard = holder.evaluate("window.heard", timeout=_TIMEOUT_SECONDS)

    assert upgraded == [["upgrade", 1], ["success", 2]]
    assert heard == [[1, 2]]


@pytest.mark.usefixtures("page_program")
def test_a_version_change_right_after_an_open_reaches_its_new_connection(server_origin: str) -> None:
    # The open's success and the upgrade's versionchange both come while the script is busy: the connection hears
    # the versionchange after its success, closes, and the upgrade goes on.
    script = """(async () => {
        await new Promise((resolve) => {
            const open = indexedDB.open('v', 1);
            open.onsuccess = () => { open.result.close(); resolve(); };
        });
        const first = indexedDB.open('v');
        first.onsuccess = () => { first.result.onversionchange = () => first.result.close(); };
        const second = indexedDB.open('v', 2);
        const outcome = new Promise((resolve) => {
            second.onsuccess = () => resolve('upgraded');
            setTimeout(() => resolve('blocked'), 3000);
        });
        for (const end = Date.now() + 500; Date.now() < end;) {}
        return outcome;
    })()"""

    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == "upgraded"


@pytest.mark.usefixtures("page_program")
def test_another_session_has_databases_of_its_own(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        page.evaluate(
            "new Promise((resolve) => { indexedDB.open('mine').onsuccess = (e) => { e.target.result.close();"
            " resolve(); }; })",
            timeout=_TIMEOUT_SECONDS,
        )
        assert page.evaluate("indexedDB.databases()", timeout=_TIMEOUT_SECONDS) == [{"name": "mine", "version": 1}]
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate("indexedDB.databases()", timeout=_TIMEOUT_SECONDS) == []


@pytest.mark.usefixtures("page_program")
def test_a_document_of_an_opaque_origin_may_not_reach_indexed_db(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page("about:blank", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        outcome = page.evaluate(
            "(async () => { const r = [String(indexedDB)];"
            " for (const f of [() => indexedDB.open('x'), () => indexedDB.deleteDatabase('x')]) {"
            " try { f(); } catch (e) { r.push(`${e.name}: ${e.message}`); } }"
            " try { await indexedDB.databases(); } catch (e) { r.push(`${e.name}: ${e.message}`); }"
            " return r; })()",
            timeout=_TIMEOUT_SECONDS,
        )

    assert outcome == [
        "[object IDBFactory]",
        "SecurityError: Failed to execute 'open' on 'IDBFactory': access to the Indexed Database API is denied in this"
        " context.",
        "SecurityError: Failed to execute 'deleteDatabase' on 'IDBFactory': access to the Indexed Database API is"
        " denied in this context.",
        "SecurityError: Failed to execute 'databases' on 'IDBFactory': Access to the IndexedDB API is denied in this"
        " context.",
    ]


@pytest.mark.usefixtures("page_program")
def test_a_navigation_closes_the_old_document_s_connections(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        # The old document keeps its connection open, with a transaction, as it navigates.
        page.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('nav', 1);"
            " r.onupgradeneeded = () => r.result.createObjectStore('s');"
            " r.onsuccess = () => { r.result.transaction('s', 'readwrite').objectStore('s').put(1, 'k');"
            " location.href = '/next'; resolve(); }; })",
            timeout=_TIMEOUT_SECONDS,
        )
        page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
        outcome = page.evaluate(
            "new Promise((resolve) => { const log = [location.pathname]; const r = indexedDB.open('nav', 2);"
            " r.onblocked = () => log.push('blocked'); r.onupgradeneeded = (e) => log.push(['upgrade', e.oldVersion]);"
            " r.onsuccess = () => { log.push(['success', r.result.version]); resolve(log); }; })",
            timeout=_TIMEOUT_SECONDS,
        )

    assert outcome == ["/next", ["upgrade", 1], ["success", 2]]


@pytest.mark.usefixtures("page_program")
def test_a_call_too_large_for_a_frame_fails_with_blink_s_error(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        # Values travel whole in a frame of 16 MiB: past that, a call fails as one past Mojo's limit does in Chrome.
        outcome = page.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('large', 1);"
            " r.onupgradeneeded = () => r.result.createObjectStore('s');"
            " r.onsuccess = () => { const out = []; const tx = r.result.transaction('s', 'readwrite');"
            " const s = tx.objectStore('s');"
            " const put = s.put(new Uint8Array(17 << 20), 1);"
            " put.onerror = (e) => { e.preventDefault(); out.push([put.error.name, put.error.message.split(' (')[0]]); };"
            " const count = s.count(new Uint8Array(9 << 20));"
            " count.onerror = (e) => { e.preventDefault(); out.push(count.error.name); };"
            " tx.oncomplete = tx.onabort = () => resolve(out); }; })",
            timeout=_TIMEOUT_SECONDS,
        )

    assert outcome == [
        ["UnknownError", "The serialized keys and/or value are too large"],
        "UnknownError",
    ]


@pytest.mark.usefixtures("page_program")
def test_a_name_too_large_for_a_frame_aborts_its_transaction(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        # A store's name of 18 MiB in UTF-16 fits no frame, so the upgrade's transaction aborts and the Page goes on.
        outcome = page.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('named', 1);"
            " r.onupgradeneeded = () => r.result.createObjectStore('x'.repeat(9 << 20));"
            " r.onsuccess = () => resolve('success'); r.onerror = () => resolve(r.error.name); })",
            timeout=_TIMEOUT_SECONDS,
        )
        databases = page.evaluate("indexedDB.databases()", timeout=_TIMEOUT_SECONDS)

    assert outcome == "AbortError"
    assert databases == []


@pytest.mark.usefixtures("page_program")
def test_an_open_whose_database_is_too_large_for_a_frame_fails(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        # Two stores' names of 10 MiB each in UTF-16 fit a frame one at a time, but the database's metadata does not.
        outcome = page.evaluate(
            "(async () => { const log = [];"
            " const open = (version) => new Promise((resolve) => {"
            " const r = version ? indexedDB.open('meta', version) : indexedDB.open('meta');"
            " r.onupgradeneeded = () => { const db = r.result; if (db.objectStoreNames.length) { return; }"
            " db.onclose = () => { log.push('close'); resolve(); };"
            " db.createObjectStore('a'.repeat(5 << 20)); db.createObjectStore('b'.repeat(5 << 20));"
            " r.transaction.oncomplete = () => log.push('complete'); };"
            " r.onsuccess = () => { log.push('success'); r.result.close(); resolve(); };"
            " r.onerror = () => { log.push(`${r.error.name}: ${r.error.message}`); if (version !== 1) { resolve(); } }; });"
            " await open(1); await open(undefined); await open(2);"
            " log.push(await indexedDB.databases()); return log; })()",
            timeout=_TIMEOUT_SECONDS,
        )

    too_large = "UnknownError: The result is too large."
    assert outcome == ["complete", too_large, "close", too_large, too_large, [{"name": "meta", "version": 1}]]


@pytest.mark.usefixtures("page_program")
def test_a_storage_directory_brings_databases_back_in_another_process(server_origin: str, tmp_path: Path) -> None:
    storage = tmp_path / "storage"
    with (
        mitto.Session(_storage=storage) as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        usage = page.evaluate(_WRITE, timeout=_TIMEOUT_SECONDS)

    assert (storage / "IndexedDB").is_file()
    completed = subprocess.run(
        [sys.executable, str(_SAVED_STORAGE_CLIENT), str(storage), f"{server_origin}/", _READ],
        capture_output=True,
        text=True,
        timeout=_TIMEOUT_SECONDS * 2,
        check=True,
    )
    printed = json.loads(completed.stdout)

    assert usage > 0
    assert printed["result"] == [
        usage,
        [{"name": "kept", "version": 2}],
        2,
        ["s"],
        101,
        "é and 日本",
        [1, 2, 3],
        ["kept.txt", "a/b", 9, 5, "of é"],
        99,
        102,
    ]


@pytest.mark.usefixtures("page_program")
def test_the_blobs_of_a_record_that_goes_go_with_it(server_origin: str) -> None:
    script = """(async () => {
        const open = (version, upgrade) => new Promise((resolve) => {
            const r = indexedDB.open('blobs', version);
            r.onupgradeneeded = () => upgrade(r.result);
            r.onsuccess = () => resolve(r.result);
        });
        const usage = async () => ((await navigator.storage.estimate()).usageDetails.indexedDB ?? 0) >> 20;
        let db = await open(1, (d) => { d.createObjectStore('s'); d.createObjectStore('other'); });
        const write = (f) => new Promise((resolve) => {
            const tx = db.transaction('s', 'readwrite');
            f(tx.objectStore('s'));
            tx.oncomplete = async () => resolve(await usage());
        });
        const put = (key) => write((s) => s.put({blob: new Blob([new Uint8Array(1 << 20)])}, key));
        const seen = [await put(1), await put(1), await write((s) => s.put('none', 1)), await put(1),
            await write((s) => s.delete(1)), await put(1), await put(2),
            await write((s) => s.delete(IDBKeyRange.upperBound(1))), await write((s) => s.clear()), await put(3)];
        db.close();
        db = await open(2, (d) => d.deleteObjectStore('s'));
        seen.push(await usage());
        db.close();
        db = await open(3, (d) => d.createObjectStore('s'));
        seen.push(await put(1));
        db.close();
        await new Promise((resolve) => { indexedDB.deleteDatabase('blobs').onsuccess = resolve; });
        seen.push(await usage());
        return seen;
    })()"""

    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == [1, 1, 0, 1, 0, 1, 2, 1, 0, 1, 0, 1, 0]


@pytest.mark.usefixtures("page_program")
def test_a_commit_just_before_close_is_kept(server_origin: str, tmp_path: Path) -> None:
    storage = tmp_path / "storage"
    with (
        mitto.Session(_storage=storage) as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        # The Session closes as soon as the transaction completes, with its connection still open.
        page.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('late', 1);"
            " r.onupgradeneeded = () => r.result.createObjectStore('s');"
            " r.onsuccess = () => { const tx = r.result.transaction('s', 'readwrite');"
            " for (let i = 0; i < 1000; ++i) tx.objectStore('s').put('v'.repeat(i), i);"
            " tx.oncomplete = () => resolve(); }; })",
            timeout=_TIMEOUT_SECONDS,
        )
    with (
        mitto.Session(_storage=storage) as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcome = page.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('late');"
            " r.onsuccess = () => { const s = r.result.transaction('s').objectStore('s');"
            " const count = s.count(); const last = s.get(999);"
            " last.onsuccess = () => resolve([count.result, last.result.length]); }; })",
            timeout=_TIMEOUT_SECONDS,
        )

    assert outcome == [1000, 999]


# Forty requests behind a createIndex() that two equal values fail, so that the upgrade aborts. The first to hear of it
# creates so many elements that the collector runs before the others do.
_ABORTED_REQUESTS = """
new Promise((resolve) => {
  const heard = [];
  const open = indexedDB.open('aborted-requests', 1);
  open.onupgradeneeded = () => {
    const store = open.result.createObjectStore('s', {autoIncrement: true});
    store.put({k: 1});
    store.put({k: 1});
    store.createIndex('i', 'k', {unique: true});
    for (let n = 0; n < 40; ++n) {
      store.get(n).onerror = (event) => {
        heard.push(event.target.error.name);
        if (heard.length === 1) {
          globalThis.kept = [];
          for (let i = 0; i < 300000; ++i) kept.push(document.createElement('b'));
        }
      };
    }
  };
  open.onerror = () => resolve([heard, open.error.name]);
})
"""


@pytest.mark.usefixtures("page_program")
def test_every_request_of_an_aborted_upgrade_hears_of_it_while_the_collector_runs(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        outcome = page.evaluate(_ABORTED_REQUESTS, timeout=_TIMEOUT_SECONDS)

    assert outcome == [["AbortError"] * 40, "AbortError"]


@pytest.mark.usefixtures("page_program")
def test_an_aborted_transaction_leaves_nothing_in_the_storage_directory(server_origin: str, tmp_path: Path) -> None:
    storage = tmp_path / "storage"
    with (
        mitto.Session(_storage=storage) as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        page.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('aborted', 1);"
            " r.onupgradeneeded = () => r.result.createObjectStore('s').put('kept', 1);"
            " r.onsuccess = () => { const tx = r.result.transaction('s', 'readwrite');"
            " tx.objectStore('s').put('gone', 2); tx.objectStore('s').delete(1); tx.abort();"
            " tx.onabort = () => resolve(); }; })",
            timeout=_TIMEOUT_SECONDS,
        )
    with (
        mitto.Session(_storage=storage) as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcome = page.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('aborted');"
            " r.onsuccess = () => { const all = r.result.transaction('s').objectStore('s').getAll();"
            " all.onsuccess = () => resolve(all.result); }; })",
            timeout=_TIMEOUT_SECONDS,
        )

    assert outcome == ["kept"]


# A value of each kind that a store could keep before a CryptoKey, with a store that keeps each under its name, and what
# one is, as text.
_KINDS = """
  const files = new DataTransfer();
  files.items.add(new File(['in a list'], 'l.txt', {lastModified: 7}));
  const kinds = {
    'primitives': [1, -0, 1.5, 2n ** 70n, 'é', '日本', true, null, undefined],
    'objects': {date: new Date(5), pattern: /a/gi, boxed: [Object(1), Object('s'), Object(false)], hole: [1, , 2]},
    'collections': [new Map([['a', new Set([1, 'b'])]]), new Set([new Map()])],
    'bytes': [Uint8Array.of(1, 2, 3), Uint16Array.of(4, 5).buffer, new DataView(Uint8Array.of(6, 7, 8).buffer, 1)],
    'error': new RangeError('r'),
    'Blob': new Blob(['of é'], {type: 'a/b'}),
    'File': new File(['f'], 'f.txt', {type: 'c/d', lastModified: 9}),
    'FileList': files.files,
    'DOMRect': [new DOMRect(1, 2, 3, 4), new DOMRectReadOnly(5, 6, 7, 8)],
    'DOMPoint': [new DOMPoint(1, 2, 3, 4), new DOMPointReadOnly(5, 6, 7, 8)],
    'DOMQuad': new DOMQuad({x: 1}, {y: 2}, {z: 3}, {w: 4}),
    'DOMMatrix': [new DOMMatrix([1, 2, 3, 4, 5, 6]), new DOMMatrixReadOnly([1, 2, 3, 4, 5, 6]),
      new DOMMatrix([...Array(16).keys()]), new DOMMatrixReadOnly([...Array(16).keys()])],
    'DOMException': [new DOMException('m', 'AbortError'), new QuotaExceededError('q', {quota: 2, requested: 3})],
  };
  const open = () => new Promise((resolve, reject) => {
    const request = indexedDB.open('kinds', 1);
    request.onupgradeneeded = () => request.result.createObjectStore('kinds');
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
  const text = async (value) => {
    if (typeof value !== 'object' || value === null) return Object.is(value, -0) ? '-0' : `${typeof value} ${value}`;
    const name = value.constructor.name;
    if ([Number, String, Boolean].some((boxed) => value instanceof boxed)) return `${name} ${value}`;
    const all = async (values) => `${name} [${(await Promise.all([...values].map(text))).join()}]`;
    if (value instanceof Blob) return [name, value.name, value.type, value.lastModified, await value.text()].join();
    if (value instanceof ArrayBuffer) return `${name} ${new Uint8Array(value)}`;
    if (value instanceof DataView) return `${name} ${value.byteOffset} ${await text(value.buffer)}`;
    if (value instanceof Error) return [name, value.name, value.message, value.code, value.quota, value.requested].join();
    if (value instanceof RegExp || value instanceof Date) return `${name} ${Number(value)} ${value.source} ${value.flags}`;
    if (value.toJSON) return `${name} ${JSON.stringify(value)}`;
    return value[Symbol.iterator] ? all(value) : `${name} ${Object.keys(value)} ${await all(Object.values(value))}`;
  };
"""
_READ_KINDS = f"""
(async () => {{{_KINDS}
  const store = (await open()).transaction('kinds').objectStore('kinds');
  const requests = Object.keys(kinds).map((name) => [name, store.get(name)]);
  await new Promise((resolve) => store.transaction.oncomplete = resolve);
  return Promise.all(requests.map(async ([name, request]) => [name, await text(request.result), await text(kinds[name])]));
}})()
"""


@pytest.mark.usefixtures("page_program")
def test_values_that_an_earlier_build_stored_still_read(server_origin: str, tmp_path: Path) -> None:
    storage = tmp_path / "storage"
    with (
        mitto.Session(_storage=storage) as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        # A database of this origin, whose storage key the earlier build's entries take.
        page.evaluate(
            "new Promise((resolve) => { const r = indexedDB.open('first', 1); r.onsuccess = () => resolve(); })",
            timeout=_TIMEOUT_SECONDS,
        )
    with contextlib.closing(sqlite3.connect(storage / "IndexedDB")) as database, database:
        [(storage_key,)] = database.execute("SELECT DISTINCT storage_key FROM entries").fetchall()
        database.execute("DELETE FROM entries")
        database.executemany(
            "INSERT INTO entries(storage_key, key, value) VALUES(?, ?, ?)",
            [(storage_key, bytes.fromhex(key), bytes.fromhex(value)) for key, value in _STORED_ENTRIES],
        )
    with (
        mitto.Session(_storage=storage) as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcome = page.evaluate(_READ_KINDS, timeout=_TIMEOUT_SECONDS)

    assert len(outcome) == 13
    for name, read, expected in outcome:
        assert read == expected, name
