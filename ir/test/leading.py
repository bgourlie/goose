"""Random programs in HIR for leads.py, about where references lead:

    python leading.py SEED

prints one. References and slices go through variables, arrays of them, parameters,
results, captured variables and what is handed over, in loops, in defers and on many
ways out, and the same storage goes by several names. A reference never outlives what it
leads to, all indices are in range, and each program ends by itself. But what it leads to
may have been removed from an array, which is a mistake that a few of them end with. What does not occur:
text, `scope`, a region in another of the same array or in the one of a return,
and `return from` a function that is further out than the next. A `defer` calls only
functions in which there is none, nor in what they call.
"""
import random
import re
import sys

HEAD = 'module release\nfile 0 "a.goose"\n'
INT = "i64"


def within(t):
    """The type of the elements, or of what a reference leads to."""
    return t[:-1] if t[-1] == "&" else t[:t.rindex("[")]


def refs(t):
    return t.count("&") + t.count("[:]")


class Function:
    def __init__(self, name, params, handed, results, outer=None):
        self.name, self.params, self.handed, self.results, self.outer = name, params, handed, results, outer

    def head(self):
        given = ", ".join(f"%{n}: {t}" for n, t in self.params)
        handed = ", ".join(("own " if own else "") + f"@{n}: {t}" for n, t, own in self.handed)
        return f"fn {self.name}({given})" + (f" with {handed}" if handed else "") + (f" -> {', '.join(self.results)}" if self.results else "")


