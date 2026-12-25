// A `return … from` that brings arrays that can grow. With the compiler's own generator all of
// this is right, too, so that it can have any of these functions.

// Past a function with an array of its own, one with a named result, and one that builds a result.
fn finds(xs: i64[:], x: i64) -> i64 { for y, i in xs { if x == y { return [i, x], x + 1 from search; } } return -1; }
fn own(xs: i64[:], x: i64) -> i64 { let ys: i64[>..] = [x, 0]; ys.append(xs); return finds(ys[2..], x) + ys.len; }
fn named(xs: i64[:], x: i64) -> i64[>..] { let out: i64[>..] = [7, 7, 7]; out.push(own(xs, x)); return out; }
fn part(xs: i64[:], x: i64) -> i64[>..], i64 { return [1, 2, own(xs, x), 3], own(xs, x + 1); }
fn search(xs: i64[:], x: i64, how: i64) -> i64[>..], i64 {
    let mine: i64[>..] = [8];
    if how == 0 { mine.append(named(xs, x)); }
    if how == 1 { return part(xs, x); }
    if how == 2 { let a, b = part(xs, x); mine.append(a); mine.push(b); }
    mine.push(own(xs, x));
    return mine, 0;
}

// With defers that have nothing to do with these arrays, and that do.
fn twice(n: i64) -> i64[>..], u8[>..] {
    fn ends(k: i64) -> i64 { if k > 2 { return [k, n], "from ends" from twice; } return k; }
    fn says(k: i64) -> i64 { defer print("says ", k); return ends(k) * 2; }
    fn holds(k: i64) -> i64 {
        let zs: i64[>..] = [k];
        defer { zs.push(k); print("holds ", zs); }
        return [k, says(k)].len + zs.len;
    }
    let left: i64[>..] = [holds(n), says(n - 1)];
    return left, "done";
}

// It ends in one that is called again on the way, or in that which has called it.
recursive fn deep(n: i64, to: i64) -> i64[>..] {
    fn out(k: i64) -> i64 { if k == to { return [k, k + 1] from deep; } return k; }
    if n > 5 { return [0]; }
    if out(n) == 4 { return [out(5), out(6)]; }
    return deep(n + 1, to);
}

// To whatever wants them: a line, an argument, a T[n], one that grows, and nothing.
fn wants(n: i64) {
    let xs = [3, 1, 4, 1, 5];
    let a, b = search(xs, n, n & 3);
    print(a, " ", b);
    let c, _ = search(xs, n + 1, 0);
    var d: i64[>..] = deep(0, n);
    d.append(deep(1, n));
    d.append([1, deep(2, n).len]);
    d = deep(3, n);
    let e: i64[2] = [deep(4, n)[0], c.len];
    print(c, d, e);
    deep(0, n);
}

// One call can be left for several functions: that want two arrays, one, and none.
fn both(n: i64) -> i64[>..], i64[>..] { let a = one(n); return a, [7]; }
fn one(n: i64) -> i64[>..] { return [n, count(n)]; }
fn count(n: i64) -> i64 { let mine: i64[>..] = [n]; past(mine, n); return mine.len; }
fn past(xs: i64[>..]&, n: i64) { defer xs.push(1); goes(xs, n); }
fn goes(xs: i64[>..]&, n: i64) {
    defer xs.push(2);
    if n == 1 { return [2; 30], [3; 50] from both; }
    if n == 2 { return [1, 11, 111] from one; }
    if n == 3 { return 4 from count; }
}
fn either(n: i64) -> i64[>..] { return [n, single(n)]; }
fn single(n: i64) -> i64 { let mine: i64[>..] = [n]; beyond(mine, n); return mine.len; }
fn beyond(xs: i64[>..]&, n: i64) { defer xs.push(1); ends(n); }
fn ends(n: i64) { if n == 1 { return [1, 11] from either; } if n == 2 { return 5 from single; } }

// Elements of other sizes, brought out of a function that gives others.
fn wide(n: i64) -> i64[2][>..], u8[>..], i32[>..] { let a: i64[2][>..] = [[n, 1]]; let k = narrow(n); print(k); return a, "wide", [5]; }
fn narrow(n: i64) -> u8[>..] { let out: u8[>..] = "abc"; defer print("narrow ", n); if n > 1 { return [[n, 1000], [2000, 3000], [4000, n]], "narrow", [100000, 200000, 300000] from wide; } return copy(out); }

// What is being appended to an array of another function is given up, and something is done after that.
fn adds(n: i64, log: i64[>..]&) -> i64[>..] {
    var out: i64[>..] = [1, 2];
    fn inner(k: i64) -> i64 { if k > 1 { return [k, k, k] from adds; } return k; }
    fn more() { out = [n, inner(n)]; }
    fn logs() { defer log.push(n); keeps(); more(); }
    fn keeps() { let zs: i64[>..] = [n, if n > 3 { inner(n) } else { 0 }]; zs.append([1, if n > 3 { inner(n) } else { 0 }]); }
    logs();
    return out;
}
// Just what a call gives, before which or in which it can be left.
fn takes(n: i64) -> i64[>..] {
    fn three(k: i64) -> i64[>..] { return [k; 3]; }
    fn handed(k: i64) -> i64[>..] { if k == 1 { return [k, 5, 5] from takes; } return [k]; }
    fn gives(k: i64) -> i64[>..] { return three(if k == 2 { return [k, k] from takes; } else { k }); }
    fn hands(k: i64) -> i64[>..] { return handed(k); }
    let a: i64[>..] = [3];
    a.append(gives(n)); a.append(hands(n));
    return a;
}

// All of twice has to come from the same generator, but for ends. Here nothing does that comes from the IR, but for leaf:
// grows has a copy that is not printed yet.
fn halves(n: i64, log: i64[>..]&) -> i64[>..] {
    var out: i64[>..] = [1, 2, 3];
    fn leaf() -> i64 { if n > 1 { return [n, 0, n] from halves; } return n; }
    fn grows() -> i64 { if n > 0 { defer out.push(n); let xs: i64[>..] = []; xs.append({ let t: i64[>..] = [n]; copy(t) }); return leaf() + xs.len; } return 0; }
    fn after() { if n < 9 { defer log.push(n); grows(); } }
    after();
    return out;
}

// No stack is needed for what is on its way here, because nothing gets longer on the one where it is.
fn tidy(n: i64) -> i64[>..] {
    var out: i64[>..] = [1, 2, 3];
    fn longer(xs: i64[>..]&) { xs.push(n); }
    fn more(x: i64&) { x += 1; }
    fn own() { let zs: i64[>..] = [n]; defer longer(zs); if n == 1 { return [n, zs.len] from tidy; } }
    fn counts(x: i64&) { defer more(x); if n == 2 { return [n, x] from tidy; } }
    var k = n;
    own(); counts(k);
    return out;
}

fn main() {
    for n in 9 { wants(n); }
    for n in 5 { let a, b = twice(n); print(a, " ", b); }
    for n in 5 { let c, d = both(n); print(c, d); }
    var xs: i64[>..] = [1, 2, 3, 4, 5, 6]; xs.append(either(1)); print(xs);
    for n in 2..4 { xs = either(n); print(xs); }
    var sum = 0;
    for n in 400 { let c, d = both(1); sum += c.len + d.len; }
    for n in 1..3 { let c, d, e = wide(n); print(c, " ", d, " ", e); }
    let log: i64[>..] = [];
    for n in 1..4 { print(adds(n, log), log); }
    for n in 4 { print(takes(n)); }
    for n in 4 { print(halves(n, log), log); }
    for n in 4 { print(tidy(n)); }
    print(sum);
}
