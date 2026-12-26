"""What the verifier says about programs that can be read and break one rule
each. An entry is the body of f, or whole functions, then the operation where
the mistake is found, and the message. Those in RIGHT come close to breaking a
rule, and do not."""

# Functions that the programs call.
OTHERS = """
fn one() -> i64 { return 1:i64 }
fn two() -> i64, bool { return 1:i64, true }
fn list() -> i64[>..] { return { build result 0 as $r { } } }
fn both() -> i64[>..], i64 { return { build result 0 as $r { } produce 1:i64 } }
fn takes(%x: i64) { return }
fn never() { exit 1:i64 }
fn hold() with @x: i64 { return }
fn hold2() with @x: i64[2] { return }
fn look() with @xs: i64[>..] { return }
fn keep() with own @xs: i64[>..] { return }
"""

TYPES = [
    # Functions without a body, which say what it would show.
    ("declare fn f() return from { f }", "", "it may return from what is no other function"),
    ("declare fn f() return from { one, one }", "", "it says twice where it may return from"),
    ("declare fn f() return from { ?, ? }", "", "it says twice where it may return from"),
    ("declare fn main() return from { ? }", "", "it may return from a function that is not here, which is not running"),
    ("declare fn main() return from { one }", "", "it may return from one, which is not running"),
    # `move` is for storage as a whole, where it is all of a result.
    ("fn f() -> i64[>..] { local @a: i64[>..] build init @a as $a { } return { build result 0 as $r { write $r, 1:i64 move $r, @a } } }", "move $r, @a",
     "$r is no result of a return that has only this"),
    ("local @a: i64[>..] build init @a as $a { } local @b: i64[>..] build init @b as $b { move $b, @a } return", "move $b, @a",
     "$b is no result of a return that has only this"),
    ("fn f() -> i64[>..] { local @a: i64[>..] build init @a as $a { } return { build result 0 as $r { scope { move $r, @a } } } }", "move $r, @a",
     "$r is no result of a return that has only this"),
    ("fn f() -> i64[>..] { local @a: i64[>..] build init @a as $a { } return { build result 0 as $r { return from g { build result 0 as $s { move $r, @a } } } } } "
     "fn g() -> i64[>..] { return { build result 0 as $r { } } }", "move $r, @a", "$r is no result of a return that has only this"),
    ("fn f(%a: i64[>..]&) -> i64[>..] { return { build result 0 as $r { move $r, %a.* } } }", "move $r, %a.*", "it moves what is not storage by itself"),
    ("fn f(%a: i64[2]) -> i64[>..] { local @a: i64[2] store @a, %a return { build result 0 as $r { move $r, @a } } }", "move $r, @a",
     "an i64[2] is a value, which is not moved"),
    ("fn f() with own @a: u8[>..] -> i64[>..] { return { build result 0 as $r { move $r, @a } } }", "move $r, @a", "its elements are u8, not i64"),
    # The program begins at a main that is only that.
    ("fn main(%a: i64) { return }", "", "main takes nothing and gives nothing"),
    ("fn main() -> i64 { return 1:i64 }", "", "main takes nothing and gives nothing"),
    ("fn main() with @a: i64 { return }", "", "main takes nothing and gives nothing"),
    # What can abort in some build needs a position.
    *((f"%a = {op} return", f"%a = {op}", "it needs a position") for op in (
        "add 1:i8, 1:i8", "sub 1:i8, 1:i8", "mul 1:i8, 1:i8", "div 1:i8, 1:i8", "neg 1:i8", "conv i8, 1:i64", "conv u8, 1:i8", "conv i8, 1:u8")),
    *((f"check.{op} return", f"check.{op}", "it needs a position") for op in (
        "bounds 1:i64, 1:i64", "slice 1:i64, 1:i64, 1:i64", "divisor 1:i64", "pop 1:i64", "pop_n 1:i64, 1:i64", "resize 1:i64",
        "shrink 1:i64, 1:i64", "assert true")),
    ('abort "x"', 'abort "x"', "it needs a position"),
    ("fn main() { call none() return } fn none() { return }", "call none()", "it needs a position"),
    # Roots: of what leads somewhere, into what it can lead to, each once.
    ("local @x: i64 local @y: i64 in @x return", "", "@y has roots, but leads nowhere"),
    ("local @x: i32 local @r: i64& in @x return", "", "@r cannot lead into @x, which is an i32"),
    ("local @x: i64[2] local @r: i64[2][:] in @x return", "", "@r cannot lead into @x, which is an i64[2]"),
    ("local @x: i64 local @r: i64[:] in @x return", "", "@r cannot lead into @x, which is an i64"),
    ("local @x: i64 local @r: i64& in @x | outlives @x return", "", "@r has a root twice"),
    ("local @r: i64& static | static return", "", "@r has a root twice"),
    ("local @r: i64& in #1 return", "", "@r has a root in class #1, which no parameter of f names"),
    ("fn f(%a: i64& in #2) { local @r: i64& in #1 return }", "", "@r has a root in class #1, which no parameter of f names"),
    ("fn f() { local @r: i64& in @z of h return } fn h() { local @z: i32 return }", "", "@r cannot lead into @z, which is an i32"),
    ("fn f() with @r: i64& in @x { local @x: i64 return }", "", "@r has a root in @x, which is there only while f runs"),
    ("fn f() with @r: i64& in #1 { return }", "", "@r has a root in class #1, which no parameter of f names"),
    ("fn f(%p: i64& in #1 of g) { local @r: i64& in #1 return } fn g(%q: i64& in #1) { return }", "", "@r has a root in class #1, which no parameter of f names"),
    ("fn f(%p: i64& in #1 of g exact) { return } fn g(%q: i64& in #1) { return }", "", "%p is exact or distinct, but does not lead into a class"),
    ("fn f() with own @a: i64&[>..] in #1 { return }", "", "@a has a root in class #1, which no parameter of f names"),
    ("fn f(%a: i64& in #1 | static) { return }", "", "%a has a root in class #1, which no parameter of f names"),
    ("fn f() with own @a: i64&[>..] given in @x { local @x: i64 return }", "", "@a has a root in @x, which is there only while f runs"),
    ("fn f(%a: i64& in #1) { local @r: i64& in #1 of one return }", "", "@r has a root in class #1, which no parameter of one names"),
    ("fn f() { local @x: i64 local @r: i64& in @x of f return }", "", "@r has a root in this function, named as another"),
    ("fn f() -> i64& in @x { local @x: i64 loop { } unreachable }", "", "result 0 has a root in @x, which is there only while f runs"),
    ("fn f(%a: i64& in @x) { local @x: i64 return }", "", "%a has a root in @x, which is there only while f runs"),
    ("fn f() with own @xs: i64[>..] -> i64& in @xs { loop { } unreachable }", "", "result 0 has a root in @xs, which is there only while f runs"),
    ("fn f(%a: i64& in #1 | static exact, %b: i64& in #1) { return }", "", "%a is exact or distinct, but does not lead into a class"),
    ("fn f(%a: i64& exact) { return }", "", "%a is exact or distinct, but does not lead into a class"),
    ("fn f(%a: i64& outlives #1 distinct) { return }", "", "%a is exact or distinct, but does not lead into a class"),
    ("fn f(%a: i64&[2] in #1 exact) { return }", "", "%a is exact or distinct, but does not lead into a class"),
    # Places.
    ("local @r: i64& %v = load @r.* return", "%v = load @r.*", "finding the place reads an i64&: load it first"),
    ("local @s: i64[:] %v = load @s[0:i64 < 1:i64] return", "%v = load @s[0:i64 < 1:i64]",
     "finding the place reads an i64[:]: load it first"),
    ("local @s: i64&[2] %v = load @s[0:i64 < 2:i64].* return", "%v = load @s[0:i64 < 2:i64].*",
     "finding the place reads an i64&: load it first"),
    ("fn f(%a: i64[2]) { store %a[0:i64 < 2:i64], 1:i64 return }", "store %a[0:i64 < 2:i64], 1:i64", "a place in an i64[2], which is a value"),
    ("fn f(%a: i64[2]) { for %x in %a { } return }", "for %x in %a", "an i64[2] that is a value, and no place"),
    ("local @a: i64[2] %v = load @a[0:i32 < 2:i64] return", "%v = load @a[0:i32 < 2:i64]", "an index is an i32, not an i64"),
    ("local @a: i64[>..] %v = load @a[0:i64 < 2:u64] return", "%v = load @a[0:i64 < 2:u64]",
     "an index's limit is a u64, not an i64"),
    ("local @a: i64[2] %v = load @a[0:i64 < 3:i64] return", "%v = load @a[0:i64 < 3:i64]",
     "the limit of an index in an i64[2] is not 2"),
    ("local @r: i64[>..]&[>..]& for %x in @r.*[0:i64 < 1:i64].* { } return", "for %x in @r.*[0:i64 < 1:i64].*",
     "an index into an i64[>..]&[>..] that the path finds by reading"),
    ("local @s: i64[:][:] for %x in @s[0:i64 < 1:i64] { } return", "for %x in @s[0:i64 < 1:i64]",
     "an index into an i64[:][:] that the path finds by reading"),
    # Storage and memory.
    ("local @a: i64[>..] store @a, 1:i64 return", "store @a, 1:i64", "an i64[>..] is not stored, but built"),
    ("local @a: i64 store @a, true return", "store @a, true", "what is stored is a bool, not an i64"),
    ("local @s: i64[:] %n = len @s return", "%n = len @s", "an i64[:] in storage: load it first"),
    ("local @a: i64[2] %s = slice @a, 0:i64, true, 2:i64 return", "%s = slice @a, 0:i64, true, 2:i64",
     "a bound is a bool, not an i64"),
    ("local @a: i64[2] %s = slice @a, 0:i64, 1:i64, 3:i64 return", "%s = slice @a, 0:i64, 1:i64, 3:i64",
     "the limit of a slice in an i64[2] is not 2"),
    # Integers and booleans.
    ("%a = add true, true return", "%a = add true, true", "it works on integers, not on a bool"),
    ("%a = add 1:i64, 1:i32 !1 return", "%a = add 1:i64, 1:i32 !1", "the second operand is an i32, not an i64"),
    ("%a = add 1:i64, 1:i64 return", "%a = add 1:i64, 1:i64", "it needs a position"),
    ("%a = neg 1:u8 return", "%a = neg 1:u8", "there is no negative u8"),
    ("%a = shl 1:i64, true return", "%a = shl 1:i64, true", "it shifts by an integer, not by a bool"),
    ("%a = inv false return", "%a = inv false", "it works on integers, not on a bool"),
    ("%a = not 1:i64 return", "%a = not 1:i64", "the operand is an i64, not a bool"),
    ("%a = eq true, 1:i64 return", "%a = eq true, 1:i64", "the second operand is an i64, not a bool"),
    ("local @x: i64[2] build init @x as $x { write $x, 1:i64 write $x, 2:i64 } %x = load @x %a = eq %x, %x return",
     "%a = eq %x, %x", "it does not compare the elements of an i64[2]"),
    ("%a = lt true, false return", "%a = lt true, false", "it works on integers, not on a bool"),
    ("%a = conv i64, true return", "%a = conv i64, true", "it works on integers, not on a bool"),
    ("%a = wrap bool, 1:i64 return", "%a = wrap bool, 1:i64", "it gives integers, not a bool"),
    ("%a = conv u64, 1:i64 return", "%a = conv u64, 1:i64", "it needs a position"),
    ("%a = conv i64, 1:u64 return", "%a = conv i64, 1:u64", "it needs a position"),
    # Checks.
    ("check.bounds 1:i64, 1:u64 !1 return", "check.bounds 1:i64, 1:u64 !1", "an operand is a u64, not an i64"),
    ("check.bounds 1:i64, 1:i64 return", "check.bounds 1:i64, 1:i64", "it needs a position"),
    ("check.divisor true !1 return", "check.divisor true !1", "it works on integers, not on a bool"),
    ("check.assert 1:i64 !1 return", "check.assert 1:i64 !1", "the operand is an i64, not a bool"),
    # Arrays that grow.
    ("local @a: i64[2] push @a, 1:i64 return", "push @a, 1:i64", "an i64[2] does not grow"),
    ("local @a: i64[>..] push @a, true return", "push @a, true", "the element is a bool, not an i64"),
    ("local @a: i64[>..] build init @a as $a { write $a, true } return", "write $a, true", "the element is a bool, not an i64"),
    ("local @a: i64[2] pop @a return", "pop @a", "an i64[2] does not grow"),
    ("local @a: i64[>..] truncate @a, 1:i32 return", "truncate @a, 1:i32", "the length is an i32, not an i64"),
    # Building.
    ("local @a: i64[2] build assign @a as $a { } return", "build assign @a as $a", "an i64[2] does not grow"),
    ("local @a: u8[>..] local @b: i64[>..] build init @b as $b { copy $b, @a } return", "copy $b, @a",
     "its elements are u8, not i64"),
    ("local @a: i64[>..] build init @a as $a { render $a, true } return", "render $a, true", "$a takes elements, not text"),
    ("print as $t { write $t, 1:i64 } return", "write $t, 1:i64", "$t takes text, not elements"),
    # Calls.
    ("%x = call one() return", "%x = call one()", "it needs a position"),
    ("call takes() !1 return", "call takes() !1", "takes takes 1 values, not 0"),
    ("call takes(true) !1 return", "call takes(true) !1", "an argument is a bool, not an i64"),
    ("call hold() !1 return", "call hold() !1", "hold is handed 1 storage, not 0"),
    ("local @b: bool call hold() with @b !1 return", "call hold() with @b !1", "@b is a bool, not an i64"),
    ("call list() !1 return", "call list() !1", "list builds 1 results, not 0"),
    ("local @a: bool[>..] build init @a as $a { call list() into $a !1 } return", "call list() into $a !1",
     "list builds i64 elements, not bool"),
    ("print as $t { call list() into $t !1 } return", "call list() into $t !1", "$t takes text, not elements"),
    ("fn f() with @xs: i64[>..] { call keep() with @xs !1 return }", "call keep() with @xs !1",
     "@xs belongs to another function, and cannot be handed over"),
    ("fn f() { return } fn g() with own @x: i64 { return }", "", "it is handed @x as its own, which is an i64 and no T[>..]"),
    # A `let` without a value is one in every function that has it.
    ("fn f() { local once @a: i64 call hold() with @a !1 return }", "call hold() with @a !1", "@a is given a value only once, but hold says otherwise"),
    ("fn f() { local @a: i64 call g() with @a !1 return } fn g() with once @x: i64 { return }", "call g() with @a !1",
     "@a is not given a value only once, but g says otherwise"),
    ("local once @xs: i64[>..] return", "", "@xs is a T[>..], which is no let without a value"),
    ("fn f() { local @a: i64[>..] build init @a as $a { call g() into $a, $a !1 } return } "
     "fn g() -> i64[>..], i64[>..] { unreachable }", "call g() into $a, $a !1", "$a is for two of its results"),
    # Control.
    ("if 1:i64 { } return", "if 1:i64", "the condition is an i64, not a bool"),
    ("%a = if true -> i64 { produce 1:i64 } return", "%a = if true -> i64", "its else block has to end in a produce, or in what else ends a block"),
    ("%a = if true -> i64 { } else { produce 1:i64 } return", "%a = if true -> i64", "its first block has to end in a produce, or in what else ends a block"),
    ("%a = if true -> i64 { produce 1:i64 } else { produce true } return", "produce true", "a value is a bool, not an i64"),
    ("%a = if true -> i64 { produce 1:i64 } else { produce 1:i64, 2:i64 } return", "produce 1:i64, 2:i64",
     "it gives 2 values where 1 are wanted"),
    ("%a = block -> i64 { } return", "%a = block -> i64", "its block has to end in a produce, or in what else ends a block"),
    ("if true { produce 1:i64 } return", "produce 1:i64", "nothing wants its value here"),
    ("%a = block -> i64 { scope { produce 1:i64 } unreachable } return", "produce 1:i64", "nothing wants its value here"),
    ("produce 1:i64", "produce 1:i64", "nothing wants its value here"),
    ("loop :l { } loop { break :l } unreachable", "break :l", ":l is not around it"),
    ("block :l { continue :l } return", "continue :l", ":l is not a loop"),
    ("loop :l { break :l, 1:i64 } return", "break :l, 1:i64", "it gives 1 values where 0 are wanted"),
    ("%a = loop :l -> i64 { break :l } return", "break :l", "it gives 0 values where 1 are wanted"),
    ("%a = loop :l -> i64 { break :l, true } return", "break :l, true", "a value is a bool, not an i64"),
    ("loop :l { defer { break :l } } unreachable", "break :l", "it would leave a defer, or :l is not around it"),
    ("defer { return } return", "return", "it would leave a defer"),
    ("%n = add 1:u8, 1:u8 count %i = 0:i64, %n { } return", "count %i = 0:i64, %n", "the second operand is a u8, not an i64"),
    ("count %i = false, true { } return", "count %i = false, true", "it works on integers, not on a bool"),
    ("exit 1:i32", "exit 1:i32", "the code is an i32, not an i64"),
    ('abort "a"', 'abort "a"', "it needs a position"),
    ("abort 1:i64 !1", "abort 1:i64 !1", "the text is an i64, not a u8[:]"),
    ("%a = add 1:u8, 1:u8", "", "its body has to end in a return, or in what else ends a block"),
    # Returns.
    ("return 1:i64", "return 1:i64", "it gives 1 values where 0 are wanted"),
    ("fn f() -> i64 { return }", "return", "it gives 0 values where 1 are wanted"),
    ("fn f() -> i64 { return true }", "return true", "a value is a bool, not an i64"),
    ("return from two, 1:i64, 1:i64", "return from two, 1:i64, 1:i64", "a value is an i64, not a bool"),
    ("fn f() -> i64[>..] { return }", "return", "f has results to be built"),
    ("fn f() -> i64 { return { produce 1:i64 } }", "return", "it has nothing to build"),
]

