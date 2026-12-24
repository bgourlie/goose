"""Small programs for goose-ir run, by run.py: main's body or whole functions,
what it prints, and how it ends (None: it returns from main)."""

HEAD = 'module debug\nfile 0 "a.goose"\nfile 1 "lib.goose" library\n'

# In every program, after its own functions.
OTHERS = """
fn list(%n: i64) -> i64[>..] { return { build result 0 as $r { count %i = 0:i64, %n { write $r, %i } } } }
fn say(%x: i64) { print as $t { render $t, %x } return }
fn grow(%r: i64[>..]&) { push %r.*, 9:i64 return }
fn drop(%r: i64[>..]&) { truncate %r.*, 0:i64 return }
fn look() with @xs: i64[>..] { return }
fn keep() with own @xs: i64[>..] { return }
fn put(%v: i64[1]) with @x: i64[1] { store @x, %v return }
"""

# An array @a with 1, 2 and 3.
A = "local @a: i64[>..] build init @a as $a { write $a, 1:i64 write $a, 2:i64 write $a, 3:i64 } "
# An array of a reference to storage that has ended, which may be there but not be read.
GONE = "local @r: i64&[>..] build init @r as $r { } scope { local @x: i64 store @x, 4:i64 %r = ref @x push @r, %r } %n = len @r "
# An array @x that a function gave its contents.
ONE = "local @o: i64[1] build init @o as $o { write $o, 1:i64 } %o = load @o local @x: i64[1] call put(%o) with @x !3 "


def show(*things):
    return "print as $show { " + " ".join(f"render $show, {t}" for t in things) + " } "


def calc(op, a, b=None):
    """Prints what an operation gives."""
    b = "" if b is None else ", " + b
    return f"%v = {op} {a}{b} !7 " + show("%v") + "return"


def fails(message, line=7):
    return f"goose runtime error: {message} (a.goose:{line})"


