// Arrays of a fixed size have their place on a data stack, too, if they have more than 4,096
// bytes. So one more element, and it goes another way. A recursion keeps them in its frame.
fn most(n: i64) -> i64 {
    var a = [n; 512];
    for i in a.len { a[i] += i; }
    var b = [a[511], a[1]];
    { var c = [b[0]; 512]; c[3] = a[4]; b[1] += c[3] + c[2]; }
    return b[0] * 10 + b[1];
}
fn beyond(n: i64) -> i64 {
    var a = [n; 513];
    for i in a.len { a[i] += i; }
    var b = [a[512], a[1]];
    { var c = [b[0]; 513]; c[3] = a[4]; b[1] += c[3] + c[2]; }
    return b[0] * 10 + b[1];
}
fn bytes(n: i64) -> i64 {
    var a = [(n as u8); 4097];
    var grown: u8[>..] = [1];
    grown.append(a[..5]);
    var pairs = [[n, 1]; 257];
    for &p, i in pairs { p[1] += i * n; grown.push((p[1] & 127) as u8); }
    a[4096] = grown[grown.len - 1];
    let last .= pairs[256];
    last[0] = a[4096];
    return pairs[256][0] * 1000 + grown.len + last[1];
}
// 300 slices or references are more than 4,096 bytes, and 4,000 bytes are not.
fn slices(n: i64) -> i64 { let s = [n, 2]; let parts = [s[..]; 300]; return parts[299][0] + parts[n % 300].len; }
fn growers(n: i64) -> i64 {
    var xs: i64[>..] = [n];
    let refs: i64[>..]&[300] = [xs; 300];
    refs[299].push(5);
    return xs.len * 100 + refs[n][1];
}
fn few(n: i64) -> i64 { var a = [(n as u8); 4000]; a[n] += 1; let b: u8[>..] = [a[n]]; return b[0] * 10 + a[3999]; }
// A place in each round of a loop, and one that is left early.
fn again(n: i64) -> i64 {
    var s = 0;
    for i in 5 {
        var a = [i; 600];
        a[i * 100] = s;
        if i == n { continue; }
        for &x, k in a { if k > 500 { break; } x += k; }
        let own: i64[>..] = [a[400]];
        own.append(a[500..502]);
        if own[1] == n * 101 { return own.len + a[599]; }
        s += own[0] + own[1] + own[2];
    }
    return s;
}
// What a function in it changes, and one that it is handed to.
fn set(a: i64[600]&, i: i64, x: i64) -> i64& { var c = [x; 700]; a[i] += c[i]; return a[i]; }
fn within(n: i64) -> i64 {
    var a = [1; 600];
    var few: i64[>..] = [n];
    fn next(i: i64) { let r .= set(a, i, few[few.len - 1]); r *= 2; few.push(a[i]); }
    for i in 4 { next(i * n); }
    set(a, 599, 3);
    let part = a[598..];
    return part[1] * 100 + few[few.len - 1] + few.len;
}
recursive fn turns(n: i64) -> i64 {
    var a = [n; 600];
    a[n] = beyond(n);
    if n > 0 { a[599] = turns(n - 1); }
    return a[0] + a[n] + a[599];
}
// Left while it is being built.
fn early(n: i64) -> i64 {
    let a: i64[600] = [if n > 3 { return 7; } else { n }; 600];
    var s = a[5];
    for i in 4 {
        let b: i64[601] = [if n == i { break; } else { i + n }; 601];
        s += b[600];
    }
    return s;
}
// A function further in is the first to use it.
fn filled(n: i64) -> i64 { var big: i64[600]; fn fill() { big = [n; 600]; } fill(); return big[3] + big.len; }
// A result is built of one, which is given back within the return.
fn ends(n: i64) -> i64[>..], i64 { let big = [n; 600]; return [big[0], big[599]], big[5] + 1; }
fn main() {
    for n in 6 { print(early(n)); }
    for n in 6 { let a, k = ends(n); print(a, " ", k, " ", filled(n)); }
    for n in 6 { print(most(n), " ", beyond(n), " ", bytes(n), " ", again(n), " ", within(n), " ", turns(n), " ", slices(n), " ", growers(n), " ", few(n)); }
}