FLOW = [
    # An element of an array that grows is not there before the array is.
    ("local @a: i64[>..] %v = load @a[0:i64 < 1:i64] return", "%v = load @a[0:i64 < 1:i64]", "@a has no contents yet"),
    ("local @a: i64[>..] %s = slice @a, 0:i64, 0:i64, 0:i64 return", "%s = slice @a, 0:i64, 0:i64, 0:i64", "@a has no contents yet"),
    # Values.
    ("if true { %a = add 1:u8, 1:u8 } %b = add %a, 1:u8 return", "%b = add %a, 1:u8", "there is no %a here"),
    ("block { %a = add 1:u8, 1:u8 } %b = add %a, 1:u8 return", "%b = add %a, 1:u8", "there is no %a here"),
    ("count %i = 0:u8, 1:u8 { } %b = add %i, 1:u8 return", "%b = add %i, 1:u8", "there is no %i here"),
    ("scope { if true { %a = add 1:u8, 1:u8 } } %b = add %a, 1:u8 return", "%b = add %a, 1:u8", "there is no %a here"),
    ("defer { %a = add 1:u8, 1:u8 } %b = add %a, 1:u8 return", "%b = add %a, 1:u8", "there is no %a here"),
    ("local @a: i64[2] build init @a as $a { %n = len @a write $a, %n write $a, %n } return", "%n = len @a",
     "@a has no contents yet"),
    # Storage.
    ("scope { local @a: i64 store @a, 1:i64 } %v = load @a return", "%v = load @a", "there is no @a here"),
    ("local @a: i64 %v = load @a return", "%v = load @a", "@a has no contents yet"),
    ("local @a: i64[>..] build assign @a as $a { write $a, 1:i64 } return", "build assign @a as $a", "@a has no contents yet"),
    ("local @a: i64[>..] build append @a as $a { write $a, 1:i64 } return", "build append @a as $a", "@a has no contents yet"),
    ("local @a: i64 %v = ref @a return", "%v = ref @a", "@a has no contents yet"),
    ("local @a: i64 if true { store @a, 1:i64 } %v = load @a return", "%v = load @a",
     "@a has contents only on some of the ways here"),
    ("local @a: i64 block :l { if true { break :l } store @a, 1:i64 } %v = load @a return", "%v = load @a",
     "@a has contents only on some of the ways here"),
    ("local @a: i64 count %i = 0:i64, 1:i64 { store @a, 1:i64 } %v = load @a return", "%v = load @a",
     "@a has contents only on some of the ways here"),
    ("local @a: i64 loop :l { if true { break :l } store @a, 1:i64 } %v = load @a return", "%v = load @a",
     "@a has contents only on some of the ways here"),
    ("local @a: i64 loop :l { if true { store @a, 1:i64 continue :l } %v = load @a } unreachable", "%v = load @a",
     "@a has contents only on some of the ways here"),
    ("local @a: i64[2] store @a[0:i64 < 2:i64], 1:i64 %v = load @a return", "%v = load @a", "@a has no contents yet"),
    ("local @a: i64[>..] call keep() with @a !1 return", "call keep() with @a !1", "@a has no contents yet"),
    ("local @a: i64[>..] build init @a as $a { } call keep() with @a !1 %n = len @a return", "%n = len @a", "@a was handed over"),
    ("local @a: i64[>..] build init @a as $a { } call keep() with @a !1 call look() with @a !1 return", "call look() with @a !1",
     "@a was handed over"),
    ("local @a: i64[>..] build init @a as $a { } call keep() with @a !1 build init @a as $b { } return", "build init @a as $b",
     "@a was handed over"),
    ("local @a: i64[2] build init @a as $a { write $a, 1:i64 write $a, 2:i64 } call hold2() with @a !1 build init @a as $b { } return",
     "build init @a as $b", "@a has contents already"),
    ("local @a: i64 if true { call hold() with @a !1 } %v = load @a return", "%v = load @a",
     "@a has contents only on some of the ways here"),
    ("local @a: i64[>..] build init @a as $a { } if true { %i = add 0:i64, 0:i64 !1 } %v = load @a[%i < 1:i64] return",
     "%v = load @a[%i < 1:i64]", "there is no %i here"),
    # A call that may leave runs the defers here.
    ("fn f() { local @x: i64 defer { %v = load @x } call g() !1 store @x, 1:i64 return } fn g() { call h() !1 return } "
     "fn h() { if true { return from f } return }", "%v = load @x", "@x has no contents yet"),
    ("fn f() { defer { call g() !1 } return } fn g() { return from f }", "call g() !1", "a defer calls g, in which there is a return from"),
    ("fn f() { defer { call g() !1 } return } fn g() { call h() !1 return } fn h() { return from f }", "call g() !1",
     "a defer calls g, in which there is a return from"),
    # Also if it ends within the call: another may be under way.
    ("fn f() { defer { call g() !1 } return } fn g() { call h() !1 return } fn h() { call back() !1 return } fn back() { return from h }",
     "call g() !1", "a defer calls g, in which there is a return from"),
    ("fn f() { defer { call g() !1 } return } fn g() { call h() !1 return } fn h() { return from g }",
     "call g() !1", "a defer calls g, in which there is a return from"),
    ("fn f() { defer { call g() !1 } return } declare fn g() return from { }", "call g() !1", "a defer calls g, in which there is a return from"),
    ("fn f() { defer { call g() !1 } return } fn g() { call h() !1 return } declare fn h() return from { }", "call g() !1", "a defer calls g, in which there is a return from"),
    ("fn f() { defer { return from one, 1:i64 } return }", "return from one, 1:i64", "it would leave a defer"),
    ("local @a: i64[>..] build init @a as $a { } if true { %n = len @a } %v = load @a[0:i64 < %n] return", "%v = load @a[0:i64 < %n]",
     "there is no %n here"),
    # A defer that runs at two exits says it once.
    ("local @a: i64 defer { %v = load @a } if true { return } return", "%v = load @a", "@a has no contents yet"),
    ("local @a: i64[>..] build init @a as $a { } count %i = 0:i64, 2:i64 { call keep() with @a !1 } return",
     "call keep() with @a !1", "@a was handed over on some of the ways here"),
    ("fn f() { local @a: i64[>..] build init @a as $a { } call g() with @a, @a !1 return } "
     "fn g() with own @x: i64[>..], @y: i64[>..] { return }",
     "call g() with @a, @a !1", "@a is handed over, and handed to it as well"),
    # Building.
    ("local @a: i64[>..] build init @a as $a { } build init @a as $b { } return", "build init @a as $b", "@a has contents already"),
    ("local @a: i64[>..] build init @a as $a { build init @a as $b { } } return", "build init @a as $a",
     "its end is reached, though a region in it has taken its place"),
    ("local @a: i64[>..] if true { build init @a as $a { } } build init @a as $b { } return", "build init @a as $b",
     "@a has contents already, on some of the ways here"),
    ("local @a: i64[>..] count %i = 0:i64, 2:i64 { build init @a as $a { } } return", "build init @a as $a",
     "@a has contents already, on some of the ways here"),
    ("local @a: i64[>..] build init @a as $a { } write $a, 1:i64 return", "write $a, 1:i64", "there is no $a here"),
    ("local @a: i64[>..] build init @a as $a { defer { write $a, 1:i64 } } return", "write $a, 1:i64", "there is no $a here"),
    # A T[n] is not used while it is built, a part of it neither.
    ("local @a: i64[2] store @a[0:i64 < 2:i64], 5:i64 build init @a as $a { write $a, 1:i64 %v = load @a[0:i64 < 2:i64] write $a, 2:i64 } return",
     "%v = load @a[0:i64 < 2:i64]", "it uses the array that is being built"),
    ("local @a: i64[2] build init @a as $a { write $a, 1:i64 store @a[0:i64 < 2:i64], 5:i64 write $a, 2:i64 } return",
     "store @a[0:i64 < 2:i64], 5:i64", "it uses the array that is being built"),
    ("local @a: i64[2] build init @a as $a { call g() with @a !1 write $a, 1:i64 write $a, 2:i64 } return } fn g() with @x: i64[2] { store @x[0:i64 < 2:i64], 5:i64 return",
     "call g() with @a !1", "it uses the array that is being built"),
    ("local @a: i64[>..] build init @a as $a { } build assign @a as $b { %n = len @a } return", "%n = len @a",
     "it uses the array that is being assigned to"),
    ("local @a: i64[>..] build init @a as $a { } build assign @a as $b { build append @a as $c { } } return",
     "build append @a as $c", "it uses the array that is being assigned to"),
    ("fn f(%r: i64[>..]&) { build assign %r.* as $b { check.bounds 0:i64, 1:i64 !1 %v = load %r.*[0:i64 < 1:i64] } return }",
     "%v = load %r.*[0:i64 < 1:i64]", "it uses the array that is being assigned to"),
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { write $b, 1:i64 push @a, 1:i64 } return",
     "push @a, 1:i64", "it may change the length of an array while elements are being built behind it"),
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { write $b, 1:i64 build append @a as $c { } } return",
     "build append @a as $c", "it may change the length of an array while elements are being built behind it"),
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { call list() into $b !1 pop @a } return",
     "pop @a", "it may change the length of an array while elements are being built behind it"),
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { if true { write $b, 1:i64 } push @a, 1:i64 } return",
     "push @a, 1:i64", "it may change the length of an array while elements are being built behind it"),
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { write $b, 1:i64 build assign @a as $c { } } return",
     "build assign @a as $c", "it may change the length of an array while elements are being built behind it"),
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { build assign @a as $c { write $b, 1:i64 } } return",
     "write $b, 1:i64", "it builds behind the array that is being assigned to"),
    ("local @a: i64[>..] build init @a as $a { } build assign @a as $b { build assign @a as $c { } } return",
     "build assign @a as $b", "its end is reached, though a region in it has taken its place"),
    ("local @a: i64[>..] build init @a as $a { } build assign @a as $b { if true { build assign @a as $c { } } } return",
     "build assign @a as $b", "its end is reached, though a region in it has taken its place, on some of the ways here"),
    ("local @a: i64[>..] block :l { build init @a as $a { build init @a as $b { write $a, 1:i64 } break :l } } return",
     "write $a, 1:i64", "$a has the same target as $b, which is being built now"),
    ("local @a: i64[>..] build init @a as $a { } call g() with @a !1 build assign @a as $b { call g() with @a !1 } return } "
     "fn g() with @x: i64[>..] { return", "call g() with @a !1", "it uses the array that is being assigned to"),
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { write $b, 1:i64 block :l { build append @a as $c { break :l } } } return",
     "build append @a as $c", "it may change the length of an array while elements are being built behind it"),
    ("local @a: i64[>..] build init @a as $a { } block :l { build append @a as $b { build append @a as $c { write $b, 1:i64 break :l } } } return",
     "write $b, 1:i64", "$b has the same target as $c, which is being built now"),
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { call keep() with @a !1 } return", "call keep() with @a !1",
     "@a is handed over in a region that builds in it"),
    ("local @a: i64[>..] build init @a as $a { build init @a as $b { } call keep() with @a !1 } return", "call keep() with @a !1",
     "@a is handed over in a region that builds in it"),
    ("fn f(%r: i64[>..]&) { build assign %r.* as $b { print as $t { render $t, %r } } return }", "render $t, %r",
     "it uses the array that is being assigned to"),
    # Defers, where they run.
    ("local @a: i64[>..] build init @a as $a { } build append @a as $b { defer { push @a, 1:i64 } write $b, 1:i64 } return",
     "push @a, 1:i64", "it may change the length of an array while elements are being built behind it"),
    ("local @a: i64[>..] build init @a as $a { } block :l { build append @a as $b { defer { push @a, 1:i64 } if true { "
     "write $b, 1:i64 break :l } } } return",
     "push @a, 1:i64", "it may change the length of an array while elements are being built behind it"),
    ("local @a: i64[>..] build init @a as $a { } scope { defer { %n = len @a } call keep() with @a !1 } return", "%n = len @a",
     "@a was handed over"),
    ("local @a: i64[>..] build init @a as $a { } scope { defer { call keep() with @a !1 } } %n = len @a return", "%n = len @a",
     "@a was handed over"),
    ("local @a: i64 defer { %v = load @a } if true { return } store @a, 1:i64 return", "%v = load @a",
     "@a has no contents yet"),
    ("local @a: i64 loop :l { scope { defer { %v = load @a } if true { break :l } else { store @a, 1:i64 } } } return", "%v = load @a",
     "@a has contents only on some of the ways here"),
    # Only a local is built where it is.
    ("fn f() with @a: i64[2] { build init @a as $a { write $a, 1:i64 write $a, 2:i64 } return }", "build init @a as $a", "@a is not a local of f"),
    ("fn f() with own @a: i64[>..] { build init @a as $a { } return }", "build init @a as $a", "@a is not a local of f"),
    # Nothing to return from.
    ("fn main() { return from f } fn f() { return }", "return from f", "it may return from f, which is not running"),
    ("fn f(%n: i64) -> i64 { return from f, %n }", "return from f, %n", "it leaves the function that it is in, which is a return"),
    ("fn main() { return from main }", "return from main", "it leaves the function that it is in, which is a return"),
    ("fn main() { call g() !1 return } fn g() { call h() !1 return } fn h() { return from f } fn f() { return }", "call g() !1",
     "it may return from f, which is not running"),
    ("fn main() { call g() !1 return } declare fn g() return from { ? }", "call g() !1", "it may return from a function that is not here, which is not running"),
    ("fn main() { call g() !1 return } fn g() { call h() !1 return } declare fn h() return from { g, one }", "call g() !1",
     "it may return from one, which is not running"),
    ("fn f() { local @x: i64 defer { %v = load @x } call g() !1 store @x, 1:i64 return } fn g() { call h() !1 return } declare fn h() return from { ? }",
     "%v = load @x", "@x has no contents yet"),
    # Contents that nothing gives: a function builds only its own locals.
    ("local @a: i64[>..] call look() with @a !1 return", "call look() with @a !1", "@a has no contents yet"),
    ("local @a: i64[>..] build init @a as $a { call look() with @a !1 } return", "call look() with @a !1", "@a has no contents yet"),
    # The outer region, when one in it has taken its place.
    ("local @a: i64[>..] block :l { build init @a as $a { build init @a as $b { } write $a, 1:i64 break :l } } return", "write $a, 1:i64",
     "a region in that of $a has taken its place"),
    ("local @a: i64[>..] build init @a as $i { } block :l { build assign @a as $a { build assign @a as $b { } call list() into $a !1 break :l } } return",
     "call list() into $a !1", "a region in that of $a has taken its place"),
    # What can be reached.
    ("unreachable", "unreachable", "it can be reached"),
    ("loop :l { break :l } unreachable", "unreachable", "it can be reached"),
    ("if true { return } unreachable", "unreachable", "it can be reached"),
    ("call never() !1 if true { return } unreachable", "unreachable", "it can be reached"),
    # Results.
    ("fn f() -> i64[>..] { return { build result 0 as $a { } defer { build result 0 as $b { } } } }", "build result 0 as $b",
     "there is no return around it in the defer"),
    ("local @a: i64[>..] build init @a as $a { } block :l { build init @a as $b { break :l } } return", "build init @a as $b", "@a has contents already"),
    ("fn f() -> i64[>..] { return { } }", "return", "result 0 of f is not built"),
    ("fn f() -> i64[>..] { return { if true { build result 0 as $r { } } } }", "return",
     "result 0 of f is built only on some of the ways here"),
    ("fn f() -> i64[>..] { return { build result 0 as $r { } build result 0 as $s { } } }", "build result 0 as $s",
     "result 0 has been built already"),
    ("fn f() -> i64[>..] { return { if true { build result 0 as $r { } } build result 0 as $s { } } }", "build result 0 as $s",
     "result 0 has been built already, on some of the ways here"),
    ("return from both { produce 1:i64 }", "return from both", "result 0 of both is not built"),
    # What is done when a call is left.
    ("mir fn f() { local @a: i64[2] call g() free 0 left !1 { %x = load @a leave } return } fn g() { return from f }", "%x = load @a", "@a has no contents yet"),
]

