// Arrays of a fixed size as arguments and results: when no copy is needed, and when one is, since the
// array changes before the function has read it, or while it runs.

// Nobody changes anything here.
fn reads(a: i64[40]) -> i64 { return a[3] + a[39]; }
fn passes(a: i64[40]) -> i64 { return reads(a) + reads(a); }
fn both(a: i64[40], b: i64[40]) -> i64 { return a[3] * b[4]; }
fn makes(n: i64) -> i64[40] { var a: i64[40] = [n; 40]; a[3] = 5; return a; }
fn gives(a: i64[40]) -> i64[40] { return a; }
fn hands(a: i64[40]) -> i64[40] { return gives(a); }

// These have to have an array of their own.
fn sets(var a: i64[40], n: i64) -> i64 { a[3] = n; return reads(a); }
fn mixes(var a: i64[40], b: i64[40]) -> i64 { a[3] = 100; return a[3] + b[3]; }
fn keeps(var a: i64[40]) -> i64[40] { let old = a; a[3] = 77; return if a[4] > 1 { old } else { a }; }
fn turns(a: i64[40]) -> i64[40] { var b: i64[40] = [0; 40]; for i in 40 { b[i] = a[39 - i]; } return b; }
fn two(a: i64[40], b: i64[40]) -> i64[40], i64[40] { var c = b; c[3] += 1; return c, a; }
recursive fn deep(a: i64[40], n: i64) -> i64 { if n == 0 { return a[3]; } var b = a; b[3] += n; return deep(b, n - 1) + a[3]; }

// What it is handed can change by another way while it runs.
fn byref(a: i64[40], r: i64[40]&) -> i64 { r[3] = 50; return a[3]; }
fn byslice(a: i64[40], s: i64[:]) -> i64 { s[3] = 60; return a[3]; }
fn byrefs(a: i64[40], r: i64[40]&) -> i64[40] { r[3] = 51; return a; }

fn arguments(n: i64) {
    var a = makes(n);
    fn bump() -> i64 { a[3] += 1; return a[3]; }
    fn inside(b: i64[40]) -> i64 { a[3] = 70; return b[3]; }
    print("args ", both(a, a), " ", both(a, gives(a)), " ", mixes(a, a), " ", sets(a, 9), " ", a[3]);
    print(byref(a, a), " ", a[3], " ", byslice(a, a[..]), " ", a[3], " ", inside(a), " ", a[3]);
    print({ let k = sets(a, bump()); k }, " ", both(a, { a[3] = 2; a }), " ", both({ a[3] = 3; a }, a), " ", a[3]);
}
fn results(n: i64) {
    var a = makes(n);
    var b = makes(n + 1);
    b[4] = 9;
    a = gives(a); print("results ", reads(a));
    a = turns(a); print(reads(a), " ", a[36]);
    a = turns(turns(a)); print(reads(a), " ", a[36]);
    a, b = two(a, b); print(a[3], " ", b[3], " ", a[4], " ", b[4]);
    a, b = two(b, a); print(a[3], " ", b[3], " ", a[4], " ", b[4]);
    a, a = two(a, b); print(a[3], " ", a[4]);
    b = byrefs(b, b); print(b[3]);
    let c, d = two(makes(3), hands(a)); print(c[3], " ", d[3], " ", c[4], " ", d[4]);
    a = keeps(a); print(a[3]);
    for i in 3 { a = turns(a); let e = keeps(a); b = e; print(b[36], " ", a[3], " ", e[3]); }
    print(sets(if n > 0 { a } else { b }, 8), " ", a[3], " ", sets(makes(2), 7), " ", deep(a, 3), " ", passes(turns(b)));
}

// The function can be left while it writes what it gives.
fn part(n: i64) -> i64[40] {
    var a: i64[40] = [90; 40];
    for i in 40 { a[i] = i; if i == n { return i from leaves; } }
    return a;
}
fn some(n: i64) -> i64[40] { var a: i64[40] = [90; 40]; for i in 40 { a[i] = i; if i == n { return i from inner; } } return a; }
fn inner(a: i64[40]&, n: i64) -> i64 { a = some(n); return a[3]; }
fn leaves(n: i64) -> i64 {
    var a = makes(1);
    var c = makes(2);
    defer { print("left ", a[1], " ", a[3], " ", c[1]); }
    c = part(n);
    a = part(n + 1);
    let k = inner(a, n - 40);
    return k + a[1];
}

// Rows of a larger one, and one that is in a variable of a function further out.
fn rows(n: i64) {
    var m: i64[40][3] = [makes(1), makes(2), makes(3)];
    m[0] = m[2];
    m[1] = turns(m[0]);
    let r = m[1];
    m[1][3] = 8;
    fn more(a: i64[40]) -> i64 { m[1][36] = 0; return a[36]; }
    print("rows ", reads(m[1]), " ", sets(m[n], 1), " ", more(m[1]), " ", r[3], " ", m[1][36], " ", m[0][1]);
    for row in m { m[2][3] += 1; print(reads(row), " ", sets(row, 2), " ", row[3]); }
    for &row in m { row = gives(row); row = turns(row); print(row[36]); }
}

// One in each round of a loop, and results that are written over at once.
fn large(n: i64) {
    var total = 0;
    for i in n {
        let a = makes(i);
        let b = turns(a);
        var c = if i > 0 { gives(b) } else { a };
        if i == 1 { c = turns(c); continue; }
        total += reads(a) + reads(b) * 10 + c[36] * 100;
        c = makes(7); c = makes(8);
        total += c[4];
    }
    let list = [gives(makes(1)), turns(makes(2)), makes(3)];
    print("large ", total, " ", list[0][3], list[1][36], list[2][4]);
}

