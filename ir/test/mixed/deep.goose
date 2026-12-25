// A recursion with numbers gets about as deep as with functions of today's generator, also where
// a C compiler does not optimize: values that are not needed at once share a variable.
recursive fn steps(n: i64) -> i64 {
    if n == 0 { return 0; }
    let a = n * 3 + 1;
    let b = a ^ n;
    let c = (a + b) * (a - b) & 1023;
    var s = steps(n - 1) + c % 7;
    if s > 1000 { s = s % 997 + a - b; }
    return s & 65535;
}
// One of many cases is taken in each call.
recursive fn eval(n: i64, x: i64) -> i64 {
    if n <= 0 { return x; }
    let y = match (n ^ x) % 12 {
        0 => (x + 3) * 5 % 1000 ^ (n & 1) - (x >> 1),
        1 => (x + 4) * 6 % 1001 ^ (n & 2) - (x >> 2),
        2 => (x + 5) * 7 % 1002 ^ (n & 3) - (x >> 3),
        3 => (x + 6) * 8 % 1003 ^ (n & 4) - (x >> 4),
        4 => (x + 7) * 9 % 1004 ^ (n & 5) - (x >> 1),
        5 => (x + 8) * 5 % 1005 ^ (n & 6) - (x >> 2),
        6 => (x + 9) * 6 % 1006 ^ (n & 7) - (x >> 3),
        7 => if x > 9 { (x + 1) * 7 % 1007 } else if x > 6 { (x + 2) * 8 % 1008 } else if x > 3 { x * 3 - n } else { n - x * 5 },
        _ => { let z = x * 7 % 100; z * z - x }
    };
    return eval(n - 1, y & 4095) + 1;
}
// A value that is made in a loop is needed until the next time.
fn round(n: i64) -> i64 {
    let k = n * 2;
    var s = 0;
    for i in n { let a = i + k; for j in 2 { s += (a ^ j) * k - (i + j) * (a + 1); } s -= a * k; }
    while s % 7 != 0 { s += { let b = s + k; b - s }; if s > 10000 { break; } }
    return s + k;
}
// Each call has copies of an array, so with these it does not get as deep.
recursive fn walk(next: i64[64], at: i64, n: i64) -> i64 {
    if n == 0 { return at; }
    return walk(next, next[at], n - 1) + 1;
}
recursive fn turned(a: i64[40], n: i64) -> i64[40] {
    if n == 0 { return a; }
    var b = a;
    b[n % 40] += n;
    return turned(b, n - 1);
}
fn main() {
    print(steps(230000), " ", eval(60000, 3), " ", round(5), " ", round(9));
    var next = [0; 64];
    for &x, i in next { x = (i * 5 + 3) % 64; }
    print(walk(next, 0, 20000), " ", turned([1; 40], 15000)[7]);
}
