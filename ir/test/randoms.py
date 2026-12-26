"""Random programs for compare.py, of what the translation to HIR covers.

    python randoms.py SEED [--brings] [--shared]

prints one. A seed gives the same program with the same version of Python. They
print what they have changed, and mostly end by themselves; some fail on the way,
which is as good. The checker refuses about one in four, since what may be used
where is only roughly known here.

What a program is made of: integers, bool and constant text, arrays of a fixed size
and those that grow or shrink, references, slices, blocks, ifs, matches and loops
that give values, functions in functions, recursion, blocks passed to functions,
defers, and every way out of all of these. A few functions are plain: they have only
integers and bool, or besides these references, slices, and arrays that they do not make
longer or shorter themselves, or arrays that they do. So have those in them, and they call
only each other and some of the library. With --shared, the variables that a function has
at first are globals instead, in main and in about half of the others, and what some of the
functions give is what other globals begin with. To cover more of the language, add to the
types, to `value`, `place` or `view`, or a method to STATEMENTS. A fault only shows
if what is evaluated in the wrong order also acts on the same variable: see `acting`.
"""
import random
import sys

# Functions that hand on references and slices, and that take blocks.
LIBRARY = """\
fn pick(xs: i64[>..]&, i: i64) -> i64& { return xs[i]; }
fn first(xs: i64[:]) -> i64& { return xs[0]; }
fn either(a: i64&, b: i64&, c: bool) -> i64& { return if c { a } else { b }; }
fn part(xs: i64[:], k: i64) -> i64[:] { return xs[k & 1..]; }
fn add(r: i64&, v: i64) { r += v & 15; }
fn fill(xs: i64[:], v: i64) { for &x in xs { x = v; } }
fn both(xs: i64[>..]&) -> i64&, i64[:] { return xs[0], xs[..]; }
fn two(n: i64) -> i64[>..], i64 { defer print("two"); return [n, 2], n + 1; }
fn each<F>(xs: i64[:]) { for x in xs { defer print("next"); F(x); } }
fn every<F>(xs: i64[:]) { for &x in xs { F(x); } }
fn times<F>(n: i64) { defer print("times"); for i in n { F(i); } }
fn apply<F>(a: i64) -> i64 { var k = a; defer { k++; print("apply ", k); } return F(k) - k; }
fn deep<F>(n: i64) -> i64 { return apply(n) { k => F(k) + 1 }; }
fn made<F>(k: i64) -> i64[>..] { var o: i64[>..] = [k]; o.append(F(k)); o.push(o.len); return o; }
fn direct<F>(k: i64) -> i64[>..] { defer print("direct"); return F(k); }
fn onto<F>(xs: i64[>..]&) -> i64 { F(xs); defer xs.push(77); F(xs); return xs.len; }
fn paired(xs: i64[>..]&, ys: i64[>..]&) -> i64 { xs.push(ys.len); ys.push(xs.len); return xs[0] + ys[ys.len - 1]; }
fn larger(rows: i64&[2], r: i64&) -> i64& { var best .= rows[0]; r += 1; if rows[1] > best { best .= rows[1]; } return best; }
fn held(a: i64&, b: i64&, c: i64&) -> i64 { let rows: i64&[2] = [a, b]; let r .= larger(rows, c); r -= 2; return a + b; }
fn narrow<F>() -> u8 { let v = F(); return v; }
fn wide<F>() -> i64 { return F(); }
fn say(n: i64, k: bool) -> i64 { print("say ", n, " ", k); return n ^ 1; }
fn stacked(n: i64) -> i64 { var xs: i64[>..] = [n, 1]; xs.push(xs.len + (n & 7)); return xs[2]; }
fn parted(n: i64, k: u8) -> i64, u8 { let xs = [n, n + 1]; return xs[1], k + 1; }
fn more(xs: i64[>..]&, v: i64) -> i64 { if xs.len < 12 { xs.push(v); } return xs.len; }
fn fresh(xs: i64[>..]&, v: i64) -> i64& { return if xs.len < 12 { xs.push(v) } else { xs[v & 7] }; }
fn large(a: i64[33], var b: i64[33], k: i64) -> i64[33] { b[k & 31] += a[k & 15]; b[32] = k; return b; }
fn upto(n: i64) -> i64[>..] { let v: i64[>..] = [n]; for i in n & 3 { v.push(i); } return copy(v); }
fn halves(xs: i64[:], var ys: i64[>..]) -> i64[>..], i64 { ys.append(xs[..xs.len / 2]); return copy(ys), ys.len; }
fn shown<F>(xs: i64[:]) -> bool { let v: i64[:] = F(xs); defer print(v); return v.len > 1; }
"""
# Those with a block: what they take, what the block takes and gives, and what they give.
WITHBLOCK = [
    ("each", "i64[:]", "i64", None, None), ("every", "i64[:]", "i64&", None, None), ("times", "small", "i64", None, None),
    ("apply", "i64", "i64", "i64", "i64"), ("deep", "i64", "i64", "i64", "i64"), ("made", "i64", "i64", "i64[>..]", "i64[>..]"),
    ("direct", "i64", "i64", "i64[>..]", "i64[>..]"), ("onto", "i64[>..]&", "i64[>..]&", None, "i64"),
    ("shown", "i64[:]", "i64[:]", "i64[:]", "bool"), ("narrow", None, None, "u8", "u8"), ("wide", None, None, "i32", "i64"),
]
# The others that can be called like those in the program: what they take and give,
# and whether they can leave their caller.
OTHERS = [
    ("two", ["i64"], "i64[>..], i64", False), ("both", ["i64[>..]&"], "i64&, i64[:]", False),
    ("paired", ["i64[>..]&", "i64[>..]&"], "i64", False), ("held", ["i64&", "i64&", "i64&"], "i64", False),
    ("add", ["i64&", "i64"], None, False), ("fill", ["i64[:]", "i64"], None, False),
]
# Those of them that plain functions call.
PLAIN = [("say", ["i64", "bool"], "i64", False), ("stacked", ["i64"], "i64", False), ("parted", ["i64", "u8"], "i64, u8", False)]
READING = OTHERS[1:] + [
    ("more", ["i64[>..]&", "i64"], "i64", False), ("fresh", ["i64[>..]&", "i64"], "i64&", False), ("large", ["i64[33]", "i64[33]", "i64"], "i64[33]", False),
    ("pick", ["i64[>..]&", "small"], "i64&", False), ("larger", ["i64&[2]", "i64&"], "i64&", False)]
