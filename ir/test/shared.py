"""Modules with globals, exports and functions in C, as text, for run.py."""

# What a start gives G and L, and one that does.
STORES = "store init @::g, 1:i64 build init @::l as $l { write $l, 2:i64 }"
G, L = "global @::g: i64\n", "global @::l: i64[>..]\n"
STARTS = f"start fn start() uses @::g, @::l {{ {STORES} return }}\n"
GL = G + L + STARTS

# What cannot be read: the module's text after its head, the line of the mistake, and the message.
UNREADABLE = [
    ("global @g: i64\n", 3, "the name of a global has a :: in it, and @g has none"),
    ("global @::g: i64\nconst @::g: i64 = 1\n", 4, "@::g is already defined"),
    ("global @a::b::c: i64\n", 3, "expected a type, found :"),
    ("global let %x: i64\n", 3, "expected storage, found %x"),
    ("global @::g: i64& in %x\n", 3, "a global leads to others, or to text, and to nothing of a function"),
    ("global @::g: i64& in @x\n", 3, "a global leads to others, or to text, and to nothing of a function"),
    ("global @::g: i64& in @::h\n", 3, "there is no @::h"),
    ("const @::c: i64\n", 3, "expected '=', found the end of the line"),
    ("const @::c: i64[2] = [1]\n", 3, "expected ',', found ]"),
    ("const @::c: i64[2] = [1, 2, 3]\n", 3, "expected ']', found ,"),
    ("const @::c: i64[1] = 1\n", 3, "expected '[', found 1"),
    ("const @::c: u8 = 256\n", 3, "256 does not fit in u8"),
    ("const @::c: bool = 1\n", 3, "expected true or false, found 1"),
    ("const @::c: i64[>..] = []\n", 3, "there is no constant of type i64[>..]"),
    ("const @::c: i64 = true\n", 3, "expected a number, found true"),
    ("fn f() uses @::g { return }\n", 3, "there is no @::g"),
    ("global @::g: i64\nfn f() uses @g { return }\n", 4, "there is no @g"),
    ("global @::g: i64\nfn f() { %x = load @::g return }\n", 4, "unknown name @::g"),
    ("global @::g: i64\nfn f() uses @::g { local @::g: i64 return }\n", 4, "only a global has a :: in its name, as @::g has"),
    ("global @::g: i64\nfn f() uses @::g, @::g { return }\n", 4, "@::g is already defined in f"),
    ("extern fn f()\n", 3, "expected '=', found the end of the line"),
    ("export \"\" fn f() { return }\n", 3, "what it is called in C is not empty"),
    ("extern fn f() = f\n", 3, "expected what it is called in C, found f"),
    ("pure fn f() { return }\n", 3, "expected 'fn', found pure"),
    ("fn f() uses @: { return }\n", 3, "a name must follow @"),
    ("fn f() uses @::1 { return }\n", 3, "a name must follow @"),
]

