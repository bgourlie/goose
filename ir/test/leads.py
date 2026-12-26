"""Tests where references may lead, as `goose-ir leads` finds it:

    python ir/test/leads.py --goose-ir build/ir/goose-ir [--random N] [--seed SEED]

Each of EXAMPLES has the answers in it, after `//!`: where the result of an operation
leads, `in` and the storage that it is to, or `over` and that of the elements. In HIR they
are in the operation's line, and in a program they come after the operation, which is one
of that line, without its result. All that may be the same storage is given, where the function begins.

Then everything that can be run is run with --leads, which compares each reference and
each access with the answers. It has to end as it does without that: the programs of
runs.py, failures.py, and WRONG in run.py, those in goose/, programs/ and covered.txt, and
random ones, of randoms.py and leading.py (N each, 300 if nothing is said). A module that
C can call, or that lacks a body, is not covered. Only what the
checker's roots have wrong ends otherwise. `mistake: … which was not found` is a target that the
analysis has missed.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import failures
import leading
import randoms
import runs
from run import WRONG

ROOT, HERE = Path(__file__).resolve().parents[2], Path(__file__).resolve().parent
STDLIB = ["--stdlib", str(ROOT / "stdlib")]

# What it is about, and the program.
EXAMPLES = [
    ("a loop that points a reference elsewhere", """
fn main() {
    var a = [1, 2]; var b = [3, 4];
    var r .= a[0];
    print(r); //! load @r: @a
    for i in 0..3 {
        print(r); //! load @r: @a, @b; load %v.*: in @a, @b
        r .= b[1];
        print(r); //! load @r: @b; load %v.*: in @b
    }
    print(r); //! load @r: @a, @b
}"""),
    ("a loop that goes on early", """
fn main() {
    let a = [1]; let b = [2]; let c = [3];
    var r .= a[0];
    for i in 0..3 {
        print(r); //! load @r: @a, @b
        if i == 0 { r .= b[0]; continue; }
        r .= a[0];
        if i == 2 { r .= c[0]; break; }
    }
    print(r); //! load @r: @a, @b, @c
}"""),
    ("a reference that has no value at first", """
fn main() {
    let a = [1, 2]; let b = [3];
    let r: i64&;
    if a.len > 1 { r .= a[0]; } else { r .= b[0]; }
    print(r); //! load @r: @a, @b
}"""),
    ("a value that was read before its variable changes", """
fn both(x: i64[:], y: i64[:]) {
    print(x, y);
}
fn main() {
    let a = [1, 2]; let b = [3, 4];
    var s = a[..];
    fn next() -> i64[:] { s = b[..]; return s; } //! load @s: @b
    both(s, next()); //! load @s: @a; call main.next() with @s, @b: @b
    print(s); //! load @s: @b
}"""),
    ("a defer sees what is so at each exit, not where it is written", """
fn main() {
    var a: i64[>..] = [1]; var b: i64[>..] = [2]; var c: i64[>..] = [3]; var d: i64[>..] = [4];
    fn f(x: bool) {
        var r .= a;
        defer r.push(5); //! load @r: @b, @c; push %v.*, 5:i64: in @b, @c
        if x { r .= b; return; }
        r .= c;
        print(r); //! load @r: @c
        if a.len > 5 { r .= d; abort("no"); }
    }
    fn g(x: bool) {
        var s = a[..];
        defer for v in s { print(v); } //! for %v in @s: over @a, @b
        if x { s = b[..]; return; }
    }
    f(true);
    f(false);
    g(true);
    g(false);
}"""),
    ("what is returned is complete before the defers run, but not what it leads to", """
fn main() {
    let a = [1]; let b = [2];
    var s = a[..];
    fn kept() -> i64[:] { defer s = b[..]; return s; } //! load @s: *@s
    fn seen() -> i64[:]& { defer s = a[..]; return s; } //! ref @s: @s
    let t = kept(); //! call main.kept() with @s, @b: @a
    let u = seen(); //! call main.seen() with @s, @a: @s; load %v.*: in @s; load %v.*: @a
    print(t, u);
}"""),
    ("a way out through two functions, each with its defers", """
