"""Which tests of M9 and M10 the list of differences gives one line, and that line.

Their parts hold thousands of subtests that need style and layout, or what M10 brings, and a line for each would make
the list too big to read in a diff or to merge. So a test that a Page passes nothing of, or that differs from Chrome in
more than MOST_LISTED subtests, has one line: both sides' counts, how many subtests differ, and a digest of which. A
test whose differences have several owners keeps a line for each, since a line has one owner, and so do one that ran
another number of subtests in each recording of Chrome, and M8's tests, whose list was this size before M9's.
"""

import hashlib
import json
from collections import Counter
from collections.abc import Iterable, Sequence

from tools.wpt.differences import Difference, differing_subtests
from tools.wpt.owners import owner_of
from tools.wpt.parts import milestone_of
from tools.wpt.results import PASS, ChromeResult, RunResult

__all__ = ["MOST_LISTED", "shortened"]

MOST_LISTED = 20
"""How many subtests may differ in a test that a Page passes something of, for the list to give each a line."""

_DIGITS = 16


def shortened(chrome: Sequence[ChromeResult], result: RunResult, found: Iterable[Difference]) -> Difference | None:
    """Give the one line that stands for a test's differences in the list, or None where each has a line of its own.

    Args:
        chrome: Chrome's results for the test.
        result: What a Page gave for it.
        found: Each difference of the test, with its owner.
    """
    found = list(found)
    # One that ran out of time or ended has one line as it is.
    if len(found) < 2 or not result.reported or milestone_of(result.test) in (None, "M8"):
        return None
    if len({owner_of(difference) for difference in found}) > 1:
        return None
    # A Page may run as many as either recording of Chrome did, so its count could vary while nothing differs.
    if len({recorded.subtests for recorded in chrome}) > 1:
        return None
    varying = _varying(chrome)
    passing = sum(1 for subtest in result.subtests if subtest.status == PASS and subtest.name not in varying)
    differing = differing_subtests(chrome, found)
    if passing and differing <= MOST_LISTED:
        return None
    recorded = chrome[0]
    return Difference(
        result.test,
        None,
        _counts(recorded.harness, recorded.subtests - len(recorded.not_passing), recorded.subtests),
        _counts(result.harness, passing, len(result.subtests)),
        owner=found[0].owner,
        differing=differing,
        digest=_digest(found),
    )


def _varying(chrome: Sequence[ChromeResult]) -> set[str]:
    """The subtests that passed in one recording of Chrome and not in the other. A Page may do either, so they count as
    not passing, or its line would vary while nothing differs."""
    recordings = Counter(name for recorded in chrome for name in recorded.not_passing_by_name())
    return {name for name, count in recordings.items() if count < len(chrome)}


def _counts(harness: str, passing: int, subtests: int) -> str:
    return f"{harness}, {passing} of {subtests} subtests pass"


def _digest(found: Iterable[Difference]) -> str:
    """Digest which subtests differ, and how: the name of each with both outcomes, and in the same way the harness
    status and the number of subtests where those differ. Messages are left out, since one can hold a number or an
    address that varies."""
    entries = sorted(
        [difference.subtest or "", difference.subtest is None, _status(difference.chrome), _status(difference.mitto)]
        for difference in found
    )
    return hashlib.sha256(json.dumps(entries).encode()).hexdigest()[:_DIGITS]


def _status(outcome: str | None) -> str:
    """An outcome without its message: "FAIL" of "FAIL: assert_true: expected true"."""
    return "" if outcome is None else outcome.split(":", 1)[0]
