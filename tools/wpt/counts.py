"""How many tests and subtests differ from Chrome's, in each directory of web-platform-tests, each part of M8 and for
each ticket that owns differences."""

from collections import defaultdict
from collections.abc import Iterable, Iterator, Mapping, Sequence
from dataclasses import dataclass

from tools.wpt.differences import Difference, differing_subtests
from tools.wpt.owners import LEFT_OUT, NO_OWNER, is_ticket, owner_of
from tools.wpt.parts import PARTS, directory_of, part_of
from tools.wpt.results import ChromeResult
from tools.wpt.tests import ListedTest

__all__ = ["Count", "OwnerCount", "change_report", "count_by", "count_by_owner", "owner_table", "table"]


@dataclass(slots=True)
class Count:
    """What one directory or part holds.

    Attributes:
        tests: The tests that run.
        not_run: The tests that do not, since they need testdriver.js.
        differing_tests: The tests with a difference.
        subtests: The subtests that Chrome ran, of the first recording.
        differing_subtests: The subtests that differ, as differing_subtests() counts them.
    """

    tests: int = 0
    not_run: int = 0
    differing_tests: int = 0
    subtests: int = 0
    differing_subtests: int = 0


def count_by(
    tests: Iterable[ListedTest],
    chrome: Mapping[str, Sequence[ChromeResult]],
    differences: Iterable[Difference],
    *,
    by_part: bool = False,
) -> dict[str, Count]:
    """Count the tests and their differences by directory, as #260's table names them, or by part of M8."""
    found: defaultdict[str, list[Difference]] = defaultdict(list)
    for difference in differences:
        found[difference.test].append(difference)
    counts: defaultdict[str, Count] = defaultdict(Count)
    for test in tests:
        key = _part_key(test.test) if by_part else directory_of(test.test)
        count = counts[key]
        if not test.runs:
            count.not_run += 1
            continue
        count.tests += 1
        recorded = chrome.get(test.test, [])
        if recorded:
            count.subtests += recorded[0].subtests
        if found[test.test]:
            count.differing_tests += 1
            count.differing_subtests += differing_subtests(recorded, found[test.test])
    order = [f"{part.ticket} {part.title}" for part in PARTS] if by_part else sorted(counts)
    return {key: counts[key] for key in [*order, *sorted(set(counts) - set(order))] if key in counts}


def _part_key(test: str) -> str:
    part = part_of(test)
    return "none" if part is None else f"{part.ticket} {part.title}"


def table(counts: Mapping[str, Count], heading: str) -> Iterator[str]:
    """Yield a Markdown table of counts, with a total."""
    yield f"| {heading} | Tests | Not run | Tests that differ | Chrome's subtests | Subtests that differ |"
    yield "| --- | ---: | ---: | ---: | ---: | ---: |"
    total = Count()
    for key, count in counts.items():
        yield _row(f"`{key}`" if "/" in key else key, count)
        total.tests += count.tests
        total.not_run += count.not_run
        total.differing_tests += count.differing_tests
        total.subtests += count.subtests
        total.differing_subtests += count.differing_subtests
    yield _row("All", total)


def _row(name: str, count: Count) -> str:
    return (
        f"| {name} | {count.tests:,} | {count.not_run:,} | {count.differing_tests:,} | {count.subtests:,} | "
        f"{count.differing_subtests:,} |"
    )


@dataclass(slots=True)
class OwnerCount:
    """What one owner owns.

    Attributes:
        differences: The lines of the list.
        tests: The tests that one of them is of.
        differing_subtests: The subtests that they make differ, as differing_subtests() counts them.
    """

    differences: int = 0
    tests: int = 0
    differing_subtests: int = 0


def count_by_owner(
    chrome: Mapping[str, Sequence[ChromeResult]], differences: Iterable[Difference]
) -> dict[str, OwnerCount]:
    """Count the differences by what owns them: the tickets of the parts of M8 in order, then any other ticket by
    number, then the differences that nothing owns, then the later milestones by number, then those left out."""
    found: defaultdict[tuple[str, str], list[Difference]] = defaultdict(list)
    for difference in differences:
        found[owner_of(difference), difference.test].append(difference)
    counts: defaultdict[str, OwnerCount] = defaultdict(OwnerCount)
    for (owner, test), owned in found.items():
        count = counts[owner]
        count.differences += len(owned)
        count.tests += 1
        count.differing_subtests += differing_subtests(chrome.get(test, []), owned)
    order = [part.ticket for part in PARTS]
    others = sorted((owner for owner in counts if is_ticket(owner) and owner not in order), key=lambda t: int(t[1:]))
    later = sorted(
        (owner for owner in counts if not is_ticket(owner) and owner not in (NO_OWNER, LEFT_OUT)),
        key=lambda m: int(m[1:]),
    )
    return {owner: counts[owner] for owner in [*order, *others, NO_OWNER, *later, LEFT_OUT] if owner in counts}


