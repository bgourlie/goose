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
]
