// Constants, which take on the type of where they are used unless they were
// given one, and globals that are constants or that nothing uses.

let LOW: i8 = -128;
let MASK = ~4;                  // 251 as a u8, -5 as an i64.
let BYTE: u8 = ~4;              // 251 as either.
let HIGH: u64 = 18446744073709551615;
let LEAST = -9223372036854775808;
let SHIFTED = 1 << 7;
let FEW: u8 = 1 << 7;
let SUM = SHIFTED * 2 + 9 / 2;
let ON = true;
let unused = [1, 2, 3];

fn show(x: u8, y: i64, z: i32) { print(x, " ", y, " ", z); }

fn main() {
    print(LOW, " ", MASK, " ", BYTE, " ", HIGH, " ", LEAST, " ", SHIFTED, " ", FEW, " ", SUM, " ", ON);
    show(MASK, MASK, MASK);
    show(BYTE, BYTE, BYTE);
    show(SHIFTED, SHIFTED, SHIFTED);
    show(FEW, FEW, FEW);
    let a: u8 = MASK;
    let b: i64 = BYTE;
    print(a & MASK, " ", a == MASK, " ", b == BYTE, " ", b + MASK, " ", HIGH / 2, " ", HIGH as! i64, " ", ~HIGH);
    print(5 as u8 + 250, " ", (300 as! u8) + 1, " ", LOW as i64 - 1, " ", LEAST as! i32, " ", !ON);
    let c: u16 = (if a > 3 { 200 } else { 300 }) + 100;
    let d: i64 = (if ON { BYTE } else { 1 });
    let e = (if ON { 5 } else { 1 << a - 250 });
    print(c, " ", d, " ", e);
    print(LOW + 1, " ", -(LOW + 1), " ", -LEAST);
}
