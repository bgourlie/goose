"""Tests of goose-ir (ir/README.md):

    python ir/test/run.py --goose-ir build/ir/goose-ir

Text form: each program in programs/ is written in the standard form, so
printing what was read must give it back, comments and blank lines apart, and
doing that again changes nothing. Every operation there is must occur in one
of them. types.hir holds what `print --types` gives for it, with a value of
each origin. Text laid out in other ways is read as well, and text that is not
HIR gives the message and line expected.

Verifier: it finds nothing in these programs, and what wrong.py says in the programs
there. goose-ir-shape, which must lie beside goose-ir, tests it on what cannot
be written as text.

Interpreter: each of programs/ gives what its .out holds, which is what the
program prints, then its error and its exit code unless that is 0. runs.py has
small programs with what they print and how they end. And goose-ir-shape runs
what the verifier lets through, and expects the same from it when it has been
printed and read.

Translation: forms.hir and roots.hir in goose/ are the HIR of the programs beside
them, and those in single/ what each function gives by itself. What is refused or not
covered is said to be. What the translation does is compare.py's to test, but for WRONG:
programs that goose itself gets wrong, as far as we know, with what they should print."""
import argparse
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from itertools import zip_longest
from pathlib import Path

import places
import runs
import shared
from wrong import FLOW, OTHERS, RIGHT, STACKS, TYPES

HERE = Path(__file__).resolve().parent
STDLIB = ("--stdlib", HERE.parents[1] / "stdlib")
HEAD = 'module debug\nfile 0 "a.goose"\n'

# (name, input, expected output): what the reader accepts beside the standard
# form.
LAYOUTS = [
    ("one line, comments, and escapes in text",
     'module release file 0 "a\\\\b.goose" file 1 "std.goose" library // two files\n'
     'fn f(%a:i64,%b:bool)with own@xs:u8[>..],@r:i64&->i64,bool!1:7{print as$t{render$t,"\\x41\\t\\"\\xff\\r\\n"}'
     '%c=add %a,-1:i64!3 return %c,%b}\n',
     'module release\nfile 0 "a\\\\b.goose"\nfile 1 "std.goose" library\n\n'
     'fn f(%a: i64, %b: bool) with own @xs: u8[>..], @r: i64& -> i64, bool !1:7 {\n'
     '    print as $t {\n        render $t, "A\\t\\"\\xff\\r\\n"\n    }\n'
     '    %c = add %a, -1:i64 !3\n    return %c, %b\n}\n'),
    ("a let without a value", HEAD + "fn f() with own @a: i64[>..], once @b: i64& in @c, @c: i64 { local once@d:i64 return }\n",
     HEAD + "\nfn f() with own @a: i64[>..], once @b: i64& in @c, @c: i64 {\n    local once @d: i64\n    return\n}\n"),
    ("an empty left block, which is wrong", HEAD + "mir fn f()->i64[>..]{return from f{build result 0 as$r{}}left{}}",
     HEAD + "\nmir fn f() -> i64[>..] {\n    return from f {\n        build result 0 as $r {\n        }\n    } left {\n    }\n}\n"),
    ("functions in C", HEAD + 'extern  pure fn a(%x:i32)->i32="abs" extern fn b()="b" export"c"fn d(){return}\n',
     HEAD + '\nextern pure fn a(%x: i32) -> i32 = "abs"\n\nextern fn b() = "b"\n\nexport "c" fn d() {\n    return\n}\n'),
    ("functions without a body, and what they may leave",
     HEAD.replace("debug", "debug lacks start functions") + "export declare fn a(%x:i64)->i64 return from{?,b,a.c}!2 declare fn b()return from{} declare fn a.c()with own@y:i64[>..]!3 export fn d(){return}\n",
     HEAD.replace("debug", "debug lacks start functions") + "\nexport declare fn a(%x: i64) -> i64 return from { ?, b, a.c } !2\n\ndeclare fn b() return from {}\n\n"
     "declare fn a.c() with own @y: i64[>..] !3\n\nexport fn d() {\n    return\n}\n"),
    ("types",
     HEAD + "fn f(%a: i8, %b: u64[:][3], %c: i64[2]&[>..]&, %d: bool[:]) with @e: i16[4][>..]&[:] { return }\n",
     HEAD + "\nfn f(%a: i8, %b: u64[:][3], %c: i64[2]&[>..]&, %d: bool[:]) with @e: i16[4][>..]&[:] {\n    return\n}\n"),
    *((f"the ends of {t}", HEAD + f"fn f() {{ return {lo}:{t}, {hi}:{t} }}",
       HEAD + f"\nfn f() {{\n    return {lo}:{t}, {hi}:{t}\n}}\n") for bits in (8, 16, 32, 64) for t, lo, hi in
      ((f"u{bits}", 0, (1 << bits) - 1), (f"i{bits}", -(1 << bits - 1), (1 << bits - 1) - 1))),
    ("nesting as deep as it may be",
     HEAD + "fn f(%a: i64" + "[:]" * 500 + ") { " + "scope { " * 499 + "}" * 499 + " }",
     HEAD + "\nfn f(%a: i64" + "[:]" * 500 + ") {\n" + "".join("    " * min(i, 40) + "scope {\n" for i in range(1, 500)) +
     "".join("    " * min(i, 40) + "}\n" for i in range(499, -1, -1))),
    ("roots",
     HEAD + "fn f(%a:i64&in #1 exact,%b:u8[:]static|in #2 of g|outlives@x of g)with own@h:i64&[>..]in #1|outlives #3 given outlives #3,@r:i64&nowhere"
     "->i64&in #1,i64,i64[:]in@r of g|static{unreachable}fn g()with@x:u8,@r:i64[3]{unreachable}",
     HEAD + "\nfn f(%a: i64& in #1 exact, %b: u8[:] static | in #2 of g | outlives @x of g) with own @h: i64&[>..] in #1 | outlives #3 given outlives #3, "
     "@r: i64& nowhere -> i64& in #1, i64, i64[:] in @r of g | static {\n    unreachable\n}\n\nfn g() with @x: u8, @r: i64[3] {\n    unreachable\n}\n"),
    ("an operation after a return",
     HEAD + "fn f(%a: i64) -> i64, i64 { return %b, %c = call f(%a) return from f, %a, %a %d = add %b, %c }",
     HEAD + "\nfn f(%a: i64) -> i64, i64 {\n    return\n    %b, %c = call f(%a)\n    return from f, %a, %a\n"
     "    %d = add %b, %c\n}\n"),
    ("a call of a later function, and empty blocks",
     HEAD + "fn f(%c: bool) { if %c { } if %c { } else { } if %c { } else { return } %x = call g#2() return }\n"
     "fn g#2() -> i64 { unreachable }\n",
     HEAD + "\nfn f(%c: bool) {\n    if %c {\n    }\n    if %c {\n    }\n    if %c {\n    } else {\n        return\n    }\n"
     "    %x = call g#2()\n    return\n}\n\nfn g#2() -> i64 {\n    unreachable\n}\n"),
]

