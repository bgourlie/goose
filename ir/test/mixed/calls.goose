// Calls between functions of both generators: a function that prints, or has an array,
// is not printed from HIR. What is handed over: integers of each size, bool, up to four
// results, and variables that a function captures.
fn sizes(a: i8, b: i16, c: i32, d: i64, e: u8, f: u16, g: u32, h: u64, k: bool) -> i64 {
    return d + a + b + c + e + f + g + (h as! i64) + (if k { 1 } else { 0 });
}

fn four(a: i64, b: u8) -> u8, bool, i64, i16 { return b + 1, a > 3, a * 2, (a & 99) as i16; }

fn between(a: i64) -> i64 {
    let w, x, y, z = four(a, 255);
    return shown(w, x) + y + z;
}

fn shown(a: i64, b: bool) -> i64 {
    print("shown ", a, " ", b);
    return below(a) + 1;
}

fn below(a: i64) -> i64 { return if a == 0 { 50 } else { a - 1 }; }

recursive fn even(n: i64) -> bool { return if n == 0 { true } else { odd(n - 1) }; }
recursive fn odd(n: i64) -> bool {
    let xs = [n, 0];
    return if xs[0] == 0 { false } else { even(n - 1) };
}

// The two take turns as well, and each has its own variables at each level.
recursive fn down(n: i64, var a: i64) -> i64 {
    if n <= 0 { return a; }
    a += n;
    let b = up(n - 1, a);
    return a * 3 + b;
}
recursive fn up(n: i64, a: i64) -> i64 {
    let text = [a, n];
    let b = down(n - 1, text[0] * 2);
    return text[1] + b;
}

fn captures(n: i64) -> i64 {
    var a = n;
    var b: u8 = 250;
    var c = false;
    fn first() { b++; a += 10; }
    fn second(m: i64) -> i64 { c = !c; first(); a += m; return b; }
    fn third() { print("third ", a, " ", b, " ", c); b += 2; first(); }
    fn fourth() -> i64 { third(); return second(1) + second(2); }
    let d = fourth();
    third();
    return a * 1000 + b * 2 + d + (if c { 1 } else { 0 });
}

// Handed on by one that does not use it, from both kinds.
fn far(n: i64) -> i64 {
    var a = n;
    fn inner() {
        fn innermost() { a *= 2; }
        innermost();
    }
    fn printing() { print("printing"); inner(); }
    fn quiet() { printing(); inner(); }
    quiet();
    return a;
}

fn nothing() { }
fn unused(a: i64, b: bool) { nothing(); }

fn main() {
    print(sizes(-128, -32768, -2147483648, 9000000000, 255, 65535, 4294967295, 18446744073709551615, true));
    let w, x, y, z = four(3, 255);
    print(w, " ", x, " ", y, " ", z);
    print(between(7), " ", between(1));
    print(even(10), " ", even(11), " ", down(6, 1));
    print(captures(5));
    print(far(5));
    unused(1, true);
}
