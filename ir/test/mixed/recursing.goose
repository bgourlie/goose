// Functions that call themselves or each other. Nothing may be on a data stack at such a
// call: each round would need another one. Before and after it, there can be.
fn sum(xs: i64[:]) -> i64 { var all: i64[>..] = [0]; for x in xs { all.push(all[all.len - 1] + x); } return all[all.len - 1]; }
recursive fn down(n: i64) -> i64 {
    var s = 0;
    { let xs: i64[>..] = [n, n * 2]; xs.append(xs); s = sum(xs) + xs.len; }
    if n == 0 { return s; }
    let deeper = down(n - 1) + down(n / 3);
    let ys: i64[>..] = [deeper];
    ys.push(s);
    return sum(ys) % 1000003;
}
recursive fn even(n: i64) -> bool, i64 {
    if n == 0 { let a: i64[>..] = [1, 2]; return true, sum(a); }
    let b, k = odd(n - 1);
    let a: i64[>..] = [k, 1];
    return !b, sum(a);
}
recursive fn odd(n: i64) -> bool, i64 {
    if n == 0 { return false, 7; }
    let xs = [n; 600];
    let b, k = even(n - 1);
    return !b, k * 2 + xs[599];
}
// The caller's array, that each round makes longer.
recursive fn collect(xs: i64[>..]&, n: i64) -> i64 {
    xs.push(n);
    if n > 1 { collect(xs, n / 2); xs.append([n, xs.len]); }
    let own: i64[>..] = [xs.len];
    own.append(xs[..1]);
    return sum(own);
}
fn above(n: i64) -> i64 {
    var xs: i64[>..] = [];
    let k = collect(xs, n);
    let ys: i64[>..] = [k, down(4)];
    ys.push(collect(ys, 3));
    collect(xs, 2);
    return sum(xs) * 1000 + sum(ys);
}
fn main() {
    for n in 7 {
        let b, k = even(n);
        print(down(n), " ", b, " ", k, " ", above(n));
    }
}
