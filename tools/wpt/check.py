"""A run of web-platform-tests in Pages, held to Chrome's results and the list of differences."""

import time
from collections import defaultdict
from collections.abc import Callable, Collection, Iterable, Mapping, Sequence
from dataclasses import dataclass

from tools.wpt.differences import Difference, Mismatches, differences_of, flaky, flaky_tests, mismatches
from tools.wpt.owners import keep_owners
from tools.wpt.pages import run_in_pages
from tools.wpt.results import TIMEOUT, ChromeResult, RunResult
from tools.wpt.server import WptServer
from tools.wpt.shortening import shortened
from tools.wpt.tests import ListedTest

__all__ = [
    "SHORT_SECONDS",
    "Check",
    "Update",
    "check",
    "expected_timeouts",
    "list_differences",
    "run_tests",
    "update_list",
]

SHORT_SECONDS = 3.0
"""How long a run gives a test that runs out of time in a Page as the list has it, rather than its full timeout. One that
now finishes within it shows as a difference. One that would finish later stays as it was until the list is written
again, which gives every test its full timeout."""

_MORE_SECONDS_AGAIN = 5.0
"""How many seconds more than its full timeout a test has when it runs again. A single request can take a second on a
busy machine, and a test that itself waits for most of its timeout has no second to spare."""

_PROGRESS_EVERY = 500

_RUNS_OF_A_CHANGE = 3
"""How many runs a test that disagrees with the list has at most, for two of them to agree on its new lines."""

type Runner = Callable[[Sequence[tuple[str, float]], int], Iterable[RunResult]]
"""What runs tests, each with how many seconds it has, so many at once, and gives each result: Pages, by default."""


_WAITING_AT_ONCE = 2
"""How many times as many tests run at once when each has SHORT_SECONDS, which nearly all of them wait out. With one job
they still run one at a time, since that is how to tell a slow test from a busy machine."""


def _in_pages(plan: Sequence[tuple[str, float]], jobs: int) -> Iterable[RunResult]:
    waiting = _WAITING_AT_ONCE * jobs if jobs > 1 else 1
    with WptServer() as server:
        yield from run_in_pages(server, [item for item in plan if item[1] > SHORT_SECONDS], jobs)
        yield from run_in_pages(server, [item for item in plan if item[1] <= SHORT_SECONDS], waiting)


def expected_timeouts(chrome: Mapping[str, Sequence[ChromeResult]], listed: Iterable[Difference]) -> set[str]:
    """The tests that run out of time in a Page as the list has it: those that the list says run out of time, and those
    that run out of time in Chrome and have no line in the list."""
    listed = list(listed)
    timeouts = {d.test for d in listed if d.subtest is None and d.mitto == TIMEOUT}
    differing = {d.test for d in listed}
    return timeouts | {
        test
        for test, results in chrome.items()
        if test not in differing and results and all(result.harness == TIMEOUT for result in results)
    }


def run_tests(
    tests: Iterable[ListedTest],
    jobs: int,
    *,
    short: Collection[str] = (),
    more_seconds: float = 0.0,
    runner: Runner = _in_pages,
) -> list[RunResult]:
    """Run tests, `jobs` at once, each with its full timeout and `more_seconds`, or SHORT_SECONDS for one in `short`,
    and return the results in the order of the tests. It prints how far it has got."""
    plan = [(test.test, SHORT_SECONDS if test.test in short else test.timeout + more_seconds) for test in tests]
    # The longest first, so that the run does not end waiting for one.
    plan.sort(key=lambda item: -item[1])
    results: list[RunResult] = []
    started = time.monotonic()
    for result in runner(plan, jobs):
        results.append(result)
        if len(results) % _PROGRESS_EVERY == 0:
            print(f"{len(results)} of {len(plan)} tests, {time.monotonic() - started:.0f} seconds", flush=True)
    print(f"Ran {len(results)} tests in {time.monotonic() - started:.0f} seconds.", flush=True)
    return sorted(results, key=lambda result: result.test)


def _by_test(differences: Iterable[Difference]) -> Mapping[str, Sequence[Difference]]:
    by_test: defaultdict[str, list[Difference]] = defaultdict(list)
    for difference in differences:
        by_test[difference.test].append(difference)
    return by_test


