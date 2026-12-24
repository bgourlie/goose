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
fn seven() -> i64[>..] { print("seven"); return [7, 8]; }
fn past(c: bool, d: bool) -> i64[>..] {
    return block {
        [1, if c {
            defer print("defer");
            return [if d { break seven(); } else { 9 }];
        } else { 2 }]
    };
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
    print(past(true, true), " ", past(true, false), " ", past(false, true));
    print(over(true), " ", over(false));
}
fn over(c: bool) -> i64[>..] {
    var xs: i64[>..] = [1];
    xs.append(block {
        xs = [5, if c { break seven(); } else { 6 }];
        break again();
    });
    return copy(xs);
}
