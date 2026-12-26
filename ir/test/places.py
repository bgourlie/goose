"""For run.py: PLACES is where MIR has the arrays that a function returns by their names:
functions f, what is done with their arrays, in the order of the text, and how many elements
main's call copies. TAKEN is when an array gets its stack, in HIR as the translator does not
make it from Goose."""

OTHERS = """
fn list(n: i64) -> i64[>..] { return [n; 4]; }
fn two(n: i64) -> i64[>..], i64[>..] { return [n; 4], [n; 5]; }
fn sum(xs: const i64[:]) -> i64 { var s = 0; for x in xs { s += x; } return s; }
fn grow(xs: i64[>..]&) -> i64 { xs.push(1); return xs.len; }
fn same(xs: i64[>..]&) -> i64[>..]& { return xs; }
fn id(x: i64&) -> i64& { return x; }
fn main() { f(3); }
"""

PLACES = [
    # It is the result from the beginning on.
    ("fn f(n: i64) -> i64[>..] { var a: i64[>..] = []; for i in n { a.push(i); } return a; }",
     "take result 0, @a; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); a.push(n); return a; }",
     "take result 0, @a; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); fn more() { a.push(4); } more(); return a; }",
     "take result 0, @a; keep result 0, @a", 0),
    # Another return gives what an `if` or a block does, or never gets there.
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); if n > 5 { return if n > 8 { [n] } else { list(n) }; } return a; }",
     "take result 0, @a; give @a; build result 0; build result 0; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); if n > 5 { return block { if n > 8 { break [n]; } [n, n] }; } return a; }",
     "take result 0, @a; give @a; build result 0; build result 0; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); if n > 5 { var k = n; return loop { k -= 1; if k > 5 { continue; } break [k]; }; } return a; }",
     "take result 0, @a; give @a; build result 0; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64, i64[>..] { let a: i64[>..] = list(n); if n > 5 { return stop(), []; } return n, a; }\nfn stop() -> i64 { abort(\"no\"); }",
     "take result 1, @a; keep result 1, @a", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); if n > 5 { return if n > 8 { [a.len] } else { list(n) }; } return a; }",
     "take 0, @a; build result 0; build result 0; give @a; build result 0; copy $r#3, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); if n > 5 { return if n > 8 { [n] } else { list(n) }, a.len; } return a, n; }",
     "take 0, @a; build result 0; build result 0; give @a; build result 0; copy $r#3, @a moved; give @a", 4),
    # These are copies: one that the program asks for, and one of what belongs to the caller.
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); return copy(a); }",
     "take 0, @a; build result 0; copy $r, @a; give @a", 4),
    ("fn f(n: i64) -> i64[>..] { return g([n, 2], n); }\nfn g(a: i64[>..], n: i64) -> i64[>..] { a.push(n); return a; }",
     "build result 0; take 0, @tmp; give @tmp", 3),
    # What other returns build needs nothing of it, or does.
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); if n > 5 { return []; } return a; }",
     "take result 0, @a; give @a; build result 0; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); let k = a.len; if n > 5 { return [k]; } return a; }",
     "take result 0, @a; give @a; build result 0; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64, i64[>..] { let a: i64[>..] = list(n); if n > 5 { return a.len, []; } return 1, a; }",
     "take result 1, @a; give @a; build result 1; keep result 1, @a", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); if n > 5 { return [a.len]; } return a; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); if n > 5 { return [], a.len; } return a, 1; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    # What comes after it in the same return changes it, or could.
    ("fn f(n: i64) -> i64, i64[>..] { let a: i64[>..] = list(n); return grow(a), a; }",
     "take result 1, @a; keep result 1, @a", 0),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); return a, grow(a); }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); return a, a.len + sum(a[..]); }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); return a, { a[0] = 2; a.len }; }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let r .= a[0]; return a, { r = 2; n }; }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let r .= id(a[0]); return a, { r = 2; n }; }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    # In each way that there is to change it.
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); return a, a.pop(); }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); return a, { a.clear(); 1 }; }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); return a, { a.append([1]); 1 }; }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { var a: i64[>..] = list(n); return a, { a = [1]; 1 }; }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); fn more() -> i64 { a.push(4); return a.len; } return a, more(); }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let r .= a[0]; fn set() -> i64 { r = 5; return 1; } return a, set(); }",
     "take 0, @a; build result 0; copy $r, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let rs: i64&[>..] = [a[0]]; return a, set(rs); }\nfn set(rs: i64&[>..]&) -> i64 { rs[0] = 5; return 1; }",
     "take 0, @a; take 1, @rs; build result 0; copy $r, @a moved; give @rs; give @a", 4),
    # Something else leads into it.
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let r .= same(a); if n > 5 { return [1], r.len; } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let s = a[1..]; if n > 5 { return [1], s.len; } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let s = a[1..]; if n > 5 { return [1], s[0]; } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    # What leads there comes from an operation of each kind, or from a call that is handed the array.
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let r .= a.push(n); if n > 5 { return [1], r; } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 5),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let s = if n > 2 { a[..] } else { a[1..] }; if n > 5 { return [1], s[0]; } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let s = loop { if n > 2 { break a[..]; } }; if n > 5 { return [1], s[0]; } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); for &x in a[1..] { if n > 5 { return [1], x; } } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let s = a[..]; for &x in s { if n > 5 { return [1], x; } } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let r .= a; for &x in r { if n > 5 { return [1], x; } } return a, n; }",
     "take 0, @a; build result 0; give @a; build result 0; copy $r#2, @a moved; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let rs: i64&[>..] = [a[0]]; if n > 5 { return [1], { print(rs); 2 }; } return a, n; }",
     "take 0, @a; take 1, @rs; build result 0; give @rs; give @a; build result 0; copy $r#2, @a moved; give @rs; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let rs: i64&[>..] = [a[0]]; let qs = copy(rs); if n > 5 { return [1], qs[0]; } return a, n; }",
     "take 0, @a; take 1, @rs; take 2, @qs; copy $qs, @rs; build result 0; give @qs; give @rs; give @a; build result 0; copy $r#2, @a moved; give @qs; give @rs; give @a", 5),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let rs: i64&[>..] = [n]; hold(rs, a[0]); if n > 5 { return [1], rs[1]; } return a, n; }\nfn hold(rs: i64&[>..]&, r: i64&) { rs.push(r); }",
     "take 0, @a; take 1, @rs; build result 0; give @rs; give @a; build result 0; copy $r#2, @a moved; give @rs; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let rs = firsts(a); if n > 5 { return [1], rs[0]; } return a, n; }\nfn firsts(a: i64[>..]&) -> i64&[>..] { return [a[0]]; }",
     "take 0, @a; take 1, @rs; build result 0; give @rs; give @a; build result 0; copy $r#2, @a moved; give @rs; give @a", 4),
    # But not from a call that is handed something else.
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let b = [n, 2]; let r .= id(b[0]); if n > 5 { return [1], r; } return a, n; }",
     "take result 0, @a; give @a; build result 0; keep result 0, @a", 0),
    # And is only there when a loop goes round again.
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let rs: i64&[>..] = [n]; for k in n { for r in rs { if n > 5 { return [1], r; } } rs.push(a[0]); } return a, n; }",
     "take 0, @a; take 1, @rs; build result 0; give @rs; give @a; build result 0; copy $r#2, @a moved; give @rs; give @a", 4),
    ("fn f(n: i64) -> i64[>..], i64 { let a: i64[>..] = list(n); let rs: i64&[>..] = [n]; fn more() { rs.push(a[0]); } for k in n { for r in rs { if n > 5 { return [1], r; } } more(); } return a, n; }",
     "take 0, @a; take 1, @rs; build result 0; give @rs; give @a; build result 0; copy $r#2, @a moved; give @rs; give @a", 4),
    # So may what is read from one variable, or only what is read from another.
    ("fn f(n: i64) -> i64[>..], i64 { let xs = [n]; let a: i64[>..] = list(n); let s = a[1..]; let r .= xs[0]; a[0] = s[0]; if n > 5 { return [1], r; } return a, n; }",
     "take result 0, @a; give @a; build result 0; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..], i64 { var x = n; let a: i64[>..] = list(n); let q .= a[1]; let r .= x; q = 7; return a, { r = 5; n }; }",
     "take result 0, @a; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..], i64 { var x = n; let a: i64[>..] = list(n); let q: i64&[>..] = []; q.push(x); q.push(a[1]); return a, { q[1] = 5; n }; }",
     "take 0, @a; take 1, @q; build result 0; copy $r, @a moved; give @q; give @a", 4),
    # The first and the second could both be result 0, but only the first could be result 1.
    ("fn f(n: i64) -> i64[>..], i64[>..], i64 { let a: i64[>..] = list(n); let b: i64[>..] = list(n); let c: i64[>..] = list(n); if n > 5 { return b, c, grow(c); } return a, a, n; }",
     "take result 1, @a; take result 0, @b; take 0, @c; give @a; build result 1; copy $r#2, @c moved; give @c; keep result 0, @b; give @b; build result 0; copy $r#3, @a moved; give @c; keep result 1, @a", 4),
    # Two results: of two arrays, also from the same call, of one, and by turns.
    ("fn f(n: i64) -> i64[>..], i64[>..] { let a: i64[>..] = list(n); let b: i64[>..] = list(n + 1); return a, b; }",
     "take result 0, @a; take result 1, @b; keep result 1, @b; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..], i64[>..] { let a: i64[>..] = list(n); let b: i64[>..] = list(n + 1); return b, a; }",
     "take result 1, @a; take result 0, @b; keep result 0, @b; keep result 1, @a", 0),
    ("fn f(n: i64) -> i64[>..], i64[>..] { let a, b = two(n); a.push(1); return a, b; }",
     "take result 0, @a; take result 1, @b; keep result 1, @b; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..], i64[>..] { let a: i64[>..] = list(n); return a, a; }",
     "take result 0, @a; build result 1; copy $r#2, @a moved; keep result 0, @a", 4),
    ("fn f(n: i64) -> i64[>..], i64[>..] { let a: i64[>..] = list(n); let b: i64[>..] = [n]; if n > 5 { return a, a; } return b, a; }",
     "take result 1, @a; take result 0, @b; give @b; build result 0; copy $r, @a moved; keep result 1, @a; keep result 0, @b; keep result 1, @a", 0),
    ("fn f(n: i64) -> i64[>..], i64[>..] { let a: i64[>..] = list(n); let b: i64[>..] = [n]; if n > 5 { return a, b; } return b, a; }",
     "take result 1, @a; take 0, @b; build result 0; copy $r, @a moved; give @a; build result 1; copy $r#2, @b moved; give @b; build result 0; copy $r#3, @b moved; give @b; keep result 1, @a", 1),
    # It could be both, and is the one that no other is ever returned as.
    ("fn f(n: i64) -> i64[>..], i64[>..], i64 { let a: i64[>..] = list(n); let c: i64[>..] = list(n); if n > 5 { return c, [], grow(c); } return a, a, 0; }",
     "take result 1, @a; take 0, @c; build result 0; copy $r, @c moved; give @a; build result 1; give @c; build result 0; copy $r#3, @a moved; give @c; keep result 1, @a", 4),
    # A call builds both.
    ("fn f(n: i64) -> i64[>..], i64[>..] { let a: i64[>..] = list(n); if n > 5 { return two(n); } return [1], a; }",
     "take result 1, @a; give @a; build result 0; build result 1; build result 0; keep result 1, @a", 0),
    # Two arrays for one result: the first is, or both if one is not there for the other.
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); let b: i64[>..] = [n]; if n > 5 { return a; } return b; }",
     "take result 0, @a; take 0, @b; give @b; keep result 0, @a; give @a; build result 0; copy $r#2, @b moved; give @b", 1),
    ("fn f(n: i64) -> i64[>..] { if n > 5 { let a: i64[>..] = list(n); return a; } let b: i64[>..] = [n]; b.append(list(n)); return b; }",
     "take result 0, @a; keep result 0, @a; take result 0, @b; keep result 0, @b", 0),
    ("fn f(n: i64) -> i64[>..] { for i in n { let a: i64[>..] = list(i); if i > 1 { return a; } } return []; }",
     "take result 0, @a; keep result 0, @a; give @a; build result 0", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); { let b: i64[>..] = [n]; b.append(a); if n < 5 { return b; } } return a; }",
     "take result 0, @a; take 0, @b; copy $b#2, @a; give @a; build result 0; copy $r, @b moved; give @b; give @b; keep result 0, @a", 9),
    # A return without its name.
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); return if n > 5 { [n] } else { list(n) }; }",
     "take 0, @a; build result 0; build result 0; give @a", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); return if n > 5 { [n] } else { copy(a) }; }",
     "take 0, @a; build result 0; build result 0; copy $r#2, @a; give @a", 4),
    # Where another return builds depends on the way.
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); if n > 5 { return if n > 6 { [n] } else { list(n) }; } return a; }",
     "take result 0, @a; give @a; build result 0; build result 0; keep result 0, @a", 0),
    ("fn f(n: i64) -> i64[>..] { if n > 5 { return if n > 6 { [n] } else { list(n) }; } let a: i64[>..] = list(n); return a; }",
     "build result 0; build result 0; take result 0, @a; keep result 0, @a", 0),
    # An array in a return that has a result already is none, one whose return can be left may be, and what is after a loop
    # does not depend on the ways through it.
    ("fn f(n: i64) -> i64[>..], i64 { for i in n { let a: i64[>..] = list(i); return a, if i == 1 { continue; } else { i }; } return [], 0; }",
     "take result 0, @a; give @a; keep result 0, @a; build result 0", 0),
    ("fn f(n: i64) -> i64[>..], i64 { return [n], { let q: i64[>..] = list(n); if n > 1 { return q, 2; } q.len }; }",
     "build result 0; take 0, @q; build result 0; copy $r#2, @q moved; give @q; give @q", 4),
    ("fn f(n: i64) -> i64[>..], i64 { var k = n; return loop { k -= 1; if k > 5 { continue; } break [k]; }, if n > 2 { return [n], 1; } "
     "else { 3 }; }",
     "build result 0; build result 0", 0),
    ("fn f(n: i64) -> i64[>..], i64 { return [n], if n > 5 { return block { if n > 8 { break [n]; } [n, n] }, if n > 9 { return [n], 1; } "
     "else { 3 }; } else { 2 }; }",
     "build result 0; build result 0; build result 0; build result 0", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = block { [n, if n > 1 { break [n, 7]; } else { 2 }] }; let b: i64[>..] = block { [n, if n > 1 { "
     "break [n, 7]; } else { 2 }] }; a.append(b); return a; }",
     "take result 0, @a; take 0, @b; copy $a#3, @b; give @b; keep result 0, @a", 2),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = [n, { let b: i64[>..] = block { [n, if n > 1 { break [n, 7]; } else { 2 }] }; if n > 8 { "
     "return b; } b.len }]; return a; }",
     "take result 0, @a; take 0, @b; give @a; build result 0; copy $r, @b moved; give @b; give @b; keep result 0, @a", 0),
    # What a return from brings is copied if something was given back below it, and twice where it is put aside.
    ("fn f(n: i64) -> i64[>..] { fn k() { if n > 1 { return [n, n] from f; } } k(); return [n]; }",
     "build result 0", 0),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); fn k() { if n > 1 { return [n, n] from f; } } k(); return a; }",
     "take result 0, @a; give @a; keep result 0, @a", 2),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); fn k() { defer a.push(1); if n > 1 { return [n, n] from f; } } k(); return a; }",
     "take result 0, @a; give @a; keep result 0, @a", 4),
    ("fn f(n: i64) -> i64[>..] { let a: i64[>..] = list(n); fn k() { if n > 1 { return [n, n] from f; } } fn l() { defer a.push(1); k(); } l(); "
     "return a; }",
     "take result 0, @a; give @a; keep result 0, @a", 6),
]

