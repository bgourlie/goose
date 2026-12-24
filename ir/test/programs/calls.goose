// Arrays passed by value, several results, captured variables, and returns
// that leave more than one call.
fn total(var xs: i64[>..], k: i64) -> i64 {
    xs.push(k);
    var n = 0;
    for x in xs { n += x; }
    return n;
}
fn mixed(n: i64) -> i64, i64[>..], bool { return n, [n, n + 1], n > 2; }
fn forward(n: i64) -> i64, i64[>..], bool { return mixed(n); }
fn each<F>(xs: i64[:]) { for x in xs { F(x); } }
fn find(xs: i64[:], want: i64) -> i64 {
    each(xs) { x => if x == want { return x * 10; } }
    return -1;
}
recursive fn depth(n: i64) -> i64 {
    fn out(v: i64) { return v from depth; }
    if n == 0 { out(100); }
    return depth(n - 1) + 1;
}
fn main() {
    var a: i64[>..] = [1, 2];
    print(total(copy(a), 5), " ", total([4], a.len), " ", a);
    let x, y, z = forward(3);
    print(x, " ", y, " ", z);
    print(find(a, 2), " ", find(a, 9));
    print(depth(3));
    var count = 0;
    fn bump(by: i64) -> i64 { count += by; return count; }
    bump(2);
    print(bump(3), " ", count);
}
