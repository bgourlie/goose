// What an array looks like while values are being appended to it.
fn show(xs: i64[>..]&) { print(xs.len, " ", xs); }
fn view(xs: i64[>..]&) -> i64[>..] {
    show(xs);
    return [xs.len, xs[0], xs.len];
}
fn grow(xs: i64[>..]&, x: i64) -> i64 {
    xs.push(x);
    return x;
}
fn partly(xs: i64[>..]&, stop: bool) {
    defer show(xs);
    xs.append([xs.len, grow(xs, 50), if stop { return; } else { xs.len }]);
}
fn main() {
    var a: i64[>..] = [1];
    a.append(view(a));
    a.append({ defer show(a); view(a) });
    partly(a, true);
    partly(a, false);
    a.append({ a.pop(); view(a) });
    show(a);
}
