"""Makes HIR of each function by itself, in all of the compiler's tests, samples and
benchmarks, and in goose/ and single/ beside this, for as far as it is covered:

    python ir/test/functions.py --goose-ir build/ir/goose-ir

The verifier may find nothing in it, and it has to be the same when it was printed and
read. A program that is covered as a whole has the same HIR both ways, but for what follows
from functions that are only called where the program never gets: there are more of them,
the module can lack some, and what those call is exported.

functions.txt has the names of all functions that are covered, a line for each program.
If one is missing, that is a failure, and new ones are named. --write makes it anew.
With files or folders, only those are looked at, and functions.txt is not."""
import argparse
import os
import re
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
LIST = HERE / "functions.txt"


def goose_ir(args, *argv, text=None):
    r = subprocess.run([args.goose_ir, *argv], input=text, capture_output=True, timeout=120, cwd=ROOT)
    return r.returncode, r.stdout.replace(b"\r\n", b"\n"), r.stderr.decode(errors="replace").replace("\r\n", "\n")


def split(text):
    """The text of each function, by its name, and before them that of the module's head."""
    head, *functions = re.split(rb"\n\n(?=(?:export )?(?:declare )?fn )", text.rstrip(b"\n"))
    return [("", head)] + [(re.match(rb"(?:export )?(?:declare )?fn ([^(]*)", f)[1].decode(), f) for f in functions]


def look(args, file):
    """What is wrong or None, the names of the functions that are covered, and why the others are not."""
    how = ("--stdlib", str(args.stdlib), str(file))
    code, text, err = goose_ir(args, "print", "--functions", *how)
    if code:
        return (None if code == 1 and "internal error" not in err else f"exit code {code}: {err}"), None, []
    # As it was made, and as it is read.
    for given, what in ((("--functions", *how), None), (("-",), text)):
        got = goose_ir(args, "verify", *given, text=what)
        if got[:2] != (0, b"") or (what and got[2]):
            return f"the verifier: exit code {got[0]}: {got[1].decode()}{got[2]}", None, []
    if goose_ir(args, "print", "-", text=text) != (0, text, ""):
        return "it is not the same once it was printed and read", None, []
    functions = split(text)
    names = [name for name, body in functions[1:] if not re.match(rb"(?:export )?declare ", body)]
    code, listed, err = goose_ir(args, "functions", *how)
    reasons = [s.split(": not covered: ")[1].split(": ", 1)[1] for s in listed.decode().splitlines() if ": not covered: " in s]
    if code or len(listed.splitlines()) != len(names) + len(reasons):
        return f"it lists other functions than it makes: {listed.decode()}", None, []
    code, whole, err = goose_ir(args, "print", *how)
    if code not in (0, 4):
        return f"as a whole: exit code {code}: {err}", None, []
    if not code:
        whole = split(whole)
        (_, head), (_, wholehead) = functions[0], whole[0]
        # The files are numbered as they are met.
        same = head.replace(b" lacks functions\n", b"\n", 1).startswith(wholehead) and len(functions) >= len(whole)
        if not same or any(body not in (b, b"export " + b) for (_, body), (_, b) in zip(functions[1:], whole[1:])):
            return "it is not what the program is as a whole", None, []
    return None, names, reasons


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose-ir", required=True, type=Path)
    ap.add_argument("--stdlib", type=Path, default=ROOT / "stdlib")
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    ap.add_argument("--write", action="store_true", help="write functions.txt anew")
    ap.add_argument("files", nargs="*", type=Path)
    args = ap.parse_args()
    if args.write and args.files:
        ap.error("--write is for all programs")
    args.goose_ir, args.stdlib = args.goose_ir.resolve(), args.stdlib.resolve()
    files = [g for f in [f.resolve() for f in args.files] or [ROOT / "test", ROOT / "samples", ROOT / "bench" / "goose", HERE / "goose", HERE / "single"]
             for g in (sorted(f.rglob("*.goose")) if f.is_dir() else [f])]
    near = [f.relative_to(ROOT).as_posix() if f.is_relative_to(ROOT) else f.as_posix() for f in files]
    with ThreadPoolExecutor(args.jobs) as pool:
        results = list(pool.map(lambda f: look(args, f), near))

    failed, reasons, covered = 0, Counter(), {}
    for file, (wrong, names, why) in zip(near, results):
        if wrong:
            failed += 1
            print(f"FAIL {file}\n     {wrong}")
        reasons.update(why)
        if names is not None:
            covered[file] = names
    if args.write:
        LIST.write_text("".join(" ".join([f, *names]) + "\n" for f, names in covered.items() if names), newline="\n")
    elif not args.files:
        for line in LIST.read_text().splitlines():
            file, *names = line.split()
            lost = set(names) - set(covered.get(file, ()))
            if lost:
                failed += 1
                print(f"FAIL {file}\n     not covered any more: {' '.join(sorted(lost))}" if file in covered else f"FAIL there is no HIR of {file}")
            covered[file] = [n for n in covered.get(file, ()) if n not in names]
        new = {f: names for f, names in covered.items() if names}
        for f, names in new.items():
            print(f"not in functions.txt: {f}: {' '.join(names)}")
    for reason, n in reasons.most_common():
        print(f"{n:6} not covered: {reason}")
    made = [names for _, names, _ in results if names is not None]
    print(f"{sum(map(len, made))} functions of {sum(map(len, made)) + sum(reasons.values())} are covered, in {sum(map(bool, made))} programs of {len(made)}")
    print("FAILED" if failed or not made else "passed")
    return 1 if failed or not made else 0


if __name__ == "__main__":
    sys.exit(main())