fn main() {
    let a = [1]; let b = [2]; let c = [3]; let d = [4];
    var s = a[..];
    fn outer(leave: bool) { //! @c may be *@s; @d may be *@s
        defer print(s); //! load @s: @c, @d
        fn middle() { //! @c may be *@s
            defer { let t = s; print(t); s = c[..]; } //! load @s: @b, *@s
            fn inner() { if leave { s = b[..]; return from outer; } }
            inner();
            print(s); //! load @s: *@s
        }
        middle();
        print(s); //! load @s: @c
        s = d[..];
    }
    outer(true);
    print(s); //! load @s: @c, @d
    outer(false);
}"""),
    ("a function that is called for several arrays keeps them apart", """
fn pick(p: i64[>..]&, q: i64[>..]&, first: bool) -> i64[>..]& {
    if first { return p; }
    return q;
}
fn main() {
    var a: i64[>..] = [1]; var b: i64[>..] = [2]; var c: i64[>..] = [3]; var d: i64[>..] = [4];
    let r .= pick(a, b, true); //! call pick(%v, %v, true): @a, @b
    let s .= pick(c, d, false); //! call pick(%v, %v, false): @c, @d
    r.push(1); //! push %v.*, 1:i64: in @a, @b
    s.push(2); //! push %v.*, 2:i64: in @c, @d
    print(a, b, c, d);
}"""),
    ("two parameters that are the same array in one call", """
fn third(p: i64[>..]&, q: i64[>..]&) { //! *%p may be *%q
    p.push(1); //! push %p.*, 1:i64: in *%p
    q.push(2); //! push %q.*, 2:i64: in *%q
}
fn second(h: i64[>..]&[1], q: i64[>..]&) { //! *%h may be *%q
    third(h[0], q);
}
fn main() {
    var a: i64[>..] = [0];
    fn nested(x: i64[>..]&) { let h: i64[>..]&[1] = [x]; second(h, a); } //! @a may be *%x
    nested(a);
    print(a);
}"""),
    ("a function that calls itself has an array of its own each time", """
recursive fn f(n: i64, up: i64[:]) {
    var own = [n];
    up[0] = 5; //! store %up[0:i64 < %v], 5:i64: in *%up
    own[0] = 6;
    if n > 0 { f(n - 1, own[..]); } //! slice @own, 0:i64, 1:i64, 1:i64: @own
}
fn main() {
    var a = [1];
    f(3, a[..]);
    print(a);
}"""),
    ("text", """
fn same(s: u8[:]) -> u8[:] {
    return s;
}
fn two(s: u8[:], t: u8[:]) {
    print(s, t);
}
fn main() {
    two("abc", "abc");
    let a: u8[>..] = [97];
    let s = same("abc"); //! text "abc": text; call same(%v): text
    let t = same(a[..]); //! call same(%v): @a
    print(s, t);
}"""),

    # HIR, for what no program of Goose shows, or only by chance.
    ("a call changes a variable that a parameter may lead to", """
fn main() {
    local @a: i64[2] build init @a as $a { write $a, 1:i64 write $a, 2:i64 }
    local @b: i64[2] build init @b as $b { write $b, 3:i64 write $b, 4:i64 }
    local @s: i64[:]
    %a = slice @a, 0:i64, 2:i64, 2:i64
    store @s, %a
    %s = ref @s
    call f(%s) with @s, @b !1
    return
}
fn f(%p: i64[:]&) with @s: i64[:], @b: i64[2] { //! @s may be *%p; **%p may be *@s
    %before = load %p.* //! **%p; in *%p
    call g() with @s, @b !1
    %after = load %p.* //! @b, **%p; in *%p
    %s = load @s //! @b
    return
}
fn g() with @s: i64[:], @b: i64[2] {
    %b = slice @b, 0:i64, 2:i64, 2:i64
    store @s, %b
    return
}
"""),
    ("a call changes what a parameter leads to, which may be a variable", """
