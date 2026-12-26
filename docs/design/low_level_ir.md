# One IR, from the tree to C and later to machine code

The plan for the long-term design. None of its steps is built yet. It builds on the paused
IR work, described in [ir/README.md](../../ir/README.md), [ir.md](ir.md) and
[ir_stage3.md](ir_stage3.md), and replaces the order of work there. Numbers are from
trials on 2026-12-26 in private copies. Section 2 says what they cover.

## 0. Summary

* **The design.** Goose optimizes the checked tree as today. Then the tree is translated,
  once, to one IR. C is printed from that IR. A backend of our own can be added later and
  starts from the same IR.
* **It does the work of a mid-level IR.** What a mid-level IR would hold is in it. What we
  do not build is a chain of separate IRs, each with its own data structure and a
  translation to the next.
* **We do not start from nothing.** The paused work has most of it for part of the
  language: data structure, verifier, interpreter, C printer. Its HIR and MIR were always
  one data structure, in two forms. Of the operations, two exist only in the first form
  and seven only in the second.
* **What changes** is where it starts. It was made before Goose's optimizer and bounds
  check elimination (BCE), and would have needed its own before its C is fast. Made after
  them, it keeps what they found out.
* **Next** are the steps that can still overturn the design. Then we stop and look at it,
  before the rest of the language is added.

## 1. The design

    source -> parse -> resolve -> check -> optimize, BCE     (the tree)
                                                |
                                                v  one translation
                                           IR, early form    what happens, in which order
                                                |
                                                v
                                           IR, placed form   and where each thing lies
                                             |      |
                                             v      v  (later, open)
                                             C      machine form -> machine code

**What stays on the tree:** checking, the optimizer, and BCE. `checkfree` is judged there.
Each can move later if the IR does it better, and only then.

**What the translation settles, once:** the order of evaluation, each load and store, and
what every way out of a block does. Where a result is built is settled on the way to the
placed form. Today the C generator decides these while it prints.

**What the C printer may do:** say what an operation does in C, put values back into
expressions, and work around C compilers. All it decides follows from the placed form and
a written calling convention. The interpreter can run the same without C.

**Two forms, two contracts.** The early form has storage without a place, `defer`s where
they were written, and results that are not placed yet. In the placed form each stack has
one user at a time, every way out is written out, and every finished result has gone
somewhere. A verifier checks each. They share one data structure as long as most
operations mean the same in both.

**The machine form is not promised.** Choosing instructions, registers and free jumps may
fit badly into blocks inside blocks. Then it gets a data structure of its own, below this
IR. What matters now is that a backend can start from the placed form.

**Why C first.** Every operation can be tested by running C, long before there is a
backend. And C stays: for wasm, for other machines, and to compare machine code with.

## 2. What was tried

The paused IR (`ae73bac2`) was made after the optimizer and BCE. This took about 35 lines,
mostly for function bodies that the optimizer has copied into their caller.

**It fits.** 181 programs from the compiler's tests (117), the IR's tests (59) and
benchmarks (5) were compared with today's `goose`, whole programs through C. 164 are the
same. Six differ only in warnings that the IR does not give. In five, today's output is
the wrong one. Six are not translated: gaps in the 35 lines. In ten of them all, the
interpreter also objects to a temporary that is given back too early, although the C
prints the right thing.

**With clang it is about as fast.** Instructions executed, over today's `goose -O2`, in 16
small programs that each stress one thing (geometric means):

| | IR made before the optimizer | after it |
|---|---:|---:|
| clang `-O2` | 1.47 | 1.05 |
| gcc `-O2` | 1.60 | 1.40 |

After it, clang is above 1.1 in two: 1.9 for bytes pushed one by one, and 1.2 for results
of functions that were inlined, which are copied now. gcc is at 4.6 in three variants of
`blur`, at 1.6 for the pushed bytes and at 1.3 for `sieve`. The C for `blur` does not say
that its iterations are independent, and reads each base and length again. That this is
the whole reason is likely, but not shown.

**It can check Goose's proofs.** Where BCE has proved a check, the IR leaves it out: 1,053
of 1,237 in these programs. Five known programs in which today's C misses a check that is
needed were tried. `goose` prints wrong values for them. The IR stopped all five: three
because the proof is false, one because it does an earlier check that `goose` leaves out,
and one because a reference leads where it should not. But the interpreter tests a proof
only where the place is used or the slice is made. That can be later than the check, or
never. A false one before `rows[0].len` went unnoticed when its check was taken out by
hand. So the check has to stay in the IR, marked as proved.

