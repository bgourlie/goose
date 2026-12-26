// Globals: defaults, what fills them, and when a defer changes them.
var g = 1;
var none: i64;
var pair: i64[2];
var on: bool;
var a: i64[>..] = [1, 2];
var na = grown(a);
var b: i64[>..] = [5];
const no: i64[0] = [grown(a); 0];
const two: i64[2][2] = [[na; 2]; 2];
fn grown(xs: i64[>..]&) -> i64 { xs.push(xs.len); return xs.len; }
fn last() -> i64 { defer g = 50; return g; }
fn all() -> i64[>..] { var out: i64[>..] = [g]; defer { g += 1; } return out; }
fn main() {
    print(last(), " ", g);
    print(all(), " ", g);
    print(no, two, a.len);
    print(none, pair, on, " ", na, " ", grown(b), a, b);
    { defer { b.clear(); } print(b.len); }
    print(b);
    none = 7; pair[1] = 4;
    print(none, pair);
    g = 2;
    print(g + five() * g, " ", lent(large), " ", large[0]);
    print(late, " ", later, " ", few, " ", three(w), " ", w, " ", three(few[2]), " ", sum);
}
// What a call in between changes was read before it, and a large array that is handed over stays.
fn five() -> i64 { g = 5; return 10; }
var large: i64[40] = [1; 40];
fn lent(p: i64[40]) -> i64 { large[0] = 5; return p[0]; }
// A `let` that a reference changes is no constant, and neither is what is made from it then.
let once = 6;
let nine = set(once);
let late = once;
let later = late * 2;
fn set(p: i64&) -> i64 { p = 9; return 0; }
// Something refers to a constant, and to the variable of a loop.
let w = 3;
const few: i64[3] = [1, -1, -9223372036854775808];
fn three(r: const i64&) -> i64 { return r / 3; }
let sum = { var s = 0; for i in 0..3 { let r: const i64& = i; s += r; set(i); s += i; } s };
