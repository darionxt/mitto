"""python -m tools.fonts: see tools/fonts/__init__.py."""

import argparse
from pathlib import Path

from tools.fonts.compact import dumps
from tools.fonts.diff import changes
from tools.fonts.expected import expected, left_out
from tools.fonts.write import write


def main() -> None:
    parser = argparse.ArgumentParser(prog="python -m tools.fonts")
    commands = parser.add_subparsers(dest="command", required=True)
    gather = commands.add_parser("collect", help="read this machine's fonts, DirectWrite and Chrome into OUT")
    gather.add_argument("out", type=Path)
    gather.add_argument("--chrome", type=Path, help="the Chrome to measure with; without it, no Chrome section runs")
    gather.add_argument("--emoji-test", type=Path, help="Unicode's emoji-test.txt, for the emoji sequences")
    gather.add_argument("--scales", default="1,1.25,1.5,2", help="device scale factors, comma-separated")
    gather.add_argument(
        "--font-folder",
        type=Path,
        action="append",
        default=[],
        help="read this folder's fonts instead of Windows' and the user's font folders; may repeat",
    )
    gather.add_argument(
        "--switch",
        action="append",
        default=[],
        help="start Chrome with this switch too, as --switch=--NAME; may repeat",
    )
    gather.add_argument(
        "--seed", action="store_true", help="wait for Chrome's variations seed first, as a Baseline's recording does"
    )
    gather.add_argument("--sections", default="", help="run only these sections, comma-separated")
    gather.add_argument("--workers", type=int, default=4, help="processes that make variable faces' instances")
    keep = commands.add_parser("write", help="write what `collect` put into IN as the data in DATA")
    keep.add_argument("gathered", type=Path, metavar="IN")
    keep.add_argument("data", type=Path, metavar="DATA", help="such as native/fonts/data/windows_11")
    keep.add_argument("--chromium", type=Path, required=True, help="the src of a checkout at the Engine Release")
    expect = commands.add_parser("expect", help="write what Chrome made of IN's fonts, for fonts_test, as OUT")
    expect.add_argument("gathered", type=Path, metavar="IN")
    expect.add_argument("out", type=Path, metavar="OUT", help="such as native/test/fonts/windows_11.json")
    expect.add_argument("--chromium", type=Path, required=True, help="the src of a checkout at the Engine Release")
    expect.add_argument("--scales", default="1", help="device scale factors, comma-separated")
    compare = commands.add_parser("diff", help="say what differs between the data in OLD and in NEW")
    compare.add_argument("old", type=Path, metavar="OLD")
    compare.add_argument("new", type=Path, metavar="NEW")
    sample = commands.add_parser("sample", help="write the test font of our own and its numbers into OUT")
    sample.add_argument("out", type=Path, metavar="OUT", help="native/test/sample_font")
    loaded = commands.add_parser("loaded", help="write the test fonts that a page loads into OUT, and SEEDS of them")
    loaded.add_argument("out", type=Path, metavar="OUT", help="native/test/loaded_fonts")
    loaded.add_argument("seeds", type=Path, metavar="SEEDS", help="native/test/loaded_font_corpus")
    measure = commands.add_parser("measure-loaded", help="write what Chrome on this machine makes of FONTS into OUT")
    measure.add_argument("fonts", type=Path, metavar="FONTS", help="what `loaded` wrote")
    measure.add_argument("out", type=Path, metavar="OUT")
    measure.add_argument("--chrome", type=Path, required=True, help="the Chrome to measure with")
    measure.add_argument("--scales", default="1,1.25,1.5,2", help="device scale factors, comma-separated")
    measure.add_argument("--times", type=int, default=2, help="how often to measure at each scale")
    arguments = parser.parse_args()
    if arguments.command == "collect":
        # Only here: it needs fontTools, which the other commands do without.
        from tools.fonts.collect import Options, collect
        from tools.fonts.inventory import font_folders

        collect(
            Options(
                out=arguments.out,
                folders=arguments.font_folder or font_folders(),
                chrome=arguments.chrome,
                emoji_test=arguments.emoji_test,
                scales=tuple(float(s) for s in arguments.scales.split(",")),
                sections=frozenset(s for s in arguments.sections.split(",") if s),
                workers=arguments.workers,
                switches=tuple(arguments.switch),
                seed=arguments.seed,
            )
        )
    elif arguments.command == "write":
        for line in write(arguments.gathered, arguments.data, arguments.chromium):
            print(line)
    elif arguments.command == "expect":
        scales = [float(s) for s in arguments.scales.split(",")]
        arguments.out.write_text(
            dumps(expected(arguments.gathered, arguments.chromium, scales)), encoding="utf-8", newline="\n"
        )
        print(f"{left_out(arguments.gathered, scales)} widths of Han are no cases")
    elif arguments.command == "sample":
        # As above.
        from tools.fonts.sample import write_sample

        write_sample(arguments.out)
    elif arguments.command == "loaded":
        # As above.
        from tools.fonts.loaded import write_fonts, write_seeds

        write_fonts(arguments.out)
        write_seeds(arguments.seeds)
    elif arguments.command == "measure-loaded":
        # Only here: it needs websockets.
        from tools.fonts.loaded_cases import measure_loaded

        scales = [float(s) for s in arguments.scales.split(",")]
        measure_loaded(arguments.chrome, arguments.fonts, arguments.out, scales, arguments.times)
    else:
        for change in changes(arguments.old, arguments.new):
            print(change)


if __name__ == "__main__":
    main()
