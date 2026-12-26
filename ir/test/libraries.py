"""Programs that a program in C starts, for whole.py: the source, what C calls, what is printed, and how it ends if
that is not well. A call without a result begins with a !. AGAIN ends the program and starts it once more."""

LIBRARIES = [
    # The first contents, main, and then each call finds what the one before it has left.
    ("var n = 3;\nvar xs: i64[>..] = [n, n + 1];\nexport fn add(v: i64) -> i64 { n += v; xs.push(n); return xs.len; }\n"
     "export \"c_show\" fn show() { print(n, \" \", xs); }\nfn main() { print(\"main \", add(10)); }",
     ["add(5)", "!c_show()", "add(-20)", "!c_show()"], "main 3\n4\n18[3, 4, 13, 18]\n5\n-2[3, 4, 13, 18, -2]\n".replace("18[", "18 [").replace("-2[", "-2 ["), None),
    # There need not be a main. Each kind of number goes in and comes out.
    ("export fn a(x: u8) -> u8 { return x / 2; }\nexport fn b(x: i8) -> i8 { return x / 2; }\nexport fn c(x: u64) -> u64 { return x / 2; }\n"
     "export fn d(x: bool, y: i16, z: u32) -> bool { return x && y < 0 && z > 4000000000; }\nexport fn e(x: i32) -> i64 { return x * 3 as i64; }",
     ["a(255)", "b(-128)", "c(18446744073709551615)", "d(1, -1, 4294967295)", "d(1, 0, 4294967295)", "e(-2147483648)"], "127\n-64\n9223372036854775807\n1\n0\n-6442450944\n", None),
    # Where a reference leads that one call has changed, and the next follows.
    ("var a: i64[>..] = [1, 2];\nvar b: i64[>..] = [30];\nvar to: i64[>..]& = a;\nvar at: i64& = a[0];\n"
     "export fn turn(k: i64) { if k > 0 { to .= b; at .= b[0]; } else { to .= a; at .= a[1]; } }\n"
     "export fn push(v: i64) -> i64 { to.push(v); at += v; return a.len * 100 + b.len; }\nexport fn show() { print(a, b); }",
     ["push(5)", "!turn(1)", "push(7)", "!turn(0)", "push(9)", "!show()"], "301\n302\n402\n[6, 11, 5, 9][37, 7]\n", None),
    # Only a function that is called from C takes that many stacks.
    ("var n = 0;\nfn twice(k: i64) -> i64[>..] { var xs: i64[>..] = [k]; var ys: i64[>..] = [k]; xs.append(ys); ys.append(xs); n += ys.len; return copy(xs); }\n"
     "export fn deep(k: i64) -> i64 { var xs: i64[>..] = [k, k]; let ys = twice(k + 1); xs.append(ys); return xs.len + n; }",
     ["deep(1)", "deep(2)"], "7\n10\n", None),
    # An exit ends all of it, and so does a failure.
    ("var n = 2;\nexport fn stop(k: i64) -> i64 { defer print(\"not this\"); if k == n { print(\"stops\"); exit(k + 40); } return k; }", ["stop(1)", "stop(2)", "stop(3)"], "not this\n1\nstops\n", 42),
    ("let rows = [[1, 2], [3, 4]];\nexport fn at(i: i64, j: i64) -> i64 { return rows[i][j]; }", ["at(1, 1)", "at(1, 2)", "at(0, 0)"], "4\n", "goose runtime error: index 2 out of bounds (length 2) (a.goose:2)\n"),
    ("var n = { print(\"first\"); 1 };\nvar m = { if n > 0 { exit(n + 6); } 2 };\nvar o = { print(\"never\"); 3 };\nexport fn get() -> i64 { return o; }\nfn main() { print(\"never\"); }", ["get()"], "first\n", 7),
    # It begins anew after goose_exit: with first contents, and nothing on a stack.
    ("var n = 1;\nvar xs: i64[>..] = [4];\nexport fn more() -> i64 { n *= 2; xs.push(n); return xs.len * 100 + n; }\nfn main() { print(\"main\"); }", ["more()", "more()", "AGAIN", "more()"], "main\n202\n304\nmain\n202\n", None),
    # What is changed by a reference is, also where the global is named: a number that was read before stays, an array that was handed over
    # by value too, and what is given to a global is read before that gets it.
    ("var count = 6;\nvar p: i64& = count;\nvar a: i64[512] = [0; 512];\nvar q: i64& = a[0];\nvar b: i64[>..] = [7];\nfn main() { count += 1; }\n"
     "export fn step() -> i64 { let old = count; p = old + 1; return 10 * old + count; }\n"
     "fn change(x: i64[512]) -> i64 { a[0] = 9; return x[0]; }\nfn turn(x: i64[512]) -> i64 { q = 11; return x[0]; }\n"
     "export fn before() -> i64 { a[0] = 7; let n = change(a) * 10; a[0] = 8; return n + turn(a); }\n"
     "fn made(k: i64) -> i64[>..] { return [9, k]; }\nexport fn anew() -> i64 { let old = b[0]; b = made(old); return b[1]; }",
     ["step()", "before()", "anew()", "step()", "AGAIN", "step()", "before()", "anew()"], "78\n78\n7\n89\n78\n78\n7\n", None),
    # What fills the globals needs more stacks than all that is called after it.
    ("var xs: i64[>..] = { let a: i64[>..] = [1]; let b: i64[>..] = [a.len, 2]; copy(b) };\nexport fn len() -> i64 { return xs.len; }", ["len()"], "2\n", None),
    # main is one of what C calls.
    ("var a = 1;\nvar b = 2;\nvar p: i64& = a;\nexport \"again\" fn main() { print(p); p += 10; }\nexport fn turn() { p .= b; }", ["!again()", "!turn()", "!again()", "!again()"], "1\n11\n2\n12\n", None),
]

