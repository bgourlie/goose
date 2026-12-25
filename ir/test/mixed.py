"""Tests goose-with-ir, where the C of some functions comes from HIR:

    python ir/test/mixed.py --goose build/ir/goose-with-ir --goose-ir build/ir/goose-ir

1. The programs in mixed/, with many choices of which functions come from HIR, in each way
   that GOOSE_IR has. Those have to have run, and need as many data stacks as with the old
   generator.
2. The small programs that fail, in failures.py. What each does is known from its HIR.
3. The compiler's tests, samples and benchmarks, as far as they have such a function:
   with all of them from HIR, and with none. printed.txt has their names, and those of
   mixed/, a line for each program. If one is missing, that is a failure, and new ones are
   named. Those that need a package of the library with C or C++ in it are not run, nor are
   those that TinyCC refuses. Times that a program prints are not compared. If it prints something
   else each time, only how it ends counts.
4. With --random N, instead of all that, N random programs, where chance decides.
5. With --native, also instead: the programs of 1 with gcc and clang, optimized or not,
   with and without the checks of a debug build, with sanitizers, and split. Those of 2,
   and those of printed.txt that TinyCC refuses, are each built in one of these ways.

What a program does, how it ends and what it says of a failure has to be the same with
each choice. --write makes printed.txt anew."""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from itertools import combinations
from pathlib import Path

from compare import MADE, NOT_COVERED, difference, endless, readable, refusal, run
from failures import PROGRAMS
from randoms import program

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import toolchain as tc
LIST = HERE / "printed.txt"
RAN = re.compile(rb"^ran: (\S+)\n", re.M)
# In this one, the generator makes a function twice, and only one stays, wherever it comes from.
MERGED = "copies.goose"
DEFINED = re.compile(r"^static \w+ (\w+)\(.*\) \{$", re.M)
# In these, a call that is never reached is left out, and with it the stacks that this function would need.
FEWER = {"never.goose": b"fn given: "}
# What today's generator makes of `x -= { return 1; y };`, in a debug build and otherwise.
VOID = re.compile(rb"CodeGen::FixedSize\(goose::TypeExpr\*\): Assertion `false' failed|declaration of void object")
BUILDING = re.compile(rb"^building the package .*\n", re.M)
THREADS = b"JIT mode does not support threads yet"
TIME = re.compile(rb"\d+(\.\d+)?(?= ?(ns|us|ms|s|sec|seconds)\b)")
# The programs of mixed/. One of them has several files, which only one of can run.
OURS = sorted(f for f in (HERE / "mixed").rglob("*.goose") if "\nfn main()" in f.read_text())


def goose(args, choice, *argv, **env):
    return run(args, [args.goose, *map(str, argv), "--stdlib", args.stdlib], GOOSE_IR=choice, **env)


def timeless(file, result):
    """Without the times that a program prints which reads a clock."""
    reads = re.search(r"\b(time_ns|clock_ns|clock)\(", file.read_text(errors="replace"))
    return (result[0], *(TIME.sub(b"#", part) for part in result[1:])) if reads else result


def functions(args, small, file, choice="all", *flags):
    """The names of the functions in the C of a program, and for each `ir` or why it is not from HIR."""
    log = small / f"{abs(hash((file, choice, flags)))}.log"
    result = goose(args, choice, *flags, "-o", log.with_suffix(".c"), file, GOOSE_IR_LOG=str(log))
    lines = [line.split("\t") for line in log.read_text().splitlines()] if log.exists() else []
    for f in (log, log.with_suffix(".c")):
        f.unlink(missing_ok=True)
    return [(name, what) for name, _, what in lines], result


def choices(names):
    """All that there are, or each by itself and all but each."""
    if len(names) <= 5:
        some = [c for n in range(1, len(names) + 1) for c in combinations(names, n)]
    else:
        some = [(n,) for n in names] + [tuple(o for o in names if o != n) for n in names] + [tuple(names), tuple(names[::2]), tuple(names[1::2])]
    return [",".join(c) for c in some]


def differ(choice, got, want, file, *flags):
    return f"FAIL {file} {' '.join(flags)}\n" + difference(f"GOOSE_IR={choice}", got, "none", want)