**It gets `defer` right.** Seven kinds of mistakes are known in today's C where a way out
meets a `defer` or a returned reference. The IR has six right, with its ordinary rules for
loads, destinations and ways out. For one of them the trial's own 35 lines had to be
corrected first. The seventh needs `simd for`, which is not covered. It also has two
mistakes right that inlining makes today: a condition that is a `bool&`, and a number that
loses its conversion.

**What this does not show.** The programs use integers, slices, arrays and simple control
flow. There are no structs, enums, data of variable size inside other data, threads, SIMD
or coroutines. That is where the design can still fail.

## 3. How the IR says things

This is the part to get right. Much of it exists. What is dear to change later is marked
*.

| | |
|---|---|
| Order of evaluation | The order of the operations. No operation does two things whose order matters. |
| Loads and stores * | Operations. A reference is a value, and reading through it is a load. An inlined body first finishes the callee's own result, leaves, and then the caller loads or converts it. |
| Control flow | Blocks inside blocks, with loops that remain loops, so that C compilers and SIMD can use them. A value is given once. Variables that change are storage. No SSA. |
| Ways out | Written out in the placed form: complete the value, then for each scope drop what is half built, run its `defer`s, give back its storage. A call that can be left through says what happens then. |
| Destinations * | What something is built *for*, and where it lies *meanwhile*, are two things. See below. |
| How long something lives * | Storage has a name, a start and an end. A temporary belongs to a block, also after inlining. |
| Checks * | Operations that can stop the program. A proved one stays, marked, at its place. C leaves it out, and the interpreter does it. |
| Where references lead | Two facts, kept apart: what a reference may lead to exactly, and how long it may be used at most. |
| What an operation does | One table with an entry for each: what it reads, writes and grows, and whether it can stop the program. Whether it may be done earlier, and whether it may be left out, are questions of their own. |
| Where code came from | Source line, function, and the calls that it was inlined through. `checkfree` errors and proofs need it. |
| Independent iterations | A fact about the loop as it is in the IR. If a step puts something into the loop that its iterations share, as the top of a stack, the fact goes. |

**Destinations** are the hard part, and `ir_stage3.md` (section 5) has worked them out.
Its rules stay:

* A finished value replaces the unfinished ones around it that are built for the same
  target. A `return` that takes the place of another gives up all results of that one,
  also those that were finished.
* A value may wait elsewhere, while its links are already written for where it will lie.
* A local for which the spec promises it (§7.3) lies in the result's place from its
  declaration on.
* Building one value and adding a run of elements are different things.
* An element that was taken away may still be seen through a link.

**Rules for the whole.**

* Nothing in the early and placed forms depends on C.
* What the spec promises about where results are built is kept by the step to the placed
  form. It is not an optimization, and holds after inlining too.
* The program is right without any speed pass, and each can be turned off.
* A pass keeps the meaning of every operation that it touches or moves something past. A
  fact that it cannot show to hold any more, it drops.

## 4. What becomes of the paused work

| Part | |
|---|---|
| Data structure, text form, verifier, interpreter (about 6,200 lines) | Stay. |
| Translation from the tree (2,100) | Stays, and starts after BCE. It can also start before the optimizer, as now. That is kept for tests, since it checks the optimizer. |
| Ways out, places, results, stacks (1,100) | Stay: the step from early to placed. |
| C printer, whole programs (2,100) | Stay. |
| `goose-with-ir`: functions from the IR beside others from today's generator | Gets more useful, since it works with the optimizer on. Some functions have to come from the same generator. |
| Where references lead (730) | Stays, as a check and for later passes. |
| Inlining and BCE on the IR | Not needed for C from the IR any more. Later, if at all. |
| Stage 3's questions about types with parts, destinations and links | Open, and the hardest part. |

**Dropped: the plan for simplifying the tree.** Turning `x++` and calls of function values
into simpler nodes was to help later stages. The translation needs 3 and about 10 lines
for them, and today's C generator is to be replaced. A shared answer about exits is not
needed either: the IR is that answer.

**Not part of this plan: repairs of today's generator.** Four of the seven `defer`
mistakes have a patch of +41/-16 lines that passes all tests. It is worth having for those
who use Goose now, and does not depend on anything here.

## 5. Steps

Each step gets a short plan, then is built and reviewed. The names HIR and MIR change to
early and placed form where a file is touched anyway.

**0. One base.** Finish globals: they were built when the work was paused, but not fully
tested or committed. Bring the branch onto today's upstream.