# Whole programs in C, and what they print. `ours` alone is asked where the compiler's own C does something else.
HOSTS = [
    # Another start does nothing, nor does an end before the start or after the end.
    ("var n = { print(\"starts\"); 1 };\nexport fn f() -> i64 { n += 1; return n; }",
     "goose_exit(); goose_init(argc, argv); goose_init(argc, argv); say(f()); goose_init(argc, argv); say(f()); goose_exit(); goose_exit(); goose_init(argc, argv); say(f());", "starts\n2\n3\nstarts\n2\n"),
    # What C gets and gives has the width that it says, and the sign.
    ("extern fn i8_(x: i8) -> i64;\nextern fn u8_(x: u8) -> i64;\nextern fn i16_(x: i16) -> i64;\nextern fn u16_(x: u16) -> i64;\nextern fn i32_(x: i32) -> i64;\nextern fn u32_(x: u32) -> i64;\n"
     "extern fn to_i8(x: i64) -> i8;\nextern fn to_u16(x: i64) -> u16;\nextern fn to_bool(x: i64) -> bool;\n"
     "fn low(x: i64) -> i64 { return x; }\n"
     "export fn f() { let m = low(-5); print(i8_(m as i8), \" \", u8_(m as! u8), \" \", i16_(m as i16), \" \", u16_(m as! u16), \" \", i32_(m as i32), \" \", u32_(m as! u32)); print(to_i8(m), \" \", to_u16(m), \" \", to_bool(m)); }",
     "goose_init(argc, argv); f();", "-5 251 -5 65531 -5 4294967291\n-5 65531 true\n"),
]
# What HOSTS call, and what the programs there do.
IN_C = """static void say(int64_t n) { printf("%lld\\n", (long long)n); }
int64_t i8_(int8_t x) { return x; }
int64_t u8_(uint8_t x) { return x; }
int64_t i16_(int16_t x) { return x; }
int64_t u16_(uint16_t x) { return x; }
int64_t i32_(int32_t x) { return x; }
int64_t u32_(uint32_t x) { return x; }
int8_t to_i8(int64_t x) { return (int8_t)x; }
uint16_t to_u16(int64_t x) { return (uint16_t)x; }
bool to_bool(int64_t x) { return x != 0; }
"""

INSIDE = "export fn f was called by C that Goose code called, before it returned; only a C host may call an export, between its calls into Goose"
# What only C can do wrong: the source, what the host does, what the C function `back` does, and what is said then.
MISUSES = [
    ("export fn f() -> i64 { return 1; }", "f();", "", "goose_init must be called before exported functions"),
    ("export fn f() -> i64 { return 1; }", "goose_init(argc, argv); f(); goose_exit(); f();", "", "goose_init must be called before exported functions"),
    ("extern fn back();\nexport fn f() -> i64 { back(); return 1; }", "goose_init(argc, argv); f();", "f();", INSIDE),
]
# The compiler's own generator does not say the first of these, takes the second for a start of another program, and says of the third
# that goose_init must be called.
OURS = [
    ("extern fn back();\nexport fn f() -> i64 { back(); return 1; }", "goose_init(argc, argv); f();", "goose_exit();",
     "goose_exit must be called by the C host, on the thread the program started on (goose_init's) and between its calls into Goose"),
    ("extern fn back();\nvar n = { back(); 1 };\nexport fn f() -> i64 { return n; }", "goose_init(argc, argv);", "goose_init(0, 0); f();", INSIDE),
    ("extern fn back();\nvar n = { back(); 1 };\nexport fn f() -> i64 { return n; }", "goose_init(argc, argv);", "f();", INSIDE),
]
