// Every way through a function, and names that mean something else in C.
fn rounds(to: i64) -> i64 {
    var s = 0;
    for i in to {
        if i == 3 { continue; }
        for k in i..to {
            if k == 7 { break; }
            if (i ^ k) == 5 { continue; }
            s = s * 3 + k & 65535;
        }
        if s > 60000 { break; }
    }
    return s;
}

fn searching(n: i64) -> i64 {
    var i = 0;
    let found = loop {
        i++;
        if i * i > n { break i; }
        if i > 90 { break -1; }
    };
    var j = 0;
    while j < 100 {
        j += 7;
        if j % 5 == 0 { break; }
    }
    return found * 1000 + j;
}

fn blocks(n: i64) -> i64 {
    let a = block {
        if n == 1 { break 10; }
        let b = block {
            if n == 2 { break 20; }
            30
        };
        if n == 3 { break b + 1; }
        b + n
    };
    block {
        if a > 30 { break; }
        return -a;
    }
    return a;
}

fn matched(n: i64) -> i64 {
    return match n {
        0 => 5,
        1..4 => { if n == 2 { return 77; } n * 2 },
        7, 9 => if n == 7 { 1 } else { 2 },
        _ => match n & 1 { 0 => -1, _ => -2 }
    };
}

fn both(a: bool, b: bool) -> i64 {
    var n = 0;
    fn seen(what: bool) -> bool { n = n * 10 + 1; return what; }
    if seen(a) && seen(b) { n += 5; }
    if seen(a) || seen(b) { n += 7; }
    return n;
}

// All results are there before the first is handed over.
fn swapped(var a: i64, var b: i64) -> i64, i64 {
    fn other() -> i64 { a += b; return a; }
    return b, other();
}

// The bounds are taken once, before the first round.
fn once(n: i64) -> i64 {
    var to = n;
    var s = 0;
    for i in to - 2..to { to = 0; s += i; }
    for i: u8 in 253..255 { s += i; }
    return s;
}

fn names(int: i64, gs_r0: i64, L0: i64) -> i64, i64 {
    var t0 = int + 1;
    let long = L0;
    { let t0 = long * 2; if t0 > 5 { return t0, gs_r0; } }
    for t0 in 2 { if t0 == 1 { return t0, long; } }
    t0++;
    return t0, gs_r0;
}

fn double(static: i64) -> i64 { return static * 2; }
fn main_g(a: i64) -> i64 { return double(a) + 1; }

fn forever(n: i64) -> i64 {
    var k = n;
    loop { k = double(k); if k > 1000 { return k; } }
}

// Over a row of a fixed length, a `for` is over after the last element: the way there is not taken once more.
fn rows() {
    let rows = [[1, 2], [3, 4]];
    var s = rows[..];
    fn first() -> i64 { print("first"); return 0; }
    for x, i in s[0] { print(x, " ", i); if i == 1 { s = s[..0]; } }
    s = rows[..];
    for &x, i in s[first()] { print("ref ", x); if i == 1 { s = s[..0]; } }
    var many: i64[2][>..] = [[5, 6]];
    let none: i64[2][>..] = [];
    var r .= many;
    for x, i in r[0] { print("by reference ", x); if i == 1 { r .= none; } }
    var kept: i64[2][>..] = [[7, 8]];
    r .= kept;
    for &x, i in r[0] { x += 10; if i == 1 { r .= none; continue; } print("not the last ", x); }
    print(kept);
}

fn main() {
    rows();
    for i in 12 { print(rounds(i), " ", searching(i * 11), " ", blocks(i), " ", matched(i)); }
    print(both(true, true), " ", both(true, false), " ", both(false, true), " ", both(false, false));
    let a, b = swapped(3, 4);
    print(a, " ", b, " ", once(5));
    for i in 4 { let c, d = names(i, i * 10, i); print(c, " ", d); }
    print(main_g(4), " ", forever(3));
}
