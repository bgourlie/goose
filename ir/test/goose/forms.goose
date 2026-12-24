// What each construct becomes: forms.hir is the HIR of this.

fn both() -> i64, bool { return 1, true; }
fn never() { abort("no"); }

fn values(a: i32, var b: i64) -> i64 {
    let c = a + 1;
    b += c;
    let d: u8 = 1 << 3;
    let e, f = both();
    let g = f && b > 2 || !f;
    print("g ", g, d as! i8);
    return if g { e / b } else { a };
}

fn arms(n: i64) -> i64 {
    if n == 1 { print("one"); } else if n == 2 { return 2; } else { print("more"); }
    match n { 0 => 5, 2..4, 7 => { return 1; }, _ => n }
}

fn loops(n: i64) {
    guard n > 0 else { return; }
    var i = 0;
    while i < n { i++; if i == 3 { continue; } }
    for k: u8 in 250..256 { if k == n { break; } }
    for x, k in -n..n { print(x, k); }
    let last = loop { if i > 9 { break i; } i *= 2; };
    let same = block { if last == 10 { break 0; } last };
    assert(same != 5);
}

fn main() {
    print(values(3, 4), arms(7));
    loops(2);
    never();
}