class Program:
    def __init__(self, seed):
        self.r = r = random.Random(seed)
        self.names = 0
        self.functions = []
        for i in range(r.randint(1, 4)):
            outer = r.choice([None] + [f for f in self.functions if not f.outer] * 2)
            self.functions.append(Function(
                f"f{i}", [("n", INT)] + [(f"p{j}", self.type(1)) for j in range(r.randint(1, 3))],
                [(f"w{j}", self.storage(), r.random() < 0.3) for j in range(r.randint(0, 3))],
                [self.type(1) if r.random() < 0.7 else self.type(1) + "[>..]" for _ in range(r.choice([0, 1, 1, 2]))], outer))
            for j, (n, t, own) in enumerate(self.functions[-1].handed):
                self.functions[-1].handed[j] = (n, t, own and t.endswith("[>..]"))
        # Those that a `defer` may call, and that call no others themselves.
        outers = [f.outer for f in self.functions]
        self.plain = [f for f in self.functions if not f.outer and f not in outers and r.random() < 0.6]
        bodies = [self.body(f) for f in self.functions]
        self.text = HEAD + self.body(Function("main", [], [], [])) + "".join(bodies)

    # ---- Types ----

    def type(self, least=0):
        """That of a value, with so many references one behind the other at least."""
        r = self.r
        t = INT
        for _ in range(max(least, r.choice([0, 1, 1, 1, 2, 2, 3]))):
            if t.endswith("&"):
                t += r.choice(["[2]&", "[>..]&", "[:]", "[2]", "[:]"])
            else:
                t += r.choice(["&", "&", "[2]&", "[>..]&", "[:]", "[:]"])
        return t if refs(t) >= least else self.type(least)

    def storage(self):
        t = self.type(self.r.choice([0, 1, 1, 1]))
        return t + self.r.choice(["", "", "[2]", "[>..]", "[>..]"])

    # ---- A function ----

    def new(self, letter):
        self.names += 1
        return f"{letter}{self.names}"

    def body(self, f):
        self.f = f
        self.depth, self.least = 1, 0 if f.name != "main" else 1
        # What can be named: values, storage and sinks, with how deep what they lead to may be
        # declared, or they are themselves. What comes from outside is 0.
        self.values = [(n, t, 0) for n, t in f.params]
        self.vars = [(n, t, 1 if own else 0) for n, t, own in f.handed]
        # A way out: its kind, its label, and the types of what it is given.
        self.exits, self.room = [("return", "", f.results)], self.r.randint(8, 22)
        if f.outer:
            self.exits.append(("return from", f.outer.name, f.outer.results))
        self.deferred, self.lines, self.building = False, [], []
        self.block(self.r.randint(3, 7))
        self.leave(self.exits[0])
        return f"{f.head()} {{\n" + "".join(f"    {s}\n" for s in self.lines) + "}\n"

    def add(self, line):
        self.lines.append(line)

    def now(self):
        return len(self.lines), self.values[:], self.vars[:]

    def undo(self, before):
        del self.lines[before[0]:]
        self.values, self.vars = before[1:]

    def inside(self, body):
        """A block, which ends what is declared in it."""
        kept = len(self.values), len(self.vars)
        self.depth += 1
        body()
        self.depth -= 1
        del self.values[kept[0]:], self.vars[kept[1]:]

    def block(self, n):
        for _ in range(n):
            if self.room > 0:
                self.room -= 1
                self.statement()

    # ---- Values ----

    def value(self, t, deepest, tries=0):
        """A value of the type, that leads to nothing declared deeper. None if none was found."""
        r = self.r
        if t == INT and r.random() < 0.4:
            return f"{r.randrange(4)}:i64"
        ways = [lambda v=v: f"%{v[0]}" for v in self.values if v[1] == t and v[2] <= deepest]
        ways = ways[-4:]
        ways += [lambda p=p: self.load(p) for p in self.places(t) if p[1] <= deepest]
        if t[-1] == "&":
            ways += [lambda p=p: self.give("ref " + p[0], t, p[1]) for p in self.places(within(t)) if p[1] <= deepest]
        if t.endswith("[:]"):
            for whole in ("[2]", "[>..]"):
                ways += [lambda p=p: self.give(f"slice {p[0]}, 0:i64, 2:i64, 2:i64", t, p[1]) for p in self.places(within(t) + whole) if p[1] <= deepest]
        if len(ways) > 8:
            ways = r.sample(ways, 8)
        if tries < 3:
            if t[-1] == "&" and self.depth <= deepest:
                ways.append(lambda: self.give("ref @" + self.local(within(t)), t, self.depth))
            if t.endswith("[:]") and self.depth <= deepest:
                ways.append(lambda: self.give(f"slice @{self.local(within(t) + r.choice(['[2]', '[>..]']))}, 0:i64, 2:i64, 2:i64", t, self.depth))
            if t.endswith("[2]"):
                ways.append(lambda: self.load(("@" + self.local(t, deepest), deepest)) if self.least <= deepest else None)
        if not ways:
            return "0:i64" if t == INT else None
        try:
            return r.choice(ways)()
        except LookupError:
            return None

    def give(self, op, t, depth):
        v = self.new("v")
        self.add(f"%{v} = {op}")
        self.values.append((v, t, depth))
        return "%" + v

    def load(self, place):
        # What is in storage can lead to anything that is not declared deeper than itself.
        text, depth, t = (*place, None)[:3]
        return self.give("load " + text, t or next(v[1] for v in self.vars if "@" + v[0] == text), depth)

    def places(self, t):
        """All of the type: where, how deep the storage may be declared, the type."""
        found = []

        def go(text, depth, has, steps):
            if has == t:
                found.append((text, depth, t))
            if steps and has.endswith(("[2]", "[>..]")):
                go(f"{text}[{self.r.randrange(2)}:i64 < 2:i64]", depth, within(has), steps - 1)

        for n, has, depth in self.vars:
            if "@" + n not in self.building:
                go("@" + n, depth, has, 2)
        for n, has, depth in self.values[-12:]:
            if "%" + n in self.building:
                continue
            if has[-1] == "&":
                go(f"%{n}.*", depth, within(has), 2)
            elif has.endswith("[:]"):
                go(f"%{n}[{self.r.randrange(2)}:i64 < 2:i64]", depth, within(has), 1)
        return found

    def local(self, t, deepest=None):
        """Storage of the type, with contents."""
        deepest = self.depth if deepest is None else deepest
        n = self.new("x")
        parts = []
        if t.endswith(("[2]", "[>..]")):
            for _ in range(2):
                v = self.value(within(t), deepest, 1) or self.value(within(t), deepest, 1)
                if not v:
                    raise LookupError
                parts.append(v)
            self.add(f"local @{n}: {t}")
            self.add(f"build init @{n} as ${n} {{ write ${n}, {parts[0]} write ${n}, {parts[1]} }}")
        else:
            v = self.value(t, deepest, 1)
            if not v:
                raise LookupError
            self.add(f"local @{n}: {t}")
            self.add(f"store @{n}, {v}")
        self.vars.append((n, t, self.depth))
        return n

    def condition(self):
        c = self.new("c")
        self.add(f"%{c} = {self.r.choice(['lt', 'ge', 'eq', 'ne'])} {self.value(INT, self.depth)}, {self.r.randrange(1, 3)}:i64")
        return "%" + c

    # ---- Statements ----

    def statement(self):
        kinds = [self.declare] * 3 + [self.store] * 6 + [self.fetch] * 3 + [self.show] * 2 + [self.push] * 2 + [self.pop, self.build, self.build]
        if self.depth < 5:
            kinds += [self.when, self.when, self.choose, self.loop, self.loop, self.walk, self.walk, self.named] + [self.call] * 5
            kinds += [self.defer] * (not self.deferred)
        kinds += [self.out] * 2
        try:
            self.r.choice(kinds)()
        except LookupError:
            pass

    def declare(self):
        self.local(self.storage())

    def fetch(self):
        t = self.type(1)
        v = self.value(t, self.depth)
        if v and self.r.random() < 0.5 and v[0] == "%" and t[-1] == "&" and within(t) == INT:
            self.add(f"%{self.new('v')} = load {v}.*")

    def show(self):
        """What one of them is and leads to, or a few, in one line."""
        shown = [f"%{v[0]}" for v in self.values[-6:]] + [f"@{v[0]}" for v in self.vars[-6:] if "@" + v[0] not in self.building]
        shown = self.r.sample(shown, min(len(shown), self.r.randint(1, 2)))
        if shown:
            s = self.new("s")
            self.add(f"print as ${s} {{ {' '.join(f'render ${s}, {v}' for v in shown)} }}")

    def store(self):
        """Into any place: what it leads to has to last as long as the storage may."""
        everywhere = [p for t in dict.fromkeys([self.type(1), self.type(1), INT, *(v[1] for v in self.vars[-5:])]) for p in self.places(t)]
        everywhere = [p for p in everywhere if not p[2].endswith("[>..]")]
        if not everywhere:
            return
        text, depth, t = self.r.choice(everywhere)
        v = self.value(t, depth if text[0] == "@" else self.least)
        if v:
            self.add(f"store {text}, {v}")

    def arrays(self):
        grown = {v[1] for v in self.vars if v[1].endswith("[>..]")} | {within(v[1]) for v in self.values if v[1].endswith("[>..]&")}
        return [p for t in sorted(grown) for p in self.places(t)]

    def push(self):
        found = self.arrays()
        if not found:
            return
        text, depth, t = self.r.choice(found)
        v = self.value(within(t), depth if text[0] == "@" else self.least)
        if v and refs(t) == 0 and self.r.random() < 0.5:
            self.give(f"push {text}, {v}", within(t) + "&", depth)
        elif v:
            self.add(f"push {text}, {v}")

    def pop(self):
        found = self.arrays()
        if found:
            text, depth, t = self.r.choice(found)
            v = self.value(within(t), depth if text[0] == "@" else self.least)
            if v and self.r.random() < 0.2:
                self.add(f"truncate {text}, 0:i64 !1")
                self.add(f"push {text}, {v}")
                self.add(f"push {text}, {v}")
            elif v:
                self.add(f"push {text}, {v}")
                self.give(f"pop {text}", within(t), depth)

    def build(self):
        """All of an array, or more of it."""
        found = self.arrays()
        if not found:
            return
        text, depth, t = self.r.choice(found)
        deepest = depth if text[0] == "@" else self.least
        s, kind = self.new("s"), self.r.choice(["append", "append", "assign"])
        parts = [v for v in (self.value(within(t), deepest) for _ in range(4)) if v][:3]
        views = [v for v in self.values if v[1] == within(t) + "[:]" and v[2] <= deepest]
        if len(parts) < 2:
            return
        self.add(f"build {kind} {text} as ${s} {{")
        for v in parts[:2]:
            self.add(f"write ${s}, {v}")
        if kind == "append" and views:
            self.add(f"copy ${s}, %{self.r.choice(views)[0]}")
        if self.exits and self.r.random() < 0.3:
            self.building.append(re.match(r"[@%]\w+", text)[0])
            # Without a value, the array would be empty.
            self.add(f"if {self.condition() if kind == 'append' else 'false'} {{")
            self.leave(self.r.choice(self.exits), True)
            self.add("} else { }")
            self.building.pop()
        self.add("}")

    def when(self):
        self.add(f"if {self.condition()} {{")
        self.inside(lambda: self.block(self.r.randint(1, 3)))
        self.add("} else {")
        self.inside(lambda: self.block(self.r.randint(0, 2)))
        self.add("}")

    def choose(self):
        """The value of an `if`."""
        t = self.type(1)
        kept, depth = self.now(), self.depth
        v = self.new("v")
        self.add(f"%{v} = if {self.condition()} -> {t} {{")
        given = []

        def branch():
            self.block(self.r.randint(0, 2))
            given.append(self.value(t, depth))
            self.add(f"produce {given[-1]}")

        self.inside(branch)
        self.add("} else {")
        self.inside(branch)
        self.add("}")
        self.keep(kept, all(given), v, t)

    def keep(self, kept, fine, v, t):
        """Takes back what was written if there was no value for it."""
        if fine:
            self.values.append((v, t, self.depth))
        else:
            self.undo(kept)
            raise LookupError

    def named(self):
        """A block or a loop that is left with a value."""
        t, l, v, depth = self.type(1), self.new("l"), self.new("v"), self.depth
        kept, loop, given = self.now(), self.r.random() < 0.5, []
        self.add(f"%{v} = {'loop' if loop else 'block'} :{l} -> {t} {{")

        def body():
            self.exits.append(("break", l, [t], depth))
            self.block(self.r.randint(1, 4))
            self.exits.pop()
            given.append(self.value(t, depth))
            self.add(f"{f'break :{l},' if loop else 'produce'} {given[-1]}")

        self.inside(body)
        self.add("}")
        self.keep(kept, all(given), v, t)

    def loop(self):
        l, i = self.new("l"), self.new("i")
        self.add(f"count %{i} = 0:i64, {self.r.randint(1, 3)}:i64 :{l} {{")
        self.repeated(l, (i, INT, 0))

    def repeated(self, l, *binders):
        def body():
            self.values.extend(binders)
            self.exits += [("break", l, []), ("continue", l, [])]
            self.block(self.r.randint(1, 4))
            del self.exits[-2:]

        self.inside(body)
        self.add("}")

    def walk(self):
        """A loop over the elements of an array, or of what a variable has a slice of."""
        r = self.r
        types = {v[1] for v in self.vars + self.values if v[1].endswith(("[2]", "[>..]", "[:]"))}
        types |= {within(v[1]) for v in self.values if v[1].endswith(("[2]&", "[>..]&", "[:]&"))}
        if not types:
            return
        t = r.choice(sorted(types))
        # Not one that grows, to which the body may add without end.
        found = [p for p in self.places(t) if not t.endswith("[>..]")] + [(f"%{v[0]}", v[2], t) for v in self.values if v[1] == t and t.endswith("[:]")]
        if not found:
            return
        text, depth, _ = r.choice(found)
        l, x, elem = self.new("l"), self.new("e"), within(t)
        if elem[-1] != "&" and r.random() < 0.5:
            self.add(f"for ref %{x} in {text} :{l} {{")
            elem += "&"
        else:
            self.add(f"for %{x} in {text} :{l} {{")
        self.repeated(l, (x, elem, depth))

    def defer(self):
        self.add("defer {")
        exits, self.exits, self.deferred = self.exits, [], True
        self.inside(lambda: self.block(self.r.randint(1, 4)))
        self.exits, self.deferred = exits, False
        self.add("}")

    def out(self):
        if self.exits:
            self.add(f"if {self.condition()} {{")
            self.leave(self.r.choice(self.exits), True)
            self.add("} else { }")

    def leave(self, exit, maybe=False):
        """Takes a way out, or if there is no value for that, ends the program."""
        kind, to, types = exit[:3]
        deepest = exit[3] if len(exit) > 3 else 0
        kept = self.now()

        def body():
            values = [self.value(t, deepest) for t in types if not t.endswith("[>..]")]
            to_ = f" {to}" if kind == "return from" else f" :{to}" if to else ""
            if not any(t.endswith("[>..]") for t in types):
                if all(values):
                    self.add(f"{kind}{to_}{',' if to and values else ''} {', '.join(values)}")
                return all(values)
            self.add(f"{kind}{to_} {{")
            for i, t in enumerate(types):
                if t.endswith("[>..]"):
                    s = self.new("s")
                    parts = [self.value(within(t), deepest) for _ in range(2)]
                    if not all(parts):
                        return False
                    self.add(f"build result {i} as ${s} {{ write ${s}, {parts[0]} write ${s}, {parts[1]} }}")
            if values and all(values):
                self.add(f"produce {', '.join(values)}")
            self.add("}")
            return all(values)

        done = []
        self.inside(lambda: done.append(body()))
        if not done[0]:
            self.undo(kept)
            self.add("exit 0:i64")

    def call(self):
        r = self.r
        fine = self.plain if self.deferred or self.f in self.plain else self.functions
        # Those that go back further can only be called where that is running.
        fine = [f for f in fine if not f.outer or self.f in (f, f.outer) or self.f.outer is f.outer]
        if not fine:
            return
        f = r.choice(fine)
        kept = self.now()
        try:
            args, handed, owned = ["2:i64" if self.f.name == "main" else ""], [], []
            for _, t in f.params[1:]:
                args.append(self.value(t, self.depth) or self.value(t, self.depth))
            deepest = max([self.least, *(v[2] for v in self.values if "%" + v[0] in args)])
            for _, t, own in f.handed:
                # What the function puts there may be any of what it is given.
                have = [v[0] for v in self.vars if v[1] == t and v[2] >= deepest and v[0] not in owned]
                if own:
                    owned.append(self.local(t))
                    self.building.append("@" + owned[-1])       # Nothing may lead into it any more.
                handed.append(owned[-1] if own else self.local(t) if not have or r.random() < 0.2 else r.choice(have[-3:]))
            if not all(args[1:]):
                raise LookupError
        except LookupError:
            self.undo(kept)
            raise
        finally:
            del self.building[len(self.building) - len(owned):]
        self.vars = [v for v in self.vars if v[0] not in owned]
        if self.f.name != "main":
            c, n = self.new("c"), self.new("n")
            self.add(f"%{c} = gt %n, 0:i64")
            self.add(f"if %{c} {{")
            self.add(f"%{n} = sub %n, 1:i64 !1")
            args[0] = "%" + n
        results, into, lines = [], [], []
        for t in f.results:
            if t.endswith("[>..]"):
                x = self.new("x")
                self.add(f"local @{x}: {t}")
                into.append(x)
            else:
                results.append((self.new("v"), t))
        text = (", ".join("%" + v for v, _ in results) + " = " if results else "") + f"call {f.name}({', '.join(args)})"
        text += (" with " + ", ".join("@" + h for h in handed) if handed else "") + (" into " + ", ".join("$" + x for x in into) if into else "")
        text += " !1"
        for x in into:
            self.add(f"build init @{x} as ${x} {{")
        self.add(text)
        self.add("}" * len(into))

        def after():
            self.values += [(v, t, self.depth) for v, t in results]
            built = [t for t in f.results if t.endswith("[>..]")]
            self.vars += [(x, t, self.depth) for x, t in zip(into, built)]
            self.block(r.randint(0, 3))

        if self.f.name != "main":
            self.inside(after)
            self.add("} else { }")
        else:
            after()


def program(seed):
    return Program(seed).text


if __name__ == "__main__":
    print(program(int(sys.argv[1])), end="")
