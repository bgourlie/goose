# How we read the spec

[The spec](../docs/goose_spec.md) says what a Goose program means. In some places it says nothing,
or two things that cannot both hold, or something that can be read in two ways. The type checker and
today's generator have an answer there, if only by accident, and sometimes two. The IR needs one.
This file has it, for the interpreter, the passes and the C alike.

The spec itself is not changed by this file.

## How it is used

* **The spec counts**, with readings 1 to 8 as changes to it that we have proposed. The others only
  say how we take it where it leaves something open. Readings 16, 17 and 28 make an exception to one
  of its sentences, and say so. If the spec gets an answer of its own to a question here, that one
  counts, and the reading is changed or goes.
* **Where neither has an answer**, the IR does what `goose -O0` does, unless that contradicts
  something else here or is not safe, and the question is added here.
* **The type checker decides which programs come to us**, and we do not change it. So it lets some
  through that a reading calls an error. If we can give such a program a meaning, it does what is
  written, one step after the other (readings 1 to 3 and 6 to 8). Otherwise the translator has to
  refuse it (readings 5, 18 and 35, and reading 1 for elements with links), even if the program
  would never come to the place in question. (That the translator refuses something because the IR
  does not have it yet is another matter.)
* **No pass and no backend may take for granted that a program keeps a rule**, unless the checker,
  the translator or the verifier makes sure of it. That goes for HIR that is read from a file as
  well.
* **Numbers stay.** A reading that is given up keeps its number and says why. A new one gets the
  next number, wherever it stands.

Readings 9 to 40 each have one of these words with them:

| | |
|---|---|
| *gap* | The spec says nothing. |
| *choice* | It can be read in two ways, or two passages do not go together. |
| *stricter* | It allows more than we use. |
| *exception* | We do something that a sentence of it forbids. |

*Error* in the list means that some programs are wrong by this reading, though the checker accepts
them.

