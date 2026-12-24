// References and slices: which one is meant, and what is compared.
fn ends(xs: i64[:], k: i64) -> i64[:] { return xs[..^k]; }
fn main() {
    var x: i64 = 1;
    var y: i64 = 1;
    var r .= x;
    let s .= y;
    print(r .== s, " ", r .== x, " ", r .!= s);
    r = 5;
    r .= y;
    r += 10;
    print(x, " ", y);
    var a: i64[>..] = [1, 2, 3, 4];
    let e .= a[2];
    a[0] = { e = 30; a[2] };
    print(a, " ", ends(a, 1), " ", ends(a[1..], 2));
    let parts: i64[:][3] = [a[0..0], a[1..1], a[..0]];
    print(parts[0..1] == parts[1..2], " ", parts[0..1] == parts[2..3]);
    let last .= a.push(5);
    last = 50;
    print(a);
    let word = "none";
    print(word, " ", word[1..], " ", word.len);
}
