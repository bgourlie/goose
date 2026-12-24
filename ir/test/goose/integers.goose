// Integers of every type: constants that take on a type, conversions, and each
// operation at the ends of what a type holds.

let SMALL = 7;
let BIG: u64 = 18446744073709551615;
let LOW: i8 = -128;
let YES = true;

fn id<T>(x: T) -> T { return x; }
fn wide(x: i64) -> i64 { return x; }

fn constants() {
    let a: u8 = 255;
    let b: i8 = -128;
    let c: u64 = 18446744073709551615;
    let d: i64 = -9223372036854775808;
    let e: u16 = 0xffff;
    print(a, " ", b, " ", c, " ", d, " ", e);
    print(SMALL, " ", BIG, " ", LOW, " ", YES, " ", SMALL * 2, " ", BIG / 2, " ", SMALL as i32);
    let f: u8 = SMALL;
    let g = a + SMALL as u8 / 2;
    print(f, " ", id(f), " ", id(200), " ", g > 0);
}

fn adapting(k: i64, c: bool) {
    // The type of a constant expression is that of the place it goes to.
    let a: u8 = 1 << k;
    let b: u64 = 1 << 62;
    let d: u8 = ~4;
    let e: i32 = if c { 5 } else { -5 };
    let f: u8 = if c { 1 << k } else { ~0 };
    let g = 3 as u8 + (if c { 1 } else { 2 });
    let h: u32 = block { if c { break 7; } 1 << k };
    let i: i16 = match k { 0..3 => 3, _ => -k as i16 };
    print(a, " ", b, " ", d, " ", e, " ", f, " ", g, " ", h, " ", i, " ", ~4, " ", ~(1 << k));
    print(-9223372036854775807 - 1, " ", 0x8000000000000000, " ", -(k), " ", - -k);
}

fn widening(a: i8, b: i32, c: u16, d: u32) {
    // Each is computed in the wider operand's type, and widened after that.
    let e: i64 = a + b;
    let f = a + c as i32;
    let g: i64 = b * a;
    let h: u64 = c * d;
    let i: i64 = d;
    print(e, " ", f, " ", g, " ", h, " ", i, " ", wide(a), " ", wide(c) - b);
    print(a < b, " ", c == d, " ", c >= 3, " ", b != a, " ", 100 > a, " ", a <= -8);
}

fn casts(a: i64, b: u64, c: i32) {
    print(a as! u8, " ", a as! i8, " ", b as! i64, " ", b as! i32, " ", c as! u64, " ", c as! u16);
    print((a as! u8) as i64, " ", c as! u32, " ", 300 as! u8, " ", (-1) as! i8, " ", 5 as u8);
}

fn bits(a: u8, b: i8, c: u64, d: i64, n: i64) {
    print(a & 15, " ", a | 1, " ", a ^ 255, " ", ~a, " ", a << 1, " ", a >> 3, " ", a << n);
    print(b & 15, " ", b | 1, " ", b ^ -1, " ", ~b, " ", b >> 2, " ", b << 1, " ", b >> n);
    print(c >> 63, " ", c << 63, " ", ~c, " ", d >> 63, " ", d << 1, " ", d >> n, " ", 1 << n);
}

fn divisions(a: i64, b: i64, c: i32, d: u64) {
    print(a / b, " ", a % b, " ", -a / b, " ", -a % b, " ", a / -b, " ", a % -b);
    print(c / 7, " ", c % 7, " ", c % -7, " ", d / 10, " ", d % 10, " ", 100 / b);
}

fn compared(a: u64, n: i64, b: i64) {
    // A constant or a length known not to be negative meets a u64.
    let zero = 0;
    print(a > 5, " ", zero < a, " ", a == 18446744073709551615, " ", a != 0);
    print(n < b, " ", n <= b, " ", n > b, " ", n >= b, " ", n == b, " ", n != b);
    print((n < b) == true, " ", (n < b) != (a > 5), " ", !(n < b));
}

fn updates() {
    var a: u8 = 250;
    a += 5;
    a -= 1;
    a /= 2;
    a *= 2;
    a %= 100;
    a <<= 1;
    a >>= 2;
    a |= 128;
    a &= 0xf0;
    a ^= 0xff;
    a++;
    a--;
    var b: i64 = 5;
    b += a;
    b -= -3;
    b++;
    var c: i16 = -5;
    c *= 6553;
    c--;
    var d: i32;
    d = c;
    d += 1;
    print(a, " ", b, " ", c, " ", d);
}

fn main() {
    constants();
    adapting(5, true);
    adapting(0, false);
    adapting(2, false);
    widening(-8, 2000000000, 65535, 2);
    widening(127, -5, 0, 4294967295);
    casts(-1, 18446744073709551615, -2147483648);
    casts(511, 9223372036854775808, 65537);
    bits(200, -128, 18446744073709551615, -9223372036854775807, 7);
    bits(1, 127, 1, 9223372036854775807, 0);
    divisions(7, 2, -100, 18446744073709551615);
    divisions(-9223372036854775807, -1, 2147483647, 9);
    compared(18446744073709551615, -1, 1);
    compared(0, 3, 3);
    updates();
}
