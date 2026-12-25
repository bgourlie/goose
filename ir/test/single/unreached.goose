// The program is covered as a whole: `stop` never returns, so `hidden`, which has a float,
// is not called. By itself it is a function that is lacking, and what it calls is exported.
fn stop() -> i64 { abort("stop"); }
fn twice(n: i64) -> i64 { return n * 2; }
fn hidden() -> i64 { let f = 0.5; return twice(3); }
fn main() {
    print(twice(4));
    print(stop(), hidden());
}
