// Where references and slices lead, as roots.hir has it: into one of several, into
// what a class of parameters stands for, into text, nowhere, or into something that
// lasts long enough.
fn both(xs: i64[>..]&, ys: i64[>..]&, n: i64) { xs.push(n); ys.push(xs.len); xs.push(ys.len); }
fn pick(a: i64&, b: i64&, first: bool) -> i64& { return if first { a } else { b }; }
fn word(n: i64) -> u8[:] { if n > 0 { return "some"; } return "none"; }
fn largest(rows: i64&[3]) -> i64& {
    var best .= rows[0];
    for r in rows { if r > best { best .= r; } }
    return best;
}
recursive fn after(s: i64[:], n: i64) -> i64[:] {
    if n == 0 { return s; }
    return after(s[1..], n - 1);
}
fn gather(from: i64[>..]&, big: i64) -> i64&[>..], i64 {
    var found: i64&[>..] = [];
    for &x in from { if x >= big { found.push(x); } }
    return found, from.len;
}
// The checker has n for what s may lead to, for want of anything better. It is no array.
fn guessed() { var n = 1; var none: i64[:][>..] = []; for s in none { let t = s; print(t); n++; } print(n); }
// It never returns, and nothing is known of what it gives.
recursive fn deeper(n: i64) -> i64& { let r .= deeper(n + 1); return r; }
// What the arrays were given, and what comes to be in them.
fn exchange(var p: i64&[>..], var q: i64&[>..]) { let t .= p[0]; p.push(q[0]); q.push(t); print(p, " ", q); }

// In a call from here the two can be one array, which only the call of `apart` shows.
fn grown(p: i64[>..]&, q: i64[>..]&) { p.push(1); print(p, q); }
fn apart(p: i64[>..]&, q: i64[>..]&) { grown(p, q); }
// What s shows has no name here.
fn either(s: i64[:]&, p: i64[:], first: bool) -> i64 { let r: i64& = if first { s[0] } else { p[0] }; return r; }
// Of p, which is empty in one call, the checker only knows how long what it has lasts.
fn filled(var p: i64&[>..], c: i64&) { p.push(c); let r .= p[p.len - 1]; print(r, p); }
// Of one array, or of several.
fn sum(h: i64&[2]) -> i64 { let r .= h[0]; let s .= h[1]; return r + s; }
fn ends(xs: i64[>..]&, ys: i64[>..]&) -> i64&, i64& { return xs[0], ys[ys.len - 1]; }

fn main() {
    var a: i64[>..] = [1]; var b: i64[>..] = [2];
    both(a, b, 5); both(b, a, 6);
    print(a, " ", b);
    let p .= pick(a[0], b[0], false); p = 9;
    var s = a[..]; print(after(s, 2)); s = b[1..]; print(s, after(s, 1));
    var r .= a[1]; let held: i64&[3] = [a[0], b[0], r];
    let most .= largest(held); most += 100; r .= b[1]; r = 0;
    print(a, " ", b);
    var none: i64&[>..] = []; print(none.len, word(none.len), word(1));
    fn nested(x: i64&) -> i64& {
        r .= x;
        if x > 5 { return r; }
        return a[0];
    }
    let q .= nested(b[0]); q += 1; let k .= nested(a[0]); k += 2;
    let found, n = gather(b, 3); found[0] = 77;
    print(a, " ", b, " ", found, n, r);
    guessed();
    var n = 1; var m = 2; if n > m { print(deeper(0)); }
    let g: i64&[>..] = [n]; let k: i64&[>..] = [m]; exchange(copy(g), copy(k));
    var c: i64[>..] = [1]; var d: i64[>..] = [2]; var one_of .= d; if c.len == 1 { one_of .= c; } apart(one_of, c);
    let v = [1, 2]; let w = [3]; let view = v[..]; print(either(view, w[..], true));
    let one: i64&[2] = [c[0], c[1]]; print(sum(one)); { let e = 4; let two: i64&[2] = [c[0], e]; print(sum(two)); }
    let x, y = ends(c, d); print(x, y);
    let empty: i64&[>..] = []; filled(copy(empty), x); let some: i64&[>..] = [y]; filled(copy(some), x);
    // Another function's variables, and what one of them leads to.
    var now .= c; fn show() { let at .= now; print(at); } show(); now .= d; show();
}