def _hold_to_the_list(
    results: Mapping[str, RunResult], chrome: Mapping[str, Sequence[ChromeResult]], listed: Sequence[Difference]
) -> tuple[list[Difference], Mismatches]:
    """Compare results with Chrome's and with the list. Return the differences as the list would hold them, with one
    line for a test that it shortens, and how they differ from it. A test that the list has line by line is compared
    so, however many of its subtests differ now, since that says best what changed."""
    in_list = _by_test(listed)
    lines: list[Difference] = []
    one_by_one: dict[str, list[Difference]] = {}
    for test, result in results.items():
        recorded = chrome.get(test)
        if recorded is None:
            continue
        found = one_by_one[test] = differences_of(recorded, result)
        line_by_line = test in in_list and all(line.digest is None for line in in_list[test])
        line = None if line_by_line else shortened(recorded, result, found)
        lines += found if line is None else [line]
    return lines, mismatches(lines, listed, results, one_by_one)


@dataclass(frozen=True, slots=True)
class Check:
    """What a run found against the list.

    Attributes:
        results: Each test's result, the second one's for a test that agreed with the list only when run again.
        found: The differences from Chrome, as the list would hold them.
        changes: How they differ from the list.
        unrecorded: The tests that Chrome has no result for.
        agreed_again: The tests that agreed with the list only when run again.
        first_tries: How the first results of those differ from the list.
        finished: A sentence for each test that should have run out of time, as the list has it, and did not.
    """

    results: list[RunResult]
    found: list[Difference]
    changes: Mismatches
    unrecorded: list[str]
    agreed_again: list[str]
    first_tries: Mismatches
    finished: list[str]

    def __bool__(self) -> bool:
        """Whether the run agrees with the list and Chrome has a result for every test."""
        return not self.changes and not self.unrecorded


def check(
    tests: Sequence[ListedTest],
    chrome: Mapping[str, Sequence[ChromeResult]],
    listed: Sequence[Difference],
    jobs: int,
    runner: Runner = _in_pages,
    *,
    full_timeouts: bool = False,
) -> Check:
    """Run tests and hold them to Chrome's results and the list.

    A busy machine can make a test late, so each test that disagrees with the list runs again, with more time, and its
    second result counts if that one agrees. `full_timeouts` gives a test that the list has as TIMEOUT its own timeout
    too, and not SHORT_SECONDS, so that one which has come to finish between the two no longer agrees with the list.
    """
    timeouts = expected_timeouts(chrome, listed)
    short = set[str]() if full_timeouts else timeouts
    results = {result.test: result for result in run_tests(tests, jobs, short=short, runner=runner)}
    _, changes = _hold_to_the_list(results, chrome, listed)
    first: dict[str, RunResult] = {}
    varying = set[str]()
    in_list = _by_test(listed)
    if changes:
        again = {difference.test for difference in (*changes.unlisted, *changes.gone)}
        second = run_tests(
            [test for test in tests if test.test in again],
            jobs,
            short=short,
            more_seconds=_MORE_SECONDS_AGAIN,
            runner=runner,
        )
        for result in second:
            test, lines = result.test, in_list.get(result.test, ())
            found, changes = _hold_to_the_list({test: result}, chrome, lines)
            if found != _hold_to_the_list({test: results[test]}, chrome, lines)[0]:
                varying.add(test)
            if not changes:
                first[test] = results[test]
                results[test] = result
    _, first_tries = _hold_to_the_list(first, chrome, [line for test in first for line in in_list.get(test, ())])
    found, changes = _hold_to_the_list(results, chrome, listed)
    ordered = sorted(results.values(), key=lambda result: result.test)
    unrecorded = [test for test in sorted(results) if test not in chrome]
    now = _by_test(found)
    finished = [
        _what_to_do(result, now.get(result.test, ()), in_list.get(result.test, ()), varies=result.test in varying)
        for result in ordered
        # One without subtests may be the runner's own error, which says nothing of the list.
        if result.test in timeouts and result.reported and result.subtests
    ]
    return Check(ordered, found, changes, unrecorded, list(first), first_tries, finished)


def _what_to_do(
    result: RunResult, found: Sequence[Difference], lines: Sequence[Difference], *, varies: bool = False
) -> str:
    """Say what to do with the list for a test that it has as TIMEOUT, or that has no line as Chrome runs out of time in it
    too, and that finished in a Page, with another result each time if it `varies`."""
    after = "" if result.seconds is None else f" in {result.seconds:.0f} s"
    if varies:
        return f"{result.test}: finishes{after}, with another result each time: give it a FLAKY line"
    if not lines:
        return f"{result.test}: runs out of time in Chrome, finishes{after} in a Page: give it a line"
    if not found:
        return f"{result.test}: listed as a timeout, passes{after}: take the line away"
    return f"{result.test}: listed as a timeout, finishes{after} with other differences: write its lines again"


