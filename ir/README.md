# HIR reference

HIR is the form a Goose program takes right after type checking. This file says
what it consists of and what each operation means, and what [MIR](#mir), its next
form, has besides. [The design](../docs/design/ir.md) says why, and
[readings.md](readings.md) says how the spec is taken where it leaves something
open.

| File | |
|---|---|
| [hir.h](hir.h) | the data structures, and [the table of operations](#what-operations-do) |
| [does.h](does.h) | answers what an operation does, by that table |
| [hir_text.h](hir_text.h) | the text form: printer and reader |
| [flow.h](flow.h) | goes through a function the way it runs, for the verifier and the two analyses |
| [verify.h](verify.h) | the verifier: whether a module is what this file says |
| [assigned.h](assigned.h) | whether [every variable has a value](#variables-without-a-value) when it is used |
| [interp.h](interp.h) | the interpreter: runs a module, and checks what the verifier cannot |
| [uses.h](uses.h) | which [globals](#globals) each function uses and reaches |
| [leads.h](leads.h) | [where references lead](#where-references-lead), without the roots, and a run that is compared with that |
| [translate.h](translate.h) | the translator: makes HIR of a program that the type checker has accepted |
| [from_goose.cpp](from_goose.cpp) | from a file to HIR: the compiler's parser and checker, then the translator |
| [lower.h](lower.h) | makes [MIR](#mir) of HIR |
| [exits.h](exits.h) | writes out [what an exit does](#what-an-exit-does), for lower.h |
| [named.h](named.h) | which of a function's own arrays are [built where the caller wants a result](#mir), for that |
| [main.cpp](main.cpp) | `goose-ir`, the program that works on it |
| [plan.h](plan.h) | how the functions of a program are called, and [how many data stacks it needs](#a-whole-program) |
| [c.h](c.h) | prints a function in MIR as [C](#c-from-hir) |
| [whole.h](whole.h) | prints [a whole program](#a-whole-program) with that |
| [mixed.h](mixed.h) | what a function has to keep to [among those of the compiler's own generator](#beside-the-other-generator) |
| [inplace.h](inplace.h) | which arrays of a fixed size [need no variable of their own](#arrays-of-a-fixed-size) in that |
| [fold.h](fold.h) | which values [need no variable](#values-that-stand-where-they-are-used) in that |
| [with_goose.cpp](with_goose.cpp) | `goose-with-ir`, the compiler with that in it. It chooses which functions |
| [patched.cmake](patched.cmake) | makes changed copies of the compiler's files, for `goose-with-ir` ([with_ir.cmake](with_ir.cmake)) and `goose-ir-past` ([past.cmake](test/past.cmake)) |
| [test/](test) | programs written in HIR by hand and in Goose, and the test scripts |

```sh
cmake --build build --target goose goose-ir goose-ir-shape goose-ir-past goose-with-ir
build/ir/goose-ir print ir/test/programs/receiver_push.hir     # --types adds types
build/ir/goose-ir verify ir/test/programs/receiver_push.hir    # says what is wrong
build/ir/goose-ir run ir/test/programs/receiver_push.hir       # does what the program does. --call 'NAME(1, 2)' calls what it exports after that
build/ir/goose-ir check ir/test/programs/receiver_push.hir     # which variables may have no value
build/ir/goose-ir leads ir/test/programs/receiver_push.hir     # where references may lead
build/ir/goose-ir mir ir/test/programs/receiver_push.hir       # as MIR. --mir verifies or runs that
build/ir/goose-ir c ir/test/programs/receiver_push.hir         # as C
build/ir/goose-ir print --debug ir/test/goose/forms.goose      # the same with a Goose program
build/ir/goose-ir functions ir/test/single/parts.goose         # which of its functions are covered
build/ir/goose-ir print --functions ir/test/single/parts.goose # each of these by itself
python ir/test/run.py --goose-ir build/ir/goose-ir
python ir/test/functions.py --goose-ir build/ir/goose-ir
python ir/test/does.py --goose-ir build/ir/goose-ir
python ir/test/assigned.py --goose-ir build/ir/goose-ir-past
python ir/test/leads.py --goose-ir build/ir/goose-ir
python ir/test/compare.py --goose-ir build/ir/goose-ir --goose build/goose    # every test, both ways
python ir/test/compare.py --goose-ir build/ir/goose-ir --goose build/goose --random 2000 --seed 1
python ir/test/whole.py --goose-ir build/ir/goose-ir --goose build/goose               # C from HIR alone
python ir/test/whole.py --goose-ir build/ir/goose-ir --goose build/goose --random 2000 --seed 1
python ir/test/whole.py --goose-ir build/ir/goose-ir --goose build/goose --native
python ir/test/mixed.py --goose-ir build/ir/goose-ir --goose build/ir/goose-with-ir    # C from HIR beside other C
python ir/test/mixed.py --goose-ir build/ir/goose-ir --goose build/ir/goose-with-ir --random 2000 --seed 1
python ir/test/mixed.py --goose-ir build/ir/goose-ir --goose build/ir/goose-with-ir --native
python ir/test/measure.py --goose build/ir/goose-with-ir      # speed, size, and depth of recursion
```

`--random` makes up programs, and `--native` takes gcc and clang, as far as they are there.
With `-O 2`, `compare.py` lets the compiler inline.
Nothing runs these tests by itself yet, not even CI, so they have to be run by hand
after a change to the compiler.

A test goes where it fits first:

| In [test/](test) | |
|---|---|
| `goose/*.goose`, [failures.py](test/failures.py) | Goose programs that have to do the same both ways: the first by topic, the second small ones that fail |
| `goose/*.hir` | the HIR that the translator has to make of the program beside it |
| [covered.txt](test/covered.txt) | the programs in the compiler's own tests and samples that have to be covered |
| `single/*` | programs with the HIR of [each function by itself](#each-function-by-itself): one that is not covered as a whole, one with functions that C can call, and one in which some are never reached |
| [functions.txt](test/functions.txt) | the functions in all of the compiler's tests, samples and benchmarks, and in `goose/` and `single/`, that have to be covered. [functions.py](test/functions.py) tests them, and writes that file |
| [randoms.py](test/randoms.py) | writes random programs |
| [whole.txt](test/whole.txt) | the programs in the compiler's own tests, samples and benchmarks and in `test/` here that have to become [C as a whole](#a-whole-program). [whole.py](test/whole.py) tests them, and writes that file. It runs the texts of `runs.py` and `programs/*.hir` as C as well |
| `mixed/*` | programs for [C from HIR](#c-from-hir): each is run with many choices of which functions come from HIR |
| [printed.txt](test/printed.txt) | the functions in all of the compiler's tests, samples and benchmarks whose C has to come from HIR. [mixed.py](test/mixed.py) tests them, and writes that file |
| `speed/*` | programs that take about a second, for [measure.py](test/measure.py), which says how the C from HIR compares with the other one. It is no test: only `mixed.py` can fail |
| `WRONG` in [run.py](test/run.py) | programs that the compiler itself gets wrong, with what is right |
| [runs.py](test/runs.py) | small HIR programs, with what they do |
| [places.py](test/places.py) | Goose functions that return arrays by their names, with what MIR has to do with those, and how many elements are copied |
| [wrong.py](test/wrong.py) | HIR that the verifier has to refuse, or to accept |
| [shared.py](test/shared.py) | the same as in `runs.py` and `wrong.py` for modules with [globals and C functions](#globals), and calls from the command line |
| [libraries.py](test/libraries.py) | programs that [a program in C starts and calls](#a-program-for-c), for `whole.py` |
| [does.py](test/does.py) | leaves out one thing in [the table of operations](#what-operations-do) at a time, which the interpreter has to notice in one of the HIR programs here |
| [assigned.py](test/assigned.py) | programs that use variables without a value, with what the checker and [the analysis](#variables-without-a-value) have to say. It also takes the compiler's own tests of that, those in [unassigned.txt](test/unassigned.txt) at least, and random programs from [unassigned.py](test/unassigned.py) |
| [leads.py](test/leads.py) | programs with the places that [their references may lead to](#where-references-lead). It also runs those of `failures.py`, `WRONG`, `runs.py`, `goose/`, `programs/` and `covered.txt`, and random programs from [leading.py](test/leading.py), to see that no reference leads elsewhere |
| `programs/*.hir` | longer HIR programs written by hand, with what they print in `.out`, and most as a `.goose` that does the same. Every operation that `goose-ir ops` lists has to occur in them |
| [types.hir](test/types.hir) | what `goose-ir print --types` has to give |
| [shape.cpp](test/shape.cpp) | modules that cannot be written as text, and random ones |

It covers part of the language so far: integers and booleans, locals and globals, control
flow, calls and captured variables, functions in C and for it, references and slices, fixed-size arrays and
those that grow, of fixed-size elements, `defer`, `return … from`, text
constants and `print`. Among what does not fit yet are the default value of a
slice, `str` and `format`, and `check_length`, which depends on the size of the
stacks.

The translator covers all of that, with blocks that are passed to functions,
`assert`, `abort` and `exit`. A program with anything else is given up as a
whole, with what was in the way after `not covered: `, or it is made into HIR
[function by function](#each-function-by-itself). What a program neither
uses nor needs to run is left out, whatever it is: a function that is never
called, or a `1.5` as a statement. An exported function and a
`thread_fn` count as used.

## A module

```
module debug
file 0 "prog.goose"
file 1 "stdlib/std.goose" library

fn half(%n: i64) -> i64 !3 {
    %h = div %n, 2:i64 !4      // !4: line 4 of file 0. !1:4 is line 4 of file 1.
    return %h
}
```

`debug` or `release` is part of the module, since it decides what overflow
does. The program starts at `main`, which takes nothing and gives nothing, once [its globals](#globals)
have their contents. A program that [C calls](#a-program-for-c) needs no `main`.

A function is one specialization. Functions have unique names in a module, and
values, storage, sinks and labels in their function, so two of the same name in
the source get a suffix: `each#2`. A name starts with a letter or `_`, and goes
on with letters, digits, `_` and `#`. A function's may be several of those,
joined by dots.

Layout and `//` comments mean nothing. The printer writes one operation a line.
Blocks, with the function's body as the first, and types may be nested 1,000
deep.

**Positions.** Every call has one, and every operation that can abort in some
build.

**A failure** ends the program with exit code 1 and one line on standard error,
`goose runtime error: MESSAGE (FILE:LINE)`. The position is the operation's. If
that is in a `library` file, it is that of the innermost active call at a
position in one of the program's own files
([spec §9.3](../docs/goose_spec.md#93-what-the-runtime-still-checks)), but no further out than a function that C can call, whoever has called it.
Recursion without end fails as well, with `native call stack overflow` and no
position, or runs forever ([reading 10](readings.md#10-running-out-of-stack)).

**A mistake** is what this text says may not happen, such as dividing by 0, or
using a reference after what it refers to has ended. It is not a failure of the
program, which has a message of its own, but an error in the HIR: a check is
missing, or something was translated wrongly. (Or the checker let a program
through that the spec does not allow.)

The verifier finds what the text of a function shows by itself. It does not
look at numbers and conditions: to it, a loop may run any number of times, and
an `if` go either way. Of the functions called it knows only which storage they
are handed, and where a `return … from` in them may go. The interpreter finds
the rest: false claims, references used too late, too few or too many elements
built, and whatever depends on what a function does to storage it captures, or
on two references being to the same array.

`goose-ir run` prints what the program prints, and ends with its error and its
exit code. A mistake it reports after `mistake: `, with exit code 2. It can also
have to give up, on an array of more than 16 million numbers and the like. That
is reported after `stopped: `, with exit code 3, and says nothing about the HIR. With
`--copied`, its last line on standard error says how many elements `copy` and `move` have
copied, and how many a call in MIR would have to, because they are not where the caller
builds. Those that a `return … from` brings count each time that they are put aside, or moved down.
Where a function that is HIR has its results, nobody can say.

### Globals

```
const @::primes: i64[3] = [2, 3, 5]
global @::count: i64
global let @prog::names: u8[:][>..] static
global @::at: i64& in @::count

start fn start() uses @::primes, @::count, @prog::names, @::at {
    %v = load @::primes[0:i64 < 3:i64]
    store init @::count, %v
    build init @prog::names as $n { … }
    %r = ref @::count
    store init @::at, %r
    return
}

fn next() uses @::count reaches @prog::names !7 { … }
```

A **global** is storage that is there as long as the program is. Its name has a `::` in it, which no other name has.
`let` is one that gets no other value by its name. By way of a reference it can, and what is in it can change. It can have [roots](#roots), which name only
globals and `static`.

A `const` has its contents from the beginning, and they never change. They are integers, booleans, or arrays of a fixed
size of those, and are written out: the elements in brackets.

**One function gives the others their contents**, the `start fn`. It runs before `main`, takes and gives nothing, and
nobody calls it. `store init` and `build init` of a global are only in there, one for each, in the order in which the globals
are declared, on each way that gets to a `return`, and not in a `defer` that only the `return` runs. If the program ends before that, the rest have none. Until its turn has come, the
start and what it calls use a global for nothing. A constant can be used at any time. The verifier sees to all this.

**A function says which globals it has to do with.** After `uses` are those that it names, and those that what it calls uses. They
are storage of the function like what is handed over with `with`, but are not handed over. (There can be more of them than that,
once a pass has taken out what named one.) After `reaches` are others
that it, or what it calls, may get to by a reference, in the order in which they are declared. So one that is neither is not touched by a call. The verifier compares `uses` with
the text. Who makes a module fills in `reaches` with [uses.h](uses.h), by way of [where references lead](#where-references-lead).
For a module that has all of the program, `verify` works it out again, and says so if something is missing. A run finds
it, too: `nobody says that it gets to @::g`.

### Functions in C, and for C

```
extern fn put(%c: i32) -> i32 = "putchar"
extern pure fn size(%c: i32) -> i32 = "size_of"
export "counter_add" fn add(%n: i64) -> i64 uses @::count !9 { … }
```

An `extern fn` is in C, and called by the name after the `=`. That can do anything to what C has, and nothing to what the
program has: C is given only numbers yet. `pure` is what the program says of it
([spec §7.10](../docs/goose_spec.md#710-extern-fn)). The C says it to its compiler (`GS_PURE`), and nothing else goes by it so far. `run` stops at such a call,
with `stopped: it calls put, which is in C`.

A function that is **exported** under a name can be called by C, one call after another, once `main` has returned, or instead of a
`main`. What passes between C and a program are integers and booleans, and one result at most. `goose-ir run --call
'counter_add(5)'` does such a call after that, and prints what it gives, and can be there several times.

### Each function by itself

A module does not need to have all of the program:

```
declare fn half(%n: i64) -> i64 !3
declare fn guarded(%n: i64) -> i64 return from {} !7
declare fn step(%k: i64) with @n: i64 return from { search, ? } !12
export fn sum(%n: i64) -> i64 !19 { … }
```

A function that is **declared** has its body elsewhere. After `return from` is what the
body would show about returns that [leave another function](#calls-and-returns). Without
it, there is no `return from` in the function, nor in what it calls. In braces are the
functions that those can leave, except for itself. `?` is for any that are not in the
module, since HIR has no form for what they give, for example. With nothing in the braces,
each ends within a call of the function. All of this may be more than what ever happens: it
is what the type checker knows of the function.

What of the program is not in the module is said by its first line. `module debug lacks start`:
what the program does before `main`, to give its global variables their values. `module debug
lacks functions`: some of the functions that it can get to. `lacks start functions`: both.

An exported function without a name for C, as `sum` is here, can also be called by what is not in the module: by C in a way
that has no form yet, by a new thread, by a function that is not covered, or by what gives a global variable its value. If C
or a new thread can get to a function, also by way of others, there are no roots in it: the checker has not seen what
such a call gives it.

A `checkfree fn` is one that the program declares so ([spec §7.14](../docs/goose_spec.md#714-checkfree-fn-no-bounds-check-left)).
Nothing here judges that: it says what the program has claimed.

`--functions` makes each function of a program into HIR that can be, with declarations of
what those need of the others, and `goose-ir functions` lists them. A function whose own
parameters, results or captured variables have no form in HIR cannot be declared, and so
none that calls it, or returns to it, is covered. Where a program is covered as a whole, its
functions are the same both ways, but for one thing: a function that is only called where the
program never gets also counts here. If it is not covered, the module lacks it, and what it
calls is exported. By itself, no function with a global or a function in C is covered yet.

A run stops at a call of a declared function, and does not begin if the module lacks `main` or
what comes before it. `check` and `leads` need all that a program does. Neither covers a module
that lacks something or has a declared function. Nor does `leads` cover one with a function that is exported without a name
for C, or `check` one with an exported function that captures variables.

## Names

| | |
|---|---|
| `%x` | A **value**. Given once, by an operation, a parameter or a binder. |
| `@x` | **Storage**: a local, storage the caller hands over, or a [global](#globals), which has a `::` in its name. |
| `$x` | A **sink**: an array or a line of text being built. |
| `:x` | A label. |

**Types** are written as in Goose: `bool`, `i8` to `u64`, `T[4]`, `T[>..]`,
`T[:]`, `T&`. There is no `const`, which the checker has already enforced, and
there are no references to references. Goose's `T[>..<]` is a `T[>..]` too:
which of them may shrink, and where, the checker has enforced as well. A value
has any type but `T[>..]`, which is only ever storage or being built. Immediates
carry their type: `1:i64`, `true`. Indices, bounds and lengths are `i64`.

A type that is or holds a reference or a slice can have [roots](#roots) after
it.

**A value** can be used after its definition, up to the end of the block that
the definition is in. If that is the block of a `build`, `print` or `scope`,
which has no way on but through its end, the value can be used after it too, up
to the end of the next block out, and so on. Every other block (of an `if`, a
loop, a `block`, a `return`, a `defer`) keeps its values to itself, even where
one could tell that the definition must have run. What an operation gives is
there once all of the operation is done, and a binder is there from the start of
its block, anew in each iteration.

**Storage** begins where its `local` runs, without contents, and ends when the
block holding the `local` is left. Running the `local` again, in the next
iteration or a recursive call, makes new storage. Storage may not be read,
changed or referred to before it has contents, on whichever way the program got
there. There are two exceptions. It may be handed to a function that captures
it, which may be what gives it contents, unless it is a `T[>..]`: only its own
function builds that. And an array of a fixed size can be filled in parts:
before it has contents its elements may be stored, referred to and sliced, and
each may be read once it was stored. That never makes them the contents of the
array. To use it whole, it has to be built, or stored whole.

Storage that is `once`, as in `local once @x: i64` or `with once @x: i64`, is a `let`
that was declared without a value. It is stored whole, or built, only once after each
time its `local` runs, whichever function does that. A store through a reference to it,
or to one of its elements, does not count.

Storage handed over as `own` is the function's from then on, and ends with it.
References that were made before may not be used any more.

**A reference** is storage and a position in it. A slice is that and a length.
Neither may be used at all once the storage has ended. Once an element that it
leads to has been removed, nothing may go through it any more, but it can still
be stored, handed on and compared. A later `push` in the same place makes a new
element, and does not bring the old one back, though a reference to the one is
equal to a reference to the other.

**A sink** can be written, or handed to a call, inside the region that names
it, but not in a `defer` there. It has no other use.

## Places

A place says where something is: `@a`, `@a[%i < %n]`, `%r.*`, `%r.*[%i < %n]`,
`%s[%i < %n]`. It starts at storage, or at a value that is a reference or a
slice. Each step goes through a reference (`.*`) or to an element.

**Finding a place reads no memory.** So the only step through a reference or a
slice is the first, from a value. To go further, load the next reference first.
That keeps the order of evaluation visible:

```
%recv = load @r                           // r.push(change()): r is read first
%e = call change() with @r, @b
push %recv.*, %e
```

The one exception is the path of a `for` ([below](#loops)).

**An index says what it was checked against.** In `@a[%i < %n]`, `< %n` is a
claim and not a check: the check is an operation of its own, before it.

```
%n = len @a
%i = call next()
check.bounds %i, %n !7
%v = load @a[%i < %n]
```

A claim that is false is a mistake, even if the index is in range, and so is an
index out of range. If a pass removes a check that was needed, the claim fails,
even where the array has grown in the meantime. Such a pass has to leave
something in the check's place while it is tested, since the access may come
later than the check, or never. For an array of a fixed size, the claim is that
number itself.

## Roots

Where a reference or slice may lead is said after the type, for storage, for
parameters and for results:

```
fn pick(%a: i64& in #1 exact, %b: i64& in #2 exact, %first: bool) -> i64& in #1 | in #2 !4 {

fn gather(%r: i64& in #1) with own @found: i64&[>..] in #1 | in #2 given in #2 {

local @s: i64[:] in @a | in @b
```

| Root | What it leads to |
|---|---|
| `in @x` | `@x`, or something in it. |
| `in #1` | The storage that class 1 stands for, or something in it. |
| `outlives @x`, `outlives #1` | Something in storage that ends no earlier than that. |
| `static` | Text. All text counts as one storage here. |
| `nowhere` | It could hold references or slices, but has none in it. |

One of the roots has to be true, for each of the references or slices if it is an
array. Without any, nothing is claimed. A place is there only once, and
`nowhere` only by itself. `in @x of f`, `outlives #1 of f` and so on mean the
storage, or the class, of another function that is running, whichever of its
calls that is.

A **class** has a number, from 1, and stands for storage of the caller's. Which,
is said by the parameters that have it as their only root. In a call
`pick(%x, %y, true)`, class 1 is what `%x` leads into, and class 2 what `%y`
does. If two parameters are `in #1`, they lead into the same storage. An array of
references can lead into several, and is then `outlives #1`: the class is the one
that ends first. If such an array is empty, there may be no storage at all.

An array that is handed over as the function's own can get more roots from what
the function puts into it. So it has those of all that is ever in it, as any
storage has, and after `given` those of what is in it when the function begins.
Only the latter say what a class is.

Roots are what the checker found out, and a pass may rely on them. Like the
length in an index, **a root is a claim**. The verifier sees to it that there is
what it names, and for `in @x` that `@x` can have in it what the type refers to.
The interpreter compares it with where the reference leads: when it goes into the
storage, by a `store`, `push` or `build`, also through a reference; when a
function is called, for its parameters and what is in the storage that it is
handed; and when it returns, for its results. Storage that is captured keeps the
roots that it has in its own function. So whatever the function that captures it
says about it is only looked at when that is called.

Two different classes can be the same storage, unless more is known. What every
caller knows of a parameter comes after its root:

* `exact`: which storage it leads to. In each call the checker had a root that
  was `in`, and no bound. Nothing checks this by itself.
* `distinct`: that too, and it is not the storage of any other class that has a
  `distinct` parameter.

These come after `in #n`, of a parameter that is not an array.

What is computed on the way has no roots: the checker does not keep what it
knows about intermediate expressions. Much of it follows, though. `ref @x` leads
into `@x`, a loaded reference to where the roots of its storage say, and a call's
result to where those of the function's result say, with what the arguments lead
into for the classes. The variable of a loop has none either unless it is in
storage: it leads to where what the loop goes over does.

## Operations

`P` is a place, and `%x` a value or an immediate. `A` is a place that holds an
array, or a slice value: a slice in storage is loaded first.

### What operations do

The table of operations in [hir.h](hir.h) says of each what it does to storage, and where references go.
Who has to know that of any operation asks [does.h](does.h): the verifier, both analyses, the lowering to MIR, and what
the C is printed from. What only one operation has is still where that one is dealt with. `goose-ir ops --all` prints it, a line for each: its name, its operands, its flags, what it does, and
where references go.

```
pop|p|T|r-|*0>%
copy|$a||+ rn|*[1>0
```

`pop` reads its operand 0 and may make it shorter, and a reference that was in it is in the result then. It claims
something without a test: that the array is not empty. `copy` makes what its sink builds longer. It reads its
operand 1 and that array's length, and the references in its elements go to where the sink builds.

| To an operand | |
|---|---|
| `r` | What is in it is read. |
| `n` | How long it is, is read. |
| `R` | Both, and that of all that leads on from there. |
| `w` | What is in it changes. If this stands alone, all of it is written, and nothing of it has to be there. |
| `+` `-` | It may get longer, at its end, or shorter, if only for a while. |
| `0` | It has no contents any more. |
| `a` | A new reference leads into it. The table does not say this: it follows from where references go. |

This is about the storage that a place ends in, that a slice or a reference leads into, or that a sink builds. Some
of it goes without saying: on the way to a place, each reference and slice in storage is read, and so is the length of each
array that grows. The length of a slice is a part of it, and no array's. What changes an array at its end, `+` or `-`, goes by its
length, too, and that has no letter of its own. What an operation does by its blocks, those say. A
region does what it does from its beginning to its end, and a loop in each round. An exit in HIR also does what
is in the defers that it runs, gives up what is being built in the blocks that it leaves, and ends their storage. A call can do anything to what it is handed;
[`leads`](#where-references-lead) says what it really does.

| From | Goes |
|---|---|
| `1` | the value that operand 1 is |
| `&0` | the place that it is |
| `*0` | what is in that place |
| `[0` | the elements that it has |
| `*[0` | what is in those |
| `t` | text |

After the `>` is where it goes: `%` for the result, or for what a round of a loop gets, or the number of the place
or sink.

The interpreter compares what it does to storage with this, in every run, and what an operation claims, writes to the
output or ends. If the table does not say it, that is a mistake, `… which the table does not say`. Where references go
is only compared by [`run --leads`](#where-references-lead). So a new operation has to run with that to show that
it is described. The interpreter cannot see that the table says more than what happens. That keeps a pass from doing something, or
makes the verifier refuse what is right: it takes an operation that has `w` alone for a first store, and wants a position where the table
says that the program can end. Nor is it asked of the table that there can be no more room, for a call, an array or a line of text.

### Storage and memory

| | |
|---|---|
| `local @x: T` | New storage, without contents. |
| `%v = load P` | |
| `store P, %v` | The first store to a local gives it its contents. |
| `store init @::g, %v` | Gives [a global](#globals) its contents, in the `start fn`. |
| `%r = ref P` | A reference to P. |
| `%n = len A` | The number of elements. |
| `%s = slice A, %lo, %hi, %n` | A view of the elements from `%lo` up to `%hi`. `%n` is the length they were checked against, a claim like an index's. |
| `%s = text "…"` | A `u8[:]` of these bytes, which are there as long as the program runs, and never change. The same bytes are in the same place, whichever `text` gives them. |

Storing a fixed-size array copies it whole, as if the value were complete
first.

### Integers and booleans

Both operands have the same type, except in a shift. Arithmetic is done in that
type, and gives it; comparisons give a `bool`. Signed overflow aborts in a debug
build and wraps in a release build. Unsigned arithmetic wraps in both
([spec §6.2](../docs/goose_spec.md#62-integer-semantics)).

| | |
|---|---|
| `add` `sub` `mul` `neg` | `neg` only of a signed type. |
| `div` | Rounds toward zero. The divisor may not be 0 (`check.divisor`). The smallest `i64` divided by -1 aborts in both builds; for narrower types that is an ordinary overflow. |
| `mod` | Euclidean: from 0 up to the divisor's magnitude, whatever the signs. The divisor may not be 0. It never overflows. |
| `and` `or` `xor` `inv` | On the bits of integers. |
| `shl` `shr` | Of the first operand's type, and gives it. The count is of any integer type, and only its low bits count (`%n` and width - 1). `shl` drops the bits that leave the type, `shr` copies the sign bit of a signed type. They never abort. |
| `not` | Of a `bool`. |
| `eq` `ne` | Of integers, two bools, two references (the same storage and position) or two slices (that, and the same length). In C, that is the address: where one array ends, another one can begin. So whether two empty slices of different arrays are equal depends on where both happen to be; here they are not. |
| `lt` `le` `gt` `ge` | Of integers, signed or unsigned as their type is. |
| `%w = conv T, %v` | Between integer types. Goose's `as`, and its implicit conversions: a value that does not fit aborts in a debug build and loses its high bits in a release build. A narrower signed value is sign-extended. |
| `%w = wrap T, %v` | The same without the abort. Goose's `as!`. |

| What aborts | Message |
|---|---|
| `add` `sub` `mul` `div`, in a debug build | `integer overflow (debug): 100 + 100 at i8` |
| `neg`, in a debug build | `integer overflow (debug): -(-128) at i8` |
| the smallest `i64` divided by -1 | `integer overflow in division` |
| `conv`, in a debug build | `as conversion out of range (debug): 300 as u8` |

### Checks

Each aborts, or does nothing. A check can be removed once it is proven. The
operands are `i64`, but `check.divisor` takes any integer and `check.assert` a
`bool`. The length %n is a length: that it is not below 0 is claimed, and not checked.

| | Aborts unless | Message |
|---|---|---|
| `check.bounds %i, %n` | 0 <= i < n | `index … out of bounds (length …)` |
| `check.slice %lo, %hi, %n` | 0 <= lo <= hi <= n | `slice bounds out of range` |
| `check.divisor %d` | d is not 0 | `division by zero` |
| `check.pop %n` | n > 0 | `pop on empty array` |
| `check.pop_n %k, %n` | 0 <= k <= n | `pop_n count negative or beyond the array's length` |
| `check.resize %k` | 0 <= k | `resize to a negative length` |
| `check.shrink %k, %n` | k <= n | `resize growth requires a fill value` |
| `check.assert %c` | c | `assert failed` |

### Arrays that grow

| | |
|---|---|
| `push P, %v`, `%r = push P, %v` | Adds an element, and gives a reference to it. |
| `pop P`, `%v = pop P` | Removes the last element, and gives it. The array may not be empty (`check.pop`). |
| `truncate P, %n` | Keeps the first `%n` elements. 0 <= n <= length. |

The elements of an array of references are references already, and there are
none to those. So there `push` gives nothing, and `for ref` is not for them.
Goose's `a.push(r)` then gives `r`, and its `for &e in a` is a plain `for`.

### Building

An array that is too long, or of a length not known, to be a value is built
where it will stay, by a region that writes it from front to back:

```
build init @a as $a {
    write $a, 1:i64
    %x = call f()
    write $a, %x
}
```

| Region | When its end is reached |
|---|---|
| `build init @x as $d { … }` | The elements become the contents of `@x`, a local of this function that had none. |
| `build assign P as $d { … }` | They become the contents of P, **which was emptied when the region was entered**. |
| `build append P as $d { … }` | They join P, all at once. |
| `build result 1 as $d { … }` | They become that result of the [return](#calls-and-returns) around it. |

| In the region | |
|---|---|
| `write $d, %v` | Adds an element. |
| `copy $d, A` | Adds the elements of an array or slice. After that can be `unasked`: the program does not ask for this copy, and HIR has no other way yet to have the elements there. In MIR, `moved` is what a `move` has become. |
| `move $d, @x` | The same, and all that is in a `build result`, for a `T[>..]` that the program returns by its name: `return x`, and not `return copy(x)`. It may have been built there from the start ([spec §7.3](../docs/goose_spec.md#73-return-values-and-result-placement)). `@x` stays as it is. |
| `call f() into $d` | Adds the elements of an array that a call returns. |

**What a region has built is its own until its end is reached.** An exit that
leaves it (`return`, `break`, `continue`, a `return … from` that passes
through) drops that, and does nothing else. What was done before stays done: P
was emptied by a `build assign`, and may have changed before the first `write`
of a `build append`.

A `build init`, `build assign` or `build result` may have another region for the
same target in it. That is for an exit that brings a value of its own. In
`x = block { [1, if c { break [7, 8]; } else { 2 }] }`, the inner region ends and
x is `[7, 8]`. Then the `break` leaves the outer region, and drops its `[1]`. So
once the inner region has ended, the outer one may neither be written nor end:
it can only be left. If an exit leaves the inner one instead, the outer one goes
on. In the end a local has had contents built once, and each result of a return
as well, whichever way was taken.

**Where a value cannot be built so, a local always works.** The value is built
in the local, the blocks are left, and then it is copied to where it belongs. In
`xs.append(block { xs = [5, if c { break f(); } else { 6 }]; … })`, nothing can
be appended to `xs` where `f` is called, because `xs` is being assigned to.
(That is `over` in [exits.hir](test/programs/exits.hir); `past` has an exit that
gives up another.)

* `build init` is also how a fixed-size array is made, with exactly as many
  elements as its type says. The others are for a `T[>..]`. While it is being built, nothing may use it
  or a part of it, also not by a reference: its elements may be there one after the other, or all at the end.
* While a `build assign` is open, nothing but another such region in the same call of
  the same function may use P, under this name or another, in a function that is called
  or in a defer. Nor may P be handed to a call.
* While a `build append` is open, P is an ordinary array without the new
  elements. But from the first `write` or `copy` on, or from where a `call …
  into` begins, the new elements are being built behind it. Until the region has
  ended or been left, and the defers in it have run, P may have no `push`, `pop`,
  `truncate`, `build assign` or `build append`, whatever that would do. Its
  elements can still be changed.
* In general, a region is not written, nor its sink handed to a call, while one
  further in for the same target is open.

### Printing

```
print as $t {
    render $t, @a
    render $t, " "
    %n = len @a
    render $t, %n
}
```

`print` builds a line of text, and writes it with a newline when the region
ends. An exit out of it writes nothing. Each `render` adds the text of a
value, of what is at a place of any type, or a constant, as it is at that
moment: in `print(a, " ", grow())`, a push in `grow` comes too late to show. The
text is that of [spec §3.7](../docs/goose_spec.md#37-strings): a reference shows
what it refers to, and an array of `u8` its bytes, or a quoted text where it is
an element.

### Calls and returns

```
%p, %q = call f(%a, 1:i64) with @c into $d
```

* In parentheses, a value for each parameter.
* `with`: storage, for the storage the function lists after its own `with`.
  That is a variable of an enclosing function which this one names, or which
  one that it calls needs in turn. Or, marked `own`, it is a `T[>..]` passed by
  value. The caller builds that in a local when the argument's turn comes, and
  does not touch it again. No region that builds in it may be open.
* `into`: a sink for each result that is a `T[>..]`, in order.
* On the left, a name for each of the other results, in order.

```
return %x, 2:i64                    // no result is a T[>..]
return {                            // -> i64[>..], i64
    build result 0 as $r { … }
    produce %x                      // the other results, in order
}
return from f, %x                   // both forms, for another function
```

`return from f` leaves the innermost active call of `f`, and gives that call its
results. In `f` itself there is none: that is a `return`.

**A return owns its results.** Those built in its region are for that return
alone. If another exit leaves the region, they are dropped, finished or not. In
`return [1], if c { return [7, 8], 9; } else { 2 };`, the inner return finishes
its two results and then leaves the outer one, whose `[1]` goes with it.

### Control

| | |
|---|---|
| `if %c { … } else { … }` | `%v = if %c -> T { … }`: each branch that reaches its end has a `produce`. |
| `scope { … }` | Only a scope. |
| `block :l { … }` | Can be left with `break :l`. `%v = block :l -> T { … }`: its end has a `produce`, and each break a value. |
| `loop :l { … }` | Repeats until it is left. `%v = loop :l -> T { … }`: each break has a value. |
| `produce %v` | Ends the block it is in, as the value of the `if`, `block` or `return` around it. |
| `break :l`, `break :l, %v` | Out of any loop or a `block`. |
| `continue :l` | On to the next iteration. |
| `defer { … }` | Runs the block when the block that the `defer` is in is left. No exit may leave it. Nor may it call a function with a `return from` in it or in what that calls, even one that goes no further: another may be under way ([spec §6.6](../docs/goose_spec.md#66-defer)). It may end the program. |
| `abort "text"`, `abort %s` | The text of an abort may be a slice of `u8`. |
| `exit %c` | Ends the program with that code. |
| `unreachable` | Ends a block whose end is not reached. That is so after a `loop` that no `break` leaves, and after an `if` with both branches, a `scope`, a `block` or another operation that always runs its block, if nothing in it gets to the end or to a `break` out of it. (Not after a `defer`, whose block only runs later.) Nor is it reached if there is a call before it that never returns. The text does not show that, so it is believed right after any call. Anywhere else an `unreachable` is refused. |

`produce`, `break`, `continue`, `abort`, `exit`, `unreachable` and the returns
**end their block**: nothing follows them. A function's body ends in one of
them, and so does every block that has to produce a value. No other operation
ends a block, whatever the blocks in it do: `return f([1, 2]);` becomes a
`scope` for the temporary with the `return` in it, and an `unreachable` after
that.

**Leaving a block.** Every block is a scope. When its end is reached, the defers
it has come past run, the latest first. Then its storage ends, and what it
built goes to where it belongs.

An exit first completes its value, or its results. Then it leaves one block
after another, from the innermost out to its target. For each, the defers run,
what the block was building is dropped, and its storage ends. Only then does
the target have the value.

`abort`, any other failure and `exit` leave no block: no defer runs, or goes on
running, and an open `print` writes nothing.

### Loops

| | |
|---|---|
| `for %x in A :l { … }` | A copy of each element. `for %x, %i in …` also binds the index. |
| `for ref %x in A :l { … }` | A reference to each element. |
| `count %i = %lo, %hi :l { … }` | From `%lo` up to `%hi`, which is not included. None if `%lo >= %hi`. All three have one integer type. |

`for` takes a **path**: a place that may read memory on its way (`@r.*`,
`@s` where that holds a slice, `@rows[%i < %n].*`), or a slice value. Before each
iteration it follows the path again and compares the index with the length it
finds. So pushes in the body extend the loop, and a body that points `r`
elsewhere continues it there, at the next index. To walk what `r` refers to at
the start, load `r` and use the value. How long a `T[n]` is, its type says: there
the path is not followed once more after the last iteration
([reading 26](readings.md#26-what-a-for-walks)).

The indices on a path are not evaluated again, and are not checked again
either. So where a path has read memory, it may not go on to an element, unless
that is of an array of a fixed size: neither `@r.*[%i < %n]` nor, if `@s` holds
a slice, `@s[%i < %n]`. The other loops are written out:

`for x in r[f()]`, where `r` is a variable that is a reference, first evaluates
`r[f()]` as anywhere else, with its check: `r` is loaded, then its length, then
`f` runs. After that comes a `loop`, which for every iteration, the first
included, loads `r`, checks the same index against the length there, and
compares its own count with the length of what it finds. If that is a `T[n]`, it is
a `count` from 0 to `n` that does the same in each iteration. (The loops at the end
of [loops.hir](test/programs/loops.hir) leave out the first check, since nothing
can happen between it and the second.)

## Variables without a value

A program that the type checker has accepted uses no storage before it has contents,
apart from the elements of arrays of a fixed size, and what the checker misses.
`goose-ir check` looks for that by itself, by Goose's rules
([spec §4.4](../docs/goose_spec.md#44-assignability), [§6.6](../docs/goose_spec.md#66-defer),
[§7.5](../docs/goose_spec.md#75-nested-functions-and-free-variables)),
through all the functions that `main` and the exported ones lead to. It gives a line for each place where a
rule may be broken:

| `x may be used …` | |
|---|---|
| `… before it is assigned` | |
| `… in part before it is assigned` | An element of an array of a fixed size is stored, read or referred to, or a slice is taken. By [reading 8](readings.md#8-a-local-array-or-struct-gets-its-first-value-as-a-whole), such an array has to be complete before that. With `, which the checker allows` after it, the type checker does not object: it lets a `var` be filled in parts if its elements are numbers. |

| `let x …` | |
|---|---|
| `… may be assigned already` | It is `once`, and may get a second value. |
| `… is assigned in a recursive cycle, whose calls share it` | No function of a cycle, and none that it calls, may assign a `let` declared outside of it, even if only one call ever does. |

The block of a `defer` runs at the exits, and what it assigns has a value from there on.
Besides, it has to be right where it is written, as if it ran there. What is only wrong
because of that has `, where the defer is written` after it.

The type checker stops at the first such error, so a program with one has no HIR.
goose-ir-past has a type checker that goes on. It is only there for the tests: it is
goose-ir with a few places in copies of the checker's files changed
([past.cmake](test/past.cmake)), and says on standard error what it lets pass. Its
`check --as-checker` does the analysis the way the checker does
([as_checker.h](test/as_checker.h)), and has to find what the checker finds. So where
that differs from `check`, it is the checker that does not go by the rules:

* A `defer` does nothing where it runs. So in `defer x = 1; x = 2;`, a `let` gets two
  values, and after `{ defer x = 1; }`, a use of `x` is refused.
* A call back into a function that is still being checked does nothing. So what a
  recursive function has assigned on every way out may not count as assigned.

`run --unchecked` runs a program that breaks the rules, until it uses what has no value.

HIR shows some uses otherwise than the source:

* The length of an array of a fixed size is a constant, so `a.len` and `a[0].len` use
  nothing. Neither does an array as a statement, `a;`. To the checker, all of these use
  `a`.
* `a == b`, `a + b` and the like work on elements, and `let s: i64[:] = a` is the same
  slice as `a[..]`. So these use `a` in part, where the checker sees all of it used.
* In `a[0] = f()` the element is stored after the call, which may be what assigns `a`.
  In `a[f()]` and `a[0..f()]`, too, `a` is only used after the call. The checker looks
  at `a` first.
* `x += f()` reads `x` before the call. The checker looks at `x` after it, and misses
  that `x` has no value if `f` assigns it.

## Where references lead

Roots are what the checker found out. `goose-ir leads` works out by itself where each
reference and slice may lead, from the operations and the calls, through all the functions
that `main`, the `start fn` and what C can call lead to. It gives a line for each result or loop variable that is one, or is
an array of them, one with `in` for each place that is reached through one, and one with
`over` for the elements that a loop goes over by way of a slice in storage, which can
change on the way:

```
in main, a.goose:9: %v#3 = call pick(%v, %v#2, true) !9: %v#3 leads into @a, @b
in main, a.goose:10: push %v#4.*, 1:i64 !10: in @a, @b
in main.use, a.goose:12: *%p may be *%q
in main.use, a.goose:12: %v = load %p.*[0:i64 < 2:i64] !12: %v leads into **%p
```

| | |
|---|---|
| `@a` | That storage, or something in it. A global is the same for all functions. |
| `text` | Text. |
| `*%p` | What the parameter `%p` led into when the function began. |
| `**%p` | What the references in that led into then. |
| `*@s` | What the references in `@s`, which the function was handed, led into when it began. |
| `nowhere` | Nothing: it is not reached, it is of an array without elements, or all that it could lead to has ended. |

`*%p`, `*@s` and handed storage are the caller's, and a call can hand over the same
storage under two such names. `… may be …` says of which that may be so, taking all calls
together. Of any others it never is, as long as the storage is there. Storage that is the
function's own is never one of the caller's, nor that of another call of the same function.
All this is not said of `text`, which stands for any of it.

`does rw to *%p` says what is done to one of these places after the function began, by it or
by what it calls, also if it never returns. The letters are those of [the
table](#what-operations-do). What is not said, is not done by way of that name. So of two names that may be the
same storage, what is said of either can be done to it. `a` is for references that are made here: where one that the
function was handed is kept, there is no line for.

An array is one place: which element is meant is not told apart. What a reference leads to
after its storage has ended is not said. Nor is there a line for what an operation reads by
way of an operand that is a reference or slice itself: a slice that is copied or compared,
which has a line where it is made, and what `render` finds by way of references.

`run --leads` runs a program and compares it with these answers, and not with the roots:
each reference that a function is given or an operation gives, each place that is found, the
elements that a loop goes over, what is in all storage after a reference was written or a
call has ended, which of a function's names are the same storage, and what is done to it by the
eight calls that are the innermost then.
If something is not among the answers, that is a mistake, `… which was not found`, or `… which was not found for` a
function if it is about what that does.

## MIR

In HIR an array that can grow has contents, and nothing says where they are. MIR says
that: which data stack an array has its place on, from when to when, and which stacks a
call may use. [lower.h](lower.h) makes it of HIR, one function at a time. A function
with `mir` before its `fn` is in MIR. What cannot be made into MIR yet stays HIR, and a
module can have both.

```
mir fn total(%xs: i64[:]) -> i64 !1 {
    local @all: i64[>..] !2
    take 0, @all !2
    build init @all as $all !2 {
        copy $all, %xs
    }
    %r = ref @all
    call more(%r) free 1 !3
    %n = len @all
    give @all !4
    return %n !4
}
```

All that MIR has in common with HIR means the same in both. It has no `move` and no
`defer`, an [exit](#what-an-exit-does) may leave nothing to be done, and there are these
operations besides:

| | |
|---|---|
| `take K, @x` | `@x`, a `T[>..]` or `T[n]` of the function's own, gets its place at the top of the function's data stack `K`. They are counted from 0. There is only one `take` of an array in the whole text. If the stack has not enough room left for a `T[n]`, the program ends with `data stack overflow`, before anything behind the stack is read or written ([reading 25](readings.md#25-taking-room-without-writing-to-it)). |
| `take result N, @x` | `@x`, a `T[>..]` of the function's own, gets its place where the caller wants result `N`. It counts as the `take` of `@x`, and cannot be in the block of a `return` or in a `left` block. |
| `give @x` | It ends there: the top of its stack is again where it was at the `take`. Its contents are gone, if it had any. |
| `keep result N, @x` | It ends as well, but its contents are result `N` now. Only in the block of a `return`, and not of a `return … from`. |
| `print K as $t { … }` | The text of the line is on stack `K`, from when the region begins until it ends. The stack has nothing else on it then. Each `render` puts its text at the top. |
| `drop $s` | What this region has built is given up: the top goes back to where the first `write` found it. If there was none yet in a `build append`, it stays where it is, since the array need not be the last one there. Nothing can be written after that, and the region can only be left. If a region in it has built the same array or result, that has taken the place of this one, and stays: a `build init` or `build assign` leaves the top at its end, and a `build result` has no `drop` of its own then. |
| | In a `return`, `drop $r` after the end of a `build result … as $r` gives up that result. Nothing may lie behind it. |
| `call f(%a) free N` | `f` may use the function's stacks from `N` on. Its own stack 0 is that one. |
| `call f(%a) free N left { … }` | The block is done if a `return … from` leaves the call, and there are no results then. Each call that this can happen to has to say it, and no other may. |
| `return from f { … } left { … }` | The same for a `return … from` that brings arrays: the first block builds what it brings, and the second is done when the function is left. |
| `leave` | Ends such a `left` block, and only there: the `return … from` goes on to the caller. If it ends in this function, it does so here. |
| `aside K` | Only at the start of a `return … from` or of the `left` block of a call. The arrays that are brought are on the function's own stacks from `K` on until the `leave`, one on each, and nothing else can be. |
| `fn f() cycle N` | Those with the same number can call each other, and so be called again before they are done. HIR can say it, too, and MIR has to. |

A `T[>..]` has to have a place when it is used, and so has a `T[n]` that there is a
`take` of. Without one, a `T[n]` is a variable of the function. It gets one if it has
more than 4,096 bytes, but not in a function that can call itself, where each round
would hold on to the stack.

HIR declares the temporaries of a statement before everything that the statement does.
The `take` comes later, right before the first operation that uses the array: a call
before that can have the stack. It stands in the same block, or in that of a region or a
`return` in it, but not in one of an `if` or a loop, and in that of a `print` only if nothing
comes after that before the array is given back: it would stay above the stack of the text,
which is free by then. A `take result` is never in a `return`, but before it. The `give` is at
the end of the block, and before each exit out of it. So a value that an exit brings cannot
lead into the array.

**The top of a stack** is where the next element goes. The place of a `T[n]` is all of
it from the start. For a `T[>..]` this is what the operations do besides:

| | |
|---|---|
| `push` | The top has to be at the end of the array. The element is written there, the top goes behind it, and the length is one more. |
| `pop`, `truncate` | The length gets less, and the top goes to the new end. |
| `build init`, `build append` | The first `write` or `copy` finds the top at the end of the array, and each moves it. The array has them when the region ends: its length is then as far as the top. |
| `build assign` | The same, once the array is empty. |

If a `build init`, `build assign` or `build result` takes the place of one around it, what
that has built so far is removed first.

So a stack has only one array at a time that can get longer: that of the last `take`.

**A result** that is a `T[>..]` is built where the caller wants it. `build result` writes
at the top of the stack that the call's `into` leads to: that of an array which the
caller builds, or one that its own caller wants a result on. That stack has no number
here. If the caller builds a `T[n]`, there is none, and the elements are copied there. The
caller's array gets the elements when the call has returned. Until then it is as it was,
also for what the rest of the `return` computes. What the results are built of is given back
within the `return`, when they are done:

```
mir fn last(%xs: i64[:]) -> i64[>..], i64 {
    local @a: i64[>..]
    take 0, @a
    build init @a as $a {
        copy $a, %xs
    }
    %k = len @a
    return {
        build result 0 as $r {
            copy $r, @a moved
        }
        give @a
        produce %k
    }
}
```

**An array that a function returns by its name** is `move` in HIR. If it can be built where
the result goes, from its declaration on, that is what `take result` and `keep result` are
for, and nothing is copied. Otherwise it is a `copy … moved` in MIR.

```
mir fn upto(%n: i64) -> i64[>..] {
    local @out: i64[>..]
    take result 0, @out
    build init @out as $o {
    }
    %none = eq %n, 0:i64
    if %none {
        return {
            give @out
            build result 0 as $r {
                write $r, -1:i64
            }
        }
    }
    count %i = 0:i64, %n {
        push @out, %i
    }
    return {
        keep result 0, @out
    }
}
```

[named.h](named.h) finds that for each result and each array by itself. Each `return` that
the array is there at has to do one of two things, and at least one the first:

* give the array as this result, and not change it after that in the same `return`. A call
  counts as a change if it is handed something that may lead into the array. Or
* need nothing of the array from where it builds this result on. Then the array is given back
  right before that, and the result is built in the same place.

If two arrays could be the same result and both are there at some time, the one that is
declared first is. But those results are looked at first for which no other array is ever
returned, and then those that no other array can be. The compiler decides this in its own way. It does not look at what comes later in the
same `return`, so that an array can be wrong there which that changes. And it warns that one
"is copied on return" where MIR may need no copy.

**An array that is passed by value** belongs to the function that gets it, which can make
it longer or shorter where it is. Its place still belongs to the caller. The caller's
`give` comes after the call, and goes back to where the array began.

### What an exit does

In HIR an exit runs defers and drops what is being built. In MIR it only goes somewhere else,
or takes its values along. All the rest is written out in front of it, for one block after the
other, from the innermost to the last that it leaves: what the `defer`s there do, a `give` for
each array that has its place in the block, and a `drop` for what the block builds, or for each
result that is there already in that of a `return`. A value that the exit takes along is
computed before that. The same is in the block of each call that a `return … from` can leave,
up to the end of the function.

```
mir fn among(%xs: i64[>..]&, %x: i64) -> i64 {
    local @own: i64[>..]
    take 0, @own
    build init @own as $own { write $own, %x }
    build append %xs.* as $b {
        write $b, %x
        %i = call find(%xs, %x) free 1 left !3 {
            drop $b
            push %xs.*, 0:i64       // This was a defer.
            give @own
            leave
        }
        write $b, %i
    }
    push %xs.*, 0:i64
    give @own
    return 1:i64
}
```

[exits.h](exits.h) does that before places are given out, and so each exit gets a copy of a
`defer` of its own. A `return` that takes the place of another, or of a region for a result,
first gives up what these have: in `return [1], if c { return [7, 8], 9; } else { 2 };` the
first result of the outer return is dropped before the inner one builds its own.

Each copy of a `defer` has storage of its own, and roots that lead there. If a function is
declared in the `defer`, what it says of that storage, it then says of all the copies.

A `T[n]` has all its place from the start. What has been built of it needs no `drop`, and it can
be given back within its region, if the way then leads out of there.

### What a `return … from` brings

An array that a `return … from` brings is built where the caller of its target wants it. That
is behind all that the functions on the way have on that stack, and they have something to do
yet. So there is an order to this:

1. The first block of the `return … from` builds the results.
2. The top of each of their stacks goes back to where the result begins. The result waits there.
3. The `left` block is done.
4. At its `leave`, the results are moved to where the tops are now: down, if something has been
   given back.
5. For each function on the way, 2 to 4 are done again, with the `left` block of its call.

While a result waits, nothing on its stack may get longer. Nor may an array change that is on
it while there is some of the result in step 1. Where that could be, the results are put aside:

```
mir fn fill(%xs: i64[>..]&, %n: i64) !2 {
    %k = call fail(%n) free 0 left !2 {
        aside 0
        push %xs.*, 4:i64       // This was a defer.
        leave
    }
    push %xs.*, 4:i64
    return
}
```

A function cannot tell where the target's results go. So [lower.h](lower.h) puts them aside if
an array could change that is not on one of the function's own stacks: one of its caller's, a
captured one, or one that is a result itself. For an array that a function has made on a stack
of its own nothing is needed, nor for a global, which has a stack for itself. The stacks that the results go to are further down.

### What is checked

The verifier checks, whichever way a function goes: that what is used has its place,
that no two have the same stack or the same result's place at the same time, even if both are
empty, that each is given back before its block ends or is left, that a call leaves alone the stacks that
are in use, and that a function that can be called again leaves all of them alone. An
exit may not leave a region that builds a `T[>..]` or text, or a `return` with a result that is
done, without a `drop` of it, and nor may a call. A `return` in one that has a result already
may only build the same one after that was dropped. The interpreter has the stacks as they are, with the size of
everything in bytes. It checks once more that what gets longer is at the top, that a
reference to an array is not used after its `give`, that nothing else gets the stack of a
text, that nothing gets longer on a stack where a result waits, and that a function has left
nothing but its result on the caller's stack. If only one of the two functions is in MIR, the
result is kept apart and copied. The same goes for one that a `return … from` brings, as
long as it leaves functions in HIR.

Not made into MIR so far:

* a function where results would have to be put aside, and it is not known how many: they can go
  to a function that has no HIR,
* a function where a call that may call it again finds something on one of its own stacks,
* an array whose region goes on after another one for the same array, in it, was given up: that
  has removed what the first had built. Likewise a `return` that goes on after one in it was,
* a `return` in a region that still writes to that (no program does),
* a function that leaves a `return`, where it depends on the way whether a result of it is
  done, and
* one with so many exits that there would be more than 200,000 operations, or with more than
  1,000 blocks in each other once each exit has its copy of the `defer`s.

## C from HIR

HIR is made into [MIR](#mir), and that is printed, in one of two ways: a whole program from its
module alone, or single functions among those of the compiler's own generator. What an operation
does in C is the same in both, and in [c.h](c.h). It asks what is around the function through one
interface, `Around`: names, types, how other functions are called, and what can leave a call.

### A whole program

```sh
build/goose --emit-runtime runtime.c
build/ir/goose-ir c NAME.goose > NAME.c && cc NAME.c runtime.c -o NAME -lm -lpthread
build/ir/goose-ir c --standalone NAME.goose > NAME.c      # with the runtime in it
```

What it is made from can be a Goose program, HIR or MIR. Nothing but the module is asked, so the C from a program
is the same as from its HIR as text. If it is a Goose program, what the compiler refuses only after
its type checker is refused, too: its optimizer, bounds check removal and generator run for
that, and what they make is dropped. So a `checkfree` function that keeps a check is an
error with a Goose program. HIR as text is not judged. All checks are in the C, and what is above a
`checkfree` function there says how many of an index or a slice it has itself.

There is C for all that has HIR and MIR, but not if

* a function is exported without [a name for C](#functions-in-c-and-for-c) or has no body in the module, the module lacks something
  else, or there is no `main`, or, for [a program in C](#a-program-for-c), nothing that C can call,
* a function is [not made into MIR](#mir),
* an array of more than 4,096 bytes is a value: a parameter, a result, or what a `load` gives. Or it is a
  variable that is on no data stack because nothing uses it, or a `T[0]` of such,
* a call builds a result into a `T[n]`,
* a type has more than 2^48 bytes, or
* more than 1,024 data stacks would be needed at once.

[plan.h](plan.h) works out what one function has to know of another, for any printer: how many data stacks each uses
itself and with all that it calls, which of its results the call itself gives, whether it leaves an
array as it is that comes by a pointer, and whether it has to be told where it was called
from, since [a failure](#a-module) in a library is one of the program's line. Each function
gives its text and a list of what it needs besides, and what that is called does not depend on
which function came first.

Globals are variables in C, and a constant is a `static const`. An array that can grow has a data stack of its own then, from
the first numbers on, that no function uses for anything else.

#### A program for C

```sh
build/ir/goose-ir c --header NAME.h NAME.goose > NAME.c
```

With `--header`, there is no `main` in the C, and NAME.h is what a program in C includes to start this one: `goose_init`,
`goose_exit` and the functions exported under a name, as the compiler's own `--header` has them
([spec §7.11](../docs/goose_spec.md#711-exporting-goose-functions-to-c)). `goose_init` runs the `start fn`, and `main` if there is
one. Another does nothing until `goose_exit` has been called. An exported function first looks whether the program
has been started, and whether nothing of it is running: C that Goose code has called may not call back.
So all data stacks but those of the globals are empty then, and what C calls has all of them, as `main` has.

If `GS_CHECK_TOPS` is defined for the C compiler, the top of a data stack is compared after each call that builds
there with where the array ends that it says it has built. The tests do that.

### Beside the other generator

`goose-with-ir` is `goose`, but the body of a function comes from the IR if c.h
can print all of it. The other
functions, and everything around them, come from the compiler's own generator, into the
same C file. So does all of a program that is compiled with `-g` or `--claims`. The optimizer and the
removal of bounds checks are off, for all functions: both would change the tree that HIR
was made from.

```sh
build/ir/goose-with-ir FILE.goose               # runs it, as `goose` does
build/ir/goose-with-ir -o FILE.c FILE.goose
GOOSE_IR=none build/ir/goose-with-ir FILE.goose   # nothing from HIR
```

Printed so far: functions with integers, `bool`, references, slices, arrays and `print`,
with their calls, control flow and captured variables. Not if

* it is not made into [MIR](#mir),
* an array of more than 4,096 bytes is a parameter or a result, or is copied as a whole,
* a `return … from` that brings a `T[>..]` can leave it together with functions that do not come
  from the IR ([below](#together)),
* it needs a copy that the program does not ask for: what `xs.append` gets from an `if`
  or a block is built elsewhere first,
* a call in it builds a result into a `T[n]`,
* it is a `simd fn`, or is handed a reusable array, or
* it has a type like `T[>..]&[2]` in it, and the program also has a `T[>..<]` of the same
  elements: with that, it would be one type in HIR and two in C.

What a function has to keep to so that both kinds can call each other is asked of the
compiler's generator, and not said twice: the signature, the order of the captured
variables, which data stacks a call hands on, and what follows a call that a
`return … from` can leave. No function needs more data stacks from the IR than from the
other one, unless it puts results aside, or that builds an array where a result goes which is
copied here: because it should be, or because a later call in the same `return` or in a
`defer` could change it. How long a result is, the callee says, and the top of its stack is
set by that: a function of the other generator can return with the top elsewhere, if it
changes the array after that result has been evaluated. What is only so here is in
[mixed.h](mixed.h), and which functions come from HIR in [with_goose.cpp](with_goose.cpp).

<a name="together"></a>
Some functions have to come from the same generator. While a `return … from` with arrays is on
its way, the other generator has them somewhere else, with other arrays below them. So the
functions that such a return can leave or goes to are all made from the IR, or none is. Only
those can come from either that have nothing to do with arrays that grow, but for bringing them:
they have none, are handed none and give none. `GOOSE_IR` takes all of a group or none, as it
takes the first.

Any other function can be called on the way, by a `defer` for instance, and something can lie
behind an array that it is handed then. So what changes how long an array is does the same to
the top of its stack as in the other generator: `push`, `pop`, `pop_n` and `append` move it,
and `clear`, an assignment and a `resize` that makes the array shorter set it to where the
array ends then.

All this is as good as what the other generator does. If a `return … from` leaves an `append`
that has written something, that stays behind the array there, and only luck decides what the
next operations find. With some functions from the IR it can be something else.

### What it looks like

Most of what an operation does is done by one of the functions of [the runtime](../src/runtime/runtime.h).

If a function returns just what a call in its `return` gives, the call puts the results where
its own go, and nothing is left to do after it. C compilers that optimize make a jump of that,
so that such a recursion can be of any depth.

A value is computed into a C variable, if it cannot [stand where it is
used](#values-that-stand-where-they-are-used). Values that are not needed at the same time
share one, since a C compiler that does not optimize, as TinyCC, gives each variable a
place in the function's frame. Without that, a recursion with integers got only a third as
deep as it does today.

A `count` that does nothing but `push` or `write` one value, or its counter, is not printed as a loop
of pushes, if it has to load nothing for that. If it is always the same byte or `bool`, it is a
`memset`. Otherwise the top of the stack is in a variable until the end. C compilers do not do that by
themselves if an element is a byte, since a store of one could change the top. If it does have to load
something, or to widen a number, it is only looked at before the loop whether so many elements fit, and a
byte is read in each piece as long as the gap: a C compiler can make a `memset` of it, too, and then its
size could wrap around. C compilers make one of other loops as well, such as one with two pushes, and
there nothing looks at that yet ([reading 25](readings.md#25-taking-room-without-writing-to-it)).

A function is looked through before anything of it is written. If something in it cannot
be printed, nothing of it has been.

#### Arrays of a fixed size

In MIR they are values: `%v = load @a`, then `%r = call f(%v)`. If each of these had a
variable in C, that would be a copy each time. Arrays of more than 256 bytes go to
functions by a pointer in C, and most results do, too. So [inplace.h](inplace.h) looks for
what can be left out:

* A `load` whose value is used once, by a `store`, `write`, `call` or `return` in the same
  block, is not copied if nothing between them can change anything. Of an element, and what
  a reference leads to, that is only so if nothing at all is between them.
* What a call is handed is a pointer to the variable itself, if the function does not write
  to its parameter, and nothing can change the variable while it runs: no reference or
  slice to it is made anywhere, and no function in this one has it. The other generator
  knows whether the function writes, and both have to agree on that, since each can print
  the caller or the function.
* What a call or an `if` gives, and only a call needs, is handed on itself. The function
  may write to that.
* What a call gives is written to where it is stored after it, or given, if that is all it
  is used for. The call must not read that variable, and nothing else may lead there. If it
  is declared after the call, nothing can. If there is something to do after the call was
  left by a `return … from`, this is not done: an array of up to 256 bytes is what C returns,
  and that is all zeros then.
* A parameter has no variable of its own in the function. If the caller has not made a copy,
  the function does not write to it.

A parameter is a copy, though, and `.==` on references can tell, as can `==` on arrays of
references, `index_of` and `range_index`. So no variable is handed over twice in the same call,
and a function to whose parameter a reference or slice is made copies it. The other generator
does hand over a variable twice, or once more as a slice: `f(a, a)`, `f(a, a[..])`. If a function
from the IR gets that, and only hands both on to a function of the other generator, they are
still one array there, as they are without the IR.

#### Values that stand where they are used

With a variable for each value, clang and gcc make the same machine code as without, but TinyCC
stores and loads each of them. So [fold.h](fold.h) looks for two kinds that need none, by the
rules of [the design's Appendix B](../docs/design/ir.md#appendix-b-folding-temporaries-into-c):

* *Names*: the `load` of a whole variable, and the `len` of one, or of a slice that is itself a
  name. In C, that is the variable's own name, wherever the value is used. All uses have to be
  in the same block, and nothing before the last one may change anything. The last one can
  itself be an operation that does, if it reads its operands first. The head of a `count` cannot be
  a use: C reads it again and again. The `len` of a slice that is a parameter is always a name,
  since nothing changes a parameter.
* *Folds*: a number or a `bool` that is used once, by the next operation, not counting names. It has
  to come from a `load`, a `len`, a comparison, or arithmetic other than `div` and `mod`, which can
  need more than an expression. That stands where it is used: as an operand of another one of these,
  as what is stored, written or pushed, as a condition, as an argument, or as a result. That can go
  on for eight in a row. As nothing comes between the two, nothing can change, and what aborts still
  does so in the same order. Only one operand of each operation can be such a one, so C's own order
  does not matter.

An expression has the type of its value, as a cast or by the helper that it calls, since it has no
variable to give it that. What is in it keeps its variable until it is printed.

`goose-with-ir` has three variables of the environment for finding a mistake:

| | |
|---|---|
| `GOOSE_IR` | which functions come from HIR, of those that can: `all`, `none`, some names with commas between, `range:FROM:TO` by their number from 0, without TO itself, or `chance:SEED:PERCENT` |
| `GOOSE_IR_LOG` | a file to which a line is added for each function: its name, where it is, and `ir` or why not. Then comes the first of those that it has to do as, if there are any |
| `GOOSE_IR_MARK` | if set, each function from HIR says so when it first runs in a thread |

If a program goes wrong with `all` and not with `none`, halving the range mostly finds the
function. It does not if it takes two of them.

## Written out

What Goose has and HIR does not, in the terms above.
[expansions.hir](test/programs/expansions.hir) and
[refs.hir](test/programs/refs.hir) have an example of each, and
[forms.hir](test/goose/forms.hir) is what the translator makes of
[forms.goose](test/goose/forms.goose), and [roots.hir](test/goose/roots.hir) shows
where references may lead.

| Goose | HIR |
|---|---|
| a local variable | Storage, also for a `let`, which is `once` if it is declared without a value. A parameter or the binder of a loop is a value, unless it is a `var`, has elements itself, is captured or is referred to: then its value is stored in a local first. |
| where a variable, parameter or result may lead | Its roots as the checker has them (`VarDef::ref` or `contents`, `FnSpec::roots`, `record.retroots`). There are none if one of them has no name here: a temporary, or what a slice shows that a parameter refers to. Nor are there if the checker does not know them all, or only that they last as long as the program does. A place that is too small for what the type refers to is left out. It is there when the checker took all that it could be. `distinct` is only for references to a `T[>..]`, since the checker works it out for no others. |
| `return x`, of a local that is a `T[>..]` | `build result` with a `move`. |
| a captured variable | Storage that the function has after `with`: what it names, and what the functions that it calls need, apart from its own variables. |
| `r`, a reference, where its value is wanted | The reference, if it is in storage, is loaded, and then what it leads to. |
| `r = v`, `r .= x`, `r .== s` | A `store` through the reference that was in `r` before `v` was evaluated, one of a reference in `r`, and an `eq` of two references. |
| `f(x)`, `f(a)`, where a reference or a slice is wanted | `ref @x`, and `slice @a, 0, %n, %n`, each when its turn comes. |
| `"text"`, where a slice is wanted | `text`. Where it is the contents of an array, that is copied. |
| a `let` or `const` whose value is an integer that the checker has worked out, or is `true` or `false`, if no reference can change it, nor what it was worked out from | An immediate, in the type that is wanted where it is used. If something refers to it, there is a `const` for that. |
| a `const` that is an array of a fixed size, of literals, with a minus or without, and of constants as above by their names | A `const`, if it has up to 65,536 numbers. |
| any other global | A `global`, and its initializer in the `start fn`, also if nothing uses it. It is only left out if HIR has no form for it and its initializer does nothing. |
| `x += v` | `x` is loaded, `v` is computed, and then the sum is stored. |
| `a / b`, `a % b` | `check.divisor` comes first, even if `b` is a constant. |
| a call that never returns | `unreachable` follows. The rest of the block is left out, as it is after any other exit. |
| a call with several results, where one value is wanted | The first is used. |
| `while c { … }` | A `loop` that begins with the condition, and a `break`. |
| `guard c else { … }`, where that leaves | An `if` with nothing in its first block. What follows stays in the block that the `guard` is in. |
| `match n { 1 => …, 2..5 => …, _ => … }`, of an integer | As `if … else if …`, below. `n` is evaluated once. |
| `a && b`, `a \|\| b` | An `if` with a value. The temporaries of each side end with that side. |
| `xs, ys = f()` | The call builds into new locals. Then each target is assigned, in order. |
| `for i: u8 in 0..256` | A `count` in a wider type, and a `wrap` in the loop. |
| `for i, k in lo..hi` | If `lo < hi`, a `count` from 0 to the distance, in `u64`, where no distance overflows. `%i` and `%k` are computed from it. |
| `xs = block { … break [1]; … }` | `truncate xs, 0`, then a `build assign` for each value, inside the block. That nothing else in the block uses `xs` is left to the checker. |
| `a = [x, y]`, of a fixed size | A local with `build init`, a `load` and a `store`. |
| `[v; n]` | `v`, even if `n` is 0, and then a `count` that writes. |
| `xs.resize(n, v)`, `xs.resize(n)`, `xs.pop_n(n)` | The arguments first, then the length, the checks, and a `build append` or a `truncate`. |
| `xs.clear()` | `truncate xs, 0` |
| `a == b`, of arrays or slices | A comparison of the lengths, if those can differ, and a loop, which a `break` leaves at the first difference. Elements that are references or slices compare with `eq`. |
| `a + b`, `-a`, `a * s`, of fixed-size arrays | The operands, and then a loop over their elements. |
| an operand of these that is a fixed-size array | Like any value, it is as it was when its turn came: in `a == f()`, where `f` may change `a`, it is loaded and put in a local first. |
| an operand that is a `T[>..]` or a slice, or that is compared with one | It is only viewed: its length is that of when its turn came, but what changes in its elements later does count. |
| `x[lo..hi]` | The length is found before `lo` and `hi`, and there is a `check.slice` unless both are left out. |
| `x[..^k]` | The end is computed in `u64` and wrapped back, so that no `k` overflows. |
| an index or bound of another type | `wrap i64`, never `conv`: a `u64` too large becomes negative, and fails the check as it should. |
| `if a { … } else if b { … } …` | A `block` with an `if` for each, which ends in a `break` out of it. One in the other, a long chain would be nested too deeply. |
| the elements of an `append`ed literal | All are evaluated before the first `write`, since they may push to the array. |
| `defer { … }` | A `defer` in the block that stands for the one that it is written in. Unlike other statements, it gets no `scope` of its own, where it would run at once. Its temporaries are inside it. |
| `return v from f` | `return from` the instance of `f` that the checker found. It has regions for `f`'s results, as a `return` has for the function's own. In `f` itself it is a plain `return`. |
| `F(x)`, where `F` is a block that was passed to the function | A `scope` with the parameters as locals or values, and in it what the block does. The arguments' temporaries are those of the statement around it. What gives the block its value is the value, in the type that it has in the block. If another integer type is wanted, `wrap` makes it that. |
| a `return` without `from` in such a block | `return from` the function that the block is written in. |
| `xs.append(block { … })` | An array is built in a local, and copied when the block has been left. Until then `xs` can change, also in a function that is called or a `defer`. A slice is a value, and what it shows is copied then. |
| `return block { … }` | Each value has its `build result` in the block. But if there is another `return` in it, with a `break` in that which has a value, then it is built in a local: in there, `build result` is that other `return`'s. |
| a result `i64[2]` of a call, where an `i64[>..]` is wanted | The value goes to a local, and is copied from there. |
| `default<T>()` | A zero or `false`; of an array, a `count` that writes the default of its elements. |
| `for x in a[i]` | A `for`, if it can take the path that leads there. Otherwise a `loop`, or over a `T[n]` a `count`, as [above](#loops). |
| a temporary | A local at the start of a `scope` around its statement. One in the condition of a `while` has its own `scope` around what computes the condition. Its `build init` stays where the value is made. If a call makes it, that is after the call's arguments. |
