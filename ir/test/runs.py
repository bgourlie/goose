"""Small programs for goose-ir run, by run.py: main's body or whole functions,
what it prints, and how it ends (None: it returns from main)."""

HEAD = 'module debug\nfile 0 "a.goose"\nfile 1 "lib.goose" library\n'

# Two arrays, @a and @b, with one element each.
AB = "local @a: i64[>..] build init @a as $a { write $a, 1:i64 } local @b: i64[>..] build init @b as $b { write $b, 2:i64 } "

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

# How a text begins that is not only what is in main.
WHOLE = "fn ", "declare ", "mir ", "global ", "const ", "start ", "export ", "extern "


def module(text):
    return HEAD + (text if text.startswith(WHOLE) else f"fn main() {{ {text} }}") + OTHERS


# An array @a with 1, 2 and 3.
A = "local @a: i64[>..] build init @a as $a { write $a, 1:i64 write $a, 2:i64 write $a, 3:i64 } "
# An array of a reference to storage that has ended, which may be there but not be read.
GONE = "local @r: i64&[>..] build init @r as $r { } scope { local @x: i64 store @x, 4:i64 %r = ref @x push @r, %r } %n = len @r "
# An array @x that a function gave its contents.
PLACED = "local @a: i64[>..] take 0, @a build init @a as $a { write $a, 1:i64 write $a, 2:i64 }"
ONE = "local @o: i64[1] build init @o as $o { write $o, 1:i64 } %o = load @o local @x: i64[1] call put(%o) with @x !3 "


def show(*things):
    return "print as $show { " + " ".join(f"render $show, {t}" for t in things) + " } "


def calc(op, a, b=None):
    """Prints what an operation gives."""
    b = "" if b is None else ", " + b
    return f"%v = {op} {a}{b} !7 " + show("%v") + "return"


def fails(message, line=7):
    return f"goose runtime error: {message} (a.goose:{line})"


# @a is built, and within that another time. That is all of it, or it is left.
TWICE = ("local @a: TYPE block :b { build init @a as $a { write $a, 1:i64 block :c { build init @a as $c { write $c, 7:i64 "
         "if LEFT { break :c } write $c, 8:i64 } break :b } write $a, 2:i64 } } " + show("@a") + "return")

# Results that are handed on by two functions, and a program that prints what it gets.
CHAIN = ("fn g(%n: i64) -> i64[>..], i64 { return { build result 0 as $r { write $r, 7:i64 %k = call h(%n) into $r !3 write $r, %k } produce %n } }\n"
         "fn h(%n: i64) -> i64[>..], i64 { return { build result 0 as $r { %k = call i(%n) into $r !4 write $r, 8:i64 } produce %k } }\n"
         "fn i(%n: i64) -> i64[>..], i64 { %m = mul %n, 2:i64 !5 return { build result 0 as $r { call list(%n) into $r !5 } produce %m } }")

def ways(*ways):
    """A program that calls f in each of these ways, and prints what it gets behind a 1."""
    return "fn main() { " + "".join(
        f"scope {{ local @a{i}: i64[>..] build init @a{i} as $a{i} {{ write $a{i}, 1:i64 %k{i} = call f({c}, {d}) into $a{i} !3 write $a{i}, %k{i} }} "
        f"print as $p{i} {{ render $p{i}, @a{i} }} }} " for i, (c, d) in enumerate(ways)) + "return }\n"

WAYS = ways(("true", "true"), ("true", "false"), ("false", "true"), ("false", "false"))
SOME = ways(("true", "true"), ("false", "true"))