# What the verifier says: the text, the operation where it is found, or "" for the function, or None for the module, and what.
WRONG = [
    # A module's.
    (G + "fn f() { return }\n", None, "nothing gives the globals their contents"),
    ("start fn a() { return }\nstart fn b() { return }\n", "", "a is what the program does before main already"),
    *((f"{how}start fn a({takes}){gives} {{ {ends} }}\n", "", "what the program does before main has a body, takes nothing, gives nothing, and is not called")
      for how, takes, gives, ends in (("", "%x: i64", "", "return"), ("", "", " -> i64", "return 1:i64"), ("export ", "", "", "return"))),
    ("start fn main() { return }\n", "", "what the program does before main has a body, takes nothing, gives nothing, and is not called"),
    ("start fn a() with @x: i64 { return }\n", "", "what the program does before main has a body, takes nothing, gives nothing, and is not called"),
    ("start fn a() { return }\nfn f() { call a() !1 return }\n", "call a() !1", "a is what the program does before main"),
    # Where a global leads.
    ("global @::g: i64& in @::h\nglobal @::h: bool\n" + "start fn start() uses @::g, @::h { exit 0:i64 }\n", None, "@::g cannot lead into @::h, which is a bool"),
    ("global @::g: i64 in @::g\nstart fn start() { exit 0:i64 }\n", None, "@::g has roots, but leads nowhere"),
    # Constants.
    ("const @::c: i64 = 1\nfn f() uses @::c { store @::c, 2:i64 return }\n", "store @::c, 2:i64", "@::c is a constant"),
    ("const @::c: i64[2] = [1, 2]\nfn f() uses @::c { store @::c[0:i64 < 2:i64], 2:i64 return }\n", "store @::c[0:i64 < 2:i64], 2:i64", "@::c is a constant"),
    ("const @::c: i64 = 1\nstart fn start() uses @::c { store init @::c, 2:i64 return }\n", "store init @::c, 2:i64", "@::c is a constant, and has its contents"),
    # A let.
    ("global let @::g: i64\nstart fn start() uses @::g { store init @::g, 1:i64 return }\nfn f() uses @::g { store @::g, 2:i64 return }\n", "store @::g, 2:i64", "@::g is a let, which has a value"),
    ("global let @::l: i64[>..]\nstart fn start() uses @::l { build init @::l as $l { } return }\nfn f() uses @::l { build assign @::l as $l { } return }\n", "build assign @::l as $l", "@::l is a let, which has a value"),
    # Only the start gives contents, once, and in order.
    (GL + "fn f() uses @::g { store init @::g, 2:i64 return }\n", "store init @::g, 2:i64", "@::g gets its contents before main"),
    (GL + "fn f() uses @::l { build init @::l as $l { } return }\n", "build init @::l as $l", "@::l gets its contents before main"),
    (GL + "fn f() { local @x: i64 store init @x, 2:i64 return }\n", "store init @x, 2:i64", "it gives a global its contents, and this is none"),
    (G + "start fn start() uses @::g { store init @::g, true return }\n", "store init @::g, true", "what is stored is a bool, not an i64"),
    (L + "start fn start() uses @::l { local @x: i64[>..] build init @x as $x { } %x = ref @x store init @::l, %x return }\n", "store init @::l, %x", "an i64[>..] is not stored, but built"),
    (G + "start fn start() uses @::g { store init @::g, 1:i64 store init @::g, 1:i64 return }\n", "store init @::g, 1:i64", "@::g has contents already"),
    (G + "start fn start() uses @::g { loop { store init @::g, 1:i64 } unreachable }\n", "store init @::g, 1:i64", "@::g has contents already, on some of the ways here"),
    (G + "start fn start() uses @::g { store @::g, 1:i64 exit 0:i64 }\n", "store @::g, 1:i64", "@::g has no contents yet"),
    (G + "start fn start() uses @::g { %x = load @::g exit 0:i64 }\n", "%x = load @::g", "@::g has no contents yet"),
    (G + "start fn start() uses @::g { %x = ref @::g exit 0:i64 }\n", "%x = ref @::g", "@::g has no contents yet"),
    (L + "start fn start() uses @::l { %n = len @::l exit %n }\n", "%n = len @::l", "@::l has no contents yet"),
    # Nor is the start left by what it calls.
    (G + "start fn start() uses @::g { call f() !1 store init @::g, 1:i64 return }\nfn f() { return from start }\n", "return from start", "what the program does before main is left by nothing else"),
    (G + "start fn start() uses @::g { defer { store init @::g, 1:i64 } return }\n", "return", "@::g has got no contents"),
    # A function in C returns.
    ("extern fn c() = \"c\"\nfn f() { local @x: i64 call c() !1 %v = load @x return }\n", "%v = load @x", "@x has no contents yet"),
    (G + "start fn start() uses @::g { if true { store init @::g, 1:i64 } return }\n", "return", "@::g has got no contents"),
    (G + "start fn start() { return }\n", "return", "@::g has got no contents"),
    (G + L + "start fn start() uses @::g, @::l { build init @::l as $l { } store init @::g, 1:i64 return }\n", "build init @::l as $l", "@::g comes before @::l, and has no contents yet"),
    (L + G + "start fn start() uses @::g, @::l { store init @::g, 1:i64 build init @::l as $l { } return }\n", "store init @::g, 1:i64", "@::l comes before @::g, and has no contents yet"),
    # Nor is it named by what is called.
    (G + "start fn start() uses @::g { if true { store init @::g, 1:i64 } call g() !1 exit 0:i64 }\nfn g() uses @::g { %g = load @::g return }\n", "call g() !1", "g uses @::g, which has no contents yet"),
    (G + "start fn start() uses @::g { %g = call g() !1 store init @::g, %g return }\nfn g() -> i64 uses @::g { %g = load @::g return %g }\n", "%g = call g() !1", "g uses @::g, which has no contents yet"),
    # A function says what it and the others that it calls have to do with.
    (GL + "fn f() { call g() !1 return }\nfn g() uses @::g { store @::g, 2:i64 return }\n", "call g() !1", "g uses @::g, and f does not say so"),
    (GL + "fn f() uses @::g { call hold() with @::g !1 return }\n", "call hold() with @::g !1", "@::g is a global, which is not handed over"),
    # While an array is assigned to, nothing that is called has to do with it.
    (GL + "fn f() uses @::l { build assign @::l as $l { call g() !1 } return }\nfn g() uses @::l { %n = len @::l return }\n", "call g() !1", "it uses the array that is being assigned to"),
    # Where the program is entered, no other function is running.
    (G + "start fn start() uses @::g { call f() !1 store init @::g, 1:i64 return }\nfn f() { return from main }\nfn main() { return }\n", "call f() !1", "it may return from main, which is not running"),
    ("export \"x\" fn x() { call f() !1 return }\nfn f() { return from main }\nfn main() { return }\n", "call f() !1", "it may return from main, which is not running"),
    # C.
    ("extern fn main() = \"mm\"\n", "", "main is not in C"),
    (GL + "extern fn c() uses @::g = \"c\"\n", "", "it is in C, which knows of no global"),
    (GL + "extern fn c() reaches @::g = \"c\"\n", "", "it is in C, which knows of no global"),
    ("export \"main\" fn f() { return }\n", "", "its name in C is not one that it can have"),
    *((f"export \"{name}\" fn f() {{ return }}\n", "", "its name in C is not one that it can have") for name in ("goose_init", "goose_exit", "gs_f", "_f", "int", "a.b", "f#2", "bool")),
    *((f"extern fn f() = \"{name}\"\n", "", "its name in C is not one that it can have") for name in ("while", "_Bool")),
    *((f"extern fn f(%x: i32) -> i32 = \"f\"\nextern fn g({takes}){gives} = \"f\"\n", "", "f is the same in C, and has other types") for takes, gives in (("%x: i64", " -> i32"), ("%x: i32", ""), ("", " -> i32"), ("%x: i32, %y: i32", " -> i32"))),
    ("export \"f\" fn f() { return }\nexport \"f\" fn g() { return }\n", "", "f has the same name in C"),
    ("export \"f\" fn f() { return }\nextern fn g() = \"f\"\n", "", "f has the same name in C"),
    *((text, "", "C takes and gives integers and booleans, and gives at most one") for text in (
        "export \"f\" fn f(%x: i64&) { return }\n", "export \"f\" fn f() -> i64, i64 { return 1:i64, 2:i64 }\n", "extern fn f(%x: i64[:]) = \"f\"\n", "extern fn f() -> i64[2] = \"f\"\n",
        "extern fn f() with @x: i64 = \"f\"\n")),
    ("export \"f\" fn f() -> i64[>..] { return { build result 0 as $r { } } }\n", "", "C takes and gives integers and booleans, and gives at most one"),
]

