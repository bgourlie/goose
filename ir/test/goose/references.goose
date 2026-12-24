// References, slices and captured variables, as HIR and by the compiler.
import std;

// ---- References ----

fn add(r: i64&) -> i64 { r += 1; r++; r = r * 2; r }
fn twice(n: const i64&) -> i64 { n * 2 }
fn same(a: i64&, b: i64&) -> bool { a .== b }
fn pick(xs: i64[>..]&, i: i64) -> i64& { xs[i] }
fn either(a: i64&, b: i64&, first: bool) -> i64& { if first { a } else { b } }
fn whole(xs: i64[2]&) -> i64[2] { xs }
fn follow() {
    var x = 1; var y = 10;
    print(add(x), x, twice(x), same(x, x), same(x, y));
    var r .= x;
    r = 5;
    let copied = r;
    let also .= r;
    r .= y;
    r += 1;
    also *= 3;
    print(x, y, r, copied, also, r .== y, r .!= y, r == 11);
    var a = [1, 2, 3];
    var xs: i64[>..] = [4, 5];
    let e .= a[1];
    e = 20;
    let f .= pick(xs, 1);
    f = 50;
    add(pick(xs, 0));
    add(either(x, y, false));
    add(either(a[0], xs[1], true));
    print(a, xs, y, either(x, y, x > y), pick(xs, 0) + 1);
    let chosen: i64& = if y > 5 { x } else { y };
    chosen = 0;
    let last = block { if x > 0 { break y; } either(x, y, true) };
    let out: i64& = loop { break pick(xs, 1); };
    out++;
    print(x, last, xs, !(out > 3), -out, out as u8);
}
fn arrays() {
    var xs: i64[>..] = [1, 2];
    let all .= xs;
    all.push(3);
    let new .= xs.push(4);
    new += 1;
    all.append(all);
    all[0] = 9;
    print(xs, all.len, all[7], all == xs, all == [9], xs.pop() + all.pop(), copy(all));
    all = [5, 6];
    print(xs, all.push(8), xs.len);
    all.resize(5, 1); all.pop_n(1); print(xs); all.clear(); print(all);
    var a = [1, 2];
    let b: i64[2]& = a;
    let was = b;
    b = [b[1], b[0]];
    b *= 3;
    print(a, was, b + was, -b, whole(b), b == [6, 3], b.len);
    var rows: i64[2][>..] = [[1, 2], [3, 4]];
    let row .= rows[1];
    row[0] = 30;
    row += [1, 1];
    let added .= rows.push(a);
    added[0] = 0;
    print(rows, row, added, a);
    let grown = xs;
    grown.push(7);
    print(xs, grown);
}
fn held() {
    var x = 1; var y = 2; var z = 3;
    var refs: i64&[2] = [x, y];
    refs[0] = 5;
    refs[1] .= z;
    refs[1] += 1;
    print(refs, x, y, z, refs[0] .== x, refs[1] .== y, refs == refs, refs[0] + refs[1]);
    let r .= refs[0];
    refs[0] .= y;
    r = 8;
    print(x, refs[0], r);
    var many: i64&[>..] = [];
    let first .= many.push(x);
    first++;
    many.push(refs[0]); many.push(y);
    print(many, many.len, many[1] .== many[2], many.pop() .== y, x);
    for q in many { q += 10; }
    for &q, i in many { q += i; }
    print(many, x, y);
    swap_at(many[..], 0, 1);
    print(many, x, y, many[0] .== y, min(x, y), max(many[0], many[1]), min(many[..]));
    var others: i64&[2] = [y, x];
    print(many == others, others == refs, [x, y][..] == [x, y]);
}

// ---- Slices ----

