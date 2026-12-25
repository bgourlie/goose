// Sorting by exchange, in place, through a slice.
recursive fn quick(xs: i64[:]) {
    if xs.len < 2 { return; }
    let p = xs[xs.len / 2];
    var i = 0; var j = xs.len - 1;
    while i <= j {
        while xs[i] < p { i++; }
        while xs[j] > p { j--; }
        if i <= j { let t = xs[i]; xs[i] = xs[j]; xs[j] = t; i++; j--; }
    }
    quick(xs[..j + 1]);
    quick(xs[i..]);
}
fn main() {
    var t = 0;
    for k in 10 { var xs: i64[>..] = []; var s = 12345 + k; for i in 1000000 { s = (s * 1103515245 + 12345) & 2147483647; xs.push(s); } quick(xs[..]); t += xs[500000]; }
    print(t);
}
