// With the compiler's own generator all of this is right, and with the IR as well. The two have a
// result that is on its way in other places, though, and the arrays below it. So some of these
// functions all come from the same one, and the others do the same to a stack with both.

// What a defer calls takes away what was pushed behind the result, or nothing, or adds nothing.
fn shorten(xs: i64[>..]&, n: i64) { xs.pop_n(n); }
fn adds(xs: i64[>..]&, ys: i64[:]) { xs.append(ys); }
fn few(n: i64) -> i64[>..] { let zs: i64[>..] = []; for i in n { zs.push(i); } return zs; }
fn call(xs: i64[>..]&, n: i64) { xs.append(few(n)); }
fn fail(n: i64) -> i64 {
    if n > 1 { return [9] from build; }
    return n;
}
fn first(xs: i64[>..]&, n: i64) {
    defer { xs.push(7); xs.push(8); }
    let k = fail(n);
    xs.push(k);
}
fn second(xs: i64[>..]&, n: i64) {
    defer { shorten(xs, 0); cuts(xs, xs.len); sets(xs, xs.len); call(xs, 0); }
    defer { shorten(xs, 2); adds(xs, xs[..0]); print(xs); }
    first(xs, n);
}
fn build(n: i64) -> i64[>..] {
    var out: i64[>..] = [1, 10];
    second(out, n);
    return out;
}

// No defer: the return itself takes something away once it has a result, or before that.
fn last(xs: i64[>..]&, n: i64) -> i64 {
    if n > 1 { return [9], xs.pop() from either; }
    return n;
}
fn before(xs: i64[>..]&, n: i64) -> i64 {
    if n > 1 { return xs.pop(), [9] from other; }
    return n;
}
fn other(n: i64) -> i64, i64[>..] {
    var out: i64[>..] = [10, 20];
    let more: i64[>..] = [n, before(out, n)];
    if n == 0 { return 0, more; }
    out.push(n);
    return 1, out;
}
fn either(n: i64) -> i64[>..], i64 {
    var out: i64[>..] = [10, 20];
    let more: i64[>..] = [n, last(out, n)];
    if n == 0 { return more, 0; }
    out.push(n);
    return out, 1;
}

// What it calls for that leaves the array as it was, and can leave the function, too.
fn helps(xs: i64[>..]&, n: i64) -> i64 {
    if n == 0 { return [n, 2], 3 from calls; }
    let k = copy(xs.push(7));
    xs.push(8);
    xs.pop_n(2);
    return k;
}
fn needs(xs: i64[>..]&, n: i64) -> i64 {
    if n != 1 { return [9], helps(xs, n) from calls; }
    return n;
}
fn calls(n: i64) -> i64[>..], i64 {
    var out: i64[>..] = [1, 10];
    let k = needs(out, n);
    out.push(k);
    return out, 0;
}

// Here something stays behind an array that is still there afterwards, until it is cleared or gets shorter.
fn leave(n: i64) -> i64 { if n > 1 { return [9, 9] from past; } return n; }
fn some(n: i64) -> i64[>..] { return [5, leave(n)]; }
fn middle(xs: i64[>..]&, n: i64) { xs.append(some(n)); }
fn past(xs: i64[>..]&, n: i64) -> i64[>..] { middle(xs, n); return [0]; }
fn clears(xs: i64[>..]&) { xs.clear(); }
fn cuts(xs: i64[>..]&, n: i64) { xs.resize(n); }
fn sets(xs: i64[>..]&, n: i64) { xs.resize(n, 4); }
fn again(xs: i64[>..]&, n: i64) { xs = [n]; }
fn picks(xs: i64[>..]&, c: bool) { if c { xs.append([6]); } else { xs.clear(); } }

fn main() {
    for n in 3 {
        let a, k = either(n);
        let j, b = other(n);
        print(build(n), " ", a, " ", k, " ", j, " ", b);
        let c, i = calls(n);
        let v: i64[>..] = [1, 2, 3];
        let d = past(v, n);
        print(c, i, d, v);
        v.append(d[..0]);
        print(v);
        for i in 4 {
            let w: i64[>..] = [1, 2, 3];
            past(w, n);
            if i == 0 { clears(w); } else if i == 1 { cuts(w, 2); } else if i == 2 { sets(w, 2); } else { again(w, 6); }
            w.push(8);
            let e: i64[>..] = [];
            past(e, n);
            picks(e, n == 1);
            e.push(9);
            print(w, e);
        }
    }
}
