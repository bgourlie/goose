# Stage 3: an IR that can hold the whole language

The plan for the stage after [stage 2](ir_stage2.md), in [the order of work](ir.md#10-order-of-work). It says in
which steps the work goes, what each has to show, and when to stop. Each step still gets a short plan of its own
before it is built. If one finds that this plan has to change, it is changed here in the same commit.

**Where it is:** planned. Nothing of it is built. On 2026-12-26 it was gone over again, after Goose got the
optional index type `uN in? a` and a BCE that proves much more. Four studies tried out what that changes, a
fifth tried to refute them, and Astra judged by itself first and then together with them. The steps, their
order and the stop after step 9 stayed. What was added stands where it belongs.

## 1. What it is for

The aim is a C backend that needs nothing of today's generator, and then to optimize on the IR. Most of the way
there is adding one part of the language after the other. That is safe only if the IR has room for what comes
late. So this stage does not add the most common things first. It looks for **the decisions that would be dear
to change later**, and puts each to the test with the smallest thing that could show it to be wrong. Sometimes
that is a part of the language, and sometimes an optimization.

At its end:

* C for whole programs comes from the IR alone, without a line from today's generator, for all that HIR covers
  by then.
* Each question in [section 3](#3-what-could-go-wrong-late) has an answer that a program has tested.
* The rest of the language ([section 9](#9-what-comes-after)) can be added without changing what is there.

It does not have to cover most programs: at the end of the outline it is at most about a third of those in
`test/`, `samples/` and `bench/`, and 12 of 67 real ones. `goose` itself goes on as it is. That there are two
backends meanwhile is not a reason for or against anything in it.

## 2. What was measured first

Seven studies, each of one part of what is missing, and an eighth that compared them. Then seven reviewers who
tried to break this plan. They wrote several hundred small programs, and tried out in copies of `ir/` what could
be tried. The numbers below that carry a decision were measured twice.

**C from the IR alone works already**, for what HIR covers. A stand-in of 278 lines for the generator, with
`c.h` unchanged, printed 177 whole programs, 124 of them from `test/`, `samples/` and `bench/`, and the others
from the IR's own tests. 173 do the same as with today's generator. In the other four, which are known mistakes
of that one, the interpreter agrees with the new C. The stand-in still asked the syntax tree in some 36 places.
In a second one it did not: HIR was printed as text, read back, and made into C, for 164 programs. Of the 88
that were repeated, 80 do the same as in the interpreter, one differs in a warning, three are refused for a
large array, and four take too long to compare.

After each call, `c.h` corrects the top of a stack from the length of the array, in case a function of the other
generator left a wrong one. With a check in the place of this correction, nothing showed up, in 584 random
programs either. So the mix of two generators has not covered up a mistake of ours.

**What the optimizer and BCE are worth**, in instructions that are executed, over today's `goose`:

| Mean of the programs in `bench/` | without BCE | without inlining | without both |
|---|---:|---:|---:|
| clang `-O2` | 1.03 | 1.04 | 1.23 |
| gcc `-O2` | 1.23 | 1.04 | 1.34 |
| TinyCC | 1.14 | 1.12 | 1.30 |

With clang, 34 of 36 programs are at 1.45 or less without both. `blur` and its variant `blur_assert` are at
13.4: then clang no longer makes vectors of their loop. Any one of three things brings them back: BCE,
inlining, or reading the base and the length of each array once before the loop. The last alone takes `blur`
from 4,435 to 381 million instructions, with every check still there. Today's `goose` has 330. With TinyCC the
worst is `blur`, too, at 1.89. So with clang and TinyCC an independent backend can do without the optimizer for
a while.

gcc is what `goose build` takes on Linux, where `cc` is gcc. There it is different since f7d58923: BCE now also
finds out which loops have **independent iterations**, and the C says so with `GCC ivdep`. (MSVC is told as
well, clang and TinyCC are not.) Without BCE, `blur`, `blur_assert`, `blur_rows` and the `matmul` of `plb2`
take 4 to 9 times the instructions, and no other program more than 1.34 times. `blur` in million instructions,
with gcc:

| Today's `goose` | without the pragma | C from the IR | base and length once | no checks | both | both, and the pragma |
|---:|---:|---:|---:|---:|---:|---:|
| 354 | 1,613 | 3,698 | 3,497 | 1,822 | 1,621 | 362 |

The last four were changed by hand in the C from the IR. So gcc needs three things at once, where clang needs
one of three. `-O3` does not help: with its checks, the C from the IR stays at 3,698 there. The two rows that
are not clang's, this table, and the counts below are from f7d58923. All else in this section is from
6a4acbf2, and clang's row is the same on both.

**How far it is.** Each row adds something to all the rows above it. The table counts the functions that need
nothing more then, and the programs in which that is so of every function. It only looks at the types and
builtins that a function names, so the real numbers can be lower, but not higher. Real programs are those in
`samples/` and `bench/goose`:

| With | Functions of 8,027 | Programs of 1,140 | Real ones of 67 |
|---|---:|---:|---:|
| what there is | 2,520 | 126 | 4 |
| globals | 2,791 | 155 | 4 |
| C functions | 2,852 | 162 | 4 |
| structs of a fixed size | 3,748 | 245 | 8 |
| floats, text, parallel loops taken as plain ones, four helpers | 4,825 | 366 | 12 |
| `T[..k]`, `T[]`, structs and enums of any size, optionals, links, varints | 7,206 | 800 | 35 |
| all but coroutines, threads and pools | 7,778 | 998 | 62 |

Index types are in 281 functions, 183 of them in the compiler that is written in Goose, and the optional ones
only in tests. So they need not come early for the sake of programs.

**Real programs need data of variable size**: 38 of the 67 name some. All data of a fixed size, with enums,
optionals, index types and `T[..k]`, gets to 16. So how data of variable size is built cannot be left for the
end, though most of it is added after this stage.

## 3. What could go wrong late

Some words that are used from here on:

* A **link** is a relative reference. `N&<u32>` counts from its own place in memory, and `N&<u32 in pool>` from
  the start of a pool.
* An **open end** is the array that a struct ends in, if that can grow.
* A **region** is a block of HIR in which one thing is built. `build init @x as $x { … }` is one.
* A **claim** is something that the text says and the C does not check, as that an index is below the length.
  It may have been proved or not. The interpreter checks each claim when it runs. A type can make a claim too:
  a `u32 in nodes` is an index below the length that `nodes` has when the value is made, or any later one. It
  says nothing about a length that was read before.
* **By hand** means written as HIR, and not translated from Goose.
* A **lane** is one of several iterations of a loop that a processor does at once.

Nothing was found that asks for another IR: structured control flow, values that are given once, storage with an
identity and mutable locals without SSA carried everything that was tried. But some parts rest on what is only
true of today's few types:

| | What HIR and MIR take for granted | What breaks it | Step |
|---|---|---|---|
| 1 | What is built is a whole array: a variable, or a result inside a `return`. | A call that is replaced by the function's body: there is no `return` any more, so the array is built elsewhere and copied. A field, or one element, of variable size. | 6 to 9 |
| 2 | What was built can be moved to where it belongs. | A link in it that leads to something else, which stays where it is. | 7, 8 |
| 3 | Every type has at most one other type inside, which was declared before it. What grows is built, all else is a value. | `struct Tree { v: i64, kids: const Tree[:] }`. `var links: (u32 in? links)[>..]`, where the way back goes through a global. A struct with a link, which has a fixed size and may not be copied. | 4, 8 |
| 4 | An array is the elements that it has now, and their number. | A `T[..k]` that got shorter: a link may still lead to an element that was taken away, and that has to be there ([a test](../../test/storage/relative_limited_prefix_kept.goose)). | 8 |
| 5 | The type says how something lies in memory. | A struct with an open end lies in one way as a variable, and in another as the last field of a struct with a string ([a test](../../test/codegen/variable_prefix_frame_tail.goose)). | 4, 8 |
| 6 | Each pass has its own list of what operations do, and an operation that is missing there does nothing. | Any new operation. With one that was added on trial, `leads.h` said that its reference leads nowhere. Neither the C++ compiler nor the verifier complained. | 2 |
| 7 | A program is its functions. | A global in a function that C calls. | 3 |
| 8 | An array of a fixed size is a value. Where it lies, who may write it and when it is copied, `c.h` finds out while it prints. | Structs make that the common case, inlining removes the calls that its rules look at, and machine code has no C compiler that takes out a copy. | 9, 10 |
| 9 | A function is entered at its start, and what is computed is there until its block ends. | `yield`. | 13 |
| 10 | The base, the length and the top of an array are read from memory at each operation. | A loop that has them in variables, as today's generator does. `c.h` has one such case in the printer, where nothing can check it. | 14 |
| 11 | A type says nothing about which storage there is, and zero is its default. | `N&<u32 in pool>` and `u32 in nodes` name a global. The null of a `u32 in? nodes` is the highest value, while 0 can be an index. A `u32 in nodes` has no default. | 4, 6 |
| 12 | What is known about a program is worked out where it is used. | A check that is proved, or independent iterations: found in HIR, used by a pass on MIR and in the C, and wrong as soon as a rewrite takes away what it rests on. | 9, 14 |

And one rule was too strict: *finding a place reads no memory*. A field behind a string can only be found by
reading the string's length. What holds is that finding a place reads **nothing that can change while the place
is there**: what lies before that field was settled when it was built. So such a field stays a step of a place,
and no operation has to give a location. Finding it twice instead of once cost nothing to speak of with clang
and gcc at `-O2`, and 2.5 to 2.9 times the time at `-O0`. TinyCC was not measured. So MIR may get an operation
for it later, and HIR needs none.

## 4. Decisions

**1. A way to C that never mixes, beside the one that does.** `goose-ir c FILE` prints a whole program, or says
what is missing. It takes nothing but the module, the target's settings and the runtime. To prove that, it also
takes a module that was printed as text and read back, where there is no syntax tree to ask. New things are
proved in this mode first. `goose-with-ir` goes on mixing function by function, since it has functions from the
IR in five times as many programs. It calls functions the way today's generator does, and a function that cannot
be called that way is left to today's generator. If something would have to be built a second time only for
`goose-with-ir`, then `goose-with-ir` does not get it.

**2. What is still borrowed is listed in one place**, and the list gets shorter. The parser, the type checker
and the runtime stay shared. Two kinds of errors come from today's optimizer, BCE and generator:

* *A `checkfree` function that keeps a check.* The old passes run after HIR is made, only for their errors, and
  what they do to the tree is dropped. (Tried: the seven tests that need it get the same words, and HIR is the
  same for all others.) A function that is accepted this way still has all its checks in the C from the IR, so
  `goose-ir c` says how many. This ends with BCE on the IR. A module that is read as text is not judged at all.
* *A `par for` whose body needs a data stack.*
  [§11.3](../goose_spec.md#113-parallel-loops-simd-for-par-for-par-simd-for) goes by types: no local or
  temporary of variable size in what the body reaches. That gets a check of its own, in step 12. Today's
  compiler also refuses one of a fixed size over 4,096 bytes, unless it is inlined away.
  [§10.3](../goose_spec.md#103-stack-assignment-deterministic-recipe) calls that size a policy of the backend.
  It is about threads, and here such loops run as plain ones. Four tests expect this refusal (three with
  `par_for_large` in their names, and `simd_for_large_reduction_helper`). While the old generator runs for its
  errors, they get it from there. When it no longer does, they are listed as a difference. When
  threads come, such values should lie somewhere else in a worker, so that the rule can stay.

A third kind stands in the C itself, as an `#error`: the stack of an array that a `u32 in? a` names must not
have room for so many elements that the null becomes an index. That comes with index types in stage 4, for
every such type in the program, used or not. Borrowed as well are the reports and switches that take what they
say from BCE and from today's generator: `goose check --claims`, `--bce-lines` and `--reverse-independent`.
They go when those go, unless the IR has something in their place by then.

**3. A struct of a fixed size is a value in HIR** if its type has no link that counts from its own place
(decision 4), as an array of a fixed size is, with one operation that makes it from its fields. That operation
gets every field, also those that the program left out: nobody behind the translation fills in a default. In a
variable, a field is a step of a place, and is read and written there. Goose needs that: in
`p = P { p.y, if c { return; } else { 6 } }` all fields are computed before `p` changes, and an exit leaves the
old `p`. That a part of a value can be taken out without storage is for passes only: the translation does not
make it. A conversion that can abort is an operation of its own, before the next field is computed.

**4. What a type is asked, is asked by name.** Today the code asks one thing about a type: is it a `T[>..]`?
That test, in about a hundred lines, stands for several questions, which have different answers once there are
structs:

* Is it a value, so that it can be loaded, stored and copied? A struct with a link that counts from its own
  place is none, though its size is fixed.
* Does a result of it have to be built where it goes? That is another question: a struct with links into a pool
  can be copied, but a link to itself needs to know where it lies.
* Does it have an open end? For an enum, that depends on the variant that is there.
* What are its elements?
* What is its default, and is that all zero bytes? What a coroutine gives at its end is another question
  ([reading 35](../../ir/readings.md#35-what-resume-gives-at-the-end)).
* Are its elements bytes, so that an array of them is text? A `u8 in a` is not.
* Which global does it name, and what does it claim of its values?

An integer type can name a global array, and which one is part of which type it is. There is one form for
`uN in a`, `uN in? a` and `uN upto a`, and for the pool of an `N&<uN in pool>`.

One question cannot be answered by the type: **is what was built still right when it is moved?** Elements that
link only to each other can be moved together. If one links to something that stays behind, its link has to be
written for the new place from the start. [result_construction.md](result_construction.md) has these
distinctions for today's compiler, and HIR takes them over.

**5. Structs and enums are declared by name, and filled after all names are there**, those of the globals too.
So a type can lead to itself, also through a global whose own type names it. No walk through a type follows a
chain any more. The type of a slice or a reference says whether it may be written through. HIR drops that
today.

**6. Sizes and offsets are worked out in one header**, for the interpreter, for MIR and for whoever prints. It
is asked about a type *where it lies*: as a variable, as an element, as the last field of something. From step 5
on, the C has an assertion for each answer, so that a C compiler confirms them and never decides them. The
interpreter keeps whole values and not single bytes, and knows for each the byte where it lies, as it does today
for the stacks of MIR. For an array it knows four things: how many elements it has, how many fit, which were
ever written, and how many bytes that is.

**7. There is one kind of destination.** It is a new variable, the new contents of a place, what is added to an
array, a result, or **a part of another destination that is open**: its next elements, one element, a field. It
takes either a run of elements or one value: a string can be the next elements of a destination, or one element
of it. A call, a copy or a value can fill a part at once, without a region of its own. For a `T[..]`
that is there already, how many fit is known when the destination opens. For a new one, whatever makes the array
says so. [Section 5](#5-destinations) has the rules for all of them.

**8. What an operation does stands in the table of operations**, with all that [ir.md, 4.7](ir.md#47-effects)
lists. For each operand: is it read, written, made longer or shorter? Does that happen to the reference itself,
or to what it leads to? Can the program notice which address it has? Is a reference to it kept somewhere? For
the operation: where does its result lead, and can it abort, leave, suspend, print, wait or never end? An
operation without an entry does not compile. Two more columns are easily forgotten. *Is it only right behind
something else?* A load whose index is claimed, a `pop`, a `mod` without its check: none of them can abort, but
each may only run where it would have run before, so no pass moves it in front of the test that it rests on.
(Today's compiler did that once, with `x && nodes[x] > 0`.) Neither column follows from the other: a `div` rests
on its check, and can still abort, with the smallest `i64` and -1. *May it be left out, or made one with an equal
one?* For a `pure` C function [§7.10](../goose_spec.md#710-extern-fn) allows it: a call whose result nobody
uses may go, and two equal ones with no write between them may become one. That does not follow from the other
columns, since such a function may never end. Its arguments are still evaluated, and it still reads what it is
handed.

For a call, one function reads it off what is called, after each pass anew. It says it with the names that
`leads.h` has: which parameter or storage, and how many steps away. A callee that is handed a reference to a
slice reaches what the slice shows, and that is two steps. For a C function it is read off the declaration, and
nothing checks it. Some functions are only right because of what another one does: a caller may lend an array
only if the called function never writes to it. Each such fact stands in the text of the module, and the
verifier or the interpreter checks it. What is known of arguments and their lengths when a function begins is
one, too.

**9. Globals belong to the module**, along with constant data, a function that fills them in order, and the
list of what can be entered from outside. The module declares them, and each running instance of the program
has its own, as a thread does. A thread's begin as copies of those of the instance that starts it, so starting
one reads them. A function names those that it or its callees touch, and those that the references it follows
can lead to. That is worked out from what its operations do, and not from the names in the source: `x as Id`
with `type Id = u32 in tab` reads `tab.len`. A type that only names an array is no use of it.

**10. Large values have a place in MIR, and each copy says why it is there**: the program asks for it, a
parameter has to be a variable of its own, the layout changes, an exit needs it, others could see what is being
built, or none of these, and then a pass may take it out. An argument can be lent only if three things are
shown: nobody can tell that it is not a copy, nothing changes it until its last use, and the result is not
written over it. What `inplace.h` and `c.h` find out today becomes a pass that writes this down. The verifier
checks it. The interpreter counts the copies by reason, in elements and in bytes, and takes a write to what is
lent as a mistake.

**11. No SSA.** But an `if` and a block can give more than one value.

**12. Each optimization can be turned off**, and is tested by running every program before and after it. A pass
that meets what it does not know leaves it alone. **Where the spec says that something is built in its place,
that is no optimization**: it is part of lowering, and if lowering cannot do it, it refuses. Today `lower.h` and
`translate.h` make a copy then. The one exception is a place that others can still see ([section
5](#where-the-bytes-lie)). A check that is proved stays where it was, marked, and the interpreter still does it.

**13. Where the spec is silent, or can be read in two ways, [readings.md](../../ir/readings.md) says how the IR
takes it.** If that has no answer either, the IR does what `goose -O0` does, if that is safe, and the question is
added there. Where today's compiler is known to be wrong, the spec counts. `src/` stays unchanged, and mistakes
in it are noted, not fixed.

## 5. Destinations

This is the largest change, and four of the studies came to it from different sides. So it was tried before this
plan was finished. Take a function that gives an array by its name:

<!-- fragment -->
```goose
fn squares(n: i64) -> i64[>..] {
    var out: i64[>..] = [];
    for i in n { out.push(i * i); }
    return out;
}
fn main() { let x = squares(5); print(x); }
```

In MIR, `out` lies where the result goes, and nothing is copied. If the call is replaced by the body, HIR can
only say this today: `out` is an array of its own, on a stack of its own, and at the end its elements are copied
to `x`. The program prints the same, but the interpreter counts five elements copied where there were none. So
*where a result is built* must not be a property of a function. It is a property of what is being built. This is
the new form:

```
build init @x as $x {
    block :ret {
        local @out: i64[>..]
        build init @out as $out { }
        count %i = 0:i64, 5:i64 { %v = mul %i, %i  push @out, %v }
        build part $x as $p { move $p, @out }
        break :ret
    }
}
```

`build part` is a region like the others. The `move` in it says that `@out` can lie where `$x` goes. MIR has to
be able to say so at the declaration of `@out`, before the first `push`.

### The rules, for every destination

The **target** of a region is the variable, the place or the result that it is a part of in the end. Two results
of one `return` are two targets. Two `return`s from the same call of a function, one within the other, have the
same ones.

1. **What a region builds is its own until its end.** Then it is a part of what it was built for, and shares
   what becomes of that.
2. **A finished value replaces the unfinished ones around it.** In `return R { a, if c { return R { b, d() }; }
   else { e } }`, two values are built for the same result. As soon as the inner `R` is finished, the outer one
   is given up: nothing can be added to it any more, and the program can only leave it. If an exit in `d`
   abandons the inner one before that, the outer one can still be finished. A field that is finished does not
   give up its own struct. A region for another target that lies in between goes on, unless it is for a result
   of a `return` that has been overtaken.
3. **An exit drops what the regions that it leaves have built, and nothing else.** What has happened stays: a
   `T[>..]` or `T[>..<]` that is assigned to was emptied when the assignment began, and is empty afterwards. A
   limited array still has what it had.
4. **A local that is moved into a destination lies there from its declaration on.** So it is declared while the
   destination is open and nothing has been begun in it, nothing else is written there while the local grows,
   and all its moves go to that same place. From the `move` on it can be read, but not changed: in `return d,
   d[0]`, the second result reads it. An exit that leaves the `return` before it is done takes the `move` back,
   as it drops everything else. If the function gives another value instead, the local still exists until its
   block is left, and can be used like any other.
5. **A link is written for the place where it will lie at the end**, not for the one where it is built. Whether
   it fits is checked when it is stored, for that distance.

Some things are said besides, and are no other rule for some kind of destination:

* A `return` with two results has given nothing until both are finished. While the second is computed, another
  `return` in it can still take over. Then the first is given up as well, although it was finished.
* If a function has two such locals at the same time (`if c { return a; } return b;`), only one can have the
  place, and the other is copied ([§7.3](../goose_spec.md#73-return-values-and-result-placement)). A parameter
  was built before, and is copied as well.
* A struct gets its fields in order, each once. An array of a fixed size gets as many elements as it has.
* A whole assignment empties an open end when it begins, and leaves all else as it was until it ends. Which
  slots behind the new length of a limited array keep what they had is settled by [reading
  18](../../ir/readings.md#18-limited-arrays-as-a-whole).
* An `append` within an `append` to the same array adds, and replaces nothing.
* An array with a limit that is built is counted at the end, before the next field is computed. Where
  [reading 19](../../ir/readings.md#19-when-a-full-array-notices-that-it-is-full) wants room before the argument
  is evaluated, the length may not change meanwhile
  ([reading 1](../../ir/readings.md#1-what-an-argument-of-push-or-append-may-not-do)). Otherwise the argument is
  evaluated first.
* The value of a fill, `[v; n]`, is computed once and lies in `n` places. Its links are written for each of
  them. If a call gives a value with links there, that is refused until there is a form for it.

### What was tried in HIR

All of this but the last point, in a copy of the verifier and the interpreter, with structs, strings, links and
enums that were added there: about 900 lines, of which the rules are 110. The verifier keeps one flag for each
region that is open, and one for each field. They join over branches and loops as those of today do. 40,000
random programs with structs, strings, enums and exits in each other, and 90,000 more with links, with a
`T[..4]` that gets longer and shorter, and with `defer`s that use a local whose place was taken, did what a
separate evaluator says, with calls and with their bodies in the place of the calls. (Two did not. There the
generator had written what Goose does not allow.) Not tried are links out of an array inside an element, and
fills with links.

The rules changed four times on the way:

* In the first version, an inner region replaced the outer one when it was begun, and not when it was finished.
* Then two results of one `return` counted as one target.
* Then a local could not be used any more after another value had taken its place. That refused the program
  below once its calls were removed: there the `defer` of `fill` still changes the old array.
* Then a `move` counted even if an exit gave it up.

All but the third were found by random programs.

<!-- fragment -->
```goose
fn stop() -> i64 { return [9, 8, 7] from mk; }
fn fill(o: i64[>..]&) -> i64 { defer print(o); defer { o.push(5); } return stop(); }
fn mk() -> i64[>..] { var o: i64[>..] = [1, 2]; let k = fill(o); o.push(k); return o; }
```

It prints `[1, 2, 5]`, and `mk` gives `[9, 8, 7]`. Stage 2 has that right.

### Where the bytes lie

HIR does not show that, since its interpreter keeps apart what is built apart. It was worked out by hand in C,
and in a simulation with random values. One scheme was right in all of it, and stage 2 has it already for
`return … from`. It is needed when the place where a value goes still holds something else:

* **The new value waits.** It is built behind what is there, or on another stack. Everything else is given back,
  and as the last act of the exit, after the `defer`s, the value is moved to its place.
* **Its links are written for that place from the start** (rule 5). The place is known when the region begins:
  it is where the result begins, for a `return … from` that of the function that it ends, or the place that is
  assigned to. What has links and is built in a called function has to be told this place.
* **It never waits where a link may still lead.** Goose keeps an element that was removed until another is put
  there, and a link may still read it ([§5.1](../goose_spec.md#51-grow-only-)). So behind an array whose
  elements can be linked to there is no free space, and the value waits on another stack.
* **What others can see is not built in place.** An element that is assigned as a whole, or a slot that held an
  element before, can be seen through a link or a reference while its new value is built. By rule 1 they see the
  old one. So the new one waits here, too, unless the function shows that nobody else reads or writes the place
  and no exit leaves the region. That is a reason for a copy of its own. A whole assignment of an array that
  grows is different: the array is empty when it begins, and is built in its place. But if its elements can be
  linked to, a link may still read a removed one after an exit, so the same holds for the slots.

The last point goes further than the spec allows today ([reading
16](../../ir/readings.md#16-the-old-value-stays-until-the-new-one-is-complete)). It is decided in one place of
the lowering, so another answer would cost little.

Today's generator lets values wait as well, but writes their links for the place where they wait:

<!-- fragment -->
```goose
struct N { v: i64, prev: N&<u32> }
fn mk(first: N&, v: i64) -> N {
    return N { v: v, prev: if v == 2 { return N { v: 9, prev: first }; } else { first } };
}
```

With `goose -O2`, `ns.push(mk(ns[0], 2))` gives an element whose link leads 8 bytes too low. If `N` has a string
as well, it is wrong at `-O0`, too. To correct the links after the move would be no way out: whether a `N&<u8>`
fits, and how many bytes a `N&<varint>` takes, depends on where it ends up.

Sometimes the copy can be saved: the old value is given up first, and the new one is built directly in its
place. That is an optimization. It is only allowed for a `return` or `break` that stays within the function, and
only if two things are certain. The program can never come back to finish the old value. And nobody reads or
changes the old value from then on: not the code that computes the new one or a later result, no `defer`, and no
function that these call. For `stop` above it would be wrong, since the `defer` in `fill` comes after it.

## 6. Steps

Each is one commit if nothing else is said: a short plan, Astra's review of it, the build, reviews by Astra and
by fresh reviewers, commit and push. Sizes are guesses, without tests. They sum up to about 5,400 lines for
part one, and 1,800 for part two. Stage 2 took about 5,000 lines, and nearly twice as many of tests.

### Part one: can the IR say it?

**1. C from the IR alone.** *About 500 lines.*
`goose-ir c`, from the two stand-ins that were tried. What a signature needs is worked out from the module, in
a pass of its own that machine code could use too: a data stack and how many, which result is the C function's
own, what goes by pointer and whether that is written, which functions a `return … from` passes through, and
later where a result will lie, if it has links. `c.h` asks for names and types through one interface that both
ways implement, and does not ask the tree. The corrections of a stack's top go into the mixed way only. A copy
that the program does not ask for is marked in the text, and so is a `checkfree` function. What it says about
those counts only the checks that `checkfree` is about, of an index, a slice and a conversion to an index or
bound type, and no `assert`, `pop` or division. For a program from source, the old passes run after HIR is
made, and what they refuse is refused (decision 2). The C says itself whether it is a debug build. Each
function gives its text and a list of what it needs: types, texts, positions. `export` is refused until step 3,
as it would now be dropped without a word. Two corrections come first, each a commit of its own. Neither MIR
nor the C looks whether a large array without a value fits on its stack ([reading
25](../../ir/readings.md#25-taking-room-without-writing-to-it)). And a `for` over a `T[k]` can fail after its
last iteration ([reading 26](../../ir/readings.md#26-what-a-for-walks)).
*Those are done when* an array that just fits is taken, and one that does not, one behind others that are there
already, and several small ones that pass the gap together fail properly in both builds, with a stack that is
no whole number of pages; and when a loop that puts an empty slice in the place of the outer one in its last
iteration ends well over a row that is a `T[k]`, and fails over one that is a `T[:]`, and over a `T[..k]` once
that is there.
*Done when* all programs that HIR covers as a whole are printed from their HIR as text, for release and for
debug, or refused with a reason that is on a list, and do the same as in the interpreter. One that was printed
before and no longer is, is a failure. The C of the mixed way stays the same to the byte from
the two corrections on.
*As built:* about 640 lines in three new files, and as many moved. `ir/plan.h` works out what the signatures
need, `ir/whole.h` prints a program, and `ir/mixed.h` has all that asks the tree. 181 programs of the
repository are printed. What is refused is listed in the
[README](../../ir/README.md#a-whole-program). A copy of what the program returns by its name is marked as well
(`moved`), so that step 7 can tell the two apart. A `return from` of the function that it is in is no HIR any
more: that is a `return`. One hole is left that both generators have ([reading
25](../../ir/readings.md#25-taking-room-without-writing-to-it)): a C compiler makes a `memset` of a loop that
pushes to two arrays, and its size can wrap around.

The two reviews found no wrong result in a program that the compiler accepts, but wrong C for HIR that nothing
makes today, and above all tests that did not notice a planted mistake: `whole.py` passed where nothing was
printed at all, or where the C crashed instead of running out of stack. It now fails for each of the mistakes that
were planted.

**2. What an operation does, said once.** *About 300 lines, and about as many go.*
Decision 8, for the operations that there are. The eight lists of today ask the table.
*Done when* the C is the same to the byte, and the interpreter, which sees what an operation really does, finds
each entry that was made to say too little. Where saying too much would do harm, and not only keep a pass from
something, the entry is on a list as it has to be. A load that a pass moved in front of the test that its claim rests on is one of the planted
mistakes: the interpreter finds it as a wrong claim. That the table was wrong about it, only a pass that moves
something can show, which is step 14. A column that nothing can see or ask yet is added by the step that needs
it.
*As built:* the table in `hir.h` has three columns more: what is done to each operand, where references go, and
what the operation claims, prints or ends. [does.h](../../ir/does.h) reads them for the verifier, both analyses,
the lowering and the C, and what the interpreter does is compared with them in every run. `test/does.py` leaves
out one letter at a time, and each is missed. `leads` now says of each function what it does to what it was
handed, and a run compares that, too. About 300 lines came and as many were replaced, so it is not less code, but
one place to look at for an operation that is new.

What says too much cannot be found by a run, which only sees what happens. That was tried with each letter that
could be added: of 559, 223 were noticed by some test, and nobody asks for the other 336 yet. So the six
operations where more would be wrong are listed in `does.py`. Whether the program can notice an address, and
whether equal calls are one, is not in the table yet: no pass asks that before step 14.

**3. What belongs to the program.** *About 400 lines.*
Globals, constants with data, the function that fills them, exported functions, and C functions that take and
give numbers, also `extern pure fn` (decision 8). If such a pure function gives something, its declaration in C
says that it is pure (`GS_PURE`), also when the HIR was read back from text. In C, a global is reached by its
name and is no argument. The function that fills the globals also writes the default of each that has no value,
and no printer relies on C's zeros. A function without a body has no exit of its own, so what comes after a
call of it looks unreachable to `assigned.h` and `leads.h`, and an unassigned variable that is read there goes
unnoticed (tried). Today the command refuses such modules before it asks them. Both need a way out for C
functions first, which is another thing than a function of the program that HIR does not cover.
*Done when* a global that is set in a function that C calls, one that grows, one that is changed by a `defer`
after `return g`, and an exit in the filling function do what the spec says, and a C program can start Goose,
call an export twice, end it and start it again. The list of a function's globals has one that is only written
by a callee, and one that is only written through a reference. If one is left out on purpose, that is found. So
are, in a module that is written by hand, a filling function that reads a later global, one that only reads its
length, an unassigned variable that is read behind a call of a C function, and what a reference leads to there.
*It answers* whether this list is enough for passes that look at one function by itself.
*As built:* about 1,100 lines and not 400, half of them in the verifier and the interpreter. A global is storage of
a function like any other, so most of what knew storage needed nothing new. `uses` stands in the text of each
function, and so does `reaches`, what it gets to only by a reference, which [uses.h](../../ir/uses.h) works out.
The verifier works it out again for a whole program, and a run finds what is missing as well. The list is enough to
know which globals a call leaves alone, and not enough to know whether it only reads one: `leads` says that, and
passes will have to ask it, or a line in the text that comes from there. So far the C takes each call for one that
changes every global.

A constant that a reference leads to is protected only in a run, until step 4 has `const`. A function that C can call and that is in
a library names its own line when it fails, also when a function of the program has called it. The compiler does the
same, and [§9.3](../goose_spec.md#93-what-the-runtime-still-checks) would have the program's line. C that is called
while the globals get their contents may not call `goose_init`, and today's compiler says of that something that is
not so. Growing globals each have a data stack for themselves, so results never have to be put aside for one.

The reviews found one wrong result, and it was older than this step: a `let` that is made from another `let` was read as a
number even if a reference changes the other one later. The rest was HIR that no program makes, and 20 planted
mistakes that no test noticed. All of those are noticed now.

**4. Types with parts.** *About 1,000 lines, in three commits.*
First the table of declarations, the questions of decision 4, `const` slices and the header for sizes, still
without assertions, with all C the same to the byte. An integer type that names a global array comes with it,
but only by hand: in the text, the verifier and the interpreter, about 55 lines that exist as a trial. It is
the smallest type that leads to itself through a global and claims something, and its default is not zero: a
`u32 in? a` has null, and `u32 in a` and `u32 upto a` have none. The verifier takes a constant of such a type if
it is null, where that is allowed, or in range of a `T[k]`, where `upto` takes the length as well. For
all else the interpreter looks at the length. Translating such types from Goose, C for them, and the
conversions with their messages come in stage 4. Then structs of a fixed size in HIR, with the verifier, the
interpreter, the translation and random programs. Then references and slices in fields, with the roots that the
checker has. For one that is read out of a field, `leads.h` says "anything of this type". Here a position gets
its column, and a chain: the default of a field is written in one place and runs in another, so an operation
knows both, as if it had been called from there, and for each link the function it is in. A passed block has
the same chain. It stands in the text and is read back. An enum and an optional reference only by hand, for one
question: to read what a variant holds, an operation claims which one is there, and to follow a reference that
may be null, that it is not.
*Done when* `Tree` and `links` above and a list that leads to itself, written by hand, pass through everything
that walks types, structs do in the interpreter what they do with `goose`, and the interpreter finds a wrong
claim about a variant that a call has changed meanwhile, and one about null. The null of a `u32 in? a` comes
from the function that gives defaults, which has none for the other two, and a planted 0 there is found. An
array of `u8 in a` does not print as text. The default of a field in a library that fails names the line of the
program that made the struct ([§9.3](../goose_spec.md#93-what-the-runtime-still-checks)), and the function that
runs a passed block is told from the one that it is written in.

**5. Structs in C, simply.** *About 250 lines.*
By value, and by pointer over 256 bytes as today, with a copy wherever one might be needed. Structs with links
wait.
*Done when* all programs that need nothing but structs of a fixed size, globals and what was there before are
printed, and do the same as in the interpreter. By the table these are at most 245.

**6. One kind of destination, in HIR.** *About 900 lines, most of which exist as a trial.*
The rules of section 5 in the verifier and the interpreter. With them come the types that they are about: `T[]`,
`T[..k]`, `T[..]`, structs with one of these in front of another field or at the end, and links of both kinds.
They come in the text, the verifier and the interpreter, and only by hand. `build result` and the `return` that
owns its results stay as they are written, and go through rules 1, 2, 3 and 5. A `move` in one goes on meaning
only "by its name", and `named.h` decides whether the array can lie there. In a `build part`, a `move` is a
promise, and rule 4 holds. So the translation and all passes stay as well, and the C is the same to the byte.

Whether a limited array is full is an operation of its own, `check.capacity`, since [reading
19](../../ir/readings.md#19-when-a-full-array-notices-that-it-is-full) puts it before the argument in one case
and behind it in another. And `leads.h` has to stop forgetting: today it drops what an array held when that is
emptied or written as a whole. In a `T[..k]` or a `T[..]`, and wherever a link can lead, a reference may still
read a removed element ([§5.3](../goose_spec.md#53-limited-arrays-k--)), also if the array is part of something
larger that is assigned to. A `push` that uses such a slot again writes an element, and the table says so.
*Done when* the programs of the trial pass, what is wrong is refused, and random programs do what the evaluator
says. Among those by hand are [named_result_sibling_read](../../test/codegen/named_result_sibling_read.goose),
`above` in [exits.goose](../../ir/test/programs/exits.goose), and `fill` from section 5, each with its calls and
without.

**7. The same in MIR and C, for today's arrays.** *About 500 lines, most of them changed ones.*
It begins with what section 5 says about bytes: in the interpreter for MIR, parts lie one behind the other, and
links are distances. `mk` from section 5, the same through a `return … from`, and one with an `N&<varint>` are
written by hand in MIR. If that goes wrong, it goes wrong here and not in step 8. Then a local lies where a
destination goes, from its declaration on. Every exit whose place is taken does what a `return … from` does
today: its value waits, all else is given back, and it is moved last. Each copy that is made today gets its
reason, and the numbers are written down for each program before anything is changed. The interpreter also
counts an array of a fixed size that is loaded or stored as a whole.
*Done when* `squares` with its body in the place of the call, as in section 5, copies nothing. `back` in the
IR's own tests, which stays HIR today, is lowered, and so is each other case that the
[README](../../ir/README.md#mir) lists as not made into MIR, or it says why no program needs it. `bringing` and
`above` stay right, and no program copies more than before for any reason but an exit.

**8. Four small kinds of data that are hard to place, all the way to C.** *About 1,000 lines, the least certain
number.*
Not to have them, but since they could overturn the steps before: a struct with a string in front of another
field, a struct with an open end that is the last field of another, a `T[..k]` and a `T[..]`, and elements with
links, handed on through several functions. By hand where the translation would be much work. Only in the way
that never mixes.
*Done when* these do in C what was worked out by hand from the spec:

* the links of section 5, also in a value that an exit out of its own value abandons, and through calls,
* an assignment of a struct with a string and an open end, and one of an element with a link to its neighbour,
  that are left halfway,
* a slot that is used again while a link still leads there, in a `T[..k]` and in a `T[>..]`, with a new value
  that reads the old one, one that an exit abandons, and a whole assignment that is left halfway while a link
  still leads to a removed element ([relative_link_reuse](../../test/storage/relative_link_reuse.goose) has such
  a link),
* a result that does not fit, and one that does, in a block with a `defer`
  ([reading 13](../../ir/readings.md#13-when-a-result-does-not-fit-and-which-line-is-named)), which step 9 does
  again after inlining,
* an exit's value for the last slot of a `T[..k]`, where there is no room behind it, and one for an array in
  which a link leads to an element that was removed,
* the core of `through_slot` in [bce_call_growth](../../test/optimizer/bce_call_growth.goose), where one
  reference to a slot stays, and the reference that is read through it is another one once the slot is used again:
  the new one if the new element is finished, and the old one if an exit abandons it. What was read before that
  does not change,
* the core of four tests, each as HIR by hand:
  [variable_prefix_frame_tail](../../test/codegen/variable_prefix_frame_tail.goose) (a struct with an open end
  inside one with a string),
  [relative_limited_prefix_kept](../../test/storage/relative_limited_prefix_kept.goose) (a link to an element
  that was taken away, in a `Node[..]`),
  [relative_destination_results](../../test/storage/relative_destination_results.goose) (links to neighbours
  through several functions, and one to itself in a pool) and
  [named_result_field_link_conversion](../../test/storage/named_result_field_link_conversion.goose) (elements
  that move together when the length in front of them goes).

Today's compiler is right in the four tests and wrong in most of the others. That the tests pass as they are is
a condition of stage 4, since they use much more of the language.
*It answers* whether what is left of the language is only more of the same.

**9. Inlining.** *About 450 lines.*
The first pass that changes HIR. It takes any function that is in no cycle of calls, also one that is called
several times. A switch says which, by name. Which ones are worth it is not decided here. The chain of step 4
gets a link for each call that was removed.

What is known when a function begins, and that a check is proved, are claims that a removed call must not
break. Both come here, by hand: a function that begins with `n <= a.len` and has a check marked that rests on
it. Only the interpreter reads such a mark, and still looks at what the check asks. A mark in a file is no
proof ([readings](../../ir/readings.md)), so the C keeps the check. The interpreter looks at the fact where the
function begins, after all arguments are evaluated. The array's length may have changed since `n` was computed.

Of 838 functions with HIR that are called once, 20 give an array that grows. These decide whether step 6 was
right. Of the others some of each kind are taken: with early returns (230), in the library (45), with several
results (20), with `defer`s (15). Steps 10 and 11 need a few small ones: `same` and `mirror`, and `add` and
`turn`, the two functions of the program that step 11 measures. `blur` is inlined too, but only to compare,
since step 14 has to do without.

Two things could go wrong here without anybody noticing:

* *Functions that are left from elsewhere.* If another function has a `return … from f`, then `f` is only
  inlined together with that one. Otherwise no call of `f` is left that it could end.
* *Two results.* The second is built or computed inside the region of the first, so that neither counts as
  finished before both are. A second result that is a number waits in a local there. What can fail when the
  first is finished, such as a length that does not fit, is still checked before the second is computed.

A `move` in a `return` is no promise, and in a part it is one. So the pass asks what `named.h` asks today before
it writes one, and writes a `copy` where the answer is no.
*Done when* each program that was chosen beforehand *is* inlined, has its aborts at the position they had, and
has no copy more than before, but for arguments that were lent before and are copied now. Those are put on a
list, from what `c.h` says it lends. Among the programs are a link from step 8, `return d, d[0]`, and `fill`
from section 5. A wrong `n <= a.len` is found before inlining and after it, and so is a wrong mark
at a check where the fact at the beginning is true: if the pass lost the marks, the first alone would not show it.
*It answers* whether HIR can be rewritten, and whether step 6 was right.

**Then the work stops, for a look at the whole.** This is what there is by then:

* A command that prints a whole C program without today's generator, for numbers, arrays, globals, simple C
  functions and structs of a fixed size. That is at most 245 of the 1,140 programs, and 8 of the 67 real ones.
  Floats, text, enums and optionals are missing. Data of variable size works only in programs written as HIR.
* `goose` is unchanged, and nothing is faster.

And these are the questions. When a call is removed:

* Is what was built in its place still built there?
* Does the result still belong to the same storage?
* Does an interrupted construction leave the same behind?
* Can nobody else tell?
* Is what was claimed still true, and does a failure still name the right place and function?

If the answer to the first four is yes, section 5 holds, and with it the way in which the rest of the language
is built. The owner decides then how to go on. Questions 8 to 10 and 12 of [section
3](#3-what-could-go-wrong-late) are still open, and part two is about them. If one of the first four answers is
no, nothing is added before section 5 has been designed again. If only the last one is, that goes for claims
and positions, and section 5 stays.

### Part two: does it hold when code is changed?

This part is only an outline, and is looked at again after part one. Steps 10, 13 and 14 answer a question of
section 3. Step 11 is the first optimization with structs and could wait, and step 12 brings programs to test
with. So it may be better to begin with step 12.

**10. Where large values are.** *About 450 lines.*
Decision 10 as a whole, first for arrays, where the C should have the same number of copies as now, and then for
structs. A literal or a result is built where it goes, also at the end of an array, if nothing that runs
meanwhile can lead there.
*Done when* `same(a, a)` in [identity.goose](../../ir/test/programs/identity.goose) is false, `k = mirror(k)` in
[lent_result_unfresh.goose](../../test/codegen/lent_result_unfresh.goose) is right, both also after inlining,
the list of arguments from step 9 that were lent and are now copied is empty, and the interpreter finds each
condition when it is broken on purpose.

**11. Splitting a struct into its fields**, if nobody refers to it. *About 200 lines.* It is the first user of
parts of values, of several values from an `if`, and of the table of step 2. By hand, a program with small
structs took 3.6 s with TinyCC, 1.6 s with its two small functions inlined, and 0.34 s with the structs split as
well. Splitting alone brought nothing.
*Done when* the pass splits these structs by itself once the functions are inlined, and every program does the
same with it and without it. The speed is measured.

**12. What is cheap by then.** *About 500 lines, 213 of which exist as a trial.*
Floats, `str` and `format` into an array that grows, C functions with slices and text, four helpers like
`chunk`, and `par for` and `simd for` as plain loops, which the spec allows but for reductions of floats. HIR
keeps that such a loop was marked, and what it reduces. That is a claim. The interpreter checks it: for each
cell it notes which iteration wrote or read it, and one that writes what another touches is a mistake, unless
the loop reduces there or the storage began in the same iteration (tried, 43 lines). Running the loop
backwards, with integers, is a second test, where nothing aborts. By itself it is a weak one: a loop that adds
into one shared cell gives the same both ways. A marked loop stays a `count` or a `for`, since a counter of our
own would be shared. A pass that cannot keep the claim takes the mark away. Pure C functions that take slices
come here as well. None of it decides anything. But every step is judged by running programs: 366 can be
covered as a whole then, and 126 are now. So single ones of these can come earlier, if a step gets better tests
by it.
*Done when* the programs that this adds are on the list of those that are covered, and do the same as in the
interpreter.

**13. Leaving a function and coming back.** *About 300 lines, and an experiment that is thrown away.*
`suspend` as an operation in the verifier, the interpreter and C, with a frame that is written by hand, and
then the simplest coroutine from the checked tree, whose frame is a struct. What it keeps and the numbers of
its `yield`s come from that tree, before any pass ([reading
36](../../ir/readings.md#36-the-frame-of-a-coroutine-is-fixed-before-optimizing)). [ir.md,
5.2](ir.md#52-coroutines) has the rule: nothing lives across it but what the frame keeps. The studies found
where it says too little: a `count` or `for` keeps a counter that is no value. Today's verifier lets it
through, and the program never ends at `-O2`. Nor may anything lent live across it, a region that is open, or a
top that is not in memory.
*Done when* a frame is copied halfway, and both go on with different inputs, a copy that is made while the body
runs is what [reading 40](../../ir/readings.md#40-a-copy-of-a-coroutine-that-is-running) says, and a pass that
removes an earlier `suspend` changes no byte of a frame.

A local in a frame has no contents before its first store, though its bytes are zero.

The experiment is one loop of a `simd for` in lanes, only in the interpreter: with a `while` that ends at
different times in different lanes, an access that would be out of bounds in a lane that is switched off, and a
last group that is not full. The loop `lanes` in
[spmd_index_type_optional](../../test/codegen/spmd_index_type_optional.goose) has the last two, and no check in
front of its access, since the type promises the index. In a lane that is off, neither the claim nor the access
counts. The `while` has to be added. Lanes are the only thing found that might want another form of MIR.

**14. An array's base, length and top in variables.** *About 350 lines.*
A pass on MIR, with a region that says for one array that these three are in variables meanwhile, the top only
if the loop pushes. First loops that only read and write elements, as in `blur`. Then loops that push: 265 of
310 need nothing to be known about other arrays. Then one that does, `for i in src.len { dst.push(src[i]); }`.
It shows how what `leads.h` finds in HIR gets to a pass on MIR ([question 7](ir.md#15-open-questions)). While
the region is open, the interpreter puts wrong values into memory on purpose, so that whoever still looks there
is found. `c.h` loses its own case. A pure C function counts as a reader of all three. And a write to a slot
that holds a reference or a slice ends what was known through it: after a `clear` and a `push`, what
is read through an old reference to the slot is another array, of another length.

With gcc this alone brings no vectors back (section 2). So `blur` is written a second time, by hand, with its
checks marked as proved and its loop as independent, and both facts have to get from HIR to the C. No pass
finds them in this stage, so a switch, which is only there for this, says that the marks are to be believed.
That the iterations are independent is another fact than that the program marked the loop: in a marked loop the
failure of any iteration may be the one that is reported, in any other the first one counts. And it has to hold
for the loop as it is in the end. The top of a stack, a variable or a copy that lowering adds can be shared by
all iterations, and then the fact goes. (`ivdep` speaks of all the memory that the C loop touches.)
*Done when* `blur` has its vectors back with clang `-O2`, without inlining and with all its checks. With gcc
`-O2` it has them in the second version, while the interpreter still checks both facts. `-O2` is what `goose`
uses, and at `-O3` clang would find them without this step. A planted look at the old base, length or top is
found, also through a call, another name of the array, a reference that leads to another array since, and an
exit. So is a load that is moved in front of the test that its claim rests on, and a loop that is still marked
as independent though lowering has put something shared into it.
*It answers* whether MIR can take a decision about speed that is checked and can be switched off, and how a
fact from HIR gets there. If not, `push` has to be taken apart after all.

**15. Look at it again.**
The table of section 2 with what is really covered. The speed of C from the IR alone against `goose`, for
clang, gcc and TinyCC each by itself. (Of the C that mixes, with clang 1.05 times the time and with gcc 1.10,
without `blur` and its like and `matmul`, and 1.20 and 1.31 with them.) What this has cost, and what merging
master has cost. The owner decides whether `goose` gets a switch for C from the IR. For ten functions, a
reviewer writes down what someone who makes machine code from their MIR would still have to ask, and whom. Then
the plan of the next stage.

## 7. How each step is tested

As in [stage 2](ir_stage2.md#7-how-each-step-is-tested), with these changes:

* **C from the IR alone is compared with the interpreter**, as HIR and as MIR, and after each pass. Today's
  generator is the third voice, and is only asked where it can run the program.
* **The programs that a step is about have their expected output written down**, worked out from the spec. The
  interpreter and the C can share a wrong idea, as both come from the same plan.
* **Those programs must take the way that is meant.** If a function stays HIR, is refused, or a pass leaves it
  alone, that is a failure for them. For all others it is counted, and none that was covered may be lost without
  a decision.
* **In the C that never mixes, checks take the place of corrections**: the top of a stack is where the length
  says.
* **Every new type goes into the random programs**, in the same step. They found most mistakes of stage 2, and
  three of the four in the rules of section 5.
* **Where a reading leaves something open** (10, 22, 24 and 30), such a program says what has to hold, and not
  the whole output.
* **Each new rule of the verifier has a program written by hand that breaks it**, and a mistake planted for it.
* **Speed is measured and is no condition**, but for `blur` in step 14. What is watched besides:
  `speed/push_bytes` (1.3 times as long as today's with clang), and small structs with TinyCC.
* **Where a program differs from `goose`, `goose --no-bce` is asked as well**, before the mistake is looked for
  in the IR. BCE now also removes `assert`s that it takes for proved, so a check that it removes wrongly is
  hidden more often than before. How often a pure C function is called is not compared at all.
* **Nothing uses the network.** Goose fetches packages by itself, for the programs in `test/ui` and
  `test/physics` and a few in `samples/`. Those are left out, and the tests run with the network cut off.

## 8. When to stop

* **The rules of section 5 do not hold in MIR**, where the parts lie one behind the other, or each kind of
  destination needs one of its own. Then the types of variable size need a design of their own, before anything
  else goes on.
* **A copy that the spec forbids cannot be avoided**, other than for a place that others can see, or the
  verifier cannot tell what may lie somewhere from what may not.
* **Inlining loses something that is needed to be right**, or the pass has to be told about single constructs of
  Goose.
* **Step 8 needs changes to what steps 4 to 7 have decided**, and not only additions.
* **The same rule of the language is written a second time in a printer**, or a pass or a printer cannot tell
  whether something that it relies on is still true. A pass that then gives up what was known and keeps the
  check has not failed.
* A step that takes more than twice the lines of its guess is a reason to write down why, and to look at the
  plan before the next one.

## 9. What comes after

**Stage 4: the rest of the language**, in the order in which it is wanted: enums and optionals, limited arrays
and the other data of variable size, links in general, views of bytes, format functions, index types, threads
and `par for` on several of them, lanes, pools, debug information, `root struct`s. Not tried at all so far: an
enum with an open end.

A `root struct` can have several arrays that grow, and is handed on as a whole. Each of its fields is storage
of its own then, a `W&` is one reference for each, and HIR needs nothing new for it, as far as a study could
tell. Index types can name such a field. All kinds of them have to be there before BCE is, since §7.14 names
what they prove. An array that an index or bound type names never gets shorter, and the module will have to say
so. HIR drops that today. (A pool that a relative reference names can get shorter.) Two things about them are
easily got wrong:

* A `u32 in a` proves nothing about a length that was read before the value was made. In `log[logged(weight)]`
  ([claims_report](../../test/optimizer/claims_report.goose)) the callee pushes and gives the index of what it
  pushed, and the check has to stay.
* `x as (u32 upto a)` takes the length itself as well, and a failure names the length and not the number after
  it.

The last part of it is BCE on the IR. It is an optimization, but `checkfree` is part of the language, and only
when the IR can judge that itself is the backend independent as a whole.
[§7.14](../goose_spec.md#714-checkfree-fn-no-bounds-check-left) lists what has to be proved, and today's
compiler proves more: `blur` is `checkfree`, and only the lengths at its calls show that it can be. So each
`checkfree` function in `test/`, `samples/` and `bench/` that is rightly accepted today has to be accepted
then. For others the verdict may differ. A trial on HIR as it is took away 2,104 of 4,280 bounds, slice and
`pop` checks in the tests, without SSA. Of 543 lines where today's BCE removes every bounds and slice check, it
does so in 371. (Both on f7d58923.) Asserts, `pop_n`, `resize` and divisors, which BCE now looks at as well,
need nothing more of HIR.

Six rules of the trial were wrong at first, and neither the tests nor 1,299 random programs showed it. One was
about conversions from `u64`. The other five kept something for good that they had worked out with the help of
a condition: `a % b < b` is only true where `b > 0` is. **What was found with a condition holds only where the
condition does.** Our random programs did not have the shapes for that, and a small generator that has them
found it once in some thousand programs. So BCE is tested with tens of thousands of them, and a wrong rule that
is put in on purpose has to be found. `bench/bce_fuzz.py`, `bench/indep_fuzz.py` and the marks in
[loop_indep](../../test/optimizer/loop_indep.goose) can be used as they are by then.

With BCE comes the question which loops have independent iterations, which gcc and MSVC have to be told. The
reports of `--claims` come when what they report on is there.

At the end of stage 4 the IR can print C for every program. `goose` itself goes on using today's generator until
the IR's C is fast enough ([ir.md, section 11](ir.md#11-how-to-tell-whether-it-works)).

**Stage 5: optimizing**: which functions are worth inlining, and what the table of section 2 says is missing.
Then today's generator, optimizer and BCE can go.

**Left out of this stage on purpose:** a bounds-check pass, since the trial found nothing in it that asks for
another IR. Which functions are worth inlining. Constants, unused code and common subexpressions, which would
show nothing new. Lifetimes checked on the IR ([ir.md, 8.3](ir.md#83-when-to-look-at-it-again)): with structs
and globals there, the hard examples for that can be written, and step 15 can say whether it is time.

## 10. Questions about Goose that came up

None of these holds up a step (decision 13), but each is seen by programs. The IR's answers are in
[readings.md](../../ir/readings.md), in this order: reading 16, the table of what is settled already, readings 1
and 19, 28, 36 and 15. That file has all other questions of this kind as well.

* Whether a new value may be built elsewhere, if others can still see what lies at its place.
  [§4.3](../goose_spec.md#43-the-in-place-construction-guarantee) says that a fixed-size value with links is
  built directly where it goes. But the element that it replaces can be read until then
  ([§5.1](../goose_spec.md#51-grow-only-)), also by the new value itself. Today's compiler shows a half-built
  element there. §4.3 would need an exception: such a value may be built elsewhere, with links that are right
  for its place, and an exit leaves the old one.
* §7.3 could say that links in the value of an exit are written for the place that it is moved to. It follows
  from [§3.9](../goose_spec.md#39-relative-references), but neither mentions the other.
* What holds if a `T[..k]` gets shorter while an element is computed that is then pushed to it. Today's compiler
  gives two answers, depending on whether the element has links.
* What an overload of `format` finds in `out.len` when it begins: 2 in `print("ab", p)`, and 0 in `str("ab",
  p)`.
* The tag of a suspended coroutine, which `to_bytes` shows, depends on the optimizer if a `yield` is in code
  that it removes.
* Whether a `par for` is refused for an array of more than 4,096 bytes depends on what has been inlined, and the
  spec does not ask for a refusal.

## 11. What this changes in the design

These places say something else, and are changed together with this plan. In [ir.md](ir.md):

* *Sections 0 and 1*: globals, structs and destinations come before the first optimization. Faster programs were
  no goal. They are the goal of stage 5.
* *Section 4.3*: finding a place reads nothing that can change, instead of no memory at all.
* *Section 4.4*: fields, elements and parts are destinations as well.
* *Section 4.9*: the interpreter keeps whole values, and knows for each the byte where it lies.
* *Sections 8.1 and 8.2*: whether a `par for` is refused goes by types, and needs neither stacks nor MIR.
* *Sections 9 and 10*: stage 3 is this plan, and the decision point is after it. BCE is the end of stage 4, and
  today's generator goes after stage 5. Its verdict has to be the same for the programs that there are, and not
  for every program.
* *Section 12*: changes have to be made in both generators until then.
* *Section 15*: question 6 is answered for this stage by decision 2, question 8 by section 5, and question 4 by
  decision 11 as far as anyone has seen. Question 7 has an answer to try, in step 14.
* *Section 11*: the limit for speed holds for clang and for gcc, each by itself.
* *Appendix A*: no operation gives a location, and `format` adds each piece of text by itself. So an overload
  finds all that was written before it, also of its own argument. For a target that is no `u8[>..]`, an argument
  with an overload in it has a text of its own, which is added when it is done
  ([reading 28](../../ir/readings.md#28-what-an-overload-of-format-finds)).

In [ir_stage2.md](ir_stage2.md): structs, globals and floats come in this stage, and not in stage 4 (*section
9*), and this plan takes the place of what it recommends (*section 10*).

What stays: every exit is written out, with its value moved last (*5.1*), coroutines (*5.2*), the limits for
speed (*11*), and that the lifetime checks stay in the type checker (*8*).
