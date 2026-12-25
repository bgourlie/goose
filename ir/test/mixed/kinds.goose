// In HIR, an i64[>..]&[2] and an i64[>..<]&[2] are one type, and in C they are two.
fn total(all: i64[>..]&[2]) -> i64 { return all[0].len * 10 + all[1].len; }
fn turned(all: i64[>..<]&[2]) -> i64[>..<]&[2] { return [all[1], all[0]]; }
fn rest(all: i64[>..<]&[:]) -> i64[>..<]&[:] { return all[1..]; }
// This one has no array of them, and can still come from HIR.
fn first(xs: i64[>..<]&) -> i64 { return xs[0]; }
fn main() {
    var a: i64[>..] = [1, 2]; var b: i64[>..] = [3];
    var c: i64[>..<] = [9]; var d: i64[>..<] = [9, 9, 9];
    let all: i64[>..]&[2] = [a, b];
    let others: i64[>..<]&[2] = [c, d];
    print(total(all), " ", turned(others)[0].len, " ", rest(others[..])[0].len, " ", first(c));
}
