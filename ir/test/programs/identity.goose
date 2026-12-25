// A parameter is a copy (docs/goose_spec.md, §7.2): two of them are two arrays, and none is the one that
// the caller has, whatever they are handed. A comparison of references shows that, also in `==`, and what
// checks that something is in an array: `index_of` and `range_index`, which HIR does not have. The other
// generator hands over the same pointer twice, and is wrong here (test/mixed.py: OTHERWISE).
fn same(x: i64[40], y: i64[40]) -> bool { let s: const i64[:] = x[..]; let t: const i64[:] = y[..]; return s[0] .== t[0]; }
fn same_as(x: i64[40], y: i64[40], n: i64) -> bool { return if n > 0 { same(x, y) } else { same(y, y) }; }
recursive fn same_after(x: i64[40], n: i64) -> bool { return if n > 0 { same_after(x, n - 1) } else { same(x, x) }; }
fn as_given(x: i64[40], s: const i64[:]) -> bool { let t: const i64[:] = x[..]; return s[0] .== t[0]; }
fn itself(x: i64[40]) -> bool { let s: const i64[:] = x[..]; let t: const i64[:] = x[..]; return s[0] .== t[0]; }
fn small(x: i64[4], y: i64[4]) -> bool { let s: const i64[:] = x[..]; let t: const i64[:] = y[..]; return s[0] .== t[0]; }

fn members(x: i64[40], y: i64[40]) -> bool { let s: const i64[:] = x[..]; let t: const i64[:] = y[..]; let p: const i64&[1] = [s[0]]; let q: const i64&[1] = [t[0]]; return p == q; }
fn slices(x: i64[40], y: i64[40]) -> bool { let s: const i64[:] = x[..]; let t: const i64[:] = y[..]; let p: const i64[:][1] = [s]; let q: const i64[:][1] = [t]; return p != q; }

fn main() {
    let a: i64[40] = [1; 40];
    let b: i64[4] = [1; 4];
    print(same(a, a), " ", same_as(a, a, 1), " ", same_as(a, a, 0), " ", same_after(a, 2), " ", as_given(a, a[..]), " ", itself(a), " ", small(b, b), " ", members(a, a), " ", slices(a, a));
}