*Today* says what `goose` and the IR do at the time of writing, and *both* are these two.
[README.md](README.md) explains the translator, HIR, MIR, and what a *mistake* is. A program *fails*
where the spec says that it aborts. A *link* is a relative reference, such as `N&<u32>` or
`N&<u32 in pool>`. A `T[..k]` *has a fixed size*, as in the spec
([§1.1](../docs/goose_spec.md#11-size-classes)), and a `T[..]` has none. *An array of a fixed size*
is only a `T[k]`. A *place* is where a value lies: a variable, a field, or the slot of an element.
An *exit* is a `return`, `break`, `continue` or `return … from` that leaves something halfway, and
not the call `exit`.

## All of them

| | | |
|---|---|---|
| **Upstream PR 655** | | |
| [1](#1-what-an-argument-of-push-or-append-may-not-do) | What an argument of `push` or `append` may not do | error |
| [2](#2-where-an-expression-may-stand-that-never-gives-a-value) | Where an expression may stand that never gives a value | error |
| [3](#3-an-array-can-be-made-from-an-array-of-another-kind) | An array can be made from an array of another kind | error |
| [4](#4-a-later-result-does-not-change-an-earlier-one) | A later result does not change an earlier one | |
| [5](#5-a-functions-name-is-no-statement) | A function's name is no statement | error |
| [6](#6-no-recursive-call-in-an-argument-that-is-being-built) | No recursive call in an argument that is being built | error |
| [7](#7-the-constant-that-a-passed-block-gives) | The constant that a passed block gives | error |
| [8](#8-a-local-array-or-struct-gets-its-first-value-as-a-whole) | A local array or struct gets its first value as a whole | error |
| **What a program does** | | |
| [9](#9-what-can-be-seen-and-which-failure-comes-first) | What can be seen, and which failure comes first | gap |
| [38](#38-which-element-fails-first) | Which element fails first | gap |
| [10](#10-running-out-of-stack) | Running out of stack | gap |
| [11](#11-overflow-in-a-debug-build) | Overflow in a debug build | stricter |
| [12](#12-a-loop-that-never-ends) | A loop that never ends | gap |
| [13](#13-when-a-result-does-not-fit-and-which-line-is-named) | When a result does not fit, and which line is named | choice |
| [14](#14-a-printed-line-is-out) | A printed line is out | gap |
| [15](#15-the-optimizer-does-not-decide-what-is-accepted) | The optimizer does not decide what is accepted | stricter |
| **Places and what is in them** | | |
| [16](#16-the-old-value-stays-until-the-new-one-is-complete) | The old value stays until the new one is complete | exception |
| [17](#17-a-value-with-an-open-end-whose-assignment-is-left-halfway) | A value with an open end whose assignment is left halfway | exception |
| [18](#18-limited-arrays-as-a-whole) | Limited arrays as a whole | choice, error |
| [19](#19-when-a-full-array-notices-that-it-is-full) | When a full array notices that it is full | choice |
| [39](#39-which-slot-of-a-pool-is-taken) | Which slot of a pool is taken | gap |
| [20](#20-an-assignment-to-several-places) | An assignment to several places | choice |
| [21](#21-each-variable-has-an-address-of-its-own) | Each variable has an address of its own | gap |
| [22](#22-the-same-text-is-in-the-same-place) | The same text is in the same place | gap |
| [23](#23-index_of-gives-the-number-of-a-place) | `index_of` gives the number of a place | choice |
| [24](#24-bytes-that-nobody-has-written) | Bytes that nobody has written | choice |
| [25](#25-taking-room-without-writing-to-it) | Taking room without writing to it | choice |
| **What is read when** | | |
| [26](#26-what-a-for-walks) | What a `for` walks | choice |
| [27](#27-when--reads-its-operands) | When `==` reads its operands | choice |
| **Text and floats** | | |
| [28](#28-what-an-overload-of-format-finds) | What an overload of `format` finds | exception |
| [29](#29-the-text-of-a-value-to-the-character) | The text of a value, to the character | gap |
| [30](#30-floats-that-are-no-numbers) | Floats that are no numbers | gap |
| [31](#31-float-constants) | Float constants | choice |
| [32](#32-a-sum-of-floats-in-a-marked-loop) | A sum of floats in a marked loop | gap |
| **Whole programs and coroutines** | | |
| [33](#33-the-order-in-which-globals-start) | The order in which globals start | gap |
| [34](#34-goose_exit-while-goose-runs) | `goose_exit` while Goose runs | choice |
| [35](#35-what-resume-gives-at-the-end) | What `resume` gives at the end | gap, error |
| [36](#36-the-frame-of-a-coroutine-is-fixed-before-optimizing) | The frame of a coroutine is fixed before optimizing | gap |
| [40](#40-a-copy-of-a-coroutine-that-is-running) | A copy of a coroutine that is running | gap |
| [37](#37-three-failures-that-the-list-leaves-out) | Three failures that the list leaves out | gap |

After them: [what is settled already, but easy to miss](#settled-already-but-easy-to-miss), and
[what is not decided yet](#not-decided-yet).

## From upstream PR 655

These eight were proposed for the spec itself, in
[aardappel/goose#655](https://github.com/aardappel/goose/pull/655), which has the full wording and
tests for each. They hold here even if that is declined, until the spec gets another answer.
Readings 1 and 3 replace a sentence that the spec has today.

### 1. What an argument of `push` or `append` may not do

Refines [§4.2](../docs/goose_spec.md#42-construction-contexts),
[§5.1](../docs/goose_spec.md#51-grow-only-).

> While a value is being built in place in an array, nothing may add to that array, take from it, or
> assign it as a whole. That covers the whole argument, from its start until the array has received
> the value: what a block in it does before the value, the condition of an `if`, a function that is
> called, and a `defer`. To `free` a slot of a pool is allowed ([reading
> 39](#39-which-slot-of-a-pool-is-taken)).
>
> For this rule, these are built in place, even if they are really built elsewhere:
>
> * an element that is pushed or allocated, if it has no fixed size or holds links,
> * an appended literal of such elements, and
> * the result of a call, or a `copy`, that has no fixed size and is appended to a `T[>..]` or
>   `T[>..<]`.
>
> For limited arrays, that is only about elements that hold links. An element that is nothing but a
> link of a fixed width only counts as one of these in an appended literal. If it is pushed or
> allocated, the reference is computed first, and becomes a link when it is stored.
>
> Every other element is computed first, and then added to the array as it is by then.

With `xs: i64[>..]` and `fn make() -> i64[>..]`, `xs.append({ xs.pop(); make() })` is an error, and
`xs.push({ xs.pop(); 7 })` is none.

*Today:* the checker refuses this for `push` in most forms, and for `append` only if the argument is
the call itself or an array literal. In a limited array, it overlooks what makes that shorter or
assigns it. The IR builds the value apart, and adds it to what is there at the end. That is no
answer for an element with links: its place decides what is stored. So where the checker overlooks
one, the translator will have to refuse it.

### 2. Where an expression may stand that never gives a value

Refines [§7.3](../docs/goose_spec.md#73-return-values-and-result-placement).

> A `return`, `break` or `continue`, a call of a function that never comes back and declares no
> result, or a construct that has no way to its end and no type may stand where a value of a known
> type is initialized or assigned, or as an element: `let n: i64 = fail();`,
> `n += block { return; };`, `v.push(block { return; })`, `[1, fail()]`. A `break` out of a block or
> loop is a way to its end, so `let n: i64 = block { break; };` is an error.
>
> Since it has no type, it cannot initialize a `let` without one, and it can be no condition, no
> operand but the right side of a compound assignment, and not the value of a `return`. As an
> argument, it can only be the element of a `push`, an `alloc_index` or an `alloc_ref`, or the value
> that a `resize` fills with.

*Today:* `v.push(return)` and `[1, break]` are syntax errors, since the parser wants a value before
the bracket. Otherwise, in `goose`, `push` and `+=` work with a bare exit, such as `n += continue;`.
With a block, an `if` or a call, the C does not compile, or `goose` crashes, also for a `resize`.
The IR does these three. It does not have pools yet.

### 3. An array can be made from an array of another kind

Refines [§4.2](../docs/goose_spec.md#42-construction-contexts),
[§4.4](../docs/goose_spec.md#44-assignability),
[§7.1](../docs/goose_spec.md#71-declarations-and-generics),
[§7.2](../docs/goose_spec.md#72-parameter-passing).

> An array can be made from an array or slice of another kind with the same element type. It gets
> the length and elements of that one, in a layout of its own. For a `b: i64[2]`,
> `let a: i64[>..] = b;` is valid, and so is `let a: i64[>..] = b + b;`, since the result of an
> operator is an array of a fixed size like any other. The length is checked, and a `T[k]` is only
> made from a `T[k]` this way. Links can rule it out
> ([§3.9](../docs/goose_spec.md#39-relative-references)).
>
> A variable, field or element that is itself an array without a fixed size still needs a `copy`, as
> anywhere (§4.1): `let a: i64[..4] = copy(xs);` for an `xs: i64[>..]`. A slice or a `T[..k]` needs
> none.

*Today:* `goose` crashes on `b + b`, and loses the length for a limited array. The checker does not
ask for the `copy` if the new array is a `T[..k]`, and [a
test](../test/codegen/limited_array_adaptation.goose) does without. The IR will take that as a
`copy`. It does all this for a `T[>..]` or `T[>..<]`, and has no other kinds yet.

### 4. A later result does not change an earlier one

Refines [§7.3](../docs/goose_spec.md#73-return-values-and-result-placement).

> The results of one `return` are evaluated from left to right, and each is final once it is there.
> `return a, block { a[0] = 3; 5 };` gives `a` as it was before the block, and `return a, bump(a)`
> as it was before the call. That may take a copy, which has to be one that
> [§3.9](../docs/goose_spec.md#39-relative-references) allows. A reference or slice that is returned
> still shows what is written to its target.

*Today:* `goose` gives the changed `a` if it has built that where the result goes, as it mostly does
with a local without a fixed size. Everything else is right. The IR does it.

### 5. A function's name is no statement

Refines [§7.6](../docs/goose_spec.md#76-static-function-values).

> To name a function or a passed block where nothing calls it or takes it as an argument, as in
> `f;`, is an error.

*Today:* the compiler crashes. The translator refuses it.

### 6. No recursive call in an argument that is being built

Refines [§7.8](../docs/goose_spec.md#78-recursion).

> The argument of a parameter that is taken by value and has no fixed size is built in the
> parameter's place, as the first value of a local is in the local. So a call in it that can lead
> back to the function in which it is written is an error, as it is there: `use(make(walk(n - 1)))`
> for `fn use(a: i64[>..])` in `walk`.

*Today:* the checker lets it through, and `goose` stops with an internal error. In HIR it runs. MIR
has no place for it, so such a function stays HIR.

### 7. The constant that a passed block gives

Refines [§6.3](../docs/goose_spec.md#63-conversions),
[§7.6](../docs/goose_spec.md#76-static-function-values).

> If a passed block's value is a constant without a type, `~c` of one, `null`, or a construct whose
> branches all give one, it takes the type that is wanted at each call, as if it were written there.
> With `fn narrow<F>() -> u8 { F() }`, `narrow() { ~4 }` is 251, and `narrow() { 300 }` is an error.
> Where nothing wants a type, a number takes the one that it has by default. `null` has none, so it
> is an error where a type has to come from it, as in `let x = F();`. A function that is passed by
> name gives the type that it returns.
>
> An expression that adapts without being a constant (§6.1, §6.3), such as `1 << k` or `n * 0.1`,
> does not. It is an `i64` or `f64`, so a narrower type needs an `as`. Without one, the IR takes it
> as if there were an `as!`: with `k` = 9, `narrow() { 1 << k }` is 0, though `let x: u8 = 1 << k`
> is 2.

*Today:* the checker refuses `~c` in the branches of an `if` in a passed block. It accepts
`narrow() { 1 << k }` without an `as`. With `-O1` and `-O2`, `print(narrow() { ~4 })` prints -5, and
`print(narrow() { 1 << k })` prints 512. With `-O0` and in the IR, they print 251 and 0.

### 8. A local array or struct gets its first value as a whole

Refines [§4.4](../docs/goose_spec.md#44-assignability).

> A local array or struct that is declared without a value gets one only if it is assigned as a
> whole. Before that, storing an element or a field is a use of it, and an error, also in a loop
> that would store all of them. So is reading one, or taking a reference or a slice. `[v; n]` makes
> large arrays cheap. A global `var` that is declared without a value has the default one of its
> type, and if there is none, that is an error
> ([§11.1](../docs/goose_spec.md#111-modules-and-globals)).

*Today:* the checker allows it, on purpose, for a `var` that is made of plain numbers: an array of
them, a struct of them, or one of such things. Two of Goose's tests do that (`large_fixed_uninit`,
`stdlib_std`). It only refuses to read a field of a struct itself. Through a reference that works,
and so does reading an element of an array in the struct. `goose-ir check` reports it for arrays
([variables without a value](README.md#variables-without-a-value)), in a program that HIR has all
of, which goes for neither of these two. Such a program runs. If it reads an element that has no
value, the interpreter reports a mistake, and in C nothing is promised. The IR does not have structs
yet.

## What a program does

### 9. What can be seen, and which failure comes first

*gap.* Refines [§2](../docs/goose_spec.md#2-lexical-structure-and-syntax-style),
[§9.3](../docs/goose_spec.md#93-what-the-runtime-still-checks).

> What a program does is what can be seen from outside:
>
> * what it prints,
> * its calls of C functions that are not declared `pure`, and what they are given,
> * what an exported function gives back to C, or stores in memory of C,
> * what it does with queues and threads,
> * its exit code, or the failure that ends it, with its message and its line,
> * and that it does not end.
>
> If several operations of a thread would fail, the first one in evaluation order counts. It ends
> the program, or only the worker if that is a contained one
> ([§11.2](../docs/goose_spec.md#112-concurrency)). What can be seen of all that comes before has
> happened, and nothing that comes after. That includes an operation whose result nobody uses. Only
> calls of `pure` C functions can be fewer than it says, by
> [§7.10](../docs/goose_spec.md#710-extern-fn), and all this goes for those that are left.

So a check may only be left out if it cannot fail. It may be moved, or made one with others, as long
as the program still ends with the same failure, after all that can be seen before it, and before
all that can be seen after it. That includes a loop or a call that might never end. A store in
between only matters if somebody would see it: C, if the memory is its own, or the check itself, if
its outcome or its message depends on what is stored.

In `a[i][j]`, the first index is checked before `j` is evaluated, since indexing looks at what it
indexes first (§2). A slice is checked when both bounds are there.

Two things have rules of their own. One is [running out of stack](#10-running-out-of-stack), which
ends the whole program in a contained worker as well, as do failures of the runtime itself (§11.2).
The other is marked loops: if two iterations would fail, either may be the one. And in the cases
that [§11.3](../docs/goose_spec.md#113-parallel-loops-simd-for-par-for-par-simd-for) names, a wrong
partition for `chunk_at` may be found when the loop begins, even if no iteration would have asked.
The index of a `chunk_at` is checked when it is called.

*Why:* everything is evaluated from left to right, with no exception for what fails. The spec does
allow exceptions for overflow and for marked loops. That would be pointless if they were allowed
everywhere.

*Today:* both do it, but for some cases that `goose` gets wrong: in `a[i][1 / z]`, with `i` too
large and `z` = 0, it reports the division.

### 38. Which element fails first

*gap.* Refines [§6.1](../docs/goose_spec.md#61-operators), [reading
9](#9-what-can-be-seen-and-which-failure-comes-first).

> An operator on structs or arrays evaluates both operands first. Then it goes through the fields or
> elements in their order, and through each of them in the same way. The first failure in that order
> counts.

```goose
fn div(a: i64[2], b: i64[2]) -> i64[2] { return a / b; }
fn main() {
    print(div([7, 8], [2, 3]));
}
```
```
[3, 2]
```

With `div([-9223372036854775807 - 1, 1], [-1, 0])`, both elements fail, and the failure is the
overflow of the first.

*Why:* somebody might check all divisors for zero first, and then report the second. All of it can
still be computed at once, as long as the right failure is reported.

*Today:* both do it.

### 10. Running out of stack

*gap.* Refines [§7.8](../docs/goose_spec.md#78-recursion),
[§9.3](../docs/goose_spec.md#93-what-the-runtime-still-checks).

> How much stack a program needs is not part of what it does, neither of the native stack nor of a
> data stack. No depth of recursion is guaranteed. An optimizer may make a recursion need less
> stack, or none, and leave out an array that nobody needs. So a program that runs out of stack in
> one build may finish in another, or run forever if its recursion never ends.
>
> If it does run out, it ends with that failure and never goes on wrongly, and what could be seen
> before has happened.
>
> The limits that [§10.4](../docs/goose_spec.md#104-runtime-environment) sets for sizes and numbers
> of elements are part of what a program does, also for an array that is left out.

Printing a value that leads back to itself is the exception. Where no overload stops that, it ends
in this failure ([§3.7](../docs/goose_spec.md#37-strings)), and may not run forever.

*Why:* otherwise a call could not be inlined. The depth depends on the machine and the C compiler
anyway.

*Today:* an endless `recursive fn down(n: u64) -> u64 { return down(n + 1); }` fails with
`goose run -O0` and in the interpreter. Otherwise it mostly runs forever, since the optimizer or the
C compiler makes a loop of it. Comparisons must not count that as a difference.

### 11. Overflow in a debug build

*stricter.* Refines [§6.2](../docs/goose_spec.md#62-integer-semantics).

> In our debug builds, an overflow is a failure like any other: it belongs to the operation as it is
> written, and reading 9 holds for it.

The spec would let an optimizer compute a sum in another order, or drop an operation together with
its check. Then a debug build can report an overflow in a line that has none, which it does today
with `-O2`. And one that is not reported could appear as soon as somebody prints the result to look
for it. A tool for finding mistakes should do neither. An `as` that changes its value was never part
of this freedom.

In a marked loop, a sum of integers is made in parts, and a part can overflow where the whole does
not (§11.3). As long as we run such loops one iteration after the other, that does not happen.

### 12. A loop that never ends

*gap.* Refines [§6.4](../docs/goose_spec.md#64-control-expressions).

> A loop that never ends is not left out, even if it does nothing and nobody uses what it gives.
> Nothing that comes after it happens. A loop or a call that nobody needs may only be left out if it
> is shown to end, but for a call of a C function that is declared `pure`. (A recursion that never
> ends may run out of stack instead, by reading 10. It is not left out either.)

*Why:* what follows `while i != n { … }` is compiled as if `i` and `n` were equal. If a loop that
never ends were left out, that code would run although they are not. With such a `while` written in
C, `clang -O2` made a program that crashes.

So a `loop` or `while` is `for (;;)` in C, with the condition inside, unless it is shown to end: C
compilers may take for granted that a loop with a condition in its head ends. Whether an operation
might never end is one of the things to be known about it, besides whether it can fail. For a C
function that is declared `pure`, nobody promises that it ends. The spec lets a call of it be left
out all the same if nobody uses the result ([§7.10](../docs/goose_spec.md#710-extern-fn)), and C
compilers do that when they optimize.

*Today:* both keep such a loop. HIR does not have C functions yet.

### 13. When a result does not fit, and which line is named

*choice.* Refines [§4.3](../docs/goose_spec.md#43-the-in-place-construction-guarantee),
[§6.6](../docs/goose_spec.md#66-defer),
[§9.3](../docs/goose_spec.md#93-what-the-runtime-still-checks).

> Whether a call's result fits where it is received (the capacity of a limited array, the range of a
> length) is checked when the call is over, after its `defer`s. If there are several targets, each
> is checked when it is assigned.
>
> If the function's own result type has the limit, its `return` checks each result when it is there,
> before the next one is evaluated and before the `defer`s. So in a function that gives an
> `i64[..4]`, `return six();` first ends `six` with its `defer`s, then checks, and then come the
> function's own `defer`s.
>
> The line of a failure is that of the token that names the operation: the operator, `as`, the `[`
> of an index or a slice, the `.` of a method's call, or the name of any other function that is
> called. If it happens in the standard library, it is that of the program's own call that led there
> (§9.3). Running out of stack names no line.
>
> A `push`, `append` or `resize` that has no room in its array is a failure of that call. Any other
> value that does not fit, also a pushed element that is itself too long, fails at the expression
> that gives it where it is received, and never in the function that has made it. An `if`, `match`,
> `loop` or block in between only hands it on: the expression is the one in the branch that is
> taken, and the check comes before the `defer`s of that block. A passed block counts as a function.
>
> A link that leads too far for its width fails where it is written, also in the function that makes
> the value: at the literal that it is in, at the `.=`, at the first value of a variable, at the
> argument for a parameter, or at the call that stores it in an array.
>
> Inlining changes none of this.

<!-- fragment -->
```goose
fn six() -> i64[>..] {
    defer print("defer");
    return [1, 2, 3, 4, 5, 6];
}
fn main() {
    let a: i64[..4] = six();        // Fails here, after "defer".
}
```

*Why:* `six` has kept its promise. What does not fit is `a`.

*Today:* `goose` does this with `-O0`, but names no line if a length does not fit its field. With
`-O2`, the program above fails in line 3, without printing. The IR has no limited arrays yet.

### 14. A printed line is out

*gap.* Refines [§3.7](../docs/goose_spec.md#37-strings).

> When a `print` is over, its whole line, with the newline, has been handed to the operating system
> in one write. Goose keeps none of it back. So no line is lost, however the program ends, and text
> from Goose and from C comes in the order in which it was written, if C keeps none back.

*Today:* `goose` does it. So does the interpreter, but it writes a line of more than 4,096 bytes in
several pieces. The spec only says that a line is written at once. A backend with a runtime of its
own may not collect lines.

### 15. The optimizer does not decide what is accepted

*stricter.* Refines [§7.14](../docs/goose_spec.md#714-checkfree-fn-no-bounds-check-left),
[§10.3](../docs/goose_spec.md#103-stack-assignment-deterministic-recipe),
[§11.3](../docs/goose_spec.md#113-parallel-loops-simd-for-par-for-par-simd-for).

> Whether a program is accepted is the same at every level of optimization.
>
> * A marked loop is judged by types. Of the locals and temporaries in it, and in what it calls,
>   only those whose type has no fixed size are ruled out, and so is a `format` that makes a text of
>   its own. A large array of a fixed size is allowed, and where it lies is the backend's business.
>   All other rules of §11.3 stay as they are.
> * If we have a limit of our own, such as on the number of data stacks, a program is measured
>   against it before any optimization that we could also leave out.
> * A `checkfree` function may rely on what §7.14 lists, and on what our own analysis shows,
>   including what all calls of the function establish. What that can show is written down with it.
>   Every `checkfree` function in `test/`, `samples/` and `bench/` that is rightly accepted today is
>   accepted. With `--no-bce`, §7.14 stays as it is.

*Why:* somebody who reads a program should be able to tell. §10.3 calls the limit of 4,096 bytes "a
backend policy, not a language limit". For `checkfree`, the spec leaves open what else is proved, so
this is our own choice.

*Today:* `goose` refuses a `par for` if its body, or a function that it calls, has an `i64[1000]` of
its own. With `-O2` it accepts some of them. Four of its tests want the refusal. The IR has neither
marked loops nor a verdict on `checkfree` yet.

## Places and what is in them

### 16. The old value stays until the new one is complete

*exception* to [§4.3](../docs/goose_spec.md#43-the-in-place-construction-guarantee). Refines
[§4.4](../docs/goose_spec.md#44-assignability), [§5.1](../docs/goose_spec.md#51-grow-only-),
[§5.3](../docs/goose_spec.md#53-limited-arrays-k--),
[§7.3](../docs/goose_spec.md#73-return-values-and-result-placement).

> A place that can still be read keeps what is in it until the new value for it is complete. That
> goes for
>
> * a variable, field or element that is assigned a value of a fixed size or a limited array, and
> * the place of an element that was removed or freed, as long as a link or a reference may lead
>   there, whatever is pushed, appended or allocated over it. Only `trim_memory` may change it
>   before that: a removed element may read as zeros afterwards (§5.1).
>
> The new value is complete when all that computes it is over, with its blocks and their `defer`s.
> All that one `append` adds is one value. If an exit leaves it before that, the place stays as it
> is. What the program itself writes there meanwhile can be read until then, and stays if an exit
> comes.
>
> With one target, a whole assignment of a `T[>..]` or `T[>..<]` still empties it at the start, and
> its right side may not use it (§4.4). [Reading 20](#20-an-assignment-to-several-places) is about
> several. But a removed element that a link may lead to, also one that this assignment removes,
> stays until the new contents are complete.

So a new value may have to be built elsewhere and moved, with its links written for the place where
it will lie. §4.3 forbids that for a value with links, and for one without a fixed size. Where
nobody can tell the difference, it is built in its place, as §4.3 wants.

<!-- fragment -->
```goose
struct P { v: i64, w: i64 }
struct N { v: i64, w: i64, me: N&<u32> }
fn main() {
    var p = P { 1, 2 };
    p = P { p.w, p.v };
    print(p.v, " ", p.w);
    var n = N { 1, 2, self };
    n = N { n.w, n.v, self };
    print(n.v, " ", n.w);
}
```

This prints `2 1` twice.

*Why:* §4.4 calls an assignment of a fixed size a "plain overwrite copy", and §5.1 says that a
removed element stays until another is there. Half an element is not another one: half of it can be
a length without elements, or a reference that is null. That makes programs crash today that do
nothing wrong. And a link that is added to a struct should not change what a line does that has
nothing to do with it.

*Today:* `goose` prints `2 1` and `2 2`. The IR does it for all that it has.

### 17. A value with an open end whose assignment is left halfway

*exception* to [§4.3](../docs/goose_spec.md#43-the-in-place-construction-guarantee). Refines
[§4.4](../docs/goose_spec.md#44-assignability).

> A value can end in a `T[>..]` or `T[>..<]`: as its last field, at the end of a struct that is its
> last field, or in a variant of an enum. If it is assigned as a whole, as the only target, and an
> exit leaves the right side, this array is empty, and everything else is as it was before the
> assignment, also a string or anything else whose length would have changed. An enum keeps its old
> variant. (With several targets, nothing has been emptied yet: [reading
> 20](#20-an-assignment-to-several-places).)

§4.4 allows the old or the new value for each field. We take the old one for all. Nobody has a use
for a mixture. And if something in front gets longer, such as a string, an old field behind it would
have to be moved to be kept. So if an exit can leave the right side, the new value of the other
fields waits elsewhere.

*Today:* `goose` has the new value in the fields that were done, and for an enum the new variant. If
something among them has changed its length, such as a string, the old fields behind it are read
from the wrong place: a number is garbage, and a reference crashes. The IR has no structs yet.

### 18. Limited arrays as a whole

*choice.* Refines [§4.4](../docs/goose_spec.md#44-assignability),
[§5.3](../docs/goose_spec.md#53-limited-arrays-k--).

> * While its new value is computed, a `T[..k]` or `T[..]` still has the old one, and the right side
>   may use it: `a = [a[1], a[0]]` ([reading
>   16](#16-the-old-value-stays-until-the-new-one-is-complete)).
> * Whatever writes a limited array over an old one, also as part of a larger value, writes the new
>   length and the new elements. The places behind the new length keep what they had. So a reference
>   from before still reads a value of its type. This does not go for an array that was not there
>   before, such as a field of an enum that gets another variant, or one that moves because
>   something in front of it, such as a string, changes its length. And if a call gives the new
>   contents of an array, a link in them can lead behind the length of a limited array in one of the
>   elements. Such a place gets what the call has written to it, and only keeps what it had if the
>   call has written nothing.
> * A `T[..]` that is written `[..n]` has the capacity `n`. One that is made from a `T[..]`, by
>   `copy`, as a result, argument, element or field, has the same capacity as that. If it is made
>   from anything else, its length is its capacity. An assignment to the array itself never changes
>   the capacity. If it is a field of a value with an open end, and that is assigned as a whole, it
>   is a new array with a capacity of its own.
> * For the last two points, elements *can have links into their array* if one of them can hold a
>   link to an element, to a part of one or to a byte of one. A link `in pool` is none of these.
> * A function that gives a `T[>..]` may have removed elements of it, and a link in it can still
>   lead to one of them. No other kind has a place for that. So if the elements can have links into
>   their array, and the function or what it calls may make this array shorter or assign it, it is
>   an error to receive the result as another kind. That goes for a local `T[>..]` that becomes
>   another kind at the `return` itself, too.
> * If the elements of a `T[..]` can have links into their array, it is an error to assign it, as a
>   whole, the result of a call that gives a `T[..]`, also through an `if`, a block or another
>   function. A new one may be made of that result, and gets all places that were ever written.

```goose
fn main() {
    var a: i64[..] = [..10];
    a.push(1);
    var b = copy(a);
    print(b.cap);
    b = [7, 8, 9];
    print(b.cap, " ", b);
}
```
```
10
10 [7, 8, 9]
```

*Why:* "every slot within capacity, once first written, remains a valid value of the element type
forever" (§5.3). With "plain overwrite copy" (§4.4), whatever lies in the other array's unused
places comes along. For references, that is a null which nobody expects.

As for the last point: a link in the result may lead to an element that was removed there, so that
has to come along. But at the same place, a reference from before may still read an element of the
old array. Both cannot be had. §5.3 forbids this for "a limited array of another capacity", and the
capacity of a `T[..]` is only known when the program runs.

What it costs: a struct with a `u8[..32]` in it cannot be copied over another one as a block of
bytes, unless nobody can refer into it, or look at its bytes.

*Today:* `goose` writes over the places behind the length for a `T[..k]`, and crashes if they are
references. The checker accepts what the last two points call errors. Then a link leads to an old
element, or into whatever is behind the array. So the translator has to refuse them. The IR has no
limited arrays yet.

### 19. When a full array notices that it is full

*choice.* Refines [§3.3](../docs/goose_spec.md#33-the-array-family),
[§4.3](../docs/goose_spec.md#43-the-in-place-construction-guarantee).

> The capacity is checked when the new element gets its place. An element that holds links needs its
> place first, also where [reading 16](#16-the-old-value-stays-until-the-new-one-is-complete) has it
> built elsewhere. So a `push` of one to a full array fails before anything of its argument is
> evaluated. Every other element is evaluated first, also one that is nothing but a link of a fixed
> width. That happens even if the array is full, and may make room. An `append` checks once: when
> all that it adds has been evaluated, or, if that is a literal of links or of elements that hold
> some, before the first of them. A `resize` evaluates its arguments first.

*Why:* there is no place to build an element in if the array is full, and §4.3 wants to know that it
fits "before writing outside its available slots".

*Today:* `goose` does this. The IR has no limited arrays yet.

### 39. Which slot of a pool is taken

*gap.* Refines [§5.4](../docs/goose_spec.md#54-reusable-arrays-safe-allocation-escape-hatch).

> `alloc_index` and `alloc_ref` take the slot that was freed last. An element that holds links gets
> its slot before anything of it is evaluated, so never one that is freed meanwhile. Every other
> element is evaluated first, also one that is nothing but a link of a fixed width.
>
> If an exit leaves the element, a freed slot that it had been given does not become free again, and
> keeps its old element. Nor is anything taken back that the element itself has done, such as a
> `free`. A new slot at the end only belongs to the pool when its element is complete.

*Why:* a program sees the number of the slot. [A test](../test/storage/alloc_half_built.goose) wants
the slot to be taken first.

*Today:* `goose` does it, but writes the new element over the old one field by field, so after an
exit the slot has some of both ([reading
16](#16-the-old-value-stays-until-the-new-one-is-complete)). The IR has no pools yet.

### 20. An assignment to several places

*choice.* Refines [§4.3](../docs/goose_spec.md#43-the-in-place-construction-guarantee),
[§7.1](../docs/goose_spec.md#71-declarations-and-generics),
[§7.3](../docs/goose_spec.md#73-return-values-and-result-placement).

> In `x, y = f();`, the call is done first, with its arguments and `defer`s. No target gets a result
> before that, and none does if an exit leaves the call. A result that is a reference is read as
> soon as the call is over. If a target is a reference, the value is stored in what that refers to,
> as with any `=`.
>
> Then comes one target after the other: its indices are evaluated and checked, and it gets its
> result, before anything of the next target is evaluated. The results are values of their own, even
> if two targets are the same place. If the contents of a returned slice are stored in an array,
> they are read then.

With one target it is the other way round: `a[g()] = f()` finds its place first (§2), and `xs = f()`
empties `xs` before `f` runs (§4.4).

```goose
fn two(n: i64) -> i64[>..], i64 { return [n, 8], 2; }
fn main() {
    var xs: i64[>..] = [1, 2, 3];
    var k = [0, 0, 0];
    xs, k[xs.len] = two(xs.len);
    print(xs, " ", k);
}
```
```
[3, 8] [0, 0, 2]
```

*Why:* §7.1 says that "the call runs first, then each target is assigned its result in order". What
it says in brackets, that a result is built at its target, is only possible where nobody can tell:
here, the second target is only known when the first has its result. Results with links do not come
up here: the checker refuses them, unless the links are `in pool`.

*Today:* both do it.

### 21. Each variable has an address of its own

*gap.* Refines [§3.8](../docs/goose_spec.md#38-references),
[§4.1](../docs/goose_spec.md#41-everything-is-a-value-passing-by-size-class).

> Each time a declaration is executed, its variable gets a place that no other variable has until
> the end of its block. Parameters that are taken by value, constants, and variables without any
> bytes are variables, too. Two of them may only share storage where nobody can tell: by what is
> stored in them, by `.==`, by `==` of values that hold references, or slices that are not empty
> ([reading 22](#22-the-same-text-is-in-the-same-place)), by `index_of` and `range_index`, or in a C
> function that gets references or slices.
>
> This is about the variable itself. What two references or slices lead to can be the same.

*Today:* both do it, except that `goose` sometimes hands over the caller's own array for a large
parameter.

### 22. The same text is in the same place

*gap.* Refines [§3.7](../docs/goose_spec.md#37-strings),
[§4.5](../docs/goose_spec.md#45-equality-and-comparison).

> All string literals of a program with the same bytes are the same storage, however they are
> written, and so are constants that are slices of one. A constant that is an array has storage of
> its own. Literals with different bytes are different storage, even if one ends like the other.
> What `src_file()` gives, and the names that `fields` and `variants` give, count as literals. What
> `embed_file` gives is the same storage for all files with the same bytes, but never that of a
> literal.
>
> The empty slices that the type's own default gives are all the same. (A default that is declared
> for a field gives what it says.) Whether one of those is the same as another empty slice, or an
> empty slice of one array as one of another, is not specified. But it does not change while the
> program runs.

```goose
struct Key { name: const u8[:], n: i64 }
fn main() {
    let line = "x sub y";
    print(Key { "sub", 2 } == Key { "sub", 2 });
    print(Key { "sub", 2 } == Key { line[2..5], 2 });
    print(Key { .. } == Key { .. });
}
```
```
true
false
true
```

*Why:* a slice in a struct is compared by its address (§4.5), so programs see this. It should not
depend on how a linker puts texts together. To compare the text, compare the field itself.

*Today:* both do it.

### 23. `index_of` gives the number of a place

*choice.* Refines [§3.3](../docs/goose_spec.md#33-the-array-family).

> `a.index_of(r)` is the number of the place that `r` refers to. It is below `a.len` unless the
> element there has been removed. So a bounds check may not be left out only because the number came
> from `index_of`, unless `a` never gets shorter.
>
> `index_of` with a message, and `range_index` of a slice that is not empty, check against the
> length as it is now. This check may only be left out if it is shown that the elements are below
> that length. That `r` leads into `a` does not show it. For an empty slice, wherever it comes from,
> `range_index` is 0.

```goose
fn main() {
    var a: i64[..4] = [1, 2, 3];
    let r .= a[2];
    a.pop_n(2);
    print(a.index_of(r), " of ", a.len);
}
```
```
2 of 1
```

*Why:* §3.3 says that the result "is in range without a runtime check", and that `range_index` needs
no check where "exact provenance proves containment". To know the array is not enough for that if it
is a limited one, or if a link leads to an element that was removed.

*Today:* `goose` leaves out the check where it knows the array, of `range_index` and of `index_of`
with a message: `a.index_of(r, "no")` gives 2 here as well. The IR has neither yet.

### 24. Bytes that nobody has written

*choice.* Refines [§3.2](../docs/goose_spec.md#32-structs),
[§3.5](../docs/goose_spec.md#35-algebraic-data-types),
[§5.3](../docs/goose_spec.md#53-limited-arrays-k--),
[§12](../docs/goose_spec.md#12-builtins-the-standard-library-and-what-v1-leaves-out).

> `to_bytes` and `bytes_of` also show bytes that hold no value: those of a `pad`, those behind a
> small variant of an enum, and, where a limited array is part of an element, its places that were
> never written. What is in them is not specified. It can be something that was there before, and
> can be different in each build and each run. So values that are equal can give different bytes.
>
> Each of these bytes is some number, and stays the same until something is written there. To read
> it is no mistake.
>
> When a value is copied, assigned or passed, these bytes need not come along. What `to_bytes` and
> `from_bytes` copy are the bytes themselves, all of them.

*Why:* the spec says that nobody can read them, and has two builtins that do.
[implementation.md](../docs/implementation.md) says that "callers must not infer zeroing". With
zeros, `[..n]` would cost as much as writing `n` elements. And if a copy had to have them, a small
struct could not be passed in registers.

*Today:* `goose` does this. The IR has no bytes of values yet. The interpreter may then take any
number for such a byte, and has to keep it. Tests may only compare what is specified.

### 25. Taking room without writing to it

*choice.* Refines [§1.3](../docs/goose_spec.md#13-the-stack-invariant),
[§10.4](../docs/goose_spec.md#104-runtime-environment),
[C.4](../docs/goose_spec.md#c4-guard-pages-and-commit-order).

> If a data stack is full, the program ends with that failure before anything beyond the stack is
> read or written.
>
> Behind each data stack lies a gap: memory that ends the program when it is touched. What is
> written from front to back runs into it, and needs no check. But what is left unwritten can lead
> beyond it. So if a piece as long as the gap or longer is left unwritten, by one operation or by
> several together, it is checked that this stack really has that much room left. That can be less
> than what was reserved for a stack by default. The size is computed so that it cannot overflow.

This goes for what is really written in the end: if an optimizer leaves writes out or changes their
order, it has to look at this again.

*Why:* §9.3 promises that a stack that is full ends the program and never damages memory. §1.3 says
that no check is needed for that, since the gap is hit. But `[..n]` with a large `n` jumps over the
gap.

*Today:* in `goose`, a value behind such an array is written into the elements of another one. The
IR has no limited arrays yet, but a large array of a fixed size that is declared without a value
takes its room in the same way, and in `goose`, what is stored in it can land in another array. The C
from HIR reads one byte of it in each piece as long as the gap, and its last one, and so touches the
gap if there is not enough room.

Both still have one hole. An optimizing C compiler makes a `memset` of many loops that push, and
computes its size as if that could not be too large. With 2^61 pushes of an `i64`, it wraps around to
0: nothing is written, and the length is wrong. A loop that only pushes one value is looked at before
it begins, in both. One that pushes to two arrays is not.

## What is read when

### 26. What a `for` walks

*choice.* Refines [§2](../docs/goose_spec.md#2-lexical-structure-and-syntax-style),
[§6.5](../docs/goose_spec.md#65-for).

> The sequence of a `for`, such as `r[f()].items`, is evaluated once before the loop, with all its
> checks, and each index keeps the value that it got. Before each iteration, the first included, the
> references and slices on the way to the sequence are loaded again, and so is the sequence itself
> if it is a slice. The same indices are checked against what is there now.
>
> To find out that nothing is left, the loop goes the same way once more after the last iteration,
> with the same checks, and can fail there. Only for a `T[k]` it does not, since its type says how
> many elements there are.
>
> Only storage that the loop names is loaded again. The value of an `if`, a `match` or a block, the
> result of a call, and a slice that is taken in the head itself, such as `s[..]`, are taken once.
> If that is a slice, the loop goes on over what it showed. If a call gives a reference, that stays
> the same, but slices and references behind it are loaded again.
>
> An array that can change its length is asked for it before each iteration, a limited one as well.
> A slice does not get longer or shorter with the array behind it. But if another slice is stored in
> its place, the loop goes on in that one, at the next index and up to its length.

<!-- fragment -->
```goose
fn main() {
    let a = [1, 2]; let b = [5, 6];
    let t = [a]; let u = [b];
    var s = t[..];
    fn first() -> i64 { s = u[..]; return 0; }
    for x in s[first()] { print(x); }           // 5 and 6
    s = t[..];
    for x in s[0] { print(x); s = u[..]; }      // 1 and 6
}
```

*Why:* "loaded again on every iteration" (§6.5), so on the first as well. Going the way once more at
the end is no iteration, but without it, the length is not known.

*Today:* `goose` prints 1 and 2 both times. If `s` is a reference to the array (`var s .= t;`, and
`s .= u;` in the loop), the second loop prints 1 and 6, but still 1 and 2 with `-O0` if the index is
a call. `goose` also loads a slice variable again that a block gives, as in `for x in { s }`, and
with `-O2` sometimes one that a call or an `if` gives. If the loop goes over an element of a limited
array that is a local variable, as in `for x in rows[1]`, and the body makes `rows` shorter, `goose`
does not check the index again and goes on. The IR does it as it says here, but goes the way once
more for a `T[k]` as well, and can fail there. That has to be changed.

### 27. When `==` reads its operands

*choice.* Refines [§2](../docs/goose_spec.md#2-lexical-structure-and-syntax-style),
[§4.5](../docs/goose_spec.md#45-equality-and-comparison).

> A number, a `bool`, an optional, or a struct, enum or variant that has a fixed size and holds no
> links is read when its turn comes. So is a `T[k]` or a `T[..k]` without links, if the other side
> has the same type. A value whose links are all `in pool` counts as one without links here, since
> it can be copied (§3.9).
>
> Everything else is only viewed: what is in it is read when both sides are there. But where an
> operand lies is settled when its turn comes, and so is its length, if it is itself an array or
> slice. A reference that is not optional counts as what it refers to.

```goose
fn main() {
    var a: i64[>..] = [1];
    print(a == (block { a.push(2); [1, 2] }));
    print(a == (block { a[0] = 9; [9, 2] }));
    var b = [1, 2];
    print(b == (block { b[0] = 9; [1, 2] }));
}
```
```
false
true
true
```

*Why:* what has a fixed size is copied, and nothing else is without `copy` (§4.1). A value with
other links cannot be copied at all. Two arrays of different kinds are compared "as slices" (§4.5),
so two of the same kind without a fixed size should be no different.

*Today:* `goose` does it, except for two `T[..]` of the same type, or two `T[..k]` of the same type
with links: there it takes both lengths when both sides are there. The IR does it for what it has.

## Text and floats

### 28. What an overload of `format` finds

*exception* to [§5.1](../docs/goose_spec.md#51-grow-only-). Refines
[§3.7](../docs/goose_spec.md#37-strings).

> `print` and `str` begin with an empty text. An overload of `format` that is called for an
> argument, or for a part of one, gets that text as its `out`, with all that has been written of the
> line or string so far.
>
> `format` to a `u8[>..]` hands over that array, with all that was in it before. For any other
> target, each argument in which an overload is called is written into a text of its own, which
> begins empty and is added to the target when the argument is done. If an exit leaves the argument,
> nothing of it is added.

<!-- fragment -->
```goose
struct P { v: i64 }
fn format(out: u8[>..]&, p: P) { format(out, out.len); }
fn main() {
    print("ab", P { 1 });
    print(str("ab", P { 1 }));
    var l: u8[..32] = "";
    format(l, "ab", [P { 1 }, P { 2 }, P { 3 }]);
    print(l);
}
```

This prints `ab2` twice, and then `ab[1, 4, 7]`.

*Why:* "so a type can choose its own text once for all three builtins" (§3.7). It should not give
another text in `str` than in `print`. §5.1 says of every `format` that "that receiver is the
overload call's builder". But an overload takes a `u8[>..]&`, and a target of another kind cannot be
one.

*Today:* in `goose`, the second line is `ab0`. The rest is as it says here. The IR has no overloads
yet.

### 29. The text of a value, to the character

*gap.* Refines [§3.7](../docs/goose_spec.md#37-strings). It is what
[implementation.md](../docs/implementation.md) calls text compatibility, with some things added.

> * **Floats.** The fewest digits that read back as the same value of its type. Of those, the ones
>   nearest to it, and if two are equally near, the one that ends in an even digit. Let `e` be the
>   exponent of the first digit. If `e` is below -4, or at least 15 and at least the number of
>   digits, it is written as `1.5e+20`: a point only if there is more than one digit, then a sign
>   and at least two digits of exponent. Otherwise it is written out, with `.0` after a whole
>   number.
> * **Strings in other values** are in quotes, with `\"`, `\\`, `\n`, `\r` and `\t`. All other bytes
>   are written as they are.
> * **Names.** A struct has its full name, with namespace and type arguments: `geo::Box<i64> { 1 }`.
>   A variant with fields has its own name only, `Circle { 1.5 }`, and one without has that of the
>   enum in front, `Shape.Dot`, both without namespace and type arguments.
> * **Parts.** The fields of a struct or variant are separated by `, ` and stand between `{ ` and
>   ` }`. If a struct has none, both are still written: `E {  }`. A variant without fields has no
>   braces, also if it was declared as `Dot { }`. A `pad` is not written, but a variant that has
>   only one still counts as one with fields: `Gap {  }`. The fields of a coroutine's frame are its
>   parameters, wherever its body stands: `g { 3 }`. The elements of an array or slice are separated
>   in the same way, between `[` and `]`: `[1, 2]`, `[]`.

*Today:* `goose` does it. The IR does it for what it has.

### 30. Floats that are no numbers

*gap.* Refines [§3.1](../docs/goose_spec.md#31-scalars),
[§6.2](../docs/goose_spec.md#62-integer-semantics), [§6.3](../docs/goose_spec.md#63-conversions).

> * "Division/modulo by zero: aborts always" (§6.2) is about integers. Floats divide as IEEE says,
>   and `%` is C's `fmod`: `1.0 / 0.0` is `inf`, and `1.0 % 0.0` is `nan`.
> * An infinity becomes the integer 0, like a NaN. In a debug build, `as` fails for both.
> * `+`, `-`, `*`, `/`, `sqrt` and conversions to a float are rounded to the nearest value, and to
>   the even one if two are equally near. Every backend gives the same bits, also for very small
>   numbers and for the sign of a zero. A `*` and a `+` are never made one operation, except by
>   `mul_add` (§7.12).
> * Which NaN an operation gives, its sign and its other bits, is not specified, not even for `-x`
>   of a NaN. But loading, storing, copying, passing and returning a float keep all its bits.

*Today:* `goose` does it. The IR has no floats yet.

### 31. Float constants

*choice.* Refines [§6.3](../docs/goose_spec.md#63-conversions).

> "Full precision" is that of an `f64`. An operation on constants without a type, with a float among
> them, is computed as an `f64`, and rounded each time. One with two integers stays an operation on
> integers, also within a float expression. If the whole becomes an `f32`, it is rounded once more.
>
> The name of a `let` or `const` without a written type is such a constant, too, if its value is
> one: for a float also that of a local, for an integer only that of a global (§3.1). So with the
> locals `let big = 16777216.0; let one = 1.0;`, `let x: f32 = big + one + one;` is 16777218.0.
>
> A constant that has a type, from its declaration or an `as`, is a value of that type like any
> other: with `const K: f32`, `K + 1.0` is an addition of `f32`s. And if an optimizer finds out the
> value of an operand, the operation is still computed in the type that it has in the program.

So `0.1 + 0.2` is 0.30000000000000004, `7 / 2 * 1.0` is 3.0, and
`(16777216.0 as f32) + 1.0 - 16777216.0` is 0.0, not 1.0.

*Why:* it is the same as with variables, and [a test](../test/runtime/float_text_digits.goose) wants
it.

*Today:* `goose` does it. The IR has no floats yet.

### 32. A sum of floats in a marked loop

*gap.* Refines [§11.3](../docs/goose_spec.md#113-parallel-loops-simd-for-par-for-par-simd-for).

> A loop with `n` iterations has as many blocks as iterations, but no more than 256. Each lane and
> each block begins with a fixed value: 0.0 for `+=` and `-=`, 1.0 for `*=`, infinity for `min` and
> minus infinity for `max`. It counts like any other value, so a sum of nothing but -0.0 is 0.0.
> What one iteration adds goes into its lane one after the other, in the order of the program. All
> 16 lanes are put together, also those that got nothing. With `-=`, each lane subtracts, and what
> the lanes and blocks give is added. If the loop has no iterations, the variable stays as it is.
>
> If a marked loop within another one changes a variable from outside both, it makes its own total
> that way. This is then one thing that goes into the lane of the outer iteration: it is added for
> `+=` and `-=`, multiplied for `*=`, and compared for `min` and `max`. If the inner loop has no
> iterations, nothing goes in. A variable that is declared in the body of the outer loop, or in a
> function that is called there, gets the blocks of the inner loop one after the other, as with any
> loop.

*Why:* the first part is in implementation.md. The second is what §11.3 says: "an inner total being
a term of the outer one".

*Today:* `goose` does the first. For the second, it puts each block of the inner loop into the lane
of the outer iteration by itself. The IR has no floats yet. A plain loop gives another sum, so such
loops are not covered until this is there.

## Whole programs and coroutines

### 33. The order in which globals start

*gap.* Refines [§11.1](../docs/goose_spec.md#111-modules-and-globals).

> Before the globals of a file come those of the files that it imports, in the order of its `import`
> lines, and so on from there. Each file comes once. If files import each other in a circle, the
> `import` that leads back to a file that has begun is passed over. All globals get their values,
> also in a file of which nothing is used.

*Today:* `goose` does it. The IR has no globals yet, only constants. When it has them, a function in
HIR fills them, in the order that the checker has.

### 34. `goose_exit` while Goose runs

*choice.* Refines [§7.11](../docs/goose_spec.md#711-exporting-goose-functions-to-c).

> C may not call `goose_exit` while any Goose code of the program is running: `main`, an exported
> function, or what fills a global. That is a failure, not only while a worker runs.

*Why:* C may not call an exported function from there either, since the stacks are in use.
`goose_exit` would give them back.

*Today:* with `goose`, the program crashes when the Goose code next uses a data stack, for a `print`
for example. While a global is being filled, `goose_exit` does nothing. The C from the IR alone will
have a `goose_exit` of its own.

### 35. What `resume` gives at the end

*gap.* Refines [§7.16](../docs/goose_spec.md#716-coro-fn-coroutines-experimental).

> When a `resume` comes to the end of the body, the value beside `false` is zero: numbers are 0,
> `bool`s are `false`, limited arrays and slices are empty, optionals are null, and an enum is its
> first variant. That goes for a `uN in? a` as well, though its null is the highest value and not 0
> ([§3.11](../docs/goose_spec.md#311-index-and-bound-types)). A struct or a `T[k]` has zero in each
> field or element. The frame of another coroutine stands at its start, with zero in each parameter.
> An optional index is null there too, in a field, an element or a parameter. Defaults that are
> declared do not count.
>
> If zero is no value of the type that is yielded, because it would be a null in a reference that is
> not optional, or a 0 in an index type whose array can be empty, it is an error to `resume` the
> coroutine, unless its body cannot come to its end. Another coroutine may call it, since nobody
> gets a value at its end then. Of an enum, only the first variant counts, and what a limited array
> could hold does not. The coroutine can yield the optional one, `T&?` or `uN in? a`.
>
> A body cannot come to its end if no way leads there, by the rules of
> [§7.3](../docs/goose_spec.md#73-return-values-and-result-placement) for a function that never
> comes back, where the program goes on behind each `yield`. A `loop` without a `break` is such a
> body if there is no `return` in it.

*Why:* a `T&` is never null. Today it is one here. In the usual loop, `let x, more = resume(g);`
with `yield i64&`, the program crashes when the coroutine is finished, before it can look at `more`.
The other way would be a reference that may not be used as long as nobody has looked at `more`.
Goose has a type for that: `T&?`.

*Today:* the checker accepts it, so the translator has to refuse it. That also hits programs that
work, for example with a struct that holds a reference, since they never use the value. No test and
no sample of Goose does this. For a `uN in? a`, `goose` gives 0 and not null, and a test takes that
for an index. If `a` is an empty `T[>..]`, `if x { a[x] }` reaches outside of it: the check is left
out, since the type promises an index.

### 36. The frame of a coroutine is fixed before optimizing

*gap.* Refines [§7.16](../docs/goose_spec.md#716-coro-fn-coroutines-experimental).

> What a frame keeps, where in it, and which number stands for which `yield`, is settled by the
> program as it was checked, before anything is optimized. Each local that is kept has a place of
> its own. All bytes of that are zero at first. Then it has what was stored last, even if nobody can
> read it any more.
>
> So no optimization changes what `==`, `to_bytes` and `bytes_of` find in a frame. For the values in
> it, the usual rules hold, with what they leave open: which empty slices are the same ([reading
> 22](#22-the-same-text-is-in-the-same-place)), bytes that hold no value ([reading
> 24](#24-bytes-that-nobody-has-written)), and NaNs ([reading 30](#30-floats-that-are-no-numbers)).

*Today:* in `goose`, the number of a `yield` depends on whether one before it was removed. The IR
has no coroutines yet. This rules out the shared places that
[coroutines.md](../docs/design/coroutines.md) keeps for later (4.12, "Overlap").

### 40. A copy of a coroutine that is running

*gap.* Refines [§7.16](../docs/goose_spec.md#716-coro-fn-coroutines-experimental).

> The body of a coroutine works on variables of its own, and not on the frame. While it runs, the
> frame has what was stored there at the last `yield`, or at the start, and what others have written
> to it since. A copy that is made meanwhile has just that, and goes on from the last `yield`.
>
> At the next `yield`, the `var` parameters are stored in the frame, and those locals that are named
> after it. When the body ends, the `var` parameters and the results are stored, but no locals
> (§7.16). What others have written to a `var` parameter meanwhile is lost then.

```goose
coro fn count(var n: i64) yield i64 {
    yield n;
    n += 10;
    look();
    yield n;
}
var g: count = count { 1 };
fn look() {
    let c = copy(g);
    print("in the copy: ", c.n);
}
fn main() {
    let a, more = resume(g);
    let b, again = resume(g);
    print(b, " ", g.n);
}
```
```
in the copy: 1
11 11
```

*Why:* the design of coroutines says so for the position
([coroutines.md](../docs/design/coroutines.md), 4.10), and a copy with an old position and new
variables would be of no use. A backend that keeps the variables in the frame all the time has to
see to this.

*Today:* `goose` does it. The IR has no coroutines yet.

### 37. Three failures that the list leaves out

*gap.* Refines [§9.3](../docs/goose_spec.md#93-what-the-runtime-still-checks).

> `resize(n)` without a value fails if `n` is above the length, and for that reason even if it is
> above the capacity as well. `[..n]` fails if `n` is negative, or more than a `u32` can hold, since
> that is where the array keeps its capacity. In general, the list in §9.3 is not complete: whatever
> another section says aborts is a failure like those.

*Today:* both do it, as far as they have it.

## Settled already, but easy to miss

Here the spec does have the answer, or a test of Goose has, but not where one looks for it.

| Question | Answer | Where |
|---|---|---|
| Where do the links lead of a value that an exit moves into its place? | To what the program said. They are written, and checked for their distance, for the place where the value ends up. | §4.2, [§4.3](../docs/goose_spec.md#43-the-in-place-construction-guarantee): "reference targets … must remain the same" |
| A `return … from` brings a value to the place where a local has been built. What does a `defer` in a called function, which has the local by reference, see of it? | The local as it was. The value is moved over it after the `defer`s. | [§6.6](../docs/goose_spec.md#66-defer): "it reads variables as they are then" |
| May a `defer` change a local of a fixed size that is returned? | Yes, and the caller does not see it. The rule against it is for locals without a fixed size. | [defer_exits](../test/codegen/defer_exits.goose) |
| What does `F()` give if the passed block is `{ xs }`, for an array without a fixed size? | A copy, though nobody has written `copy`. A named function without a written result type gives the array itself. | [§4.1](../docs/goose_spec.md#41-everything-is-a-value-passing-by-size-class), [§7.6](../docs/goose_spec.md#76-static-function-values) |
| What is left of a `format` to a `u8[>..]` that an exit leaves halfway? | What was written before. `print` has written nothing then. | [§7.8](../docs/goose_spec.md#78-recursion): "its text goes into the storage it is given" |
| If an overload changes a later field of the struct that is printed? | The new value is printed, so a struct cannot be loaded as a whole first. Only the payload of an enum of a fixed size is printed from a copy. | [render_fixed_payload_copies](../test/codegen/render_fixed_payload_copies.goose), [§3.7](../docs/goose_spec.md#37-strings): "from a copy taken once its tag is read" |
| Does `1.5 as i64` fail in a debug build? | Yes: "abort on value change". | [§6.3](../docs/goose_spec.md#63-conversions) |
| Can a frame be given to `to_bytes`? | Only in an array, like any struct. | [§12](../docs/goose_spec.md#12-builtins-the-standard-library-and-what-v1-leaves-out) |
| Does a variable count as "still used" if only its name comes again? | Yes, even if that is another variable. The checker decides that before there is any HIR. | [§5.1](../docs/goose_spec.md#51-grow-only-): "It goes by name" |

## Not decided yet

Nothing needs these before the step that brings them.

* **What a `defer` writes to a `var` parameter of a coroutine that ends**: whether the frame's owner
  sees it. Today they do only if the `defer` is in an inner block that is left without a `return`.
  With coroutines.
* **`return … from` out of a coroutine.** The checker refuses it, and §7.16 can be read as allowing
  it. If it is ever allowed, somebody has to say where the frame is afterwards. With coroutines.
* **Threads that start while globals are being filled.** §11.2 says that all globals are there
  before any worker is. §11.1 lets what fills a global call any function. With threads.
* **What a `qpoll` or a timed `qget` that finds nothing gives for a `uN in? a`.** §4.2 and §11.2 say
  all zeros. That is an index and not null, and for a `T[0]` it is neither. §4.2 also says that this
  is the default value, but for defaults that are declared, and here the default is null. Today it
  is 0. With threads.
* **What our analysis of bounds can show**, for reading 15. With that analysis.
* **More data stacks than we can number**, for reading 15. With threads.
