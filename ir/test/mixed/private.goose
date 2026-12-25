// The other generator has an array that a function gives where the result goes, or not, and the IR as well, but not in the
// same cases. Here such an array is there while a return from is on its way: it changes, or is only half built.
fn peek(xs: i64[>..]&) -> i64 { return xs.len; }
fn inner(n: i64) -> i64[>..], i64 {
    let x: i64[>..] = [10, 20];
    if n > 1 { return [9], x.pop() from outer; }
    return x, peek(x);
}
fn outer(n: i64) -> i64[>..], i64 { let a, b = inner(n); return a, b; }
fn stop(n: i64) -> i64 { if n > 1 { return [9, 8], 7 from outer2; } return n; }
fn inner2(n: i64) -> i64[>..], i64 { let x: i64[>..] = [10, 20, stop(n)]; return x, peek(x); }
fn outer2(n: i64) -> i64[>..], i64 { let a, b = inner2(n); return a, b; }
fn stop3(n: i64) -> i64 { if n > 1 { return [9, 8], 7 from outer3; } return n; }
fn inner3(n: i64) -> i64[>..], i64 { let x: i64[>..] = [10, 20]; x.append([1, stop3(n)]); return x, peek(x); }
fn outer3(n: i64) -> i64[>..], i64 { let a, b = inner3(n); return a, b; }
fn stop4(n: i64) -> i64 { if n > 1 { return [9, 8], 7 from outer4; } return n; }
fn inner4(n: i64) -> i64[>..], i64 { var x: i64[>..] = [10, 20]; x = [1, stop4(n)]; return x, peek(x); }
fn outer4(n: i64) -> i64[>..], i64 { let a, b = inner4(n); return a, b; }
fn inner5(n: i64) -> i64[>..], i64 { let x: i64[>..] = [10, 20]; let y: i64[>..] = [30, 40]; if n > 1 { return [9], x.pop() + y.pop() from outer5; } if n == 0 { return y, peek(y); } return x, peek(x); }
fn outer5(n: i64) -> i64[>..], i64 { let a, b = inner5(n); return a, b; }
fn main() { for n in 3 { let a, b = outer(n); let c, d = outer2(n); let e, f = outer3(n); let g, h = outer4(n); let i, j = outer5(n); print(a, b, c, d, e, f, g, h, i, j); } }