# (input after HEAD or in place of it, line, message)
ERRORS = [
    ("", 3, None),
    ("fn f() { frob }", 3, "unknown operation frob"),
    ("fn f() { build it @x as $d { } }", 3, "unknown operation build it"),
    ("fn f() {\n    %a = add %b, 1:i64\n}", 4, "unknown name %b"),
    ("fn f() { store @a, 1:i64 }", 3, "unknown name @a"),
    ("fn f() { write $d, 1:i64 }", 3, "unknown name $d"),
    ("fn f() { break :l }", 3, "unknown name :l"),
    ("fn f() { call g() }", 3, "unknown function g"),
    ("fn f(%a: i64) {\n    %a = add 1:i64, 1:i64\n}", 4, "%a is already defined in f"),
    ("fn f() { local @a: i64\n local @a: i64 }", 4, "@a is already defined in f"),
    ("fn f() { loop :l { } loop :l { } }", 3, ":l is already defined in f"),
    ("fn f() { return }\nfn f() { return }", 4, "function f is already defined"),
    ("fn f(%a: i65) { return }", 3, "unknown type i65"),
    ("fn f(%a: i08) { return }", 3, "unknown type i08"),
    ("fn f(%a: f64) { return }", 3, "unknown type f64"),
    ("fn f(%a: i64&&) { return }", 3, "there are no references to references"),
    ("fn f() { local @a: i64& in @b }", 3, "there is no @b in f"),
    ("fn f() { local @a: i64& static |\n in }", 4, "expected storage or a class, found }"),
    ("fn f() { local @a: i64& static | on @a }", 3, "expected static, in or outlives, found on"),
    ("fn f() { local @a: i64& static | nowhere }", 3, "expected static, in or outlives, found nowhere"),
    ("fn f(%a: i64& in #0) { return }", 3, "classes are numbered from 1"),
    ("fn f(%a: i64& in #a) { return }", 3, "expected a class, found a"),
    ("fn f() cycle 0 { return }", 3, "cycles are numbered from 1"),
    ("mir declare fn f()", 3, "expected 'fn', found declare"),
    ("mir fn f() { call f() free }", 3, "expected a stack's number, found }"),
    ("mir fn f() { local @a: i64[>..] take @a }", 3, "expected a stack's number, found @a"),
    ("mir fn f() -> i64[>..] { local @a: i64[>..] take result @a }", 3, "expected a result's number, found @a"),
    ("mir fn f() -> i64[>..] { local @a: i64[>..] return { keep result -1, @a } }", 3, "-1 is out of range for a result's number"),
    ("mir fn f() { local @a: i64[>..] take -1, @a }", 3, "-1 is out of range for a stack's number"),
    ("mir fn f() { print 2147483648 as $t { } }", 3, "2147483648 is out of range for a stack's number"),
    ("fn f() { local @a: i64[>..] build init @a 0 as $a { } }", 3, "expected 'as', found 0"),
    ("fn f() {\n local @a: i64& in @b of g\n return }", 4, "there is no function g"),
    ("fn f() {\n local @a: i64& in @b of g\n return }\nfn g() { return }", 4, "there is no @b in g"),
    ("fn f(%a: i64[>..][2]) { return }", 3, "i64[>..] cannot be an element"),
    *((f"fn f() {{ return {n}:{t} }}", 3, f"{n} does not fit in {t}") for bits in (8, 16, 32, 64) for n, t in
      ((1 << bits, f"u{bits}"), (-1, f"u{bits}"), (1 << bits - 1, f"i{bits}"), (-(1 << bits - 1) - 1, f"i{bits}"))),
    ("fn f() { return 1:bool }", 3, "1 cannot be a bool"),
    ("fn f() { return 1 }", 3, "expected ':', found }"),
    ("fn f(%a: i64&) { %b = load %a }", 3, "expected a place, found a value"),
    ("fn f(%a: i64) { %b = load %a.* }", 3, "load: .* of i64, which is no reference"),
    ("fn f(%a: i64&) { %b = load %a.*[0:i64 < 1:i64] }", 3, "load: index into i64, which has no elements"),
    ("fn f(%a: i64[:]) { %b = load %a[0:i64] }", 3, "expected '<', found ]"),
    ("fn f(%a: i64) { %n = len %a }", 3, "len: i64 has no elements"),
    ("fn f() { local @a: i64[>..] %b = load @a }", 3, "i64[>..] cannot be a value"),
    ("fn f(%a: i64[>..]) { return }", 3, "i64[>..] cannot be a value"),
    ("fn f() { %a = if true -> i64[>..] { } }", 3, "i64[>..] cannot be a value"),
    ("fn f() { local @a: i64& %b = ref @a }", 3,
     "ref: a reference to i64&: there are no references to references"),
    ("fn f() { local @a: i64&[>..] for ref %x in @a { } }", 3,
     "for ref: a reference to i64&: there are no references to references"),
    ("fn f(%a: i64) { add %a, %a }", 3, "add gives one value"),
    ("fn f(%a: i64&) { %b = store %a.*, 1:i64 }", 3, "store gives no value"),
    ("fn f() { %a, %b = if true { } }", 3, "if gives at most one value"),
    ("fn f() { %a = text 1:i64 }", 3, "expected text, found 1"),
    ("fn f() { %a = if true { } }", 3, "if needs the type of its value"),
    ("fn f() { loop -> i64 { } }", 3, "the value of loop has no name"),
    ("fn f() { call g() }\nfn g() -> i64, i64[>..], bool { return }", 3, "g gives 2 values, not 0"),
    ("fn f() { %a, %b, %c = call g() }\nfn g() -> i64, i64[>..], bool { return }", 3, "g gives 2 values, not 3"),
    ("fn f() -> i64[>..] { build result 0 as $d { } }", 3, "build result is outside a return"),
    ("fn f() -> i64[>..] { return { build result 1 as $d { } } }", 3, "f has no result 1"),
    ("fn f() -> i64 { return { build result 0 as $d { } } }", 3, "result 0 of f is a value, which is not built"),
    ("fn f() { local @a: i64 build init @a as $d { } }", 3, "build init: i64 has no elements"),
    ("fn f(%a: i64[:]) { for %x, %i, %j in %a { } }", 3, "a for binds an element and an index"),
    ("fn f() { count %i, %j = 0:i64, 1:i64 { } }", 3, "a count binds one value"),
    ("fn f() { return !1:4 }", 3, "there is no file 1"),
    ("fn f() { scope {\n return", 3, "a '{' has no '}'"),
    ('fn f() { abort "a\n" }', 3, "text without an end"),
    ('fn f() { abort "\\q" }', 3, "unknown escape \\q"),
    ('fn f() { abort "\\x4" }', 3, "\\x needs two hexadecimal digits"),
    ('fn f() { abort "\\x-1" }', 3, "\\x needs two hexadecimal digits"),
    ('fn f() { abort "\\xf', 3, "\\x needs two hexadecimal digits"),
    ("fn f() { ~ }", 3, 'unexpected character "~"'),
    ("fn f() { ? }", 3, "expected an operation, found ?"),
    ("declare fn f() { return }", 3, "expected 'fn', found {"),
    ("fn f() return from { } { return }", 3, "expected '{', found return"),
    ("declare fn f() return { g }", 3, "expected 'from', found {"),
    ("declare fn f() return from { g ? }", 3, "expected '}', found ?"),
    ("declare fn f() return from { g, }", 3, "expected a function, found }"),
    ("declare fn f()\n return from { ?,\n g }", 5, "there is no function g"),
    ("declare fn f() return from { g }\ndeclare fn h()", 3, "there is no function g"),
    ("declare export fn f()", 3, "expected 'fn', found export"),
    ("fn f() -> i64[>..] { local @a: i64[>..] return { build result 0 as $r { move $r, 1:i64 } } }", 3, "expected a place, found a value"),
    ("fn f() { é }", 3, 'unexpected character "\\xc3"'),
    ("fn f() { %+ = 1 }", 3, "a name must follow %"),
    ("fn f() { %1 = 1 }", 3, "a name must follow %"),
    ("fn 1() { return }", 3, "expected a function's name, found 1"),
    ("fn f() { loop :a.b { } }", 3, "expected a label, found a.b"),
    ("fn f(%a: i64) {\n %b = add %a\n %c = add %a, %a\n}", 4, "expected ',', found the end of the line"),
    ("fn f(%a: i64) {\n %b = add %a, 2\n}", 4, "expected ':', found the end of the line"),
    ("fn f(%a: i64) {\n return %a,\n}", 4, "expected a value, found the end of the line"),
    ("fn f() {\n return 2:i64\n 1:i64\n}", 5, "expected an operation, found 1"),
    ("fn f(%a: i64) { return %a { } }", 3, "expected an operation, found {"),
    ("fn f(%a: i64) { return from f, %a { } }", 3, "expected an operation, found {"),
    ("fn f() { " + "scope { " * 1000 + "}" * 1000 + " }", 3, "blocks nested too deeply"),
    ("fn f(%a: i64" + "[:]" * 1001 + ") { return }", 3, "a type nested too deeply"),
    ("local", 3, "expected 'fn', found local"),
    (("fn f() { return }\n",), 1, "expected 'module', found fn"),
    (("module fast\n",), 1, "expected debug or release, found fast"),
    (("module debug lacks\n",), 1, "expected start or functions, found end of file"),
    (('module debug\nfile 1 "a"\n',), 2, "expected file 0"),
    (('module debug\nfile 0 "a\\x00"\n',), 2, "a file's name has no zero byte"),
    ("fn f() -> i64[>..] { exit 0:i64 } mir fn g() { return from f { build result 0 as $r { } } left { build result 0 as $s { } leave } }", 3, "build result is outside a return"),
    ("mir fn f() -> i64[>..] { return { build result 0 as $r { } } left { leave } }", 3, "unknown operation left"),
]