# Of MIR: where arrays have their place on a data stack, and until when.
A = "local @a: i64[>..] take 0, @a "
DONE, AGAIN = ("build result 0 as $%s { write $%s, 1:i64 }" % (s, s) for s in "rs")
LEFT = "fn g() -> i64 { return from f { build result 0 as $r { } produce 1:i64 } }"
F, FILL = "local @a: i64[600] take 0, @a ", "count %i = 0:i64, 600:i64 { write $a, %i }"
# An array that is built as result 0, and a return that gives it.
R = "local @a: i64[>..] take result 0, @a build init @a as $a { } "
KEEP = "return { keep result 0, @a }"
# A call that can be left with an array and an integer, or a `return … from` with them: what is
# done then, and what is around it. In that of b, f is the one they go to.
def called(left, before="", free=1, after=""):
    return f"mir fn f() -> i64[>..], i64 {{ {before}%n = call g() free {free} left !3 {{ {left} }} {after}exit 1:i64 }} {LEFT}"
def brings(block, left="leave", before="", after=""):
    return f"fn f() -> i64[>..], i64 {{ call b(true) !2 exit 1:i64 }} mir fn b(%c: bool) {{ {before}return from f {{ {block} }} left {{ {left} }} {after}}}"
BOTH = DONE + " produce 1:i64"
# And a function that can return from the one that called it, whose result 0 is another one.
FROM = ("fn f() -> i64[>..] { local @a: i64[>..] build init @a as $a { %n = call g(true) into $a !2 } exit 0:i64 } "
        "mir fn g(%c: bool) -> i64[>..], i64 { ")
