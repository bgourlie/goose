// Division, with a divisor that stays the same in a loop.
fn digits(n: i64, base: i64) -> i64 { var s = 0; var k = n; while k > 0 { s += k % base; k = k / base; } return s; }
fn spread(xs: i64[:], by: i64) -> i64 { var s = 0; for x in xs { s += x / by + x % by; } return s; }
fn main() {
    var xs: i64[>..] = [];
    for i in 1000000 { xs.push(i * 2654435761 % 1000003); }
    var t = 0;
    for b in 2..200 { t += spread(xs[..], b); }
    for i in 10000000 { t += digits(i, 10); }
    print(t);
}