fn total(xs: const i64[:]) -> i64 { var s = 0; for x in xs { s += x; } s }
fn fill(xs: i64[:], v: i64) { for &x in xs { x = v; } }
fn rest(xs: i64[:]) -> i64[:] { xs[1..] }
fn longer(a: i64[:], b: i64[:]) -> i64[:] { if a.len > b.len { a } else { b } }
fn drop(s: i64[:]&) { s = s[1..]; }
fn split(xs: i64[>..]&) -> i64[:], i64& { return xs[1..], xs[0]; }
fn several() {
    var xs: i64[>..] = [1, 2, 3];
    var copied: i64[>..] = [9]; var first = 0;
    copied, first = split(xs);
    first = 100;
    var tail, head = split(xs);
    head = 5; tail[0] = 6;
    let only: i64[>..] = split(xs);
    print(xs, copied, first, tail, head, only);
}
// A temporary lasts as long as its statement.
fn made(n: i64) -> i64[2] { return [n, n + 1]; }
fn value(r: const i64&) -> i64 { return r; }
fn temporaries() {
    print(total((loop { break [3, 4]; })[..]), total(made(5)[1..]), value(made(3)[1]), made(3)[..] == [3, 4]);
    for x in (if value(made(1)[0]) == 1 { [1, 2] } else { made(3) })[..] { if x == 1 { continue; } print(x); }
    for x, i in (block { let y = 3; [y, y + 1] })[1..] { print(x, i); }
}
fn views() {
    var a = [1, 2, 3, 4];
    var xs: i64[>..] = [5, 6, 7];
    let k = xs[0] - 4;
    print(a[1..3], a[..], a[k..], a[..k], a[^1..], a[^2..^1], a[k..k], xs[k..], xs[..^k], a[^k..^0].len);
    print(total(a), total(xs), total(a[1..]), total([7, 8]), total(copy(xs)), total(rest(rest(a))), rest(xs)[0], total(longer(a, xs)));
    var s = a[..];
    s[0] = 10;
    s[1..][0] += 5;
    let old = s;
    s = xs[1..];
    s[0]++;
    fill(old[2..], 0);
    drop(s);
    print(a, xs, s, old.len, s.len, s == [7], old == a, a == old, a[..2] == xs[..2], s != rest(xs[1..]));
    xs.append(a[1..3]);
    xs.append(xs[..2]);
    xs = if k > 0 { a[2..] } else { a[..] };
    let ys: i64[>..] = rest(a);
    print(xs, ys);
    let chosen = if k > 1 { a[1..] } else { xs };
    chosen[0] = 70;
    print(chosen, xs);
    var both: i64[:][2] = [a[..1], xs[..]];
    both[0] = both[1][1..];
    print(both, both[0][0], both[1].len, both[0] == both[1]);
    var more: i64[:][>..] = [];
    let slot .= more.push(a[..]);
    slot = slot[3..];
    more.push(both[0]);
    for m, i in more { print(i, m, total(m)); }
    for &m in more { m = m[..1]; m[0] = 1; }
    print(more, a, xs);
    let p: i64[:]& = both[1];
    p = p[..2];
    p[1] = 6;
    print(p, p.len, both[1], p == both[1]);
    swap_at(a[..], 0, 3);
    print(a, position(a[..], 1), starts_with(a[..], a[..2]), find(a[..], a[1..2]), last(xs[..]));
}
fn name(n: i64) -> const u8[:] { match n { 0 => "none", 1 => "one", _ => "many\0\t\"" } }
fn texts() {
    let hello = "hello";
    let quoted: const u8[:][2] = ["a", "b\\"];
    var built: u8[>..] = "say ";
    built.append(hello);
    built.append(name(1));
    built.append(built[..3]);
    print(hello, hello.len, hello[1], hello[1..3], quoted, built, [name(0), name(1)], name(2).len, "");
    print(name(0) == "none", name(1) != name(1), name(0)[1..] == "one", name(0)[1..] == name(1), "" == name(0)[..0]);
    for c, i in name(2) { print(c, i); }
    print(if built.len > 3 { "long" } else { name(0) }, starts_with(built[..], "say"));
}

// ---- What is found first, and what is found again ----

