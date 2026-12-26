"""Tests of `goose-ir check` (ir/assigned.h), against the type checker and the interpreter:

    python ir/test/assigned.py --goose-ir build/ir/goose-ir-past [--random 3000] [--seed 0]

goose-ir-past has a type checker that says where a variable may be used before it is
assigned, or a `let` assigned twice, and goes on. The analysis can be done as the checker
does it (as_checker.h), and by the rules. So for each program there are three lists of
what is found: a line, what is wrong and the name.

* EXAMPLES are small programs, with a comment `//!` on each line where something is
  found. They have all that the three see differently, with the reason.
* The programs of test/errors_tc that are refused for this. Those in unassigned.txt have
  to get to HIR, where the first two lists have to be the same, and the error that the
  test is about has to be in all three. The others are counted by what is in the way.
* The programs of covered.txt and goose/. There is nothing wrong in them, and what they
  do with parts of arrays that the checker allows has to be found as well.
* Random programs (unassigned.py). The first two lists have to be the same. By the rules
  there can be fewer uses without a value, and more second values. And each program is
  run: if that comes to one of these, the analysis by the rules has to have said so.
* TEXTS are HIR, for what no program shows: that the summary of a function is right for
  whatever a call gives it."""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from unassigned import program

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
REFUSED = re.compile(r"^// error: .*(?:variable (\w+) may be used before it is assigned|cannot [\w ]+ let (\w+))", re.M)
PAST = re.compile(r"past: .*:(\d+): (\w+) (\w+)")
FOUND = re.compile(r"in \S+, .*?:(\d+): .*: (?:let )?(\w+) (may be used before it is assigned|may be used in part before it is assigned"
                   r"(?:, which the checker allows)?|may be assigned already|is assigned in a recursive cycle, whose calls share it)(.*)")
SHARED = "is assigned in a recursive cycle, whose calls share it"
KIND = {"may be used before it is assigned": "use", "may be used in part before it is assigned": "part",
        "may be used in part before it is assigned, which the checker allows": "allowed", "may be assigned already": "again", SHARED: "again"}
MAY = re.compile(r"not covered: the checker may find more about:(.*), less about:(.*)")
WRITTEN = ", where the defer is written"
MISTAKE = re.compile(r"mistake: in \S+, .*?:(\d+): .*: @(\w+?)(?:#\d+)? has (no contents yet|a value already)$"
                     r"|mistake: .*: this part of @(\w+?)(?:#\d+)? was never stored$")

