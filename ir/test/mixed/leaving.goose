// Returns that leave other functions, by way of both kinds. The functions with such a
// return, and those with an array, come from the old generator.
fn stop(n: i64) { if n < 0 { return n * 2 from outer; } }

fn passes(n: i64) -> i64 { stop(n); return n + 1; }

fn printing(n: i64) -> i64 {
    print("printing ", n);
    let m = passes(n);
    print("printed ", m);
    return m;
}

fn passes_too(n: i64) -> i64 {
    var s = 0;
    for i in 3 { s += printing(n - i); }
    return s;
}

fn outer(n: i64) -> i64 {
    let m = passes_too(n);
    return m * 100;
}

// It leaves with several results, some of them captured where it comes from.
fn several(n: i64) -> i64, bool, u8 {
    var seen = 0;
    fn leave(k: i64) { seen += k; if seen > 5 { return seen, true, 9 from several; } }
    fn between(k: i64) -> i64 { leave(k); leave(k + 1); return k; }
    fn shown(k: i64) -> i64 { let xs = [k, k]; return between(xs[1]) + 1; }
    let a = shown(n);
    let b = between(a);
    return a + b, false, 8;
}

// Two that it can end in, and one that is left on the way to the other.
fn first(n: i64) -> i64 {
    fn second(m: i64) -> i64 {
        fn third(k: i64) -> i64 {
            fn go(j: i64) { if j == 1 { return 111 from first; } if j == 2 { return 222 from second; } }
            go(k);
            return 333;
        }
        return third(m) + 1;
    }
    return second(n) + 1;
}

// No result, and out of a loop.
fn silent(n: i64) {
    fn leave(k: i64) { if k == n { return from silent; } }
    fn turn(k: i64) { leave(k); }
    for i in 4 { turn(i); print("round ", i); }
    print("all rounds");
}

recursive fn deeper(n: i64) -> i64 {
    fn leave() { return n from deeper; }
    fn call() { leave(); }
    if n == 3 { call(); }
    return deeper(n - 1) * 10;
}

fn main() {
    print(outer(5));
    print(outer(1));
    print(outer(-4));
    for i in 5 { let a, b, c = several(i); print(a, " ", b, " ", c); }
    for i in 4 { print(first(i)); }
    silent(2);
    silent(9);
    print(deeper(6));
}
