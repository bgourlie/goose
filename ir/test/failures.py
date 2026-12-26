"""Small programs that fail, or may, for compare.py: it runs each as HIR and as
the compiler builds it. They are spread over lines, so that the line that a
failure gives is compared as well."""

ENDS = {f"{s}{b}": (0, (1 << b) - 1) if s == "u" else (-(1 << b - 1), (1 << b - 1) - 1) for s in "iu" for b in (8, 16, 32, 64)}


def binary(t, a, op, b, count=None):
    return f"fn f(a: {t}, b: {count or t}) -> {t} {{\n    return a\n        {op}\n        b;\n}}\nfn main() {{\n    print(f({a}, {b}));\n}}\n"


def update(t, a, op, b):
    return f"fn main() {{\n    var a: {t} = {a};\n    a\n        {op}\n        {b};\n    print(a);\n}}\n"


def cast(t, a, to, how="as"):
    return f"fn f(a: {t}) -> {to} {{\n    return a\n        {how}\n        {to};\n}}\nfn main() {{\n    print(f({a}));\n}}\n"


PROGRAMS = []
for t, (lo, hi) in ENDS.items():
    PROGRAMS += [binary(t, hi, "+", 1), binary(t, hi, "+", 0), binary(t, lo, "-", 1), binary(t, lo, "-", 0), binary(t, hi, "*", 2),
                 binary(t, hi, "*", hi), binary(t, lo, "*", lo), binary(t, hi, "/", 0), binary(t, hi, "%", 0), binary(t, lo, "/", 3),
                 update(t, hi, "+=", 1), update(t, lo, "-=", 1), update(t, hi, "++", ""), update(t, lo, "--", ""), update(t, hi, "*=", 3),
                 update(t, hi, "/=", "(a - a)"), update(t, hi, "%=", "(a - a)")]
    bits = int(t[1:])
    for op in ("<<", ">>"):
        PROGRAMS += [binary(t, hi, op, n, "i64") for n in (0, bits - 1, bits, bits + 1, 64, -1)]
        PROGRAMS += [update(t, lo or 1, op + "=", n) for n in ("(1 + 1)", f"(a as i64 - a as i64 + {bits})")]
    if lo:
        PROGRAMS += [binary(t, lo, "/", -1), binary(t, lo, "%", -1), binary(t, lo, "*", -1), update(t, lo, "/=", "(a - a - 1)")]
        PROGRAMS += [f"fn f(a: {t}) -> {t} {{\n    return\n        -\n        a;\n}}\nfn main() {{\n    print(f({hi}));\n    print(f({lo}));\n}}\n"]
    for to, (least, most) in ENDS.items():
        if to != t:
            for a in {lo, hi, max(lo, least), min(hi, most), max(lo, least - 1), min(hi, most + 1)}:
                PROGRAMS += [cast(t, a, to), cast(t, a, to, "as!")]

