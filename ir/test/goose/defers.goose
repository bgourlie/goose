// Defers, returns from other functions, and blocks passed to functions, as HIR
// and by the compiler.

fn said(n: i64) -> i64 { print("said ", n); return n; }
fn three() -> i64[>..] { print("three"); return [1, 2, 3]; }

// ---- When a defer runs, and what it sees ----

fn ways(n: i64) -> i64 {
    defer print("out ", n);
    var k = 0;
    for i in 0..4 {
        defer { k += 1; print("i ", i, " ", k); }
        if i == n { continue; }
        if n == 2 && i == 3 { break; }
        defer print("late");
        if n == 1 && i == 2 { return said(k); }
        k += 10;
    }
    while k < 100 { defer k *= 3; if n == 3 { break; } k++; }
    let v = match n { 0 => { defer k = 7; k }, 2 => block { defer k = 8; if k > 5 { break k; } 1 }, _ => { defer print("other"); said(5) } };
    loop { defer { k++; if k > 5 { print("k ", k); } } if n == 2 { return k + v; } break; }
    k + v
}
// The value is there before the defers run: a copy, unless it is only viewed.
fn seen(which: i64) -> i64 {
    var x = 1; var a = [1, 2]; var xs: i64[>..] = [1, 2];
    let n = { defer x = 5; x };
    let c = { defer a[0] = 5; a };
    let s: i64[:] = { defer a[0] = 6; a[..] };
    let r: i64& = { defer x = 9; x };
    let ys: i64[>..] = { defer xs[0] = 7; copy(xs) };
    let zs: i64[>..] = { defer xs[0] = 8; xs[..] };
    print(n, c, s, r, ys, zs, x, a, xs);
    xs.append({ defer xs[0] = 1; [xs.len] });
    xs.append({ defer xs[1] = 6; [xs[0], 4] });
    a = { defer a[1] = 70; [a[1], a[0]] };
    xs = { defer print("built"); [3, said(4)] };
    print(xs, a, a[({ defer a = [0, 0]; 1 })], a);
    xs.push({ defer xs[0] = 30; xs[0] });
    [x, ({ defer x = 3; x }), x][which] + x + ({ defer x = 4; x }) * x
}
fn results(c: bool) -> i64[>..], i64, i64[2] {
    var xs: i64[>..] = [1]; var a = [1, 2]; var n = 1;
    defer { print(n, a); xs.push(6); n = 9; a[0] = 9; }
    defer { n = 2; a[1] = 3; }
    if c { return copy(xs), n, a; }
    return block { defer xs[0] = 4; [xs[0], n] }, block { defer n = 5; n }, [n, a[0]];
}
fn named(c: bool) -> i64[>..] {
    var out: i64[>..] = [said(1)];
    defer print("named");
    if c { defer print("early"); return [out.len, 7]; }
    out.push(2);
    return out;
}
fn inside(var n: i64) {
    defer {
        var t: i64[>..] = [n];
        for i in 0..3 { defer t.push(i); if i == 1 { continue; } if n > 5 { break; } }
        { defer print("innermost"); print(t); }
        defer print("last");
        while true { n--; if n < 2 { break; } }
    }
    n += 3;
    { defer { defer print("second"); print("first"); } }
}

// ---- Returns from other functions ----

fn parse(xs: i64[:], bad: i64) -> i64[>..], i64 {
    var done: i64[>..] = [];
    fn fail(at: i64) { defer print("fail"); return [at, done.len], -1 from parse; }
    fn one(x: i64, at: i64) -> i64 { defer print("one ", x); if x == bad { fail(at); } return x * 2; }
    for x, at in xs { done.push(one(x, at)); }
    return [done.len, if bad == 0 { return done, 0; } else { bad }], 1;
}
recursive fn depth(n: i64, xs: i64[>..]&) -> i64 {
    defer xs.push(n);
    fn out(v: i64) { return v from depth; }
    if n == 0 { out(100); }
    if n == 2 { return depth(n - 1, xs) + 1; }
    return [depth(n - 1, xs), 5][0] + 1;
}
fn choose(n: i64) -> i64[>..] {
    fn leave(v: i64) -> i64 { if v > 1 { return [v; 2] from choose; } return v; }
    fn both() -> i64[>..], i64 { return [leave(n), 3], leave(n - 1); }
    var held: i64[>..] = [9];
    held.append([leave(n), 8]);
    held = [leave(n), 7];
    let a, b = both();
    held.append(a); held.push(b);
    return block { return [if n == 1 { break [leave(4)]; } else { 6 }, leave(n + 2)]; };
}
fn run<F>() { F(); }
fn again(xs: i64[2]&) -> i64[:], i64 {
    fn pair() -> i64[2]&, i64 { return xs, 5; }
    run() { defer xs[0] = 9; return pair(); }
}

// ---- Blocks passed to functions ----

