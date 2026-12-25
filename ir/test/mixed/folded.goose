// Values that stand where they are used, and have no variable in the C (ir/fold.h), and those that need one.
// mixed.py counts the variables.
fn plain(a: i64, b: i64, xs: i64[:]) -> i64 { return (a * 3 + b) ^ (xs.len - a); }
fn chain(a: i64) -> i64 { return ((((((((((((a + 1) * 3) ^ 5) + 2) * 7) & 1048575) - 9) | 64) * 11) + 4) ^ 21) * 13) + a; }
fn stores(xs: i64[:], var a: i64) -> i64 { a = a * 2 + 1; xs[1] = a - xs[0]; if xs[1] > a { a = -a; } return a; }
fn hands(a: i64, b: i64) -> i64 { return plain(b, a + 1, [a, b]) + chain(b * 2); }
recursive fn down(a: i64, b: i64) -> i64 { return if b < 1 { a } else { down(a + b, b - 1) }; }
// Numbers of all sizes stay what they are, also within an expression.
fn wraps(a: u8, b: i8, c: u16, d: i32, e: u64) -> i64 {
    let f = (a as i64 * 3) as! u8;
    let g = (b as i64 * 3) as! i8;
    let h = (c as i64 * 3) as! u16;
    let i = (d as i64 * 3) as! i32;
    return f as i64 + g + h as i64 * 2 + i as i64 * 3 + ((e >> 60) as i64 << 3) + (if f > 200 { 1 } else { 0 }) + (~(f as i64) & 7);
}
// Each kind of operation, and each that takes what others give.
fn sizes(a: u8, b: u32) -> i64 { return (~a) as i64 + ((a as i64 * 3) as! u8) + (~(b as i64)); }
fn kinds(a: i64, b: i64, c: u8) -> i64 {
    var n = 0;
    if !(~(-(a + b) << 2) >= b) { n += 1; }
    if (a - b) as! u8 != c { n += 2; }
    if a * 3 <= n { n += 4; }
    return n;
}
fn takers(xs: i64[:], ys: i64[>..]&, x: i64&, n: i64) { var s = xs; var t = s; var r .= ys; r.push(5); var q .= x; q = 6; let u = [t]; let v = [n + 1]; ends(s); }
fn squared(xs: i64[:]) -> i64 { var s = xs; return s.len * s.len; }
fn rest(var xs: i64[>..]) { ends(xs[1..]); }
fn ends(xs: i64[:]) { xs[xs.len - 1] += 1; }

// Each of these is read before it changes, and used after that.
fn three(a: i64, b: i64, c: i64) -> i64 { return a + b * 100 + c * 10000; }
fn stored(var x: i64) -> i64 { return three(x, { x = x * 2 + 5; 1 }, x); }
fn element(xs: i64[:]) -> i64 { return three(xs[0], { xs[0] = 9; 1 }, xs[0]); }
fn pushed(xs: i64[>..]&) -> i64 { return three(xs.len, { xs.push(7); xs.push(8); 1 }, xs.len); }
fn called(var x: i64) -> i64 {
    fn bump() -> i64 { x += 3; return 1; }
    return x + bump() * 100 + x * 10000;
}
fn deferred(x: i64&) -> i64 { defer x += 50; return x + 1; }
fn branch(var x: i64, c: bool) -> i64 { return three(x, if c { x = 3; 1 } else { 2 }, x); }
fn matched(var x: i64) -> i64 { return match x { 1 => { x = 7; x + 1 }, 2 => { x = 1; x + 2 }, _ => { x = 2; x * 10 } }; }
fn swapped(var x: i64, var y: i64) -> i64, i64 { fn turn() -> i64, i64 { return y, x; } x, y = turn(); return y + 1, x + 1; }
fn around(var n: i64) -> i64 { var s = 0; for i in n { n -= 1; s += n + i * 100; } return s; }
fn limit(xs: i64[>..]&) -> i64 { for i in xs.len { xs.push(i + xs.len * 100); } return xs[xs.len - 1]; }
fn views(xs: i64[:], ys: i64[:]) -> i64 { var s = xs; return three(s[0], { s = ys; 1 }, s[0]) + s.len; }
fn shorter(xs: i64[:]) -> i64 { var s = xs; return three(s.len, { s = s[1..]; 1 }, s.len); }
fn shortened(var s: i64[:]) -> i64 { return three(s.len, { s = s[1..]; 1 }, s.len); }
fn total(xs: i64[:]) -> i64 { var t = 0; for i in xs.len { if i + 1 < xs.len { t += xs[i + 1] * xs.len; } } return t; }
fn follows(xs: i64[:], i: i64) -> i64 { var r .= xs[0]; let j = i; return three(r, { r .= xs[j]; 1 }, r); }
fn appended(xs: i64[>..]&) -> i64 { xs.push(xs.len * 2); xs.push(xs[0] + xs.len); xs.append([xs.len, xs[1]]); return xs[xs.len - 1] + xs[xs.len - 2] * 100; }
// What is between them stands in no block of its own, or an inner one gives the value.
fn scoped(var x: i64) -> i64 { return three({ let y = 2; x }, { x = 5; 1 }, x); }
fn listed(var x: i64) -> i64 { return three(x, [{ x = 5; x }, 2].len, x); }
fn looped(var x: i64) -> i64 { return three(x, loop { x += 1; if x > 5 { break x; } }, x); }
fn popped(var xs: i64[>..]) -> i64 { return three(xs.len, xs.pop(), xs.len); }
fn longer(n: i64) -> i64 { var xs: i64[>..] = [n, n + 1]; return three(xs.len, xs.push(7), xs.len); }
// The array stays the one that it was when its turn came.
fn joined(xs: i64[>..]&, ys: i64[>..]&) -> i64 { var r .= xs; r.append([7, { r .= ys; 8 }]); return xs.len * 10 + ys.len; }
fn anew(n: i64) -> i64 { var xs: i64[>..] = [n]; var ys: i64[>..] = [n, n]; var r .= xs; r = [5, 5, { r .= ys; 6 }]; return xs.len * 10 + ys.len; }
// The variables of these are needed for something else before they are used.
fn elements(i: i64) -> i64 { let xs = [1, 2, 3, 4]; return three(xs[i + 2], xs[i - 1], xs[i + 1]); }
fn kept(xs: i64[>..]&, var y: i64, n: i64) -> i64 { for _ in n { xs.push(y); } return three(xs.len * 2, y, n / 2); }