PROGRAMS += [
    "fn main() {\n    assert(1 == 1);\n    assert(\n        1 ==\n        2);\n}\n",
    "fn main() {\n    print(1);\n    abort(\n        \"over \\\"here\\\"\\n\");\n}\n",
    "fn stop() -> i64 { abort(\n    \"no line of text\"); }\nfn main() {\n    print(1, 2, stop());\n}\n",
    "fn stop(n: i64) -> i64 {\n    if n > 1 { return n; }\n    abort(\"too small\");\n}\nfn main() {\n    print(stop(2));\n    print(stop(1));\n}\n",
    # Arrays. Each failure on a line of its own.
    *(f"fn main() {{\n    var a = [1, 2];\n    var xs: {t} = [1, 2];\n    let i = {i};\n    print(\n        {what});\n}}\n"
      for t in ("i64[3 - 1]", "i64[>..]", "i64[>..<]") for i in (-1, 1, 2, 9223372036854775807)
      for what in ("a[\n        i]", "xs[\n        i]", "[4, 5][i]", "[xs, xs][0][\n        i]" if "3" in t else "copy(xs)[\n        i]")),
    *(f"fn main() {{\n    let i: u64 = {i};\n    var xs: i64[>..] = [1, 2];\n    xs[0] = 5;\n    {what};\n    print(xs);\n}}\n"
      for i in (0, 2, 3, 9223372036854775808, 18446744073709551615)
      for what in ("xs[\n        i] = 7", "xs[\n        i] += 7", "xs.\n        pop_n(i)", "xs.resize(\n        i)", "xs.resize(\n        i & 9223372036854775811, 6)")),
    "fn main() {\n    var xs: i64[>..] = [1];\n    xs.pop();\n    print(xs);\n    print(1,\n        xs.pop());\n}\n",
    "fn main() {\n    var xs: i64[>..] = [1];\n    xs.resize(\n        -1, 5);\n}\n",
    # The same in a function with no `print` in it, of which the C comes from the IR.
    *(f"fn f(xs: i64[>..]&, n: i64) -> i64 {{\n    {what};\n    return xs.len;\n}}\nfn main() {{\n    var xs: i64[>..] = [1, 2];\n    print(f(xs, {n}));\n    print(f(xs, {n}));\n    print(f(xs, {n}));\n}}\n"
      for n in (-1, 0, 1, 2, 3) for what in ("xs.\n        pop()", "xs.\n        pop_n(n)", "xs.resize(\n        n)", "xs.resize(\n        n, 6)")),
    # What comes first: the length, the index, the value, then the check.
    "fn main() {\n    var xs: i64[>..] = [1, 2];\n    print(xs[\n        block { xs.push(5); 2 }]);\n}\n",
    "fn main() {\n    var g: i64[>..] = [1, 2, 3];\n    fn grow() -> i64 { g.push(4); 4 }\n    print(g[\n        0..grow()]);\n}\n",
    "fn main() {\n    var c: i64[2][2][>..] = [[[1, 2], [3, 4]]];\n    fn grow() -> i64 { c.push([[5, 6], [7, 8]]); 1 }\n"
    "    for x in c[\n        grow()][0] { print(x); }\n}\n",
    # The line of a check is that of the bracket.
    *(f"fn main() {{\n    let a = [[1], [2]];\n    let n = {n};\n    {what}\n}}\n" for n in (1, 5) for what in (
        "print(\n        a\n        [\n        n\n        ]);", "print(\n        a\n        [\n        n\n        ..\n        ]);",
        "for x in\n        a\n        [\n        n\n        ] { print(x); }")),
    "fn f() -> i64 { print(\"f\"); return 3; }\nfn main() {\n    var xs: i64[>..] = [1];\n    xs.resize(\n        -1, f());\n}\n",
    "fn main() {\n    var xs: i64[>..] = [1];\n    xs[0] /=\n        xs.len - 1;\n}\n",
    "fn f(a: i8[2], b: i8[2]) {\n    print(a +\n        b);\n    print(-\n        a);\n    print(a /\n        b);\n}\n"
    "fn main() {\n    f([1, 2], [3, 4]);\n    f([1, 2], [3, 0]);\n}\n",
    "fn f(var a: i8[2], b: i8[2]) {\n    a *=\n        b;\n    print(a);\n}\nfn main() {\n    f([1, 2], [3, 4]);\n    f([1, 64], [3, 2]);\n}\n",
    "fn main() {\n    let a: i8[2] = [1, -128];\n    print(\n        -a);\n}\n",
    "fn main() {\n    var a = [1, 2];\n    a /=\n        [1, 0];\n}\n",
    "fn main() {\n    let a = [\n        [1, 2],\n        [3, 4]];\n    var i = 0;\n    while a[\n        i] != [0, 0] { i++; }\n}\n",
    # A check in a function without a print, for each kind of array. The first call succeeds:
    # today's compiler removes the check of a slice that always fails (#637).
    *(f"fn at(a: {t}, i: i64) -> i64 {{\n    return a\n        [\n        i];\n}}\nfn main() {{\n    var a: {of} = [1, 2, 3];\n    print(at({arg}, 1));\n    print(at({arg}, {i}));\n}}\n"
      for t, of, arg in (("i64[3]&", "i64[3]", "a"), ("i64[>..]&", "i64[>..]", "a"), ("i64[:]", "i64[3]", "a[..]")) for i in (-1, 2, 3, 77)),
    *(f"fn part(a: {t}, i: i64, k: i64) -> i64 {{\n    return a\n        [\n        i..k].len;\n}}\n"
      f"fn main() {{\n    var a: {of} = [1, 2, 3];\n    print(part({arg}, 1, 3));\n    print(part({arg}, {i}, {k}));\n}}\n"
      for t, of, arg in (("i64[3]&", "i64[3]", "a"), ("i64[>..]&", "i64[>..]", "a"), ("i64[:]", "i64[3]", "a[..]")) for i, k in ((-1, 2), (2, 1), (1, 4), (0, 3), (3, 3), (-2, -1))),
    # Text with a byte that is 0, as what a function ends with.
    "fn stop(n: i64) -> i64 {\n    if n > 1 { return n; }\n    abort(\"a\\0b\");\n}\nfn main() {\n    print(stop(2));\n    print(stop(1));\n}\n",
    # Text that is not there as a slice.
    *(f"fn main() {{\n    var a{t} = \"a line\\n\";\n    {more}\n}}\n" for t in (": u8[7]", ": u8[>..]", "") for more in (
        "abort(\n        a);", "let r .= a;\n    abort(\n        r);")),
    # What takes the place of the array that is being built never gets finished.
    *(f"fn f(c: bool) -> i64 {{\n    {how} block {{ [1, if c {{ break [7, abort(\n        \"stop\")]; }} else {{ 2 }}] }};\n    return xs[0];\n}}\n"
      "fn main() {\n    print(f(false));\n    print(f(true));\n}\n" for how in ("var xs: i64[>..] = [5];\n    xs =", "let xs: i64[>..] =", "let xs: i64[2] =")),
    # What never returns can stand for a value of any type.
    "fn stop() -> i64[>..] { abort(\"stop\"); }\nfn main() {\n    let a: bool[>..] =\n        stop();\n    print(a);\n}\n",
    "fn stop() -> i64[>..], i64 { abort(\"stop\"); }\nfn main() {\n    let a, b =\n        stop();\n    print(a, b);\n}\n",
    # A failure in the library is at its caller's.
    f"import std;\nfn main() {{\n    print(\n        abs(\n            {ENDS['i64'][0]}));\n}}\n",
    "import std;\nfn f(a: i64) -> i64 {\n    rem(a,\n        a - 6)\n}\nfn main() { print(f(8)); print(\n    f(6)); }\n",
    # Constants of the smallest value there is, and of another type than they are declared with.
    *(f"let LOW: {t} = {lo};\nfn main() {{\n    print(\n        -\n        LOW);\n}}\n" for t, (lo, hi) in ENDS.items() if lo),
    "let ALL = ~0;\nfn main() {\n    var n = 0;\n    for i: u8 in ALL..256 { n++; }\n    let k: u8 = ALL;\n    print(n, k);\n}\n",
    # What a function ends with can be a loop that never does.
    "fn stop() -> bool { exit(7); }\nfn f() -> i64 { while stop() {} }\nfn main() { print(f()); }\n",
    "fn stop() -> i64 { exit(7); }\nfn f() -> i64 { for i in 0..stop() {} }\nfn main() { print(f()); }\n",
    # As many alternatives as this would nest too deeply, one in the other.
    f"fn f(n: i64) -> i64 {{ match n {{ {', '.join(map(str, range(0, 4000, 2)))} => 1, _ => 0 }} }}\nfn main() {{ print(f(0), f(3998), f(3), f(4000)); }}\n",
    "fn f() -> i64 { print(\"f\"); return 1 / (\n    zero()); }\nfn zero() -> i64 { return 0; }\nfn main() { print(\n    f()); }\n",
    *(f"fn main() {{\n    print(1);\n    exit({n});\n}}\n" for n in (0, 1, 3, 255, 256, -1)),
    "recursive fn f(n: i64) -> i64 { return f(n + 1) + 1; }\nfn main() { print(f(0)); }\n",
    # A global that nothing uses, and one that is a constant.
    "let xs = [1, 2, 3];\nlet N = 3;\nlet M = N * 2 + 1;\nfn main() { print(N, \" \", M); }\n",
    # A constant that adapts, where the computation is the operand's.
    "fn main() {\n    let k = 9;\n    let x: u8 = 1 <<\n        k;\n    print(x);\n}\n",
    "fn f(k: i64) {\n    let x: u8 = 1 <<\n        k;\n    print(x);\n}\nfn main() { f(7); f(9); }\n",
    "fn f(k: i64) {\n    let x: i64 = (1 << k) +\n        (3 << k);\n    print(x);\n}\nfn main() { f(7); f(62); }\n",
    "fn f(a: i32) {\n    let x: i64 =\n        a *\n        a;\n    print(x);\n}\nfn main() { f(7); f(70000); }\n",
    # The index is checked again for each element, as the array can be another one.
    "fn main() {\n    var c: i64[2][>..] = [[1, 2], [3, 4]]; var d: i64[2][>..] = [[5, 6]];\n    var r .= c; let i = c.len - 1;\n"
    "    for x in r[i] { print(x); r .= d; }\n}\n",
    "fn main() { var n: u64 = 18446744073709551615; exit(n); }\n",
    # A message that looks like the compiler's.
    "fn main() { abort(\"a.goose:1: error: no\"); }\n",
    # A function in a defer that nothing ever comes to.
    """fn f(n: i64) {
    defer { var x = n; let r .= x; fn add() { r += 1; } add(); print(x); }
    loop {
        print("round");
        assert(n > 7);
    }
}
fn main() { f(1); }
""",
]

