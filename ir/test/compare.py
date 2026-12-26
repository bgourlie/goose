"""Compares a program run as HIR with the same program built by the compiler:

    python ir/test/compare.py --goose-ir build/ir/goose-ir --goose build/goose [FILE or DIRECTORY …]

Without files it takes all of test/, samples/ and goose/ beside this, and the
programs in failures.py. Each program is translated and run, as in a debug and as
in a release build, and has to print the same, fail with the same message at the
same place, and end with the same exit code. Its HIR also has to be the same after
it was printed and read, and do the same. So has what is made of it with every function
as MIR that can be (functions.py says which). Programs that the compiler refuses are left
out, if the translation refuses them for the same reason or the compiler does so later.
So are those with something that HIR or the translation does not cover yet, which are
counted by what it is.

Those in goose/, in failures.py and in covered.txt have to be covered. Without files,
a program of test/ or samples/ that is covered and not in that list is named, so that
it can be added, and so is one of WRONG in run.py that the compiler gets right by now.
If both ways have to be stopped, after a minute or 20 MB of output, or run out of room,
only what they printed until then is compared, and the program counts as too much. That is
also so if the interpreter gets to a function that is in C ("in C").

With --random N it takes N random programs instead, those of the seeds from --seed
on. `python ir/test/randoms.py SEED` prints one. A difference can also be a fault of
the compiler, of the kind that WRONG has. One of these is so common there (VOID) that such
a program is only compared as HIR and as MIR, and counts as "without C". Two of three
have more returns to functions further out that bring arrays which can grow. If the compiler
has something else there, that counts as "wrong", and is a failure only if it is so often.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import threading
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from failures import PROGRAMS, WRAPS
from randoms import program
from run import WRONG

ROOT, HERE = Path(__file__).resolve().parents[2], Path(__file__).resolve().parent
MADE, REFUSED, MISTAKE, STOPPED, NOT_COVERED = 0, 1, 2, 3, 4
MOST = 20_000_000       # A program that prints more bytes than this is stopped.
# What the runtime says when a stack is full. An abort's message ends with its position.
FULL = re.compile(rb"^goose runtime error: (native call|data) stack overflow(\n|: a value on )", re.M)
IN_C = re.compile(rb"^stopped: it calls \S+, which is in C$", re.M)
# How the compiler says why it refuses a program, and that the fault is its own.
REFUSAL = re.compile(rb"^(.*: error: .*|.*: codegen: .*|program needs .*)$", re.M)
INTERNAL = re.compile(rb": (error|codegen): internal\b")


def run(args, argv, text=b"", cwd=ROOT, limit=60, **env):
    """Exit code, output and errors. There is no exit code if it had to be stopped."""
    with subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=cwd, env={**os.environ, **env}) as p:
        stopped, errors = [], []

        def stop():
            stopped.append(True)
            p.kill()

        late = threading.Timer(10 if args.random else limit, stop)
        reader = threading.Thread(target=lambda: errors.append(p.stderr.read(MOST)))
        late.start()
        reader.start()
        try:
            p.stdin.write(text)
            p.stdin.close()
        except OSError:
            pass        # It ended without reading everything.
        output = p.stdout.read(MOST + 1)
        if len(output) > MOST:
            stop()
        reader.join()
        p.wait()
        late.cancel()
    return None if stopped else p.returncode, output, errors[0]


def readable(text):
    return text.decode("utf-8", "backslashreplace")


def endless(result):
    """Whether it ran for ever, or until there was no more room."""
    code, _, errors = result
    return code is None or bool(FULL.search(errors)) or (code == STOPPED and b"stopped: " in errors)


# What the compiler makes of `x -= { return 1; y };`, in a debug build of it and otherwise.
VOID = re.compile(rb"CodeGen::FixedSize\(goose::TypeExpr\*\): Assertion `false' failed|declaration of void object")


def refusal(result):
    """The errors that say why a program was refused, if it was. There can be warnings, and
    lists of directories, which depend on where the program is."""
    code, output, errors = result
    if code == REFUSED and not output and not INTERNAL.search(errors):
        return REFUSAL.findall(errors)


def same_ends(result, warnings):
    """The same, if the compiler's warnings before it end their lines as on Windows."""
    others = warnings.replace(b"\n", b"\r\n")
    return (*result[:2], warnings + result[2][len(others):]) if result[2].startswith(others) else result