RESULTS = [
    # A `load` that is not copied can be in a loop that fills an array. Its storage is still used after that, and is no place for the copies that calls get.
    ("fn main() { " + " ".join(f"local @{a}: i64[40] build init @{a} as ${a} {{ count %i{a} = 0:i64, 40:i64 {{ write ${a}, {n}:i64 }} }}" for a, n in (("a", 1), ("b", 2)))
     + " local @s: i64[40][>..] build init @s as $s { count %i = 0:i64, 3:i64 { %v = load @a write $s, %v } } %w = load @b %n = call f(%w) !3 %k = load @b %m = call f(%k) !3 "
     "%x = load @a[0:i64 < 40:i64] " + show("%x", "%n", "%m") + "return }\n"
     "fn f(%p: i64[40]) -> i64 { local @p: i64[40] store @p, %p store @p[0:i64 < 40:i64], 9:i64 %r = load @p[1:i64 < 40:i64] return %r }", "122\n", None),
    # What a return has built and given up is not there for the call that then gives all of its results.
    ("fn main() { local @x: i64[>..] build init @x as $x { call f() into $x !3 } " + show("@x") + "return }\n"
     "fn f() -> i64[>..] { return { block :l { build result 0 as $a { write $a, 42:i64 break :l } } build result 0 as $r { call g() into $r !4 } } }\n"
     "fn g() -> i64[>..] { return { build result 0 as $g { write $g, 7:i64 write $g, 8:i64 } } }", "[7, 8]\n", None),
    # The first result of the two is not the one that a call gives in C, if the first is large. And which is which, their values say.
    ("fn main() { local @x: i64 store @x, 0:i64 local @a: i64[40] %a, %b, %c = call three(5:i64) !3 store @a, %a %e = load @a[3:i64 < 40:i64] " + show("%b", "%c", "%e") + "return }\n"
     "fn three(%n: i64) -> i64[40], i64, i64 { local @o: i64[40] build init @o as $o { count %i = 0:i64, 40:i64 { write $o, %i } } %o = load @o %m = add %n, 1:i64 !3 return %o, %n, %m }",
     "563\n", None),
    # What is pushed goes to another array each time.
    ("local @a: i64[>..] build init @a as $a { } local @b: i64[>..] build init @b as $b { write $b, 5:i64 } "
     "local @r: i64[>..]&[2] build init @r as $r { %a = ref @a write $r, %a %b = ref @b write $r, %b } "
     "count %i = 0:i64, 2:i64 { %r = load @r[%i < 2:i64] push %r.*, 7:i64 } " + show("@a", "@b") + "return", "[7][5, 7]\n", None),
    # A call builds behind what is there, and what comes after it behind that.
    (f"fn main() {{ {A} build append @a as $b {{ write $b, 4:i64 call list(2:i64) into $b !3 write $b, 5:i64 call list(0:i64) into $b !3 }} {show('@a')} return }}",
     "[1, 2, 3, 4, 0, 1, 5]\n", None),
    (f"fn main() {{ {A} build append @a as $b {{ %k = call g(3:i64) into $b !3 }} push @a, %k {show('@a')} return }}\n{CHAIN}", "[1, 2, 3, 7, 0, 1, 2, 8, 6, 3]\n", None),
    # Two at a time, of which the second is built first. Each has an array of its own.
    ("fn main() { local @a: i64[>..] local @b: i64[>..] build init @a as $a { write $a, 1:i64 build init @b as $b { %n = call two() into $a, $b !3 write $b, %n } write $a, %n } "
     + show("@a", "@b") + "return }\nfn two() -> i64[>..], i64, i64[>..] { return { build result 2 as $b { write $b, 2:i64 write $b, 3:i64 } build result 0 as $a { write $a, 4:i64 } produce 9:i64 } }",
     "[1, 4, 9][2, 3, 9]\n", None),
    # In MIR a return from has what it brings somewhere else until it is there, as HIR has.
    ("fn main() { local @a: i64[>..] build init @a as $a { write $a, 9:i64 call f() into $a !3 } " + show("@a") + "return }\nfn f() -> i64[>..] { call g() !4 unreachable }\n"
     "mir fn g() { return from f { build result 0 as $r { write $r, 1:i64 } } left { leave } }", "[9, 1]\n", None),
    # A function that a `return ... from` can go to is called again while it runs, with other places for its results. Those of the first call are its places again once the
    # second has returned, has been gone back to, or is left on the way to another function.
    ("fn main() { local @o: i64[>..] build init @o as $o { write $o, 5:i64 } local @a: i64[>..] build init @a as $a { write $a, 1:i64 %p = ref @o %k = call "
     't(1:i64, %p) into $a !3 write $a, %k } print as $sh1 { render $sh1, @a render $sh1, " " render $sh1, @o } return }\n'
     "fn t(%n: i64, %o: i64[>..]&) -> i64[>..], i64 { %z = eq %n, 0:i64 if %z { return { build result 0 as $e { write $e, 100:i64 } produce 1:i64 } } %m = "
     "sub %n, 1:i64 !5 call g(%m, %o) !6 return { build result 0 as $q { write $q, 200:i64 } produce 2:i64 } }\n"
     "fn g(%n: i64, %o: i64[>..]&) { build append %o.* as $b { %k = call t(%n, %o) into $b !8 write $b, %k } return from t { build result 0 as $r { write "
     "$r, 50:i64 write $r, 51:i64 } produce %n } }", "[1, 50, 51, 0] [5, 100, 1]\n", None),
    ("fn main() { local @o: i64[>..] build init @o as $o { write $o, 5:i64 } local @a: i64[>..] build init @a as $a { write $a, 1:i64 %p = ref @o %k = call "
     't(1:i64, %p) into $a !3 write $a, %k } print as $sh2 { render $sh2, @a render $sh2, " " render $sh2, @o } return }\n'
     "fn t(%n: i64, %o: i64[>..]&) -> i64[>..], i64 { %z = eq %n, 0:i64 if %z { call leave(9:i64) !9 return { build result 0 as $e { write $e, 100:i64 } "
     "produce 1:i64 } } %m = sub %n, 1:i64 !5 call g(%m, %o) !6 return { build result 0 as $q { write $q, 200:i64 } produce 2:i64 } }\n"
     "fn g(%n: i64, %o: i64[>..]&) { build append %o.* as $b { %k = call t(%n, %o) into $b !8 write $b, %k } return from t { build result 0 as $r { write "
     "$r, 50:i64 write $r, 51:i64 } produce %n } }\n"
     "fn leave(%n: i64) { return from t { build result 0 as $lv { write $lv, 300:i64 } produce %n } }", "[1, 50, 51, 0] [5, 300, 9]\n", None),
    ("fn main() { local @o: i64[>..] build init @o as $o { write $o, 5:i64 } local @a: i64[>..] build init @a as $a { write $a, 1:i64 } %p = ref @o %q = ref "
     '@a %k = call u(1:i64, %p, %q) !3 print as $sh3 { render $sh3, @a render $sh3, " " render $sh3, @o render $sh3, " " render $sh3, %k } return }\n'
     "fn u(%n: i64, %o: i64[>..]&, %q: i64[>..]&) -> i64 { build append %q.* as $b { write $b, 71:i64 call t(%n, %o) into $b !5 } %l = len %q.* return %l }\n"
     "fn t(%n: i64, %o: i64[>..]&) -> i64[>..] { %c = eq %n, 0:i64 if %c { %z = call x() !6 return { build result 0 as $r { write $r, %z } } } %m = sub %n, "
     "1:i64 !7 %k = call u(%m, %o, %o) !8 %j = call back(%k) !9 return { build result 0 as $s { write $s, %j } } }\n"
     "fn x() -> i64 { return from u, 33:i64 }\n"
     "fn back(%k: i64) -> i64 { return from t { build result 0 as $r { write $r, 80:i64 write $r, %k } } }", "[1, 71, 80, 33] [5] 4\n", None),
    # What was loaded is what was there then.
    ("local @x: i64 store @x, 1:i64 %v = load @x store @x, 5:i64 %w = add %v, 1:i64 !2 " + show("%w") + "return", "2\n", None),
    ("fn main() { local @x: i64[40] build init @x as $x { count %i = 0:i64, 40:i64 { write $x, %i } } %v = load @x store @x[3:i64 < 40:i64], 50:i64 %n = call f(%v) !2 "
     + show("%n") + "return }\nfn f(%p: i64[40]) -> i64 { local @p: i64[40] store @p, %p %n = load @p[3:i64 < 40:i64] return %n }", "3\n", None),
    # On some of the ways to where a region is given up, something has been written, and on others not.
    ("fn f(%c: bool, %d: bool) { local @a: i64[>..] build init @a as $i { write $i, 1:i64 } block :l { build append @a as $b { if %c { write $b, 2:i64 } else { } "
     "if %d { break :l } write $b, 3:i64 } } push @a, 4:i64 " + show("@a") + "return }\nfn main() { call f(true, true) !1 call f(false, true) !1 call f(true, false) !1 return }",
     "[1, 4]\n[1, 4]\n[1, 2, 3, 4]\n", None),
    # The values of a last call are returned, but not all of them, or in another order.
    ('fn main() { local @a: i64[>..] build init @a as $a { %y = call f(4:i64) into $a !3 } print as $sh5 { render $sh5, @a render $sh5, " " render $sh5, %y '
     "} return }\n"
     "fn f(%n: i64) -> i64[>..], i64 { return { build result 0 as $r { %b, %c = call g(%n) into $r !4 } produce %c } }\n"
     "fn g(%n: i64) -> i64, i64, i64[>..] { return { build result 2 as $r { write $r, %n } produce 5:i64, 6:i64 } }", "[4] 6\n", None),
    ('fn main() { local @a: i64[>..] build init @a as $a { %y, %z = call f(4:i64) into $a !3 } print as $sh3 { render $sh3, @a render $sh3, " " render $sh3, '
     '%y render $sh3, " " render $sh3, %z } return }\n'
     "fn f(%n: i64) -> i64[>..], i64, i64 { return { build result 0 as $r { %b, %c = call g(%n) into $r !4 } produce %c, %b } }\n"
     "fn g(%n: i64) -> i64, i64, i64[>..] { return { build result 2 as $r { write $r, %n } produce 5:i64, 6:i64 } }", "[4] 6 5\n", None),
    # What a function is handed is not the caller's own array if that can be changed through a reference meanwhile.
    ("fn main() { local @x: i64[40] build init @x as $x { count %i3 = 0:i64, 40:i64 { %j3 = add %i3, 3:i64 !1 write $x, %j3 } } %v = load @x %r = ref @x "
     "call f(%v, %r) !3 return }\n"
     "fn f(%p: i64[40], %r: i64[40]&) { local @p: i64[40] store @p, %p store %r.*[2:i64 < 40:i64], 99:i64 %v = load @p[2:i64 < 40:i64] print as $sh14 { "
     "render $sh14, %v } return }", "5\n", None),
    # Of two results that are stored in the same place, the one stays that is stored last.
    ("fn main() { local @x: i64[40] build init @x as $x { count %i3 = 0:i64, 40:i64 { %j3 = add %i3, 3:i64 !1 write $x, %j3 } } %a, %b = call f() !3 store "
     "@x, %b store @x, %a %v = load @x[2:i64 < 40:i64] print as $sh2 { render $sh2, %v } return }\n"
     "fn f() -> i64[40], i64[40] { local @p: i64[40] build init @p as $p { count %i10 = 0:i64, 40:i64 { %j10 = add %i10, 10:i64 !1 write $p, %j10 } } local "
     "@q: i64[40] build init @q as $q { count %i20 = 0:i64, 40:i64 { %j20 = add %i20, 20:i64 !1 write $q, %j20 } } %p = load @p %q = load @q return %p, %q }", "12\n", None),
    # What has been appended is given up, with something and with nothing there of it.
    ("mir fn main() { local @a: i64[>..] take 0, @a build init @a as $a { write $a, 1:i64 } count %i = 0:i64, 4:i64 :l { build append @a as $b { "
     "%z = eq %i, 0:i64 if %z { drop $b push @a, 7:i64 continue :l } write $b, %i %t = eq %i, 2:i64 if %t { drop $b push @a, 8:i64 continue :l } write $b, 5:i64 } } "
     "print 1 as $t { render $t, @a } give @a return }", "[1, 7, 1, 5, 8, 3, 5]\n", None),
    # So is a new content, which leaves the array empty, and one that another takes the place of.
    ("mir fn main() { local @a: i64[>..] take 0, @a build init @a as $a { write $a, 1:i64 } count %i = 0:i64, 2:i64 { block :b { build assign @a as $b { write $b, 4:i64 write $b, 5:i64 "
     "%z = eq %i, 0:i64 if %z { drop $b push @a, 7:i64 break :b } } } print 1 as $t { render $t, @a } } give @a return }", "[7]\n[4, 5]\n", None),
    ("mir fn main() { local @a: i64[>..] take 0, @a block :b { build init @a as $a { write $a, 1:i64 write $a, 2:i64 %c = eq 1:i64, 1:i64 if %c { build init @a as $b { write $b, 7:i64 } drop $a break :b } } } "
     "push @a, 8:i64 print 1 as $t { render $t, @a } give @a return }", "[7, 8]\n", None),
    # A line is, and another begun.
    ("mir fn main() { count %i = 0:i64, 3:i64 :l { print 0 as $t { render $t, %i %z = eq %i, 1:i64 if %z { drop $t print 0 as $u { render $u, 9:i64 } continue :l } render $t, %i } } return }",
     "00\n9\n22\n", None),
    # The defers can print as well, with an array of their own, once the line is given up.
    ("fn main() { defer { print as $u { local @t: i64[>..] build init @t as $q { write $q, 5:i64 } render $u, @t } } print as $t { render $t, 1:i64 return } return }", "[5]\n", None),
    # A result has been built within another one's region for it, and is given up with that.
    *(("fn main() { local @c: i64[>..] build init @c as $c { write $c, 1:i64 call f(" + c + ") into $c !3 } " + show("@c") + "return }\n"
       "fn f(%c: i64) -> i64[>..] { block :b { return { build result 0 as $r { write $r, 5:i64 build result 0 as $s { write $s, 6:i64 write $s, 7:i64 } "
       "%y = eq %c, 1:i64 if %y { break :b } return { build result 0 as $t { write $t, 8:i64 } } } } } return { build result 0 as $u { write $u, 9:i64 } } }", out, None)
      for c, out in (("0:i64", "[1, 8]\n"), ("1:i64", "[1, 9]\n"))),
    # A result is, while it is built or afterwards, and the return goes on elsewhere.
    *(("fn main() { local @c: i64[>..] build init @c as $c { write $c, 1:i64 %k = call f(" + c + ") into $c !3 write $c, 2:i64 } " + show("@c") + "return }\n"
       "mir fn f(%c: i64) -> i64[>..], i64 { count %i = 0:i64, 1:i64 :l { return { build result 0 as $r { write $r, 5:i64 %y = eq %c, 1:i64 if %y { drop $r break :l } write $r, 6:i64 } "
       "%z = eq %c, 2:i64 if %z { drop $r return { build result 0 as $s { write $s, 7:i64 } produce 0:i64 } } produce 0:i64 } } "
       "return { build result 0 as $t { write $t, 8:i64 } produce 0:i64 } }", out, None)
      for c, out in (("0:i64", "[1, 5, 6, 2]\n"), ("1:i64", "[1, 8, 2]\n"), ("2:i64", "[1, 7, 2]\n"))),
    # What is done when a call is left can end the program.
    ("mir fn main() { local @x: i64 store @x, 1:i64 call h() with @x free 0 left !3 { leave } return }\n"
     "mir fn h() with @x: i64 { call g() with @x free 0 left !4 { exit 3:i64 } return }\nmir fn g() with @x: i64 { store @x, 2:i64 return from main }", "", 3),
    # So can what is done when the last call of a return is left, and that is not what the return does.
    ("fn main() { local @c: i64[>..] build init @c as $c { call f() into $c !3 } " + show("@c") + "return }\n"
     "mir fn f() -> i64[>..] { return { build result 0 as $r { write $r, 1:i64 } call g(false) free 0 left !4 { drop $r exit 3:i64 } } }\n"
     "mir fn g(%c: bool) { if %c { return from main } return }", "[1]\n", None),
    # A function is left while it builds an array of its own, a line, a result, and one of its caller's.
    *(("fn main() { local @c: i64[>..] build init @c as $c { write $c, 1:i64 %k = call f(" + c + ") into $c !3 write $c, %k } " + show("@c") + "return }\n"
       "mir fn f(%c: bool) -> i64[>..], i64 { local @a: i64[>..] take 0, @a build init @a as $a { write $a, 3:i64 } %r = ref @a "
       "%n = call g(%r, %c) free 1 left !4 { print 1 as $t { render $t, @a } give @a leave } "
       "return { build result 0 as $r { copy $r, @a } give @a produce %n } }\n"
       "mir fn g(%r: i64[>..]&, %c: bool) -> i64 { local @b: i64[>..] take 0, @b build init @b as $b { write $b, 4:i64 } "
       "build append %r.* as $a { write $a, 5:i64 build append @b as $c { write $c, 6:i64 print 1 as $t { render $t, 7:i64 "
       "%n = call h(%c) free 2 left !5 { drop $t drop $c drop $a push @b, 8:i64 %l = len @b push %r.*, %l give @b leave } render $t, %n } write $c, 9:i64 } copy $a, @b } "
       "%m = len @b give @b return %m }\n"
       "mir fn h(%c: bool) -> i64 { if %c { return from f { build result 0 as $s { write $s, 0:i64 } produce 2:i64 } left { leave } } return 3:i64 }", out, None)
      for c, out in (("true", "[3, 2]\n[1, 0, 2]\n"), ("false", "73\n[1, 3, 5, 4, 6, 9, 3]\n"))),
    # An array that is declared before the return and gets its contents in it.
    ("fn main() { local @a: i64[>..] build init @a as $a { call f() into $a !3 } " + show("@a") + "return }\n"
     "fn f() -> i64[>..] { local @a: i64[>..] return { build init @a as $a { write $a, 1:i64 } push @a, 2:i64 build result 0 as $r { move $r, @a } } }", "[1, 2]\n", None),
    # A recursion adds to the same one, before and after.
    ("fn main() { local @a: i64[>..] build init @a as $a { call down(3:i64) into $a !3 } " + show("@a") + "return }\n"
     "fn down(%n: i64) -> i64[>..] { %z = le %n, 0:i64 if %z { return { build result 0 as $e { } } } %m = sub %n, 1:i64 !4 "
     "return { build result 0 as $r { write $r, %n call down(%m) into $r !4 write $r, %n } } }", "[3, 2, 1, 1, 2, 3]\n", None),
    # A result of which the return fails is never there.
    (f"fn main() {{ {A} build append @a as $b {{ %k = call bad() into $b !3 }} return }}\nfn bad() -> i64[>..], i64 {{ return {{ build result 0 as $r {{ write $r, 1:i64 }} abort \"no\" !4 }} }}",
     "", fails("no", 4)),
    # A call after a result is built gives it up, with one of its own, or comes back.
    *(("fn main() { local @c: i64[>..] build init @c as $c { write $c, 1:i64 %k = call f(" + c + ") into $c !3 write $c, %k } " + show("@c") + "return }\n"
       "fn f(%c: bool) -> i64[>..], i64 { return { build result 0 as $r { write $r, 4:i64 write $r, 5:i64 } %n = call g(%c) !4 produce %n } }\n"
       "fn g(%c: bool) -> i64 { if %c { return from f { build result 0 as $s { write $s, 7:i64 } produce 2:i64 } } return 3:i64 }", out, None)
      for c, out in (("true", "[1, 7, 2]\n"), ("false", "[1, 4, 5, 3]\n"))),
    # In MIR, too, a return from gives what another function's caller wants.
    ("fn main() { local @c: i64[>..] build init @c as $c { %k = call f() into $c !3 write $c, %k } " + show("@c") + "return }\n"
     "mir fn f() -> i64[>..], i64 { return { %n = call g() free 0 left !4 { leave } build result 0 as $r { write $r, 1:i64 } produce %n } }\n"
     "mir fn g() -> i64 { return from f { build result 0 as $s { write $s, 7:i64 } produce 2:i64 } left { leave } }", "[7, 2]\n", None),
    # One is built from the function's own arrays, one of which another call has made.
    (f"fn main() {{ local @c: i64[>..] build init @c as $c {{ call own(2:i64) into $c !3 }} {show('@c')} return }}\n"
     f"fn own(%n: i64) -> i64[>..] {{ {A} local @b: i64[>..] build init @b as $b {{ call list(%n) into $b !3 }} push @a, %n return {{ build result 0 as $r {{ copy $r, @b copy $r, @a }} }} }}",
     "[0, 1, 1, 2, 3, 2]\n", None),
    # An array of the return itself is copied, and one that gets its contents by turns has its place before that.
    ("fn main() { local @c: i64[>..] build init @c as $c { call own() into $c !3 call turns(true) into $c !3 call turns(false) into $c !3 } " + show("@c") + "return }\n"
     "fn own() -> i64[>..] { return { local @t: i64[>..] build init @t as $t { write $t, 1:i64 } build result 0 as $r { move $r, @t } } }\n"
     "fn turns(%c: bool) -> i64[>..] { local @a: i64[>..] if %c { build init @a as $a { write $a, 2:i64 } } else { build init @a as $b { write $b, 3:i64 } } "
     "return { build result 0 as $r { move $r, @a } } }", "[1, 2, 3]\n", None),
    # What another return reads after its result can come from a slice that is only a value.
    ("fn main() { local @c: i64[>..] build init @c as $c { %k = call f(true) into $c !3 write $c, %k %l = call f(false) into $c !3 write $c, %l } " + show("@c") + "return }\n"
     "fn f(%c: bool) -> i64[>..], i64 { local @a: i64[>..] build init @a as $a { call list(3:i64) into $a !4 } %s = slice @a, 0:i64, 3:i64, 3:i64 %r = ref %s[1:i64 < 3:i64] "
     "if %c { return { build result 0 as $r { write $r, 5:i64 } %v = load %r.* produce %v } } return { build result 0 as $m { move $m, @a } produce 4:i64 } }", "[5, 1, 0, 1, 2, 4]\n", None),
    # Or be popped before.
    ("fn main() { local @c: i64[>..] build init @c as $c { %k = call f(true) into $c !3 write $c, %k %l = call f(false) into $c !3 write $c, %l } " + show("@c") + "return }\n"
     "fn f(%c: bool) -> i64[>..], i64 { local @a: i64[>..] build init @a as $a { call list(3:i64) into $a !4 } %q = ref @a[1:i64 < 3:i64] local @rs: i64&[>..] build init @rs as $s { write $s, %q } %r = pop @rs "
     "if %c { return { build result 0 as $r { write $r, 5:i64 } %v = load %r.* produce %v } } return { build result 0 as $m { move $m, @a } produce 4:i64 } }", "[5, 1, 0, 1, 2, 4]\n", None),
    # Or is one of them from the beginning on, behind what the caller has already. Another return gives something else.
    *(("fn main() { local @c: i64[>..] build init @c as $c { write $c, 7:i64 %k = call named(" + c + ") into $c !3 write $c, %k call list(2:i64) into $c !3 } " + show("@c") + "push @c, 9:i64 " + show("@c").replace("$show", "$then") + "return }\n"
       "fn named(%c: bool) -> i64[>..], i64 { local @a: i64[>..] build init @a as $a { call list(3:i64) into $a !4 } if %c { return { build result 0 as $r { write $r, 5:i64 } produce 6:i64 } } "
       "push @a, 4:i64 %n = len @a return { build result 0 as $s { move $s, @a } produce %n } }", f"[{out}]\n[{out}, 9]\n", None)
      for c, out in (("true", "7, 5, 6, 0, 1"), ("false", "7, 0, 1, 2, 4, 4, 0, 1"))),
    # If the caller builds an array of a fixed size, too.
    ("fn main() { local @c: i64[4] build init @c as $c { call some() into $c !3 write $c, 5:i64 } " + show("@c") + "return }\n"
     f"fn some() -> i64[>..] {{ {A} return {{ build result 0 as $r {{ move $r, @a }} }} }}", "[1, 2, 3, 5]\n", None),
    ("mir fn main() { local @c: i64[4] build init @c as $c { call some() into $c free 0 !3 write $c, 5:i64 } print 0 as $t { render $t, @c } return }\n"
     "mir fn some() -> i64[>..] { local @a: i64[>..] take result 0, @a build init @a as $a { write $a, 1:i64 } push @a, 2:i64 push @a, 3:i64 return { keep result 0, @a } }", "[1, 2, 3, 5]\n", None),
    # Of two, the second is done first. What comes last can fail.
    ("fn main() { local @c: i64[>..] local @d: i64[>..] build init @c as $c { build init @d as $d { %k = call pair() into $c, $d !3 } } " + show("@c", "%k", "@d") + "return }\n"
     "mir fn pair() -> i64[>..], i64, i64[>..] { local @a: i64[>..] take result 0, @a build init @a as $a { write $a, 1:i64 } local @b: i64[>..] take result 2, @b build init @b as $b { copy $b, @a write $b, 2:i64 } "
     "return { keep result 2, @b %n = len @a keep result 0, @a produce %n } }", "[1]1[1, 2]\n", None),
    ("fn main() { local @c: i64[>..] build init @c as $c { %k = call late() into $c !3 } return }\n"
     f"fn late() -> i64[>..], i64 {{ {A} return {{ build result 0 as $r {{ move $r, @a }} abort \"no\" !4 }} }}", "", fails("no", 4)),
    # And from one that is only there in the return.
    ("fn main() { local @c: i64[>..] build init @c as $c { %n = call f() into $c !3 write $c, %n } " + show("@c") + "return }\n"
     "fn f() -> i64[>..], i64 { return { local @t: i64[>..] build init @t as $t { call list(3:i64) into $t !4 } build result 0 as $r { copy $r, @t } %n = len @t produce %n } }",
     "[0, 1, 2, 3]\n", None),
    # Of elements that are arrays themselves.
    ("fn main() { local @o: i64[2] build init @o as $o { write $o, 1:i64 write $o, 2:i64 } %o = load @o local @c: i64[2][>..] build init @c as $c { call pairs(%o) into $c !3 write $c, %o } "
     + show("@c") + "return }\nfn pairs(%o: i64[2]) -> i64[2][>..] { local @a: i64[2][>..] build init @a as $a { write $a, %o write $a, %o } return { build result 0 as $r { copy $r, @a } } }",
     "[[1, 2], [1, 2], [1, 2]]\n", None),
    # A large one, of which another function gives the contents.
    ("fn main() { local @a: i64[600] call fill() with @a !3 %v = load @a[7:i64 < 600:i64] " + show("%v") + "return }\n"
     "fn fill() with @a: i64[600] { count %i = 0:i64, 600:i64 { store @a[%i < 600:i64], %i } return }", "7\n", None),
    # An array that is handed over gets longer there, or shorter, and is handed on. Its place is free afterwards.
    *((f"fn main() {{ local @c: i64[>..] build init @c as $c {{ scope {{ {A} %k = call takes(%n) with @a into $c !3 }} write $c, %k {A.replace('@a', '@d').replace('$a', '$d')} copy $c, @d }} {show('@c')} return }}\n"
       .replace("%n", n) + "fn takes(%n: i64) with own @x: i64[>..] -> i64[>..], i64 { count %i = 0:i64, %n { push @x, %i } truncate @x, %n local @y: i64[>..] build init @y as $y { copy $y, @x } "
       "call keep() with @y !4 %l = len @x return { build result 0 as $r { copy $r, @x } produce %l } }", out, None)
      for n, out in (("6:i64", "[1, 2, 3, 0, 1, 2, 6, 1, 2, 3]\n"), ("1:i64", "[1, 1, 1, 2, 3]\n"), ("0:i64", "[0, 1, 2, 3]\n"))),
    # What a region has built is its own, wherever that lies.
    *((TWICE.replace("TYPE", t).replace("LEFT", left), out, None) for t in ("i64[2]", "i64[>..]") for left, out in (("true", "[1, 2]\n"), ("false", "[7, 8]\n"))),
    # An array that a recursion holds. As MIR, each round would need one more stack.
    ("fn main() { %n = call f(3:i64) !3 " + show("%n") + "return } fn f(%n: i64) -> i64 { local @a: i64[>..] build init @a as $a { write $a, %n } %c = gt %n, 0:i64 "
     "if %c { %k = sub %n, 1:i64 !4 %m = call f(%k) !4 push @a, %m } %x = pop @a return %x }", "0\n", None),
    # Two functions that call each other, of which only one says so.
    ("fn main() { %n = call f(3:i64) !3 " + show("%n") + "return } fn f(%n: i64) -> i64 cycle 3 { %c = gt %n, 0:i64 if %c { %m = call g(%n) !4 return %m } return %n } "
     "fn g(%n: i64) -> i64 { %k = sub %n, 1:i64 !5 %m = call f(%k) !5 return %m }", "0\n", None),
    # A number that another cycle has is not given again.
    ("fn main() { call f(1:i64) !3 return } mir fn f(%n: i64) cycle 1 { local @a: i64[>..] take 0, @a call g(%n) free 1 !4 give @a %c = gt %n, 1:i64 "
     "if %c { call f(%n) free 0 !5 } return } fn g(%n: i64) { %c = gt %n, 1:i64 if %c { call g(%n) !6 } return }", "", None),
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
    # Nobody calls main.
    ("fn main() { check.assert false !1:3 return }", "", "goose runtime error: assert failed (lib.goose:3)"),
    # What the program wrote is where it is, also in a function of the library, and the other way round.
    ("fn main() { call lib() !6 return } fn lib() { check.assert false !7 return }", "", fails("assert failed")),
    ("fn main() { call f() !7 return } fn f() { %a = add 1:i64, 1:i64 !5 check.assert false !1:3 return }", "", fails("assert failed")),
    ("fn main() { call f() !5 return } fn f() { call lib() !7 return } fn lib() { %a = neg 1:i64 !1:3 call lib2() !1:4 return } fn lib2() { check.assert false !1:2 return }", "", fails("assert failed")),
    ("fn main() { call main() !7 return }", "", "goose runtime error: native call stack overflow"),
    # (Of more than 64 KB at once, the runtime does not notice that.)
    ("fn main() { local @a: i64[5000] call main() !7 return }", "", "goose runtime error: native call stack overflow"),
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
    # A defer is written out at each way out: its values, places, limits, labels and roots are those of the copy.
    ("fn main() { local @a: i64[>..] build init @a as $a { write $a, 4:i64 write $a, 5:i64 write $a, 6:i64 } count %k = 0:i64, 3:i64 :l { defer { "
     "%l = len @a count %i = 0:i64, %l :m { %v = load @a[%i < %l] %z = eq %v, 5:i64 if %z { continue :m } %n = add %i, 1:i64 !5 %s = slice @a, "
     "0:i64, %n, 3:i64 !5 local @x: i64 store @x, %n local @r: i64& in @a | in @x %x = ref @x store @r, %x %y = load @r %w = load %y.* print as "
     "$t { render $t, %v render $t, \" \" render $t, %w render $t, %s } } } %o = eq %k, 1:i64 if %o { continue :l } } return }",
     "4 1[4]\n6 3[4, 5, 6]\n4 1[4]\n6 3[4, 5, 6]\n4 1[4]\n6 3[4, 5, 6]\n", None),
    # One that is nested too deeply where an exit comes to it leaves the function as it is.
    ("fn main() { call f(true) !3 call f(false) !3 return }\n"
     "fn f(%c: bool) { defer { " + "if %c { " * 600 + "call say(1:i64) !3 " + "} " * 601 + "if %c { " * 600 + "return " + "} " * 600 + "call say(2:i64) !3 return }", "1\n2\n", None),
    ("fn main() { call f() !3 return }\nfn f() { defer { call say(1:i64) !3 } " + "scope { " * 998 + "call g() !1 " + "} " * 998 + "return }\nfn g() { return from f }", "1\n", None),
    # What is declared in one leads to what is declared later in the defer around it, and to what another function
    # says that it leads to.
    ("fn main() { call f(1:i64) !3 call f(5:i64) !3 return }\n"
     "fn f(%n: i64) { local @x: i64 store @x, 7:i64 defer { %x = ref @x local @xs: i64&[>..] in @x | in @b build init @xs as $x { write $x, %x } "
     "scope { defer { local @q: i64& in @x | in @b store @q, %x call say(%n) !3 } } local @b: i64 store @b, %n %b = ref @b push @xs, %b "
     "for %v in @xs { %w = load %v.* call say(%w) !3 } } %c = lt 3:i64, %n if %c { return } call say(0:i64) !3 return }",
     "0\n1\n7\n1\n5\n7\n5\n", None),
    ("fn main() { call f(1:i64) !3 call f(5:i64) !3 return }\n"
     "fn f(%n: i64) { defer { local @x: i64 store @x, %n %x = ref @x local @r: i64& in @x store @r, %x call add() with @r !3 %y = load @x call say(%y) !3 } "
     "%c = lt 3:i64, %n if %c { return } call say(0:i64) !3 return }\n"
     "fn add() with @r: i64& in @x of f { %r = load @r %v = load %r.* %w = add %v, 1:i64 !5 store %r.*, %w return }",
     "0\n2\n6\n", None),
    # That can be in a defer further in, which has several copies in one of the outer one, or in one that is never
    # written, or that is written before the end of what it is outside of.
    ("fn main() { call f(true) !3 call f(false) !3 return }\n"
     "fn f(%c: bool) { defer { local @r: i64& in @x block :b { defer { local @x: i64 store @x, 1:i64 %p = ref @x store @r, %p %v = load %p.* call say(%v) !3 } "
     "if %c { break :b } } } if %c { return } call say(0:i64) !3 return }", "1\n0\n1\n", None),
    ("fn main() { call f() !3 return }\nfn f() { defer { local @x: i64 store @x, 1:i64 %p = ref @x call g(%p) !3 } call say(0:i64) !3 exit 0:i64 }\n"
     "fn g(%p: i64& in @x of f) { store %p.*, 2:i64 return }", "0\n", None),
    ("fn main() { call f() !3 return }\nfn f() { local @r: i64& outlives @x defer { local @y: i64 store @y, 1:i64 %p = ref @y store @r, %p %v = load %p.* call say(%v) !3 } "
     "scope { local @x: i64 return } unreachable }", "1\n", None),
    # What a return brings, while something is written to a region that it leaves.
    ("fn main() { local @b: i64[>..] build init @b as $b { write $b, 3:i64 call f() into $b !3 } print as $t { render $t, @b } return }\n"
     "fn f() -> i64[>..] { return { build result 0 as $z { call h() into $z !3 } } }\n"
     "fn h() -> i64[>..] { return { build result 0 as $o { return from f { build result 0 as $r { write $r, 7:i64 write $o, 9:i64 write $r, 8:i64 } } } } }", "[3, 7, 8]\n", None),
    # An array that is passed by value can have references to it, too.
    ("fn main() { local @a: i64&[>..] build init @a as $a { } call f(true) with @a !3 local @b: i64&[>..] build init @b as $b { } call f(false) with @b !3 return }\n"
     "fn f(%c: bool) with own @a: i64&[>..] in @x given nowhere { defer { local @x: i64 store @x, 1:i64 %p = ref @x push @a, %p %v = load %p.* call say(%v) !3 } "
     "if %c { return } call say(0:i64) !3 return }", "1\n0\n1\n", None),
    # Without the storage that is never there, %p would say what the class is.
    ("fn main() { local @a: i64 store @a, 1:i64 local @b: i64 store @b, 2:i64 defer { local @x: i64 store @x, 3:i64 %r = ref @x call g(%r, %r) !3 } "
     "%p = ref @a %q = ref @b call g(%p, %q) !3 exit 0:i64 }\n"
     "fn g(%p: i64& outlives #1 | in @x of main, %q: i64& outlives #1) { local @r: i64& in #1 store @r, %q %v = load %q.* call say(%v) !3 return }", "2\n", None),
    # Whether a return that is left has built a result by then depends on the way: an if, one in another, a loop that
    # may run not at all, one that is left with it, and an else that begins with nothing.
    (SOME + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { return { if %c { build result 0 as $r { write $r, 5:i64 } } else { } if %d "
     "{ break :o } exit 3:i64 } } return { build result 0 as $last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 9, 8]\n[1, 9, 8]\n", None),
    (SOME + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { return { if %c { } else { build result 0 as $r { write $r, 5:i64 } } if %d "
     "{ break :o } exit 3:i64 } } return { build result 0 as $last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 9, 8]\n[1, 9, 8]\n", None),
    (SOME + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { return { if %c { } else { if %c { } else { build result 0 as $r { write $r, "
     "5:i64 } } } if %d { break :o } exit 3:i64 } } return { build result 0 as $last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 9, 8]\n[1, 9, 8]\n", None),
    (SOME + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { return { %n = if %c -> i64 { produce 1:i64 } else { produce 0:i64 } count "
     "%i = 0:i64, %n :l { build result 0 as $r { write $r, 5:i64 } break :l } if %d { break :o } exit 3:i64 } } return { build result 0 "
     "as $last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 9, 8]\n[1, 9, 8]\n", None),
    (SOME + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { return { loop :l { if %c { build result 0 as $r { write $r, 5:i64 } break "
     ":l } else { build result 0 as $s { write $s, 6:i64 } break :l } } if %d { break :o } exit 3:i64 } } return { build result 0 as "
     "$last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 9, 8]\n[1, 9, 8]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { return { if %c { build result 0 as $r { write $r, 5:i64 } } else { if %d { "
     "break :o } build result 0 as $s { write $s, 6:i64 } } produce 4:i64 } } return { build result 0 as $last { write $last, 9:i64 } "
     "produce 8:i64 } }",
     "[1, 5, 4]\n[1, 5, 4]\n[1, 9, 8]\n[1, 6, 4]\n", None),
    # A return in a return builds the same result again, also behind an if where another one did, and one that goes back
    # into the return or the region around it gives up only what is its own.
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { return { build result 0 as $r { write $r, 5:i64 } %x = if %c -> i64 { return { build "
     "result 0 as $s { write $s, 20:i64 } produce 21:i64 } } else { produce 2:i64 } %y = if %d -> i64 { return { build result 0 as $t { "
     "write $t, 30:i64 } produce 31:i64 } } else { produce 2:i64 } produce %y } }",
     "[1, 20, 21]\n[1, 20, 21]\n[1, 30, 31]\n[1, 5, 2]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { return { build result 0 as $r { write $r, 5:i64 } %x = block :b -> i64 { return { "
     "build result 0 as $s { write $s, 7:i64 } if %c { break :b, 3:i64 } produce 6:i64 } } produce %x } }",
     "[1, 5, 3]\n[1, 5, 3]\n[1, 7, 6]\n[1, 7, 6]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { return { build result 0 as $r { write $r, 5:i64 count %i = 0:i64, 2:i64 :l { return { "
     "build result 0 as $s { write $s, 7:i64 if %c { continue :l } write $s, 8:i64 } produce 6:i64 } } write $r, 4:i64 } produce 3:i64 } "
     "}",
     "[1, 5, 4, 3]\n[1, 5, 4, 3]\n[1, 7, 8, 6]\n[1, 7, 8, 6]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { return { build result 0 as $r { write $r, 5:i64 if %c { return { build "
     "result 0 as $s { write $s, 7:i64 } produce 6:i64 } } else { if %d { break :o } } write $r, 4:i64 } produce 3:i64 } } return { "
     "build result 0 as $last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 7, 6]\n[1, 7, 6]\n[1, 9, 8]\n[1, 5, 4, 3]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { return { build result 0 as $r { write $r, 5:i64 } %x = if %c -> i64 { "
     "return { build result 0 as $s { write $s, 7:i64 } if %d { break :o } produce 6:i64 } } else { produce 4:i64 } produce %x } } "
     "return { build result 0 as $last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 9, 8]\n[1, 7, 6]\n[1, 5, 4]\n[1, 5, 4]\n", None),
    # A region in one for the same array or result, which has another name, or another way to it: what the inner one
    # has built stays if that is done, and the outer one goes on if it is not.
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { return { block :b { build result 0 as $r { write $r, 5:i64 block :m { build result 0 "
     "as $s { write $s, 7:i64 if %c { break :m } write $s, 8:i64 } break :b } write $r, 4:i64 } } produce 3:i64 } }",
     "[1, 5, 4, 3]\n[1, 5, 4, 3]\n[1, 7, 8, 3]\n[1, 7, 8, 3]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { return { block :b { build result 0 as $r { write $r, 5:i64 build result 0 as $s { "
     "write $s, 7:i64 } break :b } } produce 3:i64 } }",
     "[1, 7, 3]\n[1, 7, 3]\n[1, 7, 3]\n[1, 7, 3]\n", None),
    ("fn main() { call f(true) !3 call f(false) !3 return }\nfn f(%c: bool) { local @a: i64[>..] build init @a as $i { write $i, 9:i64 } %r = ref "
     "@a block :b { build assign @a as $a { write $a, 1:i64 block :m { build assign %r.* as $b { write $b, 7:i64 if %c { break :m } write $b, "
     "8:i64 } break :b } write $a, 2:i64 } } print as $show { render $show, @a } return }",
     "[1, 2]\n[7, 8]\n", None),
    # An array that is a result already, and another return after that: in a loop, out of the return, in it, and not at all.
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { count %i = 0:i64, 2:i64 :l { local @a: i64[>..] build init @a as $a { write $a, 3:i64 "
     "write $a, 4:i64 } return { build result 0 as $m { move $m, @a } if %c { continue :l } if %d { return { build result 0 as $r { "
     "write $r, 7:i64 } produce 6:i64 } } produce %i } } return { build result 0 as $last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 9, 8]\n[1, 9, 8]\n[1, 7, 6]\n[1, 3, 4, 0]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { block :o { local @a: i64[>..] build init @a as $a { write $a, 3:i64 write $a, 4:i64 } "
     "if %c { return { build result 0 as $m { move $m, @a } break :o } } return { build result 0 as $n { move $n, @a } produce 1:i64 } } "
     "return { build result 0 as $last { write $last, 9:i64 } produce 8:i64 } }",
     "[1, 9, 8]\n[1, 9, 8]\n[1, 3, 4, 1]\n[1, 3, 4, 1]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { local @a: i64[>..] build init @a as $a { write $a, 3:i64 write $a, 4:i64 } if %d { "
     "return { build result 0 as $m { move $m, @a } produce 1:i64 } } return { build result 0 as $r { write $r, 5:i64 } if %c { return { "
     "build result 0 as $s { write $s, 7:i64 } produce 6:i64 } } produce 4:i64 } }",
     "[1, 3, 4, 1]\n[1, 7, 6]\n[1, 3, 4, 1]\n[1, 5, 4]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { local @a: i64[>..] build init @a as $a { write $a, 3:i64 write $a, 4:i64 } return { "
     "build result 0 as $m { move $m, @a } %x = if %c -> i64 { return { build result 0 as $r { write $r, 7:i64 } %l = len @a produce %l "
     "} } else { produce 4:i64 } produce %x } }",
     "[1, 7, 2]\n[1, 7, 2]\n[1, 3, 4, 4]\n[1, 3, 4, 4]\n", None),
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { local @a: i64[>..] build init @a as $a { write $a, 3:i64 write $a, 4:i64 } block :o { "
     "return { build result 0 as $r { write $r, 7:i64 } if %c { break :o } produce 4:i64 } } push @a, 5:i64 return { build result 0 as "
     "$m { move $m, @a } produce 1:i64 } }",
     "[1, 3, 4, 5, 1]\n[1, 3, 4, 5, 1]\n[1, 7, 4]\n[1, 7, 4]\n", None),
    # The defers of a block that is left in a line, when the line is given up already.
    ("print as $t { render $t, 1:i64 block :b { defer { local @c: i64[>..] build init @c as $c { write $c, 5:i64 } print as $v { render $v, @c } "
     "} print as $u { render $u, 2:i64 break :b } } render $t, 3:i64 } return",
     "[5]\n13\n", None),
    # A return that can be left stays in the line around it, which is given up at its end.
    (WAYS + "fn f(%c: bool, %d: bool) -> i64[>..], i64 { print as $t { render $t, 1:i64 block :o { return { build result 0 as $r { write $r, "
     "5:i64 } if %c { break :o } produce 4:i64 } } render $t, 2:i64 } return { build result 0 as $last { write $last, 9:i64 } produce "
     "8:i64 } }",
     "12\n[1, 9, 8]\n12\n[1, 9, 8]\n[1, 5, 4]\n[1, 5, 4]\n", None),
    # A result in the region of another one, and an array of a fixed size that is left.
    ("fn main() { local @a: i64[>..] local @b: i64[>..] build init @a as $a { write $a, 1:i64 build init @b as $b { write $b, 2:i64 write $b, "
     "3:i64 call f() into $a, $b !3 } } print as $show { render $show, @a render $show, @b } return }\nfn f() -> i64[>..], i64[>..] { return { "
     "build result 0 as $r { write $r, 5:i64 build result 1 as $s { write $s, 7:i64 } write $r, 6:i64 } } }",
     "[1, 5, 6][2, 3, 7]\n", None),
    ("count %i = 0:i64, 2:i64 :l { local @a: i64[2] build init @a as $a { write $a, 1:i64 %z = eq %i, 0:i64 if %z { continue :l } write $a, 2:i64 "
     "} print as $show { render $show, @a } } return",
     "[1, 2]\n", None),
    # A return from goes through the functions between.
    ("fn main() { call f() !3 call say(9:i64) !3 return } fn f() { defer { call say(3:i64) !3 } call g() !3 unreachable } fn g() { "
     "local @a: i64[>..] build init @a as $a { defer { call say(2:i64) !3 } call h() !3 } return } fn h() { defer { call say(1:i64) !3 } "
     "return from f }", "1\n2\n3\n9\n", None),
    ("fn main() { local @a: i64[>..] build init @a as $a { %x = call f(3:i64) into $a !3 write $a, %x } " + show("@a") + "return } "
     "fn f(%n: i64) -> i64[>..], i64 { return { build result 0 as $r { write $r, 5:i64 %z = eq %n, 0:i64 if %z { call g() !3 } "
     "%m = sub %n, 1:i64 !3 %y = call f(%m) into $r !3 write $r, %y } produce %n } } "
     "fn g() { return from f { build result 0 as $r { write $r, 0:i64 } produce 7:i64 } }", "[5, 5, 5, 0, 7, 1, 2, 3]\n", None),
    # What is moved into a result is still there.
    ("fn main() { local @a: i64[>..] build init @a as $a { %n = call f() into $a !3 write $a, %n } " + show("@a") + "return } fn f() -> i64[>..], i64 { "
     "local @x: i64[>..] build init @x as $x { write $x, 4:i64 } return { build result 0 as $r { move $r, @x } push @x, 5:i64 %n = len @x produce %n } }",
     "[4, 2]\n", None),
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
    # How long a T[n] is, its type says: after the last iteration, there need not be any more.
    ("local @a: i64[2][>..] build init @a as $a { local @o: i64[2] build init @o as $o { write $o, 1:i64 write $o, 2:i64 } %o = load @o write $a, %o } "
     "%n = len @a for %x, %i in @a[0:i64 < %n] { call say(%x) !3 %l = eq %i, 1:i64 if %l { truncate @a, 0:i64 } } return", "1\n2\n", None),
    ("local @a: i64[2][>..] build init @a as $a { local @o: i64[2] build init @o as $o { write $o, 1:i64 write $o, 2:i64 } %o = load @o write $a, %o } "
     "%n = len @a for ref %x, %i in @a[0:i64 < %n] { %v = load %x.* call say(%v) !3 %l = eq %i, 1:i64 if %l { truncate @a, 0:i64 } } return", "1\n2\n", None),
    # Also of a slice that is in storage.
    (A + "%s = slice @a, 0:i64, 3:i64, 3:i64 local @s: i64[:] store @s, %s for %x, %i in @s { call say(%x) !3 %l = eq %i, 2:i64 if %l { pop @a } } "
     "return", "1\n2\n3\n", None),
    # Handed over.
    ("fn main() { " + A + "call f() with @a !3 return } fn f() with own @x: i64[>..] { push @x, 4:i64 " + show("@x") + "return }",
     "[1, 2, 3, 4]\n", None),
    ("fn main() { local @x: i64 call f() with @x !3 " + show("@x") + "return } fn f() with @y: i64 { store @y, 4:i64 return }", "4\n", None),
]

XY = "local @x: i64 store @x, 1:i64 local @y: i64 store @y, 2:i64 %x = ref @x %y = ref @y "
REFS = "local @h: i64&[>..] build init @h as $h { "    # And what is in it.

# Claims about where a reference or slice leads that are right.
CLAIMS = [
    # A `let` has another value in each iteration, and one that is given through a reference.
    "count %i = 0:i64, 2:i64 { local once @x: i64 store @x, %i %r = ref @x store %r.*, 5:i64 } return",
    # Several roots, a bound, text, and storage of which only a part is meant.
    AB + "local @r: i64& in @a | in @b %x = ref @a[0:i64 < 1:i64] store @r, %x %y = ref @b[0:i64 < 1:i64] store @r, %y return",
    AB + "local @r: i64& outlives @b %x = ref @a[0:i64 < 1:i64] store @r, %x return",
    AB + "local @s: i64[:] in @b %x = slice @b, 0:i64, 1:i64, 1:i64 store @s, %x local @r: i64& in @b %y = ref %x[0:i64 < 1:i64] store @r, %y return",
    'local @s: u8[:] static | in @b %s = text "ab" store @s, %s local @b: u8[1] build init @b as $b { write $b, 7:u8 } '
    "%t = slice @b, 0:i64, 1:i64, 1:i64 store @s, %t return",
    # What has ended may not be read, but a claim about it can still be right.
    "local @r: i64& in @x local @x: i64 store @x, 1:i64 %x = ref @x store @r, %x return",
    # Something that lasts longer than what it is said to outlive, and as long.
    "local @x: i64 store @x, 1:i64 local @y: i64 store @y, 1:i64 local @r: i64& outlives @y %x = ref @x store @r, %x %y = ref @y store @r, %y "
    "scope { local @z: i64 local @q: i64& outlives @z store @q, %x } return",
    # What has no elements leads nowhere, and an array that is not stored yet neither.
    "local @r: i64&[>..] nowhere build init @r as $r { } local @q: i64&[2] nowhere return",
    # Classes: the same storage, or not, and a bound for what holds references.
    "fn main() { " + AB + "%a = ref @a %b = ref @b call f(%a, %a, %b) !3 return } "
    "fn f(%p: i64[>..]& in #1 distinct, %q: i64[>..]& in #1 distinct, %r: i64[>..]& in #2 distinct) { return }",
    "fn main() { " + AB + "%a = ref @a call f(%a, %a) !3 return } "
    "fn f(%p: i64[>..]& in #1 exact, %q: i64[>..]& in #2 distinct) { return }",
    "fn main() { local @x: i64 store @x, 1:i64 scope { local @y: i64 store @y, 2:i64 local @h: i64&[2] in @x | in @y "
    "build init @h as $h { %x = ref @x write $h, %x %y = ref @y write $h, %y } %h = load @h call f(%h) !3 } return } "
    "fn f(%h: i64&[2] outlives #1) { local @h: i64&[2] outlives #1 store @h, %h %r = load @h[1:i64 < 2:i64] local @r: i64& outlives #1 store @r, %r return }",
    'fn main() { %a = text "a" %b = text "b" call f(%a, %b) !3 return } fn f(%p: u8[:] in #1, %q: u8[:] in #1) { return }',
    # The other function's storage can be that of any of its calls.
    "fn main() { local @o: i64 store @o, 0:i64 %o = ref @o call f(%o, true) !3 return } fn f(%p: i64& in #1, %more: bool) { local @x: i64 store @x, 1:i64 "
    "if %more { %x = ref @x call f(%x, false) !4 } else { call g(%p) !5 } return } fn g(%p: i64& in @x of f) { return }",
    # What an array was given, and what comes to be in it.
    "fn main() { local @x: i64 store @x, 1:i64 local @y: i64 store @y, 2:i64 %x = ref @x %y = ref @y local @a: i64&[>..] build init @a as $a { write $a, %x } "
    "local @b: i64&[>..] build init @b as $b { write $b, %y } call f() with @a, @b !3 return } "
    "fn f() with own @a: i64&[>..] in #1 | in #2 given in #1, own @b: i64&[>..] in #1 | in #2 given in #2 { "
    "%a = load @a[0:i64 < 1:i64] local @r: i64& in #1 store @r, %a %b = load @b[0:i64 < 1:i64] push @a, %b push @b, %a return }",
    # Text outlives also what is not there, since the array was empty.
    'fn main() { local @a: u8[:][>..] build init @a as $a { } call f() with @a !3 return } '
    'fn f() with own @a: u8[:][>..] outlives #1 given outlives #1 { %t = text "ab" push @a, %t return }',
    # Storage that is not there now, has ended before what is there ends.
    "local @r: i64& outlives @x scope { local @x: i64 store @x, 1:i64 } local @z: i64 scope { local @y: i64 store @y, 2:i64 %y = ref @y store @r, %y } return",
    # Each result has its own.
    "fn main() { " + XY + "%a, %b = call f(%x, %y) !3 return } fn f(%p: i64& in #1, %q: i64& in #2) -> i64& in #1, i64& in #2 { return %p, %q }",
    # A result has only to do with what it consists of, and not with what is there before it.
    "fn main() { " + XY + REFS + "write $h, %x call f(%y) into $h !3 } return } fn f(%p: i64& in #1) -> i64&[>..] in #1 { return { build result 0 as $r { write $r, %p } } }",
    # Also if it was one of the function's own.
    "fn main() { " + XY + REFS + "write $h, %x call f(%y) into $h !3 } return } fn f(%p: i64& in #1) -> i64&[>..] in #1 { local @a: i64&[>..] in #1 build init @a as $a { write $a, %p } push @a, %p return { build result 0 as $r { move $r, @a } } }",
    # Also in MIR, where it is one already, and not the first.
    "fn main() { " + XY + REFS + "local @i: i64[>..] build init @i as $i { call f(%y) into $i, $h !3 } } %r = load @h[0:i64 < 1:i64] %v = load %r.* return } "
    "mir fn f(%p: i64&) -> i64[>..], i64&[>..] { local @a: i64&[>..] take result 1, @a build init @a as $a { write $a, %p } return { build result 0 as $r { } keep result 1, @a } }",
    # A class has to do with what says what it is, and not with others that may lead there.
    "fn main() { " + XY + REFS + "write $h, %x } call f(%y) with @h !3 return } "
    "fn f(%q: i64& in #2) with own @h: i64&[>..] outlives #1 | in #2 given outlives #1 { push @h, %q return }",
    'fn main() { local @b: u8[1] build init @b as $b { write $b, 7:u8 } %t = text "ab" %s = slice @b, 0:i64, 1:i64, 1:i64 call f(%t, %s) !3 return } '
    "fn f(%a: u8[:] in #1 | static, %b: u8[:] in #1) { return }",
    # What is handed over has the roots, the classes and the end that it has in the function.
    "fn main() { " + XY + REFS + "} call f(%x) with @h !3 return } fn f(%p: i64& in #1) with own @h: i64&[>..] in #1 { push @h, %p return }",
    "fn main() { local @h: i64[>..] build init @h as $h { } call f() with @h !3 return } "
    "fn f() with own @h: i64[>..] { local @y: i64 store @y, 1:i64 local @r: i64& outlives @h %y = ref @y store @r, %y return }",
    # An array without contents leads nowhere, also in a call.
    "fn main() { local @x: i64 local @h: i64&[2] call f() with @h, @x !3 return } fn f() with @h: i64&[2] in @x, @x: i64 { return }",
    # A function's storage, for one that called it.
    "fn main() { local @r: i64& in @x of f call f() with @r !3 return } fn f() with @r: i64& { local @x: i64 store @x, 1:i64 %x = ref @x store @r, %x return }",
    # A number is only that.
    "fn main() { " + AB + "%a = ref @a call f(%a) !3 return } fn f(%p: i64[>..]& in #2147483647 distinct) { return }",
    # A call within the function, with other storage in the same class.
    "fn main() { " + AB + "%a = ref @a[0:i64 < 1:i64] %b = ref @b[0:i64 < 1:i64] %c = call f(%a, %b, true) !3 return } "
    "fn f(%p: i64& in #1, %q: i64& in #2, %more: bool) -> i64& in #1 { local @p: i64& in #1 store @p, %p "
    "if %more { %r = call f(%q, %p, false) !4 local @r: i64& in #2 store @r, %r } return %p }",
    # Storage of another function, which may be active more than once.
    "fn main() { local @x: i64 store @x, 1:i64 call f() with @x !3 return } "
    "fn f() with @x: i64 { local @r: i64& in @x %x = ref @x store @r, %x %y = call g() with @x !4 return } "
    "fn g() with @x: i64 -> i64& in @x of main | in #1 of h { %x = ref @x return %x } fn h(%p: i64& in #1) { return }",
]

# The same, wrong: what fails, and why.
FALSE = [
    (AB + "local @r: i64& in @b %x = ref @a[0:i64 < 1:i64] store @r, %x return", "store @r, %x", "what goes into @r leads into @a, which its roots do not say"),
    (AB + "local @s: i64[:] static %x = slice @a, 0:i64, 1:i64, 1:i64 store @s, %x return", "store @s, %x",
     "what goes into @s leads into @a, which its roots do not say"),
    ('local @b: u8[1] local @s: u8[:] in @b %s = text "ab" store @s, %s return', "store @s, %s", "what goes into @s leads into text, which its roots do not say"),
    ("local @x: i64 store @x, 1:i64 local @r: i64& outlives @x scope { local @y: i64 store @y, 1:i64 %y = ref @y store @r, %y } return", "store @r, %y",
     "what goes into @r leads into @y, which its roots do not say"),
    # In a part of storage, in an array when it is built or pushed to, and through a reference.
    (AB + "local @r: i64&[1] in @b %x = ref @a[0:i64 < 1:i64] store @r[0:i64 < 1:i64], %x return", "store @r[0:i64 < 1:i64], %x",
     "what goes into @r leads into @a, which its roots do not say"),
    (AB + "local @r: i64&[>..] in @b build init @r as $r { %x = ref @a[0:i64 < 1:i64] write $r, %x } return", "build init @r as $r",
     "what goes into @r leads into @a, which its roots do not say"),
    (AB + "local @r: i64&[>..] nowhere build init @r as $r { } %x = ref @a[0:i64 < 1:i64] push @r, %x return", "push @r, %x",
     "what goes into @r leads into @a, which its roots do not say"),
    (AB + "local @s: i64[:] in @b %s = slice @b, 0:i64, 1:i64, 1:i64 store @s, %s %r = ref @s %t = slice @a, 0:i64, 1:i64, 1:i64 store %r.*, %t return",
     "store %r.*, %t", "what goes into @s leads into @a, which its roots do not say"),
    # In each element, and also of a fixed-size array that is built.
    (XY + "local @h: i64&[2] in @x build init @h as $h { write $h, %x write $h, %y } return", "build init @h as $h", "what goes into @h leads into @y, which its roots do not say"),
    (XY + "local @h: i64&[>..] in @x build init @h as $h { write $h, %x write $h, %y } return", "build init @h as $h", "what goes into @h leads into @y, which its roots do not say"),
    # Classes.
    ("fn main() { " + AB + "%a = ref @a %b = ref @b call f(%a, %b, %a) !3 return } "
     "fn f(%p: i64[>..]& in #1 distinct, %q: i64[>..]& in #2 distinct, %r: i64[>..]& in #3 distinct) { return }",
     "call f(%a, %b, %a) !3", "%p and %r are not distinct: both lead into @a"),
    ("fn main() { " + AB + "%a = ref @a %b = ref @b call f(%a, %b) !3 return } fn f(%p: i64[>..]& in #1, %q: i64[>..]& in #1) { return }",
     "call f(%a, %b) !3", "class #1 is both @a and @b"),
    ("fn main() { " + AB + "%a = ref @a call f(%a, %a) !3 return } fn f(%p: i64[>..]& in #1 distinct, %q: i64[>..]& in #2 distinct) { return }",
     "call f(%a, %a) !3", "%p and %q are not distinct: both lead into @a"),
    ("fn main() { " + AB + "%a = ref @a[0:i64 < 1:i64] %b = ref @b[0:i64 < 1:i64] call f(%a, %b) !3 return } "
     "fn f(%p: i64& in #1, %q: i64& in #2) { local @r: i64& in #1 store @r, %q return }", "store @r, %q", "what goes into @r leads into @b, which its roots do not say"),
    ("fn main() { " + AB + "%a = ref @a[0:i64 < 1:i64] call f(%a) !3 return } fn f(%p: i64& static) { return }",
     "call f(%a) !3", "%p leads into @a, which its roots do not say"),
    ("fn main() { local @x: i64 store @x, 1:i64 scope { local @y: i64 store @y, 2:i64 %x = ref @x %y = ref @y local @h: i64&[1] build init @h as $h { write $h, %y } "
     "%h = load @h call f(%x, %h) !3 } return } fn f(%p: i64& in #1, %h: i64&[1] outlives #1) { return }",
     "call f(%x, %h) !3", "%h leads into @y, which its roots do not say"),
    # What is handed over has something in it already.
    ("fn main() { " + AB + "local @r: i64&[>..] build init @r as $r { %x = ref @a[0:i64 < 1:i64] write $r, %x } call f() with @r !3 return } "
     "fn f() with @r: i64&[>..] nowhere { return }", "call f() with @r !3", "@r leads into @a, which its roots do not say"),
    ("fn main() { " + AB + "local @r: i64&[>..] build init @r as $r { %x = ref @a[0:i64 < 1:i64] write $r, %x %y = ref @b[0:i64 < 1:i64] write $r, %y } "
     "call f() with @r !3 return } fn f() with own @r: i64&[>..] given in #1 { return }", "call f() with @r !3", "class #1 is both @a and @b"),
    ("fn main() { " + AB + "local @r: i64&[>..] build init @r as $r { %x = ref @a[0:i64 < 1:i64] write $r, %x } "
     "%y = ref @b[0:i64 < 1:i64] call f(%y) with @r !3 return } fn f(%y: i64& in #2) with own @r: i64&[>..] in #2 given in #1 { return }",
     "call f(%y) with @r !3", "@r leads into @a, which its roots do not say"),
    ("fn main() { " + XY + REFS + "} call f(%x, %y) with @h !3 return } fn f(%p: i64& in #1, %q: i64& in #2) with own @h: i64&[>..] in #1 { push @h, %q return }",
     "push @h, %q", "what goes into @h leads into @y, which its roots do not say"),
    # Another storage of the function that is meant.
    ("fn main() { " + XY + "%r = call g() with @y !3 return } fn g() with @y: i64 -> i64& in @x of main { %y = ref @y return %y }", "return %y",
     "result 0 leads into @y, which its roots do not say"),
    # The storage was used again, and is another one now.
    ("scope { local @old: i64 store @old, 1:i64 } local @new: i64 store @new, 2:i64 local @r: i64& in @old %x = ref @new store @r, %x return",
     "store @r, %x", "what goes into @r leads into @new, which its roots do not say"),
    # Results, as a value and as an array that is built, and from another function.
    ("fn main() { " + AB + "%a = ref @a[0:i64 < 1:i64] %b = ref @b[0:i64 < 1:i64] %c = call f(%a, %b) !3 return } "
     "fn f(%p: i64& in #1, %q: i64& in #2) -> i64& in #1 { return %q }", "return %q", "result 0 leads into @b, which its roots do not say"),
    ("fn main() { " + AB + "%a = ref @a[0:i64 < 1:i64] local @r: i64&[>..] build init @r as $r { %n = call f(%a) into $r !3 } return } "
     "fn f(%p: i64& in #1) -> i64, i64&[>..] nowhere { return { build result 1 as $r { write $r, %p } produce 1:i64 } }", "return",
     "result 1 leads into @a, which its roots do not say"),
    ("fn main() { " + AB + "%a = ref @a[0:i64 < 1:i64] %r = call f(%a) with @b !3 return } "
     "fn f(%p: i64& in #1) with @b: i64[>..] -> i64& in #1 { call g() with @b !4 unreachable } "
     "fn g() with @b: i64[>..] { %b = ref @b[0:i64 < 1:i64] return from f, %b }", "return from f, %b", "result 0 leads into @b, which its roots do not say"),
]

# An array that is the result of f, a reference to it in g, and a `return … from` in that.
BRINGS = ("mir fn main() { local @b: i64[>..] take 0, @b build init @b as $b { call f() into $b free 1 !1 } give @b return } "
          "mir fn f() -> i64[>..] { local @a: i64[>..] take result 0, @a build init @a as $a { write $a, 5:i64 } %%r = ref @a call g(%%r) free 0 left !1 { give @a leave } give @a exit 1:i64 } "
          "mir fn g(%%r: i64[>..]&) { return from f { build result 0 as $r { write $r, 7:i64 } %s } left { %s } }")
MISTAKES = [
    # A result is on its way to the stack where an array gets longer, and nothing puts it aside.
    *((BRINGS % (first, left), op, "a result that is on its way waits on this stack") for first, left, op in (
        ("", "push %r.*, 1:i64 leave", "push %r.*, 1:i64"),
        ("", "build append %r.* as $b { write $b, 1:i64 } leave", "write $b, 1:i64"),
        ("", "build assign %r.* as $b { write $b, 1:i64 } leave", "write $b, 1:i64"),
        ("", "call grow(%r) free 0 !1 leave", "push %r.*, 9:i64"))),
    (BRINGS.replace("{ give @a leave }", "{ push @a, 1:i64 give @a leave }") % ("", "leave"), "push @a, 1:i64", "a result that is on its way waits on this stack"),
    # And one is behind it that gets shorter, or longer.
    (BRINGS % ("pop %r.*", "leave"), "pop %r.*", "elements are being built behind @a"),
    (BRINGS % ("push %r.*, 1:i64", "leave"), "push %r.*, 1:i64", "elements are being built behind @a"),
    # Or something is done to the array while a region writes behind it.
    (BRINGS[:BRINGS.index("return from f")] % () + "build append %r.* as $x { return from f { build result 0 as $r { write $r, 7:i64 "
     "build assign %r.* as $b { write $b, 1:i64 } write $r, 8:i64 } } left { drop $x leave } } unreachable }", "build assign %r.* as $b", "something else lies behind @a"),
    (BRINGS[:BRINGS.index("return from f")] % () + "build assign %r.* as $x { write $x, 1:i64 return from f { build result 0 as $r { write $r, 7:i64 "
     "write $x, 2:i64 write $r, 8:i64 } } left { drop $x leave } } unreachable }", "write $x, 2:i64", "its stack does not end any more where this region has written last"),
    (BRINGS.replace("write $r, 7:i64", "%%v = pop %%r.*") % ("", "leave"), "build result 0 as $r", "its stack does not end any more where this region has written last"),
    # The interpreter may use what the ended storage was in again, here for @n.
    ("fn main() { " + ONE + "%s = slice @x, 0:i64, 1:i64, 1:i64 %r = call last(%s) !3 local @n: i64 store @n, 1:i64 store %r.*, %s return }\n"
     "fn last(%s: i64[:]) -> i64[:]& { local @s: i64[:] store @s, %s %r = ref @s return %r }", "store %r.*, %s", "the storage that it refers to has ended"),
    # And here for one whose roots do not have what is stored.
    ("fn main() { " + ONE + "local @w: i64[1] build init @w as $w { write $w, 1:i64 } %s = slice @x, 0:i64, 1:i64, 1:i64 "
     "%r = call last(%s) !3 local @y: i64[:] in @w store %r.*, %s return }\n"
     "fn last(%s: i64[:]) -> i64[:]& { local @z: i64[:] store @z, %s %z = ref @z return %z }", "store %r.*, %s", "the storage that it refers to has ended"),
    ("local once @x: i64 store @x, 1:i64 store @x, 1:i64 return", "store @x, 1:i64", "@x has a value already"),
    ("fn main() { local once @x: i64 call set() with @x !1 call set() with @x !1 return } fn set() with once @y: i64 { store @y, 2:i64 return }",
     "store @y, 2:i64", "@x has a value already"),
    (A + "%v = load @a[3:i64 < 3:i64] return", "%v = load @a[3:i64 < 3:i64]", "it claims that 3 is an index below 3"),
    # A load that was moved in front of the check that its claim rests on. The element is there, but the program ends with the check.
    (A + "%n = add 1:i64, 1:i64 !3 %v = load @a[%n < 2:i64] check.bounds %n, 2:i64 !3 return", "%v = load @a[%n < 2:i64]", "it claims that 2 is an index below 2"),
    (A + "%v = load @a[-1:i64 < 3:i64] return", "%v = load @a[-1:i64 < 3:i64]", "it claims that -1 is an index below 3"),
    (A + "%v = load @a[3:i64 < 4:i64] return", "%v = load @a[3:i64 < 4:i64]", "there is no element 3: the length is 3"),
    (A + "%s = slice @a, 0:i64, 1:i64, 3:i64 %v = load %s[1:i64 < 3:i64] return", "%v = load %s[1:i64 < 3:i64]",
     "there is no element 1: the length is 1"),
    (A + "%s = slice @a, 2:i64, 1:i64, 3:i64 return", "%s = slice @a, 2:i64, 1:i64, 3:i64", "it claims that 2 to 1 are bounds up to 3"),
    (A + "%s = slice @a, 0:i64, 4:i64, 4:i64 return", "%s = slice @a, 0:i64, 4:i64, 4:i64", "there are no elements up to 4: the length is 3"),
    ('%s = text "ab" store %s[0:i64 < 2:i64], 1:u8 return', "store %s[0:i64 < 2:i64], 1:u8", "text is never changed"),
    ('%s = text "ab" %r = ref %s[1:i64 < 2:i64] store %r.*, 1:u8 return', "store %r.*, 1:u8", "text is never changed"),
    ("%v = div 1:i64, 0:i64 !3 return", "%v = div 1:i64, 0:i64 !3", "it divides by 0"),
    ("check.bounds 0:i64, -1:i64 !3 return", "check.bounds 0:i64, -1:i64 !3", "it claims that -1 is a length"),
    ("check.slice 0:i64, 0:i64, -1:i64 !3 return", "check.slice 0:i64, 0:i64, -1:i64 !3", "it claims that -1 is a length"),
    ("check.pop_n 0:i64, -1:i64 !3 return", "check.pop_n 0:i64, -1:i64 !3", "it claims that -1 is a length"),
    ("check.pop -1:i64 !3 return", "check.pop -1:i64 !3", "it claims that -1 is a length"),
    ("check.shrink -2:i64, -1:i64 !3 return", "check.shrink -2:i64, -1:i64 !3", "it claims that -1 is a length"),
    # A reference to a part of an array that is being built.
    ("local @a: i64[2] store @a[0:i64 < 2:i64], 5:i64 %r = ref @a[0:i64 < 2:i64] build init @a as $a { write $a, 1:i64 %v = load %r.* write $a, 2:i64 } return",
     "%v = load %r.*", "@a is being built"),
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
    ("fn main() { local @x: i64[0] call f() with @x !3 return } fn f() with @y: i64[0] { for %x in @y { } return }", "for %x in @y", "@x has no contents yet"),
    # Before the last iteration, the way to a T[n] is still taken.
    ("local @a: i64[2][>..] build init @a as $a { local @o: i64[2] build init @o as $o { write $o, 1:i64 write $o, 2:i64 } %o = load @o write $a, %o } "
     "%n = len @a for %x in @a[0:i64 < %n] { truncate @a, 0:i64 } return", "for %x in @a[0:i64 < %n]", "there is no element 0: the length is 0"),
    ("fn main() { local @x: i64 call f() with @x !3 return } fn f() with @y: i64 { %v = load @y return }", "%v = load @y", "@x has no contents yet"),
    (ONE + "build init @x as $x { write $x, 1:i64 } return", "build init @x as $x", "@x has contents already"),
    (ONE + "block :l { build init @x as $x { break :l } } return", "build init @x as $x", "@x has contents already"),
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
    ("fn main() { " + A + "local @s: i64[>..]&[1] %q = call f() with @a, @s !3 %s = load @s[0:i64 < 1:i64] %n = len %s.* return } "
     "fn f() with own @x: i64[>..], @s: i64[>..]&[1] -> i64 { call g() with @x, @s !3 unreachable } "
     "fn g() with own @x: i64[>..], @s: i64[>..]&[1] { %q = ref @x store @s[0:i64 < 1:i64], %q return from f, 1:i64 }",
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
    (A + "%q = ref @a build append @a as $b { build append %q.* as $c { call list(1:i64) into $b !3 } } return", "call list(1:i64) into $b !3",
     "a region further in builds in @a"),
    (A + "%q = ref @a build assign @a as $b { %n = len %q.* } return", "%n = len %q.*", "@a is being assigned to"),
    (A + "%q = ref @a build assign @a as $b { call f(%q) !3 } return } fn f(%r: i64[>..]&) { print as $t { render $t, %r } return", "render $t, %r",
     "@a is being assigned to"),
    (A + "%q = ref @a build assign @a as $b { build assign %q.* as $c { } } return", "build assign @a as $b", "a region further in has assigned to @a"),
    (A + "%q = ref @a build append @a as $b { build assign %q.* as $c { write $b, 1:i64 } } return", "write $b, 1:i64", "a region further in builds in @a"),
    # Control.
    (A + "call look() with @a !3 unreachable", "unreachable", "it is reached"),
    # What refers to an array that has given back its place on a data stack.
    (f"mir fn main() {{ {PLACED} %r = ref @a[0:i64 < 2:i64] give @a %v = load %r.* return }}", "%v = load %r.*", "the storage that it refers to has ended"),
    (f"mir fn main() {{ {PLACED} %r = ref @a give @a %n = len %r.* return }}", "%n = len %r.*", "the storage that it refers to has ended"),
    # Also if it is a result now, which is the caller's.
    ("fn main() { local @c: i64[>..] build init @c as $c { %n = call named() into $c !3 } return } "
     f"mir fn named() -> i64[>..], i64 {{ {PLACED.replace('take 0', 'take result 0')} %r = ref @a return {{ keep result 0, @a %n = len %r.* produce %n }} }}",
     "%n = len %r.*", "the storage that it refers to has ended"),
    (f"mir fn main() {{ {PLACED} %n = len @a %s = slice @a, 0:i64, %n, %n give @a for %x in %s !1 {{ }} return }}", "for %x in %s !1",
     "the storage that it refers to has ended"),
    ("mir fn main() { local @a: i64[600] take 0, @a store @a[0:i64 < 600:i64], 5:i64 %r = ref @a[0:i64 < 600:i64] give @a %v = load %r.* return }", "%v = load %r.*",
     "the storage that it refers to has ended"),
    # It has nothing in it when it gets a place again.
    ("mir fn main() { local @a: i64[600] count %i = 0:i64, 2:i64 { take 0, @a %n = eq %i, 1:i64 if %n { %v = load @a[7:i64 < 600:i64] } "
     "store @a[7:i64 < 600:i64], 5:i64 give @a } return }", "%v = load @a[7:i64 < 600:i64]", "this part of @a was never stored"),
]

# Ends that are none of the program's: exit code and what is said.
ENDS = [
    ("fn main() { if true { call f() !3 } return } declare fn f()", 3, "stopped: it calls f, which has no body here"),
    ("declare fn main()", 3, "stopped: main has no body here"),
    ("fn f() { return }", 2, "mistake: there is no main"),
    ("fn main() { %a = add 1:i8, 1:i8 return }", 2, "mistake: in main: %a = add 1:i8, 1:i8: it needs a position"),
    ("local @a: i64[16777216] return", 3, "stopped: @a is too large"),
    ("mir fn main() { local @a: i64[>..] take 1000000000, @a build init @a as $a { write $a, 1:i64 } give @a return }", 3, "stopped: too many data stacks"),
    ("if false { local @a: i64[8388608]&[1] %r = load @a[0:i64 < 1:i64] %x = load %r.* %y = load %r.* } return", 3,
     "stopped: the values of main are too large"),
    (A + "loop { build append @a as $b { copy $b, @a } } unreachable", 3, "stopped: an array is too large"),
    (A + "local @x: i64 store @x, 0:i64 print as $t { loop { render $t, @a } } return", 3, "stopped: a line of text is too long"),
]
