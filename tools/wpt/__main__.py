"""web-platform-tests in Pages, and tests of Khronos' WebGL conformance suite with them, against Chrome's results: uv run
python -m tools.wpt COMMAND. See docs/wpt.md."""

import argparse
import io
import signal
import sys
import tempfile
import textwrap
import time
from collections.abc import Iterable, Sequence
from pathlib import Path
from typing import cast

from tools.shards import Shard
from tools.wpt.check import SHORT_SECONDS, check, list_differences, run_tests, update_list
from tools.wpt.chrome import ChromeError, record
from tools.wpt.copying import copy_tests, write_tests
from tools.wpt.counts import change_report, count_by, count_by_owner, owner_table, table
from tools.wpt.differences import (
    DifferencesError,
    dumps_differences,
    flaky_tests,
    loads_differences,
)
from tools.wpt.display import Display, DisplayError, dumps_display, loads_display
from tools.wpt.files import CHROME_FILE, DIFFERENCES_FILE, DISPLAY_FILE, KHRONOS_ROOT, TESTS_FILE, WPT_ROOT
from tools.wpt.khronos import copy_suite
from tools.wpt.owners import NO_OWNER, move, owner_of
from tools.wpt.parts import MILESTONES, Milestone, milestone_of
from tools.wpt.recording import Recording
from tools.wpt.results import (
    ChromeResult,
    ResultsError,
    dumps_chrome_results,
    dumps_results,
    loads_chrome_results,
    loads_results,
)
from tools.wpt.server import ServerError, WptServer
from tools.wpt.tests import ListedTest, ListedTestsError, loads_tests

_PROGRESS_EVERY = 250


