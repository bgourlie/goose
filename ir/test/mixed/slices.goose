// Slices from one generator to the other: of arrays of a fixed size, of those that grow,
// of text, of nothing, and of slices.
fn rest(xs: i64[:], n: i64) -> i64[:] { return xs[n..]; }
fn first(xs: i64[:]&) -> i64 { let x = xs[0]; xs = xs[1..]; return x; }
fn total(xs: const i64[:]) -> i64 { var s = 0; for x in xs { s += x; } return s; }
fn doubled(xs: i64[:]) { for &x, i in xs { x = x * 2 + i; } }
fn sizes(a: u8[:], b: i32[:], c: bool[:], d: i64[2][:]) -> i64 { return a.len * 1000 + b.len * 100 + c.len * 10 + d.len; }
fn wide(d: i64[2][:]) -> i64 { d[1] = [7, d[0][1]]; return d[1][0] + d[d.len - 1][1]; }

fn greeting(n: i64) -> const u8[:] { return if n == 0 { "" } else { if n == 1 { "hello" } else { "hello there"[..5] } }; }
fn same(a: const u8[:], b: const u8[:]) -> bool { return a == b; }
fn count(text: const u8[:], c: u8) -> i64 { var n = 0; for x in text { if x == c { n++; } } return n; }

// Slices in an array, and one that is captured.
fn parts(all: i64[:][2]&) -> i64 {
    all[0] = all[1][1..];
    all[1][0] = 90;
    return all[0].len;
}
fn walk(xs: i64[:]) -> i64 {
    var left = xs;
    var steps = 0;
    fn step() -> i64 { let x = left[0]; left = left[1..]; steps++; return x; }
    var s = 0;
    while left.len > 0 { s = s * 10 + step(); if s > 5000 { left = left[left.len..]; } }
    return s * 100 + steps;
}
// An argument is what it was when its turn came.
fn sum(xs: i64[:], n: i64) -> i64 { var s = n; for x in xs { s += x; } return s; }
fn turns(xs: i64[:]) -> i64 {
    var left = xs;
    fn step() -> i64 { left = left[1..]; return 0; }
    fn both() -> i64 { return sum(left, step()); }
    return both() * 100 + both();
}
// The slice that a loop goes through gets shorter in it.
fn shorter(xs: i64[:]) -> i64 {
    var left = xs;
    var s = 0;
    for x in left { s = s * 10 + x; left = left[..left.len - 1]; }
    return s;
}
fn eaten(left: i64[:]&) -> i64 { var s = 0; for x in left { s = s * 10 + x; left = left[1..]; } return s; }
// What the path of a loop needs is needed until the end.
fn within(xs: i64[:]) -> i64 {
    var s = 0;
    for x in xs[1..] { let ys = xs[x..]; s = s * 10 + x + ys.len; }
    return s;
}
// As elements, slices are the same if they show the same place and as many of its elements.
fn equal(a: i64[:][2]&, b: i64[:][2]&) -> bool, bool { return a == b, a != b; }
fn nul(n: i64) -> const u8[:] { return if n > 0 { "a\0b" } else { "\0" }; }
fn words(n: i64) -> const u8[:][2] { return [greeting(n), "x"]; }

fn main() {
    var a = [1, 2, 3, 4, 5];
    var xs: i64[>..] = [6, 7, 8];
    print(rest(a[..], 2), " ", rest(rest(xs[..], 1), 1), " ", rest(a[..], 5), " ", total(a[1..^1]), " ", total(xs[..]), " ", total([]));
    var s = xs[..];
    print(first(s), " ", first(s), " ", s, " ", s.len);
    doubled(a[1..3]); doubled(xs[..]); doubled(xs[3..]);
    print(a, " ", xs);
    let bytes: u8[3] = "abc";
    let ints: i32[>..] = [1];
    var pairs = [[1, 2], [3, 4], [5, 6]];
    print(sizes(bytes[..], ints[..], [true, false][..], pairs[1..]), " ", wide(pairs[..]), " ", pairs);
    print(greeting(0), "|", greeting(1), "|", greeting(2), " ", same(greeting(1), "hello"), same(greeting(1), greeting(2)), count(greeting(2), 'l'));
    var all: i64[:][2] = [a[..], xs[..]];
    print(parts(all), " ", all, " ", xs);
    print(walk(a[..]), " ", walk(xs[1..]), " ", walk(xs[..0]), " ", words(1), " ", words(0));
    let five = [1, 2, 3, 4, 5];
    var left = five[..];
    print(turns(five[..3]), " ", shorter(five[..]), " ", eaten(left), " ", left, " ", within([0, 1, 2, 3][..]), " ", nul(1).len, nul(0).len);
    var other = [1, 2, 3, 4, 5];
    var ab: i64[:][2] = [five[..2], five[2..]];
    var ac: i64[:][2] = [five[..2], other[2..]];
    var ad: i64[:][2] = [five[..2], five[2..3]];
    let p, q = equal(ab, ab); let r, t = equal(ab, ac); let u, v = equal(ab, ad);
    print(p, q, " ", r, t, " ", u, v);
}
