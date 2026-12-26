"""Tests the table of operations (hir.h), as far as it says what they do:

    python ir/test/does.py --goose-ir build/ir/goose-ir [--jobs N] [--only OP] [--verbose]

It leaves out one letter, route or flag of the table at a time, with `goose-ir --table`, and goes through
small programs until the interpreter says that an operation has done what the table does not say. That has
to be so for each of them. What the table says without need is not found like that: mostly a pass only does less
then than it could. EXACT has those where it would do something wrong. That an operation compiles does not mean
that it is in the table as it should be, only that what is there fits its operands.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import leading
import leads
import runs
import shared

HERE = Path(__file__).resolve().parent

# What a pass would do wrong if the table said more: these are as they are, and nothing else.
EXACT = {
    "ref": (".", "&0>%"),                   # It does not read what it leads to, which may have no contents yet.
    "store": ("w .", "1>0"),                # What was there does not matter.
    "slice": ("n . . .", "[0>%"),
    "for ref": ("n", "[0>%"),               # No element is read.
    "move": ("+ rn", "*[1>0"),              # The array that it moves is still there.
    "build init": ("w+", ""),
}
UNTOLD, UNFOUND = "which the table does not say", "was not found"
WAYS = [("run", "--leads"), ("run", "--mir"), ("run", "--mir", "--copied")]
MOST = 150          # So many programs that have an operation are tried, the smallest.


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose-ir", required=True, type=Path)
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    ap.add_argument("--only", help="only changes of this operation")
    ap.add_argument("--verbose", action="store_true", help="say of each change what has noticed it")
    args = ap.parse_args()
    exe = str(args.goose_ir.resolve())

    def ir(*how):
        try:
            r = subprocess.run([exe, *how], capture_output=True, timeout=20)
        except subprocess.TimeoutExpired:
            return "it does not end", ""
        return r.stdout.decode(errors="replace"), r.stderr.decode(errors="replace")

    def whole(text):
        return runs.module(text)

    texts = [whole(text) for text, *_ in runs.RESULTS] + [whole(text) for text in runs.CLAIMS] + [whole(text) for text, *_ in runs.MISTAKES]
    texts += [whole(text) for text, *_ in shared.RESULTS + shared.MISTAKES]
    texts += [leading.HEAD + text.lstrip() for _, text in leads.EXAMPLES if "local @" in text]
    texts += [p.read_text() for p in sorted((HERE / "programs").glob("*.hir"))]
    texts = list(dict.fromkeys(texts))
    common = set(re.findall(r"^fn (\w+)", runs.OTHERS, re.M))

    changes, inexact = [], 0
    for line in ir("ops", "--all")[0].splitlines():
        name, _, flags, does, routes = line.split("|")
        if EXACT.pop(name, (does, routes)) != (does, routes):
            print(f"{name}: FAIL, the table says {does!r} and {routes!r} of it")
            inexact += 1
        changes += [(name, f"{i} -{c}") for i, letters in enumerate(does.split(" ")) for c in letters if c != "."]
        changes += [(name, f"route -{route}") for route in routes.split()]
        changes += [(name, f"flag -{flag}") for flag in flags if flag in "AIVTO"]
    changes = [c for c in changes if args.only in (None, c[0])]

    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(args.jobs) as pool:
        files = []
        for i, text in enumerate(texts):
            files.append(str(Path(folder) / f"{i}.hir"))
            Path(files[-1]).write_text(text)

        def own(file):
            """What of a program, as HIR and as MIR, is not there in each of them."""
            parts = re.split(r"\n(?=(?:start |export |extern |declare )?(?:mir )?fn )", ir("print", file)[0] + "\n" + ir("mir", file)[0])
            return re.sub(r'"[^"\n]*"', "", "\n".join(p for p in parts if not (f := re.match(r"(?:mir )?fn (\w+)", p)) or f[1] not in common))
        of = dict(zip(files, pool.map(own, files)))
        having = {name: sorted((f for f in files if re.search(rf"(^|[ {{]){re.escape(name)}\b", of[f], re.M)), key=lambda f: len(of[f]))[:MOST] for name in {c[0] for c in changes}}

        def notice(change):
            name, what = change
            # That there is a new reference to what is here shows by itself, before it is asked where that leads.
            words = (UNTOLD,) if re.match(r"route -[&[]", what) else (UNTOLD, UNFOUND)
            for file in having[name]:
                for way in WAYS:
                    said = ir("--table", f"{name} {what}", *way, file)[1].strip()
                    if any(w in said for w in words):
                        return f"{' '.join(way)}: {said.splitlines()[0]}"
            return None

        results = list(pool.map(notice, changes))
    failed = inexact + len(EXACT)
    for (name, what), result in zip(changes, results):
        if result is None or args.verbose:
            print(f"{name} {what}: {result or 'FAIL, nothing has noticed it in ' + str(len(having[name])) + ' programs'}")
        failed += result is None
    print(f"{len(texts)} programs, {len(changes) - sum(r is None for r in results)} passed, {failed} failed")
    return 1 if failed or not changes else 0


if __name__ == "__main__":
    sys.exit(main())