def difference(this, ours, that, theirs):
    """Where two runs first differ."""
    told = []
    if ours[0] != theirs[0]:
        told.append(", ".join(f"{who}: " + ("it had to be stopped" if r[0] is None else f"exit code {r[0]}") for who, r in ((this, ours), (that, theirs))))
    for what, a, b in zip(("output", "errors"), ours[1:], theirs[1:]):
        a, b = a.splitlines(True), b.splitlines(True)
        at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
        if a != b:
            for who, lines in (this, a), (that, b):
                shown = [ascii(readable(s[:300])) for s in lines[at:at + 4]] or ["nothing more"]
                told.append("\n    ".join([f"{what}, from line {at + 1}, {who}:", *shown]))
    return "\n".join(told)


def compare(args, file, debug):
    """What came of it (same, refused, not covered, too much, without C, different), and the details."""
    flags = ["--stdlib", str(args.stdlib), *(["--debug"] if debug else []), str(file)]
    ways = [args.goose_ir, "run", *flags], [args.goose, f"-O{args.O}", *flags]

    def differ(*two):
        return "different", "\n".join([difference(*two), *map(" ".join, ways)])

    hir = run(args, [args.goose_ir, "print", *flags])
    if hir[0] == NOT_COVERED:
        return "not covered", readable(hir[2]).split(": ")[-1].strip()
    ours, theirs = (same_ends(run(args, w), hir[2]) for w in ways)
    if refusal(hir) and refusal(hir) == refusal(theirs):
        return "refused", readable(hir[2])
    if hir[0] != MADE:
        return differ("by the translation", hir, "by the compiler", theirs)
    again = run(args, [args.goose_ir, "print", "-"], hir[1])
    if again != (MADE, hir[1], b""):
        return differ("print of what was printed", again, "of the program", hir)

    crashed = ours[0] is not None and ours[0] < 0
    if ours != theirs and refusal(theirs) and not crashed and not (ours[0] == MISTAKE and b"mistake: " in ours[2]):
        # After the type checker, the compiler can still refuse a program, and so can the
        # generation of C, which `goose check` leaves out.
        checked = same_ends(run(args, [args.goose, "check", f"-O{args.O}", *flags]), hir[2])
        if checked == theirs or b": codegen: " in theirs[2]:
            return "refused", readable(theirs[2])
    if ours != theirs and debug and args.O != "0" and None not in (ours[0], theirs[0]) and theirs[0] >= 0:
        # With inlining, the compiler may add up what a recursion gives in another
        # order. Then a debug build finds an overflow elsewhere, or none.
        if any(b"error: integer overflow (debug): " in r[2] for r in (ours, theirs)) and b"recursive" in (ROOT / file).read_bytes():
            ways = ways[0], [args.goose, "-O0", *flags]
            theirs = same_ends(run(args, ways[1]), hir[2])
    if (ours[0] is None or ours != theirs) and endless(ours) and endless(theirs):
        # Neither has an end. What they printed until they were stopped has to agree.
        if ours[1].startswith(theirs[1]) or theirs[1].startswith(ours[1]):
            return "too much", readable(ours[2]).strip().split("\n")[-1] or "it had to be stopped"
    if ours[0] == STOPPED and IN_C.search(ours[2]) and not refusal(theirs) and theirs[1].startswith(ours[1]):
        return "in C", ""
    if args.random and ours[0] is None and theirs[1].startswith(ours[1]):
        return "too much", "it had to be stopped"       # What took the compiled program some seconds.
    void = args.random and VOID.search(theirs[2])
    wrong = args.random and Path(file).name.startswith("brings") and ours != theirs and ours[0] != MISTAKE
    if (ours != theirs and not void and not wrong) or crashed:
        return differ("as HIR", ours, "by the compiler", theirs)
    # The compiler's warnings come with the program, and not with its text.
    code, output, errors = run(args, [args.goose_ir, "run", "-"], hir[1])
    if (code, output, hir[2] + errors) != ours:
        return differ("run of what was printed", (code, output, hir[2] + errors), "of the program", ours)
    for how in ["--mir"], ["--some", "1"], ["--some", "2"]:
        code, output, errors = run(args, [args.goose_ir, "run", *how, "-"], hir[1])
        if (code, output, hir[2] + errors) != ours:
            return differ(f"as MIR ({' '.join(how)})", (code, output, hir[2] + errors), "as HIR", ours)
    return "without C" if void else "wrong" if wrong else "same", ""