fn main() {
    local @a: i64[2] build init @a as $a { write $a, 1:i64 write $a, 2:i64 }
    local @b: i64[2] build init @b as $b { write $b, 3:i64 write $b, 4:i64 }
    local @s: i64[:]
    %a = slice @a, 0:i64, 2:i64, 2:i64
    store @s, %a
    %s = ref @s
    call f(%s) with @s, @b !1
    return
}
fn f(%p: i64[:]&) with @s: i64[:], @b: i64[2] { //! @s may be *%p; **%p may be *@s
    %before = load @s //! *@s
    call g(%p) with @b !1
    %after = load @s //! @b, *@s
    %p2 = load %p.* //! @b, **%p; in *%p
    return
}
fn g(%p: i64[:]&) with @b: i64[2] {
    %b = slice @b, 0:i64, 2:i64, 2:i64
    store %p.*, %b //! in *%p
    return
}
"""),
    ("only what a function adds goes to each array that it may add to", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    local @z: i64 store @z, 3:i64
    %x = ref @x
    %y = ref @y
    %z = ref @z
    local @a: i64&[>..] build init @a as $a { write $a, %x }
    local @b: i64&[>..] build init @b as $b { write $b, %y }
    %pa = ref @a
    %pb = ref @b
    %p = if true -> i64&[>..]& { //! @a, @b
        produce %pa
    } else {
        produce %pb
    }
    %r = call read(%p) !1 //! @x, @y
    %a1 = load @a[0:i64 < 1:i64] //! @x
    %b1 = load @b[0:i64 < 1:i64] //! @y
    call add(%p, %z) !1
    %a2 = load @a[1:i64 < 2:i64] //! @x, @z
    %b2 = load @b[0:i64 < 1:i64] //! @y, @z
    return
}
fn read(%p: i64&[>..]&) -> i64& {
    %v = load %p.*[0:i64 < 1:i64] //! **%p; in *%p
    return %v
}
fn add(%p: i64&[>..]&, %v: i64&) {
    call more(%p, %v) !1
    return
}
fn more(%p: i64&[>..]&, %v: i64&) {
    push %p.*, %v //! in *%p
    return
}
"""),
    ("a return in a return, which gives up what the outer one has built", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    local @a: i64&[>..]
    build init @a as $a {
        %r = call f() with @x, @y into $a !1 //! @y
    }
    %e = load @a[0:i64 < 1:i64] //! @x
    return
}
fn f() with @x: i64, @y: i64 -> i64&[>..], i64& {
    return {
        build result 0 as $r { %y = ref @y write $r, %y }
        return {
            build result 0 as $r2 { %x = ref @x write $r2, %x }
            %z = ref @y
            produce %z
        }
    }
}
"""),
    ("both kinds of result in a return from another function", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    local @z: i64 store @z, 3:i64
    local @a: i64&[>..]
    build init @a as $a {
        %r = call f() with @x, @y, @z into $a !1 //! @x, @z
    }
    %e = load @a[0:i64 < 1:i64] //! @x, @y
    return
}
fn f() with @x: i64, @y: i64, @z: i64 -> i64&, i64&[>..] {
    %x = ref @x
    call g(%x) with @y !1
    return { build result 1 as $r { write $r, %x } %z = ref @z produce %z }
}
fn g(%p: i64&) with @y: i64 {
    if true {
        return from f { build result 1 as $r { %y = ref @y write $r, %y } produce %p }
    } else { }
    return
}
"""),
    ("what is done when a return from another function leaves", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    local @r: i64& %x = ref @x store @r, %x
    local @a: i64[>..]
    build init @a as $a {
        call f() with @r, @y into $a !1
    }
    %r = load @r //! @y
    return
}
fn f() with @r: i64&, @y: i64 -> i64[>..] {
    call g() with @r, @y !1
    exit 0:i64
}
mir fn g() with @r: i64&, @y: i64 {
    return from f { build result 0 as $s { } } left { %y = ref @y store @r, %y leave }
}
"""),
    ("an array that is handed over, with what is in it", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    %x = ref @x
    %y = ref @y
    local @a: i64&[>..] build init @a as $a { write $a, %x }
    %old = ref @a
    %r = call f(%y, %old) with @a !1 //! @x, @y
    return
}
fn f(%y: i64&, %old: i64&[>..]&) with own @a: i64&[>..] -> i64& { //! **%old may be *@a
    push @a, %y
    %v = load @a[0:i64 < 1:i64] //! *%y, *@a
    return %v
}
"""),
    ("the elements that a loop goes over, which can change on the way", """
fn main() {
    local @x: i64[2] build init @x as $x { write $x, 1:i64 write $x, 2:i64 }
    local @y: i64[2] build init @y as $y { write $y, 3:i64 write $y, 4:i64 }
    %x = ref @x
    %y = ref @y
    local @a: i64[2]&[1] build init @a as $a { write $a, %x }
    local @b: i64[2]&[1] build init @b as $b { write $b, %y }
    %a = slice @a, 0:i64, 1:i64, 1:i64
    %b = slice @b, 0:i64, 1:i64, 1:i64
    local @s: i64[2]&[:] store @s, %a
    for %r in @s { //! @x, @y; over @a, @b
        store @s, %b
    }
    for %q in %a { //! @x
    }
    local @t: i64[:]
    %t = slice @x, 0:i64, 2:i64, 2:i64
    %u = slice @y, 0:i64, 2:i64, 2:i64
    store @t, %t
    for ref %e in @t { //! @x; over @x
        store %e.*, 5:i64 //! in @x
    }
    for %n in @t { //! over @x, @y
        store @t, %u
    }
    return
}
"""),
    ("what a loop and a block are left with, and a region that is given up", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    %x = ref @x
    %y = ref @y
    local @r: i64& store @r, %x
    %v = loop :l -> i64& { //! @x, @y
        defer { store @r, %x }
        %first = load @r //! @x
        if true { break :l, %first } else { }
        store @r, %y
        %second = load @r //! @y
        break :l, %second
    }
    %left = load @r //! @x
    local @a: i64&[>..] build init @a as $a { write $a, %x }
    block :b {
        build append @a as $s { write $s, %y break :b }
    }
    %e1 = load @a[0:i64 < 1:i64] //! @x
    build append @a as $s2 { write $s2, %y }
    %e2 = load @a[0:i64 < 1:i64] //! @x, @y
    build assign @a as $s3 { write $s3, %y }
    %e3 = load @a[0:i64 < 1:i64] //! @y
    block :c {
        build assign @a as $s4 { write $s4, %y break :c }
    }
    push @a, %x
    %e4 = load @a[0:i64 < 1:i64] //! @x
    truncate @a, 0:i64 !1
    push @a, %y
    %e5 = load @a[0:i64 < 1:i64] //! @y
    truncate @a, 1:i64 !1
    push @a, %x
    %e6 = load @a[1:i64 < 2:i64] //! @x, @y
    return
}
"""),
    ("an array that is stored in parts, and is another one each time", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    %x = ref @x
    %y = ref @y
    count %i = 0:i64, 2:i64 {
        local @a: i64&[1]
        %c = eq %i, 0:i64
        if %c {
            store @a[0:i64 < 1:i64], %x
            %v = load @a[0:i64 < 1:i64] //! @x
        } else {
            store @a[0:i64 < 1:i64], %y
            %w = load @a[0:i64 < 1:i64] //! @y
        }
        build init @a as $a { write $a, %x }
        %z = load @a[0:i64 < 1:i64] //! @x
    }
    return
}
"""),
    ("what a function does to what it is handed, by what it calls too, though that never returns", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @z: i64 store @z, 0:i64
    local @a: i64[>..] build init @a as $a { write $a, 4:i64 }
    local @b: i64[>..] build init @b as $b { write $b, 5:i64 }
    local @c: i64[1] build init @c as $c { write $c, 6:i64 }
    local @s: i64[:]
    %c = slice @c, 0:i64, 1:i64, 1:i64
    store @s, %c
    %x = ref @x
    %a = ref @a
    %b = ref @b
    %s = ref @s
    call f(3:i64, %x, %a, %b, %s) with @z !1
    return
}
fn f(%n: i64, %x: i64&, %a: i64[>..]&, %b: i64[>..]&, %s: i64[:]&) with @z: i64 { //! does r to @z; does r to *%x; does + to *%a; does - to *%b; does r to *%s; does rw to **%s
    for %e in %s.* { //! in *%s; over **%s
    }
    %v = load %x.*
    push %a.*, %v
    call g(%n, %b, %s) with @z !1
    return
}
fn g(%n: i64, %b: i64[>..]&, %s: i64[:]&) with @z: i64 { //! does r to @z; does - to *%b; does r to *%s; does w to **%s
    %more = gt %n, 0:i64
    if %more {
        %less = sub %n, 1:i64 !1
        truncate %b.*, 0:i64
        call g(%less, %b, %s) with @z !1
        return
    } else { }
    %s2 = load %s.*
    store %s2[0:i64 < 1:i64], 7:i64
    call h() with @z !1
    unreachable
}
fn h() with @z: i64 { //! does r to @z
    %z = load @z
    exit %z
}
"""),
    ("a function that prints all that a parameter leads to", """
