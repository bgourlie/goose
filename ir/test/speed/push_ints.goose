// An array of numbers that gets longer, and is gone through.
fn fill(xs: i64[>..]&, n: i64) { for i in n { xs.push(i * 7 & 1023); } }
fn sum(xs: i64[:]) -> i64 { var s = 0; for x in xs { s += x; } return s; }
fn main() {
    var total = 0;
    for k in 1000 { var xs: i64[>..] = []; fill(xs, 1000000 + k); total += sum(xs[..]); }
    print(total);
}