// Each of these has arrays of its own, since what can change one holds for the whole function. What
// is handed over can change by a captured variable, through a reference that the function was handed
// itself, by an element, and in a loop, and what is handed after it can be computed in many ways.
fn at(a: i64[40], i: i64) -> i64 { return a[i]; }
fn byelem(a: i64[40], r: i64&) -> i64 { r = 61; return a[3]; }
fn later(xs: i64[>..], b: i64[40], var a: i64[40]) -> i64 { a[3] += xs.len; return a[3] + b[3]; }
fn takes(a: i64[40], r: i64&, s: const i64[:], t: const u8[:], k: i64, u: u8, c: bool) -> i64 { let d = if c { 1000 } else { 0 }; return a[k] + r + s.len * 10 + t.len + u + d; }
fn views(a: i64[40]) -> i64 { let s: const i64[:] = a[..]; return s[3]; }
fn quiet(n: i64) {
    let a = makes(n);
    var b = makes(n + 1);
    let s = b[2..];
    print("quiet ", takes(a, b[n], s[1..n + 2], "text", -(n * 3) / 2 & s.len, (n ^ 1) as u8, !(n < 2)), " ", later([1, 2, 3], a, a), " ", both(a, a), " ", views(a));
}
fn captured(n: i64) {
    var a = makes(n);
    var b = makes(n);
    fn inside(c: i64[40]) -> i64 { a[3] = 71; return c[3]; }
    fn calls(r: i64[40]&) -> i64 { return byref(b, r); }
    print("captured ", inside(a), " ", a[3], " ", calls(b), " ", b[3]);
}
fn elements(n: i64) {
    var a = makes(n);
    var b = makes(n);
    print("elements ", byelem(a, a[3]), " ", a[3]);
    for &r, i in b { if i == 3 { print(byelem(b, r), " ", b[3]); } }
}
fn between(n: i64) {
    var a = makes(n);
    var b = makes(n);
    fn bump() -> i64 { b[3] += 1; return 1; }
    print("between ", at(a, if n > 0 { a[3] = 6; 3 } else { 2 }), " ", a[3], " ", both(b, [bump(); 40]), " ", b[3]);
}
// The result of a call, where the function that it is of can still read what was there.
fn joins(a: i64[40], b: i64[40]) -> i64[40] { var c = b; c[5] = a[3]; return c; }
fn ends(r: i64[40]&) -> i64[40] { defer { print("ends ", r[3], " ", r[4]); } return turns(r); }
fn one(a: i64[40]) -> i64, i64[40] { return a[4], gives(a); }
fn either(a: i64[40], b: i64[40], n: i64) -> i64[40], i64[40] { if n > 0 { return two(a, b); } return turns(a), turns(b); }
fn picks(m: i64[40][3], i: i64) -> i64[40], i64 { var k = 1; k = 0; return m[i + 1], k; }
fn stored(n: i64) {
    var a = makes(n);
    var b = makes(n + 1);
    fn own() -> i64[40] { defer { print("own ", b[3], " ", b[4]); } return turns(b); }
    b = own();
    a = ends(a);
    let k, c = one(a);
    let d, l = picks([a, c, b], 1);
    var e = joins(c, d);
    e = joins(e, c);
    let f, g = either(a, b, n - 4);
    var list: i64[40][>..] = [a, b];
    list[1] = turns(list[0]);
    print("stored ", list[1][36], " ", list[0][36], " ", a[36], " ", b[36], " ", k, " ", d[3], " ", l, " ", e[5], " ", f[4], " ", g[4]);
}

// These are handed on by their value, and need no copy to have one.
fn low(a: i64[4]) -> i64[4] { return [a[3], a[2], a[1], a[0]]; }
fn high(var a: i64[4], n: i64) -> i64[4] { a[n] += 10; return a; }
fn pair(a: i64[4], b: u8[3]) -> u8[3], i64[4] { return b, a; }
fn same(a: i64[4]) -> i64[4] { return low(low(a)); }
recursive fn down(a: i64[4], n: i64) -> i64 { return if n == 0 { a[0] } else { down(low(a), n - 1) + a[1] }; }
fn small(n: i64) {
    var a: i64[4] = [1, 2, 3, 4];
    let b: u8[3] = [7, 8, 9];
    let c = high(a, n);
    a = low(a);
    let d = high(a, { a[0] = 50; 0 });
    let e, g = pair(d, b);
    print("small ", a, " ", c, " ", d, " ", e, " ", g, " ", down(a, 5), " ", low(low(c)) == c, " ", same(c));
}

// Only a slice leads to this one.
fn sliced(n: i64) -> i64 { var a = makes(n); return byslice(a, a[..]); }

// What a function gives that is left is nothing, and may not be in `h` then.
fn four(n: i64) -> i64[4] { if n > 0 { return n from left; } return [n; 4]; }
fn left(n: i64) -> i64 { var h: i64[4] = [1, 2, 3, 4]; defer { print("left ", h); } h = four(n); return h[1]; }

fn main() {
    print(sliced(4), " ", left(5), " ", left(0));
    arguments(4);
    for n in 2 { results(n); }
    for n in [2, 39, 41, 100] { print(leaves(n)); }
    rows(1);
    large(3);
    quiet(3);
    captured(4);
    elements(4);
    between(4);
    stored(4);
    small(3);
}