def owner_table(counts: Mapping[str, OwnerCount]) -> Iterator[str]:
    """Yield a Markdown table of what each owner owns, with the total of the tickets, on which M8's exit is judged,
    after them, and the total of all at the end, past the differences that nothing owns, the later milestones and
    those left out."""
    titles = {part.ticket: f"{part.ticket} {part.title}" for part in PARTS}
    yield "| Owner | Differences | Tests | Subtests that differ |"
    yield "| --- | ---: | ---: | ---: |"
    tickets = OwnerCount()
    total = OwnerCount()
    tickets_written = False
    # count_by_owner() puts the tickets first.
    for owner, count in counts.items():
        if not is_ticket(owner) and not tickets_written:
            yield _owner_row("Tickets", tickets)
            tickets_written = True
        yield _owner_row(titles.get(owner, owner), count)
        if is_ticket(owner):
            _add(tickets, count)
        _add(total, count)
    if not tickets_written:
        yield _owner_row("Tickets", tickets)
    yield _owner_row("All", total)


def _add(total: OwnerCount, count: OwnerCount) -> None:
    total.differences += count.differences
    total.tests += count.tests
    total.differing_subtests += count.differing_subtests


def _owner_row(name: str, count: OwnerCount) -> str:
    return f"| {name} | {count.differences:,} | {count.tests:,} | {count.differing_subtests:,} |"


def change_report(
    chrome: Mapping[str, Sequence[ChromeResult]],
    before: Iterable[Difference],
    after: Iterable[Difference],
    changed: Mapping[str, Sequence[Difference]],
) -> list[str]:
    """Say what a change did to the list: each test that differs in more subtests than it did, which a diff of the list
    does not show in a test with one line, then how many changed, and a Markdown table of what each owner owns before
    and after, for the owners whose count changed.

    Args:
        chrome: Chrome's results.
        before: The whole list as it was.
        after: The whole list as it is.
        changed: The lines that each test which changed has now.
    """
    before, after = list(before), list(after)
    had: defaultdict[str, list[Difference]] = defaultdict(list)
    for difference in before:
        if difference.test in changed:
            had[difference.test].append(difference)
    counts = {
        test: tuple(differing_subtests(chrome.get(test, []), lines) for lines in (had[test], now))
        for test, now in changed.items()
    }
    more = {test: count for test, count in counts.items() if count[1] > count[0]}
    as_many = sum(1 for was, now in counts.values() if was == now)
    report: list[str] = []
    if more:
        report.append(f"Tests that differ in more subtests than the list had ({len(more)}):")
        report += [f"  {test}: {now:,}, was {was:,}" for test, (was, now) in more.items()]
        report.append("")
    report.append(
        f"Tests that changed: {len(counts):,}. Fewer subtests differ in {len(counts) - as_many - len(more):,} of them, "
        f"as many in {as_many:,} and more in {len(more):,}."
    )
    owned_before, owned_after = count_by_owner(chrome, before), count_by_owner(chrome, after)
    titles = {part.ticket: f"{part.ticket} {part.title}" for part in PARTS}
    rows: list[str] = []
    for owner in count_by_owner(chrome, [*before, *after]):
        was, now = owned_before.get(owner, OwnerCount()), owned_after.get(owner, OwnerCount())
        if was != now:
            rows.append(
                f"| {titles.get(owner, owner)} | {was.differences:,} → {now.differences:,} | "
                f"{was.tests:,} → {now.tests:,} | {was.differing_subtests:,} → {now.differing_subtests:,} |"
            )
    if rows:
        report += [
            "",
            "| Owner | Differences | Tests | Subtests that differ |",
            "| --- | ---: | ---: | ---: |",
            *rows,
        ]
    return report
