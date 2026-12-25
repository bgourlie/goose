// Functions that are covered, among some that are not, because they use a float or
// a struct. What is made of them is in parts.hir.
struct Point { x: i64, y: i64 }

// Not covered, and called by one that is. Nothing leaves it but its own return.
fn half(n: i64) -> i64 {
    let f = 0.5;
    return n / 2;
}

// Not covered. What returns from it stays in it.
fn guarded(n: i64) -> i64 {
    let f = 0.5;
    fn leave() { return 7 from guarded; }
    if n > 3 { leave(); }
    return n;
}

fn sum(n: i64) -> i64 {
    return half(n) + guarded(n);
}

// Not covered, but what is in it is, and leads back to it past `between`.
fn outer(p: Point) -> i64 {
    var seen = 0;
    fn look(n: i64) {
        seen += n;
        if n > 1 { return seen from find; }
    }
    fn between(n: i64) { look(n); }
    fn find(n: i64) -> i64 {
        between(n);
        return 0;
    }
    return find(p.x) + find(p.y);
}

// What returns from `point` goes through `through`, which is covered. HIR has no
// form for what `point` gives.
fn point(n: i64) -> Point {
    fn give() { return Point { n, n } from point; }
    fn through() {
        print("on the way");
        give();
    }
    through();
    return Point { 0, 0 };
}

// Returns to a function that is covered, out of one that is not.
fn search(n: i64) -> i64 {
    fn step(k: i64) {
        let f = 0.5;
        if k > n { return k from search; }
    }
    for i in 10 { step(i); }
    return -1;
}

// A result that the program names, and one that it copies.
fn named(n: i64) -> i64[>..] {
    var xs: i64[>..] = [n];
    if n > 2 { return []; }
    return xs;
}

fn copied(n: i64) -> i64[>..] {
    var xs: i64[>..] = [n];
    if n > 1 { return if n > 5 { xs } else { [] }; }
    return copy(xs);
}

fn main() {
    let f = 1.5;
    print(sum(4), " ", outer(Point { 1, 2 }), " ", point(3).x, " ", search(4), " ", named(1), copied(2));
}
