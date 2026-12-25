// Arrays that grow, read by one generator while functions of the other change them: by
// reference, captured, and passed by value.
fn push(xs: i64[>..<]&, n: i64) { xs.push(n); }
fn cut(xs: i64[>..<]&, n: i64) { xs.resize(n); }
fn sum(xs: const i64[>..<]&) -> i64 { var s = 0; for x in xs { s += x; } return s; }

// The loop goes on with what is added, and stops where the array now ends.
fn chase(xs: i64[>..<]&, most: i64) -> i64 {
    var s = 0;
    for x, i in xs {
        s = s * 3 + x;
        if xs.len < most { push(xs, i + 100); }
        if i == 5 { cut(xs, 6); }
    }
    return s;
}
fn raise(xs: i64[>..<]&) -> i64 {
    var n = 0;
    for &x in xs { x += 1; n++; }
    cut(xs, 3);
    return n * 1000 + xs[xs.len - 1] + xs[1..].len;
}
// The variable leads elsewhere in the middle of the loop.
fn turns(xs: i64[>..<]&, ys: i64[>..<]&) -> i64 {
    var r .= xs;
    var s = 0;
    for x in r { s = s * 10 + x; r .= if r .== xs { ys } else { xs }; }
    return s;
}

fn captured(n: i64) -> i64 {
    var xs: i64[>..] = [n];
    var rows: i64[2][>..] = [[n, n]];
    fn grow(k: i64) { for i in k { xs.push(i); rows.push([i, k]); } }
    fn last() -> i64 { return xs[xs.len - 1] * 10 + rows[rows.len - 1][1]; }
    fn view(k: i64) -> i64 { let s = xs[k..]; grow(2); return s.len * 100 + xs.len; }
    fn deep() -> i64 { fn deeper() -> i64 { grow(1); return last() + xs[0]; } return deeper() + last(); }
    grow(3);
    rows[2] = rows[1];
    rows[0][1] = view(1);
    return deep() + rows[0][1] + rows[2][0];
}

// Passed by value, it is the function's own.
fn counted(xs: i64[>..], n: i64) -> i64 {
    fn most() -> i64 { var m = n; for x in xs { if x > m { m = x; } } return m; }
    return most() * 100 + xs.len;
}
// What a function has of its own comes in between, and two variables of one type.
fn mixed(a: i64[2], xs: i64[>..], b: i64[2], ys: i64[>..]) -> i64 {
    var c = b;
    fn inner() -> i64 { c[1] += xs.len; return a[0] * 1000 + b[0] * 100 + c[0] * 10 + c[1] + ys[0] * 10000; }
    return inner() + xs[1] * 100000;
}
fn refs(all: i64&[>..]&, texts: const u8[:][>..]&) -> i64 {
    for r in all { r += texts[0].len; }
    all[0] .= all[1];
    all[0] += 5;
    return if all.len > 2 && all[1] .== all[0] { all[2] } else { texts[texts.len - 1][0] };
}
fn row(rows: i64[3][>..]&, i: i64) -> i64[3] { rows[i][2] = rows[0][0]; return rows[i]; }

fn main() {
    var xs: i64[>..<] = [1, 2, 3];
    print(sum(xs), " ", chase(xs, 9), " ", xs, " ", raise(xs), " ", xs);
    var ys: i64[>..<] = [7, 8, 9, 5];
    print(turns(xs, ys), " ", sum(ys));
    print(captured(4), " ", counted([3, 9, 2], 5), " ", counted([], 6), " ", mixed([1, 2], [3, 4], [5, 6], [7]));
    var x = 1; var y = 2; var z = 3;
    var all: i64&[>..] = [x, y, z];
    let texts: const u8[:][>..] = ["four", "z"];
    print(refs(all, texts), " ", x, " ", y, " ", z, " ", all);
    var rows: i64[3][>..] = [[1, 2, 3], [4, 5, 6]];
    print(row(rows, 1), " ", rows);
}