FIRST = "print as $t { build init @a as $a { write $a, 1:i64 } render $t, @a }"
AROUND = f"local @a: i64[>..] local @b: i64[>..] build init @b as $b {{ {FIRST} }}"
TAKEN = [
    # Nothing comes after the print until the array is given back, or something does.
    (f"scope {{ local @a: i64[>..] {FIRST} }} call g() !1 return", "print 0; take 1, @a; give @a; call g() free 0"),
    (f"local @a: i64[>..] {FIRST} call g() !1 return", "take 0, @a; print 1; call g() free 1; give @a"),
    (f"scope {{ {AROUND} }} call g() !1 return", "take 0, @b; print 1; take 2, @a; give @a; give @b; call g() free 0"),
    (f"{AROUND} call g() !1 return", "take 0, @b; take 1, @a; print 2; call g() free 2; give @a; give @b"),
    # A drop and an exit are on no stack. In a defer that runs after what is around
    # it was given up, those stacks are free.
    ("local @b: i64[>..] block :b { build init @b as $b { local @a: i64[>..] print as $t { build init @a as $a { write $a, 1:i64 } render $t, @a "
     "} break :b } } return", "take 0, @b; print 1; take 2, @a; give @a; give @b"),
    ("block :b { defer { local @c: i64[>..] build init @c as $c { } } print as $t { break :b } } return", "print 0; take 0, @c; give @c; take 0, @c#2; give @c#2"),
    ("block :b { defer { local @c: i64[>..] build init @c as $c { } } scope { local @a: i64[>..] build init @a as $a { } break :b } } return", "take 0, @a; give @a; take 0, @c; give @c; take 0, @c#2; give @c#2"),
    # What a return from can put aside is behind what is there already: one that only its first block uses comes after it, and
    # one that both use before it.
    ("return } fn k(%r: i64[>..]&) { local @c: i64[>..] defer { push %r.*, 1:i64 } return from h { build init @c as $c { } build result 0 as $r { "
     "copy $r, @c } } } fn h() -> i64[>..] { exit 0:i64", "aside 0; take 1, @c; give @c"),
    ("return } fn k(%r: i64[>..]&) { local @c: i64[>..] defer { push %r.*, 1:i64 push @c, 1:i64 } return from h { build init @c as $c { } build "
     "result 0 as $r { copy $r, @c } } } fn h() -> i64[>..] { exit 0:i64", "take 0, @c; aside 1; give @c"),
    # An array that is a result has its place before the return from, and the result of another function is none.
    ("return } fn k(%c: bool) -> i64[>..] { local @a: i64[>..] return from h { print as $t { } build init @a as $a { } if %c { return { build "
     "result 0 as $r { move $r, @a } } } build result 0 as $s { } } } fn h() -> i64[>..] { exit 0:i64", "take result 0, @a; print 0; give @a"),
    ("return } fn k(%c: bool) -> i64[>..] { local @a: i64[>..] build init @a as $a { } if %c { return from h { build result 0 as $r { move $r, @a "
     "} } } exit 0:i64 } fn h() -> i64[>..] { exit 0:i64", "take 0, @a; give @a"),
    # Nothing is put aside for what changes before there is something of a result, or gets shorter while it waits. If
    # nobody knows how much that would be, the function stays HIR.
    ("return } fn k(%r: i64[>..]&, %c: bool) -> i64[>..] { return from h { if %c { return { build result 0 as $s { } } } if %c { return from f2 { "
     "build result 0 as $t { } } } push %r.*, 1:i64 build result 0 as $r { } } } fn f2() -> i64[>..] { exit 0:i64 } fn h() -> i64[>..] { exit "
     "0:i64", ""),
    ("return } fn k(%r: i64[>..]&) { defer { truncate %r.*, 0:i64 } return from h { build result 0 as $r { } } } fn h() -> i64[>..] { exit 0:i64", ""),
    ("return } fn k(%r: i64[>..]&) { defer { build assign %r.* as $b { } } return from h { build result 0 as $r { } } } fn h() -> i64[>..] { exit 0:i64", ""),
    ("return } fn k(%r: i64[>..]&) { return from h { scope { push %r.*, 1:i64 build result 0 as $r { } } } } fn h() -> i64[>..] { exit 0:i64", ""),
    ("return } fn k(%r: i64[>..]&) { return from h { scope { build result 0 as $r { } push %r.*, 1:i64 } } } fn h() -> i64[>..] { exit 0:i64", "aside 0"),
    ("return } fn k(%r: i64[>..]&) { return from h { scope { build result 0 as $r { } } push %r.*, 1:i64 } } fn h() -> i64[>..] { exit 0:i64", "aside 0"),
    ("return } fn k() { local @a: i64[>..] build init @a as $a { } %r = ref @a %s = ref %r.* defer { push %s.*, 1:i64 } return from h { build result 0 as $r { } } } "
     "fn h() -> i64[>..] { exit 0:i64", "take 0, @a; give @a"),
    ("return } declare fn e() return from { ? } fn k(%r: i64[>..]&) { defer { push %r.*, 1:i64 } call e() !1 return", "call e()"),
]