def mended(args, wrong, file):
    """Whether the compiler gets one of WRONG right. What the checker has wrong only shows in HIR."""
    text, out, code, message = (*wrong, 0, "")[:4] if len(wrong) == 2 else (*wrong, "")[:4]
    if message.startswith("mistake: "):
        return False
    file.write_text(f"fn main() {{ {text} }}\n")
    flags = ["--stdlib", str(args.stdlib), str(file)]
    warned = run(args, [args.goose, "check", *flags])
    right = code, out.encode(), message.replace("a.goose", str(file)).encode()
    got = [run(args, [args.goose, level, *debug, *flags]) for level in ("-O0", "-O1", "-O2") for debug in ((), ("--debug",))]
    return all((*g[:2], g[2].removeprefix(warned[2])) == right for g in got)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose-ir", required=True, type=Path)
    ap.add_argument("--goose", required=True, type=Path)
    ap.add_argument("--stdlib", type=Path, default=ROOT / "stdlib")
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    ap.add_argument("-O", choices="012", default="0", help="the compiler's inlining level (default 0)")
    ap.add_argument("--random", type=int, default=0, metavar="N", help="compare N random programs")
    ap.add_argument("--seed", type=int, default=0, help="the first of them (default 0)")
    ap.add_argument("-v", action="store_true", help="name every program that was compared, or was too much")
    ap.add_argument("files", nargs="*", type=Path)
    args = ap.parse_args()
    if args.random < 0 or (args.random and args.files):
        ap.error("--random takes the number of programs, and no files")
    args.goose_ir, args.goose, args.stdlib = (f.resolve() for f in (args.goose_ir, args.goose, args.stdlib))
    for f in (args.goose_ir, args.goose, args.stdlib, *args.files):
        if not f.exists():
            ap.error(f"there is no {f}")
    args.goose_ir, args.goose = str(args.goose_ir), str(args.goose)
    own, small = HERE / "goose", Path(tempfile.mkdtemp(prefix="goose-ir-")).resolve()
    covered = {(ROOT / f).resolve() for f in (HERE / "covered.txt").read_text().split()}
    everything, right = not args.files and not args.random, []
    with ThreadPoolExecutor(args.jobs) as pool:
        if args.random:
            for seed in range(args.seed, args.seed + args.random):
                brings, shared = seed % 3 > 0, seed % 4 > 1
                (small / f"{'brings' if brings else 'random'}{seed}.goose").write_text(program(seed, brings, shared))
            args.files = [small]
        elif everything:
            for i, text in enumerate(dict.fromkeys(PROGRAMS + WRAPS)):
                (small / f"failure{i}.goose").write_text(text)
            args.files = [ROOT / "test", ROOT / "samples", own, small]
        files = [g for f in args.files for g in (sorted(f.resolve().rglob("*.goose")) if f.is_dir() else [f.resolve()])]
        ours = {f for f in files if own in f.parents or small in f.parents}
        if everything:
            right = [pool.submit(mended, args, w, small / f"wrong{i}.goose") for i, w in enumerate(WRONG)]

        ways, reasons, found, failed = Counter(), Counter(), {}, set()
        # Shorter names, as they are part of what a failure says.
        near = {f: f.relative_to(ROOT) if f.is_relative_to(ROOT) else f for f in files}
        work = [(f, debug, pool.submit(compare, args, near[f], debug)) for f in files for debug in (True, False)]
        for f, debug, done in work:
            way, detail = done.result()
            ways[way] += 1
            found.setdefault(f, set()).add(way)
            if way == "not covered":
                reasons[detail] += 1
            # The checker refuses some of the random ones.
            lacks = f in ours | covered and (way == "not covered" or (way == "refused" and not args.random))
            if lacks or way == "different":
                failed.add(f)
            if f in failed or (way == "too much" and not args.random) or (args.v and way in ("same", "too much")):
                print(f"{way}: {near[f]}{' --debug' if debug else ''}\n{detail}".rstrip(), flush=True)
        right = [w[0] for w, r in zip(WRONG, right) if r.result()]
    if everything:
        for f in sorted(covered - set(files)):
            print(f"there is no {f}, which is in covered.txt")
            failed.add(f)
        for f in files:
            if not found[f] & {"not covered", "refused"} and f not in ours | covered:
                print(f"not in covered.txt: {near[f]}")
    for text in right:
        print(f"in WRONG, but the compiler gets it right: {text}")
    for reason, n in reasons.most_common():
        print(f"{n:6} not covered: {reason}")
    print(", ".join(f"{ways[w]} {w}" for w in ("same", "different", "wrong", "too much", "in C", "without C", "not covered", "refused")))
    compared = ways["same"] + ways["different"] + ways["too much"]
    if not compared:
        print("nothing was compared")
    for f in set(small.iterdir()) - failed:
        f.unlink()
    if any(small.iterdir()):
        print(f"what failed is still in {small}")
    else:
        small.rmdir()
    failed = failed or not compared or ways["wrong"] * 20 > compared
    print("FAILED" if failed else "passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
