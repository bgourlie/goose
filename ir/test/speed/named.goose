// Arrays that a function builds and returns by their name, and that others build on.
fn upto(n: i64) -> i64[>..] { var out: i64[>..] = []; for i in n { out.push(i); } return out; }
fn evens(xs: i64[:]) -> i64[>..] { var out: i64[>..] = []; for x in xs { if x & 1 == 0 { out.push(x); } } return out; }
fn both(n: i64) -> i64[>..], i64 { let xs = upto(n); let ys = evens(xs[..]); return copy(ys), ys.len; }
fn main() { var t = 0; for i in 4000000 { let xs, n = both(i & 255); t += n + xs.len; } print(t); }