fn length(xs: i64[:], n: i64) -> i64 { xs.len * 100 + n }
fn pair(a: i64&, n: i64) -> i64 { a * 100 + n }
fn order() {
    var x = 1; var y = 2;
    var a = [1, 2, 3]; var b = [4, 5, 6, 7];
    var g: i64[>..] = [1, 2]; var h: i64[>..] = [8];
    var r .= x; var s = a[..]; var p .= g;
    fn other() -> i64 { r .= y; 9 }
    fn moved() -> i64& { r .= y; y }
    fn slice() -> i64 { s = b[..]; 1 }
    fn array() -> i64 { p .= h; 5 }
    fn more() -> i64 { g.push(3); 1 }
    fn back() { r .= x; s = a[..]; p .= g; }
    r = other(); print(x, y); back();
    r += other(); print(x, y); back();
    s[0] = slice(); print(a, b); back();
    s[slice()] = 50; print(a, b); back();
    print(s[slice()]); back();
    s[0] += slice(); print(a, b); back();
    p.push(array()); print(g, h); back();
    p.append([array(), 2]); print(g, h); back();
    p[0] = array(); print(g, h); back();
    print(length(g, more()), length(g[..], more()), length(p, array())); back();
    print(pair(r, other()), r + other(), pair(x, block { x = 5; 1 })); back();
    print(r == other(), s == [slice(), 2, 3], s[..2] == a[..slice()]); back();
    print(r .== moved()); back();
    print(s[slice()..], s, g[more()..], g[..more()], g[1..more() + 2]); back();
    s = s[slice()..]; print(s, s.len + slice() * 10 + s.len); back();
    let q .= p[array() - 5]; q = 77; print(g, h);
}
fn shorter() {
    var g: i64[>..] = [1, 2, 3]; var h: i64[>..] = [8, 9];
    var p .= g;
    fn array() -> i64 { p .= h; 5 }
    p = [array(), 2]; print(g, h); p .= g;
    p.resize(6, array()); print(g, h); p .= g;
    p.pop_n(array() - 4); print(g, h); p .= g;
    p.resize(array() - 4); print(g, h);
}
fn one(xs: i64[2]&) -> i64[2]& { xs[0] = 5; xs }
fn some(xs: i64[2]&) -> i64[:] { xs[0] = 6; xs[..] }
fn operands() {
    var a = [1, 2];
    let r .= a;
    print(a == one(a), a, r == some(a), a);
    a = [1, 2];
    print(r + one(a), r + a, one(a) + (block { a[0] = 9; a }), r);
    var xs: i64[>..] = [1, 2];
    let s = xs[..];
    print(s == (block { xs[0] = 3; [3, 2] }), xs == (block { xs.push(4); xs[..2] }), xs);
}

// ---- Loops ----

fn loops() {
    var a = [1, 2, 3];
    var xs: i64[>..] = [4, 5];
    var ys: i64[>..] = [6, 7, 8, 9];
    let r .= a;
    for x in r { print(x); }
    for &x, i: u8 in r { x += i; }
    for &x in xs { x *= 2; if x < 10 { xs.push(x + 3); } }
    print(a, xs);
    // Where a variable is rebound, the loop goes on in the other array.
    var p .= xs;
    for x, i in p { print(x, i); p .= ys; }
    p .= xs;
    for x in &p { print(x); p .= ys; }
    var s = xs[..];
    for x in s { print(x); s = ys[1..]; }
    s = xs[..];
    for x in s[..] { print(x); s = ys[1..]; }
    for x in s[1..] { print(x); }
    for &x in pick2(ys, 1) { x = 0; }
    print(ys);
    // The way there can lead through elements that hold references.
    var lists: i64[>..]&[2] = [xs, ys];
    var k = 0;
    for x, i in lists[k] { print(x, i); if i == 0 { lists[0] .= ys; } k = 1; }
    var rows: i64[2][>..] = [[1, 2], [3, 4]];
    let t .= rows;
    for &x in t[1] { x += 1; }
    for x in t[t.len - 1] { t[1][1] = 40; print(x); if t.len < 4 { t.push([x, x]); } }
    var deep: i64&[2][>..] = [[xs[0], ys[0]]];
    for q in deep[0] { q += 100; }
    print(rows, xs, ys);
    var parts: i64[:][2] = [xs[..], ys[..2]];
    for part in parts { for x in part { if x == 0 { continue; } print(x); } }
    for x in parts[1] { parts[1] = parts[0]; print(x); }
    var none: i64[>..] = [];
    let nothing .= none;
    for x in nothing { print(x); }
    while (block { let c .= xs; c.len > 1 }) { xs.pop(); }
    print(xs);
}
fn pick2(xs: i64[>..]&, i: i64) -> i64[:] { xs.push(i); xs[i..] }