fn main() {
    local @x: i64[>..] build init @x as $x { write $x, 1:i64 }
    %x = slice @x, 0:i64, 1:i64, 1:i64
    local @y: i64[:][1] build init @y as $y { write $y, %x }
    %y = slice @y, 0:i64, 1:i64, 1:i64
    local @a: i64[:][:][>..] build init @a as $a { write $a, %y }
    %a = ref @a
    call show(%a) !1
    return
}
fn show(%a: i64[:][:][>..]&) { //! does rn to *%a; does rn to **%a; does rn to ***%a
    print as $t {
        render $t, %a.* //! in *%a
    }
    return
}
"""),
    ("a function that keeps a reference to what it is handed", """
fn main() {
    local @x: i64 store @x, 1:i64
    call keep() with @x !1
    return
}
fn keep() with @x: i64 { //! does a to @x
    %r = ref @x //! @x
    return
}
"""),
    ("references that are copied from one array to another", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    %x = ref @x
    %y = ref @y
    local @a: i64&[>..] build init @a as $a { write $a, %x }
    local @b: i64&[>..] build init @b as $b { write $b, %y copy $b, @a }
    %e = load @b[1:i64 < 2:i64] //! @x, @y
    return
}
"""),
    ("a call that adds to what has been built before", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    %x = ref @x
    local @a: i64&[>..]
    build init @a as $a { write $a, %x call f() with @y into $a !1 }
    %e = load @a[0:i64 < 2:i64] //! @x, @y
    return
}
fn f() with @y: i64 -> i64&[>..] {
    return { build result 0 as $r { %y = ref @y write $r, %y } }
}
"""),
    ("a loop over what a reference leads to, in a defer that two exits run", """
