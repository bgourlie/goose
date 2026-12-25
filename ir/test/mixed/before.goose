// Before main, what gives the global variables their values runs without a stack index.
let first = wide(3);
var second = first + deep(2);

fn wide(n: i64) -> i64 { return deep(n) * 2; }
fn deep(n: i64) -> i64 {
    var xs: i64[>..] = [n];
    xs.push(small(n));
    return xs[0] + xs[1];
}
fn small(n: i64) -> i64 { return n * n; }

export fn outside(a: i32, b: u8) -> i32 { return a * 2 + b; }

fn main() { print(first, " ", second, " ", outside(20, 2), " ", wide(4)); }
