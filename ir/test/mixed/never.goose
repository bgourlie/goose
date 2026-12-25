// What never returns can stand for any value, and nothing is called with it.
fn stop(n: i64) -> i64 { abort("stopped"); }
fn take(n: i64) -> i64 { print("take ", n); return n; }
fn given(n: i64) -> i64 { return take(stop(n)); }
fn main() {
    print(take(1));
    print(given(1));
}
