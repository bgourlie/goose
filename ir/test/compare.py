"""Compares a program run as HIR with the same program built by the compiler:

    python ir/test/compare.py --goose-ir build/ir/goose-ir --goose build/goose [FILE or DIRECTORY …]

Without files it takes all of test/, samples/ and goose/ beside this, and the
programs in failures.py. Each program is translated and
run, as in a debug and as in a release build, and has to print the same, fail
with the same message at the same place, and end with the same exit code. Its
HIR also has to be the same after it was printed and read. Programs that the
compiler refuses are left out, and so are those with something that HIR or the
translation does not cover yet, which are counted by what it is. Those in goose/
and failures.py have to be covered. A program that takes too long, one way or the
other, or that is too much for the interpreter, is no failure, but is named. Of test/ and samples/, no fewer may be covered
than there were: see LEAST.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from failures import PROGRAMS

ROOT = Path(__file__).resolve().parents[2]
MADE, REFUSED, STOPPED, NOT_COVERED = 0, 1, 3, 4
SECONDS = 60
LEAST = 102  # Runs of programs in test/ and samples/ that are the same. To be raised with each part.


class TooMuch(Exception):
    pass


def run(argv, text=None):
    """Exit code, output and errors."""
    try:
        r = subprocess.run(argv, input=text, capture_output=True, timeout=SECONDS, cwd=ROOT)
        return r.returncode, r.stdout, r.stderr
    except subprocess.TimeoutExpired:
        raise TooMuch(f"{Path(argv[0]).name} did not end") from None


def shown(result):
    code, out, err = result
    return f"exit code {code}\n{(out[-1500:] + err[-1500:]).decode('utf-8', 'replace')}"


def compare(args, file, debug):
    """What came of it (same, refused, not covered, too much, different), and the details."""
    try:
        return outcome(args, file, debug)
    except TooMuch as e:
        return "too much", str(e)


def outcome(args, file, debug):
    flags = ["--stdlib", str(args.stdlib), *(["--debug"] if debug else []), str(file)]
    code, hir, err = run([args.goose_ir, "print", *flags])
    if code == REFUSED:
        theirs = run([args.goose, "-O0", *flags])
        # The first line will do: another can list directories, which depend on where the program is.
        same = theirs[:2] == (code, b"") and theirs[2].splitlines()[:1] == err.splitlines()[:1]
        return ("refused", "") if same else ("different", f"the translation: {shown((code, b'', err))}\nthe compiler: {shown(theirs)}")
    if code == NOT_COVERED:
        return "not covered", err.decode().split(": ")[-1].strip()
    if code != MADE:
        return "different", "the translation: " + shown((code, b"", err))
    again = run([args.goose_ir, "print", "-"], hir)
    if again != (0, hir, b""):
        return "different", "printed and read: " + shown(again)
    ours, theirs = run([args.goose_ir, "run", *flags]), run([args.goose, "-O0", *flags])
    if ours[0] == STOPPED and b"\nstopped: " in b"\n" + ours[2]:
        raise TooMuch(ours[2].splitlines()[-1].decode())
    if theirs[:2] == (1, b"") and b": error: " in theirs[2]:
        return "refused", "after the type checker"
    if ours != theirs or ours[0] < 0:
        return "different", f"as HIR: {shown(ours)}\nby the compiler: {shown(theirs)}"
    # The compiler's warnings come with the program, and not with its text.
    again = run([args.goose_ir, "run", "-"], hir)
    if again != (ours[0], ours[1], ours[2].removeprefix(err)):
        return "different", f"printed and read: {shown(again)}\nnot printed: {shown(ours)}"
    return "same", ""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose-ir", required=True)
    ap.add_argument("--goose", required=True)
    ap.add_argument("--stdlib", type=Path, default=ROOT / "stdlib")
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    ap.add_argument("-v", action="store_true", help="name every program that was compared")
    ap.add_argument("files", nargs="*", type=Path)
    args = ap.parse_args()
    args.goose_ir, args.goose = str(Path(args.goose_ir).resolve()), str(Path(args.goose).resolve())
    files = []
    folder = tempfile.TemporaryDirectory()
    small, own, missing = Path(folder.name).resolve(), Path(__file__).resolve().parent / "goose", 0
    least = 0 if args.files else LEAST
    if not args.files:
        args.files = [ROOT / "test", ROOT / "samples", own, small]
        for i, text in enumerate(dict.fromkeys(PROGRAMS)):
            (small / f"failure{i}.goose").write_text(text)
    for f in args.files:
        files += sorted(f.resolve().rglob("*.goose")) if f.is_dir() else [f.resolve()]
    must = {f for f in files if own in f.parents or small in f.parents}

    ways, reasons = Counter(), Counter()
    with ThreadPoolExecutor(args.jobs) as pool:
        # Shorter names, as they are part of what a failure says.
        near = {f: f.relative_to(ROOT) if f.is_relative_to(ROOT) else f for f in files}
        work = [(f, debug, pool.submit(compare, args, near[f], debug)) for f in files for debug in (True, False)]
        for f, debug, done in work:
            way, detail = done.result()
            ways[way] += 1
            if way == "not covered":
                reasons[detail] += 1
            lacks = f in must and way != "same"
            missing += lacks
            least -= f not in must and way == "same"
            if lacks or way in ("different", "too much") or (args.v and way == "same"):
                print(f"{way}: {near[f]}{' --debug' if debug else ''}\n{detail}".rstrip(), flush=True)
    for reason, n in reasons.most_common():
        print(f"{n:6} not covered: {reason}")
    print(", ".join(f"{ways[w]} {w}" for w in ("same", "different", "too much", "not covered", "refused")))
    if missing:
        print(f"{missing} in goose/ and failures.py that are not the same")
    if least > 0:
        print(f"{least} fewer than there were in test/ and samples/")
    failed = ways["different"] or missing or least > 0
    print("FAILED" if failed else "passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
