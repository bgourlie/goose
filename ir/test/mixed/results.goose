// Arrays that grow, as results: they are built where the caller wants them.
fn upto(n: i64) -> i64[>..] { let v: i64[>..] = []; for i in n { v.push(i * i); } return copy(v); }
fn pair(n: i64) -> i64[>..], i64, i64[>..] { return [n, n + 1], n * 2, [n; 3]; }
fn mixed(n: i64) -> i64, u8[>..], bool, i64[2][>..], i64[2] { return n, "text", n > 2, [[n, 1], [2, n]], [n, 7]; }
fn word(n: i64) -> u8[>..] { let a, b, c, d, e = mixed(n); return copy(b); }
fn nothing(n: i64) -> i64[>..] { if n > 2 { return []; } return [n]; }
fn handed(n: i64) -> i64[>..] { return if n & 1 == 0 { upto(n) } else { nothing(n) }; }
fn around(n: i64) -> i64[>..] { return [1, n, upto(3)[2]]; }
fn copied(n: i64) -> i64[>..], i64 {
    let v: i64[>..] = [n, n + 1];
    let w = upto(n);
    v.append(w);
    return copy(v), v.len + w.len;
}
// What comes after a result needs counters of its own: a remainder, and an array of a fixed size.
fn counters(n: i64) -> i64[>..], i64, i64[3] { return [n, 2], (n + 5) % 3, [n; 3]; }
// A call that can take the place of a result that is there already.
fn replaced(n: i64) -> i64[>..], i64 {
    fn leave(k: i64) -> i64 { if k > 2 { return [k; 3], k from replaced; } return k; }
    return [n, 1], leave(n);
}
// A later result makes the array longer or shorter that the other generator has in the place of
// this one. How long this one is, it says itself.
fn longer(n: i64) -> i64[>..], i64 { let v: i64[>..] = [n]; return v, { v.push(7); v.len }; }
fn shorter(n: i64) -> i64[>..], i64 { let v: i64[>..] = [n, n]; return v, { v.pop(); v.len }; }
// The same of the second one, and a call that gives only the second of two.
fn lengths(n: i64) -> i64[>..], i64[>..], i64 { let v: i64[>..] = [n]; let w: i64[>..] = [n, 1]; return v, w, { v.push(2); w.push(7); w.len }; }
fn second(n: i64) -> i64[>..], i64[>..] { return [n, n + 1], upto(n); }
fn moved(n: i64) -> i64[>..] {
    fn size(a: i64[>..]) -> i64 { return a.len; }
    var to: i64[>..] = [9];
    let a, b = longer(n);
    let c, d = shorter(n);
    to.push(a.len * 100 + b * 10 + c.len);
    fn kept(n: i64) -> i64[>..] { let a, b = longer(n); return copy(a); }
    to.push(size(kept(n)));
    var e: i64[>..] = [];
    e, to[0] = shorter(n);
    to.append(e);
    to.push(8);
    return copy(to);
}
// What only hands on where its results go.
recursive fn last(n: i64, m: i64) -> i64[>..] { if n == 0 { return [m, m]; } return last(n - 1, m ^ n); }
fn twice(n: i64, m: i64) -> i64 {
    recursive fn down(n: i64, m: i64) -> bool, i64[>..], i64, i64[2], u8[>..] {
        if n == 0 { return m > 2, [m], m, [m, 1], "end"; }
        return down(n - 1, m + n);
    }
    let a, b, c, d, e = down(n, m);
    return (if a { 1000 } else { 0 }) + b[0] * 100 + c + d[1] + e.len;
}
// Where they go can be what the call reads.
fn aliased(n: i64) -> i64 {
    var seen = 1;
    var xs: i64[>..] = [1, 2, 3];
    fn give(k: i64) -> i64, i64[>..], i64 { return k, [k, xs.len, seen], xs.len * 100 + seen; }
    fn hand(k: i64) -> i64, i64[>..], i64 { return give(k); }
    var y = 0;
    seen, xs, y = hand(n);
    y, xs, seen = hand(y);
    return seen * 1000 + xs[1] * 100 + xs[2] + y;
}
fn shrinks(n: i64) -> i64[>..<] { var a: i64[>..<] = [n, n + 1, n + 2]; a.pop(); return copy(a); }
// Of references, and from a function that is not made into MIR.
fn refs(p: i64&) -> i64&[>..] { defer p += 1; return [p, p]; }
fn after(n: i64) -> i64 { var x = n; let a: i64[>..] = [n]; a.append(upto(n)); let r = refs(x); for q in refs(x) { a.push(q); } return a.len * 100 + r[1] + a[a.len - 1]; }

