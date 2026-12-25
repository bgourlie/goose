// A `return … from` that brings arrays that can grow, past functions that have something to
// do with others on the same stack. The compiler's own generator has most of these wrong.

// A defer adds to the array that the result is behind, with nothing or something being built.
fn fail(n: i64) -> i64 { if n > 1 { return [9, 9] from build; } return n; }
fn fill(xs: i64[>..]&, n: i64) { defer { xs.push(4); print("fill ", xs); } let k = fail(n); }
fn again(xs: i64[>..]&, n: i64) { defer { xs.push(4); print("again ", xs); } xs = [1, 2, 3, fail(n)]; }
fn more(xs: i64[>..]&, n: i64) { defer { print("more ", xs); } xs.append([5, 6, fail(n)]); }
fn build(n: i64, how: i64) -> i64[>..] {
    var out: i64[>..] = [10, 20];
    if how == 0 { fill(out, n); } else if how == 1 { again(out, n); } else { more(out, n); }
    return out;
}

// One function adds two, and the next takes two away.
fn leave(n: i64) { if n > 0 { return [9] from ends; } }
fn adds(xs: i64[>..]&, n: i64) { defer { xs.push(7); xs.push(8); print("adds ", xs); } leave(n); }
fn takes(xs: i64[>..]&, n: i64) { defer { xs.pop(); xs.pop(); print("takes ", xs); } adds(xs, n); }
fn ends(n: i64) -> i64[>..] { let q: i64[>..] = [1, 10]; takes(q, n); return q; }

// The array comes behind another one that is built, and then the way goes on elsewhere.
fn turns(n: i64) -> i64[>..], i64[>..] {
    fn first(xs: i64[>..]&) { return [n, xs.len], { xs.push(n); [xs.len] } from turns; }
    fn last(xs: i64[>..]&) { return [n, xs.pop()], [xs.len, xs.pop(), xs.len] from turns; }
    let a: i64[>..] = [1, 2, 3];
    let qb: i64[>..] = [4, 5, 6];
    if n == 1 { first(a); }
    if n == 2 { last(qb); }
    if n == 3 { first(qb); }
    return a, qb;
}

// The results of a call are handed on, to one that wants another kind.
fn halfway(n: i64) -> i64[>..], i64 {
    var out: i64[>..] = [1, 2];
    fn inner(k: i64) -> i64 { if k > 1 { return [k, k, k], 5 from whole; } return k; }
    fn rebuilds() { defer print("rebuilds ", out.len, out); out = [3, 4, 5, 6, inner(n)]; }
    rebuilds();
    return out, 7;
}
fn whole(n: i64) -> i64[>..<], i64 { return halfway(n); }

// It is given up again: by a break that has another array, a return, and one like it.
fn given(n: i64) -> i64[>..], i64 {
    fn deep(xs: i64[>..]&, k: i64) -> i64[>..] {
        let out: i64[>..] = loop {
            defer print("deep ", xs);
            if k < 9 {
                return [k, 1, 2], (if k == 1 { break [k, 3]; } else if k == 2 { return [xs.len, 4]; } else if k == 3 { return [5], 6 from given; } else { k }) from given;
            }
            break [8];
        };
        xs.push(out.len);
        return out;
    }
    let mine: i64[>..] = [n];
    let got = deep(mine, n);
    return [mine.len, got.len], got[0];
}

// Its function is there more than once, and what it is wanted for differs.
recursive fn down(n: i64, k: i64) -> i64[>..] {
    fn up(xs: i64[>..]&) -> i64 { defer xs.push(k); if n == k { return [n, xs.len] from down; } return n; }
    if n == 0 { return [0]; }
    let u = { let xs: i64[>..] = [7]; up(xs) };
    return into(n, k, u);
}
recursive fn into(n: i64, k: i64, u: i64) -> i64[>..] {
    defer print("into ", u);
    return down(n - 1, k);
}

fn main() {
    for how in 3 { print(build(1, how)); print(build(2, how)); }
    print(ends(0), ends(1));
    for n in 4 { let a, b = turns(n); print(a, b); }
    for n in 1..3 { let a, b = whole(n); print(a, b); }
    for n in 1..5 { let a, b = given(n); print(a, " ", b); }
    given(9);
    for k in 5 { print(down(3, k)); }
    var all: i64[>..] = [1];
    all.append(build(2, 0));
    let some: i64[4] = [1, 2, ends(1).len, 4];
    all = build(2, 1);
    print(all, some);
}
