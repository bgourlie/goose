// What an array is that a `return … from` cannot leave where it is on the way: one that is on the stack where the result
// goes. The compiler's own generator has some of these wrong.

// An array is on the stack where the result goes if it is one itself, also that of a function further out. And something else
// can lead there.
fn grow(xs: i64[>..]&) { xs.push(5); }
fn growall(rs: i64[>..]&[:]) { for r in rs { r.push(5); } }
fn growin(rs: i64[>..]&[1]) { rs[0].push(5); }
fn growthem(rs: i64[>..]&[>..]&) { rs[0].push(5); }

fn mid(n: i64) -> i64[>..] {
    let mine: i64[>..] = [1, 2];
    if n > 1 { return [n, { mine.push(3); mine.len }] from high; }
    return mine;
}
fn high(n: i64) -> i64[>..] { return mid(n); }
fn top(n: i64, how: i64) -> i64[>..] {
    var out: i64[>..] = [10, 20];
    fn captured() { defer out.push(5); if n > 1 { return [n, 9] from top; } }
    fn handed() { defer grow(out); if n > 1 { return [n, 9] from top; } }
    fn through() { let r .= out; defer grow(r); if n > 1 { return [n, 9] from top; } }
    fn stepped() { let r .= out; defer r.push(5); if n > 1 { return [n, 9] from top; } }
    fn within() { fn more() { out.push(5); } defer more(); if n > 1 { return [n, 9] from top; } }
    fn byslice() { let rs: i64[>..]&[1] = [out]; defer growall(rs[..]); if n > 1 { return [n, 9] from top; } }
    fn byarray() { let rs: i64[>..]&[1] = [out]; defer growin(rs); if n > 1 { return [n, 9] from top; } }
    fn bygrown() { let rs: i64[>..]&[>..] = [out]; defer growthem(rs); if n > 1 { return [n, 9] from top; } }
    fn nestedgrown() { let rs: i64[>..]&[>..] = [out]; fn more() { rs[0].push(5); } defer more(); if n > 1 { return [n, 9] from top; } }
    fn nestedref() { var r: i64[>..]& = out; fn more() { r.push(5); } defer more(); if n > 1 { return [n, 9] from top; } }
    fn appends() { defer out.append([5, 6]); if n > 1 { return [n, 9] from top; } }
    fn assigns() { defer out = [5, 6, 7, 8]; if n > 1 { return [n, 9] from top; } }
    fn inblock() { return if n > 1 { [n, { out.push(5); out.len }] } else { [n] } from top; }
    fn first() { return [n, { out.push(5); out.len }] from top; }
    fn pops() { defer { out.pop(); print(out); } return [n, 9] from top; }
    if how == 1 { captured(); }
    if how == 2 { handed(); }
    if how == 3 { through(); }
    if how == 4 { stepped(); }
    if how == 5 { within(); }
    if how == 6 { byslice(); }
    if how == 7 { byarray(); }
    if how == 8 { bygrown(); }
    if how == 9 { nestedgrown(); }
    if how == 10 { nestedref(); }
    if how == 11 { appends(); }
    if how == 12 { assigns(); }
    if how == 13 { inblock(); }
    if how == 14 { first(); }
    if how == 15 { pops(); }
    return out;
}
// The array that a break gives comes where the result was, which was there already.
fn round(n: i64) -> i64[>..], i64 {
    fn deep() -> i64[>..] {
        let out: i64[>..] = loop { if n < 9 { return [n, 1, 2], (if n == 1 { break [n, 3]; } else { n }) from round; } break [8]; };
        out.push(4);
        return out;
    }
    return deep(), 5;
}
// Both results wait, one on each of two stacks, and the line goes to the next.
fn pair(n: i64) -> i64[>..], i64[>..] {
    var out: i64[>..] = [10, 20];
    fn line() { defer { out.push(5); print("line ", out); } if n > 1 { return [n, 1, 2], [out.len] from pair; } }
    fn around() { defer { out.push(6); print("around ", out); } line(); }
    around();
    return out, [n];
}
// One return in another, of which the first has a result already: that may stay behind the other's, or has to go.
fn behind(n: i64) -> i64[>..], i64 {
    if n == 1 { return [n, 1], if n > 0 { return [n], 6 from ahead; } else { n }; }
    if n == 2 { return [n, if n > 0 { return [1, 2], n; } else { 3 }], 5 from ahead; }
    if n == 3 { return [n], if n > 0 { return [3, 4], n; } else { 3 } from ahead; }
    return [n, { let q: i64[>..] = [n, n]; if n > 4 { return q, 2; } q.len }], 7 from ahead;
}
fn ahead(n: i64) -> i64[>..], i64 { let a, b = behind(n); a.push(8); return a, b; }

fn main() {
    print(high(1), high(2));
    for how in 1..16 { print(how, top(1, how), top(2, how)); }
    for n in 1..3 { let a, b = round(n); print(a, b); }
    for n in 1..3 { let a, b = pair(n); print(a, b); }
    for n in 1..6 { let a, b = ahead(n); print(a, b); }
}