// ---- Captured variables ----

fn captures(n: i64, var own: i64[>..]) -> i64 {
    var total = 0;
    var late: i64;
    let fixed = [n, 2];
    let view = own[..1];
    fn set(k: i64) { late = k; }
    fn count(k: i64) -> i64 {
        total += k;
        own.push(total + n);
        fn deeper() -> i64 { total++; own.len + late }
        deeper() * fixed[1]
    }
    set(5);
    print(count(1), count(2), total, own, view);
    for i in 0..2 {
        let here = i * 10;
        fn add() { total += here; }
        add(); add();
    }
    fn grown() -> i64[>..] { return copy(own); }
    let more = grown();
    own = copy(more);
    fn find(k: i64) -> i64& { own[k] }
    add(find(0));
    recursive fn down(k: i64) -> i64 { if k == 0 { return total; } total += k; return down(k - 1); }
    print(down(3), own);
    total
}
recursive fn across(n: i64) -> i64 {
    if n == 0 { return 0; }
    if n % 2 == 1 {
        let x = n;
        recursive fn left() -> i64 { return across(x - 1) + x; }
        return left();
    } else {
        let y = n * 10;
        recursive fn right() -> i64 { return across(y / 10 - 1) + y; }
        return right();
    }
}

// ---- What a loop finds again, and what it does not ----

fn shorter(s: i64[:]&) { for x in s { print(x); s = s[..1]; } }
fn again() {
    var a = [1, 2, 3]; var b = [4, 5, 6];
    var s = a[..]; shorter(s);
    fn get() -> i64[:]& { print("get"); return s; }
    s = a[..]; for x in get() { print(x); s = s[..2]; }
    s = a[..]; for x in &s { print(x); s = s[..2]; }
    var rows = [a[..], b[..]];
    for &p in rows { for x in p { print(x); p = p[..2]; } }
    var c: i64[2][>..] = [[1, 2]]; var d: i64[2][>..] = [[3, 4]]; var r .= c;
    for x in &r[0] { print(x); r .= d; }
    for x in (&s)[0..] { print(x); s = s[..1]; }
    if a.len > 5 { for x in rows[never()] { print(x); } }
    print(rows[0]);
}
fn never() -> i64 { abort("never"); }

// ---- Several results, handed on as another type ----

fn pair(a: i64[2]&) -> i64[2]&, i64 { return a, 7; }
fn view(a: i64[2]&) -> i64[:], i64 { return pair(a); }
fn more(a: i64[2]&) -> i64[>..], i64 { return pair(a); }
fn grown(a: i64[>..]&) -> i64[>..]&, i64 { return a, a.len; }
fn views(a: i64[>..]&) -> i64[:], i64 { return grown(a); }
fn handed() {
    var a = [1, 2];
    let s, n = view(a); a[0] = 9; print(s, " ", n);
    let u, j = more(a); a[0] = 1; print(u, " ", j);
    var b: i64[>..] = [1, 2, 3];
    let t, k = views(b); b.push(4); b[0] = 5; print(t, " ", k);
    let r .= a;
    print(&r + a, a + &r, &r == a, &r * 2, r + r);
    b.append(&b); print(b);
}

// ---- The order of things, and what is found once ----