# Programs that there is no HIR for: exit code, and what is said.
WITHOUT = [
    ("export \"c_f\" fn f() { }\nfn main() { }", 0, ""),
    ("export fn f(x: f64) { }\nfn main() { }", 4, "not covered: a.goose:1: a float\n"),
    ("fn f(n: i64) { if n > 0 { let x = 1.5; } }\nfn main() { f(1); }", 4, "not covered: a.goose:1: a float\n"),
    ("fn main() {\n    print(x);\n}", 1, "a.goose:2: error: unknown identifier: x\n"),
    ("fn f() {}", 1, "program needs exactly one global fn main()\n"),
    ("fn main() {\n    let x = 1.5;\n}", 4, "not covered: a.goose:2: a float\n"),
    # It prints, though its value is known.
    ("let N = { print(1); 2 };\nfn main() { print(N); }", 0, ""),
    ("let ZERO = 0;\nlet N = 1 / ZERO;\nfn main() { }", 1, "goose runtime error: division by zero (a.goose:2)\n"),
    # One that nothing uses is in the way only if it does something.
    ("var xs: u8[..] = [1, 2];\nfn main() { }", 0, ""),
    ("var xs: u8[..] = [1, 2];\nfn main() {\n    print(xs);\n}", 4, "not covered: a.goose:3: an array of another kind\n"),
    ("var xs: u8[..] = [..4];\nfn main() { }", 4, "not covered: a.goose:1: an array of another kind\n"),
    ("let xs: u8[>..] = [0; 9000000000000];\nfn main() { }", 3, "stopped: an array is too large\n"),
    ("fn f(c: bool) { " + "if c { " * 1000 + "}" * 1001 + "\nfn main() { f(true); }", 4, "not covered: a.goose:1: blocks nested this deeply\n"),
    ("fn f(c: bool) { " + "if c { " * 999 + "}" * 1000 + "\nfn main() { f(true); }", 0, ""),
    *(("fn main() { let a0 = [1];" + "".join(f" let a{i} = [a{i - 1}];" for i in range(1, n)) + " }", *what)
      for n, what in ((1001, (4, "not covered: a.goose:1: types nested this deeply\n")), (1000, (0, "")))),
    ("fn f() { }\nfn main() {\n    f;\n}", 4, "not covered: a.goose:3: a function value\n"),
    ("var n = 1;\nfn main() {\n    print(n);\n}", 0, ""),
    ("fn main() {\n    fn leave() { return 1 from main; }\n    leave();\n}", 4, "not covered: a.goose:1: a result of main\n"),
]