fn main() {
    local @x: i64[1] build init @x as $x { write $x, 1:i64 }
    local @y: i64[1] build init @y as $y { write $y, 2:i64 }
    %x = ref @x
    %y = ref @y
    call f(true, %x, %y) !1
    call f(false, %x, %y) !1
    return
}
fn f(%c: bool, %x: i64[1]&, %y: i64[1]&) {
    local @r: i64[1]&
    defer {
        for %e in @r.* { //! in *%x, *%y
        }
    }
    if %c { store @r, %x return } else { }
    store @r, %y
    return
}
"""),
    ("a parameter with four references one behind the other", """
fn main() {
    local @x: i64 store @x, 1:i64
    %x = ref @x
    local @a: i64&[1] build init @a as $a { write $a, %x }
    %a = slice @a, 0:i64, 1:i64, 1:i64
    local @b: i64&[:][1] build init @b as $b { write $b, %a }
    %b = slice @b, 0:i64, 1:i64, 1:i64
    local @c: i64&[:][:][1] build init @c as $c { write $c, %b }
    %c = slice @c, 0:i64, 1:i64, 1:i64
    call f(%c) !1
    return
}
fn f(%c: i64&[:][:][:]) {
    %b = load %c[0:i64 < 1:i64] //! **%c; in *%c
    %a = load %b[0:i64 < 1:i64] //! ***%c; in **%c
    %x = load %a[0:i64 < 1:i64] //! ****%c; in ***%c
    return
}
"""),
    ("a variable under two names, where the last store is what counts", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @y: i64 store @y, 2:i64
    local @s: i64&
    %x = ref @x
    store @s, %x
    call f() with @s, @s, @x, @y !1
    return
}
fn f() with @s: i64&, @t: i64&, @x: i64, @y: i64 { //! @s may be @t; @x may be *@s; @x may be *@t; *@s may be *@t
    call g() with @s, @t, @x, @y !1
    %v = load @t //! @y
    return
}
fn g() with @s: i64&, @t: i64&, @x: i64, @y: i64 { //! @s may be @t; @x may be *@s; @x may be *@t; *@s may be *@t
    %x = ref @x
    store @s, %x
    %y = ref @y
    store @t, %y
    return
}
"""),
    ("a function that never returns", """
fn main() {
    local @x: i64 store @x, 1:i64
    local @r: i64& %x = ref @x store @r, %x
    if false {
        call f() !1
        %r = load @r //! nowhere
    } else {
        call g() !1
        %s = load @r //! @x
    }
    return
}
fn f() { defer { exit 0:i64 } return }
fn g() { return }
"""),
    ("a second call, in which two parameters are the same storage", """
fn main() {
    local @x: i64[1] build init @x as $x { write $x, 1:i64 }
    local @y: i64[1] build init @y as $y { write $y, 2:i64 }
    local @z: i64[1] build init @z as $z { write $z, 3:i64 }
    %x = slice @x, 0:i64, 1:i64, 1:i64
    %y = slice @y, 0:i64, 1:i64, 1:i64
    %z = slice @z, 0:i64, 1:i64, 1:i64
    local @r: i64[:] store @r, %x
    local @s: i64[:] store @s, %z
    %r = ref @r
    %s = ref @s
    call put(%r, %s, %y) !1
    call twice(%r, %y) !1
    return
}
fn twice(%p: i64[:]&, %v: i64[:]) { //! **%p may be *%v
    call put(%p, %p, %v) !1
    return
}
fn put(%p: i64[:]&, %q: i64[:]&, %v: i64[:]) { //! *%p may be *%q; **%p may be **%q; **%p may be *%v; **%q may be *%v
    store %p.*, %v //! in *%p
    %w = load %q.* //! *%v, **%q; in *%q
    return
}
"""),
    ("a function that nothing leads to does not count", """
fn main() {
    local @a: i64[>..] build init @a as $a { }
    local @b: i64[>..] build init @b as $b { }
    %a = ref @a
    %b = ref @b
    call f(%a, %b) !1
    return
}
fn f(%p: i64[>..]&, %q: i64[>..]&) { return }
fn g(%p: i64[>..]&) { call f(%p, %p) !1 return }
"""),
    ("what is printed before anything is in it, and then again", """
fn g(b: i64[:]) { //! does rn to *%b
    var rows: i64[:][>..] = [];
    for i in 0..2 {
        print([rows[..]]);
        rows.push(b);
    }
}
fn main() {
    var bytes: i64[>..] = [104];
    g(bytes[..]);
}"""),
    ("what has been read already is not where printing ends", """
fn g(t: i64[:][>..]&[:]) { //! does r to *%t; does rn to **%t; does rn to ***%t
    let n = t[0].len;
    let row = t[0][0];
    print(t);
}
fn main() {
    var bytes: i64[>..] = [104];
    var rows: i64[:][>..] = [bytes[..]];
    var top: i64[:][>..]&[>..] = [rows];
    g(top[..]);
}"""),
    ("behind a call of a function in C, of which nothing is known but that it can return", """
extern fn c() = "c"
fn main() {
    local @a: i64 store @a, 1:i64
    local @b: i64 store @b, 1:i64
    local @r: i64& %a = ref @a store @r, %a
    if false { %b = ref @b store @r, %b call c() !1 } else { }
    %r = load @r //! @a, @b
    store %r.*, 2:i64 //! in @a, @b
    return
}
"""),
    ("text of its own that is what it was handed", """
fn f(p: u8[:]) -> i64 {
    let s = "abc";
    print(s);
    return p.len + s[1];
}
fn main() { print(f("abc")); }"""),
    ("a global: what a call leaves in one, what main is not handed again, and what an export finds", """
global @::g: i64
global @::h: i64
global @::r: i64&
start fn start() uses @::g, @::h, @::r {
    store init @::g, 1:i64
    store init @::h, 2:i64
    %g = ref @::g //! @::g
    store init @::r, %g
    return
}
fn main() uses @::r, @::h reaches @::g { //! does rw to @::r; does w to *@::r; does wa to @::h
    %a = load @::r //! *@::r
    store %a.*, 1:i64 //! in *@::r
    call set() !1
    %b = load @::r //! @::h
    store %b.*, 2:i64 //! in @::h
    return
}
fn set() uses @::r, @::h {
    %h = ref @::h //! @::h
    store @::r, %h
    return
}
export "get" fn get() -> i64 uses @::r reaches @::g, @::h {
    %r = load @::r //! *@::r
    %v = load %r.* //! in *@::r
    return %v
}
"""),
    ("something else is in what has been printed before, when it is printed again", """
fn main() {
    local @c: i64[>..] build init @c as $c { write $c, 1:i64 }
    local @d: i64[>..] build init @d as $d { write $d, 2:i64 }
    local @b: i64[:][>..] build init @b as $b { %c = slice @c, 0:i64, 1:i64, 1:i64 write $b, %c }
    local @a: i64[:][:][>..] build init @a as $a { %b = slice @b, 0:i64, 1:i64, 1:i64 write $a, %b }
    %p = slice @a, 0:i64, 1:i64, 1:i64
    %q = slice @d, 0:i64, 1:i64, 1:i64
    call f(%p, %q) !1
    return
}
fn f(%p: i64[:][:][:], %q: i64[:]) { //! does r to *%p; does rnw to **%p; does rn to ***%p; does rn to *%q
    print as $s { render $s, %p }
    %b = load %p[0:i64 < 1:i64]
    store %b[0:i64 < 1:i64], %q
    print as $t { render $t, %p }
    return
}
"""),
]