fn said(n: i64) -> i64 { print("said ", n); return n; }
fn show(s: i64[:]) { print(s); }
fn both(s: i64[:]&) -> i64[:]&, i64 { return s, 1; }
fn owned(s: i64[:]&) -> i64[>..], i64 { return both(s); }
fn once() {
    let a = [1, 2, 3];
    print(a[said(1)..said(2)], a[^said(2)..^said(1)]);
    let rows = [[1, 2], [3, 4]];
    let views: i64[2][:][1] = [rows[..]]; let all = views[..];
    fn get() -> i64[2][:][:] { print("get"); return all; }
    for x in get()[0][1] { print(x); }
    // The way to a row is found again, and leads to what the body changed.
    var c: i64[2][2][>..] = [[[1, 2], [3, 4]]]; var r .= c;
    for x in r[0][1] { print(x); r[0][1][1] = 9; }
    show([7; 3]); show([said(7); 2]);
    var s = a[..2]; let g, n = owned(s); s = a[2..]; print(g, " ", n, s);
    let b = [1, 2, 3]; print([a[..]] == [b[..]], [a[..]] == [a[..]], a[..] == b[..]);
    for x, i: u8 in a { let q = &i; let p = &i; print(q, x, q .== p); }
    for x in [1, 2] { let p = &x; let q = &x; print(p .== q, p + q); }
    fn same(n: i64) -> bool { let p = &n; let q = &n; return p .== q; }
    print(same(3));
}
// A variable that a function captures only for one that is called two calls on.
fn chain() {
    var x = 1; var y = 5;
    fn a() { x += 1; } fn b() { a(); y += x; } fn c() { b(); } fn d() { c(); }
    d(); d(); print(x, " ", y);
    // The same, where they call each other.
    var z = 0;
    recursive fn first(n: i64) { x += n; if n > 0 { second(n - 1); } }
    recursive fn second(n: i64) { y += n; if n > 0 { third(n - 1); } }
    recursive fn third(n: i64) { z += n; if n > 0 { first(n - 1); } }
    first(9); print(x, " ", y, " ", z);
}

// ---- Where parameters lead: to the same, to something else, or to either ----

fn push2(xs: i64[>..]&, ys: i64[>..]&) { xs.push(xs.len); ys.push(ys.len * 10); print(xs, " ", ys); }
fn join(xs: i64[:], ys: i64[:]) -> i64 { let both = [xs, ys]; return both[0][0] + both[1][0]; }
fn total(refs: i64&[2]) -> i64 { let mine = refs; let r .= mine[1]; return mine[0] + r; }
fn through(refs: i64[>..]&[2], xs: i64[>..]&) { let r .= refs[0]; let s .= refs[1]; r.push(1); s.push(2); xs.push(3); print(xs); }
recursive fn down(xs: i64[>..]&, ys: i64[>..]&, n: i64) { if n > 0 { down(xs, ys, n - 1); } xs.push(n); ys.push(xs.len); }
// What an array has in it when it comes, and what is put there.
fn exchange(var p: i64&[>..], var q: i64&[>..]) { let t .= p[0]; p.push(q[0]); q.push(t); print(p, " ", q); }
fn bigger(xs: i64[:], ys: i64[:]) -> i64[:] { return if xs.len > ys.len { xs } else { ys }; }
fn leading() {
    var a: i64[>..] = [1, 2]; var b: i64[>..] = [3];
    for n in 0..2 {
        // Either of the two, one of which goes there as well.
        var r .= a; if n == 1 { r .= b; }
        push2(a, r); push2(r, b); push2(r, r); push2(a, b);
        print(join(a[..], a[1..]), join(a[1..], r[..]), join(b[..], b[..]));
        down(a, r, 3);
    }
    let e: i64&[2] = [a[0], b[0]]; let f: i64&[2] = [a[1], a[1]]; print(total(e), total(f));
    { var c: i64[>..] = [7]; let h: i64[>..]&[2] = [a, c]; through(h, b); let k: i64[>..]&[2] = [c, c]; through(k, a); print(c); }
    print(a, b);
    let g: i64&[>..] = [a[0]]; let k: i64&[>..] = [b[0], a[1]]; exchange(copy(g), copy(k)); exchange(copy(g), copy(g));
    // Nothing is known of what leads nowhere yet: n is not a place for a slice.
    var n = 1; var none: i64[:][>..] = []; for s in none { let t = s; print(t); n++; } print(n);
    // The same array as a parameter and as a captured variable.
    fn within(x: i64[:], y: i64&) -> i64 { let z .= y; return bigger(x, a[1..]).len + z + a[0]; }
    print(within(a[..], a[0]));
}

fn main() {
    once(); chain(); leading();
    again();
    handed();
    follow(); arrays(); held();
    views(); several(); temporaries(); texts();
    order(); shorter(); operands();
    loops();
    print(captures(3, [7]), captures(4, [1]), across(5));
}
