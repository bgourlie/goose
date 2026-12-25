"""Random programs for assigned.py, about when variables have a value:

    python unassigned.py SEED

prints one. Variables are declared without a value, and assigned and used wherever it
may be wrong: in functions in functions, in blocks passed to functions, in recursion,
in defers, on every way out. All conditions come from one series of numbers, so a
program does the same each time, and it ends by itself.
"""
import random
import sys

HEAD = """\
fn each<F>(n: i64) { for i in n { F(); } }
fn maybe<F>(c: bool) { if c { F(); } }
fn once<F>() { F(); }
fn value<F>() -> i64 { return F(); }
fn grown(n: i64) -> i64[>..] { let x: i64; x = n; return [x, 2]; }
fn held<F>(n: i64) -> i64 { defer print("held"); let v = F(); return v + n; }
"""
# Types that a variable can be declared with, and how often each is.
TYPES = ["i64"] * 5 + ["bool"] * 2 + ["i64[2]"] * 3 + ["bool[2]", "i64&", "i64&", "i64[:]"]


class Body:
    """What a way out can lead to from here: `around` has the loops and blocks. A block
    that is passed to a function has no name, and a return in it is one from the
    function that it is written in."""

    def __init__(self, name, gives, outer=None):
        self.name, self.gives, self.outer = name, gives, outer
        self.around, self.leaves = [], False