# Nothing is wrong with these.
RIGHT = [
    GL + "fn f() uses @::g, @::l { %g = load @::g push @::l, %g store @::g, 2:i64 build assign @::l as $l { } return }\n",
    # In branches, and with what never gets there.
    G + "start fn start() uses @::g { if true { store init @::g, 1:i64 } else { store init @::g, 2:i64 } return }\n",
    G + L + "start fn start() uses @::g, @::l { if true { exit 1:i64 } else { store init @::g, 2:i64 } build init @::l as $l { } return }\n",
    G + "start fn start() { exit 0:i64 }\n",
    G + "start fn start() { loop { } unreachable }\n",
    # A constant is there from the beginning, and has its turn at once if it is the first.
    "const @::c: i64 = -5\n" + G + "const @::d: u8[2][2] = [[1, 2], [3, 255]]\nstart fn start() uses @::c, @::g, @::d { %c = load @::c store init @::g, %c %d = load @::d[1:i64 < 2:i64][1:i64 < 2:i64] return }\n",
    "const @::c: bool[0] = []\nconst @m::c: u64 = 18446744073709551615\nfn f() uses @::c { return }\n",
    # A let is changed further in.
    "global let @::g: i64[2]\nstart fn start() uses @::g { build init @::g as $g { write $g, 1:i64 write $g, 2:i64 } return }\nfn f() uses @::g { store @::g[0:i64 < 2:i64], 5:i64 return }\n",
    # One leads to another that comes later.
    "global @::r: i64& in @::a | in @::b\nglobal @::a: i64\nglobal @::b: i64[>..]\nglobal @::s: u8[:] static\nstart fn start() { exit 0:i64 }\n",
    "extern fn f(%x: u8) -> bool = \"f\"\nextern pure fn g(%x: u8) -> bool = \"f\"\nfn h() { %x = call f(1:u8) !1 %y = call g(1:u8) !1 return }\n",
    "extern fn f() = \"_exit\"\n",
    "export \"f\" fn f(%x: u8, %y: bool) -> i16 { return -1:i16 }\n",
    # One that calls itself uses what it uses.
    "const @::c: i64 = 1\nfn f() uses @::c { %c = load @::c call f() !1 return }\n",
    G + "start fn start() { exit 0:i64 }\ndeclare fn d() uses @::g\nfn f() uses @::g { call d() !1 return }\n",
]

