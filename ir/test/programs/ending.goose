// The ways a program ends without leaving a block: no defer runs, and a line
// being printed is not written.
fn pick(n: i64) -> i64 {
    if n > 2 { stop(n); } else { return n; }
}
fn stop(n: i64) {
    defer print("never");
    print("stop ", if n > 3 { exit(n); } else { n });
    if n == 3 { abort("three"); }
    let hi: u8[2] = [72, 105];
    abort(hi);
}
fn main() {
    defer print("never");
    assert(pick(1) == 1);
    print(pick(2));
    pick(7);
}
