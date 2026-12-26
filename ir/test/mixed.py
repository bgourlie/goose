"""Tests goose-with-ir, where the C of some functions comes from the IR:

    python ir/test/mixed.py --goose build/ir/goose-with-ir --goose-ir build/ir/goose-ir

1. The programs in mixed/, with many choices of which functions come from the IR, in each way
   that GOOSE_IR has. Those have to have run, and need as many data stacks as with the old
   generator.
2. The small programs that fail, in failures.py, and those that the compiler's own generator
   gets wrong, in programs/. What each does is known from its HIR. And of what just fits
   on a data stack, or just does not.
3. The compiler's tests, samples and benchmarks, as far as they have such a function:
   with all of them from the IR, and with none. printed.txt has their names, and those of
   mixed/, a line for each program. If one is missing, that is a failure, and new ones are
   named. None may need more data stacks than with the old generator. Those that need one of
   the modules in C or C++ that come with Goose are not run, nor are those that TinyCC
   refuses. Times that a program prints are not compared. If it prints something else each
   time, only how it ends counts.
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
from collections import Counter, namedtuple
from concurrent.futures import ThreadPoolExecutor
from itertools import combinations
from mmap import PAGESIZE
from pathlib import Path

from compare import MADE, NOT_COVERED, VOID, difference, endless, readable, refusal, run
from failures import OTHERWISE, PROGRAMS, WRAPS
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
STACKS = re.compile(rb"^fn (.*): (\d+) own, (\d+) with callees$", re.M)
# These need fewer data stacks than with the old generator, and what calls them may, too: a
# call that is never reached is left out, and with it the function. And a large array is built
# in its place, and not on another stack first. Of two arrays that a function returns by
# their names, one is built where the result goes. A defer has the stacks that the
# temporaries of the return had.
FEWER = {"never.goose": ["given"], "rows.goose": ["rows"], "named.goose": ["either", "last", "chain", "next", "crossed"], "fixed.goose": ["captured"], "large.goose": ["early", "beyond", "bytes", "set", "slices", "growers", "ends"],
         "exits.goose": ["large", "leaves", "lines"], "bringing.goose": ["search"], "tied.goose": ["either", "other"], "private.goose": ["outer5"]}
# And these need more, for results that are put aside, or for one that a call could change before it is given.
ASIDE = {"exits.goose": ["leave"], "tied.goose": ["main", "build", "first", "second", "last", "before", "calls", "needs"],
         "bringing.goose": ["both", "one", "count", "past", "goes", "either", "single", "beyond", "adds", "logs"],
         "private.goose": ["main", "inner", "inner2", "inner3", "inner4", "outer", "outer2", "outer3", "outer4"]}
# How often the functions of handed.goose copy an array of 40 numbers.
COPIES = {"sliced": 1, "makes": 1, "arguments": 15, "gives": 1, "results": 21, "turns": 1, "two": 3, "byrefs": 1, "keeps": 4, "deep": 1, "leaves": 2, "part": 1, "some": 1,
          "rows": 11, "large": 3, "quiet": 2, "views": 1, "captured": 1, "calls": 1, "elements": 2, "between": 2, "stored": 8, "own": 2, "ends": 2, "picks": 2, "joins": 2, "either": 1}
# And how many variables for such an array they have together. More would not be copies, but recursions would not get as deep.
ROOM = 65
# With one half of these from the other generator: those that compare, and then those that hand over.
HALVES = {"identity.goose": ["main,same_as,same_after", "same,as_given,itself,small,members,slices"]}
# How many variables the functions of folded.goose have, apart from their parameters, and how many arrays in it are filled by `memset`.
VARIABLES = {"memset": 11, "plain": 1, "chain": 1, "stores": 3, "hands": 5, "down": 3, "wraps": 11, "sizes": 2, "kinds": 2, "takers": 7, "rest": 1, "squared": 1, "stored": 4, "three": 1,
             "element": 4, "pushed": 3, "called": 4, "bump": 1, "branch": 5, "matched": 4, "deferred": 2, "swapped": 7, "turn": 0, "around": 5, "limit": 2, "views": 3,
             "shorter": 5, "shortened": 5, "total": 4, "follows": 6, "appended": 4, "filled": 56, "more": 19, "between": 3, "another": 4, "several": 15, "given": 10, "part": 6}
# Two of these can tell that two parameters are one array, and two write to what they are handed.
WITHOUT = [('return x.index_of(y[3], "in another array");', b"in another array"), ('return x.range_index(y[3..5], "in another array");', b"in another array"),
           ("let s = x.chunk(0, 2); s[2] = 7; return y[2];", b"11\n"), ("let k: i64[3] = [0, 20, 40]; let s = x.chunk_at(k[..], 0); s[2] = 7; return y[2];", b"11\n")]
# Here the old generator has too few: it builds an array where the result goes that has to be
# another one.
MORE = HERE / "mixed" / "counts.goose"
# And these stay with the old generator, for a reason that is no fault.
STAYS = {"growing.goose": [("copied", "a copy that the program does not ask for")],
         "bringing.goose": [("halves.after", "what a return from leaves with it is not from the IR")]}
# All those that have to do as the first of them does, and nobody else.
TIED = {"bringing.goose": [["twice", "twice.holds"], ["both", "one", "count", "past", "goes"], ["either", "single", "beyond"],
                           ["adds", "adds.logs", "adds.keeps", "adds.more"], ["takes", "takes.gives", "takes.hands", "takes.handed"], ["tidy", "tidy.own"]],
        "private.goose": [["outer", "inner"], ["outer2", "inner2"], ["outer3", "inner3"], ["outer4", "inner4"], ["outer5", "inner5"]],
        "tied.goose": [["build", "second", "first"], ["either", "last"], ["other", "before"], ["calls", "needs", "helps"], ["past", "middle", "some"]]}
BUILDS = re.compile(rb"^building the package .*\n", re.M)
THREADS = b"JIT mode does not support threads yet"
TIME = re.compile(rb"\d+(\.\d+)?(?= ?(ns|us|ms|s|sec|seconds)\b)")
# With an optimizing C compiler, a loop that fills an array is a memset with a size that can wrap.
FILLED = ROOT / "test" / "runtime" / "resize_fill_overflow.goose"
# The other generator looks for that only in the first of these, and all have to end like it.
FILLS = ["fn main() { let x: i32 = 0; let a: i64[>..] = []; let r .= a; let n = 2305843009213693952; for i in a.len..n { %s; } print(a.len); }\n" % push
         for push in ("a.push(default<i64>())", "a.push(0)", "a.push({ 0 })", "r.push(0)", "a.push(x)")]
# And one that counts with an i32, and has more elements than an i32 can count.
FILLS.append("fn main() { let a: i64[>..] = []; var lo = -2000000000 as i32; var hi = 2000000000 as i32; for _ in lo..hi { a.push(0); } print(a.len); }\n")
# On a stack of 2 GB. TinyCC cannot count the bytes of such an array.
# What puts n bytes behind an array that has as many, or as many twice into a text, and how often much is copied before that.
LONG_COPIES = [("a.append(b[..]);", 0), ("a.append(copy(b));", 0), ("a = copy(b); a.append(same(b));", 1), ("a.append(brought(b));", 0), ("a.append(late(b));", 1), ("a.append(two(b));", 0),
               ('print(a, "|", b);', 1)]
COPYING = """fn big(n: i64) -> u8[>..] { let a: u8[>..] = []; a.resize(n, 97); return a; }
fn same(b: u8[>..]&) -> u8[>..] { return copy(b); }
fn brought(b: u8[>..]&) -> u8[>..] { return [bring(b) as u8]; }
fn bring(b: u8[>..]&) -> i64 { if b.len > 0 { return copy(b) from brought; } return 1; }
fn late(b: u8[>..]&) -> u8[>..] { let log: i64[>..] = []; defer log.push(1); return [later(b, log) as u8]; }
fn later(b: u8[>..]&, log: i64[>..]&) -> i64 { let own: i64[>..] = [1]; defer log.push(own.len); if b.len > 0 { return copy(b) from late; } return 1; }
fn both(b: u8[>..]&) -> u8[>..], u8[>..] { return [pair(b) as u8], [1]; }
fn pair(b: u8[>..]&) -> i64 { if b.len > 0 { return [1], copy(b) from both; } return 1; }
fn two(b: u8[>..]&) -> u8[>..] { let x, y = both(b); return y; }
fn f(n: i64) -> i64 { var a = big(n); let b = big(n); %s return a.len; }
fn main() { print(f(%d)); }
"""
# Says when much is copied at once.
SAYS = """#include <stdio.h>
#include <string.h>
static inline void *says_copy(void *to, const void *from, size_t n) { if (n > 1048576) fputs("a large copy\\n", stderr); return memcpy(to, from, n); }
#define memcpy says_copy
"""
FITS = "fn f() { var a: u8[%d]; a[0] = 7; print(a[0]); }\nfn main() { f(); }\n"
# The programs of mixed/. One of them has several files, which only one of can run.
OURS = sorted(f for f in (HERE / "mixed").rglob("*.goose") if "\nfn main()" in f.read_text())


def goose(args, choice, *argv, **env):
    return run(args, [args.goose, *map(str, argv), "--stdlib", args.stdlib], GOOSE_IR=choice, **env)


def timeless(file, result):
    """Without the times that a program prints which reads a clock."""
    reads = re.search(r"\b(time_ns|clock_ns|clock)\(", file.read_text(errors="replace"))
    return (result[0], *(TIME.sub(b"#", part) for part in result[1:])) if reads else result


def stacks(args, small, file, choice):
    """How many data stacks each function needs, or what is wrong. Of those with the same name, the most."""
    c = small / f"{abs(hash((file, choice)))}.stacks.c"
    code, out, errors = goose(args, choice, "--stacks", "-o", c, file)
    c.unlink(missing_ok=True)
    if code != MADE:
        return f"exit code {code}: {readable(errors)}"
    most = {}
    for name, *n in STACKS.findall(out):
        most[name.decode()] = tuple(map(max, map(int, n), most.get(name.decode(), (0, 0))))
    return most


def worse(want, got, aside=()):
    """What needs more data stacks than before."""
    if isinstance(want, str) or isinstance(got, str):
        return f"{want}\n{got}"
    got = {name: n for name, n in got.items() if name not in aside}
    more = {name: (n, want.get(name)) for name, n in got.items() if name not in want or n[0] > want[name][0] or n[1] > want[name][1]}
    return f"more than before: {more}" if more else None


def puts_aside(args, file):
    return re.search(rb"^ +aside \d", run(args, [args.goose_ir, "mir", "--stdlib", args.stdlib, str(file)])[1], re.M)


def functions(args, small, file, choice="all", *flags):
    """The names of the functions in the C of a program, and for each `ir` or why it is not from the IR."""
    log = small / f"{abs(hash((file, choice, flags)))}.log"
    result = goose(args, choice, *flags, "-o", log.with_suffix(".c"), file, GOOSE_IR_LOG=str(log))
    lines = [line.split("\t") for line in log.read_text().splitlines()] if log.exists() else []
    for f in (log, log.with_suffix(".c")):
        f.unlink(missing_ok=True)
    return [Made(name, what, *with_ or [name]) for name, _, what, *with_ in lines], result


# `first`: a function that a `return … from` with arrays can leave does as this one does.
Made = namedtuple("Made", "name what first")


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
    all = functions(args, small, file)[0]
    names = [f.name for f in all if f.what == "ir"]
    first = {f.name: f.first for f in all if f.what == "ir"}
    leaders = [name for name in names if first[name] == name]
    if not names:
        return f"FAIL {file}\nnone of it comes from the IR"
    if stay := set(STAYS.get(file.name, [])) - {f[:2] for f in all}:
        return f"FAIL {file}\nnot so: {stay}"
    for want in TIED.get(file.name, []):
        if (tied := [name for name in names if first[name] == want[0]]) != want:
            return f"FAIL {file}\nthese have to do as the first: {' '.join(tied)}"

    def some(choice, *flags, says="ir"):
        named, made = functions(args, small, file, choice, *flags)
        return [f.name for f in named if f.what == says] if made[0] == MADE else [readable(made[2])]
    def like(chosen):
        return [name for name in names if first[name] in chosen]
    for choice, want in [("none", []), ("chance:7:0", []), ("chance:7:100", names), (f"range:1:{len(names)}", like(names[1:])),
                         *((f"range:{i}:{i + 1}", like([name])) for i, name in enumerate(names))]:
        if (got := some(choice)) != want:
            return f"FAIL {file}\nchosen: {choice}, but these come from the IR: {' '.join(got)}"
    for flag in "-g", "--claims":
        if some("all", flag) or not set(names) <= set(some("all", flag, says=flag)):
            return f"FAIL {file}\nsome of it comes from the IR with {flag}, or there is no C of it"
    for debug in ((), ("--debug",)):
        want = goose(args, "none", *debug, file)
        for how in (), ("--mir",):
            hir = run(args, [args.goose_ir, "run", *how, "--stdlib", args.stdlib, *debug, str(file)])
            if hir[0] != NOT_COVERED and hir != want:
                return f"FAIL {file}\n" + difference("as MIR" if how else "as HIR", hir, "none", want)
        threads = THREADS in want[2]
        for choice in choices(leaders):
            got = goose(args, choice, *debug, file, GOOSE_IR_MARK="1")
            ran = {n.decode() for n in RAN.findall(got[2])}
            if not threads and ran != set(like(choice.split(","))):
                return f"FAIL {file}\nchosen: {choice}, but this ran: {' '.join(sorted(ran))}"
            got = *got[:2], RAN.sub(b"", got[2])
            if got != want:
                return differ(choice, got, want, file, *debug)
    # With so little room, a stack is soon full that is not given back.
    want, got = (goose(args, choice, "--stack-reserve", "64K", file) for choice in ("none", "all"))
    if got != want:
        return differ("all", got, want, file, "--stack-reserve 64K")
    want = stacks(args, small, file, "none")
    for choice in choices(leaders):
        got = stacks(args, small, file, choice)
        if file == MORE and isinstance(want, dict) and isinstance(got, dict):
            continue
        fewer = FEWER.get(file.name, [])
        if isinstance(want, dict) and isinstance(got, dict):
            want, got = ({name: n for name, n in some.items() if name not in ASIDE.get(file.name, [])} for some in (want, got))
        if (isinstance(want, str) or isinstance(got, str) or not {*want} - {*fewer} <= {*got} <= {*want}
                or any(n[0] != want[f][0] and f not in fewer or n[0] > want[f][0] or n[1] != want[f][1] and not fewer or n[1] > want[f][1] for f, n in got.items())):
            return f"FAIL {file} --stacks, GOOSE_IR={choice}\n{got}\nand not\n{want}"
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
    if file.name == "results.goose":
        # What shows only in how deep a recursion gets with a C compiler that optimizes: a return
        # of what a call gives hands on where its own results go, and has nothing to do after it.
        c = small / "tail.c"
        goose(args, "all", "-o", c, file)
        for name, call in ("far", r"far_g\([^\n]*, gs_dst0, gs_rl0, [^\n]*\);\n    return;"), ("down", r"down_g\([^\n]*, gs_dst1, gs_rl1, gs_r2, [^\n]*\);\n    return \w+;"):
            body = re.search(rf"^static \w+ {name}_g\([^\n]*\{{\n.*?^\}}", c.read_text(), re.M | re.S)
            if not body or not re.search(call, body[0]):
                return f"FAIL {file}\nthe call in {name} is not the last thing that it does"
    if file.name == "handed.goose":
        # No output shows a copy. `written` checks that none is missing, and this that none is too many.
        c = small / "copies.c"
        goose(args, "all", "-o", c, file)
        found = copies(c.read_text())
        if found != COPIES:
            return f"FAIL {file}\nthese copy as many arrays as they need: {COPIES}\nand not {found}"
        if (room := len(re.findall(r"^ +a40_i64 \w+;", c.read_text(), re.M))) != ROOM:
            return f"FAIL {file}\nits functions have {room} variables for an array of 40 numbers, and not {ROOM}"
        # What HIR does not have, in a function that main calls, which comes from the IR. The old generator gets these wrong.
        for body, right in WITHOUT:
            one = small / "without.goose"
            one.write_text(f"fn f(x: i64[40], y: i64[40]) -> i64 {{ {body} }}\nfn main() {{ let a: i64[40] = [1; 40]; print(f(a, a), a[2]); }}\n")
            _, out, errors = goose(args, "all", one)
            if right not in out + errors:
                return f"FAIL {file}\n{body}\ngives {readable(out + errors)}, without {right.decode()}"
    if file.name == "folded.goose":
        c = small / "variables.c"
        goose(args, "all", "-o", c, file)
        found = variables(c.read_text())
        if wrong := {name: found[name] for name in VARIABLES if found[name] != VARIABLES[name]}:
            return f"FAIL {file}\nnot as many variables as these need: {VARIABLES}\nbut {wrong}"
    if file.name == MERGED:
        made = []
        for choice in ("none", "all"):
            c = small / f"{file.stem}-{choice}.c"
            goose(args, choice, "-o", c, file)
            made.append([name for name in DEFINED.findall(c.read_text()) if re.match("p[io]ng_|twice_", name)])
        if made[0] != made[1] or len(made[0]) != 3:
            return f"FAIL {file}\nnot the same functions: {made}"
    return None


def variables(text):
    """How many variables each function in this C has, and how many `memset`s there are in them."""
    found = Counter()
    for name, body in re.findall(r"^static [^\n]*?(\w+)_g(?:_\d+)?\([^\n]*\{\n(.*?)^\}", text, re.M | re.S):
        found[name] += len(re.findall(r"^    \w+(?: \*)? \w+;$", body, re.M))
        found["memset"] += body.count("memset(")
    return found


def copies(text):
    """How often each function in this C copies a whole array of 40 numbers."""
    found = {}
    for name, body in re.findall(r"^static [^\n]*?(\w+)_g\(([^\n]*\{\n.*?^\})", text, re.M | re.S):
        arrays = set(re.findall(r"\ba40_i64 (?:\*(?:__restrict )?)?(\w+)[;,)]", body))
        n = sum(to in arrays for to in re.findall(r"^ *(?:\(\*|\*)?(\w+)\)? = [^;]*;", body, re.M))
        if n:
            found[name] = n
    return found


def failing(args, file):
    for debug in ((), ("--debug",)):
        want = run(args, [args.goose_ir, "run", "--stdlib", args.stdlib, *debug, str(file)])
        for choice in ("all", *HALVES.get(file.name, [])):
            got = goose(args, choice, *debug, file)
            # What the interpreter has no room for may be more than a stack has, too.
            if got != want and not (endless(got) and endless(want) and got[1] == want[1]):
                return differ(choice, got, want, file, *debug)
    return None


def claims(args):
    """`--claims` must not take it that bounds checks were looked at: goose-with-ir leaves that out."""
    file = ROOT / "test/optimizer/claims_report.goose"
    got, want = ((*goose(args, "all", "check", "--claims", *flags, file)[:2], b"") for flags in ((), ("--no-bce",)))
    if got != want or got[0] != MADE or b"--no-bce keeps all bounds checks" not in got[1]:
        return f"FAIL {file} --claims\n" + difference("as it is", got, "with --no-bce", want)
    return None


# What takes room for %d bytes, how many more it writes, and the number of the stack that they are on.
TAKES = {
    "var a: u8[%d]; a[0] = 7;": (0, 0),
    "var a: u8[>..] = [7]; for i in %d { a.push(1); }": (1, 0),
    "var a: u8[>..] = [7]; for i in %d - 1 { a.push(1); } var b: u8[>..] = [1]; b.append(a[..]);": (1, 1),
}
# Before and after the end of a stack, and of the gap behind it, and far behind that. With one stack for what is printed, or none.
ROOMS = [(take, called, more) for take in TAKES for called in ("print(f(1));", "let n = f(1); print(n);") for more in (-9999, 0, 1, 1 << 20, (1 << 20) + 1, 3 << 20, 1 << 29)]


RESERVE = 1_000_001


def roomy(take, called, more):
    """A function that takes so much of a stack, which has about 1 MB, and what it has to do. If that does not fit, to the byte, the
    program has to end before anything behind the stack is touched."""
    also, stack = TAKES[take]
    # It has a whole number of pages, and the k-th begins 64 * k bytes further in (runtime_impl.h).
    most = RESERVE // PAGESIZE * PAGESIZE - 64 * (stack + called.startswith("print")) - also
    text = "fn f(n: i64) -> i64 { " + take % (most + more) + " return n + a[0]; }\nfn main() { " + called + " }\n"
    return text, (0, b"8\n", b"") if more <= 0 else (1, b"", b"goose runtime error: data stack overflow: a value on main's data stacks")


def room(args, small, take, called, more):
    text, want = roomy(take, called, more)
    file = small / f"room{len(take)}-{len(called)}{more:+}.goose"
    file.write_text(text)
    for debug in ([], ["--debug"]):
        got = goose(args, "all", *debug, "--stack-reserve", RESERVE, file)
        if (*got[:2], got[2][:len(want[2])]) != want:
            return differ("all", got, want, file, *debug)
    return None


def existing(args, small, file):
    """What is wrong or None, the names that come from the IR, why the others do not, and how it was compared."""
    named, made = functions(args, small, file)
    names = [f.name for f in named if f.what == "ir"]
    wrong = None
    if b"internal error" in made[2]:
        wrong = f"FAIL {file}\n{readable(made[2])}"
    def goes(choice, *debug):
        """Some of them write files where they are. The first to need a package builds it."""
        code, out, errors = timeless(ROOT / file, goose(args, choice, *debug, ROOT / file, cwd=tempfile.mkdtemp(dir=small)))
        return code, out, BUILDS.sub(b"", errors)
    how = "run"
    if tc.native_imports((ROOT / file).read_text(errors="replace")):
        how = "with a module in C, and not run"
    if names and not wrong:
        need = [stacks(args, small, ROOT / file, choice) for choice in ("none", "all")]
        if (ROOT / file != MORE or any(isinstance(n, str) for n in need)) and (more := worse(*need, ASIDE.get(Path(file).name, []))):
            wrong = f"FAIL {file} --stacks\n{more}"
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
    return wrong, names, [f.what for f in named if f.what != "ir"], how


def by_chance(args, small, seed):
    file = small / f"{seed}.goose"
    file.write_text(program(seed, seed % 3 > 0))
    debug = ("--debug",) * (seed % 2)
    want = run(args, [args.goose_ir, "run", "--stdlib", args.stdlib, *debug, str(file)])
    if refusal(want):
        return "refused", 0, None
    named, made = functions(args, small, file)
    old, new = (stacks(args, small, file, choice) for choice in ("none", "all"))
    # What fails without c.h is no surprise.
    if not (isinstance(old, str) and VOID.search(old.encode())) and (more := worse(old, new)) and not puts_aside(args, file):
        return "different", 0, f"FAIL {file} --stacks\n{more}"
    void = wrong = False
    for choice in ("none", "all", f"chance:{seed}:50", f"chance:{seed + 1}:50"):
        if wrong and choice != "all":
            continue
        got = goose(args, choice, *debug, file)
        # If it fails without c.h, that is no surprise with it.
        if VOID.search(got[2]) and (void or choice == "none"):
            void = True
            continue
        # The interpreter may be stopped before what is much faster has ended, or by a limit of its own.
        slow = (want[0] is None or b"stopped: " in want[2]) and got[1].startswith(want[1])
        if got != want and not slow and not (endless(got) and endless(want) and (got[1].startswith(want[1]) or want[1].startswith(got[1]))):
            # The other generator can bring an array wrongly, or lose one that is there.
            if choice == "none" and seed % 3 > 0:
                wrong = True
                continue
            return "different", 0, f"FAIL {file}\n" + difference(f"GOOSE_IR={choice}", got, "as HIR", want)
    if wrong:
        return "same, and wrong from today's generator", sum(f.what == "ir" for f in named), None
    return "without C from today's generator" if void else "same", sum(f.what == "ir" for f in named), None


def long_copies(args, small, pool, runtime):
    """What does not fit by more than the gap has to end the program before the copy begins, since memcpy may begin at the end. And 40 bytes fit."""
    header = small / "says.h"
    header.write_text(SAYS)
    files = [(small / f"copies{i}-{n}.goose", n) for i in range(len(LONG_COPIES)) for n in (40, 5 << 19)]
    for i, (file, n) in enumerate(files):
        file.write_text(COPYING % (LONG_COPIES[i // 2][0], n))
    made = list(pool.map(lambda f: goose(args, "all", "--stack-reserve", 3 << 20, "-o", f[0].with_suffix(".c"), f[0]), files))
    bad = [f"FAIL {file}\nno C of it: {readable(m[2])}" for (file, _), m in zip(files, made) if m[0] != MADE]
    for (file, _), (named, _) in zip(files, pool.map(lambda f: functions(args, small, f[0]), files)):
        bad += [f"FAIL {file}\n{f.name} does not come from the IR: {f.what}" for f in named if f.what != "ir"]
    for cc in tc.find_ccs().values() if not bad else ():
        exe = small / "copies.exe"
        ok, said = cc.compile_programs([f.with_suffix(".c") for f, _ in files], exe, opt=2, extra=("-include", str(header)), runtime=runtime, warn="none", strict_decls=True)
        if not ok:
            return [f"FAIL copies, {cc.name}\n{said[:3000]}"]
        for i, ((file, n), (code, out, errors)) in enumerate(zip(files, pool.map(lambda i: run(args, [str(exe), str(i)]), range(len(files))))):
            text, before = LONG_COPIES[i // 2]
            fine = (code, errors) == (0, b"") if n == 40 else code == 1 and errors.startswith(b"a large copy\n" * before + b"goose runtime error: data stack overflow")
            if not fine:
                bad.append(f"FAIL {file} {cc.name}\n{text}\nexit code {code}, {readable(errors)[:300]}")
    return bad


def native(args, small, pool):
    """Each kind of build has the programs of mixed/, and a part of those that fail. Many
    programs are in one executable."""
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
    fills = [small / f"fills{i}.goose" for i in range(len(FILLS))]
    for file, text in zip(fills, FILLS):
        file.write_text(text)
    rooms = [small / f"fits{n}.goose" for n in range(2)]
    for n, file in enumerate(rooms):
        file.write_text(FITS % ((2 << 30) + n))
    sets = [[(f, ("none", "all", "chance:1:50", "chance:2:50")) for f in [*OURS, FILLED, *fills, *rooms]]] + [[(f, ("none", "all")) for f in others[k::len(kinds)]] for k in range(len(kinds))]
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
            want = [done[part.index(fills[0])] if f in fills or f == rooms[1] else d for f, d in zip(part, done)]
            # This one has not run before.
            bad += [f"FAIL {f} {' '.join(how)}\n{readable(g[2])}" for f, g in zip(part, done) if f.name == "threads.goose" and g != (0, b"done 60\n", b"")]
        else:
            # Only what comes from the IR looks whether there is room.
            bad += [differ(choice, g, w, f, *how) for f, g, w in zip(part, done, want) if g != w and not (f == rooms[1] and choice != "all")]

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
    bad += long_copies(args, small, pool, runtime)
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
        os.environ["GOOSE_HOME"] = str(small / "home")
        if args.native:
            bad = native(args, small, pool)
        elif args.random:
            results = list(pool.map(lambda s: by_chance(args, small, s), range(args.seed, args.seed + args.random)))
            bad = [r[2] for r in results if r[2]]
            print(", ".join(f"{n} {what}" for what, n in Counter(r[0] for r in results).items()), f"with {sum(r[1] for r in results)} functions from the IR")
        else:
            files = []
            for i, text in enumerate(dict.fromkeys(PROGRAMS + WRAPS + OTHERWISE)):
                files.append(small / f"failure{i}.goose")
                files[-1].write_text(text)
            files += [HERE / "programs" / f for f in ("drops.goose", "bringing.goose", "foreign.goose", "identity.goose")]
            first = pool.map(lambda f: written(args, small, f), OURS)
            second = pool.map(lambda f: failing(args, f), files)
            known = [f.relative_to(ROOT) for d in ("test", "samples", "bench/goose", "ir/test/mixed") for f in sorted((ROOT / d).rglob("*.goose"))]
            third = list(pool.map(lambda f: existing(args, small, f), known))
            rooms = pool.map(lambda r: room(args, small, *r), ROOMS)
            bad = [*filter(None, [claims(args)]), *filter(None, rooms), *filter(None, first), *filter(None, second), *(r[0] for r in third if r[0])]
            printed = {f.as_posix(): names for f, (_, names, *_) in zip(known, third) if names}
            for _, _, why, _ in third:
                reasons.update(re.sub(r"\b(type|that|an) .*", r"\1 …", w) for w in why)
            if args.write:
                LIST.write_text("".join(" ".join([f, *names]) + "\n" for f, names in printed.items()), newline="\n")
            else:
                for line in LIST.read_text().splitlines():
                    file, *names = line.split()
                    if lost := set(names) - set(printed.get(file, ())):
                        bad.append(f"FAIL {file}\nnot from the IR any more: {' '.join(sorted(lost))}")
                    printed[file] = [n for n in printed.get(file, ()) if n not in names]
                for f, names in printed.items():
                    if names:
                        print(f"not in printed.txt: {f}: {' '.join(names)}")
            for reason, n in reasons.most_common():
                print(f"{n:6} {reason}")
            made = [r for r in third if r[1]]
            print(f"{sum(len(r[1]) for r in made)} functions come from the IR, in {len(made)} programs:")
            for how, n in Counter(r[3] for r in made).most_common():
                print(f"{n:6} {how}, with {sum(len(r[1]) for r in made if r[3] == how)} functions")
    print("\n".join(bad))
    print(f"{len(bad)} FAILED" if bad else "passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
