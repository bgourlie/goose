// Leaves several functions at once, with an array, past defers that have something to do.
fn search(xs: i64[:], x: i64) { for y in xs { if y == x { return [y, y + 1, y + 2] from find; } } }
fn middle(log: i64[>..]&, xs: i64[:], x: i64) { defer log.push(x); search(xs, x); }
fn find(log: i64[>..]&, xs: i64[:], x: i64) -> i64[>..] { middle(log, xs, x); return []; }
fn main() {
    var xs: i64[>..] = []; for i in 20 { xs.push(i * 3); }
    var t = 0; var log: i64[>..] = [];
    for i in 50000000 { let r = find(log, xs[..], i & 63); for y in r { t += y; } if log.len > 1000 { log.clear(); } }
    print(t, " ", log.len);
}
