// Arrays that are built where the caller wants the result, from their declaration on.
fn list(n: i64) -> i64[>..] { var out: i64[>..] = []; for i in n { out.push(i * n); } return out; }
fn held(n: i64) -> i64[>..], i64 { var out: i64[>..] = [n]; out.append(list(n)); out.push(out.len); return out, out.len + out[0]; }

// With other returns, which need nothing of it.
fn other(n: i64) -> i64[>..] {
    let out: i64[>..] = [n, n];
    if n == 1 { return []; }
    out.append(out[..]);
    if n == 2 { return list(3); }
    if n == 3 { return [n, 9]; }
    return out;
}
// Or which read it, or change what it is built of.
fn reads(n: i64) -> i64[>..], i64 {
    var out: i64[>..] = [n, 5];
    if n == 1 { return [out[1], 6], 1; }
    out.push(7);
    if n == 2 { return [8], out[1] + out.len; }
    if n == 3 { return [8], out.len; }
    return out, 4;
}
fn after(n: i64) -> i64, i64[>..], i64 {
    var out: i64[>..] = [n];
    if n == 1 { return out.len, [], 7; }
    if n == 2 { return out[0], [n, n], n; }
    return out[0], out, { let k = out.len; k * 2 };
}
// Or have something else that leads into it.
fn stands(n: i64) -> i64[>..], i64 {
    var out: i64[>..] = [];
    let r .= out.push(n);
    if n > 1 { return [9, 9], r; }
    return out, r;
}
fn sliced(n: i64) -> i64[>..], i64 {
    var out: i64[>..] = [n, n + 1, n + 2];
    let s = out[1..];
    if n > 1 { return [9, 9, 9], s[0] + s.len; }
    return out, s[1];
}
fn led(xs: i64[>..]&, n: i64) -> i64[>..]&[>..], i64 {
    let out: i64[>..]&[>..] = [xs];
    for &x in out[0] { if n > 2 { return [], x; } }
    return out, n;
}

// Two results, of the same array or of different ones.
fn both(n: i64) -> i64[>..], i64[>..] { var a: i64[>..] = [n]; var b: i64[>..] = [n, n]; a.append(b); b.push(4); return a, b; }
fn turned(n: i64) -> i64[>..], i64[>..] { var a: i64[>..] = [n]; let b: i64[>..] = list(n); a.push(1); return b, a; }
fn twice(n: i64) -> i64[>..], i64[>..] { var a: i64[>..] = [n, 3]; return a, a; }
fn crossed(n: i64) -> i64[>..], i64[>..] {
    var a: i64[>..] = [n];
    if n == 1 { return a, a; }
    var b: i64[>..] = [n, n];
    a.push(2);
    if n == 2 { return b, []; }
    return b, a;
}
fn either(n: i64) -> i64[>..] {
    var a: i64[>..] = [n, 1];
    var b: i64[>..] = [n, 2];
    a.append(b);
    if n > 1 { return b; }
    return a;
}

// From one call to the next, always the same place.
fn chain(n: i64) -> i64[>..] { var a: i64[>..] = next(n); a.push(1); return a; }
fn next(n: i64) -> i64[>..] { var b: i64[>..] = [0]; b.append(last(n)); b.push(2); return b; }
fn last(n: i64) -> i64[>..] { var c: i64[>..] = [n]; c = [n, 4, 3]; c.append([n; 600]); while c.len > 5 { c.pop(); } return c; }
fn into(n: i64) -> i64 {
    var xs: i64[>..] = [n];
    xs.append(chain(n));
    xs.append(list(n));
    xs = chain(n + 1);
    for v in list(3) { xs.push(v); }
    return xs.len * 1000 + xs[1] + total(list(4)[..]);
}
fn total(xs: const i64[:]) -> i64 { var s = 0; for x in xs { s += x; } return s; }
recursive fn down(n: i64) -> i64[>..] {
    if n > 0 { return down(n - 1); }
    var end: i64[>..] = [n, 8];
    end.push(9);
    return end;
}

// Of elements of other types.
fn bytes(n: i64) -> u8[>..] { var out: u8[>..] = "ab"; for i in n { out.push(99); } return out; }
fn pairs(n: i64) -> i64[2][>..] { var out: i64[2][>..] = [[n, 1]]; out.push([2, n]); out[0][1] = n; return out; }
fn refs(a: i64&, b: i64&) -> i64&[>..] { let out: i64&[>..] = [a, b]; out.push(a); b = 5; return out; }
fn parts(xs: const i64[:], n: i64) -> const i64[:][>..] { let out: const i64[:][>..] = []; for i in n { out.push(xs[..i]); } return out; }
fn given(xs: i64[>..], n: i64) -> i64[>..] { xs.push(n); return xs; }

fn main() {
    for n in 5 {
        print(list(n), other(n), either(n), down(n), " ", into(n));
        { let a, b = held(n); print("held ", a, b); }
        { let a, b = reads(n); print("reads ", a, b); }
        { let a, b, c = after(n); print("after ", a, b, c); }
        { let a, b = stands(n); print("stands ", a, b); }
        { let a, b = sliced(n); print("sliced ", a, b); }
        { let a, b = both(n); let c, d = turned(n); print("both ", a, b, c, d); }
        { let a, b = twice(n); print("twice ", a, b); }
        { let a, b = crossed(n); print("crossed ", a, b); }
        { let xs: i64[>..] = [n, 5]; let a, b = led(xs, n); print("led ", a, b); }
        var x = n;
        var y = 2;
        print(bytes(n), pairs(n), refs(x, y), parts([n, 2, 3][..], 3), given([n], 4));
    }
}