# What each function gives by itself: a command, its exit code, and what it says.
SINGLE = [
    ("fn f() -> i64 { let x = 1.5; return 2; }\nfn main() { print(f()); }", {
        "functions": (0, "main, a.goose:2\nf, a.goose:1: not covered: a.goose:1: a float\n"),
        "verify": (0, ""),
        "run": (3, "stopped: it calls f, which has no body here\n"),
        "check": (4, "not covered: f has no body here\n"),
        "leads": (4, "not covered: f has no body here\n"),
    }),
    ("var n = 1;\nfn main() { print(1); n = 2; }\nfn f() { }", {
        "functions": (0, "main, a.goose:2: not covered: a.goose:2: a global variable\n"),
        "print": (0, "module release lacks functions\n"),
        "run": (3, "stopped: main is not in the module\n"),
    }),
    # What the program does before main could be all of it.
    ("var z = 0;\nlet g = 1 / z;\nfn main() { }", {
        "print": (0, 'module release lacks start\nfile 0 "a.goose"\n\nfn main() !3 {\n    return !3\n}\n'),
        "run": (3, "stopped: what the program does before main is not in the module\n"),
        "check": (4, "not covered: what the program does before main is not in the module\n"),
        "leads": (4, "not covered: what the program does before main is not in the module\n"),
    }),
    # One by itself is as if a program had only that.
    ("fn main() { let x = 1.5; go(1); }\nfn go(n: i64) { if n > 0 { print(n); } }", {
        "functions": (0, "main, a.goose:1: not covered: a.goose:1: a float\ngo, a.goose:2\n"),
        "run": (3, "stopped: main is not in the module\n"),
        "check": (4, "not covered: some of the program's functions are not in the module\n"),
        "leads": (4, "not covered: some of the program's functions are not in the module\n"),
    }),
    # C can call it with anything.
    ("export fn f(s: const u8[:]) -> const u8[:] { return s; }\nfn main() { print(f(\"a\")); }", {
        "run": (0, "a\n"),
        "check": (0, ""),
        "leads": (4, "not covered: f is exported\n"),
        "run --leads": (3, "stopped: f is exported\n"),
    }),
    # What makes a global calls one, and one is called by a function that is not covered and has a variable for it.
    ("fn one() -> i64 { return 1; }\nvar g = one();\nfn main() { var n = g; fn inner() { n = 2; } inner(); }", {
        "functions": (0, "main, a.goose:3: not covered: a.goose:3: a global variable\none, a.goose:1\ninner, a.goose:3\n"),
        "check": (4, "not covered: what the program does before main is not in the module\n"),
    }),
    ("fn main() { let x = 1.5; var n = 1; fn inner() { n = 2; } inner(); }", { "check": (4, "not covered: some of the program's functions are not in the module\n") }),
    # An initializer has functions too, one of them called main, and variables that they capture.
    ("let g = block { let n: i64; fn main(d: bool) { if d { n = 1; return; } n = 2; } main(false); n };\nfn main() { let x = 1.5; }", {
        "functions": (0, "main, a.goose:2: not covered: a.goose:2: a float\nmain, a.goose:1\n"),
        "print": (0, 'module release lacks start functions\nfile 0 "a.goose"\n\nexport fn main#2(%d: bool) with once @n: i64 !1 {\n    if %d !1 {\n'
                  '        store @n, 1:i64 !1\n        return !1\n    }\n    store @n, 2:i64 !1\n    return !1\n}\n'),
    }),
    ('export "c_main" fn main() { }', { "print": (0, 'module release\nfile 0 "a.goose"\n\nexport fn main() !1 {\n    return !1\n}\n') }),
    # The checker finds out in its second round that the return is never reached.
    ("fn outer() -> i64 {\n    recursive fn go(n: i64) -> i64 {\n        let x = 1.5;\n        go(n - 1);\n        return 1 from outer;\n    }\n    return go(3);\n}\n"
     "fn main() { print(outer()); }", {
        "verify": (0, ""),
        "functions": (0, "main, a.goose:9\nouter, a.goose:1\ngo, a.goose:2: not covered: a.goose:3: a float\n"),
    }),
    ("fn deep() -> i64" + "[1]" * 1001 + " { abort(\"no\"); }\nfn main() { deep(); }", {
        "functions": (0, "main, a.goose:2: not covered: a.goose:1: types nested this deeply\ndeep, a.goose:1: not covered: a.goose:1: types nested this deeply\n"),
        "verify": (0, ""),
    }),
    # No value has the type that is too deep.
    ("fn deep(n: i64) -> i64 { if n > 5 { let xs: i64" + "[1]" * 1001 + " = abort(\"no\"); }\n    return n; }\nfn half(n: i64) -> i64 { return n / 2; }\nfn main() { print(half(6)); print(deep(2)); }", {
        "functions": (0, "main, a.goose:4\nhalf, a.goose:3\ndeep, a.goose:1: not covered: a.goose:1: types nested this deeply\n"),
        "verify": (0, ""),
        "run": (3, "3\nstopped: it calls deep, which has no body here\n"),
    }),
    # One in C has no HIR either. Only if it is main does the program miss it.
    ("extern fn abs(x: i32) -> i32;\nfn main() { abs(-1); }", { "functions": (0, "main, a.goose:2: not covered: a.goose:2: an extern fn\n") }),
    ("extern fn main();", {
        "functions": (0, "main, a.goose:1: not covered: a.goose:1: an extern fn\n"),
        "run": (3, "stopped: main is not in the module\n"),
        "check": (4, "not covered: some of the program's functions are not in the module\n"),
        "leads": (4, "not covered: some of the program's functions are not in the module\n"),
    }),
    # What is returned to has to be declared, with all of its parameters and what it captures.
    ("struct P { x: i64 }\nfn f(p: P) -> i64 {\n    fn g() { return 1 from f; }\n    g();\n    return p.x;\n}\nfn main() { print(f(P { 3 })); }", {
        "functions": (0, "main, a.goose:7: not covered: a.goose:2: a struct\nf, a.goose:2: not covered: a.goose:2: a struct\ng, a.goose:3: not covered: a.goose:2: a struct\n"),
        "verify": (0, ""),
    }),
    ("struct P { x: i64 }\nfn o(n: i64) -> i64 {\n    let q = P { n };\n    fn f() -> i64 {\n        fn g() { return 1 from f; }\n        if q.x > 0 { g(); }\n"
     "        return 0;\n    }\n    return f();\n}\nfn main() { print(o(1)); }", {
        "functions": (0, "main, a.goose:11\no, a.goose:2: not covered: a.goose:3: a struct\nf, a.goose:4: not covered: a.goose:3: a struct\ng, a.goose:5: not covered: a.goose:3: a struct\n"),
        "verify": (0, ""),
    }),
    # Neither has HIR, and it is still said which function the return is from.
    ("fn a(n: i64) -> i64 {\n    let f = 1.5;\n    fn leave() { let g = 1.5; return 7 from a; }\n    fn mid() { leave(); }\n    if n > 0 { mid(); }\n    return 1;\n}\nfn main() { a(1); }", {
        "print": (0, 'module release lacks functions\nfile 0 "a.goose"\n\nfn main() !8 {\n    %v = call a(1:i64) !8\n    return !8\n}\n\ndeclare fn a(%n: i64) -> i64 return from {} !1\n\n'
                  'export fn a.mid() !4 {\n    call a.leave() !4\n    unreachable !4\n}\n\ndeclare fn a.leave() return from { a } !3\n'),
    }),
    # What a new thread does, its starter does not.
    ("thread_fn worker(n: i64) { fn leave() { return from worker; } if n > 0 { leave(); } }\nfn start() { thread_spawn(worker, 1); }\nfn main() { defer { start(); } }", { "verify": (0, "") }),
    # What would give the result of `outer` never does, so nothing leaves `inner` for it.
    ("fn stopped() -> i64 { abort(\"no\"); }\nfn outer() -> i64 {\n    fn inner() { return stopped() from outer; }\n    inner();\n}\nfn main() { print(outer()); }", {
        "verify": (0, ""),
        "run": (1, "goose runtime error: no (a.goose:1)\n"),
    }),
]