RESULTS = [
    # Integers.
    (calc("add", "127:i8", "1:i8"), "", fails("integer overflow (debug): 127 + 1 at i8")),
    (calc("add", "255:u8", "1:u8"), "0\n", None),
    (calc("add", "9223372036854775807:i64", "1:i64"), "", fails("integer overflow (debug): 9223372036854775807 + 1 at i64")),
    (calc("add", "-9223372036854775808:i64", "-1:i64"), "", fails("integer overflow (debug): -9223372036854775808 + -1 at i64")),
    (calc("add", "9223372036854775807:i64", "-1:i64"), "9223372036854775806\n", None),
    (calc("add", "18446744073709551615:u64", "2:u64"), "1\n", None),
    (calc("sub", "-128:i8", "1:i8"), "", fails("integer overflow (debug): -128 - 1 at i8")),
    (calc("sub", "0:u32", "1:u32"), "4294967295\n", None),
    (calc("sub", "0:i64", "-9223372036854775808:i64"), "", fails("integer overflow (debug): 0 - -9223372036854775808 at i64")),
    (calc("sub", "-1:i64", "-9223372036854775808:i64"), "9223372036854775807\n", None),
    (calc("mul", "16:i8", "8:i8"), "", fails("integer overflow (debug): 16 * 8 at i8")),
    (calc("mul", "4294967296:i64", "2147483648:i64"), "", fails("integer overflow (debug): 4294967296 * 2147483648 at i64")),
    (calc("mul", "-4294967296:i64", "2147483648:i64"), "-9223372036854775808\n", None),
    (calc("mul", "-1:i64", "-9223372036854775808:i64"), "", fails("integer overflow (debug): -1 * -9223372036854775808 at i64")),
    (calc("mul", "-9223372036854775808:i64", "-1:i64"), "", fails("integer overflow (debug): -9223372036854775808 * -1 at i64")),
    (calc("mul", "0:i64", "-9223372036854775808:i64"), "0\n", None),
    (calc("neg", "-128:i8"), "", fails("integer overflow (debug): -(-128) at i8")),
    (calc("neg", "-9223372036854775808:i64"), "", fails("integer overflow (debug): -(-9223372036854775808) at i64")),
    (calc("neg", "5:i64"), "-5\n", None),
    (calc("div", "-7:i64", "2:i64"), "-3\n", None),
    (calc("div", "18446744073709551615:u64", "2:u64"), "9223372036854775807\n", None),
    (calc("div", "-9223372036854775808:i64", "-1:i64"), "", fails("integer overflow in division")),
    (calc("div", "-128:i8", "-1:i8"), "", fails("integer overflow (debug): -128 / -1 at i8")),
    (calc("mod", "-7:i64", "3:i64"), "2\n", None),
    (calc("mod", "7:i64", "-3:i64"), "1\n", None),
    (calc("mod", "-7:i64", "-3:i64"), "2\n", None),
    (calc("mod", "-9223372036854775808:i64", "-1:i64"), "0\n", None),
    (calc("mod", "-1:i64", "-9223372036854775808:i64"), "9223372036854775807\n", None),
    (calc("mod", "18446744073709551615:u64", "10:u64"), "5\n", None),
    (calc("and", "-1:i8", "15:i8"), "15\n", None),
    (calc("or", "-128:i8", "1:i8"), "-127\n", None),
    (calc("xor", "255:u8", "15:u8"), "240\n", None),
    (calc("inv", "0:u16"), "65535\n", None),
    (calc("shl", "1:i8", "7:i64"), "-128\n", None),
    (calc("shl", "1:u8", "9:u8"), "2\n", None),
    (calc("shl", "1:i64", "-1:i8"), "-9223372036854775808\n", None),
    (calc("shr", "-128:i8", "6:i64"), "-2\n", None),
    (calc("shr", "128:u8", "6:i64"), "2\n", None),
    (calc("shr", "18446744073709551615:u64", "63:i64"), "1\n", None),
    (calc("not", "true"), "false\n", None),
    (calc("eq", "true", "false"), "false\n", None),
    (calc("ne", "3:i64", "4:i64"), "true\n", None),
    (calc("lt", "-1:i64", "1:i64"), "true\n", None),
    (calc("lt", "18446744073709551615:u64", "1:u64"), "false\n", None),
    (calc("le", "1:i8", "1:i8"), "true\n", None),
    (calc("gt", "18446744073709551615:u64", "1:u64"), "true\n", None),
    (calc("ge", "-1:i64", "1:i64"), "false\n", None),
    (calc("conv u8,", "300:i64"), "", fails("as conversion out of range (debug): 300 as u8")),
    (calc("conv u64,", "-1:i64"), "", fails("as conversion out of range (debug): -1 as u64")),
    (calc("conv i64,", "18446744073709551615:u64"), "", fails("as conversion out of range (debug): 18446744073709551615 as i64")),
    (calc("conv i64,", "-5:i8"), "-5\n", None),
    (calc("conv i16,", "200:u8"), "200\n", None),
    (calc("wrap u8,", "300:i64"), "44\n", None),
    (calc("wrap i8,", "200:u8"), "-56\n", None),
    (calc("wrap u64,", "-1:i8"), "18446744073709551615\n", None),
    # Checks. Each does nothing for the last value that it lets by.
    ("check.bounds 2:i64, 3:i64 !7 check.bounds 3:i64, 3:i64 !8 return", "", fails("index 3 out of bounds (length 3)", 8)),
    ("check.bounds 0:i64, 1:i64 !7 check.bounds -1:i64, 1:i64 !8 return", "", fails("index -1 out of bounds (length 1)", 8)),
    ("check.slice 0:i64, 0:i64, 0:i64 !7 check.slice 0:i64, 1:i64, 0:i64 !8 return", "", fails("slice bounds out of range", 8)),
    ("check.slice 2:i64, 2:i64, 2:i64 !7 check.slice 2:i64, 1:i64, 2:i64 !8 return", "", fails("slice bounds out of range", 8)),
    ("check.slice -1:i64, 1:i64, 2:i64 !7 return", "", fails("slice bounds out of range")),
    ("check.divisor -1:i8 !7 check.divisor 0:u8 !8 return", "", fails("division by zero", 8)),
    ("check.pop 1:i64 !7 check.pop 0:i64 !8 return", "", fails("pop on empty array", 8)),
    ("check.pop_n 2:i64, 2:i64 !7 check.pop_n 3:i64, 2:i64 !8 return", "",
     fails("pop_n count negative or beyond the array's length", 8)),
    ("check.pop_n -1:i64, 2:i64 !7 return", "", fails("pop_n count negative or beyond the array's length")),
    ("check.resize 0:i64 !7 check.resize -1:i64 !8 return", "", fails("resize to a negative length", 8)),
    ("check.shrink 2:i64, 2:i64 !7 check.shrink 3:i64, 2:i64 !8 return", "", fails("resize growth requires a fill value", 8)),
    ("check.assert true !7 check.assert false !8 return", "", fails("assert failed", 8)),
    # Ends. No defer runs, and what is printed so far is there.
    ("call say(1:i64) !3 defer { call say(2:i64) !4 } abort \"no\\n\" !7", "1\n", fails("no\n")),
    ("local @s: u8[3] build init @s as $s { write $s, 72:u8 write $s, 0:u8 write $s, 105:u8 } %s = slice @s, 0:i64, 3:i64, 3:i64 abort %s !7", "",
     fails("H\0i")),
    ("local @s: u8[2] build init @s as $s { write $s, 72:u8 write $s, 105:u8 } %s = slice @s, 0:i64, 2:i64, 2:i64 abort %s !7", "",
     fails("Hi")),
    ("print as $t { render $t, 1:i64 exit 3:i64 } return", "", 3),
    ("exit 300:i64", "", 44),
    # Where a library fails is where the program called it.
    ("fn main() { call lib(0:i64) !7 return } fn lib(%d: i64) { call lib2(%d) !1:2 return } fn lib2(%d: i64) { "
     "check.divisor %d !1:3 return }", "", fails("division by zero")),
    ("fn main() { call lib() !6 return } fn lib() { call back() !1:2 return } fn back() { call lib2() !7 return } fn lib2() { "
     "check.assert false !1:3 return }", "", fails("assert failed")),
    ("fn main() { call main() !7 return }", "", "goose runtime error: native call stack overflow"),
    ("fn main() { local @a: i64[100000] call main() !7 return }", "", "goose runtime error: native call stack overflow"),
    # Text.
    ("local @s: u8[5] build init @s as $s { write $s, 97:u8 write $s, 34:u8 write $s, 92:u8 write $s, 10:u8 write $s, 9:u8 } "
     "local @n: u8[5][1] %v = load @s build init @n as $n { write $n, %v } " + show("@s", '"|"', "%v", '"|"', "@n") + "return",
     'a"\\\n\t|a"\\\n\t|["a\\"\\\\\\n\\t"]\n', None),
    ('%s = text "a\\x00\\"" %t = text "" %n = len %s %c = load %s[1:i64 < 3:i64] ' + show("%s", '" "', "%t", "%n", '" "', "%c") + "return",
     'a\0" 3 0\n', None),
    ('%s = text "ab" %t = text "ab" %u = slice %t, 0:i64, 1:i64, 2:i64 %w = text "a" %b = eq %s, %t %c = eq %u, %w ' + show("%b", "%c") + "return",
     "truefalse\n", None),
    (A + "%r = ref @a[1:i64 < 3:i64] %q = ref @a %s = slice @a, 1:i64, 3:i64, 3:i64 " + show("%r", '" "', "%q", '" "', "%s", '" "', "@a")
     + "return", "2 [1, 2, 3] [2, 3] [1, 2, 3]\n", None),
    ("local @e: i64[0] build init @e as $e { } " + show("@e", "true", "-1:i8", "18446744073709551615:u64") + "return",
     "[]true-118446744073709551615\n", None),
    (A + "local @r: i64[>..]&[2] %q = ref @a build init @r as $r { write $r, %q write $r, %q } " + show("@r") + "return",
     "[[1, 2, 3], [1, 2, 3]]\n", None),
    # What a line shows is what is there when it is rendered.
    (A + "%q = ref @a print as $t { render $t, @a call grow(%q) !3 render $t, @a print as $u { render $u, \"in\" } } return",
     "in\n[1, 2, 3][1, 2, 3, 9]\n", None),
    # Memory.
    (A + "%r = ref @a[0:i64 < 3:i64] store %r.*, 5:i64 %q = push @a, 4:i64 store %q.*, 6:i64 %l = pop @a truncate @a, 2:i64 "
     + show("@a", "%l") + "return", "[5, 2]6\n", None),
    ("local @g: i64[2][>..] build init @g as $g { } local @p: i64[2] store @p[1:i64 < 2:i64], 4:i64 store @p[0:i64 < 2:i64], 3:i64 "
     "%r = ref @p[1:i64 < 2:i64] %x = load %r.* build append @g as $h { copy $h, @g } " + show("%x", "@g") + "return", "4[]\n", None),
    ("local @g: i64[2][>..] local @p: i64[2] build init @p as $p { write $p, 1:i64 write $p, 2:i64 } %p = load @p "
     "build init @g as $g { write $g, %p write $g, %p } store @g[1:i64 < 2:i64][0:i64 < 2:i64], 7:i64 "
     "%s = slice @g, 1:i64, 2:i64, 2:i64 %t = slice %s[0:i64 < 1:i64], 0:i64, 1:i64, 2:i64 %n = len %s "
     + show("@g", "%s", "%t", "%n") + "return", "[[1, 2], [7, 2]][[7, 2]][7]1\n", None),
    (A + "%r = ref @a[0:i64 < 3:i64] %x = pop @a %y = pop @a %z = pop @a push @a, 8:i64 %q = ref @a[0:i64 < 1:i64] %same = eq %r, %q "
     "%s = slice @a, 0:i64, 1:i64, 1:i64 %t = slice @a, 0:i64, 0:i64, 1:i64 %other = eq %s, %t %equal = eq %s, %s "
     + show("%same", "%other", "%equal") + "return", "truefalsetrue\n", None),
    # Regions.
    (A + "block :l { build assign @a as $b { write $b, 7:i64 break :l } } " + show("@a") + "return", "[]\n", None),
    (A + "block :l { build append @a as $b { write $b, 7:i64 break :l } } push @a, 4:i64 " + show("@a") + "return", "[1, 2, 3, 4]\n", None),
    (A + "build append @a as $b { %q = push @a, 4:i64 copy $b, @a store @a[0:i64 < 4:i64], 5:i64 print as $t { render $t, @a } } " + show("@a") + "return",
     "[5, 2, 3, 4]\n[5, 2, 3, 4, 1, 2, 3, 4]\n", None),
    (A + "block :l { build assign @a as $b { write $b, 7:i64 build assign @a as $c { write $c, 8:i64 } break :l } } " + show("@a") + "return",
     "[8]\n", None),
    (A + "block :l { build assign @a as $b { write $b, 7:i64 block :m { build assign @a as $c { write $c, 8:i64 break :m } } } } "
     + show("@a") + "return", "[7]\n", None),
    ("local @a: i64[>..] build init @a as $a { } local @b: i64[>..] build init @b as $b { } build assign @a as $c { write $c, 7:i64 "
     "block :l { build assign @b as $d { build assign @b as $e { write $e, 8:i64 } break :l } } } " + show("@a", "@b") + "return", "[7][8]\n", None),
    (A + "build append @a as $b { call list(2:i64) into $b !3 call list(1:i64) into $b !3 } " + show("@a") + "return",
     "[1, 2, 3, 0, 1, 0]\n", None),
    # Exits run the defers from the inside out, the last of a block first. The value is there before.
    ("fn main() { %v = call f() !3 call say(%v) !3 return } fn f() -> i64 { local @x: i64 store @x, 1:i64 defer { call say(4:i64) !3 } loop :l { "
     "defer { call say(3:i64) !3 store @x, 9:i64 } scope { defer { call say(2:i64) !3 } defer { call say(1:i64) !3 } %v = load @x return %v } } unreachable }",
     "1\n2\n3\n4\n1\n", None),
    ("%v = block :l -> i64 { defer { call say(1:i64) !3 } if true { break :l, 5:i64 } produce 6:i64 } call say(%v) !3 return", "1\n5\n", None),
    ("%v = if false -> i64 { produce 1:i64 } else { defer { call say(0:i64) !3 } produce 2:i64 } call say(%v) !3 return", "0\n2\n", None),
    ("defer { call say(1:i64) !3 } count %i = 0:i64, 3:i64 :l { defer { call say(%i) !3 } %b = eq %i, 1:i64 if %b { continue :l } "
     "print as $t { render $t, \"at \" render $t, %i } } return", "at 0\n0\n1\nat 2\n2\n1\n", None),
    ("defer { loop :l { defer { call say(2:i64) !3 } break :l } } call say(1:i64) !3 return", "1\n2\n", None),
    # A return from goes through the functions between.
    ("fn main() { call f() !3 call say(9:i64) !3 return } fn f() { defer { call say(3:i64) !3 } call g() !3 unreachable } fn g() { "
     "local @a: i64[>..] build init @a as $a { defer { call say(2:i64) !3 } call h() !3 } return } fn h() { defer { call say(1:i64) !3 } "
     "return from f }", "1\n2\n3\n9\n", None),
    ("fn main() { local @a: i64[>..] build init @a as $a { %x = call f(3:i64) into $a !3 write $a, %x } " + show("@a") + "return } "
     "fn f(%n: i64) -> i64[>..], i64 { return { build result 0 as $r { write $r, 5:i64 %z = eq %n, 0:i64 if %z { call g() !3 } "
     "%m = sub %n, 1:i64 !3 %y = call f(%m) into $r !3 write $r, %y } produce %n } } "
     "fn g() { return from f { build result 0 as $r { write $r, 0:i64 } produce 7:i64 } }", "[5, 5, 5, 0, 7, 1, 2, 3]\n", None),
    ("fn main() { defer { call f() !3 } return } fn f() { call g() !3 return } fn g() { return from f }", "", None),
    # Loops.
    ("count %i = 254:u8, 255:u8 { call big(%i) !3 } count %j = 255:u8, 3:u8 { abort \"\" !7 } count %k = -2:i8, 0:i8 { %x = conv i64, %k !3 "
     "call say(%x) !3 } return } fn big(%x: u8) { %y = conv i64, %x !3 call say(%y) !3 return", "254\n-2\n-1\n", None),
    (A + "for %x, %i in @a { %b = lt %i, 2:i64 if %b { push @a, %x } store @a[0:i64 < 3:i64], 0:i64 } " + show("@a") + "return",
     "[0, 2, 3, 1, 2]\n", None),
    (A + "for ref %x in @a :l { %v = load %x.* %w = mul %v, 2:i64 !3 store %x.*, %w %b = eq %v, 2:i64 if %b { break :l } } " + show("@a")
     + "return", "[2, 4, 3]\n", None),
    (A + "local @s: i64[:] %s = slice @a, 0:i64, 3:i64, 3:i64 store @s, %s for %x in @s { call say(%x) !3 %t = slice @a, 0:i64, 1:i64, 3:i64 "
     "store @s, %t } for %y in %s { call say(%y) !3 store @s, %s } return", "1\n1\n2\n3\n", None),
    # In the last iteration the slice still has a length, though not all of its elements.
    (A + "%s = slice @a, 0:i64, 3:i64, 3:i64 for %x, %i in %s { call say(%x) !3 %l = eq %i, 2:i64 if %l { pop @a } } return", "1\n2\n3\n", None),
    # Handed over.
    ("fn main() { " + A + "call f() with @a !3 return } fn f() with own @x: i64[>..] { push @x, 4:i64 " + show("@x") + "return }",
     "[1, 2, 3, 4]\n", None),
    ("fn main() { local @x: i64 call f() with @x !3 " + show("@x") + "return } fn f() with @y: i64 { store @y, 4:i64 return }", "4\n", None),
]

