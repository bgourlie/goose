// Each function in here is made twice, once for an array of `main` and once for a global,
// and both are the same C: one of them stays.
var table: i64[>..] = [1, 2, 3];

fn over(xs: i64[:]) -> i64 {
    fn twice(n: i64) -> i64 { return n * 2; }
    recursive fn ping(n: i64) -> i64 { return if n < 1 { 1 } else { pong(n - 1) + twice(n) }; }
    recursive fn pong(n: i64) -> i64 { return if n < 1 { 2 } else { ping(n - 2) - 1 }; }
    var s = 0;
    for x in xs { s += ping(x); }
    return s;
}

fn main() {
    let local: i64[>..] = [4, 5];
    print(over(local), " ", over(table));
}