**1. Start after the optimizer.** In three parts:

* *Translation.* First what the translator may expect of an optimized tree is written
  down, with a test for each: inlined bodies with their own result types and several
  results, temporaries that live as long as the caller's statement, captured variables,
  parameters that a loop made of a recursion assigns to, copied base cases. A named result
  of an inlined function is built where it goes, as the spec promises.
* *Proofs.* Proved checks stay, marked, with their place and the calls they came through.
  The interpreter does each. `checkfree` is judged on the tree, and it is tested that the
  translation adds no check to such a function.
* *Mixing.* `goose-with-ir` runs with the optimizer on. It counts how many functions come
  from the IR, and why the others do not.

*Done when* covered programs and random ones do the same as today's C apart from its
listed mistakes, the interpreter has nothing to object to, the known false proofs are
caught as such, and no array is copied that the spec says is built in place.

**2. One hard destination.** The test `relative_destination_results` builds values with
links where they go. To that comes a construction that is given up half built, and a
`defer` that looks at the result. Where this rests on our own readings of the spec (16 and
17 in `ir/readings.md`), that is said before the result is judged. Only what this needs of
structs and links is built. *Done when* it runs in the interpreter and in C, before and
after inlining, without a rule only for this case. If it does not, the design is changed
before anything else is built on it.

**3. A look down.** A few functions are taken to machine code in a trial that is thrown
away: a loop over an array, a `defer` with an early return, an array built as a result, a
call to a function that was compiled apart, and a `return … from` that brings an array.
This finds what the placed form does not say because C hides it: sizes and offsets, how
calls pass values, overflow, unaligned access. *Done when* they run and the gaps are
listed. Speed does not matter.

**4. As fast as today's C, for what is covered.** Base and length read once, tops in
variables, independent iterations told to the C compiler. Each is a pass on the placed
form, and none is in the printer. *The aim:* over the covered benchmarks at most 1.03
times today's instructions on average and 1.10 singly, with clang and gcc, and at most
1.05 times the time with TinyCC, compiling included. Times are measured too. A miss is
explained first. It counts against the design only if the reason is in the IR.

*Then stop, report and decide.*

**5. Data with parts.** Structs, one kind of destination, links, arrays with a limit,
strings inside structs: steps 4 to 8 of the paused stage 3, with what step 2 has shown.
Real programs start to be covered here.

**6. The rest of the language:** floats, enums and optionals, index types, formatting,
threads and `par for`, SIMD, coroutines, pools, debug information. SIMD and coroutines get
a trial of their own first, since today's code for them is large and works on the tree.

**7. The switch.** `goose` takes C from the IR for everything, and today's generator goes.

**8. Our own backend,** with its own plan. Nothing is built for it before.

## 6. How a step is judged

* **Right.** Output is the same as today's in all covered tests and in random programs, at
  `-O0` and `-O2`, with clang, gcc and TinyCC, and the interpreter agrees with the C. The
  IR made before the optimizer has to do the same as the one made after it. Where they
  differ from today's C, the spec decides, and the difference is listed.
* **Mistakes are found.** On purpose, a load is moved, a kept value is not read again, a
  `give` or an entry of the table is taken out, a false independence is claimed, a
  forbidden copy is put in. Each has to be noticed.
* **Fast enough,** as in step 4. The compiler takes at most 10% more time with the IR than
  with today's generator.
* **Said once.** Each choice about what a program means is made once, for both backends.
  An independent check may work out the answer again.

## 7. When to stop

* A copy that the spec forbids cannot be avoided after inlining, or a temporary cannot be
  given a block that is right.
* What BCE has proved cannot be kept through the translation.
* Step 2 or 5 needs a different rule for each kind of data.
* Step 3 finds that the placed form is built around C, so that a backend would start from
  the tree again.
* A speed pass needs the C printer to know how a program behaves.

## 8. The case against

* **It is a mid-level IR by another name.** Yes, that is what it does. It is the one IR we
  need on the way to C, and the design does not depend on what it is called.
* **Two C generators until step 7.** Yes, for a long time. They test each other meanwhile.
* **It relies on Goose's optimizer and BCE,** also on their mistakes. Yes. The interpreter
  tests the proofs, and the IR made before the optimizer tests the rest.
* **Just repair today's generator.** Its known mistakes with `defer` can be repaired in
  few lines. But the next kept value can bring the next one, and it can never be the start
  of a backend.
* **The hard part is not tested yet.** True. So step 2 comes early, and nothing is
  promised about the switch before step 5.
