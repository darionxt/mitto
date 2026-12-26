"""Builds the Runtime from the export as tools/workspace/export.py does, with DCHECKs on in mitto's own code and in the
libraries that share base's types with it. V8 keeps its normal build.

    uv run python .github/build_with_dchecks.py DIRECTORY

make_library_trial.py --dchecks puts this file into a trial's commit. gn has no switch for a part of the build, so the
define goes into the ninja files. Ninja can write those anew as it starts, and drops it then: so ninja writes them
first, and the define is checked in real commands before and after the build, and in the finished program.
"""

import subprocess
import sys
from collections.abc import Mapping
from pathlib import Path

sys.path.insert(0, "tools/workspace")
import export

DEFINE = "-DDCHECK_ALWAYS_ON=1"
# With mitto alone it does not link: base's types have other members with DCHECKs.
TARGETS = ("mitto", "base", "url", "crypto", "ui", "net", "components", "third_party/perfetto/src/tracing")
OBJECTS = ("obj/mitto/dom/dom/element.o", "obj/mitto/css/parser/css_value.o", "obj/base/base/time.o")
# The text of a DCHECK's condition, which a build without them does not hold (native/dom/date_components.cc).
MARKER = b"kMaximumEcmaDateInMs"

run = export.check_call


def output_of(command: list[str | Path], src: Path) -> str:
    return subprocess.run(command, cwd=src, check=True, capture_output=True, text=True).stdout


def switch_on(build: Path) -> None:
    changed = 0
    for target in TARGETS:
        for path in (build / "obj" / target).rglob("*.ninja"):
            lines = path.read_text(encoding="utf-8").split("\n")
            new = [f"{line} {DEFINE}" if line.startswith("defines =") and DEFINE not in line else line for line in lines]
            if new != lines:
                path.write_text("\n".join(new), encoding="utf-8")
                changed += 1
    print(f"DCHECKs: {changed} ninja files changed", flush=True)


def check_define(ninja: list[str | Path], src: Path, when: str) -> None:
    for name in OBJECTS:
        if DEFINE not in output_of([*ninja, "-t", "commands", "-s", name], src):
            raise SystemExit(f"DCHECKs: {name} compiles without {DEFINE} {when} the build")
    print(f"DCHECKs: {len(OBJECTS)} real commands have the define {when} the build", flush=True)


def check_call(command: list[str | Path], cwd: Path | None = None, env: Mapping[str, str] | None = None) -> None:
    """export.py's own, which runs gn and then ninja for the build, with the steps for the define around them."""
    if cwd is None or not str(command[0]).endswith(("/gn", "/ninja")):
        run(command, cwd=cwd, env=env)
        return
    if "gen" in command:
        run(command, cwd=cwd, env=env)
        return
    ninja, target = command[:-1], command[-1]
    run([*ninja, "build.ninja"], cwd=cwd, env=env)
    if "no work to do" not in output_of([*ninja, "build.ninja"], cwd):
        raise SystemExit("DCHECKs: ninja does not settle on its build files")
    build = cwd / ninja[ninja.index("-C") + 1]
    switch_on(build)
    check_define(ninja, cwd, "before")
    if "Regenerating" in output_of([*ninja, "-n", target], cwd):
        raise SystemExit("DCHECKs: ninja would write its files anew")
    # -k 0 names every compile error.
    run([*ninja, "-k", "0", target], cwd=cwd, env=env)
    check_define(ninja, cwd, "after")
    if MARKER not in (build / "mitto_page").read_bytes():
        raise SystemExit(f"DCHECKs: the finished program does not hold {MARKER.decode()}")
    print("DCHECKs: the finished program holds them", flush=True)


export.check_call = check_call
export.build_from_export(Path(sys.argv[1]), None, export.RUNTIME)
