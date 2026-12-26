// Constants, numbers that are known, and variables that functions change by name, and by way of references
// that are in others.
const A: i64[3] = [1, 2, 3];
const B: i64[3] = [1, 2, 3];
const T: u8[2][3] = [[65, 66], [67, 68], [69, 33]];
const WORD: u8[4] = "goos";
const ON: bool[2] = [true, false];
let K = 3;
const C: i64[2] = [K, 5];
let SIX = { print("six"); 6 };
let plain = [7, 8, 9];
var n = SIX * 2;
var rows: i64[3][>..] = [A, plain];
var refs: i64&[2] = [n, rows[0][1]];
var parts: i64[:][>..] = [plain[1..], rows[1][..2]];
let text = "text";
var late: i64[>..<] = [];
fn total(xs: const i64[:]) -> i64 { var s = 0; for x in xs { s += x; } return s; }
fn changes(xs: i64[3], ys: i64[3][>..]&) -> i64 {
    rows[0] = [10, 20, 30]; ys.push(xs);
    return xs[0] + ys[0][1];
}
fn same(r: i64&) -> bool { return r .== n; }
fn grow() { defer late.push(late.len); defer { late.push(1); } }
fn outer() -> i64 {
    fn leave(k: i64) { defer { grow(); } if k > 0 { return late.len from outer; } }
    leave(0);
    leave(1);
    return -1;
}
fn main() {
    print(A == B, " ", total(A), " ", total(C), " ", T, WORD, ON);
    print(changes(rows[0], rows), rows);
    print(same(n), " ", same(rows[0][0]), " ", same(refs[0]));
    refs[1] += 5; refs[0] = 1; refs[0] .= rows[1][2]; refs[0]++;
    print(rows, n);
    parts.push(rows[2][..1]); parts[2][0] = -1; parts[0] = parts[1];
    print(parts, text);
    print(outer(), late);
    late.pop(); late.clear(); print(late.len);
    for x, i in A { for &y in rows[i] { y = x; } }
    print(rows);
}
