// What HIR has no operation for, and is written out (ir/README.md, "Written
// out").
fn swap(xs: i64[>..]&, ys: i64[>..]&) -> i64[>..], i64[>..] { return copy(ys), copy(xs); }
fn fill(n: i64, v: i64) -> i64 { print("fill"); return n * v; }
fn ends(lo: i64, hi: i64) {
    for i, k in lo..hi { print(i, " ", k); if k == 1 { break; } }
}
fn main() {
    var xs: i64[>..] = [1, 2];
    var ys: i64[>..] = [3];
    xs, ys = swap(xs, ys);
    print(xs, " ", ys);
    xs.resize(4, fill(2, 3));
    xs.resize(3);
    print(xs);
    xs.pop_n(2);
    xs.clear();
    let z = [fill(1, 7); 3];
    print(z, " ", xs);
    print(ys == z[..2], " ", ys[..1] == [1]);
    var v: i64[2] = [1, 2];
    v += [10, 20];
    v = [v[1], v[0]];
    print(v);
    ends(-9223372036854775807 - 1, 1);
    ends(1, 1);
    ys.append({ defer ys.push(8); [5, ys.len] });
    print(ys);
}