# After //! comes what is found, by whom:
WHO = {
    "": ("checker", "same", "rules"),   # the type checker, the analysis as the checker does it, and the analysis,
    "checker": ("checker", "same"),     # where the checker does not go by the rules,
    "rules": ("rules",),
    "source": ("checker",),             # and where HIR shows a use otherwise than the source.
    "HIR": ("same", "rules"),
}
# With `written`, only where the defer is written, and not when it runs.
EXAMPLES = [
    ("what the checker finds as well", """
fn main() {
    var n: i64;
    let k: i64;
    if n > 0 { k = 1; } //! use n
    print(k); //! use k
    k = 2; //! again k
    var r: i64&;
    print(r); //! use r
    n = 0;
    r .= &n;
    print(r);
}"""),
    ("a function that assigns through another, on some ways only", """
fn main() {
    let a: i64;
    let b: i64;
    fn low() -> bool { a = 1; if a > 1 { return false; } b = 2; return true; }
    fn high() { low(); }
    high();
    print(a);
    print(b); //! use b
}"""),
    ("what an exit has not assigned, where a function further out goes on", """
fn main() {
    let a: i64;
    let b: i64;
    fn f() {
        fn g(c: bool) { if c { a = 1; return from f; } b = 1; }
        g(true);
        a = 2;
    }
    f();
    print(a);
    print(b); //! use b
}"""),
    ("a function that never returns", """
fn main() {
    var a: i64;
    fn stop() { abort("stop"); }
    fn end(c: bool) { if c { a = 1; } else { stop(); } }
    end(true);
    print(a);
}"""),
    ("a block that is passed to a function may run often, or not at all", """
fn each<F>(n: i64) { for i in n { F(); } }
fn main() {
    let a: i64;
    each(2) { a = 1; } //! again a
    print(a); //! use a
}"""),
    ("&& and ||", """
fn main() {
    var a: i64;
    fn set() -> bool { a = 1; return true; }
    if set() && a > 0 { print(a); } else { print(a); }
    var b: i64;
    fn put() -> bool { b = 1; return true; }
    fn is() -> bool { return b > 0; } //! use b
    if a > 5 && put() { print(b); } else { print(b); } //! use b
    if a > 5 || is() { print(a); }
}"""),
    ("a let that its own value assigns", """
fn main() {
    let a: i64;
    a = block { a = 1; 2 }; //! again a
    let b: i64[2];
    b = [block { b = [1, 2]; 1 }, 2]; //! again b
    print(a, b);
}"""),
    ("a loop that goes on before the end of its block", """
fn main() {
    var i = 0;
    let a: i64;
    var b: i64;
    while i < 3 {
        i += 1;
        let c: i64;
        c = i;
        if c > 1 { continue; }
        b = c;
        a = c; //! again a
        if c > 5 { break; }
    }
    print(a); //! use a
    print(b); //! use b
}"""),
    ("another array than a var of numbers may not be filled in parts", """
fn main() {
    let a: i64[2];
    a[0] = 1; //! part a
    var b: bool[2];
    b[0] = true; //! part b
    var c: i64[2];
    c[0] = 1; //! allowed c
    let s: i64[:] = c[..]; //! allowed c
    print(c); //! use c
}"""),
    ("no call of a recursive cycle may assign a let, though only one does: here that is by a function it calls", """
fn main() {
    let a: i64;
    fn set() { a = 1; } //! again a
    recursive fn f(n: i64) { if n > 0 { f(n - 1); return; } set(); }
    f(3);
    let b: i64;
    recursive fn g(n: i64) { let c: i64; if n > 0 { g(n - 1); c = 1; } else { c = 2; } print(c); }
    g(3);
    b = 1;
    print(b);
}"""),
    ("loops over arrays, which use them, and run any number of times", """
fn main() {
    var a: i64[2];
    for x in a { print(x); } //! use a
    for &x in a { x = 1; } //! use a
    let b: i64;
    for x in [1, 2] { b = x; } //! again b
    let c: i64;
    var d = [1, 2];
    for &x in d { c = x; } //! again c
    let e: i64;
    for x in d { if x > 1 { print(e); } e = x; } //! use e; again e
}"""),
    ("an array that is returned or appended, an exit, and an array of arrays", """
fn gives() -> i64[>..] { let x: i64; return [x]; } //! use x
fn main() {
    let a: i64;
    if gives().len > 3 { a = 1; exit(1); }
    a = 2;
    var xs = gives();
    let b: i64;
    xs.append([b]); //! use b
    var m: i64[2][2];
    m[0][1] = 1; //! allowed m
    let n: i64[2][2];
    n[0] = [1, 2]; //! part n
}"""),
    # From here on they differ.
    ("the checker does not know what the call in a recursive function has assigned", """
fn main() {
    var a: i64;
    recursive fn f(n: i64) { if n > 0 { f(n - 1); } else { a = 1; } }
    f(3);
    print(a); //! checker: use a
}"""),
    ("the same in a function that only C calls", """
export fn entry() {
    var a: i64;
    recursive fn f(n: i64) { if n > 0 { f(n - 1); } else { a = 1; } }
    f(3);
    print(a); //! checker: use a
}
fn main() { }"""),
    ("a defer runs after what follows it, which the checker does not look at", """
fn main() {
    let a: i64;
    defer a = 1; //! rules: again a
    a = 2;
    var b: i64;
    defer print(b); //! use b written
    fn show() { print(b); } //! use b written
    defer show();
    b = 1;
    let c: i64;
    { defer { c = 1; } }
    print(c); //! checker: use c
    let d: i64;
    { defer d = 1; }
    d = 2; //! rules: again d
}"""),
    ("a defer in a defer", """
fn main() {
    var a: i64;
    var b: i64;
    { defer { defer print(a); defer { a = 1; } } } //! use a written
    { defer { defer print(b); } b = 1; } //! use b written
}"""),
    ("a defer that runs at two exits, and only at one of them after another assignment", """
fn main() {
    let a: i64;
    let b: i64;
    fn f(c: bool) { defer a = 1; if c { return; } a = 2; } //! rules: again a
    fn g(c: bool) { defer b = 1; if c { b = 2; return; } } //! rules: again b
    f(true);
    g(true);
    let c: i64;
    fn h(d: bool) { defer c = 1; if d { return; } print("h"); }
    h(true);
    print(c); //! checker: use c
}"""),
    ("a recursive cycle may not assign a let in a defer either", """
fn main() {
    let a: i64;
    fn set() { a = 1; } //! rules: again a
    recursive fn f(n: i64) { if n > 0 { f(n - 1); return; } defer set(); }
    f(3);
    let b: i64;
    recursive fn g(n: i64) { if n > 0 { b = n; g(n - 1); exit(1); } } //! rules: again b
    g(2);
}"""),
    ("of a recursive call that never returns, the checker only knows that once it has gone on after it", """
fn main() {
    let a: i64;
    fn f() {
        recursive fn g(n: i64) { if n > 0 { g(n - 1); } else { a = 1; } return from f; } //! source: again a; rules: again a
        g(2);
    }
    f();
    print(a); //! source: use a
}"""),
    ("two calls of a function that assigns a let after a recursive one has done that", """
fn main() {
    let a: i64;
    fn f(c: bool) {
        if c {
            recursive fn g(n: i64) { if n > 0 { g(n - 1); } else { a = 1; } } //! again a
            g(2);
            return;
        }
        a = 2; //! HIR: again a
    }
    f(false);
    f(true);
}"""),
    ("the latest defer runs first, and none after an abort", """
fn main() {
    let a: i64;
    let b: i64;
    { defer { a = 1; } defer { a = 2; } } //! rules: again a
    if a > 5 { defer { b = 1; } abort("no defer runs"); } //! checker: use a
    b = 2;
    print(b);
}"""),
    ("x += f() reads x before it calls f. The checker only looks at x after that, which is a mistake of its own", """
fn main() {
    var a: i64;
    fn set() -> i64 { a = 5; return 1; }
    a += set(); //! HIR: use a
    var b: i64;
    b += 1; //! use b
    b++; //! source: use b
    let c: i64;
    fn put() -> i64 { c = 5; return 1; }
    c += put(); //! again c; HIR: use c
}"""),
    ("a whole array of which HIR only uses the elements. The checker allows only what looks like a part", """
fn main() {
    var a: i64[2];
    let s: i64[:] = a; //! source: use a; HIR: allowed a
    var b: i64[2];
    print(b == [1, 2]); //! source: use b; HIR: allowed b
}"""),
    ("the length of a fixed array is a constant, and uses nothing. Nor does an array that nothing is done with", """
fn main() {
    var a: i64[2];
    print(a.len); //! source: use a
    let b: bool[2][3];
    print(b[0].len); //! source: part b
    b; //! source: use b
}"""),
    ("an element is stored after the value is there, which may assign the array", """
fn main() {
    var a: i64[2];
    fn set() -> i64 { a = [1, 2]; return 3; }
    a[0] = set(); //! source: allowed a
    print(a);
    let b: bool[2];
    fn put() -> i64 { b = [true, false]; return 1; }
    print(b[put()]); //! source: part b
}"""),
    ("arithmetic on arrays uses their elements", """
fn main() {
    var a: i64[2];
    print(a + a); //! source: use a; HIR: allowed a
}"""),
]

