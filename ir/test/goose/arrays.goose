// Arrays of a fixed size and those that grow, as HIR and by the compiler.

// ---- Of a fixed size ----

fn swap(a: i64[2]) -> i64[2] { return [a[1], a[0]]; }
fn named(var a: u8[3], i: i64) -> u8 { a[i] += 1; a[i] }
fn filled(n: i64) -> i64[3] {
    var a: i64[3];
    for i in 0..3 { a[i] = i * n; }
    return [a[0], a[1], a[2]];
}
fn fixed() {
    let a = [1, 2, 3];
    var b: i64[3] = [4, 5, 6];
    b[1] = a[2];
    b[a[0]] *= 7;
    b[2]--;
    print(a, b, a[0] + b[1], a.len, [7, 8, 9][1], [4, 5].len);
    b = [b[2], b[0], b[1]];
    let c = b;
    b[0] = 0;
    print(b, c, swap(swap([1, 2])), swap([3, 4])[0], filled(5));
    let small: u8[3] = "abc";
    print(small, small[1], named(small, 2), small);
    let m: i64[2][3] = [[1, 2], [3, 4], swap([5, 6])];
    var n = m;
    n[1][0] = 30;
    n[2] = m[0];
    print(m, n, m[1], m[1][0], n[2][1]);
    print([7; 4], [[a[0]; 2]; 2], [swap([1, 2]); 2]);
    print(default<i64[3]>(), default<bool[2][3]>(), default<i64[0]>(), default<u8>(), default<bool>());
    var none = 0;
    let empty: i64[0] = [block { none++; 5 }; 0];
    print(empty, empty.len, none);
}
fn arithmetic(k: i64) {
    var a = [1, 2, 3];
    let b = [k, 5, -7];
    print(a + b, a - b, a * b, b / a, -b, a * 2, b / 2, 60 / a, 2 * a);
    a += b;
    a *= 3;
    a -= [1, 1, k];
    a /= a;
    print(a);
    let m = [[1, 2], [3, 4]];
    print(m + m, -m, m * [[k, 0], [0, k]]);
    let s: u8[2] = [200, 100];
    print(s + s / 100, s / 7);
}
fn equality(k: i64) {
    let a = [1, k];
    var xs: i64[>..] = [1, 2];
    print(a == a, a == [1, 2], a != [1, 2], [1, 2] == a, xs == a, a == xs, xs == [1], xs != copy(xs), xs == xs);
    print([[1, 2], a] == [a, [1, 2]], [a, a] != [a, [1, 3]], [true, false] == [k == 2, false], "ab" == "ab");
    let word: u8[2] = "ab";
    var text: u8[>..] = "ab";
    print(word == "ab", text == "ab", text == word, text == "abc");
}

// ---- That grow ----

fn squares(n: i64) -> i64[>..] {
    var xs: i64[>..] = [];
    for i in 0..n { xs.push(i * i); }
    return copy(xs);
}
fn total(xs: i64[>..]) -> i64 { var t = 0; for x in xs { t += x; } return t; }
fn eaten(var xs: i64[>..<]) -> i64 { var t = 0; while xs.len > 0 { t = t * 10 + xs.pop(); } return t; }
fn grow() {
    var xs: i64[>..<] = [1, 2];
    xs.push(3);
    print(xs, xs.push(4), xs.len, xs.pop(), xs);
    xs.append([5, 6]);
    xs.append(squares(3));
    xs.append(xs);
    xs.append(swap([8, 9]));
    print(xs, xs[xs.len - 1]);
    xs.pop_n(9); print(xs);
    xs.resize(9, 7); print(xs);
    xs.resize(3, 8); print(xs);
    xs.resize(2); print(xs);
    xs[0] = xs[1] + 1; xs[1]++; print(xs);
    xs.clear(); print(xs, xs.len);
    xs = [3, 4]; print(xs);
    xs = squares(4); print(xs);
    xs = swap([1, 2]); print(xs);
    xs.append(&xs); print(xs);
}
fn taken() {
    let xs = squares(5);
    print(total(copy(xs)), total([1, 2, 3]), total(squares(3)), total([4; 4]), eaten([1, 2, 3]));
    var text: u8[>..] = "abc"; text.append("de"); text.push(102);
    print(text, text.len, text[1]);
    var rows: i64[2][>..] = [[1, 2], [3, 4]];
    rows.push(rows[0]); rows[2][1] = 5; rows[0] += rows[1];
    print(rows, rows.len, rows[2], rows[2][1], rows.pop()[1]);
    var some = []; some.push(true); some.append([false; 2]); print(some);
}