STACKS = [
    # What a move has become is still for a result, and of an array that grows.
    ("fn main() { local @a: i64[>..] build init @a as $a { } local @b: i64[>..] build init @b as $b { copy $b, @a moved } return }", "copy $b, @a moved", "only in MIR a move is a copy"),
    ("mir fn main() { local @a: i64[2] store @a[0:i64 < 2:i64], 1:i64 store @a[1:i64 < 2:i64], 1:i64 local @b: i64[>..] take 0, @b build init @b as $b { copy $b, @a moved } give @b return }",
     "copy $b, @a moved", "only a T[>..] that is storage by itself is moved"),
    ("mir fn main() { local @a: i64[>..] take 0, @a build init @a as $a { } local @b: i64[>..] take 1, @b build init @b as $b { copy $b, @a moved } give @b give @a return }",
     "copy $b, @a moved", "$b is no result of a return, to which something could be moved"),
    ("fn f() { call never() free 0 !1 unreachable }", "call never() free 0 !1", "only in MIR it says which stacks are free"),
    ("mir fn f() { call never() !1 unreachable }", "call never() !1", "it does not say which stacks are free"),
    (f"fn f() {{ {A} return }}", "take 0, @a", "there is no take in HIR"),
    ("fn f() { local @a: i64[>..] give @a return }", "give @a", "there is no give in HIR"),
    ("mir fn f() { defer { } return }", "defer", "there is no defer in MIR"),
    (f"mir fn f() -> i64[>..] {{ {A} build init @a as $a {{ }} return {{ build result 0 as $r {{ move $r, @a }} }} }}", "move $r, @a", "there is no move in MIR"),
    (f"mir fn f() {{ {A} give @a take 1, @a give @a return }}", "take 1, @a", "what it names has another take"),
    # What can have a place there.
    ("mir fn f() with @a: i64[>..] { take 0, @a return }", "take 0, @a", "@a is not a local of f"),
    ("mir fn f() with own @a: i64[>..] { give @a return }", "give @a", "@a is not a local of f"),
    ("mir fn f() { local @a: i64 take 0, @a return }", "take 0, @a", "an i64 has no place on a data stack"),
    ("mir fn f() { local @a: i64[:] give @a return }", "give @a", "an i64[:] has no place on a data stack"),
    # It has one when it is used.
    ("mir fn f() { local @a: i64[>..] build init @a as $a { } return }", "build init @a as $a", "@a has no place on a data stack"),
    ("mir fn f() { local @a: i64[>..] give @a take 0, @a give @a return }", "give @a", "@a has no place on a data stack"),
    ("mir fn f() { local @a: i64[2] give @a return }", "give @a", "@a never has a place on a data stack"),
    ("mir fn f() { local @a: i64[>..] give @a return }", "give @a", "@a never has a place on a data stack"),
    # And keeps it while it is being built.
    (f"mir fn f() {{ {A} build init @a as $a {{ give @a }} return }}", "give @a", "@a is being built in $a"),
    (f"mir fn f() {{ {A} build init @a as $a {{ }} build append @a as $b {{ give @a }} return }}", "give @a", "@a is being built in $b"),
    ("mir fn f() { local @a: i64[2] take 0, @a build init @a as $a { write $a, 1:i64 write $a, 1:i64 } give @a %x = load @a return }", "%x = load @a",
     "@a has no place on a data stack"),
    ("mir fn f() { local @a: i64[>..] take 0, @a build init @a as $a { } give @a call look() with @a free 0 !1 return }", "call look() with @a free 0 !1",
     "@a has no place on a data stack"),
    ("mir fn f(%c: bool) { local @a: i64[>..] if %c { take 0, @a } build init @a as $a { } return }", "build init @a as $a",
     "@a has no place on a data stack on some of the ways here"),
    ("mir fn f() { local @a: i64[>..] loop :l { take 0, @a build init @a as $a { } } unreachable }", "take 0, @a", "@a has a place already"),
    # In each round of a loop, also of one in a loop.
    (f"mir fn f(%c: bool) {{ {A} loop :out {{ loop :in {{ give @a if %c {{ break :in }} if %c {{ break :out }} }} }} return }}", "give @a",
     "@a has no place on a data stack on some of the ways here"),
    (f"mir fn f(%c: bool) {{ {A} loop :l {{ give @a give @a if %c {{ break :l }} }} return }}", "give @a",
     "@a has no place on a data stack on some of the ways here"),
    (f"mir fn f() {{ {A} build init @a as $a {{ }} for %x in @a !1 {{ give @a }} exit 0:i64 }}", "for %x in @a !1",
     "@a has no place on a data stack on some of the ways here"),
    # One of a fixed size has it while it is written to, and at the end.
    (f"mir fn f() {{ {F} build init @a as $a {{ give @a {FILL} }} return }}", "write $a, %i", "@a has no place on a data stack"),
    (f"mir fn f() {{ {F} build init @a as $a {{ {FILL} give @a }} return }}", "build init @a as $a", "@a has no place on a data stack"),
    # In what a return builds.
    (f"mir fn f() -> i64[>..] {{ {A} build init @a as $a {{ }} return {{ build result 0 as $r {{ copy $r, @a }} }} }}", "return", "@a is not given back"),
    (f"mir fn f() -> i64[>..] {{ {A} build init @a as $a {{ }} give @a return {{ build result 0 as $r {{ copy $r, @a }} }} }}", "copy $r, @a",
     "@a has no place on a data stack"),
    # One stack has one array at a time, also in another block, and if both are empty.
    (f"mir fn f() {{ {A} local @b: i64[>..] take 0, @b give @b give @a return }}", "take 0, @b", "@a has its place on stack 0"),
    (f"mir fn f() {{ {A} scope {{ local @b: i64[600] take 0, @b give @b }} give @a return }}", "take 0, @b", "@a has its place on stack 0"),
    ("mir fn f(%c: bool) { local @a: i64[>..] local @b: i64[>..] if %c { take 0, @a } take 0, @b call never() free 1 !1 unreachable }", "take 0, @b",
     "@a has its place on stack 0"),
    # So has the text of a print, from its beginning on. It has one, and only in MIR.
    ("fn f() { print 0 as $t { } return }", "print 0 as $t", "only in MIR its text is on a stack"),
    ("mir fn f() { print as $t { } return }", "print as $t", "it does not say which stack its text is on"),
    (f"mir fn f() {{ {A} print 0 as $t {{ }} give @a return }}", "print 0 as $t", "@a has its place on stack 0"),
    ("mir fn f() { print 1 as $t { local @b: i64[>..] take 1, @b give @b } return }", "take 1, @b", "the text of $t is on stack 1"),
    ("mir fn f() { local @b: i64[>..] print 1 as $t { build init @b as $b { } } return }", "build init @b as $b", "@b has no place on a data stack"),
    ("mir fn f() { print 0 as $t { print 0 as $u { render $t, 1:i64 } } return }", "print 0 as $u", "the text of $t is on stack 0"),
    ("mir fn f() { print 2 as $t { print 1 as $u { } call look2() free 2 !1 } return } declare fn look2()", "call look2() free 2 !1",
     "the text of $t is on stack 2, which it leaves to look2"),
    ("mir fn f() { print 0 as $t { print 1 as $u { call look2() free 1 !1 } } return } declare fn look2()", "call look2() free 1 !1",
     "the text of $u is on stack 1, which it leaves to look2"),
    # Also if that is not the innermost region.
    ("mir fn f() { print 0 as $t { print 1 as $u { local @b: i64[>..] take 0, @b give @b } } return }", "take 0, @b", "the text of $t is on stack 0"),
    ("mir fn f() { print 2 as $t { print 0 as $u { call look2() free 1 !1 } } return } declare fn look2()", "call look2() free 1 !1",
     "the text of $t is on stack 2, which it leaves to look2"),
    ("mir fn f() { print 0 as $t { local @a: i64[2] build init @a as $a { return } } return }", "return", "what is being built in $t is not given up"),
    ("mir fn f() cycle 1 { print 0 as $t { call f() free 1 !1 } return }", "call f() free 1 !1", "f can call f, so it has to leave all stacks to it"),
    ("mir fn f() cycle 1 { print 0 as $t { call f() free 0 !1 } return }", "call f() free 0 !1", "the text of $t is on stack 0, which it leaves to f"),
    ("mir fn f(%c: bool) { print 0 as $t { if %c { return } } return }", "return", "what is being built in $t is not given up"),
    ("mir fn f() { loop :l { print 0 as $t { break :l } } return }", "break :l", "what is being built in $t is not given up"),
    ("mir fn f() { loop :l { print 0 as $t { continue :l } } unreachable }", "continue :l", "what is being built in $t is not given up"),
    ("fn f() { call h() !1 return } mir fn h() { print 0 as $t { call g() free 1 left !1 { leave } } return } fn g() { return from f }", "leave",
     "what is being built in $t is not given up"),
    # Whichever way it goes, it is given back.
    (f"mir fn f() {{ {A} return }}", "return", "@a is not given back"),
    (f"mir fn f() {{ {A} give @a give @a return }}", "give @a", "@a has no place on a data stack"),
    ("mir fn f(%c: bool) { local @a: i64[>..] if %c { take 0, @a } return }", "return", "@a is not given back on some of the ways here"),
    (f"mir fn f(%c: bool) {{ block :b {{ {A} if %c {{ break :b }} give @a }} return }}", "break :b", "@a is not given back"),
    (f"mir fn f(%c: bool) {{ loop :l {{ {A} if %c {{ continue :l }} give @a }} unreachable }}", "continue :l", "@a is not given back"),
    (f"mir fn f(%c: bool) {{ {A} scope {{ scope {{ if %c {{ return }} }} }} give @a return }}", "return", "@a is not given back"),
    (f"mir fn f() {{ scope {{ {A} }} return }}", "take 0, @a", "@a is not given back"),
    (f"mir fn f(%c: bool) {{ %v = if %c -> i64 {{ {A} produce 1:i64 }} else {{ produce 2:i64 }} return }}", "produce 1:i64", "@a is not given back"),
    ("mir fn f(%a: i64[>..]&, %c: bool) { build append %a.* as $a { if %c { return } } return }", "return", "what is being built in $a is not given up"),
    ("mir fn f(%a: i64[>..]&) { loop :l { build append %a.* as $a { break :l } } return }", "break :l", "what is being built in $a is not given up"),
    ("mir fn f(%a: i64[>..]&) { loop :l { build append %a.* as $a { continue :l } } unreachable }", "continue :l", "what is being built in $a is not given up"),
    ("declare mir fn f()", "", "it is only declared, which is neither HIR nor MIR"),
    # What a call may use.
    ("mir fn f() { local @a: i64[>..] take 1, @a call never() free 1 !1 unreachable }", "call never() free 1 !1", "@a has its place on stack 1, which it leaves to never"),
    (f"mir fn f() {{ {A} local @b: i64[>..] take 3, @b give @b call never() free 0 !1 unreachable }}", "call never() free 0 !1",
     "@a has its place on stack 0, which it leaves to never"),
    # A function that calls itself, and what it calls on the way.
    ("mir fn f() { call f() free 0 !1 return }", "", "it can call f and be called by it, but they have not the same cycle"),
    ("mir fn f() cycle 1 { call g() free 0 !1 return } fn g() cycle 2 { call f() !1 return }", "", "it can call g and be called by it, but they have not the same cycle"),
    ("mir fn f() cycle 1 { call g() free 0 !1 return } fn g() { call f() !1 return }", "", "it can call g and be called by it, but they have not the same cycle"),
    ("fn f() { call g() !1 return } fn g() cycle 2 { call h() !1 return } fn h() cycle 1 { call g() !1 return }", "",
     "it can call g and be called by it, but they have not the same cycle"),
    ("mir fn f() cycle 1 { call f() free 1 !1 return }", "call f() free 1 !1", "f can call f, so it has to leave all stacks to it"),
    (f"mir fn f() cycle 1 {{ {A} call g() free 1 !1 give @a return }} fn g() cycle 1 {{ call f() !1 return }}", "call g() free 1 !1",
     "g can call f, so it has to leave all stacks to it"),
    ("mir fn f(%c: bool) { if %c { call f(%c) free 0 !1 } return }", "", "it can call f and be called by it, but they have not the same cycle"),
    ("mir fn f() cycle 1 { call g() free 0 !1 return } fn g() { call h() !1 return } fn h() { call f() !1 return }", "",
     "it can call g and be called by it, but they have not the same cycle"),
    # A call that does not come back here.
    (f"mir fn f() {{ {A} call g() free 1 left !3 {{ leave }} give @a return }} fn g() {{ return from f }}", "leave", "@a is not given back"),
    (f"mir fn f() {{ call h() free 0 left !3 {{ leave }} return }} mir fn h() {{ {A} call g() free 1 left !4 {{ leave }} give @a return }} fn g() {{ return from f }}", "leave",
     "@a is not given back"),
    ("mir fn f(%a: i64[>..]&) { build append %a.* as $a { call g() free 0 left !3 { leave } } return } fn g() { return from f }", "leave",
     "what is being built in $a is not given up"),
    # A result stays where it is built until the return is done.
    (f"mir fn f() -> i64[>..], i64 {{ return {{ {DONE} %n = call g() free 0 left !3 {{ leave }} produce %n }} }} {LEFT}", "leave", "result 0 is not given up"),
    (f"mir fn f(%c: bool) -> i64[>..], i64 {{ return {{ if %c {{ {DONE} }} else {{ {AGAIN} }} %n = call g() free 0 left !3 {{ leave }} produce %n }} }} {LEFT}", "leave",
     "result 0 is not given up"),
    (f"mir fn f(%c: bool) -> i64[>..], i64 {{ loop :l {{ return {{ {DONE} if %c {{ break :l }} produce 1:i64 }} }} exit 1:i64 }}", "break :l", "result 0 is not given up"),
    (f"mir fn f(%c: bool) -> i64[>..], i64 {{ loop :l {{ return {{ {DONE} if %c {{ continue :l }} produce 1:i64 }} }} unreachable }}", "continue :l", "result 0 is not given up"),
    (f"mir fn f(%c: bool) -> i64[>..], i64 {{ return {{ {DONE} if %c {{ return {{ {AGAIN} produce 1:i64 }} }} produce 1:i64 }} }}",
     "build result 0 as $s", "the return around it has not given up its result 0"),
    (f"mir fn f(%c: bool) -> i64[>..], i64 {{ return {{ {DONE} if %c {{ return {{ %n = call g() free 0 left !3 {{ leave }} exit 1:i64 }} }} exit 1:i64 }} }} {LEFT}",
     "leave", "result 0 is not given up"),
    (f"mir fn f() -> i64[>..], i64 {{ return {{ build result 0 as $r {{ %n = call g() free 0 left !3 {{ leave }} }} produce 1:i64 }} }} {LEFT}", "leave",
     "what is being built in $r is not given up"),
    # The same if it is there on some ways only, or is that of the return further in, or of another function.
    (f"mir fn f(%c: bool) -> i64[>..], i64 {{ return {{ if %c {{ {DONE} }} %n = call g() free 0 left !3 {{ leave }} exit 1:i64 }} }} {LEFT}", "leave",
     "result 0 is not given up"),
    (f"mir fn f(%c: bool) -> i64[>..], i64 {{ loop :l {{ return {{ if %c {{ {DONE} }} if %c {{ break :l }} exit 1:i64 }} }} exit 1:i64 }}", "break :l", "result 0 is not given up"),
    (f"mir fn f(%c: bool) -> i64[>..], i64 {{ return {{ loop :l {{ return {{ {AGAIN} if %c {{ break :l }} produce 1:i64 }} }} {DONE} produce 1:i64 }} }}", "break :l",
     "result 0 is not given up"),
    (f"fn f() -> i64[>..], i64 {{ %n = call g() !2 exit 1:i64 }} mir fn g() -> i64 {{ return from f {{ {DONE} %n = call h() free 0 left !3 {{ leave }} produce %n }} left {{ leave }} }} {LEFT.replace('fn g', 'fn h')}",
     "leave", "result 0 is not given up"),
    # What a call says of its being left. Only one that can be left does.
    ("fn f() { leave }", "leave", "there is no leave in HIR"),
    ("fn f() { call g() left !1 { exit 0:i64 } return } fn g() { return from f }", "call g() left !1", "only in MIR it says what is done when it is left"),
    ("mir fn f() { call g() free 0 !1 return } fn g() { return from f }", "call g() free 0 !1", "g can be left, and it does not say what is done then"),
    ("mir fn f() { call never() free 0 left !1 { leave } unreachable }", "call never() free 0 left !1", "never cannot be left"),
    ("mir fn f() { call g() free 0 left !1 { } return } fn g() { return from f }", "call g() free 0 left !1", "its left block has to end in a leave, or in what else ends a block"),
    ("mir fn f() { leave }", "leave", "it is not the end of a left block"),
    ("mir fn f() { call g() free 0 left !1 { scope { leave } exit 0:i64 } return } fn g() { return from f }", "leave", "it is not the end of a left block"),
    # From there it goes nowhere else.
    ("mir fn f() { loop :l { call g() free 0 left !1 { break :l } } return } fn g() { return from f }", "break :l", "it would leave a left block, or :l is not around it"),
    ("mir fn f() { call g() free 0 left !1 { return } return } fn g() { return from f }", "return", "it would leave a left block"),
    ("mir fn f() { call g() free 0 left !1 { call h() free 0 left !1 { leave } leave } return } fn g() { return from f } fn h() { return from f }", "call h() free 0 left !1",
     "it calls h, in which there is a return from, while another is under way"),
    (f"mir fn f() -> i64[>..], i64 {{ return {{ %n = call g() free 0 left !3 {{ {DONE} leave }} {AGAIN} produce %n }} }} {LEFT}", "build result 0 as $r", "the return around it is being left"),
    (f"mir fn f() -> i64[>..], i64 {{ local @a: i64[>..] %n = call g() free 0 left !3 {{ take result 0, @a give @a leave }} exit 1:i64 }} {LEFT}", "take result 0, @a", "the function is being left"),
    (f"mir fn f() -> i64[>..], i64 {{ {R} return {{ %n = call g() free 0 left !3 {{ keep result 0, @a leave }} give @a {DONE} produce %n }} }} {LEFT}", "keep result 0, @a", "there is no return of f around it"),
    # The same of a `return … from` with arrays.
    (brings(BOTH).replace(" left { leave }", ""), "return from f", "it does not say what is done when the function is left"),
    (brings(BOTH, "").replace("mir ", ""), "return from f", "not as many blocks as it has"),
    (brings(BOTH, ""), "return from f", "its left block has to end in a leave, or in what else ends a block"),
    (brings(BOTH, "return"), "return", "it would leave a left block"),
    (brings(BOTH, "break :l", "loop :l { ", "} return "), "break :l", "it would leave a left block, or :l is not around it"),
    (brings(BOTH, f"return from f {{ {AGAIN} produce 1:i64 }} left {{ leave }}"), "return from f", "it would leave a left block"),
    (brings(BOTH, "call g() free 0 left !1 { leave } leave") + " fn g() { return from b }", "call g() free 0 left !1",
     "it calls g, in which there is a return from, while another is under way"),
    (brings(BOTH, before=A), "leave", "@a is not given back"),
    (brings(BOTH, before="print 0 as $t { ", after="} return "), "leave", "what is being built in $t is not given up"),
    (brings(BOTH, "drop $r leave"), "drop $r", "there is no $r here"),
    (brings("%v = add 1:i64, 1:i64 !1 " + BOTH, "print 0 as $t { render $t, %v } leave"), "render $t, %v", "there is no %v here"),
    (brings(DONE + " if %c { break :l } produce 1:i64", before="loop :l { ", after="} return "), "break :l", "result 0 is not given up"),
    # Where results are put aside, and which stacks they have there.
    ("fn f() { aside 0 return }", "aside 0", "there is no aside in HIR"),
    ("mir fn f() { aside 0 return }", "aside 0", "it does not begin a return from, or the left block of a call"),
    (called("scope { } aside 0 leave"), "aside 0", "it does not begin a return from, or the left block of a call"),
    (called("scope { aside 0 } leave"), "aside 0", "it does not begin a return from, or the left block of a call"),
    (brings(BOTH, "aside 0 leave"), "aside 0", "it does not begin a return from, or the left block of a call"),
    ("mir fn f() { call g() free 0 left !1 { aside 0 leave } return } fn g() { return from f }", "aside 0", "there are no results to be put aside"),
    ("mir fn f() { call g() free 0 left !1 { aside 0 leave } return } declare fn g() return from { ? }", "aside 0", "nobody knows how many results there are"),
    (called("aside 0 give @a leave", A, after="give @a "), "aside 0", "@a has its place on stack 0"),
    (called("aside 1 local @b: i64[>..] take 1, @b give @b leave"), "take 1, @b", "a result that was put aside is on stack 1"),
    (called("aside 1 print 1 as $t { } leave"), "print 1 as $t", "a result that was put aside is on stack 1"),
    (called("aside 1 call look2() free 1 !1 leave") + " declare fn look2()", "call look2() free 1 !1", "a result that was put aside is on stack 1, which it leaves to look2"),
    # From its beginning to the end of the left block.
    (brings("aside 1 build result 0 as $r { call look2() free 1 !1 } produce 1:i64") + " declare fn look2()", "call look2() free 1 !1",
     "a result that was put aside is on stack 1, which it leaves to look2"),
    (brings("aside 1 " + BOTH, "call look2() free 1 !1 leave") + " declare fn look2()", "call look2() free 1 !1", "a result that was put aside is on stack 1, which it leaves to look2"),
    (brings("aside 1 " + BOTH, "print 1 as $t { } leave"), "print 1 as $t", "a result that was put aside is on stack 1"),
    ("fn f() -> i64[>..], i64[>..] { call b() !2 exit 1:i64 } mir fn b() { return from f { aside 1 build result 0 as $r { } build result 1 as $s { } } left { print 2 as $t { } leave } }",
     "print 2 as $t", "a result that was put aside is on stack 2"),
    # What a region builds is given up once, and then there is nothing of it.
    ("fn f() { print as $t { drop $t return } return }", "drop $t", "there is no drop in HIR"),
    ("mir fn f() { print 0 as $t { drop $t drop $t return } return }", "drop $t", "it has been given up already"),
    ("mir fn f() { print 0 as $t { drop $t render $t, 1:i64 return } return }", "render $t, 1:i64", "$t has been given up"),
    ("mir fn f() { print 0 as $t { drop $t } return }", "print 0 as $t", "its end is reached, though it has been given up"),
    ("mir fn f(%c: bool) { print 0 as $t { if %c { drop $t } } return }", "print 0 as $t", "its end is reached, though it has been given up"),
    ("mir fn f() { print 0 as $t { } drop $t return }", "drop $t", "there is no $t here"),
    ("mir fn f() { local @a: i64[2] build init @a as $a { drop $a return } return }", "drop $a", "it builds an array of a fixed size, which is not given up"),
    (f"mir fn f() -> i64[>..] {{ return {{ {DONE} drop $r }} }}", "return", "result 0 has been given up"),
    # What a region has built is not there for the one around it to give up.
    ("mir fn f() -> i64[>..] { return { block :b { build result 0 as $r { build result 0 as $s { write $s, 1:i64 drop $r } break :b } } } }", "drop $r", "a region in it has taken its place"),
    ("mir fn f() -> i64[>..] { return { block :b { build result 0 as $r { build result 0 as $s { write $s, 1:i64 } drop $r break :b } } } }", "drop $r", "a region in it has taken its place"),
    ("mir fn f() { local @a: i64[>..] take 0, @a block :b { build init @a as $a { build init @a as $b { write $b, 1:i64 drop $a } break :b } } give @a return }", "drop $a",
     "a region in it has taken its place"),
    # A return within another builds its result in the same place.
    ("mir fn f() -> i64[>..] { return { build result 0 as $r { return { build result 0 as $s { write $s, 1:i64 } } } } }", "build result 0 as $s", "the return around it has not given up its result 0"),
    (f"mir fn f() -> i64[>..] {{ return {{ {DONE} return {{ build result 0 as $s {{ write $s, 1:i64 }} }} }} }}", "build result 0 as $s", "the return around it has not given up its result 0"),
    (f"mir fn f() -> i64[>..] {{ return {{ {DONE} drop $r drop $r exit 0:i64 }} }}", "drop $r", "result 0 is not there"),
    (f"mir fn f(%c: bool) -> i64[>..] {{ return {{ if %c {{ {DONE} }} drop $r exit 0:i64 }} }}", "drop $r", "result 0 is there only on some of the ways here"),
    (f"mir fn f(%c: bool) -> i64[>..] {{ if %c {{ return {{ {DONE} }} }} return {{ drop $r exit 0:i64 }} }}", "drop $r", "there is no $r here"),
    # An exit out of the region itself.
    ("mir fn f(%c: bool) -> i64[>..] { loop :l { return { build result 0 as $r { if %c { break :l } } } } exit 1:i64 }", "break :l", "what is being built in $r is not given up"),
    ("mir fn f(%c: bool) -> i64[>..] { return { build result 0 as $r { if %c { return { build result 0 as $s { } } } } } }", "build result 0 as $s", "the return around it has not given up its result 0"),
    # An array that is a result: only a local of its type can be, in a function of its own return.
    ("fn f() -> i64[>..] { local @a: i64[>..] take result 0, @a exit 0:i64 }", "take result 0, @a", "there is no take result in HIR"),
    ("fn f() -> i64[>..] { local @a: i64[>..] return { keep result 0, @a } }", "keep result 0, @a", "there is no keep result in HIR"),
    ("mir fn f() with own @a: i64[>..] -> i64[>..] { take result 0, @a exit 0:i64 }", "take result 0, @a", "@a is not a local of f"),
    (f"mir fn f() -> i64[>..] {{ {R.replace('result 0', 'result 1')} exit 0:i64 }}", "take result 1, @a", "f has no result 1"),
    (f"mir fn f() -> i64, i64[>..] {{ {R} exit 0:i64 }}", "take result 0, @a", "result 0 of f is a value, which is not built"),
    (f"mir fn f() -> i32[>..] {{ {R} exit 0:i64 }}", "take result 0, @a", "an i64[>..] is not result 0 of f"),
    ("mir fn f() -> i64[>..] { local @a: i64[2] take result 0, @a exit 0:i64 }", "take result 0, @a", "an i64[2] is not result 0 of f"),
    (f"mir fn f() -> i64[>..] {{ {R} give @a take 0, @a give @a return {{ {DONE} }} }}", "take 0, @a", "what it names has another take"),
    # It has to be there, and as that result.
    (f"mir fn f() -> i64[>..] {{ {A} build init @a as $a {{ }} return {{ keep result 0, @a }} }}", "keep result 0, @a", "@a has its place on stack 0"),
    ("mir fn f() -> i64[>..], i64[>..] { " + R + "return { build result 0 as $r { } give @a build result 1 as $s { } } }", "build result 0 as $r", "@a has its place in result 0"),
    ("mir fn f() -> i64[>..], i64[>..] { " + R + "return { keep result 1, @a build result 0 as $r { } } }", "keep result 1, @a", "@a has its place in result 0"),
    ("mir fn f() -> i64[>..] { local @a: i64[>..] return { keep result 0, @a } }", "keep result 0, @a", "@a never has a place on a data stack"),
    (f"mir fn f() -> i64[>..] {{ {R} give @a return {{ keep result 0, @a }} }}", "keep result 0, @a", "@a has no place on a data stack"),
    ("mir fn f(%c: bool) -> i64[>..] { local @a: i64[>..] if %c { take result 0, @a build init @a as $a { } } else { build init @a as $b { } } return { keep result 0, @a } }",
     "build init @a as $b", "@a has no place on a data stack"),
    ("mir fn f() -> i64[>..] { local @a: i64[>..] take result 0, @a return { keep result 0, @a } }", "keep result 0, @a", "@a has no contents yet"),
    (f"mir fn f() -> i64[>..] {{ {R} return {{ build append @a as $b {{ keep result 0, @a }} }} }}", "keep result 0, @a", "@a is being built in $b"),
    # Once kept, it is not there any more.
    (f"mir fn f() -> i64[>..], i64 {{ {R} return {{ keep result 0, @a %n = len @a produce %n }} }}", "%n = len @a", "@a has no place on a data stack"),
    (f"mir fn f() -> i64[>..] {{ {R} return {{ keep result 0, @a give @a }} }}", "give @a", "@a has no place on a data stack"),
    # Where: not in a return that is begun, and to be a result only in that of the function itself.
    ("mir fn f() -> i64[>..] { return { " + R + "keep result 0, @a } }", "take result 0, @a", "there is a return around it already"),
    (f"mir fn f() -> i64[>..] {{ {R} keep result 0, @a exit 0:i64 }}", "keep result 0, @a", "there is no return of f around it"),
    ("fn f() -> i64[>..] { local @a: i64[>..] build init @a as $a { %n = call g() into $a !2 } exit 0:i64 } mir fn g() -> i64[>..], i64 { " + R + "return from f { keep result 0, @a } left { leave } }", "keep result 0, @a", "there is no return of g around it"),
    (FROM + "return from f { " + R + "build result 0 as $r { } give @a } left { leave } }", "take result 0, @a", "there is a return around it already"),
    (FROM + R + "return { return from f { keep result 0, @a } left { leave } } }", "keep result 0, @a", "there is no return of g around it"),
    ("mir fn f() -> i64[>..] { local @a: i64[>..] loop { take result 0, @a } unreachable }", "take result 0, @a", "@a has a place already"),
    (FROM + R + "return from f { if %c { return { build result 0 as $s { } give @a produce 1:i64 } } give @a build result 0 as $r { } } left { leave } }", "build result 0 as $s", "@a has its place in result 0"),
    # What was handed over does not come back with another place.
    (f"mir fn f() {{ local @a: i64[>..] count %i = 0:i64, 2:i64 {{ take 0, @a build init @a as $a {{ }} call g() with @a free 1 !1 give @a }} return }} fn g() with own @x: i64[>..] {{ return }}",
     "build init @a as $a", "@a was handed over on some of the ways here"),
    # One place has one array.
    (f"mir fn f() -> i64[>..] {{ {R} local @b: i64[>..] take result 0, @b exit 0:i64 }}", "take result 0, @b", "@a has its place in result 0"),
    (f"mir fn f() -> i64[>..] {{ {R} return {{ {DONE} give @a }} }}", "build result 0 as $r", "@a has its place in result 0"),
    (f"mir fn f() -> i64[>..] {{ {R} return {{ keep result 0, @a {DONE} }} }}", "build result 0 as $r", "result 0 has been built already"),
    (f"mir fn f() -> i64[>..], i64[>..] {{ {R} return {{ keep result 0, @a }} }}", "return", "result 1 of f is not built"),
    # It is given back on all other ways, and so is one that is a result, if the return is not done.
    (f"mir fn f(%c: bool) -> i64[>..] {{ {R} if %c {{ return {{ {DONE} give @a }} }} {KEEP} }}", "build result 0 as $r", "@a has its place in result 0"),
    (f"mir fn f() -> i64[>..] {{ scope {{ {R} }} exit 0:i64 }}", "build init @a as $a", "@a is not given back"),
    (f"mir fn f(%c: bool) -> i64[>..] {{ loop :l {{ {R} if %c {{ break :l }} return {{ keep result 0, @a }} }} exit 0:i64 }}", "break :l", "@a is not given back"),
    ("mir fn f(%c: bool) -> i64[>..], i64 { loop :l { " + R + "return { keep result 0, @a if %c { break :l } produce 1:i64 } } exit 0:i64 }", "break :l", "result 0 is not given up"),
    (f"mir fn f() -> i64[>..], i64 {{ {R} return {{ keep result 0, @a %n = call g() free 0 left !3 {{ leave }} produce %n }} }} {LEFT}", "leave", "result 0 is not given up"),
    (f"mir fn f() -> i64[>..], i64 {{ {R} %n = call g() free 0 left !3 {{ leave }} return {{ keep result 0, @a produce %n }} }} {LEFT}", "leave", "@a is not given back"),
    # What the block of the return is made of is given back in it.
    (f"mir fn f() -> i64[>..] {{ {A} build init @a as $a {{ }} return {{ build result 0 as $r {{ copy $r, @a }} }} }}", "return", "@a is not given back"),
    # What comes after a call that can be left is looked at like all else. Then: given up on one of the ways only.
    ("mir fn f() { local @a: i64[>..] take 0, @a  call g() free 1 left !1 { give @a leave } return } fn g() { return from f }", "return", "@a is not given back"),
    ("mir fn f(%c: bool) { print 0 as $t { if %c { drop $t } drop $t return } return }", "drop $t", "it has been given up already"),
    ("mir fn f(%c: bool) { print 0 as $t { if %c { drop $t } return } return }", "return", "what is being built in $t is not given up"),
    ("mir fn f(%c: bool) -> i64[>..] { return { build result 0 as $r { write $r, 1:i64 } if %c { drop $r } } }", "return", "result 0 has been given up"),
    ("mir fn f() -> i64[>..] { return { build result 0 as $r { write $r, 1:i64 } write $r, 1:i64 } }", "write $r, 1:i64", "there is no $r here"),
    # The array that is being built may be changed again only if that is given up whichever way it gets there.
    ("mir fn f(%c: bool) { local @a: i64[>..] take 0, @a build init @a as $i { write $i, 9:i64 } build append @a as $b { write $b, 1:i64 if %c { "
     "drop $b } push @a, 2:i64 exit 0:i64 } unreachable }", "push @a, 2:i64", "it may change the length of an array while elements are being built behind it"),
    ("mir fn f(%c: bool) { local @a: i64[>..] take 0, @a build init @a as $i { write $i, 9:i64 } build assign @a as $b { write $b, 1:i64 if %c { "
     "drop $b } push @a, 2:i64 exit 0:i64 } unreachable }", "push @a, 2:i64", "it uses the array that is being assigned to"),
    # Each of two results that are put aside has a stack. A call that can be left for several functions needs room for the most.
    ("fn f() -> i64[>..], i64[>..] { call b(true) !2 exit 1:i64 } mir fn b(%c: bool) { local @a: i64[>..] take 1, @a call g() free 2 left !3 { "
     "aside 0 give @a leave } give @a return } fn g() { return from f { build result 0 as $r { } build result 1 as $s { } } }", "aside 0", "@a has its place on stack 1"),
    ("fn f() -> i64[>..], i64[>..] { call b(true) !2 exit 1:i64 } mir fn b(%c: bool) { call g() free 3 left !3 { aside 1 call look2() free 2 !1 "
     "leave } return } fn g() { return from f { build result 0 as $r { } build result 1 as $s { } } } declare fn look2()", "call look2() free 2 !1", "a result that was put aside is on stack 2, which it leaves to look2"),
    ("fn f() -> i64[>..], i64[>..] { call b(true) !2 exit 1:i64 } fn h() -> i64[>..] { call b(true) !2 exit 1:i64 } mir fn b(%c: bool) { call "
     "g(%c) free 0 left !3 { aside 0 print 1 as $t { } leave } return } fn g(%c: bool) { if %c { return from f { build result 0 as $r { } build "
     "result 1 as $s { } } } return from h { build result 0 as $t { } } }", "print 1 as $t", "a result that was put aside is on stack 1"),
    # The left block of a return from is looked at like all else.
    (brings(BOTH, "%v = load @q leave", "local @q: i64 "), "%v = load @q", "@q has no contents yet"),
]

