// Every integer operation, with the operands where definitions differ between
// languages. In a release build; the values come from arrays so that nothing
// is known before the program runs.
fn main() {
    let a: i64[4] = [-7, 3, -9223372036854775808, -1];
    let b: i8[4] = [127, 1, -128, -1];
    let c: u8[4] = [200, 100, 255, 7];
    print(a[0] / a[1], " ", a[0] % a[1], " ", a[1] % a[3], " ", a[2] % a[3]);
    print(b[0] + b[1], " ", b[2] - b[1], " ", b[2] * b[3], " ", -b[2], " ", b[2] / b[3]);
    print(c[0] + c[1], " ", c[1] - c[0], " ", c[0] * c[1], " ", ~c[3], " ", ~b[1]);
    print(a[0] >> a[1], " ", c[0] >> a[1], " ", b[0] << c[3], " ", a[1] << c[2]);
    print(c[0] & c[1], " ", c[0] | c[1], " ", c[0] ^ c[1]);
    print(a[0] < a[1], " ", a[0] <= a[0], " ", c[0] > c[1], " ", c[1] >= c[0], " ", a[0] == a[0], " ", a[0] != a[1]);
    print(a[0] as u8, " ", c[0] as! i8, " ", b[3] as i64, " ", !(a[0] < a[1]));
}