def written(args, small, file):
    """A program of mixed/."""
    names = [name for name, what in functions(args, small, file)[0] if what == "ir"]
    if not names:
        return f"FAIL {file}\nnone of it comes from HIR"

    def some(choice, *flags, says="ir"):
        named, made = functions(args, small, file, choice, *flags)
        return [name for name, what in named if what == says] if made[0] == MADE else [readable(made[2])]
    for choice, want in [("none", []), ("chance:7:0", []), ("chance:7:100", names), (f"range:1:{len(names)}", names[1:]),
                         *((f"range:{i}:{i + 1}", [name]) for i, name in enumerate(names))]:
        if (got := some(choice)) != want:
            return f"FAIL {file}\nchosen: {choice}, but these come from HIR: {' '.join(got)}"
    if some("all", "-g") or not set(names) <= set(some("all", "-g", says="-g")):
        return f"FAIL {file}\nsome of it comes from HIR with -g, or there is no C of it"
    stacks = lambda choice: goose(args, choice, "--stacks", "-o", small / f"{file.stem}-{abs(hash(choice))}.c", file)
    for debug in ((), ("--debug",)):
        want = goose(args, "none", *debug, file)
        hir = run(args, [args.goose_ir, "run", "--stdlib", args.stdlib, *debug, str(file)])
        if hir[0] != NOT_COVERED and hir != want:
            return f"FAIL {file}\n" + difference("as HIR", hir, "none", want)
        threads = THREADS in want[2]
        for choice in choices(names):
            got = goose(args, choice, *debug, file, GOOSE_IR_MARK="1")
            ran = {n.decode() for n in RAN.findall(got[2])}
            if not threads and ran != set(choice.split(",")):
                return f"FAIL {file}\nchosen: {choice}, but this ran: {' '.join(sorted(ran))}"
            got = *got[:2], RAN.sub(b"", got[2])
            if got != want:
                return differ(choice, got, want, file, *debug)
    want = stacks("none")
    if want[0] != MADE:
        return f"FAIL {file} --stacks\n{readable(want[2])}"
    if file.name in FEWER:
        lines = want[1].splitlines(True), want[2].splitlines(True)
        want = want[0], *(b"".join(line for line in part if not line.startswith(FEWER[file.name])) for part in lines)
    for choice in choices(names) if file.name not in FEWER else ["all"]:
        got = stacks(choice)
        if got != want:
            return differ(choice, got, want, file, "--stacks")
    if file.name == "fixed.goose":
        # What no output shows: that a T[0] has an element in C, which is copied with it, has
        # a value. And that the other generator does hand over the same array twice.
        c = small / "zero.c"
        goose(args, "all", "-o", c, file)
        body = re.search(r"^static a0_i64 empty_g\([^\n]*\{\n.*?^\}", c.read_text(), re.M | re.S)
        if not body or body[0].count("memset(") != 4:
            return f"FAIL {file}\nthe element of a T[0] has no value in C"
        if not re.search(r"before_g\(&(\w+), 4, &\1\)", c.read_text()):
            return f"FAIL {file}\nno function is handed the same array twice"
    if file.name == "slices.goose":
        # What is wrong without it only with MSVC: that a store through a slice has a pointer of its own.
        c = small / "wide.c"
        goose(args, "all", "-o", c, file)
        body = re.search(r"^static \w+ wide_g\([^\n]*\{\n.*?^\}", c.read_text(), re.M | re.S)
        if not body or not re.search(r"^    (\w+) = [^\n]*d_g\.data[^\n]*;\n(?:[^\n]*\n)*?    \1\[1\] = ", body[0], re.M):
            return f"FAIL {file}\na store through a slice has no pointer of its own"
    if file.name == MERGED:
        made = []
        for choice in ("none", "all"):
            c = small / f"{file.stem}-{choice}.c"
            goose(args, choice, "-o", c, file)
            made.append([name for name in DEFINED.findall(c.read_text()) if re.match("p[io]ng_|twice_", name)])
        if made[0] != made[1] or len(made[0]) != 3:
            return f"FAIL {file}\nnot the same functions: {made}"
    return None


def failing(args, file):
    for debug in ((), ("--debug",)):
        got = goose(args, "all", *debug, file)
        want = run(args, [args.goose_ir, "run", "--stdlib", args.stdlib, *debug, str(file)])
        if got != want:
            return differ("all", got, want, file, *debug)
    return None


def existing(args, small, file):
    """What is wrong or None, the names that come from HIR, why the others do not, and how it was compared."""
    named, made = functions(args, small, file)
    names = [name for name, what in named if what == "ir"]
    wrong = None
    if b"internal error" in made[2]:
        wrong = f"FAIL {file}\n{readable(made[2])}"
    def goes(choice, *debug):
        """Some of them write files where they are. The first to need a package builds it."""
        got = timeless(ROOT / file, goose(args, choice, *debug, ROOT / file, cwd=tempfile.mkdtemp(dir=small)))
        return *got[:2], BUILDING.sub(b"", got[2])
    how = "run"
    if tc.native_imports((ROOT / file).read_text(errors="replace")):
        how = "with a package in C, and not run"
    for debug in ((), ("--debug",)) if names and not wrong and how == "run" else ():
        want, got = goes("none", *debug), goes("all", *debug)
        if THREADS in want[2] and got == want:
            how = "refused by TinyCC, for its threads"
        elif endless(want) and endless(got) and (got[1].startswith(want[1]) or want[1].startswith(got[1])):
            how = "stopped"
        elif got != want:
            # What is where in memory may be in what it prints.
            how = "run, and never print the same"
            if got[0] != want[0] or bool(got[2]) != bool(want[2]) or goes("none", *debug) == want:
                wrong = differ("all", got, want, file, *debug)
    return wrong, names, [what for _, what in named if what != "ir"], how


