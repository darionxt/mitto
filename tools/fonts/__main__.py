"""python -m tools.fonts: see tools/fonts/__init__.py."""

import argparse
from pathlib import Path

from tools.fonts.collect import Options, collect
from tools.fonts.inventory import font_folders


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
    arguments = parser.parse_args()
    if arguments.command == "collect":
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


if __name__ == "__main__":
    main()