# What main does, or the module, and what it prints. How it ends, if not well.
SHOW = "print as $s { render $s, @::l render $s, %g } return"
RESULTS = [
    (GL + f"fn main() uses @::g, @::l {{ %g = load @::g {SHOW} }}\n", "[2]1\n", None),
    # What a function that is called changes is not what was loaded, and what is there afterwards is.
    (GL + f"fn main() uses @::g, @::l {{ %g = load @::g call f() !7 %h = load @::g print as $s {{ render $s, %g render $s, %h render $s, @::l }} return }}\n"
     "fn f() uses @::g, @::l { store @::g, 5:i64 push @::l, 6:i64 return }\n", "15[2, 6]\n", None),
    # By way of a reference alone.
    (GL + "fn main() uses @::g, @::l { %r = ref @::g %l = ref @::l call f(%r, %l) !7 %g = load @::g " + SHOW + " }\n"
     "fn f(%r: i64&, %l: i64[>..]&) reaches @::g, @::l { store %r.*, 7:i64 push %l.*, 8:i64 return }\n", "[2, 8]7\n", None),
    # And of one that is in a global.
    (GL.replace(STARTS, "") + f"global @::r: i64& in @::g\nstart fn start() uses @::g, @::l, @::r {{ {STORES} %r = ref @::g store init @::r, %r return }}\n"
     "fn main() uses @::g, @::l, @::r { call f() !7 %g = load @::g " + SHOW + " }\nfn f() uses @::r reaches @::g { %r = load @::r store %r.*, 9:i64 return }\n", "[2]9\n", None),
    # An array goes on to the end of its stack, whatever else goes on elsewhere meanwhile.
    (GL + "fn main() uses @::g, @::l { local @x: i64[>..] build init @x as $x { write $x, 1:i64 push @::l, 3:i64 write $x, 4:i64 } build append @::l as $l { push @x, 5:i64 write $l, 6:i64 } "
     "print as $s { render $s, @x render $s, @::l } return }\n", "[1, 4, 5][2, 3, 6]\n", None),
    # A result comes from a global, and goes to one.
    (GL + "fn main() uses @::g, @::l { build assign @::l as $l { call f() into $l !7 } %g = load @::g " + SHOW + " }\n"
     "fn f() -> i64[>..] uses @::g { return { build result 0 as $r { write $r, 1:i64 store @::g, 4:i64 write $r, 2:i64 } } }\n", "[1, 2]4\n", None),
    # The program ends before main.
    (G + "start fn start() { print as $s { render $s, \"no\" } exit 3:i64 }\nfn main() { print as $s { render $s, \"main\" } return }\n", "no\n", 3),
    (G + "start fn start() { check.assert false !7 exit 3:i64 }\nfn main() { return }\n", "", "goose runtime error: assert failed (a.goose:7)"),
    # A failure in a library is said to be where main called it, or what comes before main, and no further out.
    (G + "start fn start() uses @::g { call f() !7 store init @::g, 1:i64 return }\nfn f() { check.assert false !1:3 return }\nfn main() { return }\n", "", "goose runtime error: assert failed (a.goose:7)"),
    # C knows nothing of where a call is, neither of one that it does nor of the start.
    ("export \"zz_get\" fn get(%i: i64) -> i64 { check.bounds %i, 9:i64 !1:3 return %i }\n"
     "fn main() { %v = call get(1:i64) !4 print as $s { render $s, %v } return }\n", "1\n", None),
    (G + "start fn start() uses @::g { %n = call three() !1:4 check.bounds %n, 9:i64 !1:3 store init @::g, %n return }\nfn three() -> i64 { return 3:i64 }\n"
     "fn main() uses @::g { %g = load @::g print as $s { render $s, %g } return }\n", "3\n", None),
    # Results that depend on both globals that they go to.
    (GL.replace("i64[>..]", "i64[40]").replace("global @::g: i64\n", "global @::g: i64[40]\n").replace(STARTS, "") +
     "start fn start() uses @::g, @::l { build init @::g as $g { count %i = 0:i64, 40:i64 { write $g, 1:i64 } } build init @::l as $l { count %j = 0:i64, 40:i64 { write $l, 2:i64 } } return }\n"
     "fn main() uses @::g, @::l { %v, %w = call swapped() !4 store @::g, %v store @::l, %w %g = load @::g[0:i64 < 40:i64] %l = load @::l[39:i64 < 40:i64] print as $s { render $s, %g render $s, %l } return }\n"
     "fn swapped() -> i64[40], i64[40] uses @::g, @::l { %v = load @::l %w = load @::g return %v, %w }\n", "21\n", None),
    # What is returned by its name stays, though a call after it gets to the array by a reference that a global has.
    ("global @::rs: i64[>..]&[>..]\nstart fn start() uses @::rs { build init @::rs as $r { } return }\n"
     "fn main() uses @::rs { local @m: i64[>..] build init @m as $m { %n = call f() into $m !1 print as $t { render $t, %n } } print as $s { render $s, @m } return }\n"
     "fn f() -> i64[>..], i64 uses @::rs { local @o: i64[>..] build init @o as $o { write $o, 1:i64 } %r = ref @o push @::rs, %r return { build result 0 as $q { move $q, @o } %n = call g() !2 produce %n } }\n"
     "fn g() -> i64 uses @::rs { %p = load @::rs[0:i64 < 1:i64] push %p.*, 9:i64 return 5:i64 }\n", "5\n[1]\n", None),
    # A constant, which is there before all others.
    (G + "const @::c: i64 = 5\nstart fn start() uses @::g, @::c { %c = load @::c store init @::g, %c return }\n"
     "fn main() uses @::g { %g = load @::g print as $s { render $s, %g } return }\n", "5\n", None),
    ("const @::c: u8[2][2] = [[1, 2], [3, 255]]\nconst @::t: u8[3] = [97, 98, 99]\nconst @::n: i64 = -9223372036854775808\n"
     "fn main() uses @::c, @::t, @::n { %n = load @::n %c = load @::c[1:i64 < 2:i64][1:i64 < 2:i64] %t = slice @::t, 1:i64, 3:i64, 3:i64 print as $s { render $s, %n render $s, %c render $s, %t } return }\n",
     "-9223372036854775808255bc\n", None),
]

