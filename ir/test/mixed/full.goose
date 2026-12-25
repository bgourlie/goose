// A stack of 64K has room for the first of these lines, with the byte that ends it. That of the
// second is one too many, and then there is nothing of it.
fn line(xs: u8[:], n: i64) -> i64 { print(xs, xs[..n]); return n; }
fn main() {
    let xs: u8[>..] = [];
    for i in 32768 { xs.push(48 + (i % 10) as u8); }
    print("the first");
    line(xs, 32703);
    print("the second");
    line(xs, 32704);
    print("the last");
}
