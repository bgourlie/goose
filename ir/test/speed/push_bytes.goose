// An array of bytes that gets longer. To a C compiler, a store of a byte could change anything.
fn text(out: u8[>..]&, n: i64) { for i in n { out.push(((i & 63) + 32) as! u8); } }
fn hash(xs: u8[:]) -> i64 { var h = 1; for x in xs { h = (h * 31 + x) & 1048575; } return h; }
fn main() {
    var h = 0;
    for k in 500 { var xs: u8[>..] = []; text(xs, 1000000 + k); h = h ^ hash(xs[..]); }
    print(h);
}
