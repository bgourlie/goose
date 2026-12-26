# Stage 2: C from HIR, one function at a time

The plan for stage 2 of [the IR design](ir.md#10-order-of-work). It says in which steps
the work goes, what each has to show, and when to stop. Each step still gets a short plan
of its own before it is built. If one finds that this plan has to change, it is changed
here in the same commit.

**Where it is:** done. Step 9 was not needed, as was measured. [Section 10](#10-what-stage-2-cost-and-found)
says what it cost, what came out, and what to do next.

## 1. What it is for

Stage 1 can describe, check and run a program, but nothing is made from it. In stage 2
the functions that HIR covers are lowered to MIR and printed as C. All others come from
today's generator, in the same C file.

What this gives:

* **Rules of the spec that can be checked by a program.** Today nothing checks that two
  arrays never grow on the same data stack, or that a result is built in its place and
  not copied there.
* **A second way to generate code**, to compare with the first. A mistake in either shows
  up as a difference.
* **The ground for stage 3.** An optimization on HIR has no effect before C comes from it.

What it does not give: faster programs. `goose` itself does not change, and nobody who
uses it notices anything.

## 2. What was measured first

On a copy of the compiler, with every program in `test/` and `samples/`:

**Today's generator does not need the optimizer.** With the optimizer turned off
completely, not just at `-O0`, the test suite gives the same results, apart from two
kinds of failure. One is the tests of what the optimizer and BCE do. The other is
10 programs that negate the smallest integer: the optimizer always folds that, and without
it the generator names a helper, `gs_neg_u64`, that does not exist. One line in the
generated C defines it, for this experiment only.

**Single functions go much further than whole programs.** 122 of the 1,103 programs that
compile have only functions that HIR covers. 647 have at least one. Of the 7,747
functions in them, 2,469 are covered. About that many come within reach step by step:

| With | Functions | Programs with at least one | Step |
|---|---:|---:|---:|
| integers, booleans, control flow, calls, captured variables | 700 | 356 | 2 |
| references, slices, fixed-size arrays | 1,387 | 478 | 3 |
| arrays that grow, reached by reference or its own | 1,769 | 552 | 4 |
| such arrays as results and by value, and whole assignment | 1,893 | 567 | 5 |
| `print` | 2,264 | 641 | 6 |
| `defer`, `return … from`, and exits while something is built | 2,468 | 647 | 8 |

Step 2 came to 770, in 362 programs, step 3 to 1,578, in 506, step 4 to 1,844, in 555,
step 5 to 1,884, in 558, step 6 to 2,260, in 634, step 7 to 2,346, in 640, and step 8 to 2,431,
in 644.

In `bench/goose` it is 31 of 170 functions, and 4 of 32 programs as a whole. That is
still too little to judge speed.

## 3. Decisions

**1. Both generators start from the checked tree. The optimizer and BCE are off.**
[ir.md, 4.1](ir.md#41-where-it-starts) allowed the C path to start from the optimized
tree. Then the translation would have to take in inlined blocks, captured variables under
other names, and functions that are gone, only to drop all that later. Now both sides see
the same functions, the same captured variables and every check.

The price is that the C is slower than `goose`'s: without inlining, folding, tail calls
made into loops, reshaped loops and removed checks. `checkfree` is not verified either.
Stage 3 brings back only the first of these. A comparison of speed has to be with today's
generator on the same tree.

**2. `src/` does not change.** The work goes into a program of its own, `goose-with-ir`:
the whole compiler with its command line, so that it can run the test suite. The build
makes it from patched copies, as it does `goose-ir-past`. There are four places to patch,
in three files: include the IR, leave the optimizer out, leave BCE out, and ask the IR
first when a function's C is to be written (`EmitSpec`). If one of them changes on master,
only this program stops building.

**3. Only the body of a function comes from the IR.** Names, signatures, C types and the
count of data stacks stay with today's generator, which works them out for all functions
alike. [Section 4](#4-what-both-generators-have-to-keep-to) says what a body has to keep to.

**4. HIR still does not point into the tree.** The translation gives a table beside it:
which specialization a function is, which variable each storage is that it is handed, and
which kinds of a `T[>..]` the program has. Only the printing of C uses that table. The
other parameters are in the same order in both, and the types of the tree are made again
from those of HIR. One type in HIR can be two in C: an `i64[>..]&[2]` and an
`i64[>..<]&[2]`. If a program has the one, and an `i64[>..<]` anywhere, the functions that
use it stay with today's generator. Only 1 of the 2,469 has such a type at all.

**5. MIR is not another format.** It has the same data structures, text form, reader and
printer, with more operations. The table of operations says for each whether it is for
HIR, for MIR or for both, and the verifier is told which of them it is looking at. An
operation that is in both means the same in both.

**6. What a step cannot do right yet, it leaves to today's generator**, with the reason,
and these are counted. A copy that the spec does not allow is not right either, even if
the program prints the same. So the C is right after every step. There is one exception, for
[results that wait](#an-exit-whose-value-lies-behind-what-it-gives-up) until an exit is done.

**7. Simple C first.** Each value is computed into a C variable, declared at the start of
the function. Values that are not needed at the same time share one, or a recursion would
not get as deep as today. Keeping a stack's top in a variable across a loop is not part of
stage 2, and folding values into expressions only if step 10 shows a need. (It did, for TinyCC.)

**8. A `defer` may not use long returns at all, in HIR too.** The spec forbids it, also
in what the body calls ([§6.6](../goose_spec.md#66-defer)), and one variable in the
runtime serves all of them. HIR allowed it before step 1, without need.

## 4. What both generators have to keep to

A function from the IR is called by functions of today's generator, and calls them. So:

* **The whole body is made before anything of it is written.** Whether a function gets
  `gs_sp`, the number of its first free stack, is settled before the prototypes. If the body turns
  out to need a stack and has no `gs_sp`, or fits its signature in some other way not, the
  function is left to today's generator, and nothing has been noted of it.
* **Stacks.** The body reports how many it uses at most, and for every call, those made
  while leaving included, how many are in use then. `BoundStacks` does the rest.
* **Signature.** Slices and references to arrays that grow come in as two arguments each.
  Captured variables come in today's order. One result can be the C function's own, and
  the others go through pointers. Library functions hand on the position of their
  caller, `gs_at`.
* **Tops and lengths are in memory at every call.** Today's generator writes back what it
  keeps in variables, for everything a callee can reach. The IR's bodies always work in
  memory.
* **Large arrays.** An array of more than 256 bytes comes as a pointer, which may be to a
  variable of the caller, and twice the same. The body never writes through it. As a
  caller, the IR always makes a copy when the argument's turn comes, and gives a fresh
  place for a result.
* **Bugs of C compilers.** Two that today's generator works around concern the IR as well,
  [msvc-block-local-address and msvc-slice-header-copy](../../test/cc_bugs/README.md): it
  declares all variables at the start of the function, and stores through a slice by way of
  a pointer of its own. It has not been tried with MSVC.
* **Long returns.** A function that such a return can end in, with an array that grows as
  a result, saves the channel for that when it begins and puts it back at each exit. After
  a call, `gs_rf` is looked at before the results are, and cleared where the return ends.
* **Text that is read again.** `MergeSpecs` finds the numbers of long returns and the
  names of channels by their spelling in the C, and `--split` needs to know where each
  function begins and ends. So the IR spells and records these as today's generator does.
  This is an exception to the aim that no pass rewrites the IR's C
  ([ir.md, section 11](ir.md#11-how-to-tell-whether-it-works)), and ends with the old
  generator.

Functions that hand their elements on without a length (`_er`) are only made for arrays
that HIR does not have.

## 5. What MIR has to say

Only for what HIR covers. What there is of it so far is described in
[the reference](../../ir/README.md#mir).

* **Which stack.** Every array that can grow has a stack: number *k* of this function,
  the destination of result *i*, or the one that came with a parameter or a captured
  variable. The number is part of the storage, and shows in the text.
* **From when to when.** To declare storage, to take room on a stack for it, and to give
  that back are three operations. HIR declares the temporaries of a statement at its
  start. If they took their stack there, a recursive call in the statement would
  seem to hold one.
* **Large fixed-size arrays have a place, too.** Over 4,096 bytes that is a data stack,
  but in a recursion the native one. The place has to last until the last use, which can
  be after the block that made the value has ended.
* **How a top moves.** The reference says for `push`, `pop`, `truncate` and the `build`
  regions what they do to the top and when. They are not taken apart into writing at the top,
  moving it and changing the length, as was planned first: nothing needs these parts by
  themselves so far, and a `push` that is whole can be recognized as one. An exit that
  gives up what is being built does need to set the top back by itself: that is `drop`.
* **What a region is building** lies behind the array, and is not counted in its length
  until the end. A call into a region writes at the top as it is then, and gives its count
  apart. The count is what holds, and the top is set by it: a function of today's generator
  can return with the top elsewhere, if the array changes after that result. To give a region
  up is to set the top to the end of what the array has. For a new content that is nothing, or
  what another region for the same array has built, which has ended. For an append it is where
  the region began to write, and if it has not, the top stays where it is. That is not where
  it was entered, since an array that is appended to can change before the first write. Nor is it always
  the array's end: something of another function can lie behind that, if nothing was written.
* **What an exit does, in order.** It completes its value. Then, for each block that it
  leaves, from the innermost out, it runs the defers, gives back the room, and gives up what
  was being built, and the results that a return has already. At the very end the value goes to
  where it belongs. All of it is written out at every exit, with the defers, so that the exit
  itself only goes.
* **How a long return crosses functions.** After a call that one can pass through there
  is a test: go on, leave as well, or stop here and take the results. What there is to do if
  it leaves is in a block of the call.

Control flow stays structured: `if`, loops, and blocks that can be left.

**The interpreter gets real stacks for MIR.** For HIR it keeps what is being built apart from
everything else. For MIR each data stack is a run of values with a top, which is
measured in bytes as in C. It still knows which storage each value belongs to, whether it was
ever written, and whether its element is still there. The same address and type do not show
that. A push has to find its array's end at the top.

**The verifier for MIR** checks what the text shows:

* no two arrays that can grow have the same stack at the same time, even if both are
  empty;
* every exit leaves the function's own stacks as it found them;
* no call in a recursive cycle is made while one of them is in use;
* each call hands on only stacks above all that are in use.

### An exit whose value lies behind what it gives up

```goose
fn fail(n: i64) -> i64 { if n > 1 { return [9, 9] from build; } n }
fn fill(xs: i64[>..]&, n: i64) { defer print(xs); xs = [1, 2, 3, fail(n)]; }
fn build(n: i64) -> i64[>..] { var out: i64[>..] = [10, 20]; fill(out, n); return out; }
```

`out` is built where the result of `build` goes, and so is `[9, 9]`, behind the
`1, 2, 3` of the assignment. When the assignment is given up, `xs` has to be empty for the
`defer`, and for one in any function between `fill` and `build`. If one of them pushes to
`xs`, the next has to see that, and `[9, 9]` may not change. Today's generator gets this
wrong.

It is not only assignments. A defer that pushes to `out` writes over the `[9, 9]`, too, and
so does one that makes `out` shorter first.

**What was planned first does not work:** to let the emptied array go on behind the value,
with a new start. `out` has another name in each function that has a reference to it, but the
start is in one place, so that would do. But it need not be a named result. An array that
a caller of `build` appends to can be on the same stack, has contents, and is not over when the
exit is.

So **a result waits elsewhere where something could get in its way.** For each `return … from`
that brings an array:

1. If something may change an array that lies where the result goes, from where the first
   result is begun until all that the exit has to do in this function is done, the results are built on
   free stacks of the function's own, one for each. They are copied to where they go at the end.
   Such an array is any that the function has not made itself on a stack of its own, and a
   call that is handed one, or something that can lead to one, may change it.
2. In a function that the return passes through, the same is asked of what is done there: of
   the block of the call. If so, the result waits on a stack of that function until then.
3. Otherwise the results are built where they go, and nothing is copied but what the spec
   has ([§7.3](../goose_spec.md#73-return-values-and-result-placement)): at the end of each
   function they are moved down to where the top is then.

The first two make a copy that would not be needed if the array lies on another stack after
all, which a function cannot tell. That is the exception to decision 6. One stack for the
whole way would need one copy at most. It needs functions that know of it on the whole way, and
so it has to wait until today's generator is not among them. Until then each function on the way that
puts a result aside copies it twice, so what a return costs grows with the length of the
array times the number of these functions. A program made to show it, with long arrays and
a defer on each level, took 3 to 4 times as long, and a deep recursion 100 times. Step 10 measures
it, and also whether it is worth looking at run time if the two stacks are the same one.

**If the functions come from both generators, a program can go wrong that is right with either.**
In `build`, let there be two arrays that are returned by their names, each by another `return`.
Today's generator builds none of them where the result goes, but the IR can do that with one. If
`fill` comes from today's generator then, its defer pushes over the `[9, 9]`. Or let `fill` add
two elements in its defer, and a function between it and `build` take them away again. In today's
C they lie behind the `[9, 9]`, and in that from the IR in front of it. Each is right for itself,
but together the second takes a part of the `[9, 9]`.

It needs no defer. `return xs.pop(), [9] from f` takes an element away before it builds the `[9]`, and
today's generator goes by where the stack ended before that.

So the functions that such a `return … from` can leave, and those that it goes to, are all made
from the IR, or none is. Only those can come from either that have nothing to do with arrays that
grow, but for bringing them. It would be enough if a function changed none that can be where the
result goes. But the two generators do not agree about where an array is, and all that this would
bring is 3 functions in the tests and samples. As it is, 15 that could come from the IR stay with
today's generator, since another one of their group is not covered yet.

A function that is only called on the way can come from either as well: each operation of the IR
that makes an array longer or shorter does the same to the top of a stack as today's generator
does, whatever is there.

One limit is left. When a `return … from` leaves an `append` that has written something, today's
generator leaves that behind the array, which is a mistake for itself: a `push` after it is lost. A
program where that goes well by chance can give something else with functions from both.

## 6. Steps

Each is one commit: a short plan, Astra's review of it, the build, two reviews, commit
and push.

**1. HIR, one function at a time.**
A function that is called but not covered becomes a declaration without a body: its
types, the functions that a `return … from` in it can leave, and whether anything in it
uses long returns at all, for decision 8. Exported functions are covered as well, with
nothing known of where references lead in what C can get to. A `return x` can be told from
a `return copy(x)`, which HIR did not say before. The interpreter stops at a call to a
function without a body, and the analyses say that they do not cover such a module.
*Done when* all 2,469 functions pass the verifier, and their HIR reads back as it was
printed. These are the functions of section 2, each counted once. Counted by specialization,
as [functions.txt](../../ir/test/functions.txt) lists them, there are 4,101, 102 more in
`bench/goose`, and those of `ir/test`.

**2. The mixed program, with integers and control flow.**
`goose-with-ir`, the table of decision 4, the printer for C, all of section 4 that these
functions need, and functions with only integers, booleans, control flow, calls and
captured variables. No MIR is needed yet. A switch says which functions come from the IR,
by name or by chance, so that a wrong one can be found by halving.
*Done when* these functions are printed by the IR, and the tests of section 7 pass.

**3. References, slices and fixed-size arrays.**
Places, loads and stores, and arrays that grow as far as their length stays the same: it is
read, and their elements are read and changed. That can be an array that the function was
given by value, too. Making one for a call waits for step 5, and arrays over 4,096 bytes
wait for step 4.

**4. A function's own stacks: the first real MIR.**
Arrays that grow, reached by reference or local, and fixed-size arrays of more than 4,096
bytes that are local: when they take a stack and when they give it back. The step that lowers
to this, the interpreter's stacks and the verifier for MIR. Calls hand on the first free
stack. No array that grows is a result or passed by value yet, and no region can be left
early. Whole assignment is covered, unlike planned, since that is only another region. A
function stays with today's generator if its HIR makes a copy that the program does not ask
for. Step 9 says what more it would take.
*Done when* the interpreter gives the same for HIR and for MIR, and the C does the same.

**5. Arrays that grow in calls.**
As results, passed by value, and built by a call in a region. A result is built on the
stack that the caller chose, and the caller's array gets it when the call has returned. A
function that returns a local by its name waits for step 7, since it would need a copy.
One that a `return … from` can give such a result waits for step 8. So does a call that
can be left while a result is there that is not returned yet.

**6. `print`.**
Text is built on a data stack with the runtime's own functions for numbers. That stack is
part of the `print` in MIR: nothing but the line can be on it, so it needs no `take`. The C
has a loop for each array in the text, which MIR does not show. A `print` that an exit can
leave waits for step 8. From here on some whole programs consist only of functions from the
IR: 104 of the tests and samples, and 4 of the 32 benchmarks.

**7. Named results.**
A local that a `return` gives by its name is built in the result from its declaration
([§7.3](../goose_spec.md#73-return-values-and-result-placement)). Only where the text of
the function settles it: nothing after the local is taken, in the same return, can change it,
and other returns, as in `return []`, neither read nor change it once they build theirs.
Otherwise it is copied. MIR says which it is, with an operation for where the local gets its
place and one that makes the result of it. A result of another return is built at the start
of the place, once the local has been given back. The spec has it built behind the local and
moved down, which does the same, as long as no exit takes that result back.

A copy that the program did not ask for is right here, but for some of them the spec
guarantees that there is none. Step 9 is about those: where a call is handed the array, and
only reads it.

Today's generator does not look at what comes after the local in the same return. In
`return v, v.pop()`, the caller gets an array that lacks its last element, or has a stack with
the top elsewhere. The C from the IR is right there. For such programs, the tests compare it
with HIR, and not with today's C.
*Done when* examples with the expected place and number of copies pass.

**8. Exits.**
In two commits. The first has defers, regions and returns that are given up, and `return …
from` with results that are only values, all of it through one description of what an exit does.
Another function's array can pass through a function then only if there is nothing to do but
to give back that function's own arrays. The second has arrays as results of a `return … from`, as
section 5 says.
*Done when* `storage/resizable_assign_return_from_result` passes, and the interpreter
shows that the array and the value really were on the same stack. Also variants with two
defers in different functions, a push that the next one reads, a destination on another
stack, and recursive functions in between.

What the steps before leave to this one:

* An exit can leave a `return` whose result is built already. If a named local was given back
  to make room for that, it is gone, and another `return` can no longer give it.
* The value of an exit can be built on the stack of what it gives up. It has to go behind
  that, and be moved down.
* A defer runs after the results are built, and can change a local that is one of them.
* If the function that catches a `return … from` has today's C, that decides where the
  result goes, and also when its count is stored.

**8b. Arrays of a fixed size in calls.**
This was part of step 5, but it is about copies, and not about data stacks. After step 3,
an array of more than 256 bytes was copied up to three times for each call. A recursion with
such arrays got only a quarter as deep as with today's generator, or a hundredth if it only
read them.

The first plan was to say in HIR's signatures who owns the storage of a parameter or result.
But only four functions outside the IR's own tests have such arrays and come from the IR. So
this is done where the C is printed, and HIR and MIR stay as they are: a parameter that is
only read is read where the caller has it, what a call needs last is handed on itself, and a
result is written to where it is stored. The C has about as many copies as today's then.
That the interpreter knows nothing of it is an advantage for the tests.
*Done when* recursions with such arrays get as deep as today, and the tests count the copies.
Of eight that were measured, one that does next to nothing else gets a quarter less deep:
not for a copy, but since each value has a variable of its own. Step 10 changes that.

What is left out, until there are more functions that need it:

* *Storage in the signature.* Without it, the verifier cannot check who may write where, and
  every other backend has to find all of this again. It has to be there before a second one
  is written. It must also say that two parameters are two arrays, since `.==` can tell.
* Arrays of more than 4,096 bytes as parameters and results. One function outside the IR's
  tests has them. The other generator puts them on a data stack.
* A variable that is not needed any more is not handed on to a function that changes it, but
  copied. The other generator does without that copy.
* A slice through which nothing can be written also prevents that a variable is handed over
  without a copy. HIR does not say which slices are `const`.

**9. The other results in their place.**
The plan was to build what the branches of an `if` or a block give where it goes, without a
temporary, and to have summaries of what each function reads and changes, for named results
that the text of a function does not settle. How far that goes should depend on how many
functions are left out without it. That was measured with the compiler's tests, samples and
benchmarks, and it is none:

* Of 7,888 functions, 2,452 come from the IR. 5,399 have no HIR, because of a struct (2,677 of them),
  an enum (518), a float (505), an array of another kind (494), a global variable (396), an
  optional (167), a coroutine (115), an extern function (107), a parallel loop (91), or something
  that is rarer. If a function has several of these, only the first was counted.
* 37 have HIR, and still are not from the IR: 16 are `simd` functions, 14 are tied by a
  `return … from` to one without HIR, 4 have an array of more than 4,096 bytes, and 3 have to do
  with reusable arrays. None is left out because of a copy that the program does not ask for.
* 5 functions copy an array of their own into a result, and today's generator copies in each of
  them, too. None puts a result aside.

So **none of it is built**: not one more function would come from the IR. What is known, if
there is a program that needs it one day:

* *After a `guard`, the rest of a function is a branch of an `if`* in the syntax tree. In
  `guard c else { return []; }  var r = f(); r.push(1); r`, that branch gives `r`, which is
  copied. With `return r;` at the end it is not. HIR has no such branch any more, but a `copy`
  where the `return` has a `move`, so translate.h has to say that `r` is a named result. And
  [named.h](../../ir/named.h) leaves out what is declared in the block of a `return`, as `r` is
  here.
* *A call that only reads.* `return a, sum(a[..])` copies `a`, since the call could change it.
  For that, each function would need a summary: whether it changes an array that it did not make
  itself, also through a slice, a reference to an element, a captured variable, or another
  function that it calls. If stage 3 needs summaries of effects, they should do for this as well.
* *`xs.append(if c { f() } else { g() })`* builds an array of its own first, as `f` could change
  `xs`, and so could a `defer` in a branch. The same summary would do for `f`, but not for the
  `defer`. Functions with that come from today's generator.
* *A `return` in what gives a result, with a `break` in it that has a value.* That `break` can be
  what gives the result outside of the `return`, while the array of the `return` has been begun.
  So this too is built in an array of its own first, and comes from today's generator.
* *Arrays of a fixed size in the branches of an `if`* are copied once more than with today's
  generator if they are literals. How many functions that concerns was not counted: they come
  from the IR all the same.

**10. Measure and decide.**
The C is compared with that of today's generator from the same tree: speed with clang, gcc and
TinyCC, size, the time that the compiler takes, and how deep a recursion can get. Where TinyCC
showed a real loss, values are folded into expressions, by the rules of
[ir.md, Appendix B](ir.md#appendix-b-folding-temporaries-into-c). What came out is in
[section 10](#10-what-stage-2-cost-and-found).

## 7. How each step is tested

* **The compiler's test suite**, run with `goose-with-ir` twice: with no function from the
  IR, and with all that are covered. Both have to fail in the same tests, those about the
  optimizer and BCE, and with gcc 16 two that write floats, which today's `goose -O0` fails
  as well. A test that looks for something in the text of the C can fail with the IR alone.
  So far three do: "loop shapes keep_chain_value" and "shape_strip_div", and "bulk default
  loops".
* **A list of the functions that are covered**, as there is one of the programs. If one
  is no longer printed by the IR, that is a failure. For the others the reason is shown.
* **Calls in all directions**: from the old generator to the IR, back, and between
  functions of the IR. There are tests written for each point of section 4, and random
  programs in which chance decides where each function comes from. A line that each
  function prints when it first runs shows that the functions really ran.
* **Programs that are covered as a whole** also run in the interpreter: as HIR and after
  each lowering step. All of these and both C programs have to print the same, and fail at
  the same place.
* **Random programs**, in the same ways. The generator has to be extended: with arrays on
  both sides of 256 and 4,096 bytes, borrowed twice in one call, and with exits from
  regions.
* **Debug and release builds**, with TinyCC, gcc and clang, the C compiler at `-O0` and
  `-O2`, and once with the address and undefined-behavior sanitizers. Also `--split`, and
  recursive specializations that are merged.
* **Mistakes on purpose**: in the lowering, the printer and the verifier's rules. The tests
  have to notice them.

If the C of the two generators differs in what it does, the interpreter and the spec
decide which is right. The programs that today's generator is known to get wrong, `WRONG`
in [run.py](../../ir/test/run.py), are counted apart. A new one is written down and not
fixed here, as before.

What these tests cannot show: that a rule of section 4 is complete, or that the C is right
on a C compiler that nobody ran.

## 8. When to stop

* **The printer has to ask the tree what a program means**, not only for what decision 4
  and section 4 name. Then HIR lacks something, and that has to be fixed first.
* **An operation of MIR means different things** depending on which steps have run.
* **After step 4: the lowering needs rules for single constructs of the language.** HIR
  should have none of them left.
* **Upkeep.** Each merge from master notes which changes to the generator had to be made
  again in the IR. If that takes more work than the stage itself, it is time to stop and
  look at the plan again.

Steps 1 and 2 are the cheapest place to find out that the two generators do not fit
together. After step 4 is a natural point to look at the whole again.

## 9. What is left out

* Structs, globals, floats and all else that HIR does not have. Those three come in
  [stage 3](ir_stage3.md), and the rest in stage 4.
* Inlining, BCE and any other optimization on HIR. That is stage 3 and later, and so are
  positions within inlined calls, and checks that were removed.
* Tops kept in variables across a loop. So loops that push are slower than today's: with bytes by
  20 to 30% with clang and gcc, and with TinyCC by 10%, whatever they push
  ([section 10](#10-what-stage-2-cost-and-found)).
* `-g`: with debug information, all functions come from today's generator.
* A switch in `goose` itself. That is decided after stage 3.

## 10. What stage 2 cost and found

### The C

[measure.py](../../ir/test/measure.py) gives most of these numbers. The size of the programs in
`bench/` and the compiler's own time were measured apart. All compare C from the IR, in every
function that has it, with `GOOSE_IR=none`. So both are without the optimizer, and with all bounds
checks.

**Speed.** The time of the IR's C over the time of today's, so less than 1 is faster (Ryzen, best of
up to 5 runs each):

| [speed/](../../ir/test/speed) | clang `-O2` | gcc `-O2` | TinyCC | |
|---|---:|---:|---:|---|
| `by_value` | 1.04 | 1.00 | 1.05 | arrays of a fixed size as parameters |
| `calls` | 1.04 | 1.01 | 1.00 | small functions, called often |
| `divide` | 1.00 | 1.00 | 1.00 | division, by what a loop does not change |
| `leaving` | 1.73 | 1.28 | 1.02 | `return … from` with an array, past `defer` |
| `matrix` | 0.99 | 1.00 | 0.89 | arrays in arrays |
| `named` | 0.76 | 1.02 | 1.08 | named results |
| `printing` | 1.03 | 0.99 | 1.01 | `print` |
| `push_bytes` | 1.29 | 1.20 | 1.10 | bytes, pushed one by one |
| `push_ints` | 1.03 | 1.00 | 1.10 | numbers, pushed one by one |
| `sieve` | 1.00 | 1.03 | 1.04 | an array of `bool`, filled and read |
| `sort` | 0.98 | 0.99 | 1.00 | slices, read and written |
| `values` | 1.00 | 1.00 | 1.06 | values from `if`, `match` and blocks |

TinyCC's times include compiling. Before values stood where they are used, six of the twelve took 1.16
to 1.88 times as long with it, and `sieve` 1.21 with clang and 1.49 with gcc.

These programs do little else than what they measure. In `bench/`, 35 programs have functions from the
IR and run long enough. All of them take between 0.94 and 1.03 times as long with clang.

**Size.** The functions that differ, 4,199 in 711 programs, have 0.92 times as much C. Of the 82
programs in `bench/` with functions from the IR, the machine code is the same size to 0.1%, with clang
and gcc. The programs in `test/speed` and `test/mixed`, which are there to have unusual functions, have
1.21 times as much with clang and 1.07 with gcc.

**The compiler** spends 7% of its own time on the IR: half a millisecond of 7 for a program, on average,
most of it for HIR and MIR. That is without the C compiler.

**Recursions** get at least as deep as with today's C, in all of the eleven kinds that are measured,
and up to twice as deep.

### What was found

* **The two generators fit together**, function by function, with everything on the data stacks.
  What both have to keep to ([section 4](#4-what-both-generators-have-to-keep-to)) got longer, but
  it is asked of today's generator and not said twice. The one thing that could not be shared is
  where the arrays are that a `return … from` brings. So functions that are tied by one come from
  the same generator.
* **MIR had to say less than planned.** What an array does to its stack stays one operation
  (`push`, `append`, a `return` with its results), and c.h prints it. Written out into steps, it
  would have been harder to check, and nothing uses the steps yet. Native code will need them.
* **None of the reasons to stop came up.** What a program means, c.h takes from MIR alone, and MIR
  means the same before and after each step. c.h asks the tree for what decision 4 and section 4
  name, and for one thing more: whether a function has a `chunk`. Today's generator overlooks that
  such a function can write to its array parameter. That goes when the mistake goes.
* **Five mistakes of today's generator**, on top of those from stage 1. The worst: a `defer` that
  changes an array while a `return … from` brings another one on the same stack gives wrong
  elements, and a function that writes to its array parameter through `chunk` changes the caller's
  variable. In the programs that show them, the C from the IR does what the spec says.
* **The interpreter was worth its price.** Most mistakes in the lowering and in c.h showed
  as a difference to it before the step was finished, in a random program or in one that a
  reviewer wrote for that. With two generators alone, nobody could have said which one is right.

### What it cost

* About 4,700 lines: 1,500 to print C, 1,000 to make MIR, 1,700 that the verifier, the interpreter
  and the translator grew by, and the rest for `goose-with-ir` and `goose-ir`. On top of that, 7,000
  lines of tests and their programs.
* `src/` is unchanged. Four places in three of its files are patched in the build.
* **What upkeep costs** showed first after stage 2, when the branch was put on top of 43 new commits
  of master. 10 of them had changed 12 of the files `codegen*.h`. Nothing was in conflict, all of it
  built, and the tests in `ir/test` passed. Two places had to follow by hand, in `with_goose.cpp` and
  `with_ir.cmake`, both only for the report of `goose check --claims`, which was new. No test had
  noticed that, so `mixed.py` now looks at that report. Readings 12 and 35 changed, too.

### What to do next

This is what was recommended at the end of stage 2. [The plan of stage 3](ir_stage3.md) has
taken its place.

Of the 7,888 functions that step 9 counted, this many need nothing that HIR lacks, if one thing
after the other is added, always the one that brings the most functions. This goes by all that a
function mentions, not only by what is in the way first. A program counts if that is so of all
its functions:

| With | Functions | In `samples/` and `bench/goose` | Whole programs |
|---|---:|---:|---:|
| what there is | 2,489 | 150 of 739 | 126 of 1,131 |
| structs of a fixed size | 3,351 | 209 | 183 |
| floats | 3,919 | 287 | 213 |
| globals that are no constants | 4,433 | 401 | 286 |
| the other builtins, `str` and `format` among them | 4,817 | 443 | 351 |
| enums of a fixed size | 5,195 | | 396 |
| other structs | 5,576 | | 479 |
| `T[]` | 5,984 | | 554 |
| `T[..k]`, optionals and relative references | 7,022 | | 796 |

By itself, a struct of a fixed size is in 2,887 of them, a global in 1,218 and a float in 1,083.

Recommended, in this order:

1. **Structs of a fixed size.** More functions need them than anything else, and they are
   the first real test of places with fields, of roots in a field, and of what
   [the analysis of references](../../ir/README.md#where-references-lead) is good for. Floats are
   little work, since no analysis and no rule about storage has to know them, and bring the most
   after structs. So they can go with them.
2. **Look at it again**, with the programs in `bench/goose` in which time is spent. The table only
   counts functions. If those that take the time still lack something, that comes next. By the table,
   it would be globals.
3. **Inlining functions that are called once**, stage 3 as planned. By hand it brought nothing with
   clang and gcc, which do it themselves, and 1.5 to 2.5 times the speed with TinyCC, in programs
   that spend their time in such calls. It is the first pass that changes HIR, and so the first
   test of whether that is safe. That is reason enough to do it before HIR covers everything.

So stage 3 and the first part of stage 4 change places. That inlining is worth less with clang does
not speak against the IR: C compilers inline well, and native code will not have one to do it.

Not recommended: more speed in the C for single cases, unless a real program shows a loss, and
moving BCE now. Nothing here has measured which checks cost time, and in which functions.

**What is slower and stays so:**

* *Loops that push bytes, if they do more than fill an array with one value.* Today's generator
  keeps the top of the stack in a variable during the loop, and the IR stores it each time. 120 of
  3,657 functions that were looked at push or write a byte in a loop. With numbers it makes next to
  no difference with clang and gcc. A pass in MIR could do it.
* *`return … from` with an array, past a `defer`.* The array is set aside. That is about a nanosecond
  for each call in `speed/leaving.goose`, with a few elements, and more with a long array
  ([section 5](#an-exit-whose-value-lies-behind-what-it-gives-up)). Today's C does not do it, and is
  wrong if the `defer` pushes to the same stack.