# A module, and what is found: a function, a part of the operation, and what is said.
TEXTS = [
    # What is in C comes back.
    ("""extern fn c() = "c"
        fn main() { local once @x: i64 store @x, 1:i64 call c() !1 store @x, 2:i64 return }""", [("main", "store @x, 2:i64", "let x may be assigned already")]),
    # What the program does before main.
    ("""global @::g: i64
        start fn start() uses @::g { local once @x: i64 store @x, 1:i64 store @x, 2:i64 store init @::g, 1:i64 return }
        fn main() { return }""", [("start", "store @x, 2:i64", "let x may be assigned already")]),
    ("""fn main() { local @a: i64 call show() with @a !1 store @a, 1:i64 call show() with @a !1 return }
        fn show() with @x: i64 { %v = load @x return }""", [("show", "%v = load @x", "x may be used before it is assigned")]),
    ("""fn main() { local @a: i64 store @a, 1:i64 call show() with @a !1 return }
        fn show() with @x: i64 { %v = load @x return }""", []),
    ("""fn main() { local once @a: i64 local once @b: i64 call set() with @a !1 call set() with @b !1 return }
        fn set() with once @x: i64 { store @x, 1:i64 return }""", []),
    ("""fn main() { local once @a: i64 call set() with @a !1 call set() with @a !1 return }
        fn set() with once @x: i64 { store @x, 1:i64 return }""", [("set", "store @x, 1:i64", "let x may be assigned already")]),
    # Only what main leads to counts.
    ("""fn main() { local @a: i64 store @a, 1:i64 call show() with @a !1 return }
        fn other() { local @b: i64 %v = load @b call show() with @b !1 return }
        fn show() with @x: i64 { %v = load @x return }""", []),
    # A storage goes from hand to hand, in whichever order the functions are.
    ("""fn main() { local @a: i64 call q() with @a !1 return } fn p() with @x: i64 { call r() with @x !1 return }
        fn q() with @y: i64 { call p() with @y !1 return } fn r() with @z: i64 { %v = load @z return }""",
     [("r", "%v = load @z", "z may be used before it is assigned")]),
    # Two names for one storage. The translation makes none, and it does not matter where the program does not get to.
    ("""fn main() { return } fn other() { local @a: i64 call two() with @a, @a !1 return } fn two() with @x: i64, @y: i64 { store @x, 1:i64 return }""", []),
    ("""fn main() { local @a: i64 call two() with @a, @a !1 return } fn two() with @x: i64, @y: i64 { store @x, 1:i64 %v = load @y return }""",
     [("two", "%v = load @y", "y may be used before it is assigned")], "not covered: in main, @a is handed to two twice\n"),
    # What a region that was left would have built is not there.
    ("""fn main() { block :l { local @a: i64[1] build init @a as $a { write $a, 1:i64 if true { break :l } else { } } %v = load @a } return }""", []),
    ("""fn main() { local @a: i64[1] block :l { build init @a as $a { write $a, 1:i64 if true { break :l } else { } } } %v = load @a return }""",
     [("main", "%v = load @a", "a may be used before it is assigned")]),
    # Of several functions of this name that run, the innermost is left.
    ("""fn main() { local @a: i64 call f(true) with @a !1 %v = load @a return }
        fn f(%c: bool) with @x: i64 { if %c { call f(false) with @x !1 } else { call g() with @x !1 } store @x, 1:i64 return }
        fn g() with @y: i64 { return from f }""", [("main", "%v = load @a", "a may be used before it is assigned")]),
    ("""fn main() { local @a: i64 call f(true) with @a !1 %v = load @a return }
        fn f(%c: bool) with @x: i64 { if %c { call f(false) with @x !1 store @x, 1:i64 return } else { store @x, 1:i64 call g() with @x !1 return } unreachable }
        fn g() with @y: i64 { return from f }""", []),
    # Where a program begins is also at each exported function, wherever main is.
    ("""export fn f() { call g() !1 return } fn main() { return } fn g() { local @x: i64 %v = load @x return }""",
     [("g", "%v = load @x", "x may be used before it is assigned")]),
    ("""export fn f() { return } fn main() { local @x: i64 %v = load @x return }""", [("main", "%v = load @x", "x may be used before it is assigned")]),
    # Of variables that it captures, the caller is not known. An array of its own has its elements.
    ("""fn main() { return } export fn f() with @x: i64 { %v = load @x return }""", [], "not covered: f is exported\n"),
    ("""fn main() { return } export fn f() with own @a: i64[>..] { return }""", []),
    # What a call goes on to do does not matter if it never returns.
    ("""fn main() { local @a: i64 call f() with @a !1 %v = load @a return } fn f() with @x: i64 { call f() with @x !1 return }""", []),
    # What is done when a call is left counts, in MIR.
    ("""fn main() { local @a: i64 call f() with @a !1 %v = load @a return }
        mir fn f() with @x: i64 { call g() free 0 left !1 { store @x, 1:i64 leave } store @x, 2:i64 return }
        fn g() { return from f }""", []),
    ("""fn main() { local @a: i64 call f() with @a !1 %v = load @a return }
        mir fn f() with @x: i64 { call g() free 0 left !1 { exit 1:i64 } store @x, 2:i64 return }
        fn g() { return from f }""", []),
    # And when a return from leaves with an array.
    ("""fn main() { local @a: i64 local @c: i64[>..] build init @c as $c { call f() with @a into $c !1 } %v = load @a return }
        fn f() with @x: i64 -> i64[>..] { call g() with @x !1 exit 0:i64 }
        mir fn g() with @x: i64 { return from f { build result 0 as $r { } } left { store @x, 1:i64 leave } }""", []),
]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose-ir", required=True, type=Path, help="goose-ir-past")
    ap.add_argument("--random", type=int, default=3000, metavar="N", help="how many random programs (default 3000)")
    ap.add_argument("--seed", type=int, default=0, help="the first of them (default 0)")
    args = ap.parse_args()
    tool, folder = args.goose_ir.resolve(), Path(tempfile.mkdtemp(prefix="goose-ir-")).resolve()

    def ir(command, file, *flags):
        r = subprocess.run([tool, command, *flags, "--stdlib", ROOT / "stdlib", file] if file.suffix == ".goose" else [tool, command, *flags, file],
                           cwd=ROOT, stdin=subprocess.DEVNULL, capture_output=True, timeout=30)
        return r.returncode, r.stdout.decode("utf-8", "backslashreplace"), r.stderr.decode("utf-8", "backslashreplace")

    def judge(file):
        """What each of the three finds, the names of which the checker may find more or less (as_checker.h), and why
        the file could not be looked at, if so."""
        found, may = {"checker": {}, "same": {}, "rules": {}}, (set(), set())
        for who, *flag in ("same", "--as-checker"), ("rules",):
            code, out, err = ir("check", file, *flag)
            found["checker"] = {(int(a), b, c): "" for a, b, c in PAST.findall(err)}
            for line in out.splitlines():
                m = FOUND.fullmatch(line)
                if not m or m[4] not in ("", WRITTEN):
                    return found, may, f"said: {line}"
                key = int(m[1]), KIND[m[3]], m[2]
                found[who][key] = found[who].get(key, m[4]) and m[4]        # Of several in one line, one may be when it runs.
            said = [s for s in err.splitlines() if s.startswith(("not covered: ", "mistake: ", "internal error")) or ": error: " in s]
            if flag and code == 4 and said and (m := MAY.fullmatch(said[0])):
                may = set(m[1].split()), set(m[2].split())
            elif said or code != bool(found[who]):
                return found, may, said[0] if said else f"exit code {code}"
        return found, may, ""

    def show(name, file, found):
        return "\n".join([name, f"    {file}", *(f"    line {a}: {b} {c}: {', '.join(w + found[w][a, b, c] for w in found if (a, b, c) in found[w])}"
                                               for a, b, c in sorted(set().union(*found.values())) if any((a, b, c) not in f for f in found.values()))])

    failed, counts = [], Counter()

    def example(i):
        name, text = EXAMPLES[i]
        file = folder / f"example{i}.goose"
        file.write_text(text)
        want = {"checker": {}, "same": {}, "rules": {}}
        for n, line in enumerate(text.splitlines(), 1):
            who = ""
            for part in line.partition("//!")[2].split(";"):
                if part.strip():
                    tag, _, what = part.rpartition(":")
                    who = tag.strip() or who
                    kind, var, *written = what.split()
                    for one in WHO[who]:
                        want[one][n, kind, var] = WRITTEN if written and one == "rules" else ""
        found, _, why = judge(file)
        if why or found != want:
            return f"{name}\n    {file} {why}\n    expected: {want}\n         got: {found}"

    def refused(file):
        text = file.read_text(encoding="utf-8")
        said = REFUSED.search(text)
        return (file, said, *judge(file)) if said else None

    def fine(file):
        found, _, why = judge(file)
        right = all(set(f) == set(found["checker"]) and all(kind == "allowed" for _, kind, _ in f) for f in found.values())
        return None if right and not why else show(f"in a program that is right: {why}", file, found)

    def random(seed):
        file = folder / f"random{seed}.goose"
        text = program(seed)
        file.write_text(text)
        found, may, why = judge(file)
        checker, same, rules = found.values()
        counts = Counter()
        # For where a reference leads to, or that it is kept in a recursive function, or for what the checker
        # has not found out after so many rounds: about one in 2,000.
        if any(s in why for s in ("re-binding", "references may only be passed down", " does not settle ")):
            file.unlink()
            return Counter(["random programs that are refused for something else"]), None
        wrong = why
        # The checker, and the analysis that does the same.
        more, less = set(checker) - set(same), set(same) - set(checker)
        if any(name not in may[0] for _, _, name in more) or any(kind != "again" or name not in may[1] for _, kind, name in less):
            wrong = wrong or "the analysis as the checker does it finds something else than the checker"
        counts["found by the checker"] += len(checker)
        counts["  and not by the analysis that does the same: of a function that calls itself and never returns"] += len(more)
        counts["  and what only that finds: a `let` that was assigned in a recursive cycle"] += len(less)
        # The rules, by which a defer does something where it runs, and a recursive call as well. So more
        # is assigned.
        more, less = set(same) - set(rules), set(rules) - set(same)
        if any(kind == "again" for _, kind, _ in more) or any(kind != "again" for _, kind, _ in less):
            wrong = wrong or "the rules differ from what the checker does in the wrong way"
        counts["found by the rules"] += len(rules)
        counts["  and not as the checker does it: a second value"] += len(less)
        counts["  and what is only found as the checker does it: a use"] += len(more)
        counts["programs with nothing wrong" if not rules else "programs with something wrong"] += 1
        # What happens, which the analysis has to have found where it happens.
        code, out, err = ir("run", file, "--unchecked")
        last = [s for s in err.splitlines() if not s.startswith("past: ") and ": warning:" not in s and not s.startswith(" ")][-1:]
        if code == 2 or last and last[0].startswith("mistake: "):
            m = MISTAKE.fullmatch(last[0]) if last else None
            if not m:
                wrong = wrong or f"running it: {last}"
            else:
                kinds = {k for (line, k, name), label in rules.items() if not label and name == (m[2] or m[4]) and (m[4] or line == int(m[1]))}
                if not kinds & ({"again"} if m[3] == "a value already" else {"part", "allowed"} if m[4] else {"use"}):
                    wrong = wrong or f"running it finds what the analysis does not: {last[0]}"
                counts["runs that use a part of an array without a value (found for that array, not for that place)" if m[4] else
                       "runs that give a let a second value" if m[3] == "a value already" else "runs that use a variable without a value"] += 1
        elif code not in (0, 1):
            wrong = wrong or f"running it: exit code {code} {last}"
        if not wrong:
            file.unlink()
        return counts, wrong and show(wrong, file, found)

    def module(i):
        text, want, *unclear = TEXTS[i]
        file = folder / f"text{i}.hir"
        file.write_text(f'module release\nfile 0 "a.goose"\n{text}\n')
        code, out, err = ir("check", file)
        lines = out.splitlines()
        right = len(lines) == len(want) and all(line.startswith(f"in {f}: {op}") and line.endswith(f": {what}") for line, (f, op, what) in zip(lines, want))
        return None if right and err == "".join(unclear) and code == (4 if unclear else bool(want)) else f"{text}\n    expected: {want}\n         got: {code} {out}{err}"

    listed = {ROOT / "test/errors_tc" / f for f in (HERE / "unassigned.txt").read_text().split()}
    right = [ROOT / f for f in (HERE / "covered.txt").read_text().split()] + sorted((HERE / "goose").glob("*.goose"))
    reasons = Counter()
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        failed += filter(None, pool.map(example, range(len(EXAMPLES))))
        failed += filter(None, pool.map(module, range(len(TEXTS))))
        failed += filter(None, pool.map(fine, right))
        got = set()
        for file, said, found, _, why in filter(None, pool.map(refused, sorted((ROOT / "test/errors_tc").glob("*.goose")))):
            if why:
                reasons["a global variable" if "globals initialize" in why else "a let with a value, or a parameter" if " to let " in why or "rebind let" in why
                        else re.sub(r".*:\d+: ", "", why)] += 1
                continue
            got.add(file)
            # Its error is one of those that are found.
            kinds, name = ({"use", "part"}, said[1]) if said[1] else ({"again"}, said[2])
            first = any(kind in kinds and var == name for _, kind, var in set(found["checker"]) & set(found["rules"]))
            if file not in listed or not first or set(found["checker"]) != set(found["same"]):
                failed.append(show("refused by the checker" if file in listed else "not in unassigned.txt", file, found))
            counts["programs of test/errors_tc"] += 1
        failed += [f"in unassigned.txt, but does not get to HIR: {f}" for f in sorted(listed - got)]
        for more, wrong in pool.map(random, range(args.seed, args.seed + args.random)):
            counts += more
            if wrong:
                failed.append(wrong)
    print("\n".join(failed[:12]))
    for reason, n in reasons.most_common():
        print(f"{n:6} of test/errors_tc not looked at: {reason}")
    for what, n in sorted(counts.items()):
        print(f"{n:6} {what}")
    for f in folder.iterdir():
        if not failed:
            f.unlink()
    if not failed:
        folder.rmdir()
    print(f"{len(failed)} FAILED" if failed else "passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
