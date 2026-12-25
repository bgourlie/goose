// Exits that give up what is being built, with a return that a loop gives up twice.
fn begun(n: i64) -> i64[>..] {
    for i in n { return [i, 1, if n > 2 { break; } else { n }]; }
    for i in n { return [i, if i < 2 { continue; } else { n }]; }
    return [n];
}
fn find(xs: i64[:], x: i64) -> i64 {
    for y, i in xs { if y == x { return i from among; } }
    return -1;
}
fn among(xs: i64[>..]&, x: i64) -> i64 {
    let own: i64[>..] = [x];
    defer xs.push(own.len);
    xs.append([x, 8]);
    xs.append([find(xs, x + 1), 9]);
    print("not among ", find(own, x + 2));
    return own.len + 6;
}
fn main() {
    print(begun(0), " ", begun(1), " ", begun(3));
    let xs: i64[>..] = [1, 2];
    print(among(xs, 1), " ", xs);
    print(among(xs, 5), " ", xs);
}