# Program, output, and what it ends with if it fails.
WRONG = [
    # A result is given up for one that comes later.
    ("fn f(n: i64) -> i64[>..], i64[>..] { return [1, 2], block { return [3], "
     "[if n == 0 { break [4]; } else { 5 }, if n == 1 { return [6], [7]; } else { 8 }]; }; } "
     "for n in 3 { let a, b = f(n); print(a, b); }", "[1, 2][4]\n[6][7]\n[3][5, 8]\n"),
    ("fn f() -> i64[>..] { block { defer print(1); return [2, { break; }]; } return [9]; } print(f());", "1\n[9]\n"),
    # A variable changes after it was returned.
    ("fn f() -> i64[>..], i64 { var xs: i64[>..] = [1, 2]; return xs, block { xs[0] = 9; 4 }; } let a, b = f(); print(a, b);", "[1, 2]4\n"),
    # An array operation where an array that grows is assigned, or a slice is wanted.
    ("var a: i64[>..] = [1]; let b = [1]; a = b + b; print(a);", "[2]\n"),
    ("let a = [1, 2]; fn f(s: i64[:]) { print(s); } f(a + a); f(-a);", "[2, 4]\n[-1, -2]\n"),
    ("let a = [[1, 2], [3, 4]]; fn f(s: i64[2][:]) { print(s); } f(a + a);", "[[2, 4], [6, 8]]\n"),
    # A reference in an array leads to one that has grown.
    ("var g: i64[>..] = [7]; var r: i64[>..]&[1] = [g]; fn f() { g.push(8); print(r); } f();", "[[7, 8]]\n"),
    # Two failures in one expression, of which the first counts.
    ("var a = [[1, 2], [3, 4]]; var g: i64[>..] = [5]; a[g[0]][g[1]] = 1;", "",
     1, "goose runtime error: index 5 out of bounds (length 2) (a.goose:1)\n"),
    # What was built is dropped when the loop goes on.
    ("var k = 0; let v: i64[>..] = loop { k++; break [k, if k < 3 { continue; } else { 99 }]; }; print(v);", "[3, 99]\n"),
    # A `for` over an element, where the array is another one in the next iteration.
    ("var c = [[1, 2], [3, 4]]; var d = [[5, 6], [7, 8]]; var t = c[..]; for x in t[0] { print(x); t = d[..]; }", "1\n6\n"),
    # Or already in the first, because of the index.
    ("var c = [[1, 2], [3, 4]]; var t = c[..]; fn next() -> i64 { t = c[1..]; return 0; } for x in t[next()] { print(x); }", "3\n4\n"),
    # Or where it is not there any more after the last one. Only a `T[k]` says how long it is without that.
    ("let c = [1, 2]; let d = [c[..]]; var t = d[..]; for x, i in t[0] { print(x); if i == 1 { t = t[..0]; } } print(3);", "1\n2\n",
     1, "goose runtime error: index 0 out of bounds (length 0) (a.goose:1)\n"),
    # The same by reference, where what leads to the element is not known to lead into the other array.
    ("var a = [1, 2]; var b = [3, 4]; var s = a[..]; var r .= a[0]; for &x in s { r .= x; s = b[..]; } print(r);", "",
     2, "mistake: in main, a.goose:1: store @r, %x !1: what goes into @r leads into @b, which its roots do not say\n"),
    # Two parameters that are one array, which the compiler takes for two.
    ("fn third(p: i64[>..]&, q: i64[>..]&) { p.push(1); q.push(2); p.push(3); print(p, \" \", q.len); }\n"
     "fn second(h: i64[>..]&[1], q: i64[>..]&) { third(h[0], q); }\n"
     "var a: i64[>..] = [0]; fn nested(x: i64[>..]&) { let h: i64[>..]&[1] = [x]; second(h, a); } nested(a); print(a);", "",
     2, "mistake: in main.second, a.goose:2: call main.third(%v, %q) !2: %p and %q are not distinct: both lead into @a\n"),
    # A defer, which the compiler checks with what r leads to where it is written, and leaves out the check of q[i].
    ("var a: i64[>..] = [1, 2, 3]; var b: i64[>..] = [4, 5, 6]; var r .= a;\n"
     "defer { let q .= r; let i = q.len - 1; if i >= 0 { b.clear(); b.push(0); print(q[i]); } }\nr .= b;", "",
     2, "mistake: in main, a.goose:2: store @q, %v#2 !2: what goes into @q leads into @b, which its roots do not say\n"),
    # A nested function, of which the same is said for each call, though what it reads has changed.
    ("let a = [1]; let b = [2]; var s = a[..]; var r: i64[:]& = s; fn n() { let t = r; print(t); } n(); r = b[..]; n();", "[1]\n",
     2, "mistake: in main.n, a.goose:1: store @t, %v#2 !1: what goes into @t leads into @b, which its roots do not say\n"),
    # A `for` over the value of an `if`, which is a copy.
    ("var a = [1, 2]; var s = a[..]; let t = a[1..]; for x in (if a.len > 1 { s } else { t }) { print(x); s = t[..0]; }", "1\n2\n"),
    # An index that is not checked, where all that is needed is a length.
    ("var rows: i64[2][>..] = []; let i = 3; print(rows[i].len);", "", 1, "goose runtime error: index 3 out of bounds (length 0) (a.goose:1)\n"),
    # What was being assigned to is empty once an exit has given that up, also for a defer in the function that it leaves.
    ("fn fail(n: i64) -> i64 { if n > 1 { return [9, 9] from build; } n }\n"
     "fn fill(xs: i64[>..]&, n: i64) { defer print(xs); xs = [1, 2, 3, fail(n)]; }\n"
     "fn build(n: i64) -> i64[>..] { var out: i64[>..] = [10, 20]; fill(out, n); return out; }\n"
     "for n in 1..3 { print(build(n)); }", "[1, 2, 3, 1]\n[1, 2, 3, 1]\n[]\n[9, 9]\n"),
    # What is appended to grows in a function that is called for it.
    ("var q: i64[>..] = [1, 2]; fn g() -> i64[>..] { q.push(9); return [5, 6]; } q.append(block { g() }); print(q);", "[1, 2, 9, 5, 6]\n"),
    ("var a: i64[>..] = [1]; a.append(block { defer a.push(2); copy(a) }); print(a);", "[1, 2, 1]\n"),
    # A recursive call within what is built for another.
    ("fn use(a: i64[>..]) { print(a); } recursive fn f(n: i64) { use(if n > 0 { f(n - 1); [1] } else { [2] }); } f(1);", "[2]\n[1]\n"),
    # What a view shows has been removed by a defer.
    ("fn use<F>() { print(F()[1]); } var a: i64[>..] = [1, 2]; use() { defer { a.pop(); a.push(8); } a[..] }", "",
     2, "mistake: in main.use, a.goose:1: %v#5 = load %v#3[1:i64 < %v#4] !1: the element that it refers to has been removed\n"),
    # What only a passed block uses is removed for another argument.
    ("fn ap<F>(a: i64) -> i64 { return F(); } var v: i64[>..] = [1]; let s = v[..]; print(ap(v.pop()) { s[0] });", "",
     2, "mistake: in main.ap, a.goose:1: %v#3 = load %v[0:i64 < %v#2] !1: the element that it refers to has been removed\n"),
    # A reference in an array leads to what a defer changes,
    ("fn show<F>() { print(F()); } var g: i64[>..] = [3]; let b: i64[>..]&[1] = [g]; show() { defer g.push(4); b };", "[[3, 4]]\n"),
    # and so does one that a function gives.
    ("var a: i64[>..] = [1]; fn get() -> i64[>..]& { a } print(get() == ({ defer a[0] = 9; copy(a) }));", "false\n"),
    # A slice whose bounds are not checked,
    ("var a: i64[>..] = [1, 2, 3]; var k = 0; let s = a[^1..k]; print(s.len);", "",
     1, "goose runtime error: slice bounds out of range (a.goose:1)\n"),
    ("fn f(a: i64[:], q: u8) { let s = a[q..^1]; print(s.len); } f([], 1);", "", 1, "goose runtime error: slice bounds out of range (a.goose:1)\n"),
    ("var a = [1, 2]; var i = 3; let r .= i; print(a[i..].len);", "", 1, "goose runtime error: slice bounds out of range (a.goose:1)\n"),
    # and one of an array that has ended.
    ("var a = [1, 2]; let s = (a + a)[..]; print(s);", "", 2, "mistake: in main, a.goose:1: store @s, %v#4 !1: the storage that it refers to has ended\n"),
    # What a block gives goes to another type, which is lost with -O1 and -O2.
    ("fn narrow<F>() -> u8 { F() } print(narrow() { ~4 });", "251\n"),
]


