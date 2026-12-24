// Every kind of control flow but defer, with exits from the middle of
// everything that can hold one.

recursive fn fib(n: i64) -> i64 { if n < 2 { n } else { fib(n - 1) + fib(n - 2) } }
recursive fn even(n: i64) -> bool { if n == 0 { return true; } return odd(n - 1); }
recursive fn odd(n: i64) -> bool { if n == 0 { false } else { even(n - 1) } }

fn say(what: i64) -> i64 { print("say ", what); return what; }
fn yes(what: i64) -> bool { print("ask ", what); return what > 0; }

fn two(a: i32, b: i64) -> i64, i32 { return b, a; }
fn three(c: bool) -> i64, bool, u8 { if c { return 1, true, 2; } return 3, false, 4; }
fn pass(a: i64) -> i64, i64 { return two(a as i32, a + 1); }

fn grade(n: i64) -> i64 {
    if n < 10 { 0 } else if n < 20 { 1 } else if n < 30 { print("thirty"); 2 } else { return 99; }
}

fn chain(n: i64) {
    if n == 0 { print("none"); }
    else if n == 1 { print("one"); }
    else if n == 2 { }
    print("chain ", n);
}

fn kind(n: i32) -> i64 {
    match n {
        -2147483648 => 1,
        -5..5 => { let m = n * 2; if m == 4 { return 77; } m },
        5, 7, 9..12 => 3,
        2147483647 => 4,
        _ => -1
    }
}

fn unsigned(n: u64) -> i64 { match n { 0 => 0, 9223372036854775807..18446744073709551615 => 1, 18446744073709551615 => 2, _ => 3 } }
fn never(n: i64) -> i64 { match n { 0 => { return 5; }, 1 => abort("one"), _ => { print("other"); return 6; } } }

fn guards(n: i64) -> i64 {
    guard n > 0 else { return -1; }
    let m = n * 2;
    guard m < 10 else { print("much"); return m; }
    guard say(m) != 4 else { abort("four"); }
    m + 1
}
fn guarded(n: i64) { print("before"); guard n > 0; print("after ", n); }

fn loops() {
    var n = 0;
    while n < 10 {
        n++;
        if n == 3 { continue; }
        if n == 6 { break; }
        print("while ", n);
    }
    while yes(3 - n) { n -= 1; }
    let found = loop {
        n += 7;
        if n % 5 == 0 { break n; }
        for i in 0..3 { if i == 1 { break; } }
    };
    print("found ", found);
    for i in 2..5 { for k in i { if k == 1 { continue; } if i == 4 { break; } print(i, k); } }
    for i in 5..2 { print("no", i); }
    for i in -3 { print("no", i); }
    for i: u8 in 253..256 { print(i); }
    for i: i8 in -128..-126 { print(i); }
    for i, k in -9223372036854775807..-9223372036854775805 { print(i, " ", k); }
    for i, k in -9223372036854775807..9223372036854775807 { if k == 2 { break; } print(i, " ", k); }
    for i, k in 3 { if i == 1 { continue; } print(i, " ", k); }
    for i, k in 4..4 { print(i, k); }
    var end = 3;
    for i in say(1)..end { end = 10; print(i, " ", end); }
    loop { loop { break; } print("inner"); break; }
    // An exit leaves the arms of an if or match that it is in as well.
    for i in 0..9 {
        if i == 0 { print("first"); } else if i == 1 { continue; } else if i == 7 { break; } else { print("else ", i); }
        match i { 2 => { continue; }, 6 => { break; }, 3 => { print("three"); }, _ => {} }
        print("after ", i);
    }
    let left = block {
        let x = match n { 100 => 1, 25..99 => { break 3; }, _ => if n == 0 { break 4; } else if n > 50 { 5 } else { break 6; } };
        x + 100
    };
    print("left ", left);
}

fn blocks(n: i64) -> i64 {
    let a = block { if n == 1 { break 10; } if n == 2 { break 20; } n };
    let b = block { let c = a + 1; { let d = c + 1; break d * (if n == 3 { return -3; } else { 2 }); } };
    block { if n == 1 { break; } print("block ", b); }
    let c = { let a = b; a + 1 };
    let d = (if n > 100 { 1 } else { 0 }) + (loop { break block { break 5; }; });
    a + b + c + d
}

fn conditions(a: i64, b: i64) {
    print(yes(a) && yes(b), yes(a) || yes(b), !yes(a) && (yes(b) || yes(-b)));
    if yes(a) && !yes(b) || yes(a + b) { print("in"); } else { print("out"); }
    let c = a > 0 && (if b > 0 { return; } else { true });
    print("c ", c);
}

fn left(n: i64) -> i64 {
    // An operand can leave before the others are looked at.
    let a = say(1) + (if n == 1 { return say(2); } else { 0 }) + say(3);
    var b = say(4);
    b += if n == 2 { b = 100; return b; } else { b = 50; 1 };
    print("b ", b);
    for i in 0..(if n == 3 { return 33; } else { 2 }) { b += i; }
    let c, d = two(if n == 4 { return 44; } else { 4 }, say(5));
    assert(if n == 5 { return 55; } else { true });
    print("x", say(6), if n == 6 { return 66; } else { 7 }, "y");
    a + b + c + d
}

fn params(var a: i64, b: i64) -> i64 { a += b; let b = a * 2; { let b = 1; a -= b; } return a + b; }

fn stop(n: i64) { if n > 1 { exit(n); } print("no exit"); }

// Chains in the arms of others.
fn nested(a: i64) -> i64 {
    if a < 1 { 10 } else if a < 2 { 11 } else if a < 9 {
        match a {
            2 => 12,
            3, 4 => if a == 3 { 13 } else if a == 5 { 15 } else {
                match a { 3 => 0, 4 => if a < 3 { 1 } else if a < 5 { 14 } else { 2 }, _ => 3 }
            },
            _ => if a < 6 { 16 } else if a < 7 { return 17; } else { 18 },
        }
    } else { 19 }
}
fn main() {
    print(fib(15), " ", even(10), " ", odd(10), " ", params(3, 4));
    let p, q = two(3, 4);
    let r, s, t = three(p > 3);
    var u, v = pass(p);
    u += v;
    print(p, " ", q, " ", r, " ", s, " ", t, " ", u);
    // Where one value is wanted, a call gives its first.
    let first = two(5, 6);
    u -= pass(1);
    print(first, u, three(false), two(7, 8) + two(9, 10));
    two(5, 6);
    for i in 0..5 { print(grade(i * 9)); chain(i); print(guards(i * 3)); guarded(i - 1); }
    print(kind(-2147483648), kind(-5), kind(2), kind(4), kind(5), kind(6), kind(9), kind(11), kind(12), kind(2147483647));
    print(unsigned(0), unsigned(1), unsigned(9223372036854775807), unsigned(18446744073709551614), unsigned(18446744073709551615));
    for i in 0..10 { print(nested(i)); }
    print(never(0), never(2));
    loops();
    for i in 0..5 { print("blocks ", blocks(i)); }
    conditions(1, 1);
    conditions(1, -1);
    conditions(-1, 1);
    conditions(-1, -1);
    for i in 0..8 { print("left ", left(i)); }
    print();
    print(true, false, "", 1 == 1);
    stop(1);
    stop(42);
    print("never");
}