# What only shows as it runs: the module, the operation, and what is wrong.
MISTAKES = [
    ("const @::c: i64 = 1\nfn main() uses @::c { %r = ref @::c call f(%r) !7 return }\nfn f(%r: i64&) reaches @::c { store %r.*, 2:i64 return }\n", "store %r.*, 2:i64", "@::c is a constant"),
]
# What the functions of a whole program do not say, though they get there.
REACHES = [
    (GL + "fn main() uses @::g { %r = ref @::g call f(%r) !7 return }\nfn f(%r: i64&) { store %r.*, 2:i64 return }\n", "", "it does not say that it reaches @::g"),
    (GL + "fn main() uses @::g { %r = ref @::g call f(%r) !7 return }\nfn f(%r: i64&) { %x = load %r.* return }\n", "", "it does not say that it reaches @::g"),
    (GL + "fn main() uses @::g { %r = ref @::g call f(%r) !7 return }\nfn f(%r: i64&) { call g(%r) !7 return }\nfn g(%r: i64&) reaches @::g { store %r.*, 2:i64 return }\n", "", "it does not say that it reaches @::g"),
    # What is done by one that does not come back.
    (GL + "fn main() uses @::g { %r = ref @::g call f(%r) !7 return }\nfn f(%r: i64&) { call g(%r) !7 return }\nfn g(%r: i64&) reaches @::g { %x = load %r.* exit %x }\n", "", "it does not say that it reaches @::g"),
    # C can call main once more, after something else.
    ("global @::a: i64\nglobal @::b: i64\nglobal @::p: i64& in @::a | in @::b\nstart fn start() uses @::a, @::b, @::p { store init @::a, 1:i64 store init @::b, 2:i64 %a = ref @::a store init @::p, %a return }\n"
     "export \"again\" fn main() uses @::p reaches @::a { %p = load @::p %v = load %p.* return }\nexport \"turn\" fn turn() uses @::b, @::p { %b = ref @::b store @::p, %b return }\n", "", "it does not say that it reaches @::b"),
]

