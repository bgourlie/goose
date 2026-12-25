// Small functions that call each other, and nothing else.
recursive fn fib(n: i64) -> i64 { return if n < 2 { n } else { fib(n - 1) + fib(n - 2) }; }
recursive fn ack(m: i64, n: i64) -> i64 {
    if m == 0 { return n + 1; }
    return if n == 0 { ack(m - 1, 1) } else { ack(m - 1, ack(m, n - 1)) };
}
fn main() { print(fib(41), " ", ack(3, 10)); }
