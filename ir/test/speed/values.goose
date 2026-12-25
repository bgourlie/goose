// Functions that are handed functions, and values from an `if` and from blocks.
fn each<F>(n: i64) { for i in n { F(i); } }
fn fold<F>(xs: i64[:], first: i64) -> i64 { var a = first; for x in xs { a = F(a, x); } return a; }
fn main() {
    var xs: i64[>..] = [];
    each(1000) { i => xs.push(if i & 3 == 0 { i } else if i & 3 == 1 { -i } else { let k = i * i; k & 255 }); };
    var t = 0;
    for k in 500000 { t = fold(xs[..], t & 7) { a, x => if x > a { a + 1 } else { a ^ x } }; }
    print(t);
}
