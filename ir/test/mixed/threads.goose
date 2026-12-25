// Each thread has data stacks of its own. TinyCC does not run this one: --native does.
fn wide(n: i64) -> i64 { return deep(n) * 2; }
fn deep(n: i64) -> i64 {
    var xs: i64[>..] = [n];
    xs.push(small(n));
    return xs[0] + xs[1];
}
fn small(n: i64) -> i64 { return n * n; }

// The sum of 2 * (i + i * i) for all i below n is 2 * n * (n * n - 1) / 3.
thread_fn worker(n: i64) {
    var sum = 0;
    for i in n { sum += wide(i); }
    assert(sum == n * (n * n - 1) * 2 / 3);
}

fn main() {
    let t = thread_spawn(worker, 50);
    let u = thread_spawn(worker, 60);
    thread_wait(t);
    thread_wait(u);
    print("done ", wide(5));
}