RIGHT = [
    # Arrays that are results: at the end, before others, both by turns, given back for another way, and while the function calls itself.
    f"mir fn f() -> i64[>..] {{ {R} {KEEP} }}",
    "mir fn f() -> i64[>..], i64, i64[>..] { " + R + "local @b: i64[>..] take result 2, @b build init @b as $b { } return { %n = len @b keep result 2, @b keep result 0, @a produce %n } }",
    f"mir fn f(%c: bool) -> i64[>..] {{ {R} if %c {{ return {{ give @a {DONE} }} }} {KEEP} }}",
    f"mir fn f(%c: bool) -> i64[>..] {{ {R} if %c {{ give @a {R.replace('@a', '@b').replace('$a', '$b')} {KEEP.replace('@a', '@b')} }} {KEEP} }}",
    f"mir fn f(%c: bool) -> i64[>..] {{ loop :l {{ {R} if %c {{ give @a continue :l }} {KEEP} }} unreachable }}",
    f"mir fn f() -> i64[>..], i64[>..] {{ {R} return {{ build result 1 as $r {{ copy $r, @a }} keep result 0, @a }} }}",
    f"mir fn f(%n: i64) -> i64[>..], i64 cycle 1 {{ {R} %k = call g(%n) free 0 !1 return {{ keep result 0, @a produce %k }} }} fn g(%n: i64) -> i64 cycle 1 {{ local @c: i64[>..] build init @c as $c {{ %k = call f(%n) into $c !1 }} return 1:i64 }}",
    # Those of another function go somewhere else, also with a return in one that is from there, and the other way round.
    FROM + R + "return from f { build result 0 as $r { copy $r, @a } give @a } left { leave } }",
    FROM + R + "return from f { if %c { return { keep result 0, @a produce 1:i64 } } give @a build result 0 as $r { } } left { leave } }",
    FROM + R + "return { if %c { return from f { build result 0 as $s { copy $s, @a } give @a } left { leave } } keep result 0, @a produce 1:i64 } }",
    # Those of one that were put aside, beside others, after it was given up, and in one that is in another.
    brings(DONE + " give @a produce 1:i64", before=A),
    brings(BOTH, "drop $a give @a leave", A + "build init @a as $a { ", "} give @a return "),
    brings("exit 1:i64"),
    brings("aside 1 " + BOTH, "print 2 as $t { } push @a, 1:i64 give @a leave", A + "build init @a as $a { } "),
    called("aside 1 print 2 as $t { } give @a leave", A, after="give @a print 1 as $u { } "),
    brings("aside 0 " + DONE + " if %c { drop $r break :l } produce 1:i64", before="loop :l { ", after="} " + A + "give @a print 0 as $t { } return "),
    brings(f"aside 0 return from f {{ aside 1 {BOTH} }} left {{ print 2 as $t {{ }} leave }}", "print 1 as $u { } leave"),
    # Places on data stacks: one after the other, by turns, out of order, for a while, and for what is never filled.
    f"mir fn f() {{ {A} build init @a as $a {{ }} give @a local @b: i64[>..] take 0, @b give @b return }}",
    f"mir fn f() {{ {A} local @b: i64[>..] take 1, @b give @a give @b return }}",
    f"mir fn f() -> i64[>..] {{ {A} build init @a as $a {{ return {{ build result 0 as $r {{ exit 0:i64 }} }} }} exit 1:i64 }}",      # It never leaves the region.
    f"mir fn f() {{ scope {{ local @b: i64[>..] take 7, @b give @b }} {A} call never() free 1 !1 unreachable }}",
    f"mir fn f() {{ loop :l {{ {A} build init @a as $a {{ }} give @a }} unreachable }}",
    f"mir fn f(%c: bool) {{ block :b {{ {A} if %c {{ give @a break :b }} give @a }} return }}",
    f"mir fn f() -> i64[>..] {{ {A} build init @a as $a {{ }} return {{ build result 0 as $r {{ copy $r, @a }} give @a }} }}",
    # A loop within the return, and exits and calls that can be left before a result is done, or where none is.
    f"mir fn f(%c: bool) -> i64[>..], i64 {{ return {{ {DONE} loop :l {{ if %c {{ break :l }} continue :l }} produce 1:i64 }} }}",
    f"mir fn f(%c: bool) -> i64[>..], i64 {{ loop :l {{ return {{ if %c {{ break :l }} %n = call g() free 0 left !3 {{ leave }} {DONE} produce %n }} }} exit 1:i64 }} {LEFT}",
    f"mir fn f(%c: bool) -> i64[>..], i64 {{ return {{ if %c {{ {DONE} }} else {{ %n = call g() free 0 left !3 {{ leave }} {AGAIN} }} produce 1:i64 }} }} {LEFT}",
    f"mir fn f(%c: bool) -> i64[>..], i64 {{ return {{ if %c {{ {DONE} exit 1:i64 }} %n = call g() free 0 left !3 {{ leave }} {AGAIN} produce %n }} }} {LEFT}",
    # Another array is done by then, and no result.
    f"mir fn f() -> i64[>..], i64 {{ return {{ scope {{ {A} build init @a as $a {{ }} give @a }} %n = call g() free 0 left !3 {{ leave }} {DONE} produce %n }} }} {LEFT}",
    # One of a fixed size, when the way leads out of the region that builds it.
    f"mir fn f(%c: bool) {{ {F} build init @a as $a {{ if %c {{ give @a return }} {FILL} }} give @a return }}",
    f"mir fn f(%c: bool) {{ loop :l {{ {F} build init @a as $a {{ if %c {{ give @a continue :l }} {FILL} }} give @a }} unreachable }}",
    f"mir fn f(%c: bool) {{ {A} scope {{ if %c {{ give @a return }} }} give @a return }}",
    "mir fn f(%c: bool) { local @a: i64[>..] if %c { take 0, @a build init @a as $a { } give @a } return }",
    f"mir fn f() {{ {A} call never() free 1 !1 unreachable }}",
    f"mir fn f() {{ {A} exit 1:i64 }}",
    # An i64[2] can have one or not.
    "mir fn f() { local @a: i64[2] build init @a as $a { write $a, 1:i64 write $a, 1:i64 } local @b: i64[2] take 0, @b give @b return }",
    # A recursion, with nothing on a stack at the call.
    f"mir fn f(%c: bool) cycle 1 {{ scope {{ {A} give @a }} call f(%c) free 0 !1 {A.replace('@a', '@b')} call never() free 1 !1 unreachable }}",
    "mir fn f() cycle 4 { call g() free 0 !1 return } mir fn g() cycle 4 { call f() free 0 !1 return }",
    # What is given up before an exit, and what the arrays can be used for then.
    "mir fn f() { loop :l { print 0 as $t { drop $t break :l } } print 0 as $u { } return }",
    f"mir fn f(%c: bool) {{ {A} build init @a as $a {{ }} block :b {{ build append @a as $b {{ write $b, 1:i64 if %c {{ drop $b push @a, 2:i64 break :b }} }} }} give @a return }}",
    f"mir fn f(%c: bool) {{ {A} build init @a as $a {{ }} block :b {{ build assign @a as $b {{ write $b, 1:i64 if %c {{ drop $b push @a, 2:i64 break :b }} }} }} give @a return }}",
    f"mir fn f(%c: bool) {{ {A} build init @a as $a {{ if %c {{ drop $a give @a return }} }} give @a return }}",
    f"mir fn f(%c: bool) -> i64[>..] {{ return {{ {DONE} if %c {{ drop $r return {{ {AGAIN} }} }} }} }}",
    f"mir fn f(%c: bool) -> i64[>..] {{ return {{ build result 0 as $r {{ if %c {{ drop $r return {{ {AGAIN} }} }} }} }} }}",
    f"mir fn f() -> i64[>..], i64 {{ {A} return {{ {DONE} %n = call g() free 1 left !3 {{ drop $r give @a leave }} give @a produce %n }} }} {LEFT}",
    f"mir fn f() -> i64[>..], i64 {{ return {{ build result 0 as $r {{ print 0 as $t {{ %n = call g() free 1 left !3 {{ drop $t drop $r scope {{ {A} give @a }} leave }} }} }} produce 1:i64 }} }} {LEFT}",
    # If one further in has built it, there is nothing of the one around it any more, nor after that was given up.
    "mir fn f() -> i64[>..] { loop :l { return { build result 0 as $r { build result 0 as $s { write $s, 1:i64 } drop $s break :l } } } exit 0:i64 }",
    f"mir fn f(%c: bool) -> i64[>..] {{ return {{ block :b {{ build result 0 as $r {{ if %c {{ {AGAIN} break :b }} }} }} }} }}",
    # One within the function that gives up what was begun in it, or before anything was.
    f"mir fn f() {{ call g() free 0 left !3 {{ leave }} {A} give @a return }} fn g() {{ return from f }}",
    "mir fn f() { local @a: i64[2] build init @a as $a { write $a, 1:i64 write $a, 1:i64 call g() free 0 left !3 { leave } } return } fn g() { return from f }",
    # Texts of prints, one in the other, after each other, and what is made while one is there.
    "mir fn f() { print 0 as $t { print 1 as $u { render $t, 1:i64 } render $t, 2:i64 } print 0 as $v { } return }",
    f"mir fn f() {{ {A} build init @a as $a {{ print 1 as $t {{ }} }} print 1 as $u {{ local @b: i64[>..] take 2, @b give @b render $u, @a }} give @a return }}",
    f"mir fn f() {{ {A.replace('take 0', 'print 0 as $t { } take 0')} print 1 as $u {{ give @a }} return }}",
    "mir fn f() { local @a: i64[>..] print 0 as $t { take 1, @a build init @a as $a { } } print 0 as $u { render $u, @a } give @a return }",
    f"mir fn f(%c: bool) {{ print 0 as $t {{ loop :l {{ if %c {{ break :l }} }} if %c {{ exit 1:i64 }} call never() free 1 !1 unreachable }} unreachable }}",
    f"mir fn f() {{ {A} loop {{ }} print 0 as $t {{ }} unreachable }}",       # It never gets there.
    # Roots of every kind, and what they may lead into.
    "fn f(%a: i64& in #1 exact, %b: i64[>..]& in #2 distinct, %c: i64&[2] outlives #1) with @x: i64[2][>..], own @y: i64&[>..] outlives #2 | in @x given in #3 "
    "-> i64& in #1 | in @x, i64[:] in @x | static { local @r: i64[2]& in @x | in @z of g local @s: i64[2][:] in @x local @z: i64&[2][>..] nowhere loop { } unreachable } "
    "fn g() { local @z: i64[2] return }",
    # A bound needs no room, and an array that is handed over can say what a class is.
    "local @n: i64 local @r: i64[2]& outlives @n return",
    "fn f() with own @h: i64&[>..] given outlives #1 { local @r: i64& outlives #1 return }",
    # As deep as it may be.
    "scope { " * 999 + "}" * 999 + " return",
    # A `return from` that goes to main, or that main's calls find.
    "fn main() { call f() !1 return } fn f() { call g() !1 call h() !1 return } fn g() { return from f } fn h() { return from main }",
    # One array is handed over while another is built.
    "local @a: i64[>..] build init @a as $a { } local @b: i64[>..] build init @b as $b { call keep() with @a !1 } "
    "build append @b as $c { local @d: i64[>..] build init @d as $d { } call keep() with @d !1 } return",
    # Functions without a body: one that returns where it may, one from which nothing does, and two that are not looked into.
    "fn main() { call g() !1 return } fn g() { call h() !1 return } declare fn h() return from { g, main }",
    "fn f() { local @x: i64 defer { call h(1:i64) !1 } call i() with @x !1 %v = load @x return } export declare fn h(%n: i64) declare fn i() with @x: i64 return from { }",
    "fn f() { call g() !1 return } declare fn g() return from { ? }",
    # Nothing leaves the caller, so the defer does not run here.
    "fn f() { local @x: i64 defer { %v = load @x } call g() !1 store @x, 1:i64 return } declare fn g() return from { }",
    "declare fn main() return from { }",
    # A result that is a local, an array of the caller's, and one that the function was handed.
    "fn f(%c: bool) with own @a: i64[>..], @b: i64[>..] -> i64[>..] { local @c: i64[>..] build init @c as $c { } if %c { return { build result 0 as $r { "
    "move $r, @a } } } if %c { return { build result 0 as $s { move $s, @b } } } return { build result 0 as $t { move $t, @c } } }",
    # What is never reached, in a loop.
    "loop { } loop { local @a: i64[>..] build init @a as $a { } defer { push @a, 1:i64 } } unreachable",
    # A second region for the same target, on the way out of the first.
    "local @a: i64[>..] block :l { build init @a as $a { write $a, 1:i64 if true { build init @a as $b { } break :l } } } "
    "%n = len @a return",
    "local @a: i64[>..] build init @a as $a { } block :l { build assign @a as $b { if true { build assign @a as $c { } "
    "break :l } } } %n = len @a return",
    "fn f() -> i64[>..] { return { block :l { build result 0 as $a { if true { build result 0 as $b { } break :l } } } } }",
    "fn f() -> i64[>..] { return { build result 0 as $a { if true { return { build result 0 as $b { } } } } } }",
    "fn f() -> i64[>..], i64 { return { build result 0 as $a { if true { return from two, 1:i64, true } } produce 1:i64 } }",
    # A value for the outer return, taken past an inner one.
    "fn f() -> i64[>..] { return { block :b { build result 0 as $a { if true { build result 0 as $b { block :c { return { "
    "build result 0 as $d { call list() into $b !1 break :c } } } } break :b } } } } }",
    "fn f() { return from both { if true { build result 0 as $a { } } else { build result 0 as $b { } } produce 1:i64 } }",
    "local @a: i64[>..] build init @a as $a { } local @b: i64[>..] build init @b as $b { } build append @b as $c { "
    "build assign @a as $d { } push @b, 1:i64 } return",
    # An append's array changes until something is built, or once it is not any more.
    "local @a: i64[>..] build init @a as $a { } scope { defer { push @a, 1:i64 } build append @a as $b { write $b, 1:i64 } } return",
    "local @a: i64[>..] build init @a as $a { } defer { push @a, 1:i64 } build append @a as $b { write $b, 1:i64 return } return",
    "local @a: i64[>..] build init @a as $a { } build append @a as $b { push @a, 1:i64 call list() into $b !1 } return",
    "local @a: i64[>..] build init @a as $a { } build append @a as $b { %n = len @a write $b, %n %m = len @a } return",
    # Contents, given on every way here.
    "local @a: i64 if true { store @a, 1:i64 } else { store @a, 2:i64 } %v = load @a return",
    "local @a: i64 if true { store @a, 1:i64 } else { return } %v = load @a return",
    "local @a: i64 loop :l { store @a, 1:i64 break :l } %v = load @a return",
    "local @a: i64 loop :l { if true { store @a, 1:i64 break :l } } %v = load @a return",
    "local @a: i64 %b = block :l -> bool { if true { store @a, 1:i64 break :l, true } store @a, 2:i64 produce false } "
    "%v = load @a return",
    "local @a: i64 %b = if true -> bool { store @a, 1:i64 produce true } else { call never() !1 unreachable } %v = load @a return",
    "count %i = 0:i64, 2:i64 { local @a: i64[>..] build init @a as $a { } call keep() with @a !1 } return",
    # A function that captures a variable may be what gives it its value.
    "local @a: i64 call hold() with @a !1 %v = load @a return",
    "local @a: i64 if true { store @a, 1:i64 } call hold() with @a !1 call hold() with @a !1 %v = load @a return",
    "local @a: i64[2] if true { call hold2() with @a !1 } build init @a as $a { write $a, 1:i64 write $a, 2:i64 } return",
    "fn f(%v: i64[2]) with @a: i64[2] { store @a, %v %w = load @a return }",
    # An array of a fixed size can be filled in parts.
    "local @a: i64[2] store @a[0:i64 < 2:i64], 1:i64 %r = ref @a[1:i64 < 2:i64] %s = slice @a, 0:i64, 1:i64, 2:i64 %v = load @a[0:i64 < 2:i64] return",
    # A return from in a called function after which the defer is right.
    "fn f() { local @x: i64 defer { %v = load @x } store @x, 1:i64 call g() !1 return } fn g() { return from f }",
    # A defer that runs where @a has contents, and where it has none, and has no need of it.
    "local @a: i64 block :b { defer { count %i = 0:i64, 1:i64 { } } if true { return } store @a, 1:i64 } %v = load @a return",
    # What is not reached.
    "call never() !1 unreachable",
    "loop { } unreachable",
    "scope { call never() !1 unreachable } unreachable",
    "defer { exit 1:i64 } if true { return } else { print as $t { return } } unreachable",
    # Regions for different results.
    "fn f() -> i64[>..], i64[>..] { return { build result 0 as $a { build result 1 as $b { write $a, 1:i64 } } } }",
    # What is never reached needs no contents.
    "local @a: i64 loop :l { } %v = load @a return",
    "%v = loop :l -> i64 { if true { continue :l } break :l, 1:i64 } return",
    # A defer finds what is there when it is written, and what it does itself.
    "local @a: i64 defer { store @a, 1:i64 %v = load @a } store @a, 2:i64 return",
    "local @a: i64 defer { %v = load @a } store @a, 1:i64 return",
    "local @a: i64 scope { defer { store @a, 1:i64 } } store @a, 2:i64 %v = load @a return",
    "loop :l { defer { loop :m { break :m } } break :l } return",
    'local @a: i64[>..] build init @a as $a { } scope { defer { %n = len @a } defer { abort "x" !1 } call keep() with @a !1 } return',
    # Values of a region that has only one way on.
    "print as $t { scope { %a = add 1:u8, 1:u8 } } %b = add %a, 1:u8 return",
    "local @a: i64[2] build init @a as $a { %v = add 1:u8, 1:u8 write $a, 1:i64 write $a, 2:i64 } %b = add %v, 1:u8 return",
    # Paths.
    "fn f() with @r: i64[2]& { for ref %x in @r.* { } return }",
    "fn f() with @s: i64[:] { for ref %x, %i in @s { } return }",
    "fn f(%r: i64[>..]&[2]&) { for %x in %r.*[1:i64 < 2:i64].* { } return }",
    "fn f(%r: i64[>..]&[>..]&) { for %x in %r.*[1:i64 < 2:i64].* { } return }",
    "fn f() with @s: i64[:] { for %x in @s { } return }",
    "fn f() with @r: i64[:][2]& { for %x in @r.*[1:i64 < 2:i64] { } return }",
    # What cannot abort needs no position.
    "%a = add 1:u8, 1:u8 %b = conv i64, %a %c = conv i16, %a %d = mod %b, %b %e = shl %b, %a return",
    # Deep nesting must not take long, and the innermost loop still has to be gone
    # through again.
    "".join(f"local @a{i}: i64 loop :l{i} {{ " for i in range(60))
    + "".join(f"store @a{i}, 1:i64 if true {{ break :l{i} }} }}" for i in reversed(range(60))) + " return",
    "".join(f"local @a{i}: i64 loop :l{i} {{ store @a{i}, 1:i64 " for i in range(60)) + "}" * 60 + " return",
    "fn f(%c: bool) { " + "".join(f"block :b{i} {{ defer {{ " for i in range(60)) + "".join(f"}} if %c {{ break :b{i} }} }}" for i in reversed(range(60)))
    + " return }",
    "".join("defer { " for _ in range(60)) + "}" * 60 + " return",
    # What a return from builds is its own, and the result of the return around it is still there after that.
    "mir fn f(%c: bool) -> i64[>..] { return { build result 0 as $r { write $r, 1:i64 } if %c { drop $r return from h { build result 0 as $s { "
     "write $s, 1:i64 } } left { leave } } drop $r exit 0:i64 } } fn h() -> i64[>..] { exit 0:i64 }",
    # Where nothing was written, or it was given up, nothing is behind the array.
    "mir fn f(%a: i64[>..]&, %c: bool) { build append %a.* as $b { if %c { write $b, 1:i64 drop $b } push %a.*, 2:i64 exit 0:i64 } unreachable }",
    # Nobody knows there that it was given up, but it was.
    "mir fn f(%p: i64[>..]&) { build assign %p.* as $a { if true { drop $a return } else { drop $a return } drop $a push %p.*, 1:i64 return } return }",
    # A line that has been given up is on no stack.
    "mir fn f() { print 0 as $t { drop $t call g() free 0 !1 return } return } fn g() { return }",
]
