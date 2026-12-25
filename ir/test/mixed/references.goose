// References from one generator to the other: to variables, to elements, to elements of
// elements, captured, returned, kept in arrays, and to arrays that grow in between.
fn add(r: i64&, n: i64) -> i64 { r += n; return r; }
fn either(a: i64&, b: i64&, first: bool) -> i64& { return if first { a } else { b }; }
fn same(a: i64&, b: i64&) -> bool, bool { return a .== b, a .!= b; }
fn small(a: i8&, b: u16&, c: bool&) { a -= 1; b += 1; c = !c; }

fn inside(rows: i64[2][3]&, i: i64, j: i64) -> i64& { return rows[i][j]; }
fn row(rows: i64[2][3]&, i: i64) -> i64[2]& { return rows[i]; }
fn turned(r: i64[2]&) -> i64[2] { return [r[1], r[0]]; }

// An array of references, and references to them.
fn kept(all: i64&[3]&, i: i64, to: i64&) { all[i] .= to; all[i] += 1; }
fn sum(all: i64&[3]) -> i64 { var s = 0; for x in all { s += x; } for &x, i in all { x += i; } return s; }

// Captured: a reference that is rebound, and one that is not.
fn captured(a: i64&, b: i64&) -> i64 {
    var r .= a;
    let fixed .= b;
    fn next() { r .= if r .== a { b } else { a }; fixed += 1; }
    fn deep(n: i64) -> i64 { fn most() -> i64 { r += n; next(); return r; } return most() + r; }
    let x = deep(3);
    next();
    r = r * 2 + x;
    return deep(4);
}

// To an array that grows. `more` stays with the old generator.
fn more(xs: i64[>..]&, n: i64) { for i in n { xs.push(i * 10); } }
fn at(xs: i64[>..]&, i: i64) -> i64& { return xs[i]; }
fn handed(xs: i64[>..]&) -> i64[>..]& { return xs; }
fn both(xs: i64[>..]&, ys: i64[>..]&) -> bool { return xs .== ys; }
fn grown(xs: i64[>..]&) -> i64, i64 {
    let before = xs.len;
    more(xs, 3);
    let r .= at(handed(xs), before);
    more(handed(xs), 2);
    r += 7;
    return before, xs.len + xs[before];
}

fn main() {
    var x = 1; var y = 20;
    print(add(x, 4), " ", add(either(x, y, false), 2), " ", x, " ", y);
    let e, q = same(x, either(x, y, true));
    print(e, q);
    var same_value = x;
    let e2, q2 = same(x, same_value);
    print(e2, q2);
    var a: i8 = 5; var b: u16 = 65535; var c = false;
    small(a, b, c);
    print(a, " ", b, " ", c);
    var rows = [[1, 2], [3, 4], [5, 6]];
    let cell .= inside(rows, 2, 1);
    cell += 100;
    let top .= row(rows, 0);
    top = turned(row(rows, 2));
    print(rows, " ", add(inside(rows, 1, 0), 1), " ", turned(rows[1]));
    var all: i64&[3] = [x, y, rows[0][0]];
    kept(all, 1, x);
    kept(all, 0, rows[2][0]);
    print(sum(all), " ", all, " ", x, " ", y, " ", rows);
    print(captured(x, y), " ", x, " ", y);
    var xs: i64[>..] = [1, 2];
    var ys: i64[>..] = [];
    let u, v = grown(xs);
    print(u, " ", v, " ", xs, " ", both(xs, xs), " ", both(xs, handed(ys)), " ", at(xs, 1));
}
