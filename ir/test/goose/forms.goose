// What each construct becomes: forms.hir is the HIR of this.

fn both() -> i64, bool { return 1, true; }
fn never() { abort("no"); }

fn values(a: i32, var b: i64) -> i64 {
    let c = a + 1;
    b += c;
    let d: u8 = 1 << 3;
    let e, f = both();
    let g = f && b > 2 || !f;
    print("g ", g, d as! i8);
    return if g { e / b } else { a };
}

fn arms(n: i64) -> i64 {
    if n == 1 { print("one"); } else if n == 2 { return 2; } else { print("more"); }
    match n { 0 => 5, 2..4, 7 => { return 1; }, _ => n }
}

fn loops(n: i64) {
    guard n > 0 else { return; }
    var i = 0;
    while i < n { i++; if i == 3 { continue; } }
    for k: u8 in 250..256 { if k == n { break; } }
    for x, k in -n..n { print(x, k); }
    let last = loop { if i > 9 { break i; } i *= 2; };
    let same = block { if last == 10 { break 0; } last };
    assert(same != 5);
}

fn grown(n: i64) -> i64[>..] { return [n, n]; }
fn pair(n: i64) -> i64[2] { return [n, 2]; }

fn arrays(n: i64, xs: i64[>..]) -> i64[>..] {
    var a = [n, 2];
    a = [a[1], 7];
    let b = a + pair(n);
    var ys: i64[>..] = [n; 3];
    ys.push(b[n]);
    ys.append(if n > 0 { copy(xs) } else { grown(2) });
    ys.append(block { [n, b[0]] });
    // What a branch makes ends with it, and not with the statement.
    print((if n > 0 { grown(2).len } else { 0 }) + grown(3).len, n > 0 && grown(4).len > 0);
    ys = block { if n == 5 { break [5]; } [n, 4] };
    if ys == b { ys.resize(n, 0); }
    for y, i in ys { print(y, i); }
    return block { if n == 6 { return pair(n); } copy(ys) };
}

fn next(xs: i64[>..]&, i: i64) -> i64& { return xs[i]; }
fn name(n: i64) -> const u8[:] { return if n == 0 { "none" } else { "some" }; }

fn references(r: i64&, xs: i64[>..]&, view: i64[:]) {
    r -= 1;
    let e .= xs.push(7);
    e = view[1];
    xs[0]++;
    let f .= next(xs, 1);
    f++;
    var s = view[1..^1];
    s = s[r..];
    var held: i64&[2] = [r, xs[0]];
    held[1] .= e;
    held[1] = view[^2..].len;
    xs.append(s);
    print(r .== e, s == view, held, name(r));
    for &x in xs { x = r; }
    for x in s { print(x); }
    for q in held { q = 1; }
    for &x, i in xs[..2] { x += i; }
}

fn captures(n: i64) -> i64 {
    var total = 0;
    var row = [1, 2];
    fn add(k: i64) { total += k * n; }
    fn twice(k: i64) { add(k); add(k); }
    twice(row[1]);
    // The way to the row reads what the body can change.
    var rows .= row;
    var held: i64[2]&[1] = [rows];
    for x in held[0] { total += x; }
    var many: i64[2][>..] = [row];
    var all .= many;
    for &x, i in all[0] { x = i; }
    return total;
}

fn each<F>(xs: i64[:]) { for x in xs { F(x); } }

fn leaving(xs: i64[>..]&) -> i64[>..], i64 {
    defer xs.push(9);
    var k = 0;
    fn out(v: i64) { defer k = 0; return [v], k from leaving; }
    each(xs) { x =>
        defer k += x;
        if x == 3 { return [k; 2], x; }
        if x > 5 { out(x); }
    }
    xs.append({ defer xs[0] = 1; [k] });
    let view: i64[:] = { defer k = 1; xs[1..] };
    return view, { defer k = 2; k };
}

fn late(c: bool) -> i64 {
    let a: i64;
    var b: i64;
    fn set() { a = 1; b = 2; }
    if c { set(); } else { a = 3; b = 4; }
    return a + b;
}

// Nothing removes its checks here: whether any stay is what the compiler looks at.
checkfree fn proven(xs: i64[4]) -> i64 {
    var sum = 0;
    for i in xs.len { sum += xs[i]; }
    return sum;
}

fn main() {
    print(proven([1, 2, 3, 4]));
    print(late(false));
    print(values(3, 4), arms(7), arrays(1, [8, 9]));
    loops(2);
    var x = 1; var xs: i64[>..] = [2, 3];
    references(x, xs, [4, 5, 6]);
    print(captures(x));
    let ys, k = leaving(xs);
    never();
}