# How those of WRONG end where the checker's roots are wrong, by the number they have there.
RIGHT = {
    "for &x in s { r .= x;": (0, "4\n", ""),
    "fn third(p:": (0, "[0, 1, 2, 3] 4\n[0, 1, 2, 3]\n", ""),
    "print(q[i]);": (1, "", "goose runtime error: index 2 out of bounds (length 1) (a.goose:2)\n"),
    "fn n() {": (0, "[1]\n[2]\n", ""),
}


def short(op, hir):
    """An operation without its position. In a program, also without its results and the numbers
    of its names, which the one who writes the example does not know."""
    op = re.sub(r" !\d+$", "", re.sub(r" \{$", "", op.strip()))
    if hir:
        return op
    return re.sub(r"(\w)#\d+", r"\1", re.sub(r"^%[\w#, %]*= ", "", op))


def ordered(places):
    inside = (re.match("in |over ", places) or [""])[0]
    return inside + ", ".join(sorted(places.removeprefix(inside).split(", ")))


def wanted(text, hir):
    """The answers in an example, by the line or function and the operation, and what may be the same.
    A function of a program can have copies in HIR, which may differ in this."""
    answers, same, where = {}, set(), None
    for line, s in enumerate(text.splitlines(), 1):
        code, _, notes = s.partition(" //! ")
        where = line if not hir else m[1] if (m := re.match(r"(?:start |export \S+ )?fn (\w+)", code)) else where
        for note in filter(None, notes.split("; ")):
            if " may be " in note or note.startswith("does "):
                same.add((where, note))
                continue
            op, places = (short(code, hir), note) if hir else note.rsplit(": ", 1)
            answers.setdefault((where, op), set()).add(ordered(places))
    return answers, same