// ---- Loops ----

fn loops() {
    var a = [1, 2, 3];
    for x, i: u8 in a { a[2] = 9; print(x, i); }
    for x in [4, 5] { if x == 5 { break; } print(x); }
    for c, i in "xyz" { if i == 1 { continue; } print(c, i); }
    var xs: i64[>..] = [1, 2];
    for x, i in xs { if x < 5 { xs.push(x + 2); } print(x, i, xs.len); }
    for x in squares(3) { for y in xs { if y == x { print(x); } } }
    let m = [[1, 2], [3, 4]];
    for x in m[1] { print(x); }
    var n = 0;
    while [n, n] != [2, 2] { n++; }
    while xs.len > 0 && xs.pop() != 3 { n += 1; }
    print(n, xs);
}

// ---- Values from blocks, and exits ----

fn seven() -> i64[>..] { print("seven"); return [7, 8]; }
fn pick(n: i64) -> i64[>..] {
    return if n == 0 { seven() } else if n == 1 { [1; 3] } else { block { if n == 2 { break swap([1, 2]); } return [n]; } };
}
fn chosen(n: i64) {
    let a = if n > 1 { [n, 2] } else { [3, n] };
    let xs: i64[>..] = match n { 0 => [], 1 => seven(), 2 => a, _ => { var ys = pick(n); ys.push(5); copy(ys) } };
    var zs: i64[>..] = [0];
    zs = if n == 1 { pick(n) } else { [n, zero()] };
    print(a, xs, zs, pick(n));
    zs.append(if n == 1 { pick(n) } else { squares(zs.len) });
    zs.append(block { zs.push(4); if n == 2 { break [50]; } [zs.len] });
    print(zs);
}
fn zero() -> i64 { return 0; }
fn inner(c: bool) -> i64[>..] { return block { return [if c { break seven(); } else { 9 }]; }; }
fn dropped(n: i64) -> i64[>..] {
    var xs: i64[>..] = [9, 9];
    for i in 0..3 {
        xs = [i, if i == n { break; } else { 5 }];
    }
    let ys: i64[>..] = [1, if n == 4 { return copy(xs); } else { 2 }];
    xs.append([ys.len, if n == 5 { return [n]; } else { xs.len }]);
    xs.append(block { xs.append([1, if n == 1 { break [60]; } else { 2 }]); [70] });
    let k = total(if n == 2 { return [2, 2]; } else { copy(ys) });
    xs.push(if n == 3 { return [3, 3, 3]; } else { k });
    return copy(xs);
}
fn emptied(n: i64) -> i64[>..] {
    var xs: i64[>..] = [9];
    loop {
        xs = if n == 0 { break; } else if n == 1 { [1] } else { [if n == 2 { break; } else { n }] };
        break;
    }
    return copy(xs);
}

// ---- Several results ----

