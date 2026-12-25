// A later result makes an array longer or shorter that is a result, too. The other generator has
// it in the place of the result all the same, and leaves the top of the stack elsewhere. How long
// the result is, it says itself.
fn longer(n: i64) -> i64[>..], i64 { let v: i64[>..] = [n]; return v, { v.push(7); v.len }; }
fn shorter(n: i64) -> i64[>..], i64 { let v: i64[>..] = [n, n]; return v, { v.pop(); v.len }; }
// The same of the second one.
fn lengths(n: i64) -> i64[>..], i64[>..], i64 { let v: i64[>..] = [n]; let w: i64[>..] = [n, 1]; return v, w, { v.push(2); w.push(7); w.len }; }
fn moved(n: i64) -> i64[>..] {
    fn size(a: i64[>..]) -> i64 { return a.len; }
    var to: i64[>..] = [9];
    let a, b = longer(n);
    let c, d = shorter(n);
    to.push(a.len * 100 + b * 10 + c.len);
    fn kept(n: i64) -> i64[>..] { let a, b = longer(n); return copy(a); }
    to.push(size(kept(n)));
    var e: i64[>..] = [];
    e, to[0] = shorter(n);
    to.append(e);
    to.push(8);
    return copy(to);
}

fn main() {
    for n in 5 {
        let a, b = longer(n);
        let c, d = shorter(n);
        let p, q, r = lengths(n);
        print(a, " ", b, " ", c, " ", d, " ", p, " ", q, " ", r, " ", moved(n));
    }
}
