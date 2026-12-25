// From functions that have structs, which there is no HIR of yet.

// Of what is in one, which can be at any address.
struct Parts { a: u8, b: i64, c: i64[3], d: i32, e: i64&, f: i64[:] }
fn odd(b: i64&, c: i64[3]&, d: i32&) -> i64& { b += c[1]; c = [c[2], c[1], c[0]]; c[2] = b; d -= 1; for &x in c { x += 1; } return c[1]; }
fn part(c: i64[:], n: i64) -> i64[:] { c[0] = c.len; for x in c { c[1] += x * n; } return c[1..]; }
fn whole(c: i64[3]) -> i64[3] { return c * [1, 2, 3]; }
fn turn(r: i64&, s: i64[:]&) -> i64 { s = s[1..]; s[0] += r; return s.len; }

// Of nothing: slices that have no address at all.
struct Views { a: i64[:], b: const u8[:], c: i64[2][:] }
fn blank(xs: i64[:], n: i64) -> i64, bool {
    let ys = xs[n..];
    let zs = ys[..n];
    var a = [1, 2];
    for x in zs { a[0] = x; }
    return zs.len + a[0], xs[..] == zs;
}
fn rest(xs: i64[:], n: i64) -> i64[:] { return xs[n..]; }
fn count(text: const u8[:], rows: i64[2][:]) -> i64 { var n = text[..0].len; for c in text { n += c; } for r in rows[..] { n += r[0]; } return n; }

fn shown(s: const u8[:]) { print(s, "<", s, ">", [s]); }

fn main() {
    var x = 5;
    var xs = [1, 2, 3];
    var p = Parts { 1, 2, [3, 4, 5], 6, x, xs[..] };
    let mid .= odd(p.b, p.c, p.d);
    mid *= 2;
    print(p, " ", part(p.c[..], p.b), " ", p.c, " ", whole(p.c), " ", turn(p.e, p.f), " ", xs, " ", part(p.c[1..], 2));
    let none = default<Views>();
    let u, v = blank(none.a, 0);
    print(u, " ", v, " ", rest(none.a, 0).len, " ", count(none.b, none.c), " ", rest(rest(none.a, 0), 0));
    shown(none.b);
}