fn three(c: bool) -> i64[>..], i64, i64[>..] { return [1, 2], 5, if c { seven() } else { [3] }; }
fn passed(c: bool) -> i64[>..], i64, i64[>..] { return three(c); }
fn narrow() -> i64[2], u8 { return [1, 2], 3; }
fn between() -> i64[2], i64[>..], i64[1] { return [1, 2], [3], [4]; }
fn growing() -> i64[>..], i64[>..], i64[>..] { return between(); }
fn said(n: i64) -> i64 { print("said", n); return n; }
fn inturn() -> i64[>..], i64, i64[>..] { return [said(1)], said(2), [said(3)]; }
fn taking(a: i64, xs: i64[>..], b: i64) -> i64 { return a + xs.len + b; }
fn wide() -> i64[>..], i64 { return narrow(); }
fn sums(n: i64) -> i64[>..], i64[>..] { return [n, 1], [n, 2]; }
fn several() {
    print(three(true), narrow(), three(false).len);
    let a, b, c = passed(false);
    var d, e = wide();
    d.push(e);
    print(a, b, c, d);
    var xs: i64[>..] = [1]; var ys: i64[>..] = [2];
    xs, ys = sums(xs[0] + ys[0]);
    print(xs, ys);
    loop { xs, ys = sums(if ys.len == 2 { break; } else { 8 }); }
    print(xs, ys);
    three(true);
    print(growing(), inturn(), taking(said(4), [said(5)], said(6)));
}

// ---- When each operand is evaluated ----

fn order() {
    var xs: i64[>..] = [1];
    print(xs == (block { xs.push(2); copy(xs) }), xs);
    xs = [1];
    print(xs == (block { xs[0] = 5; copy(xs) }), xs);
    xs = [1];
    xs.append([xs.push(2), xs.len]); print(xs);
    xs.resize(1, block { xs.push(2); 9 }); print(xs);
    xs.push(xs.push(3) + xs.len); print(xs);
    xs[xs.len - 1] = block { xs.push(6); xs.len }; print(xs);
    xs[0] += block { xs[0] = 40; 2 }; print(xs);
    var q = [1, 2];
    print(q == (block { q[0] = 5; [1, 2] }), q);
    q = [1, 2];
    print(xs == [0] || q == [1, 2] && q + (block { q[1] = 7; [1, 1] }) == [2, 3], q);
    let ys: i64[>..] = [9, 2];
    print(q == (block { q[0] = 9; copy(ys) }), q);
    q += block { q[0] = 5; [10, 20] }; print(q);
    q *= block { q[0] = 5; 2 }; print(q);
    q = [q[1], block { q[0] = 6; q[0] }]; print(q);
    print((&q) + (block { q[0] = 1; [0, 0] }), q == (block { q[0] = 6; [1, 6] }), (&q) == (block { q[0] = 1; [1, 6] }));
    // What the length is when it is needed.
    var zs: i64[>..<] = [1, 2, 3];
    zs.append([zs.len, block { zs.push(5); zs.len }]); print(zs);
    zs.pop_n(block { zs.push(5); 6 }); print(zs);
    zs.resize(zs.len + 2, block { zs.push(5); 9 }); print(zs);
    let n = zs.len;
    zs.append(block { zs = [5, if n > 1 { break [8]; } else { 6 }]; [4] }); print(zs);
}

// What a block gives is appended once it has been left, but no array that can grow
// may be held while a function calls itself.
recursive fn walk(out: i64[>..]&, n: i64) -> i64 {
    if n == 0 { return 0; }
    out.append(block { [n, walk(out, n - 1)] });
    return (if n > 1 { made(n).len } else { 0 }) + walk(out, 0) + n * 10;
}
fn made(n: i64) -> i64[>..] { return [n, n]; }
fn nested(n: i64) {
    let a = [[n, 7], [5, n]]; let b = [[1, 2], [3, 4]];
    print(a - b, 2 * a, a * 2, -b, b / [[1, 1], [2, 2]]);
}

fn main() {
    var out: i64[>..] = []; print(walk(out, 3), " ", out); nested(3);
    fixed();
    arithmetic(2);
    equality(2);
    grow();
    taken();
    loops();
    for n in 0..5 { chosen(n); print(dropped(n), emptied(n)); }
    print(dropped(5), dropped(6), inner(true), inner(false));
    several();
    order();
}
