# An intermediate representation: HIR and MIR

> **Newer:** [One IR, from the tree to C and later to machine code](low_level_ir.md), of
> 2026-12-26. It replaces the two levels ([section 3](#3-two-levels)), where the IR starts
> ([4.1](#41-where-it-starts)) and the order of work ([section 10](#10-order-of-work)). The
> rest here still holds for what it keeps.

<details>
<summary>Table of contents</summary>

- [0. Summary](#0-summary)
- [1. The goal](#1-the-goal)
- [2. The problem](#2-the-problem)
- [3. Two levels](#3-two-levels)
- [4. HIR](#4-hir)
  - [4.1 Where it starts](#41-where-it-starts)
  - [4.2 Control flow and values](#42-control-flow-and-values)
  - [4.3 Places, and when they are read](#43-places-and-when-they-are-read)
  - [4.4 Destinations](#44-destinations)
  - [4.5 Growth is three things](#45-growth-is-three-things)
  - [4.6 Roots](#46-roots)
  - [4.7 Effects](#47-effects)
  - [4.8 Exact operations, stable identities](#48-exact-operations-stable-identities)
  - [4.9 Storage and references](#49-storage-and-references)
  - [4.10 Around the functions](#410-around-the-functions)
- [5. MIR](#5-mir)
  - [5.1 What it spells out](#51-what-it-spells-out)
  - [5.2 Coroutines](#52-coroutines)
  - [5.3 Printing C](#53-printing-c)
- [6. A worked example](#6-a-worked-example)
- [7. The verifiers](#7-the-verifiers)
- [8. Who checks the program](#8-who-checks-the-program)
  - [8.1 For now: the type checker](#81-for-now-the-type-checker)
  - [8.2 Ideally: lifetimes after type checking](#82-ideally-lifetimes-after-type-checking)
  - [8.3 When to look at it again](#83-when-to-look-at-it-again)
- [9. The first users](#9-the-first-users)
- [10. Order of work](#10-order-of-work)
  - [10.1 Where the code lives](#101-where-the-code-lives)
  - [10.2 What stage 1 leaves open](#102-what-stage-1-leaves-open)
- [11. How to tell whether it works](#11-how-to-tell-whether-it-works)
- [12. Costs and risks](#12-costs-and-risks)
- [13. Alternatives](#13-alternatives)
- [14. What other compilers do](#14-what-other-compilers-do)
- [15. Open questions](#15-open-questions)
- [Appendix A: draft operations](#appendix-a-draft-operations)
- [Appendix B: folding temporaries into C](#appendix-b-folding-temporaries-into-c)

</details>

This is a proposal, written in December 2026. Its first two stages are built, in
[ir/](../../ir), and [the third is planned](ir_stage3.md). [The HIR reference](../../ir/README.md) says what HIR consists of
now, and what each operation means, and [what there is of MIR](../../ir/README.md#mir) so
far. The MIR syntax here is still a placeholder.

## 0. Summary

Goose goes from a checked syntax tree straight to C. This note proposes two
levels in between:

* **HIR** holds a program in Goose's own operations: push to this array, build
  into this destination, run this at scope exit. It is built right after type
  checking, before the optimizer.
* **MIR** holds the same program with every memory decision spelled out: which
  data stack, when its top moves, what each exit releases. C is printed from
  MIR.

The two are the ends of a chain of small lowering steps, each of which can be
checked and run by itself.

The purpose is a foundation for several future uses, not any one of them. The
generated C should not get noticeably slower, but making it faster is not the
aim until the IR has the whole language ([stage 5](#10-order-of-work)). In the long run Goose should be able to produce optimized machine code
without a C compiler. That is distant, and no step here is justified by it.

Work started with a narrow set of features: HIR with a text form, a verifier
and an interpreter, a small trial of whether an analysis is easier on HIR than
on the tree, and C through MIR, one function at a time beside today's generator.
That much is built. Next, C for whole programs comes from the IR alone, and
globals, structs and all kinds of destinations are added. Then the first real
optimization is done on HIR. Everything else waits until those show that the
foundation holds.

## 1. The goal

The IR should give several parts of the compiler one shared account of what a
Goose program does, so that each new part does not have to work it out again
from the syntax tree.

Uses it should leave room for, none of them privileged:

* analyses that need evaluation order, storage and effects to be explicit;
* optimization, and bounds-check elimination (BCE);
* an interpreter, and other tools for testing the compiler;
* simpler C generation;
* other targets, such as WebAssembly ([wasm.md](wasm.md)).

Each design choice below is judged by which of these it keeps open and which
it makes expensive.

**The destination, far off, is optimized machine code without relying on a C
compiler.** C is the target until then. So each stage has to be worth doing for
what it gives by itself. All that machine code asks of this design is that
nothing stands in its way: how functions are called and data is laid out can be
described without the C that is printed, and a transformation keeps the
identity of what it moves. Today's uses want both as well.

Not goals for the stages planned here:

* **Faster programs.** Speed is a limit to stay within, until
  [stage 5](#10-order-of-work).
* **Moving the lifetime checks.** They stay in the type checker for now.
  Ideally they would come after it, and
  [section 8](#8-who-checks-the-program) says when to look at that again.
* **A third level.** Machine code would want one, with registers and basic
  blocks. Nothing here should depend on it or rule it out.

## 2. The problem

The compiler already knows a great deal about how a program uses memory. The
checker models operand order and values still in use, BCE models when a
receiver is read, and codegen decides stacks, cached tops and releases. What
is missing is one form in which the results can be seen, checked and shared.

* **Many decisions exist only while C is printed.** Stack assignment, top
  caching and what each exit restores are state inside `CodeGen`. Coroutines
  showed the cost: caches that must not survive a `yield` had to be found and
  turned off one at a time, and "each was found by a wrong program, not by a
  rule" ([coroutines.md, 10.3](coroutines.md#103-where-the-build-differs)).
* **Some passes work on C text.** `ExpandTopMarkers` reads labels and `goto`s
  back out of the generated C to place loads and stores of stack tops.
  `HoistAggregateDecls` moves declarations as text. `MergeSpecs` compares
  functions by their C. These are correct today: the analysis inventory
  looked at the first and left it, as "isolated and correct"
  ([analysis_inventory.md](analysis_inventory.md), Status, item 7).
* **Analyses rebuild what they need.** BCE makes its own versions of variables
  and its own joins (`Phi`, `Meet`). The lane lowering for `simd for`
  reconstructs conditional assignments. The optimizer uses a syntactic test
  (`OptViewed`) to tell a temporary copy from the storage it was copied from.

Each of these works today. The cost falls on the next feature or tool, which
has to learn the same rules again.

## 3. Two levels

```
parse, resolve, type check
        |
       HIR   Goose operations     interpreter, analyses, optimizer, BCE
        |
       MIR   memory decisions     stack rules, top caching, lanes
        |
        C    (later perhaps others)
```

| | HIR | MIR |
|---|---|---|
| A push | `push %out.*, %x` | store at the top, move the top, add one to the count |
| Data stacks | named by what owns them | numbered |
| `defer` | attached to its scope | written out at every exit |
| An exit during construction | implied by the region it leaves | explicit resets |
| `simd for` | one operation | lane and mask operations, and a scalar tail |
| Fields and elements | typed paths | typed paths |

Why not one level: a push that is one operation is easy to reason about and
hard to check for stack use. A push that is three memory operations is the
reverse. Both views are wanted, by different users.

**The two are ends of one chain.** They share one set of operations and one set
of data structures, and the way from HIR to MIR is a series of small steps.
Each removes one kind of operation:

1. write `defer` bodies out at every exit;
2. turn building into stack operations, and exits during construction into
   resets;
3. outline `par for` bodies, and turn `simd for` into lanes;
4. number the stacks;
5. optionally, cache stack tops and hoist views.

The order is a first guess. HIR is the contract before the first step, and MIR
is the contract after the last required one. The first two steps both depend on
what an exit does and when: which value is complete, what is dropped, which
defers run. They must share one description of it, or a defer could end up on
the wrong side of a dropped value.

* **Each step can be checked by itself.** The verifier and the interpreter
  run before and after it, so a mistake points at one step. A single large
  translation could only be checked at its end.
* **Other mixes are possible.** BCE would like `defer` bodies written out and
  pushes still whole. Today it applies a deferred body's effects once where it
  is written and again where its block ends.

The danger is an IR whose meaning depends on which steps have run. So an
operation means the same thing wherever it is legal, each step states which
operations it accepts and which it removes, and no field is reinterpreted
along the way.

## 4. HIR

### 4.1 Where it starts

HIR is built **after type checking and before `Optimizer`**, for the
specializations a program reaches and for global initializers.

Starting later, after the optimizer and BCE, would be easier for C generation
but would close off much of the goal. By then constants are folded and dead
branches removed, even at `-O0`, and at higher levels calls are inlined as
well. An interpreter could not find optimizer mistakes, and neither the
optimizer nor BCE could ever work on HIR.

Three consequences:

* **The checker may have to hand over more, though not at first.** What it
  knows about variables and parameters is kept on the tree (`VarDef::ref`,
  `FnSpec::roots`). What it knows about intermediate expressions is not:
  `TypeCheck::nodevals` is private to the checker and is gone when
  `TypeCheckProgram` returns. Codegen manages without it, and so can the first
  HIR. When a pass needs roots on temporaries, they can be worked out on HIR, as
  [the analysis trial](#10-order-of-work) has done. Failing that, keeping
  `nodevals` may be most of the work, once it is known that entries from earlier
  checking rounds are always replaced.
* **It should be possible to build one function at a time, on request**, and
  the result should not point into the tree. The language server and any
  compile-time evaluation would want a single function, and cached or parallel
  compilation would need HIR that stands alone.
* **The C path starts here, too.** The optimizer and BCE rewrite the tree in place
  and add marks to it. The translation could accept such a tree, if it handled
  `InlineBlock` and the marks. But today's generator turned out to do without
  both passes ([stage 2, section 2](ir_stage2.md#2-what-was-measured-first)), so
  a program can have C from both, made from the checked tree.

### 4.2 Control flow and values

Control flow stays **structured**: scopes, `if`, `switch`, loops, labelled
`break` and `continue`. Goose's own rules are structured (stacks nest with
scopes, `defer` belongs to a block, lanes merge where an `if` ends), C
compilers do best with ordinary loops, and WebAssembly requires structure.

Many analyses still want a graph of blocks and jumps. That graph is **derived
from the structure when needed, and never stored as a second form**. It is
shared code, so that `return … from`, early exits and coroutine resumes are
handled in one place rather than in each analysis.

What an operation works on is of two kinds:

* **Values** (`%x`), each given once.
* **Storage** (`@x`), read and written by `load` and `store`: every local,
  whatever its type. A reference to one, or a nested function that captures it,
  can lead another function to it. For a captured one, the `call` lists what it
  hands over.

Constructs can produce values, as they do in the language:

```
%v = if %cond -> i64 {
    produce %a
} else {
    return 0:i64      // leaves the function, so it produces nothing
}
```

Loops do not carry values from one iteration to the next, so this is not full
SSA. An analysis that wants numbered versions of mutable locals computes them
through a shared helper. If BCE or the optimizer later needs real SSA, HIR can
gain loop-carried values, and one pass can remove them before MIR. C
generation would not notice.

### 4.3 Places, and when they are read

A **place** is a typed path to storage: a local, a field, an element, or what
a reference points at. Places stay typed paths at both levels rather than
becoming byte offsets. That serves aliasing, diagnostics and choice of layout,
and C compilers also keep typed member accesses apart better than raw pointers
([implementation §3.15](../implementation.md#315-evaluation-and-observable-storage)).

HIR must distinguish **a path still to be evaluated** from **a location
already chosen**, because Goose fixes the order in which these happen:

<!-- fragment -->
```goose
var r .= a;
fn change() -> i64 { r .= b; return 9; }
r.push(change());      // pushes to a: r was read before change() ran
```

```
%recv = load @r
%e = call change() with @r, @b
push %recv.*, %e
```

The order is visible in the IR, so nothing downstream has to know the rule.
Today codegen implements it and BCE models it separately.

This holds for every operation but one, because **finding a place reads nothing
that can change while the place is there**. A place may go through a reference
only as its first step, from a value. To find a field behind one of variable
size, the length of that one has to be read, but it was settled when it was
built.

**An index carries the length it was checked against**, as a claim beside the
check, which is an operation of its own:

```
%n = len @a
%i = call next()
check.bounds %i, %n
%v = load @a[%i < %n]
```

Goose takes the length before the index runs, so `a[{ a.push(9); 1 }]` must
abort for an array of one element, although that element exists by the time it
is read. If a pass removes the check wrongly, the claim still fails in the
interpreter. The claim does not catch everything: in `a[i] = if c { return; }
else { 7 }`, the check comes before the return and the store after it. While
such a pass is tested, it must leave an assertion where the check was.

The exception takes a path on purpose. A `for` over an array reads the path
and the length again at every iteration: pushes in the body extend the loop,
and rebinding a reference on the path continues it in the other array at the
next index. So HIR's `for` takes a path, or a slice, whose length is its own. A
counted loop is a different operation, which a lowering step may choose when
nothing in the body can change the path or the length.

An index on such a path would have to be checked again whenever a reference
before it changes. That check would be hidden inside the `for`, so HIR has such
a path only into arrays of a fixed size: the few loops that need another are
written with a plain `loop`, where the check can be seen and removed.

### 4.4 Destinations

Variable-size and resizable data is never a temporary. It is built front to
back into a **destination**. So are fixed-size aggregates that contain relative
references, whose links depend on where they lie. This is the guarantee of
[spec §4.3](../goose_spec.md#43-the-in-place-construction-guarantee) expressed
as a region:

```
build init @x as $d {
    write $d, %a
    call f() into $d           // the callee builds straight into it
}
```

The region says what kind of destination it is:

* the contents of a new local;
* a run of elements added to an array;
* the new contents of an existing array, for a whole assignment;
* a result of the function or, for a `return … from`, of the target;
* a part of another destination that is open: its next elements, one element, or
  a field. This is not built yet.

[The plan of stage 3](ir_stage3.md#5-destinations) has the rules that hold for
all of them.

It also covers what a type's layout needs, such as reserving a length prefix
and filling it in at the end, which may move the bytes already written.

The hard part is an exit in the middle. One rule covers it: **what a region has
built is its own until its end is reached. An exit that leaves the region drops
that, and does nothing else.** An earlier version of this design had operations
to open and close a destination, and a verifier to match them up. With a region,
the two cannot come apart.

In `return [1, if c { return [7, 8, 9]; } else { 2 }]`, the inner `return` builds
its own result, inside the region of the outer one. Leaving that region drops
only what the outer one had, so the inner result stands.

**A `return` owns the results built for it.** It is a region as well, and
leaving it by another exit drops its results even if they were finished:

```goose
fn f(c: bool) -> i64[>..], i64 { return [1], if c { return [7, 8], 9; } else { 2 }; }
```

The outer `[1]` is finished when the inner `return` runs, and must not survive
it. Nor may a result that a `return … from` has finished survive if that
return is then given up by a plain one, further in.

For a whole assignment, the array is emptied when the region is entered. So
after an exit it is empty, *before* any `defer` outside the region runs:

```goose
fn show(xs: i64[>..]&) { print(xs.len, " ", xs); }
fn make(stop: bool) {
    var xs: i64[>..] = [10, 20, 30];
    let alias .= xs;
    defer show(alias);
    xs = [1, if stop { return; } else { 2 }];
}
fn main() { make(true); }
```
```
0 []
```

For arrays that grow, that rule has no exceptions in HIR. The spec states it
without any ([§4.4](../goose_spec.md#44-assignability)). Everything else keeps its
old value until the new one is complete
([reading 16](../../ir/readings.md#16-the-old-value-stays-until-the-new-one-is-complete)).

Below HIR there is a complication. The value being returned may have been
built on the array's own stack, behind the abandoned contents, and resetting
the array would destroy it. `EmitAbandons` compares stacks at run time and
leaves such an array alone. That is a question of which storage shares a
stack, so it belongs to MIR, and the lowering must make sure nothing can see
the difference.

Today something can. Add `defer print(xs.len, " ", xs);` to `fill` in the test
`storage/resizable_assign_return_from_result`, and the deferred line prints
`4 [1, 2, 3, 9]` at `-O0` and `4 [9, 9, 3, 9]` at `-O2`. The spec's rule gives
`0 []`. The checker rejects such a read in the function that owns the array,
but not through a reference in one it calls.

### 4.5 Growth is three things

One "grow" operation would mix three facts that matter to different users:

1. **The array got longer.** Its length changed, and a loop testing the length
   sees it.
2. **The stack needs room.** Natively, reserved address space and guard gaps
   cover this. WebAssembly needs a check before every growth, whichever memory
   scheme it uses.
3. **An address may have moved.** Never true natively, where a stack's base is
   fixed. True on a target whose stacks relocate.

HIR has the first. The second and third are properties a target gives to MIR.
A Goose *reference* stays valid across growth on every target; only a decoded
machine address may not. MIR therefore shows each decoded address as a value of
its own, so that a target whose stacks move can say when one goes stale.

Pushes are not the only source of growth. In-place construction, rendering
text, length prefixes and some runtime helpers also move a stack's top
([wasm.md, section 2](wasm.md#2-what-every-option-needs-growth-checks)), and
all of them must be visible as growth.

### 4.6 Roots

Every reference and place keeps what the checker inferred about where it can
point. The IR gives each piece of storage a stable identity, and roots refer
to those identities.

* A root is more than an owner. `RootAlt` separates the owner itself from a mere
  bound on its lifetime (`exact`). HIR has [both](../../ir/README.md#roots), for
  variables, parameters and results. That is what BCE, codegen and the inliner
  read today.
* The checker knows more than that. `RootAlt` and `Prov` record what was read out
  of a container, a component or a byte view, and `FnSpec` has which array a
  slice behind a parameter shows (`views`), what a captured variable leads to in
  one specialization (`envreads`), and whether a result holds just what an
  argument held (`heldparam`). That comes with the first pass or feature that
  needs it. Until then, HIR says less, and never something else.
* Each transformation says what it does to roots. Inlining replaces a
  parameter's class with the argument's roots. Today that class is kept. For
  a reference or slice that is never set to something else, BCE can often find
  the argument's storage by way of what it was initialized with. Where it
  cannot, it has to assume that such storage may be anything reachable.
* Storage the compiler introduces has no root from the checker, and says so.
* Merging identical functions happens last. The merged function records which
  specializations it stands for.

A pass may always weaken a root to "unknown", and must when it cannot say
what the root becomes. [The analysis trial](#10-order-of-work) has shown that where
references lead can be worked out again from HIR alone, as far as HIR goes. The
interpreter can compare each claimed root with the storage a reference really
reaches, under the spec's rules for that kind of storage
([section 9](#9-the-first-users)).

Different roots do not by themselves prove that two references are to different
arrays. `RefTopsOk` also needs `RootArg::exact` and `RootArg::concrete`, which
are settled over all call sites, so those travel with the roots, as `exact` and
`distinct`.

The interpreter's comparison is worth having: there are four programs that fail
it because the checker's own roots are wrong, and two of them are compiled
wrongly for that reason (`WRONG` in [run.py](../../ir/test/run.py)).

### 4.7 Effects

Each operation states what it does, derived from its definition rather than
written by hand for each use:

* reads and writes of elements, of a length, and of a reference itself;
* storage grown, shrunk or released;
* whether it can abort, leave the function, or suspend;
* output, foreign calls and synchronization.

A shrink followed by a push back to the old length is still a shrink. The
final length alone would hide it.

Calls the source does not show are operations too. `print` may run a user's
`format` overload, and a dispatch may run any of its arms.

A call takes its callee's summary, and an unknown callee is assumed to do
anything. Summaries are recomputed after a transformation, never carried over.
[analysis_inventory.md](analysis_inventory.md) (Status, item 4) records why
the checker's summaries cannot stand in for later ones: they describe the
program before inlining. The vocabulary and the code can be shared. The
results cannot.

### 4.8 Exact operations, stable identities

Two things are cheap now and expensive to add later.

**Operations defined exactly.** Integer width, overflow, the sign of a
remainder, conversions and which aborts can happen belong to the operation,
following [spec §6.2](../goose_spec.md#62-integer-semantics). An interpreter
must not get them from the arithmetic of the machine it runs on. The build
mode is part of this: signed overflow aborts in a debug build and wraps in a
release build.

**Identities.** Operations, scopes and storage have identities that survive
rewriting, along with their source position and the chain of calls they were
inlined through. A line number is not enough: `checkfree` already has to tell
an argument written by the caller from the inlined body it is passed to.

### 4.9 Storage and references

An interpreter raises questions a C printer can leave alone: what a reference
is, and what it means for storage to be gone. The answers are part of the
contract, not of one tool.

* **Storage has the language's own layout**, and an identity. Programs can see
  the bytes, through `to_bytes`, byte views and coroutine frames. The
  interpreter keeps whole values, and knows for each the byte where it lies.
* **A new local gets a new identity each time its declaration runs**, in every
  iteration and every recursive call. A value may be used after the scope it
  comes from; storage ends with its scope. So a reference can outlive what it
  refers to in HIR, and finding that is the interpreter's job.
* **A reference is an identity and a position in it.** The identity exists
  only for checking. It is not in the bytes.
* **Each kind of storage has a stated end**: a local's scope, a statement's
  temporary, a shrink, a reused slot. The contract also says when a growing
  array's new length becomes visible.

### 4.10 Around the functions

A program is more than its functions. The IR needs a place for globals and the
order they are initialized in, constant data, thread programs, exported
functions, the element-run variants of a function, and the stack bounds
computed over the whole program.

## 5. MIR

### 5.1 What it spells out

* **A function's own stacks are numbered**, after inlining, as `AllocStk` does
  today. Stacks that belong to others arrive as operands: a result's
  destination, the stack behind a reference parameter, the channel of a
  `return … from`. Whether two of those are the same can be a run-time
  question.
* **Every exit is written out.** The returned value is completed first, behind
  any partial contents of its destination. That is not yet its delivery. From
  the innermost scope outward, any abandoned assignment is reset, and that
  scope's defers run and its stacks are released in the reverse of the order
  they were set up. At the very end, in the function where the exit ends, the
  value is moved down over the abandoned contents.
* **Results are placed.** HIR says that a returned local is copied into the
  result. This level decides where the spec's guarantee applies
  ([§7.3](../goose_spec.md#73-return-values-and-result-placement)), and the
  local is built in the result's place to begin with.
* **`return … from`** becomes the check after each call it can pass through.
* **`par for` bodies** become functions of their own, and **`simd for`**
  becomes lane and mask operations.

**Speed-only choices are separate passes over MIR.** Keeping a stack's top in
a local across a loop, hoisting views and restating loops all fall here. The
program must be correct without them, and any of them can be switched off to
find a bug.

### 5.2 Coroutines

Suspension stays a single operation until the last step before printing.
Turning it early into a return and a label would put a second entry into the
middle of a loop, and a later pass that moved work ahead of the loop would have
that work skipped on resume. The step that splits it is a pass of its own, not
part of the C printer. A target that cannot jump into a loop, such as
WebAssembly, needs a different one.

The rule is that **nothing lives across a `suspend` except the locals the frame
keeps**, which the `yield` stores and the resume loads back. The verifier
enforces it for values the compiler introduced as well: tops, views, cursors
and addresses. That covers in one rule the cases that were found one by one.

Which locals the frame keeps is fixed before any optimization, because a
program can see it: frames are copied and compared, and `to_bytes` writes them
([spec §7.16](../goose_spec.md#716-coro-fn-coroutines-experimental)).

### 5.3 Printing C

Workarounds for particular C compilers live in the printer. No IR operation
exists because of one.

The printer has one real job beyond spelling: turning single-use temporaries
back into expressions. An IR names every intermediate result, and TinyCC gives
each C local a stack slot, so a careless printer would slow the in-process
backend by a quarter on an array-heavy loop. A careful one can be faster than
today. [Appendix B](#appendix-b-folding-temporaries-into-c) has the
measurement and the rules for when folding is safe.

## 6. A worked example

```goose
// The numbers up to the first one over `limit`, then a -1.
fn fill(out: i64[>..]&, xs: i64[:], limit: i64) -> i64 {
    defer out.push(-1);
    for x in xs {
        if x > limit { return x; }
        out.push(x);
    }
    0
}
fn main() {
    var out: i64[>..] = [];
    print(fill(out, [1, 2, 9, 3], 5), " ", out);
}
```
```
9 [1, 2, -1]
```

**HIR.** One operation per thing the source does:

```
fn fill(%out: i64[>..]&, %xs: i64[:], %limit: i64) -> i64 {
    defer {
        push %out.*, -1:i64
    }
    for %x in %xs {              // no bounds check: the loop supplies the index
        %over = gt %x, %limit
        if %over {
            return %x
        }
        push %out.*, %x
    }
    return 0:i64
}
```

**MIR.** The defer appears at both exits, and each push is three steps. (As built so
far, a `push` stays whole in MIR, and these are what it is said to do.) The loop is a
counted one, since nothing in the body can change `xs`:

```
fn fill(%out: ref i64[>..], %xs: slice i64, %limit: i64) -> i64
{
  for %i = 0 .. %xs.len {
    %x    = load %xs[%i]
    %over = gt.i64 %x, %limit
    if %over {
      store top(%out), -1            ; the defer, at this exit
      move_top %out, 8
      add_len  %out, 1
      return %x
    }
    store top(%out), %x
    move_top %out, 8
    add_len  %out, 1
  }
  store top(%out), -1                ; and at this one
  move_top %out, 8
  add_len  %out, 1
  return 0
}
```

**With top caching**, a separate MIR pass, the top and the length are read into
locals before the loop and written back before each `return`. That is the
shape of today's C for this function (casts and inner braces removed):

```c
uint8_t *t7 = out_g.stk->top;
int64_t t8 = out_g.hdr->len;
for (int64_t t0 = 0; t0 < xs_g.len; t0++) {
    x_g = xs_g.data[t0];
    if (x_g > limit_g) {
        t3 = x_g;
        t4 = -1;
        *(gs_i64 *)t7 = t4;
        t7 += 8;
        t8++;
        out_g.stk->top = t7;
        out_g.hdr->len = t8;
        return t3;
    }
    *(gs_i64 *)t7 = x_g;
    t7 += 8;
    t8++;
}
```

Today that placement is worked out by scanning this text for labels and
`goto`s.

## 7. The verifiers

A verifier runs after every pass and every lowering step in debug builds of
the compiler, and on request otherwise. What it finds is a mistake in the
compiler, the type checker included. Telling users what is wrong with their
programs is not its task ([section 8](#8-who-checks-the-program)).

At every point in the chain:

* every operand is defined on every path that reaches its use;
* types agree, and only the operations legal at that point appear;
* only the locals the frame keeps are live across a `suspend`.

HIR:

* what is being built is written only inside its region, and every result of a
  `return` has been built exactly once when the return completes;
* an array neither grows nor shrinks while elements are being built behind it,
  where that can be told without running the program;
* every block that must give a value, or end the function, does.

MIR:

* every exit leaves each stack as the enclosing scope expects it;
* two arrays that are live and can grow are never on the same numbered stack;
* no function in a recursive cycle holds a data stack of its own across a call
  back into the cycle ([spec §7.8](../goose_spec.md#78-recursion)). Stacks owned
  outside the cycle may be held;
* at every call, the stacks handed to the callee as free are above every stack
  in use, those of unfinished destinations included
  ([spec §10.3](../goose_spec.md#103-stack-assignment-deterministic-recipe));
* cached tops are written back before anything that could read them.

These are the rules of [spec §1.3](../goose_spec.md#13-the-stack-invariant)
and section 7 of the spec, checked on the compiler's own output. Each verifier
needs tests with deliberately wrong IR, or it will quietly check nothing.

One limit: two reference parameters may name the same array. A rule about "the
array that is growing" can be strict for local arrays and globals, and must
use roots, and be conservative, for parameters.

## 8. Who checks the program

### 8.1 For now: the type checker

Typing, overload choice, specialization, roots, the outlives and shrink rules,
and linear values all stay in the type checker.

* Specializations are created during checking, and roots are part of what
  tells them apart.
* Callers read their callees' effects while checking.
* Linear values affect typing, not just flow: used anywhere else, a linear
  value is borrowed as its plain type.
* Recursive functions are checked in rounds until they settle, and
  [analysis_inventory.md](analysis_inventory.md) records a redesign of the
  specialization key that was measured and not pursued.

The gain for analysis is elsewhere: in BCE and other passes that already run
after checking, in the verifiers, and in testing the checker itself.

`goose check` and the language server do not need C. They already run the
optimizer and BCE to judge `checkfree` functions, so once BCE works on HIR they
will build HIR on demand for programs that use them. For a program with outlined
loops, `goose check` also has codegen plan the stacks today. The IR needs neither
stacks nor MIR for that, since the spec goes by types
([question 6](#15-open-questions)). Only its reports need more: `--claims` makes
all of the C, to see which checks it has.

### 8.2 Ideally: lifetimes after type checking

Leaving aside what it takes to get there from today's code, lifetime analysis
belongs on HIR: after type checking, and before any optimization.

The test is whether the meaning of an expression depends on the answer. The type
checker has to know that `r` is an `i64&`. It does not have to know whether what
`r` refers to is still there. That depends on what runs before what. HIR spells
this out, early exits and `defer` included, while a check on the tree has to work
it out for each construct. And others need to know where a reference leads as
well. Today the checker, BCE and codegen each find out in their own way
([analysis_inventory.md, 5, item 4](analysis_inventory.md#4-one-storage-and-effect-model-for-checker-bce-and-codegen-medium-effort)).

Each layer would then answer one question:

| Layer | Question | What it settles |
|---|---|---|
| Type checker | What does this mean? | names, types, overloads, conversions, constants; what an optional is narrowed to; whether a linear value is moved or borrowed; which function a `return … from` leaves |
| Analysis on HIR | Can a run of it break a rule? | use before assignment; references that outlive their storage; an array that shrinks while in use, or changes while a value is built in it; whether a linear value is used up once on every path; what a recursive cycle may hold |
| Passes on HIR | What can be left out? | bounds checks, calls, branches |
| MIR | Where is everything? | stacks, layout, hidden arguments, and that of coroutine frames, whose contents are fixed before any optimization |
| C printer | How is it written? | spelling, folding temporaries into expressions, ways around C compilers |

Errors in the user's program would come from the first two, with one exception
that the language has: `checkfree` is judged after BCE, in inlined copies as well
([spec §7.14](../goose_spec.md#714-checkfree-fn-no-bounds-check-left)).

What it would take:

* **HIR for the whole language**, since `goose check` and the language server
  would build it for every program.
* **The same verdict at every optimization level**, so the analysis runs before
  the first pass.
* **Names and positions of the source** in HIR, for the messages.
* **A rule for "still used".** Today it goes by names: any later mention counts,
  even of another variable of the same name
  ([spec §5.1](../goose_spec.md#51-grow-only-)). To keep that, the translation has
  to record where the source mentions a variable, and where its statements and
  scopes end. To go by whether this variable can be read again would suit HIR
  better and accept more programs, but it changes the language, which is a
  decision of its own ([question 10](#15-open-questions)).

Whether functions need fewer bodies is a separate matter. The checker makes one
for everything that changes what the body means: types, function values, literal
arguments and more. It also makes some that differ only in facts about roots.
Those facts could become conditions that each caller checks. The inventory
(Status, item 5) measured that, and turned it down for saving about 2% of the
bodies.

### 8.3 When to look at it again

At the decision point in [section 10](#10-order-of-work), if the experiments
before it show a payoff:

* the analysis on HIR finds where references lead without the checker's roots,
  and precisely enough for the passes that would use it;
* it still does so on the hard examples with a struct and a global;
* it needs less code and fewer exceptions than what it would replace in the
  checker, with the translation and the messages counted in;
* something besides the checks uses its results.

Moving the checks is then a decision of its own, because it changes the type
checker. Without such a payoff they stay where they are. Nothing else in this
design depends on it.

## 9. The first users

Three users, chosen because they want different things. The analysis trial
([section 10](#10-order-of-work)) adds a fourth, which may be dropped again.

**An interpreter.** It runs programs without C, so it checks the translation
independently of code generation. It runs HIR first, and then the program
after each lowering step, so a wrong stack, a missed reset or a stale cached
top shows up as a difference between one step and the next. It also knows the
identity of every piece of storage, and so can report a reference used after
its storage is gone. The sanitizer test runs cannot: a released part of a data
stack stays mapped, and the runtime does not mark it for AddressSanitizer.

It compares where a reference points with its roots, but not all of them name one
place. An inexact root only bounds a lifetime, and some old references may
deliberately read a reused slot
([spec §9.4](../goose_spec.md#94-type-safe-reuse-and-stale-references)). It has
to apply the spec's rules for each kind of storage.

**C, by way of MIR.** One function at a time, into the same C file as
functions printed by today's generator. This is possible because signatures
are settled, and prototypes written, before any body. From stage 3 on, also for
whole programs, without a line from today's generator.

**One real optimization.** Inlining functions that are called once. It has to
substitute roots, keep identities and positions apart, and recompute effects,
which is where an IR like this is most likely to be wrong. The first two users
only read the IR. This one changes it, which is the better test. Removing
branches with a constant condition is a smaller step to take first.

## 10. Order of work

**Stage 1: HIR, its verifier and the interpreter.** In a program of its own, so
that `goose` itself does not change ([10.1](#101-where-the-code-lives)).

* Features: integers and booleans, locals, control flow, calls and captured
  variables, references and slices, fixed-size arrays, grow-only and grow-shrink
  arrays of fixed-size elements (returning them included), whole assignment,
  `defer`, `return … from`, and `print` of these with constant strings.
* Roots are those already on the tree: of variables, parameters and results.
  Roots on temporaries come later, with the first pass that needs them.
* The text form can be read back in. Tests with deliberately wrong IR need it.
* A program that needs anything else is skipped, and the reason counted, so
  coverage is visible.
* Compare the interpreter's output, aborts and their positions with the
  compiled program's, in debug and release builds. A debug build's overflow
  aborts are compared at `-O0`, since the optimizer may regroup sums.

Of the 1,092 programs in `test/` and `samples/` that compile, 117 use only these
features, and so do 4 of the 32 in `bench/goose/`. That is enough to test the
design, and not enough to judge speed. What is in the way of the others is a
struct first (394 programs) or a global variable (251).

**The analysis trial: is an analysis easier on HIR?** It comes before stage 2. All
of it is in `ir/`, and `goose` does not change. There are two analyses, of the
bodies that the checker has made, but without a look at the checker's roots:

1. *Use before assignment*, also where a nested function assigns a captured
   variable, or an exit leads to another function. The verifier has most of the
   rest.
2. *Where references may lead*, also for an operand held across a call, a
   reference that a loop sets again, and what a `defer` sees.

The budget is two commits, one for each, with what they need in the translation,
the interpreter and the messages counted in. How large they may get is settled
before starting. When the budget is used up, stage 2 starts.

* The interpreter is the judge: each place that a reference really leads to has to
  be among those that the analysis gives. This can refute the analysis, and
  cannot prove it.
* It has to look at intermediate results and at the variables of loops too. Today
  it compares roots only where a reference goes into storage, a call or a result.
  That comparison, with the checker's roots, stays as it is beside the new one.
* An analysis that always says "anywhere" would pass all that. So there are also
  examples with the expected answer written down, some with two arrays that have
  to be told apart and some with two that may be the same. And the answers that
  are unknown, or wider than they need to be, are counted.
* The programs in `WRONG` for which the checker's roots are wrong have to come out
  right.
* For use before assignment, the verdicts are compared with the checker's. The
  trial does not judge whether an array may shrink, where "still used" is a rule
  about names ([8.2](#82-ideally-lifetimes-after-type-checking)).

The trial has failed if the analysis needs much of the tree again, or as many
exceptions as the checker has, with the translation and the messages counted in.
Stages 2 and 3 do not wait for its success.

*What use before assignment took.* The analysis is `ir/assigned.h`, 260 lines. The way
through a function, with its loops, exits and defers, was in the verifier already
(270 lines), and is now shared (`ir/flow.h`). In the checker, about 90 lines in eight files deal
with whether a variable is assigned, on top of what follows branches, loops, exits
and reused bodies for all its facts.

* One fact had to be brought back from the source: which storage is a `let` that was
  declared without a value (`once`). That took about 25 lines in the translation, the
  text form, the verifier and the interpreter.
* There is no exception for a construct of the language, since HIR has only a few of
  them left. Three rules of Goose's needed code of their own: that a `defer` also has to
  be right where it is written, that no call of a recursive cycle may assign a `let`
  outside of it, and what the checker allows for arrays of numbers. The last is not in
  the spec.
* The result of a function is worked out once, for whatever its callers know. But the
  checker has already made a copy of the function for each thing they may know, so
  Goose programs do not show what that saves. HIR written by hand does.
* HIR has lost some uses that the checker refuses ([the list](../../ir/README.md#variables-without-a-value)):
  `a.len` and `a;` leave nothing, and in `a[0] = f()` what `f` assigns comes first. They
  are harmless when the program runs. But to refuse all that the checker does, the
  translation would have to keep them.

To compare it with the checker, the analysis was also made to leave out what the checker
leaves out (`ir/test/as_checker.h`, 80 lines): what a `defer` does where it runs, and what
a call back into a function does that is still being checked.

* 32 of the 56 tests in `test/errors_tc` about assignment get to HIR. In each, this finds
  the same as the checker with its errors let pass. The others need a global, a struct, an
  enum, or are about another kind of `let`.
* So it does in 40,000 random programs, with 157,000 places, but for 11. These are about
  variables of a recursive function that never returns to where it is called. The checker
  first goes on after such a call, and HIR does not have that code.
* By the rules, that is without leaving anything out, there are 2,000 places more, and
  1,500 less. The first are a `let` that gets a second value from a `defer`, which the
  checker accepts (`defer x = 1; x = 2;`). The others are uses that it refuses though the
  variable has a value.
* 21,200 of these programs came to a use without a value, or to a second value of a
  `let`, when they were run. The analysis had said so for every one, at that place; or
  for 4,200 that used a part of an array, for that array.
* One more difference turned up in a test written by hand. In `x += f()`, where `f`
  assigns `x`, the checker misses that `x` is read first, and the program prints
  whatever was there.

*What it took to find where references may lead.* The analysis is `ir/leads.h`, 480 lines
with its printing, on top of the way through a function that the others have too. The judge,
which goes along with the interpreter, is another 100. Nothing had to change in HIR, in
the translation or in the verifier. In the checker, about 750 lines in ten files name
roots. That is only a rough measure, since they also serve structs, globals and the
messages, which are not covered here.

* A function is gone through once for all its calls. What its parameters led to when it
  began has a name there, and each call says what that stands for. So a helper that is
  called for two pairs of arrays does not mix them up.
* Two such names can be the same storage. Which ones, follows from the calls, and a store
  to one is then also one to the other. That is needed where something is stored, where a
  call returns, and where such names are handed on to another call.
* There is no exception for a construct of the language. A `defer` needs no code at all.
  Its block is gone through at each exit, with what is so there.
* The four programs in `WRONG` whose roots are wrong come out right: each reference leads
  where the analysis says. One of them then ends with the bounds error that it should end
  with.
* No target was missed in the 117 covered programs, in those written for the IR, or in
  100,000 random ones. Of 75 mistakes put into the analysis on purpose, the tests notice
  73. One of the other two changes nothing, and one only prints more. They also notice each
  of 16 ways to make the judge miss something. A reviewer's own generator, which makes other
  programs, and a judge that looks at more found no missed target in 300,000 programs.

How precise it is was counted once, in the 117 covered programs, the 15 longer ones in
`ir/test`, and 2,600 random programs of Goose:

| | |
|---|---|
| Accesses through a reference that were run | 9,390 |
| … for which it names just the storage that they reached, with the callers filled in | 8,350 |
| Two accesses of one function to arrays that grow, of the same type, one of them changing the length, that never met in the same array | 508 |
| … which it tells apart | 500 |
| … which the checker's roots tell apart | 255 |

The other eight are a variable that leads to one of two arrays, whichever way the
program goes, and two uses of one array of which a call only has one. "Never met" is what
these runs showed, and it does not mean that they never could. Random programs also have
simpler functions than real ones.

*What the trial does not show.* HIR has no structs and no globals yet, so nothing is known
of a reference in a field, nor of a global that any function may set. Elements of an array
are not told apart. And nothing uses the answers so far.

*Against its own terms*, the trial has not failed: neither analysis needed the tree again,
apart from `once`, and neither has an exception for a construct of the language. Whether
to go on to the hard examples below, and when, is still to be decided.

**Stage 2: MIR and C for the same features**, function by function, with
today's generator for the rest. The interpreter now runs after each lowering
step as well. The two generators must share signature planning, hidden
arguments and stack accounting (`BoundStacks`), since a function's stack need
depends on its callees. [The plan of stage 2](ir_stage2.md) has the steps. It is done, and
[what came out](ir_stage2.md#10-what-stage-2-cost-and-found) is there as well.

Milestones for these two stages, all existing tests under `test/`:

| Stage | Test | What it exercises |
|---|---|---|
| 1 | `optimizer/bce_receiver_push` | a receiver read before its argument runs, a captured variable, and a check that must abort |
| 1 | `storage/resizable_assign_defer_sees_empty` | abandoning a value before a `defer` sees it |
| 2 | `storage/resizable_assign_return_from_result` | a returned value on the same stack as an abandoned array, with and without a `defer` that reads the array |

**Stage 3: an IR that can hold the whole language.** C for whole programs comes
from the IR alone. Globals, structs and all kinds of destinations are added, with
the smallest cases of what is hardest later, such as links and open ends. Then
the first optimization on HIR, as above. It has to do without roots that can be
relied on: a case that needs one is left alone. [The plan of
stage 3](ir_stage3.md) has the steps, and stops halfway to look at what came out.

**Hard examples for the analysis**, if the trial goes on. One is a struct that
holds references, given to a function that reads and changes them through
parameters that may be the same. The other is a global reference that a function
checked later sets again. HIR takes in what these need. A struct of integers and
a global counter would show nothing. Once stage 3 has structs and globals, they
can be written. It does not wait for them.

**Decision point**, after stage 3. Apply [section 11](#11-how-to-tell-whether-it-works) before
going further, and weigh what keeping up with master has cost since stage 2
([section 12](#12-costs-and-risks)). This is also when to look again at where
lifetimes are checked ([8.3](#83-when-to-look-at-it-again)).

**Stage 4: the rest of the language**, in the order in which it is wanted
([what comes after stage 3](ir_stage3.md#9-what-comes-after)). This is by far the
largest stage. Whether to go on is decided again after each feature. The last part
is BCE. Today's is about 6,400 lines with `loopdep.h`, and the `checkfree` errors
it reports are part of the language. So the new one must accept each `checkfree`
function in `test/`, `samples/` and `bench/` that is rightly accepted today. For
others its verdict may differ.

**Stage 5: optimizing.** What is worth inlining, and what else measurements ask
for. After it, today's generator, optimizer and BCE can go, if the limits in
[section 11](#11-how-to-tell-whether-it-works) are kept.

### 10.1 Where the code lives

To keep merges from master easy, the IR's code stays out of existing files for
as long as it can. In stage 1 that means entirely, apart from one line in
`CMakeLists.txt`:

* **A folder of its own**, `ir/`, holds the translator, verifier, interpreter,
  tests and a small `goose-ir` program.
* **The program reuses the compiler by including it.** It includes `main.cpp`
  with its `main` renamed, as `test/lsp_server.cpp` does for the language
  server's tests, and then calls the parser and checker itself. That took no
  change to any existing file.
* **No new methods on tree nodes.** The checker, optimizer and codegen each
  declare theirs on every node type in `ast.h`. The translator tests a node's
  kind from its own code instead, and lists every kind, so that the C++
  compiler can point out a new one.
* **The comparison runs from outside.** A script runs the ordinary `goose` and
  compares its output with the interpreter's.
* **Programs that the checker rejects**, which an analysis needs as tests, get to
  HIR by way of a patched copy. The checker stops at an error, so the build copies
  the files of the checker that have to go on, changes the copies, and makes a test
  program of its own from them (`ir/test/past.cmake`). `src/` stays as it is, and a merge has nothing to conflict with. If the
  text to change is no longer there, the build has to say so.

  This was first tried with a change in one place, where all errors are thrown. Of the
  792 tests in `test/errors_tc` about lifetimes, shrinking, construction and
  assignment, 211 got as far as HIR, and the verifier or the interpreter found a
  fault in 187. Most of the others need a struct or a global. But the copy only
  supplies programs, and its verdicts prove nothing. With an error, the checker
  also skips what it would have noted afterwards. Most of the faults showed only
  when the program ran, and 17 of them rest on the checker's roots. So the places
  to change have to be chosen one by one. For use before assignment there are seven, in
  two files.

Later stages need more. This part is a guess, not yet tried:

| Stage | Changes to existing files |
|---|---|
| Analysis trial | none |
| 2 | none: a program of its own from patched copies ([plan](ir_stage2.md#3-decisions)) |
| 3 | none |
| 4 and 5 | large: in the end, the old generator, optimizer and BCE are replaced |

Two costs come with this. Rules that live inside codegen, such as evaluation
order, are stated a second time rather than shared. And a change on master can
still break the IR without a merge conflict: a renamed field stops it
compiling, but a change of meaning shows only in the comparison.

### 10.2 What stage 1 leaves open

The 117 programs do the same both ways, in debug and in release builds, but for
one that is too large for the interpreter. The comparison was of more use on
programs written or generated for it. `WRONG` in [run.py](../../ir/test/run.py)
has 29 that the compiler itself gets wrong, most of which were found that way.

Stage 2 has these to add or to settle first. [Its plan](ir_stage2.md) says how, and each
step takes out of this list what it has settled:

* **What belongs to what in the tree.** A function in HIR has values first, and
  then the storage that it is handed, with what it captures. It does not say in
  which order these were declared, nor which specialization the function is, or
  which variable its storage. The calling convention needs all of that.
* **Large arrays of a fixed size.** In HIR they are values like any other: `b = a`
  loads all of `a` as one value and stores it. Today's generator keeps one of more
  than 4,096 bytes on a data stack, unless it is in a recursion, and passes one of
  more than 256 by pointer, or lends it if nobody changes it (`IsLargeFixed`,
  `LargeFixedOnStack`, `PtrAbi`, `ParamUnwritten`). The lowering has to say where
  such a value is, and until when. Both sides of a call have to agree on it.
* **Copies that the source did not ask for.** A `move` of a returned local is a copy,
  until something shows that the local can be built in the result
  ([question 8](#15-open-questions)). And what an `if`, a `match` or a block gives
  is built in a temporary first if it is appended to an array, or if it is a
  result and a `break` in it can leave another `return`. The spec allows some of
  these copies: of a local where different ones are returned, for example
  ([§7.3](../goose_spec.md#73-return-values-and-result-placement)). But an array
  that can grow has to be built in place if it is new, also in a branch
  ([§4.3](../goose_spec.md#43-the-in-place-construction-guarantee)). Comparing
  output does not show a copy too many, so this needs tests of where things are
  built.
* **Temporaries during a recursion.** Such a temporary can also be on a data stack
  while the function calls itself, which [section 7](#7-the-verifiers) forbids to
  MIR. That is so with a `break` as above, and in
  `out.append(block { defer walk(out, n - 1); copy(out) })`. Building in place
  settles both, but not for a program that grows the array meanwhile, as this one
  does. The spec forbids that ([§4.2](../goose_spec.md#42-construction-contexts)),
  and the checker does not notice it in a `defer`.
* **Roots to rely on.** What is computed on the way has none
  ([4.6](#46-roots)). Of those that there are, the checker gets some wrong, and has
  two parameters lead to different arrays when both lead to the same one. Four
  programs in `WRONG` show that. A pass that relies on them, to keep the length of
  an array in a register for example, gets such programs wrong as today's
  generator does. Until the checker is put right, a pass needs other evidence than
  a root. For what HIR covers, `ir/leads.h` can supply it. Where there is none, the
  pass leaves the case alone.
* **What the translation drops.** A `T[>..]` and a `T[>..<]` are one type in HIR,
  though the language has different rules for them. Which variable of the source a
  name stands for is lost, and so is a statement that does nothing. The trial
  brings back what its analyses turn out to need. When the building of a value
  starts and ends is lost as well, where it is built in a temporary first, and that
  hides a change to the array it is for. Stage 2 settles that, along with the
  copies above.
* **When a temporary takes its place on a data stack.** HIR declares a
  statement's temporaries at its start. If their room were taken there, a
  recursive call in the statement would seem to hold a stack that it does not
  hold yet.
* **Values that go on after a block.** Storage ends with its `scope`, `print` or
  `build`, but a value computed there can be used later. A block in C ends both.
* **Effects** ([4.7](#47-effects)). The verifier and the interpreter each have
  their own knowledge of what an operation does. That has to be in one place,
  with a summary for each call, before several passes need it.
* **Positions** have a file and a line, but not the calls that something was
  inlined through ([4.8](#48-exact-operations-stable-identities)). Nothing is
  inlined yet.
* **Bytes** ([4.9](#49-storage-and-references)). The interpreter keeps values in
  cells, and what is being built apart from everything else. So it can notice
  neither two arrays in the same room nor a wrong layout. After the steps to MIR
  it has to.
* **Which tree to start from.** The translator takes the checked tree. The
  optimized one has more to take in: inlined blocks, captures under other names,
  and bounds checks that were removed. Those should stay in HIR as assertions, so
  that the interpreter tests their removal.

## 11. How to tell whether it works

The test is whether **a new user of the IR can rely on rules that the others
already use**. After stage 3:

* The interpreter, the C path and the optimization share one translation from
  the tree, and none goes back to the tree to find out what a program means.
* HIR has no operation or field that only one of them understands.
* The verifiers catch planted errors, and the interpreter catches programs
  that only a deliberately disabled checker rule lets through.
* Where the IR path is used, no pass rewrites C text. The exception is `MergeSpecs`, for
  as long as today's generator makes a part of the C
  ([stage 2, section 4](ir_stage2.md#4-what-both-generators-have-to-keep-to)).

Limits for the C path, before it replaces today's generator. Too few benchmarks
are covered to judge them before stage 4:

* within about 2% of today's speed on `bench/` with clang and with gcc, each by itself, and
  about 5% under TinyCC, both measured directly;
* no large increase in compile time or memory.

A miss there is a reason to fix the printer or a pass. It does not decide
whether the IR is worth having.

**What would show the proposal is wrong:**

* The three users still need substantial code of their own to recover meaning
  from the tree, and the alternative in [section 13](#13-alternatives) handles
  the same cases with less.
* The interpreter and verifiers find nothing that today's tests miss.
* The first inliner on HIR gets roots wrong in ways only a wrong program
  reveals. That would be the coroutine experience again in a new place.

A failed analysis trial is not among these. It would speak against
[8.2](#82-ideally-lifetimes-after-type-checking), and the IR has other uses.

## 12. Costs and risks

* **Stage 1 is narrow, not small.** Codegen works out evaluation order, when an
  operand is read, captured variables and destinations while it writes text.
  The translation to HIR has to state all of that again, separately.
* **Two paths for a while.** From stage 2 until stage 5 ends, a change to a
  feature the IR covers has to be made in both generators.
* **Keeping up with master.** The work is planned on a long-running branch,
  while master moves quickly: in the 30 days before this was written,
  `codegen*.h` changed in 112 commits and `typecheck*.h` in 162. Three habits
  keep that manageable:
  * merge master often, at least weekly, so that conflicts stay small;
  * keep the IR in files of its own, with few hooks in existing ones
    ([10.1](#101-where-the-code-lives));
  * after each merge, run the interpreter comparison again. A feature whose
    meaning changed on master then shows up as a mismatch, if a test covers
    it.

  From stage 2 on this is not enough: a change to today's generator for a
  covered feature has to be carried over by hand. That cost belongs in the
  decision after stage 3.
* **The checker may have to change too**, once roots on temporaries are needed, if
  they cannot be worked out on HIR. Recording final facts touches code that is hard
  to change safely.
* **Memory and time.** The tree and HIR exist together until the old path is
  gone. The compiler is fast today, and `goose run` depends on that.
* **The lifetime rules, stated once more.** The trial's analysis says again what
  the spec and the checker say. If it serves no pass and does not replace the
  checks, it is one more thing to keep up to date, and should go.
* **C quality.** The generator contains many shapes chosen by measurement
  ([implementation §6](../implementation.md#6-code-generation-representation)).
  Each has to be carried over or shown not to matter.
* **Stopping early.** After stage 1 alone, the interpreter and verifier are
  still useful for testing, but they are more code to maintain.

## 13. Alternatives

**Keep the tree, and give codegen a structured output form.** The optimizer
and BCE stay as they are. The tree records temporary copies and evaluation
order explicitly, and codegen emits statements, loops and stack operations
instead of text. This is the strongest alternative: it removes the text passes
for much less risk, and
[analysis_inventory.md, 4.17](analysis_inventory.md#417-codegen-analyses-21)
suggests a version of it. The same document's Status section says the text
expansion was left as it is, being isolated and correct. For tidying codegen
it is the better choice. For the goal here it falls short, since an interpreter
or a new analysis would still begin from the tree.

**One level.** Either pushes and destinations are lowered early, and analyses
lose them, or stack decisions stay implicit, and nothing can check them.

**Two unrelated representations**, with one large translation between them.
Each could be simpler alone, but the translation would be the size of half of
codegen and could be checked only at its end.

**A graph of basic blocks, in SSA, from the start.** This is the usual form for
optimizers. It would lose the structure that Goose's scope rules and good C
both want, and the graph can be derived where it helps.

**An existing framework**, such as MLIR or LLVM. Neither has destinations, data
stacks or roots, so the Goose level would still have to be designed, at the
price of a large dependency.

**Another backend straight from the tree.** Each backend would work out
Goose's rules for itself.

## 14. What other compilers do

| Compiler | What carries over | What does not |
|---|---|---|
| [Zig](https://codeberg.org/ziglang/zig/raw/branch/master/src/Air.zig) | A typed IR per function with structured blocks and loops, and checked arithmetic as separate operations | Its untyped, per-file first IR |
| [Rust](https://doc.rust-lang.org/nightly/nightly-rustc/rustc_middle/mir/enum.MirPhase.html) | One IR in phases that mostly add restrictions, and unwinding made explicit | Borrow checking on the IR, for now ([8.2](#82-ideally-lifetimes-after-type-checking)). Goose specializes while it checks |
| [Swift](https://github.com/swiftlang/swift/blob/main/docs/SIL/SIL.md) | Types that only ever live in memory, and a verifier for ownership | Reference counting |
| [Carbon](https://github.com/carbon-language/carbon-lang/blob/trunk/toolchain/docs/check/README.md) | "Initialize into this storage" as part of the IR, the closest precedent for destinations | No equivalent of growing or variable-size destinations was found |
| [Roc](https://github.com/roc-lang/roc/blob/main/reunify.md) | Several backends and an interpreter over one low-level IR, tested for byte-identical results | |
| [Odin](https://github.com/odin-lang/Odin/pull/6483) | A caution: its second backend was a separate path from the checked program, and was removed in 2026 | |

Three things here were not found together elsewhere, though the search was not
exhaustive: destinations for data of unknown size, data stacks as things the IR
can name and check, and roots kept on references all the way to code
generation.

## 15. Open questions

1. **What exactly does the checker hand over for temporaries?** Section 4.1
   names the gap. The facts, and when each is final, need working out against
   `typecheck*.h` before a pass relies on them.
2. **What are the lowering steps, and in what order?** Section 3 has a first
   guess. BCE's needs should help decide it.
3. **Where does inlining belong?** On HIR, so that roots are substituted and
   analyses see the result. But today's inliner also limits nesting for the
   sake of C compilers (`MAXNEST`), a limit HIR should not know about.
4. **Does BCE need real SSA?** Decide when it moves. If a shared numbering of
   mutable locals leaves BCE with its own version tracking, add loop-carried
   values to HIR. As far as anyone has seen, it does not: a trial on HIR as it is
   took away half of the bounds checks in the tests ([stage 3, section
   9](ir_stage3.md#9-what-comes-after)). So stage 3 does without.
5. **How is merging done on MIR?** `MergeSpecs` compares text with names
   blanked out. The same comparison on operations should be simpler, but it
   has to find the same merges.
6. **Which level do `par for` checks belong to?** Today's compiler finds out
   whether an outlined loop needs a data stack after inlining and stack
   assignment, yet it is an error the user sees, and `goose check` reports it.
   *Stage 3* goes by types, as the spec does, and that needs only the checked
   program ([decision 2](ir_stage3.md#4-decisions)). Where a worker keeps large
   values of a fixed size is open until there are threads.
7. **How do results of an analysis on HIR reach a pass on MIR?** BCE decides
   today which views to hoist, and which loops have independent iterations. The
   optimizer marks the loops that are worth restating. Those facts have to
   survive the lowering steps, or be worked out again after them. For independent
   iterations that is a mark on the loop, which lowering keeps, apart from the one
   that says the program marked it, and it goes as soon as lowering puts something
   shared into the loop. [Stage 3, step 14](ir_stage3.md#6-steps) tries that by hand.
8. **How does the lowering find named results?** The spec guarantees that some
   returned locals are built in the caller's destination. HIR has a `move` for
   `return a`, which says no more than that the program returns `a` by its name.
   More would often be wrong: in `return a, a.len`, this is not the last use of
   `a`. The lowering has to work out when the guarantee applies, as codegen does
   today on the optimized body. A `move` leaves `a` where it is, which
   matters once a result can refer to itself: by relative references inside it, or in
   `return a[..], a`, which [§9.2](../goose_spec.md#92-roots-and-the-depth-check)
   allows and the compiler refuses today. HIR will then need to say "this local becomes the
   result", for those locals where that is known to hold. *Stage 2* answers this for MIR, from
   the text of one function: [take result and keep result](../../ir/README.md#mir).
   In *stage 3*, where something is built belongs to what is built, and no longer to
   a function. So the answer holds after inlining as well
   ([destinations](ir_stage3.md#5-destinations)).
9. **Who keeps the translation up to date** as the language changes, and should
   the interpreter comparison block a merge? Skipping programs with unknown
   features keeps new work from breaking it. `compare.py` has a list of
   the programs that are covered, and fails if one no longer is. But new features
   stay uncovered without a word, and nothing runs these tests by itself yet.
10. **Should "still used" go by names or by reads?** Going by names needs records
    of the source in HIR, and going by reads needs another rule in the spec
    ([8.2](#82-ideally-lifetimes-after-type-checking)). It matters only if the
    checks move.

## Appendix A: draft operations

**HIR**'s operations are in [its reference](../../ir/README.md#operations). Later
stages add to them:

| Group | Operations |
|---|---|
| Control | `switch`, `suspend`, `par for`, `simd for` |
| Places | fields, constants |
| Building | one element of an array, a field, `format` |
| Calls | `spawn` |

Some of those need more than a new operation:

* Finding a field that follows a variable-size one reads memory, but nothing that
  can change. So it is a step of a place like any other, and no operation gives a
  location.
* `format` adds each piece of text by itself, so that an exit leaves the text so
  far, and an overload finds all that was written before it. For a target that is
  no `u8[>..]`, an argument with an overload in it has a text of its own, which is
  added when it is done
  ([reading 28](../../ir/readings.md#28-what-an-overload-of-format-finds)).
* A function whose result is appended to an array builds elements, not a whole
  value. If it returns another call's result, it passes that request on.
* Roots belong on values and storage of any type, not only on references: an
  array may hold slices.

**MIR** keeps the control, scalar, check, place and call operations, except
`defer`, `return from`, `for` over a path and the parallel loops. It replaces
the rest with the following. (Built so far are `take` and `give` for the room of an array,
and what a call may use. `push`, `pop`, `truncate` and the regions stay as they are.)

| Group | Operations |
|---|---|
| Stacks | `top`, `move_top`, `reset_top`, `add_len` |
| Room | `reserve`, which does nothing natively |
| Addresses | `address`, a decoded machine address as a value |
| Construction | prefix reservation and patching, and the reset of an abandoned assignment |
| Long returns | the check after a call, and the channel a value crosses frames in |
| Lanes | vector and mask arithmetic, loads, stores and blends |

## Appendix B: folding temporaries into C

A rough measurement on the kernel of `bench/goose/blur.goose`, changing only
the generated C (x86-64 Linux, Ryzen 9 9900X, best of 9 runs):

| Kernel | TinyCC | `clang -O0` | `clang -O2` |
|---|---:|---:|---:|
| as generated today | 287 ms | 235 ms | 15.5 ms |
| index temporaries folded into the expression | 251 ms | 200 ms | 15.1 ms |
| one more temporary for each array read | 358 ms | 288 ms | 15.2 ms |

An optimizing compiler does not care. TinyCC does, in both directions.

A temporary may be folded into its only use when all of these hold:

* the definition and the use are in the same straight-line code, and the use
  runs once for each time the definition does, so not in a loop's condition;
* nothing between them conflicts with **anything already folded into it**: a
  write to what it reads, or, if it can abort, any other abort or visible
  effect;
* the operands beside it in the final expression do not conflict either, since
  C leaves their order open;
* it does not move into the right side of `&&` or `||`;
* it does not move past the right side of an assignment whose destination it
  helps select, unless nothing on that side can change it. `a[i] = a[i] + x`
  should stay one statement, which `StableDest` arranges today;
* it is not given to a C macro that evaluates its argument twice, such as
  `GS_IDX`, or not at all;
* the expression stays under a depth limit.

The second rule is the easy one to get wrong. In

```
%a = load @x
%b = add %a, 1:i64
store @x, 5:i64
call f(%b)
```

`%a` may be folded into `%b`, and `%b` looks like pure arithmetic, but it now
reads `@x` and may not move past the store.
