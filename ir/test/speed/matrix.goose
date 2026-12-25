// Arrays of a fixed size, one in the other.
fn multiply(a: i64[32][32]&, b: i64[32][32]&, c: i64[32][32]&) {
    for i in 32 { for j in 32 { var s = 0; for k in 32 { s += a[i][k] * b[k][j]; } c[i][j] = s & 65535; } }
}
fn main() {
    var a: i64[32][32] = [[1; 32]; 32]; var b: i64[32][32] = [[2; 32]; 32]; var c: i64[32][32] = [[0; 32]; 32];
    for i in 32 { for j in 32 { a[i][j] = i * j + 1; b[i][j] = i + j; } }
    for k in 15000 { multiply(a, b, c); a[k & 31][k & 7] = c[k & 15][k & 31]; multiply(c, b, a); }
    print(a[3][4], " ", c[31][31]);
}