def found(out, hir):
    answers, same = {}, set()
    for s in out.splitlines():
        function, line, rest = re.fullmatch(r"in ([\w.#]+)(?:, a\.goose:(\d+))?: (.*)", s).groups()
        where = function if hir else int(line)
        if " may be " in rest or rest.startswith("does "):
            same.add((where, rest))
        else:
            op, places = rest.rsplit(": ", 1)
            answers.setdefault((where, short(op, hir)), set()).add(ordered(re.sub(r"^%\S+ leads into ", "", places)))
    return answers, same


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goose-ir", required=True, type=Path)
    ap.add_argument("--random", type=int, default=300, metavar="N", help="how many random programs of each kind (default 300)")
    ap.add_argument("--seed", type=int, default=0, help="the first of them (default 0)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    args = ap.parse_args()
    exe = str(args.goose_ir.resolve())
    counts = Counter()

    def ir(*how, text=None, cwd=ROOT, seconds=100):
        try:
            r = subprocess.run([exe, *how], input=text and text.encode(), capture_output=True, timeout=seconds, cwd=cwd)
        except subprocess.TimeoutExpired:
            return None, b"", b"it does not end"
        return r.returncode, r.stdout, r.stderr

    def example(text):
        """Whether the answers are those in it, and it runs to its end."""
        text = text.lstrip()
        hir = "local @" in text or text.startswith("global @")
        with tempfile.TemporaryDirectory() as folder:
            name = "a.hir" if hir else "a.goose"
            (Path(folder) / name).write_text((leading.HEAD if hir else "") + text)
            how = [*(() if hir else STDLIB), name]
            code, out, err = ir("leads", *how, cwd=folder)
            ran = ir("run", "--leads", *how, cwd=folder)
        if code != 0 or err or ran[0] != 0:
            return f"exit codes {code} and {ran[0]}: {(err or ran[2]).decode()}"
        want, same = wanted(text, hir)
        got, really = found(out.decode(), hir)
        wrong = [f"{where}: {op}: expected {sorted(places)}, got {sorted(got.get((where, op), []))}"
                 for (where, op), places in want.items() if got.get((where, op)) != places]
        # What a function does is only given in some.
        told = {where for where, note in same if note.startswith("does ")}
        really = {(where, note) for where, note in really if where in told or not note.startswith("does ")}
        if same != really:
            wrong.append(f"expected {sorted(same)}, got {sorted(really)}")
        return "\n     ".join(wrong)

    def both(how, text=None, what="programs", fine=None, endless=False):
        """Whether it ends the same way with --leads. It has to run, and may only end with a
        mistake that `fine` matches, which the verifier must not have found. `endless`: it may
        also have no end, with and without."""
        plain = ir("run", *how, text=text, seconds=20 if endless else 100)
        if endless and plain[0] is None:
            counts[f"{what} that do not end"] += 1
            return None
        ran = plain[0] == 0 or ((plain[0] or 0) > 0 and (not plain[2] or bool(re.search(rb"^(goose runtime error|stopped): ", plain[2], re.M))))
        if not ran and not (plain[0] == 2 and fine and fine.search(plain[2]) and ir("verify", *how, text=text)[0] == 0):
            return f"it cannot be compared: {plain[0]} {plain[2][-500:]}"
        got = ir("run", "--leads", *how, text=text)
        if re.fullmatch(rb"stopped: .+ (is exported|has no body here)\n", got[2]) and got[:2] == (3, b"") and ir("leads", *how, text=text)[0] == 4:
            counts[f"{what} that are not covered"] += 1
            return None
        counts[f"{what} compared" + ", up to a mistake" * (not ran)] += 1
        return None if got == plain else f"expected: {plain[0]} {plain[2][-500:]}\n     got: {got[0]} {got[2][-500:]}"

    def wrong(text, out, code=0, message=""):
        """What goose has wrong. It ends as it says there, or as in RIGHT."""
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "a.goose").write_text(f"fn main() {{ {text} }}\n")
            right = next((end for part, end in RIGHT.items() if part in text), None)
            plain, got = (ir("run", *how, *STDLIB, "a.goose", cwd=folder) for how in ((), ("--leads",)))
        if right and b"which its roots do not say" not in plain[2] and b"are not distinct" not in plain[2]:
            return "the roots are right by now"
        code, out, message = right or (code, out, message)
        if got[:2] == (code, out.encode()) and got[2].startswith(message.encode()) and bool(got[2]) == bool(message):
            return None
        return f"expected: {code} {out}{message}\n     got: {got}"

    def whole(text):
        return runs.module(text)

    def false(text):
        """What has false roots. There is nothing wrong with where it leads."""
        code, _, err = ir("run", "--leads", "-", text=whole(text))
        return f"{code} {err.decode()}" if code != 0 else None

    jobs = [(name, example, (text,)) for name, text in EXAMPLES]
    jobs += [(w[0], wrong, w) for w in WRONG]
    jobs += [(text, false, (text,)) for text, *_ in runs.FALSE]
    ends = [text for text, *_ in runs.RESULTS] + [text for text, code, _ in runs.ENDS if code != 2] + runs.CLAIMS
    jobs += [(text, both, (["-"], whole(text), "programs of runs.py")) for text in ends]
    jobs += [(text, both, (["-"], whole(text), "programs of runs.py", re.compile(re.escape(message.encode()) + rb"$", re.M))) for text, _, message in runs.MISTAKES
             if not text.startswith("mir ")]
    jobs += [(p.name, both, ([*STDLIB, str(p)],)) for p in sorted((HERE / "goose").glob("*.goose")) + sorted((HERE / "programs").glob("*.goose"))]
    jobs += [(p.name, both, ([str(p)],)) for p in sorted((HERE / "programs").glob("*.hir"))]
    jobs += [(p, both, ([*STDLIB, p],)) for p in (HERE / "covered.txt").read_text().split()]
    seeds = range(args.seed, args.seed + args.random)
    # A pop, or an array that is assigned to, may remove what a reference leads to.
    removed = re.compile(rb"the (element|storage) that it refers to has (been removed|ended)$", re.M)
    jobs += [(f"leading.py {seed}", lambda seed: both(["-"], leading.program(seed), "programs of leading.py", removed), (seed,)) for seed in seeds]

    def goose(text, what, random=False):
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder) / "a.goose"
            file.write_text(text)
            if random and ir("print", *STDLIB, str(file))[0] in (1, 4):
                counts[f"{what} that are refused, or not covered"] += 1
                return None
            return both([*STDLIB, str(file)], None, what, endless=random)

    jobs += [(text, goose, (text, "programs of failures.py")) for text in failures.PROGRAMS + failures.WRAPS]
    jobs += [(f"randoms.py {seed}", lambda seed: goose(randoms.program(seed), "programs of randoms.py", True), (seed,)) for seed in seeds]
    with ThreadPoolExecutor(args.jobs) as pool:
        results = list(pool.map(lambda j: j[1](*j[2]), jobs))
    failed = [(name, result) for (name, _, _), result in zip(jobs, results) if result]
    for name, result in failed[:20]:
        print(f"FAIL {name}\n     {result}")
    for what, n in sorted(counts.items()):
        print(f"{n:6} {what}")
    print(f"{len(jobs) - len(failed)} passed, {len(failed)} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
