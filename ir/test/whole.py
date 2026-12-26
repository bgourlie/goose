"""Tests goose-ir c, which makes C of a whole program from its module alone:

    python ir/test/whole.py --goose-ir build/ir/goose-ir --goose build/goose

1. The programs of test/, samples/, bench/ and beside this, in debug and in release builds. Each is made into HIR,
   and that as text into C. The C from the program itself has to be the same. Several programs are built into one
   executable, half of them with gcc and half with clang, optimized, and with a look at whether the top of each data
   stack is where the array ends that was built there (GS_CHECK_TOPS). Each has to print the same as in the
   interpreter, and to end like that. Those of bench/ and speed/ would take it too long, and it cannot call
   C: they have to do what the compiler makes of them.
2. The HIR texts of runs.py and of programs/.
3. What there is no C for: with the reason, which has to be one of REFUSED, and the same for a program and its text.
4. What the compiler refuses, this refuses with the same words, also what it finds only after the type checker.
5. The libraries of libraries.py, which a program in C starts: also in the interpreter, and as the compiler makes them.

whole.txt has the programs that there is C of, and how often each reason is given for that there is none. It has to
be the same; --write makes it anew. With --random N, instead of all that, N random programs. --native: also not
optimized, with sanitizers, and with the runtime in the same file."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import libraries
import runs
import shared
from compare import IN_C, MADE, NOT_COVERED, REFUSED as SAID_NO, difference, endless, readable, run
from failures import OTHERWISE, PROGRAMS, WRAPS
from mixed import RESERVE, ROOMS, roomy
from randoms import program

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import toolchain as tc
LIST = HERE / "whole.txt"
# Why there may be no C of a module, without the names in it.
REFUSED = [r"\S+ is exported", r"\S+ has no body here", r"some of the program's functions are not in the module", r"what the program does before main is not in the module",
           r"there is no main", r"a type has more than 2\^48 bytes", r"\S+: (a value|storage|a result) of type a large array", r"\S+: a call into an array of a fixed size",
           r"the program needs (102[5-9]|10[3-9]\d|1[1-9]\d\d|[2-9]\d{3}|\d{5,}) data stacks at once",
           r"\S+ stays HIR: (a result that may be complete when (it is given up|its return is left)|blocks nested too deeply, with what the exits do|a return that writes to what it leaves"
           r"|an array that goes on being built when it is given up further in|a return that can be left for the one around it|an array on a data stack while the function calls itself)"]
BENCHMARK = re.compile(r"/(bench|speed)/")
# What the compiler says besides what is wrong. And how a limit is reached, and so where, depends on what the compiler was built with.
# And git says how long it has tried where there is no network.
BESIDES = re.compile(rb"^(fetching|building) the package .*\n|^ *\^~*\n| after \d+ ms", re.M)
REFUSES = "refused by the compiler"
# A package of this has C of its own, which would have to be built and linked, too.
WITH_MORE = {"test/packages/pkg_cmake_lib.goose"}
LIBRARIES = libraries.LIBRARIES + libraries.MISUSES + libraries.OURS + libraries.HOSTS
TOGETHER = 16           # So many programs are in one executable.
# Reading a clock, or where something is in memory. Of these only the exit code is compared.
CHANGES = re.compile(r"\b(time_ns|clock_ns|clock|args(?=\(\))|getenv|hardware_threads)\(")


def modules(args, small):
    """Each module as text: its name, whether it is in the list, the text, and what a program was that it was made from."""
    files = [(f, f.relative_to(ROOT).as_posix()) for d in ("test", "samples", "bench", "ir/test") for f in sorted((ROOT / d).rglob("*.goose"))]
    files = [f for f in files if f[1] not in WITH_MORE]
    for i, text in enumerate(dict.fromkeys(PROGRAMS + WRAPS + OTHERWISE)):
        files.append((small / f"failure{i}.goose", None))
        files[-1][0].write_text(text)
    for file, name in files:
        yield str(file), name, ()
    if args.random:
        return
    texts = [(f.name, f.read_text()) for f in sorted((HERE / "programs").glob("*.hir"))]
    texts += [(f"runs.py: {t[0]}", runs.module(t[0])) for t in runs.RESULTS + shared.RESULTS]
    for i, (name, text) in enumerate(texts):
        file = small / f"text{i}.hir"
        file.write_text(text)
        yield str(file), None, (name,)


# Modules that there is no C of, and why: what the programs do not show, or only by how many there are.
NONE = [
    ("module debug lacks start\nfn main() { return }", "what the program does before main is not in the module"),
    ("module debug lacks functions\nfn main() { return }", "some of the program's functions are not in the module"),
    ("module debug\nfn main() { return }\ndeclare fn f()", "f has no body here"),
    ("module debug\nfn main() { return }\nexport fn f() { return }", "f is exported"),
    ("module debug\nfn f() { return }", "there is no main"),
    ("module debug\nfn main() { return }\nexport \"add_fn1\" fn f() { return }", "C has something called add_fn1, which is a name of the program's own"),
    ("module debug\nextern fn f() = \"n_gl0\"\nfn main() { return }", "C has something called n_gl0, which is a name of the program's own"),
    ("module debug\nfn main() { if false { local @a: i64[4294967296][65536]&[1] %r = load @a[0:i64 < 1:i64] } return }", "a type has more than 2^48 bytes"),
    ("module debug\nmir fn main() { local @a: i64[>..] take 1024, @a build init @a as $a { } give @a return }", "the program needs 1025 data stacks at once"),
    ("module debug\nfile 0 \"a.goose\"\nmir fn main() { call f() free 1000 !1 return }\nmir fn f() { print 24 as $t { } return }", "the program needs 1025 data stacks at once"),
]
# And what has to be in the C of others.
SAID = [
    ("module debug\nfile 0 \"a.goose\"\nfn main() { call f(1:i64) !1 return }\ncheckfree fn f(%i: i64) { check.bounds %i, 2:i64 !1 if true { check.slice 0:i64, %i, 2:i64 !1 } else { } check.assert true !1 return }",
     "// checkfree, with 2 checks of an index or a slice that nothing has removed yet\nstatic void f_fn1("),
    ("module debug\nfile 0 \"a.goose\"\nfn main() { call f(1:i64) !1 return }\ncheckfree fn f(%i: i64) { check.pop %i !1 return }", "}\n\nstatic void f_fn1("),
    ("module debug\nfile 0 \"a.goose\"\nextern pure fn p(%x: i32) -> i32 = \"abs\"\nfn main() { %x = call p(1:i32) !1 return }", "\nGS_PURE gs_i32 abs(gs_i32);\n"),
    # The runtime has something with this before a parenthesis, but no such function.
    ("module debug\nfile 0 \"a.goose\"\nextern fn p(%x: i32) -> i32 = \"pack\"\nfn main() { %x = call p(1:i32) !1 return }", "\ngs_i32 pack(gs_i32);\n"),
    ("module debug\nfile 0 \"a.goose\"\nextern fn p(%x: i32) -> i32 = \"abs\"\nfn main() { %x = call p(1:i32) !1 return }", "\ngs_i32 abs(gs_i32);\n"),
    # With some options, that would be a backslash.
    ("module debug\nfn main() { print as $t { render $t, \"what??/\" } return }", '"what?\\?/"'),
]


def small_ones(args, small):
    """What is wrong with NONE and SAID."""
    file = small / "one.hir"
    for text, wanted in NONE + SAID:
        file.write_text(text + "\n")
        code, c, errors = run(args, [args.goose_ir, "c", str(file)])
        if (code, c, readable(errors)) != (NOT_COVERED, b"", f"not covered: {wanted}\n") if (text, wanted) in NONE else code != MADE or wanted not in c.decode():
            yield f"FAIL {text}\nit has to have or say: {wanted}\nexit code {code}: {readable(errors)}"


def no_exports(args, small):
    """What is wrong if C has nothing to call."""
    (small / "only.hir").write_text("module debug\nfn main() { return }\n")
    got = run(args, [args.goose_ir, "c", "--header", str(small / "only.h"), str(small / "only.hir")])
    return [] if got == (NOT_COVERED, b"", b"not covered: there is nothing that C can call\n") and not (small / "only.h").exists() else [f"FAIL a program for C without anything to call: {got}"]


def host(header, calls):
    """A program in C that makes these calls and prints what they give."""
    gives = {name: kind for kind, name in re.findall(r"^(\w+) (\w+)\(", header, re.M)}
    text = ""
    for call in calls:
        call = re.sub(r"\d{19,}", r"\g<0>ULL", call)
        if call == "AGAIN":
            text += "    goose_exit();\n    goose_init(argc, argv);\n"
        elif call[0] == "!":
            text += f"    {call[1:]};\n"
        else:
            text += '    printf("%llu\\n", (unsigned long long)' if gives[call.split("(")[0]].endswith("u64") else '    printf("%lld\\n", (long long)'
            text += f"{call});\n"
    return text


def library(args, small, runtime, nth, cc, extra):
    """What is wrong with one of the libraries."""
    source, calls, *want = LIBRARIES[nth]
    here = small / f"library{nth}-{cc.name}{len(extra)}"
    here.mkdir()
    (here / "a.goose").write_text(source)
    code, output, errors = run(args, [args.goose_ir, "c", "--header", "a.h", "a.goose"], cwd=here)
    if code != MADE:
        return f"exit code {code}: {readable(errors)}"
    (here / "ours.c").write_bytes(output)
    header = (here / "a.h").read_text()
    back = more = ""
    if nth >= len(LIBRARIES) - len(libraries.HOSTS):
        body, more, want = f"    {calls}\n", libraries.IN_C, (0, want[0], "")
    elif isinstance(calls, str):
        body, back, want = f"    {calls}\n", want[0], (1, "", f"goose runtime error: {want[1]}\n")
    else:
        body = f"    goose_init(argc, argv);\n{host(header, calls)}    goose_exit();\n"
        end = want[1] or 0
        want = (1, want[0], end) if isinstance(end, str) else (end, want[0], "")
        if "AGAIN" not in calls:
            for how in (), ("--mir",), ("--leads",):
                got = run(args, [args.goose_ir, "run", *how, *(a for c in calls for a in ("--call", c.strip("!"))), "a.goose"], cwd=here)
                if (got[0], *map(readable, got[1:])) != want:
                    return f"the interpreter {' '.join(how)}: {got}"
    (here / "host.c").write_text(f'#include "a.h"\n#include <stdbool.h>\n#include <stdint.h>\n#include <stdio.h>\n{more}void back(void) {{ {back} }}\nint main(int argc, char **argv) {{\n{body}    return 0;\n}}\n')
    theirs = run(args, [args.goose, "--header", "b.h", "-o", "theirs.c", "a.goose"], cwd=here)
    if theirs[0] != MADE:
        return f"the compiler: {theirs}"
    # A program in C++ can include the header as well, and calls the same.
    names = re.findall(r"^\w+ (\w+)\(", header, re.M)
    (here / "in.cpp").write_text('#include "a.h"\n' + "".join(f"auto of_{name} = {name};\n" for name in names))
    if plus := shutil.which({"clang": "clang++", "gcc": "g++"}.get(cc.name, "c++")):
        code, _, said = run(args, [plus, "-c", "in.cpp", "-o", "in.o"], cwd=here)
        if code or not names:
            return f"the header in C++: {readable(said)[:3000]}"
        known = readable(run(args, ["nm", "in.o"], cwd=here)[1]) if shutil.which("nm") else ""
        if known and (other := [name for name in names if f" U {name}\n" not in known]):
            return f"C++ calls these something else: {other}"
    for c in ["ours.c"] + ["theirs.c"] * (nth not in range(len(libraries.LIBRARIES + libraries.MISUSES), len(LIBRARIES) - len(libraries.HOSTS))):
        exe = here / "a.exe"
        ok, said = cc.compile([here / c, here / "host.c"], exe, opt=1, extra=extra, runtime=runtime, warn="none", strict_decls=True)
        if not ok:
            return said[:3000]
        got = run(args, [str(exe)], cwd=here)
        if (got[0], *map(readable, got[1:])) != want:
            return f"{c}: {got}, and not {want}"


def rooms(args, small, cc, runtime):
    """What is wrong where a function needs more of a data stack than it has, or as much."""
    files, texts, wanted = [], *zip(*(roomy(*r) for r in ROOMS))
    for i, text in enumerate(texts):
        source, file = small / f"room{i}.goose", small / f"room{i}.c"
        source.write_text(text)
        file.write_bytes(run(args, [args.goose_ir, "c", "--stdlib", args.stdlib, str(source)])[1])
        files.append(file)
    exe = small / f"rooms-{cc.name}.exe"
    ok, said = cc.compile_programs(files, exe, opt=1, defines=(f"GS_STACK_RESERVE={RESERVE}",), runtime=runtime, warn="none", strict_decls=True)
    if not ok:
        yield f"FAIL the programs that need room, {cc.name}\n{said[:3000]}"
        return
    for i, (text, want) in enumerate(zip(texts, wanted)):
        got = run(args, [str(exe), str(i)])
        if (*got[:2], got[2][:len(want[2])]) != want:
            yield f"FAIL {text}, {cc.name}\n" + difference("the C", got, "what it has to do", want)


def make(args, small, nth, file, name, debug):
    """The C and what it has to do, or a reason for that there is none, or what is wrong."""
    of = [*debug, "--stdlib", args.stdlib, file] if file.endswith(".goose") else [file]
    named = f"{file} {' '.join(debug)}"
    if file.endswith(".goose"):
        again = run(args, [args.goose_ir, "c", *of])
        theirs = run(args, [args.goose, *of, "-o", str(small / f"{nth}.theirs.c")])
        if (again[0] == SAID_NO) != (theirs[0] != MADE) or (again[0] == SAID_NO and BESIDES.sub(b"", again[2]) != BESIDES.sub(b"", theirs[2])):
            return named, name, None, None, f"FAIL {named}\n" + difference("goose-ir c", again, "the compiler", theirs)
        (small / f"{nth}.theirs.c").unlink(missing_ok=True)
        hir = run(args, [args.goose_ir, "print", *of])
        if again[0] == SAID_NO:
            return named, name, None, None, REFUSES + (", after the type checker" if hir[0] != SAID_NO else "")
        if hir[0] == NOT_COVERED:
            said = [readable(e).split("\n")[-2:] for e in (again[2], hir[2])]
            return named, name, None, None, "no HIR" if (again[0], said[0]) == (NOT_COVERED, said[1]) else f"FAIL {named}\n" + difference("goose-ir c", again, "goose-ir print", hir)
        text = small / f"{nth}.hir"
        text.write_bytes(hir[1])
    else:
        text = Path(file)
    code, c, errors = run(args, [args.goose_ir, "c", str(text)])
    # The warnings are the compiler's.
    if file.endswith(".goose") and (again[:2] != (code, c) or (code == NOT_COVERED and not again[2].endswith(errors))):
        return named, name, None, None, f"FAIL {named}\nthe C from the program is not the C from its text\n{readable(again[2])[-600:]}\n{readable(errors)[-600:]}"
    if code == NOT_COVERED:
        why = readable(errors).strip().split("\n")[-1].removeprefix("not covered: ")
        return named, name, None, None, why if any(re.fullmatch(r, why) for r in REFUSED) else f"FAIL {named}\nthis is no reason of the list: {why}"
    if code != MADE:
        return named, name, None, None, f"FAIL {named}\nexit code {code}: {readable(errors)}"
    if args.native:
        # The runtime's functions are the same, but in the same file.
        alone = run(args, [args.goose_ir, "c", "--standalone", str(text)])
        (small / f"{nth}.alone.c").write_bytes(alone[1])
    want = run(args, [args.goose, *of])[:2] if BENCHMARK.search(file) else run(args, [args.goose_ir, "run", "--mir", str(text)])
    if len(want) == 3 and IN_C.search(want[2]):
        want = run(args, [args.goose, *of])[:2]
    path = small / f"{nth}.c"
    path.write_bytes(c)
    return named, name, path, want, None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose-ir", required=True, type=Path)
    ap.add_argument("--goose", required=True, type=Path, help="for its runtime, and what the benchmarks print")
    ap.add_argument("--stdlib", type=Path, default=ROOT / "stdlib")
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    ap.add_argument("--random", type=int, default=0, metavar="N")
    ap.add_argument("--seed", type=int, default=0, help="of the first random program (default 0)")
    ap.add_argument("--native", action="store_true")
    ap.add_argument("--write", action="store_true", help="write whole.txt anew")
    args = ap.parse_args()
    if args.write and args.random:
        ap.error("random programs are not in whole.txt")
    args.goose_ir, args.goose, args.stdlib = (str(f.resolve()) for f in (args.goose_ir, args.goose, args.stdlib))
    tc.use_sanitizer_suppressions()
    found = tc.find_ccs()
    kinds = [(cc, 1, ("GS_CHECK_TOPS=1",), (), True) for cc in found.values()]
    if args.native:
        kinds += [(cc, how, (), (), True) for cc in found.values() for how in (0, 2)] + [(cc, 0, (), (), False) for cc in found.values()]
        if tc.find_clang_c():
            kinds.append((tc.find_clang_c(), 1, ("GS_CHECK_TOPS=1",), tc.SANITIZER_FLAGS, True))
    bad, reasons, whole, done = [], Counter(), {}, Counter()
    with tempfile.TemporaryDirectory(prefix="goose-whole-") as small, ThreadPoolExecutor(args.jobs) as pool:
        small = Path(small)
        os.environ["GOOSE_HOME"] = str(small / "home")
        bad += small_ones(args, small)
        bad += no_exports(args, small)
        if args.random:
            jobs = []
            for seed in range(args.seed, args.seed + args.random):
                file = small / f"random{seed}.goose"
                file.write_text(program(seed, seed % 3 > 0, seed % 4 > 1))
                jobs.append((str(file), None, ("--debug",) if seed % 2 else ()))
        else:
            jobs = list(modules(args, small))
        made = list(pool.map(lambda j: make(args, small, j[0], *j[1]), enumerate(jobs)))
        # What is no program is none in a debug build either.
        again = [(f, name, ("--debug",)) for (f, name, _), m in zip(jobs, made) if f.endswith(".goose") and not args.random and m[4] != REFUSES]
        made += pool.map(lambda j: make(args, small, j[0], *j[1]), enumerate(again, len(jobs)))
        for named, name, path, _, why in made:
            if path:
                whole.setdefault(name, []).append(named)
            elif why.startswith("FAIL"):
                bad.append(why)
            else:
                reasons[re.sub(r"\S+( is exported| has no body here| stays HIR|: )", r"…\1", why, count=1)] += 1
        ready = [(named, path, want) for named, _, path, want, _ in made if path]
        runtime = tc.GooseRuntime(args.goose, small / "runtime")

        def build(job):
            (cc, opt, defines, extra, linked), part, exe = job
            files = [p if linked else p.with_suffix(".alone.c") for _, p, _ in part]
            ok, said = cc.compile_programs(files, exe, opt=opt, defines=defines, extra=extra, runtime=runtime if linked else None, warn="none", strict_decls=True)
            if not ok:
                return said[:3000]
            # What did not end in the interpreter need not here.
            got = [run(args, [str(exe), str(i)], cwd=tempfile.mkdtemp(dir=small), limit=5 if len(want) == 3 and endless(want) else 60) for i, (_, _, want) in enumerate(part)]
            exe.unlink()
            return got
        if not args.random:
            calls = [(n, cc, extra) for n in range(len(LIBRARIES)) for cc, how, _, extra, linked in kinds if how == 1 and linked]
            for (n, cc, extra), wrong in zip(calls, pool.map(lambda j: library(args, small, runtime, *j), calls)):
                done["libraries"] += not wrong
                if wrong:
                    bad.append(f"FAIL a library, {cc.name} {' '.join(extra)}\n{LIBRARIES[n][0]}\n{wrong}")
        # In release and in debug, a program comes to the other compiler.
        nth = {f: i for i, (f, *_) in enumerate(jobs)}
        parts = [[r for r in ready if (nth[r[0].split()[0]] + r[0].endswith("--debug")) % 2 == k] for k in range(2)] if len(found) == 2 and not args.native else [ready] * len(kinds)
        work = [(kind, part[i:i + TOGETHER], small / f"{k}-{i}.exe") for k, (kind, part) in enumerate(zip(kinds, parts)) for i in range(0, len(part), TOGETHER)]
        for (kind, part, _), results in zip(work, pool.map(build, work)):
            how = f"{kind[0].name} -O{kind[1]} {' '.join(kind[3])}{'' if kind[4] else ' alone'}"
            if isinstance(results, str):
                bad.append(f"FAIL {part[0][0]} and others, {how}\n{results}")
                continue
            for (named, _, want), got in zip(part, results):
                if len(want) == 2:
                    got = got[:2]
                elif endless(want) and endless(got) and (got[1].startswith(want[1]) or want[1].startswith(got[1])):
                    done["too much"] += 1
                    continue
                if got == want:
                    done["same"] += 1
                elif got[0] == want[0] and CHANGES.search(re.sub("//.*", "", Path(named.split()[0]).read_text(errors="replace"))):
                    done["with a clock or the like"] += 1
                else:
                    done["different"] += 1
                    bad.append(f"FAIL {named}, {how}\n" + difference("the C", (*got, b"")[:3], "the interpreter, or the compiler", (*want, b"")[:3]))
        if not args.random:
            for cc in found.values():
                bad += rooms(args, small, cc, runtime)
    if not ready:
        bad.append("FAIL nothing was compared")
    names = sorted(n for n in whole if n)
    if not args.random:
        # A program that has C in one kind of build only is one that lost it, or has a reason to.
        lines = [n if len(whole[n]) > 1 else f"{whole[n][0].strip().removeprefix(str(ROOT) + '/')} only" for n in names]
        # What the compiler refuses, and what HIR has not, is not for this list: each new program can be such a one.
        lines += [f"{n} times {reason}" for reason, n in sorted(reasons.items()) if not reason.startswith(REFUSES) and reason != "no HIR"]
        if args.write:
            LIST.write_text("".join(n + "\n" for n in lines), newline="\n")
        known = LIST.read_text().splitlines()
        bad += [f"FAIL {n}\nit is in whole.txt, but not so any more" for n in known if n not in lines]
        bad += [f"FAIL {n}\nit is not in whole.txt (--write)" for n in lines if n not in known]
    for reason, n in reasons.most_common():
        print(f"{n:6} {reason}")
    print("\n".join(bad))
    print(f"{len(ready)} modules printed, of {len(names)} programs of the compiler and others;", ", ".join(f"{n} {what}" for what, n in done.items()))
    print("FAILED" if bad else "passed")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