def main() -> int:
    parser = argparse.ArgumentParser(
        prog="python -m tools.wpt", description="web-platform-tests in Pages, against Chrome's results."
    )
    commands = parser.add_subparsers(dest="command", required=True)

    copy = commands.add_parser("copy", help="copy the tests from the Engine Release's checkout, and list them")
    copy.add_argument("checkout", type=Path, help="the checkout's src directory")

    run = commands.add_parser("run", help="run the tests in Pages, and compare with Chrome's and the list")
    _run_arguments(run)
    run.add_argument("--results", type=Path, help="also write each test's result to this file")
    run.add_argument(
        "--shard",
        type=Shard.parse,
        metavar="K/N",
        help="only the K-th of N equal parts of those tests, as CI's jobs run",
    )
    run.add_argument(
        "--full-timeouts",
        action="store_true",
        help=f"give a test that the list has as TIMEOUT its own timeout too, and not {SHORT_SECONDS:g} seconds, as "
        f"CI's nightly run does",
    )

    _run_arguments(
        commands.add_parser(
            "update",
            help=f"run the tests in Pages as `run` does, and write what a change of mitto changed into "
            f"{DIFFERENCES_FILE.name}",
        )
    )

    write = commands.add_parser("differences", help=f"write {DIFFERENCES_FILE.name} again")
    _run_arguments(write)
    write.add_argument(
        "--from",
        dest="sources",
        type=Path,
        nargs="+",
        metavar="RESULTS",
        help="take the results from these files of earlier runs, such as CI's, rather than running the tests",
    )
    write.add_argument(
        "--line-by-line",
        action="store_true",
        help="give each difference a line, also in a test that has one line for all, so that several owners can have them",
    )

    record = commands.add_parser(
        "record", help=f"record Chrome's results on the Windows machine, into {CHROME_FILE.name}"
    )
    record.add_argument("--chrome", type=Path, required=True, help="chrome.exe of the Engine Release")
    record.add_argument(
        "--user-data-dirs",
        type=Path,
        required=True,
        help="a new directory, for a directory per recording, or that of the same command that ended early, to go on",
    )
    record.add_argument(
        "--windows", type=int, default=8, help="windows, each a Chrome of its own (default: %(default)s)"
    )
    record.add_argument(
        "--times", type=int, default=2, help="recordings, each with a seed of its own (default: %(default)s)"
    )
    _selection_arguments(record)

    commands.add_parser("serve", help="serve the tests on their names until interrupted, to open one by hand")

    commands.add_parser("counts", help="print how many tests and subtests differ, by owner, part and directory")

    owner = commands.add_parser("owner", help="print how many differences a ticket owns, which is none once it closes")
    owner.add_argument(
        "ticket", help=f'such as "#283", a later milestone such as "M9", "out", or "{NO_OWNER}" for those nothing owns'
    )
    owner.add_argument("--list", action="store_true", help="also print each of them")

    give = commands.add_parser("move", help="give a ticket the differences that its missing behaviour causes")
    give.add_argument(
        "ticket", help='such as "#283", or a later milestone such as "M9", or "out" for what the roadmap leaves out'
    )
    give.add_argument("tests", nargs="*", metavar="PREFIX", help="only those of the tests whose address starts so")
    give.add_argument("--outcome", help="only those whose outcome in a Page contains this text")
    give.add_argument(
        "--owned-by", metavar="OWNER", help=f'only those that this owner has now, such as "M10", "out" or "{NO_OWNER}"'
    )

    args = parser.parse_args()
    # A console of Windows may lack a character of a test, which then shows as its code rather than ending the command.
    cast("io.TextIOWrapper", sys.stdout).reconfigure(errors="backslashreplace")
    # So that a runner that is told to stop still stops its server and its Chrome on the way out.
    signal.signal(signal.SIGTERM, _exit_on_signal)
    try:
        match args.command:
            case "copy":
                return _copy(args.checkout)
            case "run":
                return _run(args)
            case "update":
                return _update(args)
            case "differences":
                return _write_differences(args)
            case "record":
                return _record(args)
            case "serve":
                return _serve()
            case "owner":
                return _print_owner(args.ticket, args.list)
            case "move":
                return _move(args.ticket, args.tests, args.outcome, args.owned_by)
            case _:
                return _print_counts()
    except (ListedTestsError, ResultsError, DifferencesError, DisplayError, ServerError, ChromeError, OSError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1


def _exit_on_signal(number: int, frame: object) -> None:
    raise SystemExit(128 + number)


def _run_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument(
        "--jobs",
        type=int,
        default=12,
        help="Pages at once, and twice as many for tests that the list has as TIMEOUT, unless N is 1 (default: %(default)s)",
    )
    _selection_arguments(parser)


def _selection_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument(
        "--milestone",
        choices=MILESTONES,
        help="only the tests of M8's directories, or only those of M9's or M10's parts",
    )
    parser.add_argument("tests", nargs="*", metavar="PREFIX", help="only the tests whose address starts so")


def _copy(checkout: Path) -> int:
    suite = copy_suite(checkout, KHRONOS_ROOT)
    tests = copy_tests(checkout, WPT_ROOT)
    write_tests(TESTS_FILE, sorted([*tests, *suite], key=lambda entry: entry.test))
    not_run = sum(not test.runs for test in tests)
    print(
        f"Copied {len(tests)} tests to {WPT_ROOT}, {not_run} of which ask the browser for what the runner does not do, "
        f"and {len(suite)} of Khronos' suite to {KHRONOS_ROOT}."
    )
    print(f"Wrote {TESTS_FILE}. Name the build in ORIGIN.md beside it, and record Chrome's results again.")
    return 0


def _chosen(test: str, prefixes: Sequence[str], milestone: Milestone | None) -> bool:
    """Whether a test is one that the command's prefixes and milestone ask for, which is every test without them."""
    return (not prefixes or test.startswith(tuple(prefixes))) and (milestone is None or milestone_of(test) == milestone)


def _selected(prefixes: Sequence[str], milestone: Milestone | None) -> list[ListedTest]:
    tests = loads_tests(TESTS_FILE.read_text(encoding="utf-8"))
    return [test for test in tests if test.runs and _chosen(test.test, prefixes, milestone)]


def _run(args: argparse.Namespace) -> int:
    chrome = loads_chrome_results(CHROME_FILE.read_text(encoding="utf-8"))
    listed = loads_differences(DIFFERENCES_FILE.read_text(encoding="utf-8"))
    shard: Shard = args.shard or Shard(1, 1)
    tests = [test for test in _selected(args.tests, args.milestone) if shard.holds(test.test)]
    outcome = check(tests, chrome, listed, args.jobs, full_timeouts=args.full_timeouts)
    if args.results is not None:
        args.results.write_text(dumps_results(outcome.results), encoding="utf-8")
    if outcome.agreed_again:
        print(
            f"{len(outcome.agreed_again)} tests agreed with the list when run again: {', '.join(outcome.agreed_again)}"
        )
        print(f"Their first tries gave:\n{textwrap.indent(str(outcome.first_tries), '  ')}")
    if outcome.changes:
        print(outcome.changes)
    if outcome.finished:
        print(f"Tests that no longer run out of time ({len(outcome.finished)}):")
        print("\n".join(outcome.finished))
    if outcome.unrecorded:
        print(f"No result of Chrome for {len(outcome.unrecorded)} tests: {', '.join(outcome.unrecorded[:20])}")
    changes = outcome.changes
    print(
        f"{len(outcome.found)} differences from Chrome: {len(changes.unlisted)} not in the list, {len(changes.gone)} gone."
    )
    return 0 if outcome else 1


def _update(args: argparse.Namespace) -> int:
    chrome = loads_chrome_results(CHROME_FILE.read_text(encoding="utf-8"))
    listed = loads_differences(DIFFERENCES_FILE.read_text(encoding="utf-8"))
    update = update_list(_selected(args.tests, args.milestone), chrome, listed, args.jobs)
    DIFFERENCES_FILE.write_text(dumps_differences(update.written), encoding="utf-8")
    print("\n".join(change_report(chrome, listed, update.written, update.changed)))
    print()
    if update.agreed_again:
        print(f"{len(update.agreed_again)} tests agreed with the list when run again: {', '.join(update.agreed_again)}")
    if update.varying:
        print(
            f"{len(update.varying)} tests gave another result each time, and their lines stay as they were: "
            f"{', '.join(update.varying)}"
        )
    if update.unrecorded:
        print(f"No result of Chrome for {len(update.unrecorded)} tests: {', '.join(update.unrecorded[:20])}")
    print(f"Wrote {len(update.written):,} differences to {DIFFERENCES_FILE}.")
    return 0 if update else 1


def _write_differences(args: argparse.Namespace) -> int:
    chrome = loads_chrome_results(CHROME_FILE.read_text(encoding="utf-8"))
    listed = loads_differences(DIFFERENCES_FILE.read_text(encoding="utf-8")) if DIFFERENCES_FILE.exists() else []
    tests = _selected(args.tests, args.milestone)
    wanted = {test.test for test in tests}
    if args.sources:
        runs = [
            [result for result in loads_results(source.read_text(encoding="utf-8")) if result.test in wanted]
            for source in args.sources
        ]
    else:
        runs = [run_tests(tests, args.jobs)]
    ran = {result.test for run in runs for result in run}
    written, unrecorded = list_differences(
        runs, chrome, [d for d in listed if d.test in ran], line_by_line=args.line_by_line
    )
    kept = [difference for difference in listed if difference.test not in ran]
    DIFFERENCES_FILE.write_text(dumps_differences([*kept, *written]), encoding="utf-8")
    print(
        f"Wrote {len(kept) + len(written)} differences to {DIFFERENCES_FILE}, {len(flaky_tests(written))} flaky tests."
    )
    if args.line_by_line:
        print("Write the list again without --line-by-line before you commit it.")
    if unrecorded:
        print(
            f"No result of Chrome for {len(unrecorded)} tests, which the list leaves out: {', '.join(unrecorded[:20])}"
        )
    return _print_counts()


def _print_counts() -> int:
    tests = loads_tests(TESTS_FILE.read_text(encoding="utf-8"))
    chrome = loads_chrome_results(CHROME_FILE.read_text(encoding="utf-8"))
    listed = loads_differences(DIFFERENCES_FILE.read_text(encoding="utf-8"))
    print("\n".join(owner_table(count_by_owner(chrome, listed))))
    print()
    print("\n".join(table(count_by(tests, chrome, listed, by_part=True), "Part")))
    print()
    print("\n".join(table(count_by(tests, chrome, listed), "Directory")))
    return 0


def _print_owner(ticket: str, each: bool) -> int:
    chrome = loads_chrome_results(CHROME_FILE.read_text(encoding="utf-8"))
    owned = [d for d in loads_differences(DIFFERENCES_FILE.read_text(encoding="utf-8")) if owner_of(d) == ticket]
    if each:
        for difference in owned:
            where = difference.test if difference.subtest is None else f"{difference.test}, {difference.subtest}"
            print(f"{where}: {difference.mitto}")
    count = count_by_owner(chrome, owned).get(ticket)
    if count is None:
        print(f"{ticket} owns no difference.")
    else:
        print(
            f"{ticket} owns {_counted(count.differences, 'difference')} in {_counted(count.tests, 'test')}, "
            f"{_counted(count.differing_subtests, 'subtest')}."
        )
    return 0


def _counted(number: int, thing: str) -> str:
    return f"{number:,} {thing}" if number == 1 else f"{number:,} {thing}s"


def _move(ticket: str, prefixes: Sequence[str], outcome: str | None, owned_by: str | None) -> int:
    listed = loads_differences(DIFFERENCES_FILE.read_text(encoding="utf-8"))
    try:
        written, moved = move(listed, ticket, prefixes, outcome, owned_by)
        # One line cannot say which of its subtests has the outcome.
        shortened = {
            d.test
            for d in listed
            if d.digest is not None
            and d.test.startswith(tuple(prefixes) or "")
            and (owned_by is None or owner_of(d) == owned_by)
        }
    except ValueError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    DIFFERENCES_FILE.write_text(dumps_differences(written), encoding="utf-8")
    print(f"Gave {ticket} {_counted(moved, 'difference')} in {DIFFERENCES_FILE}.")
    if outcome is not None and shortened:
        print(
            f"Left {_counted(len(shortened), 'test')} as before, whose one line holds no outcome of a subtest. Write "
            f"them with --line-by-line first."
        )
    return 0


def _record(args: argparse.Namespace) -> int:
    plan = sorted(
        ((test.test, test.timeout) for test in _selected(args.tests, args.milestone)), key=lambda item: -item[1]
    )
    kept: list[ChromeResult] = []
    if (args.tests or args.milestone) and CHROME_FILE.exists():
        kept = [
            result
            for results in loads_chrome_results(CHROME_FILE.read_text(encoding="utf-8")).values()
            for result in results
            if not _chosen(result.test, args.tests, args.milestone)
        ]
    if kept and not DISPLAY_FILE.exists():
        print(
            f"error: {CHROME_FILE} keeps results of a display that no {DISPLAY_FILE} names: record every test",
            file=sys.stderr,
        )
        return 1
    of_kept = loads_display(DISPLAY_FILE.read_text(encoding="utf-8")) if kept else None
    recorded: list[ChromeResult] = []
    unsupported = set[str]()
    first: Recording | None = None
    for number in range(1, args.times + 1):
        directory: Path = args.user_data_dirs / str(number)
        # chrome.json and display.json describe one build and one display, so each recording must have the first one's.
        recording = record(args.chrome, directory, plan, args.windows, like=first, display=of_kept)
        (args.user_data_dirs / f"results-{number}.json").write_text(dumps_results(recording.results), encoding="utf-8")
        if recording.hidden:
            hidden = args.user_data_dirs / f"hidden-{number}.txt"
            hidden.write_text("".join(f"{test}\n" for test in sorted(recording.hidden)), encoding="utf-8")
            print(f"{len(recording.hidden)} tests reported from a hidden page, which {hidden} names.")
        if recording.unsupported:
            path = args.user_data_dirs / f"unsupported-{number}.txt"
            lines = (f"{test}: {'; '.join(asked)}\n" for test, asked in sorted(recording.unsupported.items()))
            path.write_text("".join(lines), encoding="utf-8")
            print(
                f"{len(recording.unsupported)} tests asked for input that no recording gives, and get no line in "
                f"{CHROME_FILE.name}: see {path}."
            )
            unsupported |= recording.unsupported.keys()
        recorded += [ChromeResult.of(result) for result in recording.results]
        recording.results.clear()  # They are on the disk, and a million subtests take much memory.
        first = first or recording
    if first is None:
        raise ValueError("record at least once")
    display = first.display
    if kept and loads_display(DISPLAY_FILE.read_text(encoding="utf-8")) != display:
        print(
            f"error: the pages saw {display}, not the display of the results that {CHROME_FILE} keeps, as "
            f"{DISPLAY_FILE} says: record every test",
            file=sys.stderr,
        )
        return 1
    recorded = kept + [result for result in recorded if result.test not in unsupported]
    _write_recording(recorded, display)
    flaky = _flaky(recorded)
    print(f"Wrote Chrome's results for {len({r.test for r in recorded})} tests to {CHROME_FILE}, {len(flaky)} flaky.")
    print(f"Wrote what the pages saw of the display to {DISPLAY_FILE}.")
    return 0


def _write_recording(results: Iterable[ChromeResult], display: Display) -> None:
    """Write chrome.json and display.json, which must describe one display. display.json goes first and comes back last,
    so that what fails in between leaves none, rather than one of another display: without it, no later recording keeps a
    line of chrome.json."""
    written = {CHROME_FILE: dumps_chrome_results(results), DISPLAY_FILE: dumps_display(display)}
    new = {path: path.with_name(f"{path.name}.new") for path in written}
    for path, text in written.items():
        new[path].write_text(text, encoding="utf-8")
    DISPLAY_FILE.unlink(missing_ok=True)
    for path in written:
        new[path].replace(path)


def _flaky(recorded: Iterable[ChromeResult]) -> set[str]:
    seen: dict[str, ChromeResult] = {}
    flaky: set[str] = set()
    for result in recorded:
        if result.test in seen and seen[result.test] != result:
            flaky.add(result.test)
        seen.setdefault(result.test, result)
    return flaky


def _serve() -> int:
    with (
        tempfile.TemporaryDirectory(prefix="mitto-wpt-", ignore_cleanup_errors=True) as results,
        WptServer(Path(results)) as server,
    ):
        print(f"Serving {WPT_ROOT}, such as {server.url_for('dom/nodes/Node-textContent.html')}. Ctrl-C stops.")
        print(
            "A browser needs the names on loopback and the certificate trusted, as `server.settings` gives a Session."
        )
        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