// Arrays that are only filled.
fn filled<T>(x: T, n: i64) { var xs: T[>..] = []; xs.resize(n, x); print(xs.len, " ", xs); }
fn between(xs: i64[>..]&, lo: i32, hi: i32) { for i in lo..hi { xs.push(i); } }
fn more(n: i64) {
    var xs: u8[>..] = [49, 50];
    for _ in n { xs.push(51); }
    xs.append([52; 5]);
    xs.append(if n > 2 { [53 as! u8; 3] } else { [54 as! u8, 55, 56] });
    var ys: i64[>..] = [];
    for i in n { ys.push(i); }
    for _ in n { ys.push(n); }
    for _ in n { ys.push(ys.len); }
    between(ys, -2, n as i32);
    between(ys, 3, -3);
    var zs: bool[>..] = [];
    zs.resize(n, true);
    zs.resize(n + 2, false);
    print(xs, " ", ys, " ", zs);
}
// With what counts, from more than 0 up to less, and with nothing.
fn bytes(lo: u8, hi: u8, n: i64) {
    var xs: u8[>..] = [60];
    for i in lo..hi { xs.push(i); }
    for _ in n { xs.push(61); }
    xs.append([62; 0]);
    print(xs.len, " ", xs);
}
// Of somebody else, or one of several.
fn another(xs: i64[>..]&, bs: u8[>..]&, n: i64) { for i in n { xs.push(i); } for _ in 2..n { bs.push(66); } }
fn several(n: i64) {
    var xs: i64[>..] = [1];
    var ys: i64[>..] = [2];
    let both: i64[>..]&[2] = [xs, ys];
    for i in n { both[1].push(i); }
    for i in 2 { both[i].push(n); }
    var r .= ys;
    for _ in n { r.push(n); }
    print(xs, " ", ys);
}
fn given(n: i64) -> u8[>..], i64[>..] { return [(n + 48) as! u8; 6], [n * 2; 4]; }
fn part(n: i64) -> u8[>..] { return if n > 4 { [(n + 48) as! u8; 6] } else { [49] }; }

fn main() {
    var xs: i64[>..] = [3, 4, 5];
    print(plain(5, 6, xs[..]), " ", chain(4), " ", stores(xs[..], 6), " ", xs, " ", hands(3, 4), " ", down(1, 9), " ", wraps(200, 100, 60000, 2000000000, 18446744073709551615));
    print(stored(1), " ", element(xs[..]), " ", pushed(xs), " ", called(4), " ", branch(1, true), " ", branch(1, false), " ", matched(1), " ", matched(2), " ", matched(3));
    var x = 5;
    print(deferred(x), " ", x, " ", swapped(3, 4), " ", around(6), " ", limit(xs), " ", xs, " ", views(xs[..2], xs[2..]), " ", follows(xs[..], 2), " ", appended(xs));
    print(shorter(xs[..4]), " ", shortened(xs[..5]), " ", total(xs[..3]));
    var ys: i64[>..] = [1];
    print(scoped(1), " ", listed(3), " ", looped(2), " ", popped([4, 5, 6]), " ", longer(3), " ", joined(xs, ys), " ", anew(3), " ", elements(1), " ", kept(xs, 7, 5));
    print(sizes(200, 4000000000), " ", kinds(3, 4, 9), " ", kinds(-3, -4, 1));
    takers(xs[..], ys, ys[0], 3);
    rest([1, 2]);
    print(xs, " ", ys, " ", squared(xs[..5]));
    bytes(65, 70, 2);
    bytes(70, 65, -2);
    var bs: u8[>..] = [65];
    for n in [3, 0, -3] { another(ys, bs, n); }
    ys.push(8);
    bs.push(67);
    print(ys, " ", bs);
    several(2);
    for n in 4 { filled(n, n); filled((n + 48) as! u8, n); filled(n == 2, n); filled(n as! u16, n); filled("ab", n); more(n); }
    let a, b = given(5);
    print(a, " ", b, " ", part(5), " ", part(4));
}