# A program that C calls. main comes first, if there is one, and what a call gives is printed.
CALLED = (GL + "fn main() { print as $s { render $s, \"main\" } return }\nexport \"c_f\" fn f(%x: u8, %y: bool) -> i64 uses @::g { %g = load @::g %w = conv i64, %x %n = add %g, %w !7 "
          "store @::g, %n if %y { return %n } return -1:i64 }\nexport \"h\" fn h() uses @::l { %n = len @::l push @::l, %n %e = eq %n, 3:i64 if %e { exit 5:i64 } return }\n")
# The calls, what is printed, how it ends, and what is said.
CALLS = [
    (["c_f(2,1)"], "main\n3\n", 0, ""),
    (["c_f(255, 1)", "c_f(0,1)", "c_f( 1, 0)", "c_f(0, 1)"], "main\n256\n256\n-1\n257\n", 0, ""),
    (["h()", "h()", "h()", "c_f(1, 1)"], "main\n", 5, ""),
    *((["h()", call], "", 2, f"no such call: {call}\n") for call in ("f(1, 1)", "c_f", "c_f(1)", "c_f(1, 1, 1)", "c_f(1, x)", "c_f(1 1)", "c_f(1, 1) ", "c_f(1, 1,)", "c_f(, 1)", "c_f(1, 1)x)", "h()h()", "h(1)", "c_f(256, 1)", "c_f(-1, 1)", "c_f(1, 2)", "c_f(18446744073709551617, 1)", "h(", "no()", "main()", "start()", "", "18446744073709551616()")),
]
