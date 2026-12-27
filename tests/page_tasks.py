"""Scripts that hold a Page's main thread while a test goes on."""

import time
from typing import Any

_TIMEOUT = 30


def start_task(page: Any, script: str) -> None:
    """Have `script` run in a task of the page's own, and return once it runs.

    What the test sends next comes while the script holds the main thread. A test that does not wait for the script may be
    first: a key goes before a timer, and so does a frame in a page that has had none for 100 ms.
    """
    begun = f"task {len(page.console_messages)} runs"
    page.evaluate(f'setTimeout(() => {{ console.log("{begun}"); {script} }}, 0); 0', timeout=_TIMEOUT)
    end = time.monotonic() + _TIMEOUT
    while all(message.text != begun for message in page.console_messages):
        assert time.monotonic() < end, "the script never ran"
        time.sleep(0.001)
