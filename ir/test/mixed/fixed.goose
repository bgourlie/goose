// Arrays of a fixed size as parameters, results and captured variables. Up to 256 bytes C
// hands them over by value, beyond that by address, and over 4,096 bytes they have a data
// stack. So one more element, and it goes another way.
fn one(a: i64[1]) -> i64[1] { return [a[0] + 1]; }
fn upto(a: i64[32], i: i64) -> i64[32] { var b = a; b[i] = a[i] * 2; return b; }
fn over(a: i64[33], i: i64) -> i64[33] { var b = a; b[i] = a[i] * 2; return b; }
fn most(a: i64[512], i: i64) -> i64[512] { var b = a; b[i] = a[i] * 2; return b; }
fn beyond(a: i64[513], i: i64) -> i64[513] { var b = a; b[i] = a[i] * 2; return b; }
fn bytes(a: u8[257], b: u8[256]) -> u8[257], i64, u8[256] { return a, (a[256] as i64) * 1000 + b[255], b; }
fn nothing(a: i64[0]) -> i64[0] { return a; }
fn vast(a: i64[513][0]) -> i64[513][0] { return a; }
fn empty(n: i64) -> i64[0], bool[0] { let a: i64[0] = []; if n > 0 { return a, []; } return [], [n == 0; 0]; }

// They write to what they were given, which is their own.
fn eaten(var a: i64[33], n: i64) -> i64 { a[0] = n; a[32] += n; return a[0] + a[32]; }
fn eats(var a: i64[33], n: i64) -> i64 { let was = a; let got = eaten(a, n); a[1] = got; return got + a[0] + was[1] + eaten(a, a[1]); }
fn printed(var a: i64[33]) -> i64 { a[5] = 0; print(a[5], " ", a[6]); return a[32]; }
// The same one twice, and a variable that the function changes meanwhile.
fn twice(a: i64[33], b: i64[33], r: i64[33]&) -> i64 { r[2] = 1000; return a[2] + b[2] * 10 + r[2]; }
fn changed(r: i64[33]&, n: i64) -> i64 { r[2] = n; return n; }
fn before(a: i64[33], n: i64, b: i64[33]) -> i64 { return a[2] * 100 + n * 10 + b[2]; }
fn calls(a: i64[33]) -> i64, i64, i64, i64 {
    var v = over(a, 2);
    let x = before(v, changed(v, 7), v);
    let y = before(over(v, 2), changed(v, 5), v);
    let t = twice(v, v, v);
    let u = printed(v) + printed(over(v, 32));
    return x, y, t, u + v[5];
}

fn captured(n: i64) -> i64 {
    var a = [n; 40];
    var big = [n; 600];
    fn change(i: i64) -> i64[40] { a[i] += 1; big[i * 2] = a[i]; return a; }
    fn read(i: i64) -> i64 { return big[i] + big.len; }
    fn whole() { let b = change(3); a = b; a[4] = b[3]; for &x in big { x += 1; } }
    whole();
    let c = change(3);
    return c[3] * 100 + a[4] * 10 + read(6) + read(7);
}
// Built with loops, conditions and exits in between.
fn built(n: i64) -> i64[4] {
    let start = [n, n + 1];
    let a: i64[4] = [if n > 2 { return [n; 4]; } else { 1 }, start[0], start[1], block { if n == 0 { break 50; } 60 }];
    for i in 3 { let b: i64[4] = [i, if i == n { break; } else { i + 1 }, 0, a[i]]; if b[1] == n { return b; } }
    return a;
}
fn nested(m: i64[3][4], i: i64) -> i64[3], i64[3][4] { var k = m; k[i][i] = 100; k[i + 1] = m[i]; return k[i + 1], k; }

fn main() {
    var few = [0; 33]; var mid = [0; 32]; var many = [0; 512]; var large = [0; 513];
    for i in 33 { few[i] = i; }
    for i in 32 { mid[i] = i; }
    for i in 512 { many[i] = i; }
    for i in 513 { large[i] = i; }
    print(one([4]), " ", upto(mid, 31)[31], " ", over(few, 32)[32], " ", most(many, 511)[511], " ", beyond(large, 512)[512], " ", nothing([]).len);
    print(mid[31], " ", few[32], " ", many[511], " ", large[512]);
    var a = [0 as u8; 257]; for i in 257 { a[i] = (i % 256) as u8; }
    let x, y, z = bytes(a, [9 as u8; 256]);
    print(x[255], " ", y, " ", z[0]);
    let c, d, e, f = calls(few);
    print(eats(few, 7), " ", c, " ", d, " ", e, " ", f, " ", few[2], " ", captured(5));
    print(built(0), " ", built(1), " ", built(2), " ", built(3));
    print(before(few, 4, few), " ", vast([]).len);
    let r, k = nested([[1, 2, 3], [4, 5, 6], [7, 8, 9], [0, 0, 0]], 1);
    print(r, " ", k);
    let none, two = empty(0);
    let nor, too = empty(1);
    print(none, " ", two, " ", nor == none, " ", too == two, " ", none[..].len);
}