fn each<F>(xs: i64[:]) { for x, i in xs { defer print("next"); F(x, i); } }
fn apply<F>(a: i64) -> i64 { var k = a; defer { k++; print("applied ", k); } return F(k) - k; }
fn direct<F>() -> i64[>..] { defer print("direct"); return F(); }
fn around<F>(k: i64) -> i64[>..] { return [k, F(k).len, k]; }
fn twice<F, G>(k: i64) -> i64 { F(k) * 10 + G(k + 1) }
fn onto<F>(xs: i64[>..]&) -> i64 { F(xs); defer xs.push(77); F(xs); xs.len }
fn all<F>(xs: i64[:]) -> bool { each(xs) { x, _ => if !F(x) { return false; } } return true; }
recursive fn deep<F>(n: i64) -> i64 { if n <= 0 { return F(n); } defer print("deep ", n); let v = deep(n - 1, F); return v + n; }
fn first<F>() { print(F([4, 5])[0]); }
fn less(a: i64, by: i64 = 2) -> i64 { a - by }
fn find(xs: i64[:], want: i64) -> i64[>..] {
    var seen = 0;
    each(xs) { x, i =>
        defer seen += x;
        guard x >= want;
        if x == want { return [x, i, seen, if i == 2 { return [8]; } else { 0 }]; }
        seen = -seen;
    }
    return [seen];
}
fn blocks(n: i64) -> i64 {
    var t = 0;
    each([1, 2]) { x, i => t += x * i; }
    print(apply(n) { it * 2 }, apply(n) { x => defer t++; if x > 3 { return x from apply; } t }, " ", t);
    print(direct() { [n; 2] }, direct() { three() }, direct() { defer t = 0; [t] });
    print(around(n) { k => var xs = three(); xs.push(k); xs });
    print(around(n) { k => if k == 4 { return [7, k] from around; } [1] });
    fn local(k: i64) -> i64 { t += k; return t; }
    print(twice(n, less, less), twice(n, less) { it }, twice(n, local) { b => t += b; t });
    print(apply(n, local), apply(n, local), t);
    var xs: i64[>..] = [n];
    print(onto(xs) { ys => ys.push(ys.len + t); }, xs);
    print(all(xs) { it > 0 }, all(xs) { it == n }, deep(3) { it - t });
    first() { s: const i64[:] => defer print(s); s }
    xs.append(direct() { if n == 5 { return 50; } [xs.len] });
    xs = direct() { if n == 6 { return 60; } [8] };
    var from = [1, 2]; var other = from[1..]; var r .= from[0];
    each(from) { x, i => r += x; r .= from[1]; other = from[..i]; }
    print(from, other, r);
    print(direct() { defer from[0] = 9; from[..] }, direct() { defer from[0] = 8; from }, from);
    apply(1) { x => each([x, 2]) { y, i => if y == n - 1 { return t; } t += y + i; } 5 }
}

// Integers that a block gives go to another type once they are computed.
fn narrow<F>() -> u8 { F() }
fn others<F>() { let x: i8 = F(); let y: i16 = F(); let w: i64 = F(); print(x, " ", y, " ", w); }
fn large<F>() -> u64 { F() }
fn given<F>(xs: i64[>..]&) { defer print(xs); xs = F(); print(F()); }
fn counted<F>() { F(apply(1) { it }, apply(2) { it }); }
fn adapted(n: i64) {
    let u = narrow() { ~4 }; let v = narrow() { ~4 / 2 };
    print(u, " ", v, " ", narrow() { { 5 } }, " ", narrow() { if n > 1 { 5 } else { 6 } });
    print(narrow() { block { if n > 1 { break 9; } 8 } }, narrow() { match n { 1 => 3, _ => 4 } });
    others() { -5 }
    print(large() { ~4 }, " ", large() { ~4 / 2 });
    others() { if n > 1 { -4 } else { 5 } }
    counted() { x, y => print(x, y); }
    // An array becomes a slice only once the block has been left.
    var a = [1, 2];
    first2() { defer a[1]++; a }
    var g: i64[>..] = [n];
    given(g) { if n == 2 { return; } three() }
    print(block { if n == 1 { break 5; } else if n == 2 { break 6; } 7 });
}
fn first2<F>() { part2(F()); }
fn part2(s: i64[:]) { print(s); }
// What a function captures for one that is called by one that it calls.
fn chain() { var x = 1; fn c() { x++; } fn b() { c(); } fn a() { b(); } a(); print(x); }

fn ordered(n: i64) -> i64, i64 {
    fn leave() { return ({ print("first"); n }), ({ print("second"); n + 1 }) from ordered; }
    defer print("ordered");
    leave();
}

fn main() {
    chain(); let o, o2 = ordered(4); print(o, o2);
    for n in 1..4 { adapted(n); }
    for n in 0..4 { print(ways(n)); }
    for n in 0..3 { print(seen(n)); }
    let a, b, c = results(true); print(a, b, c);
    let d, e, f = results(false); print(d, e, f);
    print(named(true), named(false));
    inside(2); inside(4);
    for bad in [0, 2, 3, 7] { let p, q = parse([1, 2, 3], bad); print(p, " ", q); }
    var xs: i64[>..] = []; print(depth(3, xs), xs);
    for n in -1..3 { print(choose(n)); }
    var two = [2, 3]; let s, n = again(two); print(s, " ", n);
    for want in 0..5 { print(find([1, 3, 2], want)); }
    for n in 2..7 { print(blocks(n)); }
}