// A result is not there for the caller before all of them are.
fn both(n: i64) -> i64, i64 {
    var x: i64[>..] = [7, 7, 7];
    var seen = 0;
    fn f(k: i64) -> i64[>..], i64 { return [k, k], x.len * 10 + k; }
    x, seen = f(n);
    return x.len * 100 + x[0], seen;
}
fn within(n: i64) -> i64[>..] {
    var xs: i64[>..] = [n, 1];
    xs.append(turned(xs));
    xs.append(turned(xs));
    let ys = turned(xs[1..]);
    xs = turned(ys);
    xs.push(sum(turned(xs)));
    return copy(xs);
}
fn turned(xs: i64[:]) -> i64[>..] { let v: i64[>..] = []; for i in xs.len { v.push(xs[xs.len - 1 - i]); } return copy(v); }
fn sum(xs: i64[:]) -> i64 { var s = 0; for x in xs { s = s * 3 + x; } return s; }

// The stack is handed on through a recursion, or each has one of its own.
recursive fn far(n: i64, m: i64) -> i64[>..] { if n == 0 { return [m, m]; } return far(n - 1, m + n); }
recursive fn collect(n: i64, to: i64[>..]&) -> i64[>..] {
    if n == 0 { return [100]; }
    to.push(n);
    if n & 1 == 1 { return collect(n - 1, to); }
    to.append([n, n]);
    return if to.len > 4 { [n, to.len] } else { collect(n - 2, to) };
}

// By value: the array is the callee's, and the caller only takes back the place.
fn eats(xs: i64[>..], k: i64) -> i64 { for i in k { xs.push(i); } return sum(xs) + xs.len; }
fn two(k: i64, xs: i64[>..], c: bool, ys: u8[>..], m: i64) -> i64 {
    if c { xs.append([k, m]); }
    ys.push(33);
    fn more() -> i64 { xs.push(ys.len); return xs.len; }
    return more() * 1000 + more() + xs[0] + ys[ys.len - 1];
}
fn given(n: i64) -> i64 {
    let own: i64[>..] = [n, n];
    let left = eats(copy(own), 3) + eats([n], n) + eats(upto(n), 1);
    return left * 10 + own.len + two(n, upto(2), n > 1, "abc", 5) + two(n, [9], n > 2, word(n), n);
}
fn refilled(var xs: i64[>..]) -> i64[>..], i64 { let n = xs.len; xs = upto(n); xs.push(8); return copy(xs), xs.len; }
fn passes(n: i64) -> i64[>..] { let a, k = refilled([n, n, n]); a.push(k); return copy(a); }

fn uses(n: i64) -> i64 {
    var s = upto(n).len;
    for x in handed(n) { s = s * 2 + x; }
    upto(5);
    let a, b, c = pair(n);
    let d, e, f, g, h = mixed(n);
    s += a.len + b + c.len * 7 + d + e.len + g[1][1] + h[1];
    if f { s += 1000; }
    return s + around(n)[2];
}

fn main() {
    for n in 5 {
        print(upto(n), " ", nothing(n), " ", handed(n), " ", around(n), " ", uses(n));
        let a, k = copied(n);
        let x, y = both(n);
        let c = shrinks(n);
        c.pop();
        print(a, " ", k, " ", c, " ", x, " ", y, " ", within(n), " ", after(n));
        let d, e, f = counters(n);
        let g, h = replaced(n);
        print(d, " ", e, " ", f, " ", g, " ", h);
        let i, j = longer(n);
        let l, o = shorter(n);
        print(i, " ", j, " ", l, " ", o, " ", moved(n), " ", last(n, 1), " ", twice(n, 1), " ", aliased(n));
        let p, q, r = lengths(n);
        let s, t = second(n);
        print(p, " ", q, " ", r, " ", s, " ", t);
        var to: i64[>..] = [];
        print(far(n, 1), " ", collect(n, to), " ", to, " ", given(n), " ", passes(n));
    }
}