OWNING = [("upto", ["i64"], "i64[>..]", False), ("halves", ["i64[:]", "i64[>..]"], "i64[>..], i64", False)]
INTEGERS = {f"{s}{b}": ((0, (1 << b) - 1) if s == "u" else (-(1 << b - 1), (1 << b - 1) - 1)) for s in "iu" for b in (8, 16, 32, 64)}
FIXED = ["i64[3]", "i64[3]", "i64[2]", "u8[2]", "bool[2]", "i64[2][2]", "i64[2][2]"]
GROWING = ["i64[>..]", "i64[>..]", "i64[>..]", "i64[>..<]", "u8[>..]", "i64[2][>..]"]
TEXT = "const u8[:]"


def split(t):
    """The type of an array's or slice's elements, and how many there are, if that is fixed."""
    i = t.rindex("[")
    return t[:i], int(t[i + 1:-1]) if t[i + 1:-1].isdigit() else None


class Program:
    # Each gives a statement, or None where it cannot. The numbers are how often it is tried.
    STATEMENTS = {
        "declare": 9, "assign": 7, "show": 6, "grow": 6, "shrink": 3, "conditional": 5, "loop_range": 3, "loop_array": 4,
        "loop_while": 1, "block": 2, "defer": 4, "with_block": 4, "refer": 4, "rebind": 2, "function": 2, "results": 2,
        "calls": 3, "leaves": 1, "checks": 1,
    }
    PLAIN = ["declare", "assign", "show", "conditional", "loop_range", "loop_while", "block", "function", "results", "calls", "leaves", "checks"]
    READING = PLAIN + ["loop_array", "refer", "rebind"]
    OWNING = READING + ["grow", "shrink"]

    def __init__(self, seed, brings, shared):
        self.r = random.Random(seed)
        self.brings = brings
        self.shared = random.Random(seed) if shared else None
        self.names = 0
        self.scopes = []            # What each block has: name -> (type, whether it can be assigned to).
        self.functions = OTHERS + PLAIN     # What can be called here.
        self.plain = 0              # Of the function that is being made: 1 with integers and bool, 2 with arrays, too, 3 with its own that grow.
        self.breaks = []            # What a break can leave: the type that it gives, and whether it is a loop.
        self.returns = []           # What a return can leave: " from f" or nothing, and the type that it gives.
        self.current = None         # The function that is being made.
        self.far = False            # Whether the function that is being made can leave its caller.
        self.lasting = set()        # References and slices that the function was handed.
        self.deferring = 0
        self.named = None           # The variable that is about to be used, and its type.

    # ---- Names and choices

    def name(self, letter):
        self.names += 1
        return f"{letter}{self.names}"

    def chance(self, p):
        return self.r.random() < p

    def type(self):
        if self.plain == 1:
            return self.r.choice(["i64"] * 5 + ["bool"] * 3 + list(INTEGERS))
        if self.plain:
            return self.r.choice(self.r.choice([["i64"] * 3 + ["bool", "u8", "i32", "u64"], FIXED + ["i64[33]"], FIXED + ["i64[33]", TEXT]] + [GROWING] * 2 * (self.plain == 3)))
        return self.r.choice(self.r.choice([["i64"] * 3 + ["bool", "u8", "i32", "u64"], FIXED, GROWING, FIXED + GROWING + [TEXT] * 3]))

    def variables(self, fits, assigned=False):
        return [(n, t) for scope in self.scopes for n, (t, var) in scope.items() if fits(t) and (var or not assigned)]

    def one(self, known):
        """One of these variables: often one of the first, so that much is done with a few."""
        return self.r.choice(known[:2] if self.chance(0.4) else known)

    def of(self, *types):
        return lambda t: t in types

    def any(self, options, *args):
        """What the first of the options gives that can be, in random order."""
        for option in self.r.sample(options, len(options)):
            text = option(*args)
            if text:
                return text

    # ---- Values

    def value(self, t, d):
        """An expression of exactly this type, or one for each of several."""
        if t[0] == "=":
            return t[1:]
        if ", " in t:
            return ", ".join(self.value(u, d) for u in t.split(", "))
        if t.endswith("&"):
            return self.place(t[:-1], d)
        if t.endswith("[:]") and t != TEXT:
            return self.view(d)
        if t == "small":
            return str(self.r.randint(0, 3))
        if d > 0 and self.named and self.chance(0.25):
            return self.acting(t, d)
        known = [n if "[>" not in t else f"copy({n})" for n, _ in self.variables(self.of(t, t + "&"))]
        if known and self.chance(0.35 if d > 0 else 0.8):
            return self.one(known)
        if d > 0 and self.chance(0.4):
            return self.any([self.call, self.construct] + [self.passing] * (not self.plain), t, d)
        if t == TEXT:
            return self.r.choice(['"ab"', '"c\\n"', '""', '"def"[1..]'])
        if t.endswith("]"):
            return self.array(t, d)
        element = self.element(t, d) if self.chance(0.3) else None
        if element or d <= 0:
            return element or self.constant(t)
        return self.truth(d) if t == "bool" else self.number(t, d)

    def given(self, t, d):
        """The same where the type is known: an integer can have a smaller one, and becomes the wider."""
        if t in INTEGERS and self.chance(0.2):
            t = self.r.choice([u for u in INTEGERS if INTEGERS[u][0] >= INTEGERS[t][0] and INTEGERS[u][1] <= INTEGERS[t][1]])
        return self.value(t, d)

    def acting(self, t, d):
        """A value, once something was done to the variable that is about to be used."""
        (n, u), self.named = self.named, None
        u = u.rstrip("&")
        action = None
        if u in INTEGERS:
            action = self.r.choice([f"{n} ^= 3;", f"{n} = {self.constant(u)};"])
        elif u == "i64[:]":
            action = f"{n} = {self.r.choice(['g1[..1]', 'f1[1..]'])};"
        elif "[>" in u and self.plain and (self.plain < 3 or self.chance(0.3)):
            action = f"more({n}, {self.value('i64', 0)});" if u == "i64[>..]" else f"{n}[0] = {self.value(split(u)[0], 0)};"
        elif "[>" in u:
            action = self.r.choice([f"{n}.push({self.value(split(u)[0], 0)});", f"{n}[0] = {self.value(split(u)[0], 0)};"]
                                   + ([f"{n}.clear();"] if self.shrinks(n, u) else []))
        elif "[" in u and u != TEXT:
            action = f"{n}[1] = {self.value(split(u)[0], 0)};"
        return f"({{ {action or ''}{self.body(1, lambda: self.value(t, d - 1), 0 if action else 1)} }})"

    def using(self, n, t, make):
        """What `make` gives, which is evaluated after the variable was named, or before."""
        before, self.named = self.named, (n, t) if (n, t) in self.variables(lambda u: True, True) else None
        text = make()
        self.named = before
        return text

    def constant(self, t):
        if t == "bool":
            return self.r.choice(["true", "false"])
        low, high = INTEGERS[t]
        v = self.r.randint(max(low, -3), 9) if self.chance(0.9) else self.r.choice([low + 1, high, high // 2])
        return f"({v} as {t})" if t != "i64" else f"({v})" if v < 0 else str(v)

    def number(self, t, d):
        def value(u=t):
            return self.value(u, d - 1)
        return self.any([lambda: f"({value()} {self.r.choice('+-*&|^')} {value()})"] * 6 + [
            lambda: f"({value()} {self.r.choice('/%')} {value()})",
            lambda: f"({value()} {self.r.choice(['<<', '>>'])} ({value(self.integer())} & 7))",
            lambda: f"(-{value()})" if t[0] == "i" else f"(~{value()})",
            lambda: f"({value(self.integer())} {self.r.choice(['as!', 'as!', 'as'])} {t})", lambda: self.beside(t, d),
            lambda: t == "i64" and self.length(), lambda: t == "i64" and self.popped(d)])

    def beside(self, t, d):
        """A variable, and beside it a value that may act on it."""
        known = self.variables(self.of(t, t + "&"), True)
        if known:
            n, u = self.one(known)
            sides = [n, self.using(n, u, lambda: self.value(t, d - 1))]
            return f"({sides[0]} {self.r.choice('+-^')} {sides[1]})" if self.chance(0.7) else f"({sides[1]} - {sides[0]})"

    def truth(self, d):
        def pair(make, signs, *args):
            return f"({make(*args)} {self.r.choice(signs)} {make(*args)})"
        equal = ["==", "!="]
        return self.any([
            lambda: pair(self.value, equal, self.r.choice([self.integer(), "i64"] + ["i64[2]", "i64[3]", TEXT] * (self.plain != 1)), d - 1),
            lambda: pair(self.value, ["<", "<=", ">", ">="], self.integer(), d - 1),
            lambda: pair(self.value, ["&&", "||"], "bool", d - 1), lambda: f"!{self.value('bool', d - 1)}"] + [
            lambda: pair(self.view, equal, d - 1), lambda: pair(self.place, [".==", ".!="], "i64", 0)] * (self.plain != 1))

    def integer(self):
        return self.r.choice(list(INTEGERS))

    def length(self):
        known = self.variables(lambda t: "[" in t)
        return self.r.choice(known)[0] + ".len" if known else None

    def popped(self, d):
        n = self.shrinking()
        return n and f"(if {n}.len > 0 {{ {n}.pop() }} else {{ {self.value('i64', d - 1)} }})"

    def index(self, n, t, d):
        _, count = split(t.rstrip("&"))
        if self.chance(0.05):
            return self.value("i64", d - 1)     # Which may be out of range.
        if d > 0 and self.chance(0.1):
            return self.using(n, t, lambda: f"({self.value('i64', d - 1)} & 1)")
        if count:
            return self.r.choice([str(self.r.randrange(count)), f"({self.value('i64', d - 1)} & 1)"])
        return self.r.choice(["0", f"{n}.len - 1", f"{n}.len - 1", f"({self.value(self.integer(), d - 1)} & 1)"])

    def element(self, t, d, assigned=False):
        known = self.variables(lambda u: "[" in u and split(u.rstrip("&"))[0] == t, assigned)
        if not known:
            return None
        n, u = self.one(known)
        return f"{n}[{self.index(n, u, d)}]"

    def array(self, t, d):
        element, count = split(t)
        if count and d > 0 and t.startswith(("i64", "u8")) and self.chance(0.45):
            scalar, sign = t[:t.index("[")], self.r.choice("+-**")
            known = self.variables(self.of(t, t + "&"), True)
            n, u = self.one(known) if known else (self.value(t, d - 1), None)
            sides = [n, self.using(n, u, lambda: self.value(scalar if sign == "*" and self.chance(0.5) else t, d - 1))]
            return f"({sides[0]} {sign} {sides[1]})" if self.chance(0.7) else f"({sides[1]} {sign} {sides[0]})"
        if not count and self.chance(0.06):
            return "[]"
        if self.chance(0.12) or count and count > 9:
            return f"[{self.value(element, d - 1)}; {self.r.randint(1, 3) if count is None else count}]"
        return f"[{', '.join(self.piece(element, d - 1) for _ in range(count or self.r.randint(1, 3)))}]"

    def piece(self, t, d):
        """A part of something that is being built, which it may be the end of."""
        if d >= 0 and self.chance(0.12):
            known = [f for f in self.functions if f[1:] == (["i64"], "i64", True) and not self.deferring]
            if t == "i64" and known and self.chance(0.6):
                self.far = True
                return f"{self.r.choice(known)[0]}({self.value(t, 0)})"
            if leave := self.exit(d):
                return f"(if {self.value('bool', d)} {{ {leave} }} else {{ {self.value(t, d)} }})"
        return self.value(t, d)

    # An array may shrink if its name begins with q, or if it is a T[>..<]. There are
    # references and slices only to what is in the others.

    def shrinks(self, n, t):
        return n[0] == "q" or t.rstrip("&") == "i64[>..<]"

    def place(self, t, d):
        """Something that a reference to this type can be made to."""
        known = [n for n, _ in self.variables(self.of(t, t + "&"), True) if n[0] != "q"]
        elements = [(n, u) for n, u in self.variables(lambda u: "[" in u and split(u.rstrip("&"))[0] == t, True) if not self.shrinks(n, u)]
        options = [lambda: self.one(known)] if known else []
        if elements:
            n, u = self.one(elements)
            options.append(lambda: f"{n}[{self.index(n, u, d)}]")
        if t == "i64" and d > 0:
            options += [
                lambda: f"pick({self.place('i64[>..]', 0)}, 0)", lambda: f"first({self.view(d - 1)})", lambda: f"{'fresh(g1, ' if self.plain else 'g1.push('}{self.value(t, d - 1)})",
                lambda: f"either({self.place(t, d - 1)}, {self.place(t, d - 1)}, {self.value('bool', d - 1)})",
                lambda: f"(if {self.value('bool', d - 1)} {{ {self.place(t, d - 1)} }} else {{ {self.place(t, d - 1)} }})"]
        return self.any(options) or {"i64": "n1", "i64[>..]": "g1", "i64[>..<]": "m1", "i64[2][2]": "t1"}.get(t, "f1")

    def view(self, d):
        known = [n for n, _ in self.variables(self.of("i64[3]", "i64[3]&", "i64[>..]", "i64[>..]&", "i64[:]"), True) if n[0] != "q"]
        n = self.one(known) if known else "g1"
        def bound():
            return self.using(n, dict(self.variables(lambda t: True)).get(n), lambda: self.value(self.integer(), d - 1))
        options = [lambda: n, lambda: f"{n}[..]", lambda: f"{n}[{self.r.choice(['0', '1', '^1'])}..]", lambda: f"{n}[..{self.r.choice(['1', '^1', '^0', n + '.len'])}]"]
        if d > 0:
            options += [
                lambda: f"{n}[({bound()} & 1)..{self.r.choice(['', '^'])}({bound()} & 1)]",
                lambda: f"{n}[({bound()} & 1)..]",
                lambda: f"part({self.view(d - 1)}, {self.value('i64', d - 1)})",
                lambda: f"(if {self.value('bool', d - 1)} {{ {n}[..] }} else {{ {self.view(0)}[..] }})",
                lambda: None if self.plain else f"({{ {self.defer(d - 1)} {n}[..] }})"]
        return self.any(options)

    # ---- Blocks, and the ways out of them

    def body(self, d, tail=None, count=None, **names):
        """Statements, and the tail that is made when they are there."""
        self.scopes.append(names)
        functions = self.functions
        text = " ".join(self.statement(d) for _ in range(self.r.randint(0, 2) if count is None else count))
        if tail:
            text += " " + tail()
        self.scopes.pop()
        self.functions = functions
        return text

    def giving(self, t, d, leave=0.0):
        """The same, that gives a value, or now and then leaves instead."""
        return self.body(d, lambda: (self.exit(d) if self.chance(leave) else None) or self.value(t, d))

    def within(self, fill, given=None, loop=True):
        self.breaks.append((given, loop))
        text = fill()
        self.breaks.pop()
        return text

    def exit(self, d):
        """A statement that leaves, or None where there is no way out."""
        options = []
        if self.breaks:
            given, loop = self.breaks[-1]
            options.append(lambda: f"break {self.broken(given, d - 1)};" if given else "break;")
            if loop:
                options.append(lambda: "continue;")
        # A defer may not leave the block that it is in, nor call what leaves its caller.
        if self.returns and not self.deferring:
            options += [lambda: self.leaving(*self.r.choice(self.returns), d)] * 2
        return self.any(options)

    def broken(self, t, d):
        """What a break gives."""
        if not self.plain or "[>" not in t:
            return self.value(t, d)
        # As in a return, the compiler does not give it up when another exit takes its place.
        around, self.returns, self.breaks = (self.returns, self.breaks), [], []
        text = self.value(t, d)
        self.returns, self.breaks = around
        return text

    def leaving(self, target, result, d):
        self.far = self.far or bool(target) or self.returns[-1][0] == "passed"
        return f"return{' ' + self.returned(result, d - 1) if result else ''}{'' if target == 'passed' else target};"

    def returned(self, t, d):
        """What a return gives: often an array itself, and not a copy."""
        if self.plain and ("&" in t or "i64[:]" in t):
            # Only what the caller has outlives the call.
            scopes, self.scopes = self.scopes, [{n: v for scope in self.scopes for n, v in scope.items() if n in self.lasting}]
            text = ", ".join(self.value(u, d if "&" in u or u == "i64[:]" else 0) for u in t.split(", "))
            self.scopes = scopes
            return text
        if self.plain and "[>" in t:
            # The compiler does not give up a result that is built when another exit takes its place.
            around, self.returns, self.breaks = (self.returns, self.breaks), [], []
            values = []
            for u in t.split(", "):
                known = [n for n, _ in self.variables(self.of(u))] if "[>" in u else []
                if known and self.chance(0.5):
                    # The compiler does not see that what comes after it could change it.
                    values.append(self.one(known))
                    d = 0
                else:
                    values.append(self.given(u, d))
            self.returns, self.breaks = around
            return ", ".join(values)
        known = [n for n, _ in self.variables(self.of(t))] if t in GROWING else []
        return self.one(known) if known and self.chance(0.4) else self.given(t, d)

    def construct(self, t, d):
        d -= 1
        kind = self.r.randrange(6)
        if kind < 2:
            return f"(if {self.value('bool', d)} {{ {self.giving(t, d, 0.2)} }} else {{ {self.giving(t, d)} }})"
        if kind == 2:
            return f"(if {self.value('bool', d)} {{ {self.giving(t, d)} }} else if {self.value('bool', d)} {{ {self.giving(t, d, 0.2)} }} else {{ {self.giving(t, d)} }})"
        if kind == 3:
            return f"({{ {self.giving(t, d)} }})"
        if kind == 4:
            arms = ", ".join(f"{p} => {{ {self.giving(t, d, 0.2)} }}" for p in self.r.choice([("0", "1..4"), ("-2..2",), ("3", "5", "7..9")]))
            return f"(match {self.value('i64', d)} {{ {arms}, _ => {{ {self.giving(t, d)} }} }})"
        if self.chance(0.5):
            return self.within(lambda: f"(block {{ {self.giving(t, d)} }})", t, False)
        def end():
            return f"break {self.broken(t, d)};"
        w = self.name("w")
        return self.within(lambda: f"({{ var {w} = 0; loop {{ {w}++; if {w} > 3 {{ {end()} }} {self.body(d, end, 1)} }} }})", t)

    # ---- Calls

    def call(self, t, d):
        known = [f for f in self.functions if f[2] == t and not (f[3] and self.deferring)]
        if not known:
            return None
        name, parameters, _, far = self.r.choice(known)
        self.far = self.far or far
        return f"{name}({', '.join(self.given(p, d - 1) for p in parameters)})"

    def passing(self, t, d):
        """A call with a block, as a value of the type, or as a statement."""
        known = [f for f in WITHBLOCK if f[4] == t]
        if not known or d <= 0 or len([r for r in self.returns if r[0] == "passed"]) > 1:
            return None
        name, takes, gets, gives, _ = self.r.choice(known)
        argument = self.value(takes, d - 1) if takes else ""
        named = [] if not takes else [f[0] for f in self.functions if f[1] == [gets] and f[2] == gives and not f[3]]
        if named and self.chance(0.4):
            return f"{name}({argument}, {self.r.choice(named)})"
        x, breaks, returns = self.name("p"), self.breaks, self.returns
        # A return leaves the function that the block is written in.
        self.breaks, self.returns = [], returns + ([("passed", returns[0][1])] if returns else [])
        gets = {x: (gets, "&" in gets)} if takes else {}
        if name == "narrow" and self.chance(0.3):
            # A constant of the block's own type, and not of the function's.
            block = self.r.choice(["~4", "~4 / 2", "-1 & 7"])
        elif gives:
            block = self.body(d - 1, lambda: self.view(0).split("[")[0] + "[..]" if gives == "i64[:]" else self.value(gives, d - 1), None, **gets)
        else:
            block = self.body(d - 1, None, self.r.randint(1, 2), **gets)
        self.breaks, self.returns = breaks, returns
        text = f"{name}({argument}) {{ {x + ' => ' if takes else ''}{block} }}"
        return f"({text})" if t else text

    def function(self, d, name=None, top=False):
        """A function, in another one unless it is at the top."""
        if not top and (len(self.scopes) > 2 or self.deferring or self.breaks):
            return None
        name = name or self.name("h")
        result = None if name == "main" else self.r.choice([None, "i64", "i64", self.type(), "i64, u8", "i32, bool, u64"] if self.plain == 1 else [None, "i64", "i64", "i64&", "i64[:]", "i64[2]", "i64[33]", "bool", TEXT, "i64&, i64[:]", "i64, i64[2]"] + ["i64[>..]", "i64[>..]", "i64[>..], i64", "i64[>..<]", "u8[>..], i64[>..]"] * (self.plain == 3) if self.plain else [None, "i64", "i64", "i64[>..]", "i64[2]", "bool", "i64[>..], i64", "i64, i64[2]"])
        takes = [] if name == "main" else [self.r.choice([self.type()] if self.plain == 1 else ["i64", "i64", "i64&", "i64[:]", "i64[>..]&", "i64[2]", "i64[33]", "i64[2][2]&", TEXT] + ["i64[>..]", "i64[>..<]&"] * (self.plain == 3) if self.plain else ["i64", "i64", "i64&", "i64[:]", "i64[>..]&", "i64[>..<]&", "i64[>..]", "i64[2]", TEXT]) for _ in range(self.r.randint(0, 2))]
        parameters = {self.name("p"): (t, "&" in t or t == "i64[:]") for t in takes}
        if top and self.plain > 1:
            parameters = {"g1": ("i64[>..]&", True), "u1": ("i64[2][>..]&", True), **parameters}
            takes = [t for t, _ in parameters.values()]
        self.lasting = (set() if top else self.lasting) | {n for n, (t, _) in parameters.items() if "&" in t or t == "i64[:]"}
        # The first parameter of a recursion says how deep it still goes. No array that
        # can grow may be in scope at the call, so it is one in another function.
        left = self.name("p") if not top and "i64[>..]" not in takes and self.chance(0.4) else None
        outer = self.scopes, self.returns, self.far, self.functions
        last = "" if not top or self.plain else " print(n1, \" \", g1, f1, q1, m1, t1, u1, u2);"
        arrays = "var q1: i64[>..] = [7, 8]; var m1: i64[>..<] = [9]; var u2: i64[2][>..] = [[7, 8], [9, 0]];"
        own = "    var n1 = 5; var b1 = true; var c1: u8 = 250; var d1: i32 = -7;\n" if top and self.plain == 1 else "    var n1 = 5; var b1 = true; var f1 = [4, 5, 6]; var t1 = [[1, 2], [3, 4]];" + (" " + arrays) * (self.plain == 3) + "\n" if top and self.plain else "    var n1 = 5; var g1: i64[>..] = [1, 2, 3]; var f1 = [4, 5, 6]; var q1: i64[>..] = [7, 8]; var m1: i64[>..<] = [9]; var t1 = [[1, 2], [3, 4]]; var u1: i64[2][>..] = [[5, 6]]; var u2: i64[2][>..] = [[7, 8], [9, 0]];\n" if top else ""
        if self.shared and (name == "main" or self.shared.random() < 0.6):
            own = ""
        self.functions = list(self.functions)
        self.scopes = ([] if top else self.scopes) + [dict(parameters)]
        if top and self.plain > 1:
            self.scopes[-1].update(n1=("i64", True), b1=("bool", True), f1=("i64[3]", True), t1=("i64[2][2]", True))
            if self.plain == 3:
                self.scopes[-1].update(q1=("i64[>..]", True), m1=("i64[>..<]", True), u2=("i64[2][>..]", True))
        elif top and self.plain:
            self.scopes[-1].update(n1=("i64", True), b1=("bool", True), c1=("u8", True), d1=("i32", True))
        elif top:
            self.scopes[-1].update(n1=("i64", True), g1=("i64[>..]", True), f1=("i64[3]", True), q1=("i64[>..]", True), m1=("i64[>..<]", True), t1=("i64[2][2]", True), u1=("i64[2][>..]", True), u2=("i64[2][>..]", True))
        # What it can leave besides itself: the functions around it.
        self.returns = [("", result)] + [(f" from {self.current}" if r[0] == "" else r[0], r[1]) for r in ([] if top else self.returns)]
        current, self.current, self.far = self.current, name, False
        lines = []
        if left:
            lines.append(f"guard {left} > 0 else {{ return{' ' + (self.returned if self.plain else self.value)(result, 1) if result else ''}; }}")
            self.functions.append((name, [f"={left} - 1", *takes], result, True))
            parameters, takes = {left: ("i64", False), **parameters}, ["small", *takes]
        if self.plain and self.chance(0.4) and not any(a in (result or "") for a in "&:>"):
            # One in it that ends it, for some of what it is given.
            leaver, p = self.name("h"), self.name("p")
            ends = f"return{' ' + self.value(result, 0) if result else ''} from {name};"
            lines.append(f"fn {leaver}({p}: i64) -> i64 {{ if {p} & {self.r.choice([1, 3, 3])} == {self.r.randint(0, 1)} {{ {ends} }} return {p} ^ 5; }}")
            self.functions.append((leaver, ["i64"], "i64", True))
        leavers = [self.bringing(name, result) for _ in range(self.r.randint(1, 2))] if self.brings and "[>" in (result or "") else []
        lines += [text for _, text in leavers]
        lines += [self.statement(d) for _ in range(self.r.randint(3, 6) if top else self.r.randint(1, 3))]
        for leaver, _ in leavers:
            # It is called while something is being built, or in a function between them.
            call, h = f"{leaver}({self.value('i64', 0)})", self.name("h")
            known = [n for n, _ in self.variables(self.of("i64[>..]", "i64[>..]&", "i64[>..<]"))]
            n = self.r.choice(known) if known else None
            ways = [f"print({call});", f"print([{self.value('i64', 1)}, {call}]);", f"fn {h}() {{ {self.defer(1)} {self.statement(1)} print({call}); }} {h}();"]
            if n:
                ways += [f"{n}.push({call});", f"{n}.append([{n}.len, {call}]);", f"{n} = [{self.value('i64', 0)}, {call}];",
                         f"fn {h}() {{ defer {{ {n}.push(7); print({n}); }} print({call}); }} {h}();"] * 2
            lines.append(self.r.choice(ways))
            self.far = True
        lines.append(last)
        if result:
            lines.append(self.value(result, 2) if ", " not in result and "&" not in result and "[:]" not in result and self.chance(0.3) else f"return {self.returned(result, 2)};")
        far, self.current = self.far, current
        self.scopes, self.returns, self.far, self.functions = outer
        self.functions = self.functions + [(name, takes, result, far)]
        head = f"{'recursive ' if left else ''}fn {name}({', '.join(f'{p}: {t}' for p, (t, _) in parameters.items())}){' -> ' + result if result else ''}"
        return f"{head} {{\n{own}    " + "\n    ".join(lines) + "\n}\n" if top else f"{head} {{ {' '.join(lines)} }}"

    def bringing(self, target, result):
        """A function in it that ends it, now and then, with arrays that can grow. It may
        have something to do before that."""
        outer = self.scopes, self.returns, self.functions, self.current
        name, p = self.name("h"), self.name("p")
        self.scopes, self.returns, self.current = self.scopes + [{p: ("i64", False)}], [("", "i64"), (f" from {target}", result)], name
        before = [self.statement(1) for _ in range(self.r.randint(0, 2))]
        d = self.r.randint(0, 2)
        ends = f"return {', '.join(self.given(t, d) for t in result.split(', '))} from {target};"
        self.scopes, self.returns, self.functions, self.current = outer
        self.functions = self.functions + [(name, ["i64"], "i64", True)]
        return name, f"fn {name}({p}: i64) -> i64 {{ {' '.join(before)} if {p} & {self.r.choice([1, 3, 3])} == {self.r.randint(0, 1)} {{ {ends} }} return {p} ^ 5; }}"

    # ---- Statements

    def statement(self, d):
        while True:
            some = {s: n for s, n in self.STATEMENTS.items() if not self.plain or s in [self.PLAIN, self.READING, self.OWNING][self.plain - 1]}
            text = getattr(self, self.r.choices(list(some), list(some.values()))[0])(d - 1)
            if text:
                return text

    def declare(self, d):
        t = self.type()
        n, var = self.name("q" if t in GROWING and self.chance(0.5) else "v"), self.chance(0.7)
        value = self.given(t, d)
        self.scopes[-1][n] = (t, var)
        return f"{'var' if var else 'let'} {n}: {t} = {value};"

    def assign(self, d):
        t = self.r.choice(["i64", "u8", "bool", "i32", self.type()] if self.plain == 1 else ["i64", "i64", "i64", "u8", "bool", "i64[2]", "i64[3]", "i64[2][2]"])
        known = [n for n, _ in self.variables(self.of(t, t + "&"), True)]
        n = self.r.choice(known) if self.r.randrange(len(known) + 1) else self.element(t, d, True)
        if not n:
            return None
        value = lambda u=t: self.using(n.split("[")[0], dict(self.variables(lambda u: True)).get(n.split("[")[0]), lambda: self.given(u, d))
        if t in INTEGERS and self.chance(0.5):
            sign = self.r.choice(["+=", "-=", "*=", "&=", "|=", "^=", "/=", "%=", "<<=", ">>="])
            return f"{n}{self.r.choice(['++', '--'])};" if self.chance(0.2) else f"{n} {sign} ({value()} & 7);" if sign[1:2] in "<>" else f"{n} {sign} {value()};"
        if t.startswith("i64[") and self.chance(0.4):
            sign = self.r.choice(["+=", "-=", "*="])
            return f"{n} {sign} {value(self.r.choice([t, 'i64']) if sign == '*=' else t)};"
        return f"{n} = {value()};"

    def show(self, d):
        known = [n for n, _ in self.variables(lambda t: True)]
        what = [lambda: self.piece("i64", d), lambda: self.piece(self.type(), d), lambda: self.r.choice(known), lambda: self.view(d) if self.plain != 1 else self.value("bool", d),
                lambda: self.r.choice(['" "', '"\\n"', '""', "'x'"])]
        return f"print({', '.join(self.r.choice(what)() for _ in range(self.r.randint(0, 5)))});"

    def grow(self, d):
        known = self.variables(lambda t: "[>" in t, True)
        n, t = self.one(known)
        t = t.rstrip("&")
        if self.chance(0.3):
            return self.any([
                lambda: f"{n}[{self.index(n, t, d)}] = {self.using(n, t, lambda: self.value(split(t)[0], d))};",
                lambda: f"{n}.push({self.using(n, t, lambda: self.value(split(t)[0], d))});"])
        # What is appended may not change the array. Nor may it be the array itself.
        hidden = [(scope, scope.pop(n)) for scope in self.scopes if n in scope]
        text = self.any([lambda: f"{n}.push({self.value(split(t)[0], d)});", lambda: t.startswith("i64[>") and f"{n}.append({self.view(d)});", lambda: f"{n}.append({self.value(self.r.choice([t, split(t)[0] + '[2]']), d)});"])
        for scope, what in hidden:
            scope[n] = what
        return text

    def shrinking(self):
        """An array that may shrink."""
        known = [n for n, t in self.variables(self.of("i64[>..]", "i64[>..<]", "i64[>..<]&"), True) if self.shrinks(n, t)]
        return self.r.choice(known) if known else None

    def shrink(self, d):
        n = self.shrinking()
        if not n:
            return None
        if self.chance(0.4):
            # What is assigned may not use the array.
            hidden = [(scope, scope.pop(n)) for scope in self.scopes if n in scope]
            text = f"{n} = {self.value('i64[>..]', d)};"
            for scope, what in hidden:
                scope[n] = what
            return text
        return self.any([lambda: f"if {n}.len > 0 {{ {n}.pop(); }}", lambda: f"{n}.clear();", lambda: f"{n}.pop_n({n}.len / 2);",
                         lambda: f"{n}.resize({n}.len - ({self.value('i64', d)} & 1));",
                         lambda: f"{n}.pop_n({self.using(n, 'i64[>..]', lambda: self.value('i64', d))} & 1);",
                         lambda: f"{n}.resize({self.value('small', 0)}, {self.using(n, 'i64[>..]', lambda: self.value('i64', d))});"])

    def conditional(self, d):
        c, leave = self.value("bool", d), self.exit(d) if self.chance(0.4) else None
        if leave:
            return self.r.choice([f"if {c} {{ {leave} }}", f"guard {c} else {{ {leave} }}"])
        text = f"if {c} {{ {self.body(d)} }}"
        return text if self.chance(0.5) else f"{text} else {{ {self.body(d)} }}"

    def loop_range(self, d):
        x, k = self.name("x"), self.name("k")
        low = self.r.randint(-2, 2)
        names = {x: ("i64", False), **({k: ("i64", False)} if self.chance(0.4) else {})}
        return self.within(lambda: f"for {', '.join(names)} in {low}..{low + self.r.randint(0, 4)} {{ {self.body(d, None, None, **names)} }}")

    def loop_array(self, d):
        if self.chance(0.3):
            return self.loop_rows(d)
        known = self.variables(lambda t: t.startswith("i64[") and "][" not in t)
        if not known:
            return None
        n, t = self.r.choice(known)
        ref = n[0] != "q" and self.chance(0.4) and (n, t) in self.variables(lambda t: True, True)
        over = n if self.chance(0.6) else self.view(d) if ref or self.plain in (1, 2) or self.chance(0.6) else self.value("i64[>..]", d)
        over = over if over[0] != "[" else n
        x, k = self.name("x"), self.name("k")
        names = {x: ("i64&" if ref else "i64", ref), **({k: ("i64", False)} if self.chance(0.4) else {})}
        # The array may grow with each round.
        ends = f"if {n}.len > 40 {{ break; }} " if over == n and "[>" in t else ""
        return self.within(lambda: f"for {'&' if ref else ''}{', '.join(names)} in {over} {{ {ends}{self.body(d, None, None, **names)} }}")

    def loop_rows(self, d):
        """Over an element of an array, where that or the index can be another one on the way."""
        known = [(n, t) for n, t in self.variables(lambda t: t.startswith("i64[2]["), True) if n[0] != "q"]
        if not known:
            return None
        x, i, r, t = self.name("x"), self.name("v"), self.name("r"), self.r.choice(known)[1].rstrip("&")
        names = {x: ("i64", False), i: ("i64", True), r: (t + "&", True)}
        changes = self.r.choice([f"{i} = 0;", f"{r}[0] = {self.array('i64[2]', 0)};", *[f"{r} .= {self.place(t, 0)};"] * (2 if not self.plain or self.chance(0.2) else 0)])
        return self.within(lambda: f"{{ var {r} .= {self.place(t, 0)}; var {i} = {r}.len - 1; for {x} in {r}[{i}] {{ {changes} {self.body(d, None, None, **names)} }} }}")

    def loop_while(self, d):
        w = self.name("w")
        return self.within(lambda: f"var {w} = 0; while {w} < 3 && {self.value('bool', d)} {{ {w}++; {self.body(d)} }}")

    def block(self, d):
        return self.within(lambda: f"block {{ {self.body(d)} }}", None, False) if self.chance(0.7) else f"{{ {self.body(d)} }}"

    def defer(self, d):
        breaks, self.breaks = self.breaks, []
        self.deferring += 1
        text = f"defer {{ {self.body(min(d, 1), None, 1)} }}"
        self.deferring -= 1
        self.breaks = breaks
        return text

    def with_block(self, d):
        return self.passing(None, d)

    def calls(self, d):
        text = self.call(None, d)
        return text + ";" if text else None

    def refer(self, d):
        t = self.r.choice(["i64", "i64", "i64[>..]", "i64[3]", "i64[2][2]", "i64[2]" if self.plain else "i64[2][>..]"])
        if self.chance(0.4):
            n, view = self.name("s"), self.view(d)
            self.scopes[-1][n] = ("i64[:]", True)
            return f"var {n}: i64[:] = {view};"
        n, place = self.name("r"), self.place(t, d)
        self.scopes[-1][n] = (t + "&", True)
        return f"var {n}: {t}& = {place};" if place[0] == "(" or self.chance(0.3) else f"var {n} .= {place};"

    def rebind(self, d):
        known = [(n, t) for n, t in self.variables(lambda t: t[-1] == "&" or t == "i64[:]") if n[0] in "rsv"]
        # It may not lead to what the caller has now, and to the function's own then. Which it is, is not known here.
        if not known or self.plain and self.chance(0.7):
            return None
        n, t = self.r.choice(known)
        return f"{n} = {self.view(d)};" if t == "i64[:]" else f"{n} .= {self.place(t[:-1], d)};"

    def results(self, d):
        t = self.r.choice(["i64, u8", "i32, bool, u64"] + ["i64[>..], i64"] * (self.plain in (0, 3)) + ["u8[>..], i64[>..]"] * (self.plain == 3) + ["i64&, i64[:]", "i64, i64[2]"] * (self.plain != 1))
        text, types = self.call(t, d), t.split(", ")
        if not text:
            return None
        known = [[n for n, _ in self.variables(self.of(u), True) if "[>" not in u or self.shrinks(n, u)] for u in types]
        if all(known) and "&" not in t and self.chance(0.4):
            return f"{', '.join(map(self.one, known))} = {text};"
        names = [self.name("v") for _ in types]
        # A variable has a copy of what a reference leads to.
        self.scopes[-1].update((n, (u.rstrip("&"), True)) for n, u in zip(names, types))
        return f"var {', '.join(names)} = {text};"

    def leaves(self, d):
        return self.exit(d) if self.chance(0.2) and len(self.scopes) > 1 else None

    def checks(self, d):
        return f"assert({self.value('bool', d)} || {self.value('bool', d)});"


GLOBALS = """\
var n1 = 5; var b1 = true; var c1: u8 = 250; var d1: i32 = -7; var f1 = [4, 5, 6]; var t1 = [[1, 2], [3, 4]];
var g1: i64[>..] = [1, 2, 3]; var q1: i64[>..] = [7, 8]; var m1: i64[>..<] = [9]; var u1: i64[2][>..] = [[5, 6]]; var u2: i64[2][>..] = [[7, 8], [9, 0]];
"""


def program(seed, brings=False, shared=False):
    """`brings`: more returns to functions further out that bring them arrays that can grow. The
    compiler's own generator does not get all of these right. `shared`: with globals."""
    p = Program(seed, brings, shared)
    text, plain = LIBRARY, []
    for p.plain, known in (1, PLAIN), (2, PLAIN + READING), (3, PLAIN + READING + OWNING):
        p.functions = known + plain
        text += "".join(p.function(3, p.name("sum"), True) for _ in range(p.r.randint(p.plain > 1, [3, 2, 3][p.plain - 1])))
        plain = p.functions[len(known):]
    # What they do is in their results, and in what they are handed.
    p.scopes = [dict(n1=("i64", True), g1=("i64[>..]", True), m1=("i64[>..<]", True), f1=("i64[3]", True), t1=("i64[2][2]", True), u1=("i64[2][>..]", True))]
    calls = "    var n1 = 5; var g1: i64[>..] = [1, 2, 3]; var m1: i64[>..<] = [9]; var f1 = [4, 5, 6]; var t1 = [[1, 2], [3, 4]]; var u1: i64[2][>..] = [[5, 6]];\n"
    last = 'n1, " ", g1, m1, f1, t1, u1'
    if shared:
        calls, text = "", text + GLOBALS
        for name, takes, result, _ in plain:
            if result and "," not in result and p.shared.random() < 0.7:
                e = p.name("e")
                text += f"var {e} = {name}({', '.join(p.value(t, 0) for t in takes)});\n"
                last += f', " ", {e}'
    for name, takes, result, _ in plain:
        for _ in range(2):
            call = f"{name}({', '.join(p.value(t, 0) for t in takes)})"
            names = [p.name("v") for _ in (result or "").split(", ")]
            shown = ', " ", '.join(names)
            calls += f"    let {', '.join(names)} = {call}; print({shown});\n" if result else f"    {call};\n"
    text += f"fn plains() {{\n{calls}    print({last});\n}}\n"
    p.scopes, p.plain, p.functions = [], 0, OTHERS + PLAIN + [f for f in plain if "i64[2][>..]&" not in f[1]]
    return text + "".join(p.function(3, p.name("job"), True) for _ in range(p.r.randint(0, 2))) + p.function(3, "main", True).replace("\n", "\n    plains();\n", 1)


if __name__ == "__main__":
    print(program(int(sys.argv[1]), "--brings" in sys.argv, "--shared" in sys.argv))
