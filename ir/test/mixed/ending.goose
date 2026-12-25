// The program ends in the middle of a call.
fn ends(n: i64) -> i64 { if n > 2 { return n; } exit(n + 5); }
fn passes(n: i64) -> i64 { return ends(n) + 1; }
fn main() {
    print(passes(3));
    print(passes(-2));
}
