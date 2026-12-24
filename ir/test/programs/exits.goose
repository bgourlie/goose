// Which value leaves when one exit takes over from another (spec 7.3, "Exits").
fn nested(c: bool) -> i64[>..] {
    return [1, if c { return [7, 8, 9]; } else { 2 }];
}
fn pair(c: bool) -> i64[>..], i64 {
    return [1], if c { return [7, 8], 9; } else { 2 };
}
fn below(c: bool) -> i64 {
    return [70], [80, if c { return 5; } else { 2 }] from above;
}
fn above(c: bool) -> i64[>..], i64[>..] {
    return [1, 2], [3, below(c)];
}
fn back(c: bool) -> i64[>..] {
    return [1, block { return [7, if c { break 5; } else { 8 }]; }, 6];
}
fn again() -> i64[>..] {
    var k = 0;
    let v: i64[>..] = loop { k++; break [k, if k < 3 { continue; } else { 99 }]; };
    return v;
}
fn main() {
    print(nested(true), " ", nested(false));
    let a, b = pair(true);
    print(a, " ", b);
    let p, q = above(true);
    print(p, " ", q);
    let r, s = above(false);
    print(r, " ", s);
    print(back(true), " ", back(false));
    print(again());
}