def lines(text):
    """The lines that say something."""
    return [s for s in text.splitlines() if s.strip() and not s.lstrip().startswith("//")]


def differ(want, got):
    for w, g in zip_longest(want, got, fillvalue="nothing"):
        if w != g:
            return f"expected: {w}\n     got: {g}"
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose-ir", required=True, type=Path)
    exe = ap.parse_args().goose_ir.resolve()
    shapes = exe.with_name("goose-ir-shape" + exe.suffix)

    def ir(*args, text=None, cwd=None):
        # Bytes, so that Windows changes no line ends.
        try:
            r = subprocess.run([exe, *args], input=text.encode() if text is not None else None,
                               capture_output=True, timeout=60, cwd=cwd)
        except subprocess.TimeoutExpired:
            return None, "", "it does not end"
        return r.returncode, r.stdout.decode().replace("\r\n", "\n"), r.stderr.decode().replace("\r\n", "\n")

    def program(path):
        text = path.read_text(encoding="utf-8")
        code, out, err = ir("print", path)
        if code or err:
            return f"exit code {code}: {err}"
        return differ(lines(text), lines(out)) or (
            None if ir("print", "-", text=out) == (0, out, "") else "printing it again changes it")

    def types(path):
        want = path.read_text(encoding="utf-8")
        code, out, err = ir("print", "--types", path)
        return differ(want.splitlines(), out.splitlines()) or (f"exit code {code}: {err}" if code or err else None)

    def layout(text, want):
        got = ir("print", "-", text=text)
        return None if got == (0, want, "") else f"expected:\n{want}got:\n{got[1]}{got[2]}"

    def error(text, line, message):
        text = text[0] if isinstance(text, tuple) else HEAD + text
        want = (1, "", f"-:{line}: error: {message}\n") if message else (0, HEAD, "")
        got = ir("print", "-", text=text)
        return None if got == want else f"expected: {want}\n     got: {got}"

    def verify(text, where=None, message=None):
        text = HEAD + (text if text.startswith(runs.WHOLE) else f"fn f() {{ {text} }}") + OTHERS
        code, out, err = ir("verify", "-", text=text)
        # The operation's position is the one that it names.
        line = re.search(r" !(\d+)$", where or "")
        line = f", a.goose:{line[1]}" if line else ""
        want = [message if where is None else f"{line}: " + (f"{where}: {message}" if where else message)] if message else []
        got = [re.sub(r"^in \w+", "", s) for s in out.splitlines()]
        return None if (code, got, err) == (1 if want else 0, want, "") else f"expected: {want}\n     got: {got} {err}"

    def verified(path):
        got = ir("verify", path)
        return None if got == (0, "", "") else f"got: {got}"

    def outputs(path, *how):
        code, out, err = ir("run", *how, path)
        got = out + err + (f"exit code {code}\n" if code else "")
        return differ(path.with_suffix(".out").read_text(encoding="utf-8").splitlines(), got.splitlines())

    def made(path, *how):
        # By its name alone, which is in the messages.
        code, out, err = ir("run", *how, *STDLIB, path.name, cwd=path.parent)
        got = out + err + (f"exit code {code}\n" if code else "")
        return differ(path.with_suffix(".out").read_text(encoding="utf-8").splitlines(), got.splitlines())

    def run(text):
        """As it is, and with all functions made into MIR that can be, or some, which is the same."""
        text = runs.module(text)
        hir = ir("run", "-", text=text)
        for how in ("--mir",), ("--some", "1"), ("--some", "2"), ("--some", "3"):
            code, out, err = ir("run", *how, "-", text=text)
            mir = code, out, re.sub(r" free \d+", "", err)     # Which it says of a call.
            # What something else does to the stack that a region writes to shows there first.
            if hir != mir and not (code == hir[0] == 2 and out == hir[1] and "its stack does not end any more" in err):
                return code, out, f"{mir} with {' '.join(how)}, and not, as HIR, {hir}"
        return hir

    def leaves():
        """--some leaves out main for some numbers, and for others not: in MIR, a call says which stacks are free."""
        text, where, _ = next(w for w in runs.FALSE if w[1].startswith("call f(%a) !3"))
        said = {" free " in ir("run", "--some", str(n), "-", text=runs.HEAD + text + runs.OTHERS)[2] for n in range(1, 9)}
        return None if said == {True, False} else f"with --some, main is {'always' if True in said else 'never'} made into MIR"

    def ends(text, out, end):
        want = (1, out, end + "\n") if isinstance(end, str) else (end or 0, out, "")
        got = run(text)
        return None if got == want else f"expected: {want}\n     got: {got}"

    def stops(text, code, message):
        got = run(text)
        return None if got == (code, "", message + "\n") else f"expected: {code} {message}\n     got: {got}"

    def mistaken(text, where, message):
        line = re.search(r" !(\d+)$", where)
        code, out, err = run(text)
        got = re.sub(r"^mistake: in \w+", "", err)
        want = (f", a.goose:{line[1]}" if line else "") + f": {where}: {message}\n"
        return None if (code, out, got) == (2, "", want) else f"expected: {want}     got: {code} {out} {err}"

    def translated(path, *how):
        code, out, err = ir("print", "--debug", *how, *STDLIB, path.name, cwd=path.parent)
        return differ(path.with_suffix(".hir").read_text(encoding="utf-8").splitlines(), out.splitlines()) or (
            f"exit code {code}: {err}" if code or err else None)

    def without(text, code, message):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "a.goose").write_text(text)
            got = ir("run", *STDLIB, "a.goose", cwd=folder)
        return None if got[0] == code and (not code or not got[1]) and got[2].startswith(message) else f"expected: {code} {message}\n     got: {got}"

    def single(text, says):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "a.goose").write_text(text)
            for command, want in says.items():
                code, out, err = ir(*command.split(), *(["--functions"] if command != "functions" else []), *STDLIB, "a.goose", cwd=folder)
                if (code, out + err) != want:
                    return f"{command}: expected: {want}\n     got: {(code, out + err)}"
        return None

    def placed(text, want, copied):
        """What is done with the arrays of f in MIR, and how many elements are copied when main runs."""
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "a.goose").write_text(text + places.OTHERS)
            code, out, err = ir("mir", *STDLIB, "a.goose", cwd=folder)
            _, _, said = ir("run", "--mir", "--copied", *STDLIB, "a.goose", cwd=folder)
        f = re.search(r"^(mir )?fn f\(.*?^}", out, re.M | re.S)
        got = "; ".join(re.findall(r"^ *((?:take|keep|give|copy|move|build result)\b.*?)(?: as \$\S*)?(?: !\d+)?(?: \{)?$", f[0], re.M)) if f and f[1] else out + err
        got = got, said.strip().split("\n")[-1]         # Before that there can be warnings.
        return None if got == (want, f"copied: {copied}") else f"expected: {want}, {copied}\n     got: {got}"

    def taken(text, want):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "a.hir").write_text(f"{HEAD}fn f() {{ {text} }} fn g() {{ return }}")
            code, out, err = ir("mir", "a.hir", cwd=folder)
        got = "; ".join(re.findall(r"^ *((?:take|give|print|call|aside)\b.*?)(?: as \$\S*)?(?: !\d+)?(?: \{)?$", out, re.M))
        return None if got == want else f"expected: {want}\n     got: {got or err}"

    def called(calls, *want):
        text = runs.module(shared.CALLED)
        for how in ((), ("--mir",), ("--leads",)):
            if (got := ir("run", *how, *(a for c in calls for a in ("--call", c)), "-", text=text)) != (want[1], want[0], want[2]):
                return f"expected: {want}\n     got: {got} {' '.join(how)}"
        return None

    def refused(*args):
        """Options that are for something else."""
        code, out, err = ir(*args)
        return None if code == 2 and not out and err.startswith("usage: ") else f"{' '.join(args)}: {code}, {out}{err}"

    def right(text, out, code=0, message=""):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "a.goose").write_text(f"fn main() {{ {text} }}\n")
            got = [ir("run", *how, *STDLIB, "a.goose", cwd=folder) for how in ((), ("--debug",))]
        fine = all(g[:2] == (code, out) and g[2].startswith(message) and bool(g[2]) == bool(message) for g in got)
        return None if fine else f"expected: {code} {out}{message}\n     got: {got}"

    def shape(*args):
        r = subprocess.run([shapes, *args], capture_output=True, text=True, timeout=60)
        return None if r.returncode == 0 else f"exit code {r.returncode}: {r.stdout}{r.stderr}"

    # Written by hand, and what the translator makes.
    programs, translations, singles = (sorted((HERE / folder).glob("*.hir")) for folder in ("programs", "goose", "single"))
    jobs = [(p.name, program, (p,)) for p in programs + translations + singles]
    jobs.append(("types.hir", types, (HERE / "types.hir",)))
    jobs += [(name, layout, (text, want)) for name, text, want in LAYOUTS]
    jobs += [(message or "an empty module", error, (text, line, message)) for text, line, message in ERRORS + [(t + "fn main() { return }\n", *at) for t, *at in shared.UNREADABLE]]
    jobs += [("verify " + p.name, verified, (p,)) for p in programs + translations + singles]
    jobs += [(text, verify, (text, where, message)) for text, where, message in TYPES + FLOW + STACKS + shared.WRONG + shared.REACHES]
    jobs += [(text, verify, (text,)) for text in RIGHT + shared.RIGHT]
    jobs += [(f"run {' '.join(how)}{p.name}", outputs, (p, *how)) for p in programs for how in ((), ("--mir",))]
    jobs += [(f"translate and run {' '.join(how)}{p.name}", made, (p, *how)) for p in sorted((HERE / "programs").glob("*.goose")) for how in ((), ("--mir",), ("--some", "1"))]
    jobs += [(text, ends, (text, out, end)) for text, out, end in runs.RESULTS + shared.RESULTS]
    jobs += [(text, stops, (text, code, message)) for text, code, message in runs.ENDS]
    jobs += [(text, mistaken, (text, where, message)) for text, where, message in runs.MISTAKES + runs.FALSE + shared.MISTAKES]
    jobs += [(text, ends, (text, "", None)) for text in runs.CLAIMS]
    jobs += [("translate for " + p.name, translated, (p.with_suffix(".goose"),)) for p in translations]
    jobs += [("translate the functions of " + p.name, translated, (p.with_suffix(".goose"), "--functions")) for p in singles]
    jobs += [(text, without, (text, code, message)) for text, code, message in WITHOUT]
    jobs += [(text, single, (text, says)) for text, says in SINGLE]
    jobs.append(("--some leaves some out", leaves, ()))
    jobs += [(text, placed, (text, want, copied)) for text, want, copied in places.PLACES]
    jobs += [(text, taken, (text, want)) for text, want in places.TAKEN]
    jobs += [(f"the calls {calls}", called, (calls, *want)) for calls, *want in shared.CALLS]
    jobs += [("usage", refused, args) for args in (("print", "--all", "x.hir"), ("--table", "load route -x", "ops"), ("--table", "load 0 -w", "ops"), ("--table", "load route -1>0", "ops"), ("--table", "load flag -A", "ops"), ("print", "--call", "f()", "x.hir"), ("run", "--header", "a.h", "x.hir"), ("print", "--header", "a.h", "x.hir"), ("functions", "x.hir"), ("print", "--functions", "x.hir"), ("run", "--types", "x.hir"), ("print", "--leads", "x.hir"))]
    jobs += [(wrong[0], right, wrong) for wrong in WRONG]
    jobs += [("modules damaged in known ways", shape, ()), ("modules damaged at random", shape, ("300", *programs, *translations, *singles))]
    with ThreadPoolExecutor() as pool:
        results = list(pool.map(lambda j: j[1](*j[2]), jobs))
    failed = 0
    for (name, _, _), result in zip(jobs, results):
        if result:
            failed += 1
            print(f"FAIL {name}\n     {result}")

    used = set()
    for p in programs:
        for s in lines(p.read_text(encoding="utf-8")):
            m = re.match(r"(?:%[^=]*= )?(build \w+|(?:take|keep) result|for ref|return from|store init|[a-z_.]+)", s.strip())
            if m:
                used.add(m[1])
    code, ops, _ = ir("ops")
    unused = [op for op in ops.split("\n") if op and op not in used]
    if code or "unreachable\n" not in ops:
        failed += 1
        print("FAIL goose-ir ops")
    elif unused:
        failed += 1
        print("FAIL no program uses:", ", ".join(unused))
    print(f"{len(jobs) + 1 - failed} passed, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