def by_chance(args, small, seed):
    file = small / f"{seed}.goose"
    file.write_text(program(seed))
    debug = ("--debug",) * (seed % 2)
    want = run(args, [args.goose_ir, "run", "--stdlib", args.stdlib, *debug, str(file)])
    if refusal(want):
        return "refused", 0, None
    named, made = functions(args, small, file)
    void = False
    for choice in ("none", "all", f"chance:{seed}:50", f"chance:{seed + 1}:50"):
        got = goose(args, choice, *debug, file)
        # If it fails without c.h, that is no surprise with it.
        if VOID.search(got[2]) and (void or choice == "none"):
            void = True
            continue
        if got != want and not (endless(got) and endless(want) and (got[1].startswith(want[1]) or want[1].startswith(got[1]))):
            return "different", 0, f"FAIL {file}\n" + difference(f"GOOSE_IR={choice}", got, "as HIR", want)
    return "without C from today's generator" if void else "same", sum(what == "ir" for _, what in named), None


def native(args, small, pool):
    """Each kind of build has the programs of mixed/, and a part of those that fail. Many
    programs are in one executable."""
    os.environ["GOOSE_HOME"] = str(small / "home")
    tc.use_sanitizer_suppressions()
    kinds = [(cc, *how) for cc in tc.find_ccs().values() for how in ((0, ("GS_DEBUG=1",), ()), (2, (), ()), (2, ("GS_DEBUG=1",), ()))]
    if tc.find_clang_c():
        kinds.append((tc.find_clang_c(), 1, ("GS_DEBUG=1",), tc.SANITIZER_FLAGS))
    print("compilers:", ", ".join(sorted({k[0].desc for k in kinds})), flush=True)
    others = []
    # An optimizing C compiler makes a loop without an end of a recursion without one.
    for i, text in enumerate(t for t in dict.fromkeys(PROGRAMS) if "recursive" not in t):
        others.append(small / f"failure{i}.goose")
        others[-1].write_text(text)
    threads = [ROOT / line.split()[0] for line in LIST.read_text().splitlines()]
    threads = [f for f in threads if f not in OURS and "thread" in f.read_text() and not tc.native_imports(f.read_text())]
    refused = list(pool.map(lambda f: THREADS in goose(args, "none", f, cwd=tempfile.mkdtemp(dir=small))[2], threads))
    others += [f for f, r in zip(threads, refused) if r]
    sets = [[(f, ("none", "all", "chance:1:50", "chance:2:50")) for f in OURS]] + [[(f, ("none", "all")) for f in others[k::len(kinds)]] for k in range(len(kinds))]
    c = lambda file, choice: small / f"{file.stem}-{choice.replace(':', '_')}.c"
    made = list(pool.map(lambda w: (w, goose(args, w[1], "-o", c(*w), w[0])), [(f, choice) for s in sets for f, some in s for choice in some]))
    bad = [f"FAIL {file} GOOSE_IR={choice}\nno C of it: {readable(m[2])}" for (file, choice), m in made if m[0] != MADE]
    if bad:
        return bad
    runtime = tc.GooseRuntime(args.goose, small / "runtime")
    for k in kinds:
        runtime.object(k[0], opt=k[1], defines=k[2], extra=k[3])

    def build(job):
        """What each of some programs does with one choice. An exported function can be only once in an executable."""
        (cc, opt, defines, extra), part, choice, exe = job
        ok, said = cc.compile_programs([c(f, choice) for f in part], exe, opt=opt, defines=defines, extra=extra, runtime=runtime, warn="none", strict_decls=True)
        if not ok:
            return said[:3000]
        done = [timeless(f, run(args, [str(exe), str(i)], cwd=tempfile.mkdtemp(dir=small))) for i, f in enumerate(part)]
        exe.unlink()
        return done
    jobs = []
    for k, kind in enumerate(kinds):
        for part in [sets[0]] + [sets[k + 1][i:i + 20] for i in range(0, len(sets[k + 1]), 20)]:
            jobs += [(kind, [f for f, _ in part], choice, small / f"{len(jobs) + i}.exe") for i, choice in enumerate(part[0][1])]
    for ((cc, opt, defines, extra), part, choice, _), done in zip(jobs, pool.map(build, jobs)):
        how = cc.name, f"-O{opt}", *defines, *extra
        failed = isinstance(done, list) and [f for f, (code, _, errors) in zip(part, done) if code is None or tc.sanitizer_failure(readable(errors))]
        if failed:
            bad.append(f"FAIL {failed[0]} and {len(failed) - 1} more, GOOSE_IR={choice} {' '.join(how)}\nstopped, or found wrong by a sanitizer")
        elif isinstance(done, str):
            bad.append(f"FAIL {part[0]} and others, GOOSE_IR={choice} {' '.join(how)}\n{done}")
        elif choice == "none":
            want = done
            # This one has not run before.
            bad += [f"FAIL {f} {' '.join(how)}\n{readable(g[2])}" for f, g in zip(part, done) if f.name == "threads.goose" and g != (0, b"done 60\n", b"")]
        else:
            bad += [differ(choice, g, w, f, *how) for f, g, w in zip(part, done, want) if g != w]

    def split(file):
        got = []
        for choice in ("none", "all"):
            exe = small / f"{file.stem}-{choice}.exe"
            made = goose(args, choice, "build", "--split", 3, "-o", exe, file)
            if made[0] != MADE:
                return f"FAIL {file} GOOSE_IR={choice} --split 3\n{readable(made[2])}"
            got.append(run(args, [str(exe)]))
        return None if got[0] == got[1] else differ("all", got[1], got[0], file, "--split 3")
    bad += filter(None, pool.map(split, OURS))
    print(f"{len(OURS)} programs, each built in {len(kinds)} ways, and {len(others)} that are built in one, {sum(refused)} of them with threads")
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose", required=True, type=Path, help="goose-with-ir")
    ap.add_argument("--goose-ir", required=True, type=Path)
    ap.add_argument("--stdlib", type=Path, default=ROOT / "stdlib")
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    ap.add_argument("--random", type=int, default=0, metavar="N")
    ap.add_argument("--seed", type=int, default=0, help="of the first random program (default 0)")
    ap.add_argument("--native", action="store_true")
    ap.add_argument("--write", action="store_true", help="write printed.txt anew")
    args = ap.parse_args()
    args.goose, args.goose_ir, args.stdlib = (str(f.resolve()) for f in (args.goose, args.goose_ir, args.stdlib))
    bad, reasons = [], Counter()
    with tempfile.TemporaryDirectory(prefix="goose-mixed-") as small, ThreadPoolExecutor(args.jobs) as pool:
        small = Path(small)
        if args.native:
            bad = native(args, small, pool)
        elif args.random:
            results = list(pool.map(lambda s: by_chance(args, small, s), range(args.seed, args.seed + args.random)))
            bad = [r[2] for r in results if r[2]]
            print(", ".join(f"{n} {what}" for what, n in Counter(r[0] for r in results).items()), f"with {sum(r[1] for r in results)} functions from HIR")
        else:
            files = []
            for i, text in enumerate(dict.fromkeys(PROGRAMS)):
                files.append(small / f"failure{i}.goose")
                files[-1].write_text(text)
            first = pool.map(lambda f: written(args, small, f), OURS)
            second = pool.map(lambda f: failing(args, f), files)
            known = [f.relative_to(ROOT) for d in ("test", "samples", "bench/goose", "ir/test/mixed") for f in sorted((ROOT / d).rglob("*.goose"))]
            third = list(pool.map(lambda f: existing(args, small, f), known))
            bad = [*filter(None, first), *filter(None, second), *(r[0] for r in third if r[0])]
            printed = {f.as_posix(): names for f, (_, names, *_) in zip(known, third) if names}
            for _, _, why, _ in third:
                reasons.update(re.sub(r"\b(type|that|an) .*", r"\1 …", w) for w in why)
            if args.write:
                LIST.write_text("".join(" ".join([f, *names]) + "\n" for f, names in printed.items()), newline="\n")
            else:
                for line in LIST.read_text().splitlines():
                    file, *names = line.split()
                    if lost := set(names) - set(printed.get(file, ())):
                        bad.append(f"FAIL {file}\nnot from HIR any more: {' '.join(sorted(lost))}")
                    printed[file] = [n for n in printed.get(file, ()) if n not in names]
                for f, names in printed.items():
                    if names:
                        print(f"not in printed.txt: {f}: {' '.join(names)}")
            for reason, n in reasons.most_common():
                print(f"{n:6} {reason}")
            made = [r for r in third if r[1]]
            print(f"{sum(len(r[1]) for r in made)} functions come from HIR, in {len(made)} programs:")
            for how, n in Counter(r[3] for r in made).most_common():
                print(f"{n:6} {how}, with {sum(len(r[1]) for r in made if r[3] == how)} functions")
    print("\n".join(bad))
    print(f"{len(bad)} FAILED" if bad else "passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