@dataclass(frozen=True, slots=True)
class Update:
    """What a change of mitto does to the list. It is false if the list still needs a hand.

    Attributes:
        written: The list as it is now, with every line that the run left alone.
        changed: The lines, none for one that matches Chrome, of each test whose result changed.
        agreed_again: The tests that agreed with the list only when run again.
        varying: The tests that gave another result each time, whose lines stay as they were.
        unrecorded: The tests that Chrome has no result for.
    """

    written: list[Difference]
    changed: dict[str, list[Difference]]
    agreed_again: list[str]
    varying: list[str]
    unrecorded: list[str]

    def __bool__(self) -> bool:
        return not self.varying and not self.unrecorded


def update_list(
    tests: Sequence[ListedTest],
    chrome: Mapping[str, Sequence[ChromeResult]],
    listed: Sequence[Difference],
    jobs: int,
    runner: Runner = _in_pages,
) -> Update:
    """Run tests as check() does, and write what changed into the list, with each line's owner kept.

    A busy machine can make a test late, so a test that disagrees with the list runs again with more than its full
    timeout, twice at most, until it agrees with the list or two of its runs give the same lines, which the list then
    has. A test that the list marks as flaky stays marked.
    """
    in_list = _by_test(listed)
    first = run_tests(tests, jobs, short=expected_timeouts(chrome, listed), runner=runner)
    unrecorded = sorted(result.test for result in first if result.test not in chrome)
    seen: dict[str, list[frozenset[Difference]]] = {}
    changed: dict[str, list[Difference]] = {}
    agreed: list[str] = []
    results = [result for result in first if result.test in chrome]
    for number in range(1, _RUNS_OF_A_CHANGE + 1):
        for result in results:
            before = in_list.get(result.test, ())
            if not _hold_to_the_list({result.test: result}, chrome, before)[1]:
                if seen.pop(result.test, None) is not None:
                    agreed.append(result.test)
                continue
            lines, _ = list_differences([[result]], chrome, before)
            earlier = seen.setdefault(result.test, [])
            if frozenset(lines) in earlier:
                changed[result.test] = lines
                del seen[result.test]
            else:
                earlier.append(frozenset(lines))
        if not seen or number == _RUNS_OF_A_CHANGE:
            break
        results = run_tests(
            [test for test in tests if test.test in seen], jobs, more_seconds=_MORE_SECONDS_AGAIN, runner=runner
        )
    written = [difference for difference in listed if difference.test not in changed]
    written += [line for lines in changed.values() for line in lines]
    return Update(written, dict(sorted(changed.items())), sorted(agreed), sorted(seen), unrecorded)


def list_differences(
    runs: Iterable[Iterable[RunResult]],
    chrome: Mapping[str, Sequence[ChromeResult]],
    listed: Iterable[Difference],
    *,
    line_by_line: bool = False,
) -> tuple[list[Difference], list[str]]:
    """Write the list from one or more runs of the same tests, such as one on each Host, and return it with the tests
    that Chrome has no result for.

    A test whose runs disagree is flaky: the list marks it, and holds none of its differences. A test that the list
    marks already stays marked, since agreeing runs do not show that it no longer varies. Each line keeps its owner, as
    keep_owners() gives it. A test that shortened() gives one line has that one, and its runs disagree only where that
    line differs, so a message may vary. `line_by_line` asks for each difference of such a test instead, as the first
    of the runs had it.
    """
    in_list = _by_test(listed)
    by_test: dict[str, dict[frozenset[Difference], list[Difference]]] = {}
    unrecorded: set[str] = set()
    for result in (result for run in runs for result in run):
        recorded = chrome.get(result.test)
        if recorded is None:
            unrecorded.add(result.test)
            continue
        found = keep_owners(differences_of(recorded, result), in_list.get(result.test, ()))
        line = shortened(recorded, result, found)
        lines = found if line is None else [line]
        by_test.setdefault(result.test, {}).setdefault(frozenset(lines), found if line_by_line else lines)
    flaky_before = {test for test, lines in in_list.items() if flaky_tests(lines)}
    marked = flaky_before | {test for test, seen in by_test.items() if len(seen) > 1}
    written = [line for test in sorted(marked) for line in keep_owners([flaky(test)], in_list.get(test, ()))]
    for test, seen in by_test.items():
        if test not in marked:
            written += next(iter(seen.values()))
    return written, sorted(unrecorded)
