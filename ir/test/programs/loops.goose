// What each loop reads again, and when. The last one aborts.
fn main() {
    var a: i64[>..] = [1, 2, 3];
    for x, i in a {
        if x == 2 { a.push(10 + i); }
        print(x);
    }
    for &x in a { x *= 2; }
    print(a);
    var n = 0;
    for i in a.len..n { n += i; }
    while n < 5 {
        n++;
        if n % 2 == 0 { continue; }
        print("odd ", n);
    }
    var b: i64[>..] = [100, 200, 300];
    var r .= a;
    for x in r { print("r ", x); r .= b; }
    let s = a[1..3];
    for x in s { a.push(x); }
    let v = loop { n--; if n < 2 { break n * 7; } };
    print(a, " ", v);
    var rows: i64[>..]&[>..] = [a, b];
    var short: i64[>..]&[>..] = [b];
    var q .= rows;
    for x in q[1] { print("q ", x); q .= short; }
}
