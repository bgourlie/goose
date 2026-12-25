// Elements of a long array of bytes, by index.
fn sieve(n: i64) -> i64 {
    var composite: u8[>..] = [];
    composite.resize(n + 1, 0);
    var i = 2;
    while i * i <= n {
        if composite[i] == 0 { var k = i * i; while k <= n { composite[k] = 1; k += i; } }
        i++;
    }
    var count = 0;
    for j in 2..n + 1 { if composite[j] == 0 { count++; } }
    return count;
}
fn main() { for k in 20 { print(sieve(10000000 + k)); } }