# What the operation at fault is, and what is said of it.
MISTAKES = [
    (A + "%v = load @a[3:i64 < 3:i64] return", "%v = load @a[3:i64 < 3:i64]", "it claims that 3 is an index below 3"),
    (A + "%v = load @a[-1:i64 < 3:i64] return", "%v = load @a[-1:i64 < 3:i64]", "it claims that -1 is an index below 3"),
    (A + "%v = load @a[3:i64 < 4:i64] return", "%v = load @a[3:i64 < 4:i64]", "there is no element 3: the length is 3"),
    (A + "%s = slice @a, 0:i64, 1:i64, 3:i64 %v = load %s[1:i64 < 3:i64] return", "%v = load %s[1:i64 < 3:i64]",
     "there is no element 1: the length is 1"),
    (A + "%s = slice @a, 2:i64, 1:i64, 3:i64 return", "%s = slice @a, 2:i64, 1:i64, 3:i64", "it claims that 2 to 1 are bounds up to 3"),
    (A + "%s = slice @a, 0:i64, 4:i64, 4:i64 return", "%s = slice @a, 0:i64, 4:i64, 4:i64", "there are no elements up to 4: the length is 3"),
    ('%s = text "ab" store %s[0:i64 < 2:i64], 1:u8 return', "store %s[0:i64 < 2:i64], 1:u8", "text is never changed"),
    ('%s = text "ab" %r = ref %s[1:i64 < 2:i64] store %r.*, 1:u8 return', "store %r.*, 1:u8", "text is never changed"),
    ("%v = div 1:i64, 0:i64 !3 return", "%v = div 1:i64, 0:i64 !3", "it divides by 0"),
    ("%v = mod 1:u8, 0:u8 return", "%v = mod 1:u8, 0:u8", "it divides by 0"),
    (A + "truncate @a, 0:i64 pop @a return", "pop @a", "the array is empty"),
    (A + "truncate @a, 4:i64 return", "truncate @a, 4:i64", "there is no length 4 in 3 elements"),
    (A + "truncate @a, -1:i64 return", "truncate @a, -1:i64", "there is no length -1 in 3 elements"),
    # References to what is not there any more.
    (A + "%r = push @a, 4:i64 %x = pop @a %v = load %r.* return", "%v = load %r.*", "the element that it refers to has been removed"),
    (A + "%r = push @a, 4:i64 %x = pop @a push @a, 4:i64 %v = load %r.* return", "%v = load %r.*",
     "the element that it refers to has been removed"),
    (A + "%s = slice @a, 0:i64, 3:i64, 3:i64 %q = ref @a call drop(%q) !3 for %x in %s { } return", "for %x in %s",
     "the element that it refers to has been removed"),
    (A + "%r = ref @a[0:i64 < 3:i64] build assign @a as $b { write $b, 1:i64 } store %r.*, 2:i64 return", "store %r.*, 2:i64",
     "the element that it refers to has been removed"),
    ("fn main() { %r = call f() !3 %v = load %r.* return } fn f() -> i64& { local @x: i64 store @x, 1:i64 %r = ref @x return %r }", "%v = load %r.*",
     "the storage that it refers to has ended"),
    ("fn main() { local @y: i64 store @y, 5:i64 %q = call f() !3 %z = ref @y %b = eq %q, %z return } "
     "fn f() -> i64& { local @x: i64 store @x, 1:i64 %r = ref @x return %r }", "%b = eq %q, %z", "the storage that it refers to has ended"),
    *((GONE + use + " return", use.removesuffix(" { }"), "the storage that it refers to has ended") for use in
      ("%v = load @r[0:i64 < %n]", "%v = pop @r", "for %x in @r { }")),
    (GONE + "local @c: i64&[>..] build init @c as $c { copy $c, @r } return", "copy $c, @r", "the storage that it refers to has ended"),
    # Of a slice, all has to be there, but it may be compared and measured.
    (A + "%s = slice @a, 0:i64, 3:i64, 3:i64 %x = pop @a %n = len %s %b = eq %s, %s %v = load %s[0:i64 < 3:i64] return",
     "%v = load %s[0:i64 < 3:i64]", "the element that it refers to has been removed"),
    (A + "%s = slice @a, 0:i64, 3:i64, 3:i64 %x = pop @a push @a, 4:i64 print as $t { render $t, %s } return", "render $t, %s",
     "the element that it refers to has been removed"),
    (A + "%s = slice @a, 0:i64, 3:i64, 3:i64 %x = pop @a %t = slice %s, 0:i64, 1:i64, 3:i64 return", "%t = slice %s, 0:i64, 1:i64, 3:i64",
     "the element that it refers to has been removed"),
    # Contents. Those of an array are not there when its elements are.
    *(("fn main() { local @x: i64[2] call f() with @x !3 return } fn f() with @y: i64[2] { store @y[0:i64 < 2:i64], 1:i64 store @y[1:i64 < 2:i64], "
       "2:i64 " + use + " return }", use.removesuffix(" { }"), "@x has no contents yet")
      for use in ("%v = load @y", "%r = ref @y", "%n = len @y", "for %x in @y { }")),
    ("fn main() { local @x: i64 call f() with @x !3 return } fn f() with @y: i64 { %v = load @y return }", "%v = load @y", "@x has no contents yet"),
    (ONE + "build init @x as $x { write $x, 1:i64 } return", "build init @x as $x", "@x has contents already"),
    (ONE + "block :l { build init @x as $x { break :l } } return", "build init @x as $x", "@x has contents already"),
    ("local @o: i64[1] build init @o as $o { write $o, 1:i64 } %o = load @o local @x: i64[1] build init @x as $x { write $x, 1:i64 "
     "call put(%o) with @x !3 } return", "build init @x as $x", "@x has contents already"),
    ("local @x: i64[2] store @x[0:i64 < 2:i64], 1:i64 %v = load @x[1:i64 < 2:i64] return", "%v = load @x[1:i64 < 2:i64]",
     "this part of @x was never stored"),
    ("local @x: i64[2] build init @x as $x { write $x, 1:i64 } return", "build init @x as $x", "it builds 1 elements, not 2"),
    ("local @x: i64[2] build init @x as $x { count %i = 0:i64, 3:i64 { write $x, %i } } return", "build init @x as $x", "it builds 3 elements, not 2"),
    # Regions, where the array has another name.
    (A + "%q = ref @a build append @a as $b { write $b, 4:i64 call grow(%q) !3 } return", "push %r.*, 9:i64", "elements are being built behind @a"),
    (A + "%q = ref @a build append @a as $b { write $b, 4:i64 build append %q.* as $c { write $c, 4:i64 } } return", "build append %q.* as $c",
     "elements are being built behind @a"),
    (A + "%q = ref @a build append %q.* as $b { write $b, 4:i64 call keep() with @a !3 } return", "call keep() with @a !3",
     "@a is handed over in a region that builds in it"),
    (A + "%q = ref @a build append %q.* as $b { call keep() with @a !3 } return", "call keep() with @a !3",
     "@a is handed over in a region that builds in it"),
    # What was handed over is the function's, and ends with it.
    (A + "%q = ref @a call keep() with @a !3 %n = len %q.* return", "%n = len %q.*", "the storage that it refers to has ended"),
    ("fn main() { " + A + "%q = ref @a call f(%q) with @a !3 return } fn f(%q: i64[>..]&) with own @x: i64[>..] { push @x, 1:i64 "
     "%n = len %q.* return }", "%n = len %q.*", "the storage that it refers to has ended"),
    ("fn main() { " + A + "%q = call f() with @a !3 %n = len %q.* return } fn f() with own @x: i64[>..] -> i64[>..]& { %q = ref @x return %q }",
     "%n = len %q.*", "the storage that it refers to has ended"),
    ("fn main() { " + A + "local @s: i64[>..]&[1] block :l { %q = call f() with @a, @s !3 } %s = load @s[0:i64 < 1:i64] %n = len %s.* return } "
     "fn f() with own @x: i64[>..], @s: i64[>..]&[1] -> i64 { %q = ref @x store @s[0:i64 < 1:i64], %q return from f, 1:i64 }",
     "%s = load @s[0:i64 < 1:i64]", "the storage that it refers to has ended"),
    (A + "%q = ref @a build assign %q.* as $b { call look() with @a !3 } return", "call look() with @a !3", "@a is being assigned to"),
    (A + "%q = ref @a build append @a as $b { build append %q.* as $c { write $c, 4:i64 write $b, 4:i64 } } return", "write $b, 4:i64",
     "a region further in builds in @a"),
    (A + "%q = ref @a build append @a as $b { build append %q.* as $c { write $b, 4:i64 } } return", "write $b, 4:i64",
     "a region further in builds in @a"),
    (A + "%q = ref @a build assign @a as $b { block :l { build assign %q.* as $c { write $b, 4:i64 break :l } } } return", "write $b, 4:i64",
     "a region further in builds in @a"),
    (A + "%q = ref @a block :l { build assign @a as $b { build assign %q.* as $c { } write $b, 4:i64 break :l } } return", "write $b, 4:i64",
     "a region further in has assigned to @a"),
    ("fn main() { " + A + "%q = ref @a block :l { build assign @a as $b { call f(%q) into $b !3 break :l } } return } fn f(%q: i64[>..]&) -> i64[>..] { "
     "return { build result 0 as $r { build assign %q.* as $c { write $c, 8:i64 } write $r, 5:i64 } } }", "call f(%q) into $b !3",
     "a region further in has assigned to @a"),
    (ONE.replace("local @x: i64[1] call put(%o) with @x !3 ", "local @x: i64[1] block :l { build init @x as $x { call put(%o) with @x !3 "
     "write $x, 7:i64 break :l } }") + "return", "write $x, 7:i64", "@x has contents already"),
    (A + "%q = ref @a build append @a as $b { build append %q.* as $c { call list(1:i64) into $b !3 } } return", "call list(1:i64) into $b !3",
     "a region further in builds in @a"),
    (A + "%q = ref @a build assign @a as $b { %n = len %q.* } return", "%n = len %q.*", "@a is being assigned to"),
    (A + "%q = ref @a build assign @a as $b { call f(%q) !3 } return } fn f(%r: i64[>..]&) { print as $t { render $t, %r } return", "render $t, %r",
     "@a is being assigned to"),
    (A + "%q = ref @a build assign @a as $b { build assign %q.* as $c { } } return", "build assign @a as $b", "a region further in has assigned to @a"),
    (A + "%q = ref @a build append @a as $b { build assign %q.* as $c { write $b, 1:i64 } } return", "write $b, 1:i64", "a region further in builds in @a"),
    # Control.
    (A + "call look() with @a !3 unreachable", "unreachable", "it is reached"),
]

# Ends that are none of the program's: exit code and what is said.
ENDS = [
    ("fn f() { return }", 2, "mistake: there is no main"),
    ("fn main() { %a = add 1:i8, 1:i8 return }", 2, "mistake: in main: %a = add 1:i8, 1:i8: it needs a position"),
    ("local @a: i64[16777216] return", 3, "stopped: @a is too large"),
    ("if false { local @a: i64[8388608]&[1] %r = load @a[0:i64 < 1:i64] %x = load %r.* %y = load %r.* } return", 3,
     "stopped: the values of main are too large"),
    (A + "loop { build append @a as $b { copy $b, @a } } unreachable", 3, "stopped: an array is too large"),
    (A + "local @x: i64 store @x, 0:i64 print as $t { loop { render $t, @a } } return", 3, "stopped: a line of text is too long"),
]