# More than fit, even if their number times 8 wraps around to a small one. Of the C of the compiler's own generator,
# clang makes one memset, which has only a few bytes to write then. So this is for a C compiler that does not.
WRAPS = [
    "fn fill(a: i64[>..]&, n: i64) { for i in n { a.push(0); } }\nfn main() {\n    let a: i64[>..] = [];\n    var n = 1;\n    for i in 61 { n = n * 2; }\n    fill(a, n + 1);\n    print(a.len);\n}\n",
]

# The compiler's own generator gives something else for these: it has a result where the
# caller wants it, and lets what the same `return` does after that change it.
OTHERWISE = ["""fn changed(n: i64) -> i64[>..], i64 { var out: i64[>..] = [n, 1]; return out, { out.push(5); out[0] = 7; out.len }; }
fn less(n: i64) -> i64[>..], i64 { var out: i64[>..] = [n, 1, 2]; return out, { out.clear(); out.push(8); out.len }; }
fn through(n: i64) -> i64[>..], i64 {
    var out: i64[>..] = [];
    let r .= out.push(n);
    return out, { r = 9; r + out[0] };
}
fn between(n: i64) -> i64[>..], i64, i64[>..] { var a: i64[>..] = [n, 3]; return a, { a.push(6); a.len }, a; }
fn called(n: i64) -> i64[>..], i64 {
    var out: i64[>..] = [n];
    fn more() -> i64 { out.append([4, 5]); return out.len; }
    return out, more();
}
fn handed(n: i64) -> i64[>..], i64 { var out: i64[>..] = [n]; return out, pushed(out) + pushed(out); }
fn pushed(xs: i64[>..]&) -> i64 { xs.push(xs.len); return xs.len; }
fn main() {
    var all: i64[>..] = [];
    for n in 4 {
        { let a, b = changed(n); print(a, b); all.append(a); }
        { let a, b = less(n); print(a, b); all.append(a); }
        { let a, b = through(n); print(a, b); all.append(a); }
        { let a, b, c = between(n); print(a, b, c); all.append(c); }
        { let a, b = called(n); print(a, b); a.push(all.len); print(a); }
        { let a, b = handed(n); print(a, b); a.push(all.len); print(a); }
    }
    print(all);
}
""", """fn rounds(n: i64) {
    for i in n { var k = i; let a: i64[>..] = loop { k += 1; break [k, i, if k < 4 { continue; } else { 99 }]; }; print(a, a.len); }
}
fn main() { rounds(5); }
"""]