class Program:
    def __init__(self, seed):
        self.r = random.Random(seed)
        self.names, self.vars, self.fns = 0, [], []         # What can be named here.
        self.body, self.defers, self.room = Body("main", None), 0, 45
        text = self.lines(self.r.randint(4, 9), 1)
        self.text = HEAD + f"""fn main() {{
    var s = {seed % 89 + 1};
    fn flip() -> bool {{ s = (s * 5 + 3) % 97; return s % 3 > 0; }}
{text}}}
"""

    def new(self, letter):
        self.names += 1
        return f"{letter}{self.names}"

    def some(self, *types):
        found = [v for v in self.vars if v[1] in types]
        return self.r.choice(found[-6:]) if found else None

    # ---- Expressions, in one line ----

    def number(self, depth=0):
        r, v = self.r, self.some("i64", "i64", "i64&", "i64[2]", "i64[:]")
        way = r.randrange(12 if depth < 2 else 5)
        if way < 3 and v:
            return v[0] if v[1] in ("i64", "i64&") else f"{v[0]}[{r.randrange(2)}]"
        if way == 5:
            return f"({self.number(depth + 1)} + {self.number(depth + 1)})"
        if way == 6:
            return f"(if {self.condition(depth + 1)} {{ {self.inner(depth, 1)}{self.number(2)} }} else {{ {self.inner(depth, 1)}{self.number(2)} }})"
        if way == 7:
            text = self.around("valued", lambda: self.inner(depth, 2))
            return f"(block {{ {text}{self.number(2)} }})"
        if way == 8:
            return f"{r.choice(['value()', 'held(1)'])} {{ {self.passed(lambda: self.inner(depth, 2) + self.number(2))} }}"
        if way == 9 and (call := self.call("i64")):
            return call
        return str(r.randrange(9))

    def condition(self, depth=0):
        r, v = self.r, self.some("bool", "bool[2]")
        way = r.randrange(9 if depth < 2 else 4)
        if way == 0 and v:
            return v[0] if v[1] == "bool" else f"{v[0]}[{r.randrange(2)}]"
        if way in (5, 6):
            return f"({self.condition(depth + 1)} {r.choice(['&&', '||'])} {self.condition(depth + 1)})"
        if way == 7:
            return f"{self.number(2)} > {self.number(2)}"
        if way == 8 and (call := self.call("bool")):
            return call
        return "flip()"

    def of(self, t, depth=1):
        if t in ("i64", "bool"):
            return self.number(depth) if t == "i64" else self.condition(depth)
        if t.endswith("[2]"):
            return f"[{self.of(t[:-3], 2)}, {self.of(t[:-3], 2)}]"
        # What it leads to has to last longer, so it was declared before.
        v = self.some(*(("i64", "i64", "i64[2]") if t == "i64&" else ("i64[2]",)))
        return v and (f"{v[0]}[..]" if t == "i64[:]" else f"&{v[0]}" + ("[1]" if v[1] != "i64" else ""))

    def call(self, gives):
        found = [f for f in self.fns if f[1] == gives and not (self.defers and f[3])]
        if not found:
            return None
        name, _, recursive, leaves = self.r.choice(found[-4:])
        self.body.leaves |= leaves
        return f"{name}({self.r.randrange(3) if recursive else ''})"

    def around(self, what, make):
        self.body.around.append(what)
        text = make()
        self.body.around.pop()
        return text

    def passed(self, make):
        """A block that is passed to a function."""
        outer, self.body = self.body, Body(None, None, self.body)
        text = make()
        outer.leaves |= self.body.leaves
        self.body = outer
        return text

    def inner(self, depth, most):
        """A few statements within an expression."""
        text = ""
        for _ in range(self.r.randint(0, most)):
            if self.r.random() < 0.3 and (way := self.way_out()):
                text += f"if {self.condition(2)} {{ {way} }} "
            else:
                text += (self.assignment(depth + 1) or "") + " "
        return text.lstrip()

    def assignment(self, depth=0):
        r, v = self.r, self.some(*set(TYPES))
        if not v:
            return None
        name, t, late = v
        if t.endswith("[2]") and r.random() < 0.5:
            return f"{name}[{r.randrange(2)}] = {'flip()' if t[0] == 'b' else r.randrange(9)};"
        at = self.vars.index(v)
        after, self.vars = self.vars, self.vars[:at] if t in ("i64&", "i64[:]") else self.vars
        value = self.of(t, depth)
        self.vars = after
        return value and f"{name} {'.=' if t == 'i64&' else '='} {value};"

    def way_out(self):
        if self.defers:
            return None
        ways, b, to = [], self.body, self.body
        if b.around:
            ways.append((b, f"break {self.number(2)};" if b.around[-1] == "valued" else "break;"))
        if "loop" in b.around:
            ways.append((b, "continue;"))
        while not to.name:
            to = to.outer
        ways.append((to, "return;" if not to.gives else f"return {self.of(to.gives, 2)};"))
        while to := to.outer:
            if to.name and to.name != "main":
                ways.append((to, f"return from {to.name};" if not to.gives else f"return {self.of(to.gives, 2)} from {to.name};"))
        to, way = self.r.choice(ways)
        # A defer may run nothing that goes through several functions.
        while b != to:
            b.leaves, b = True, b.outer
            b.leaves = True
        return way

    # ---- Statements, a line each ----

    def lines(self, n, depth):
        """A block of its own: what is declared in it ends with it."""
        nvars, nfns, text = len(self.vars), len(self.fns), ""
        for _ in range(n):
            self.room -= 1
            for line in (self.statement(depth) or "").splitlines():
                text += "    " + line + "\n"
        if self.r.random() < 0.2 and depth > 1 and (way := self.way_out()):
            text += f"    {way}\n"
        del self.vars[nvars:], self.fns[nfns:]
        return text

    def braces(self, depth, most=3):
        return "{\n" + self.lines(self.r.randint(1, most) if self.room > 0 else 1, depth + 1) + "}"

    def loop(self, depth):
        return self.around("loop", lambda: self.braces(depth))

    def statement(self, depth):
        r = self.r
        way = r.randrange(22) if depth < 4 and self.room > 0 else r.randrange(8)
        if way < 3 or (way < 9 and len(self.vars) < 3):
            t = r.choice(TYPES)
            name = self.new("x" if t == "i64" else "b" if t == "bool" else "a" if t.endswith("[2]") else "r")
            self.vars.append((name, t, True))
            return f"{r.choice(['let', 'let', 'var'])} {name}: {t};"
        if way < 6:
            return self.assignment()
        if way < 8:
            v = self.some(*set(TYPES))
            return f"print({v[0] if r.random() < 0.6 or v[1][-1] not in ']' else v[0] + '[1]'});"
        if way < 11:
            return f"if {self.condition()} {self.braces(depth)}" + (f" else {self.braces(depth)}" if r.random() < 0.6 else "")
        if way == 11:
            return f"match s % 3 {{\n    0 => {self.braces(depth, 2)},\n    1 => {self.braces(depth, 2)},\n    _ => {self.braces(depth, 2)}\n}}"
        if way == 12:
            name = self.new("w")
            text = self.loop(depth)[1:]
            ends = f" if {name} > 2 {{ break; }}" if r.random() < 0.5 else ""
            head = "loop" if ends else f"while {name} < 2" + (f" && {self.condition(1)}" if r.random() < 0.3 else "")
            return f"var {name} = 0;\n{head} {{ {name} += 1;{ends}{text}"
        if way == 13:
            v = self.some("i64[2]", "i64[:]", "bool[2]")
            over = v[0] if v and r.random() < 0.5 else r.choice(["s % 3", "0..2", "[s, 2]", "grown(2)"])
            ref = "&" if v and over == v[0] and r.random() < 0.3 else ""
            return f"for {ref}{self.new('k')} in {over} {self.loop(depth)}"
        if way == 14:
            return f"block {self.around('block', lambda: self.braces(depth, 4))}"
        if way == 15:
            self.defers += 1
            text = self.braces(depth, 2) if r.random() < 0.5 else self.assignment(1)
            self.defers -= 1
            return text and f"defer {text}"
        if way == 16:
            return f"{r.choice(['each(2)', 'each(s % 2)', 'maybe(flip())', 'once()', 'once()'])} {self.passed(lambda: self.braces(depth))}"
        if way == 17 and (out := self.way_out()):
            out = r.choice([out, out, out, "exit(1);", 'abort("end");'])
            return f"guard {self.condition()} else {{ {out} }}"
        if way == 18 and r.random() < 0.5:
            name, first, more = self.new("m"), *(f"[{self.number(1)}, {self.number(1)}]" for _ in range(2))
            return f"{{ var {name}: i64[>..] = {first}; {name}.append({more}); }}"
        if way < 20:
            return self.function(depth)
        return (call := self.call(r.choice([None, None, "i64", "bool"]))) and call + ";"

    def function(self, depth):
        r, name, gives = self.r, self.new("g"), self.r.choice([None, None, None, "i64", "bool"])
        recursive = gives is None and r.random() < 0.3
        outer, defers = self.body, self.defers
        self.body, self.defers = Body(name, gives, outer), 0
        nvars, nfns = len(self.vars), len(self.fns)
        parts = [self.lines(r.randint(1, 3), depth + 1)]
        if recursive:
            parts.insert(r.randrange(2), f"    if n > 0 {{ {name}(n - 1); }}\n" if r.random() < 0.6 else
                         f"    if n > 0 {{ {name}(n - 1); }} else {{ {self.assignment(2) or ''} }}\n")
        if gives:
            parts.append(f"    return {self.of(gives)};\n")
        leaves = self.body.leaves
        self.body, self.defers = outer, defers
        del self.vars[nvars:], self.fns[nfns:]
        self.fns.append((name, gives, recursive, leaves))
        text = f"{'recursive ' if recursive else ''}fn {name}({'n: i64' if recursive else ''}){f' -> {gives}' if gives else ''} {{\n{''.join(parts)}}}"
        if not (self.defers and leaves):
            self.body.leaves |= leaves
            text += f"\n{name}({2 if recursive else ''});"
        return text


def program(seed):
    return Program(seed).text


if __name__ == "__main__":
    print(program(int(sys.argv[1])), end="")
