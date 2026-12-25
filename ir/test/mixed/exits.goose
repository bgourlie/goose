// What an exit has to do before it goes: run defers, give up what is being built, and give
// arrays back. Also when a call is left by a `return … from`, of which only the values come
// from the IR yet.
fn list(n: i64) -> i64[>..] { let xs: i64[>..] = []; for i in n { xs.push(i); } return xs; }
fn show(what: u8[:], xs: i64[:]) { print(what, " ", xs, " ", xs.len); }

// Defers: in a loop, in each other, after the value of the return is known, and with arrays.
fn rounds(n: i64) -> i64 {
    var s = 0;
    for i in n {
        defer s += 100;
        if i == 1 { continue; }
        defer { s *= 2; defer s += 1; s += 10; }
        if i == 3 { break; }
        s += i;
    }
    return s;
}
fn value(n: i64) -> i64 {
    var k = n;
    defer { k += 1; print("then ", k); }
    if n > 2 { defer print("first"); return k * 2; }
    return k;
}
fn arrays(xs: i64[>..]&, n: i64) -> i64 {
    defer { let ys: i64[>..] = list(n); ys.push(xs.len); xs.append(ys); }
    let zs: i64[>..] = list(2);
    if n > 1 { return zs.len + xs.len; }
    zs.push(n);
    return zs[2];
}
fn twice(n: i64) {
    let a: i64[>..] = list(n);
    for i in 2 { defer show("end", a); a.push(i); if n > 2 { return; } }
    show("all", a);
}

// Out of each thing that is built: a variable, an assignment, what is appended, a result, a
// line of text, and an array of a fixed size.
fn begins(n: i64) -> i64 {
    var s = 0;
    for i in n { let a: i64[>..] = [i, 7, if i == 1 { continue; } else { i * 2 }]; a.push(9); s += a.len + a[2]; }
    return s;
}
fn assigns(xs: i64[>..]&, n: i64) -> i64 {
    defer xs.push(4);
    xs = [1, 2, if n == 1 { return 10; } else { n }, 3];
    return xs.len;
}
fn appends(xs: i64[>..]&, n: i64) -> i64 {
    defer xs.push(4);
    xs.append([1, 2, if n == 1 { return 10; } else { n }, 3]);
    return xs.len;
}
fn before(xs: i64[>..]&, n: i64) -> i64 {
    defer xs.push(4);
    xs.append([if n == 1 { return 10; } else { n }, 3]);
    return xs.len;
}
fn maybe(xs: i64[>..]&, n: i64) -> i64 {
    for i in 3 {
        if n > 1 { xs.append(list(if i == 1 { break; } else { 2 })); } else { xs.append(list(if i == n { continue; } else { i })); }
        xs.append(list(if i > n { return 3; } else { 2 }));
        xs.push(7);
    }
    return xs.len;
}
fn results(n: i64) -> i64[>..] {
    return [n, 1, if n > 2 { return [if n > 3 { return list(n); } else { 7 }, n]; } else { n }];
}
fn line(n: i64) -> i64 {
    for i in n { print("line ", i, " ", if i == 1 { continue; } else { i }, " ", list(i)); }
    print("last ", if n > 2 { return 5; } else { n });
    return 6;
}
// The defers print as well, with an array of their own.
fn lines(xs: i64[>..]&, n: i64) -> i64 {
    defer { print("then ", copy(xs), " ", list(n), " ", xs.len); }
    print("first ", copy(xs), " ", if n > 0 { return 1; } else { 2 });
    return 3;
}
fn fixed(n: i64) -> i64 {
    var s = 0;
    for i in n { let a = [i, if i == 1 { continue; } else { 2 }, i]; s += a[0] + a[1] + a[2]; }
    return s;
}
fn large(n: i64) -> i64 {
    var s = 0;
    for i in n { var a = [i; 600]; a[n] = 5; defer s += a[n]; if i == 1 { continue; } s += a[599]; }
    return s;
}
// Two arrays, a line and a call, one in the other.
fn deep(xs: i64[>..]&, n: i64) -> i64 {
    defer show("deep", xs);
    xs.append([8, block { let ys: i64[>..] = [n, { print("in ", { if n > 1 { return ys2(n); } n }); 6 }]; ys.len }]);
    return 0;
}
fn ys2(n: i64) -> i64 { let ys: i64[>..] = list(n); return ys.len + 100; }

// A value that a break gives takes the place of what was begun.
fn instead(n: i64) -> i64[>..] {
    let a: i64[>..] = block { if n > 1 { break [n, n]; } [0, 1] };
    a.push(3);
    return a;
}

// What leaves a call goes through all of these, too. `n` says how far it gets.
fn stop(n: i64) -> i64 { if n > 1 { return n * 10, n > 2, 7 from leaves; } return n; }
fn made(n: i64) -> i64[>..] { let k = stop(n - 1); return list(k); }
fn building(xs: i64[>..]&, n: i64) -> i64 {
    defer { xs.push(4); show("building", xs); }
    if n > 2 { xs.append(made(n)); }
    xs.append([1, stop(n), 2]);
    let own: i64[>..] = list(3);
    own.append([stop(n + 1), 5]);
    xs = [6, own.len, stop(n + 2)];
    return xs.len;
}
fn between(n: i64) -> i64 {
    let xs: i64[>..] = list(2);
    defer show("between", xs);
    print("a line ", building(xs, n), " ", stop(n));
    let a = [n, building(xs, n)];
    return a[1];
}
fn giving(n: i64) -> i64[>..], i64 { let k: i64[>..] = list(n); return k, stop(k.len); }
fn given(n: i64) -> i64[>..] { return [1, stop(n), 2]; }
fn leaves(n: i64) -> i64, bool, u8 {
    defer print("left ", n);
    if n > 5 { let a, b = giving(n - 5); return a.len + b + given(n - 5).len, false, 1; }
    return between(n), false, 2;
}

// A slice of what is always there, and an array of a fixed size.
fn seek(xs: i64[:], n: i64) { for x, i in xs { if x == n { return "found"[i..], [i, x] from found; } } }
fn found(xs: i64[:], n: i64) -> u8[:], i64[2] { let ys: i64[>..] = list(n); defer show("ys", ys); seek(xs, n); return "not", [0, n]; }

// What is appended has no place before there is something of it: behind the array, there can
// be what another function has built for one that it returns from.
fn gives(xs: i64[>..]&, n: i64) -> i64 { xs.append([1, if n > 0 { return xs.len; } else { 2 }]); return 0; }
fn gets(n: i64) -> i64[>..], i64 {
    fn leave(xs: i64[>..]&) { return [9, n], gives(xs, n) from gets; }
    let out: i64[>..] = [1, 2];
    if n > 0 { leave(out); }
    let other: i64[>..] = [n];
    return out, gives(other, 1);
}

// Left by a call that is not alone in its defers, and out of a loop with one.
fn off(n: i64, xs: i64[>..]&) { if xs.len > n { return xs.len from counts; } }
fn counts(n: i64) -> i64 {
    let xs: i64[>..] = [];
    for i in 10 {
        defer print("round ", i);
        let own: i64[>..] = list(i);
        defer { show("own", own); own.clear(); }
        xs.append(own);
        { defer print("inner ", xs.len); off(n, xs); }
    }
    return 0;
}

// In a recursion, where nothing is on a stack of its own.
recursive fn climbs(xs: i64[>..]&, n: i64) -> i64 {
    defer xs.push(n);
    if n == 0 { return 1; }
    if n == 7 { return 70 from start; }
    return climbs(xs, n - 1) + 1;
}
fn start(xs: i64[>..]&, n: i64) -> i64 { return climbs(xs, n) * 2; }

// What takes the place of the array that is being built: a variable, one that is assigned to, and a result. After
// an inner return has been written, another way goes on with the outer one.
fn starts(n: i64) -> i64[>..] {
    let a: i64[>..] = block { [1, n, if n > 1 { break [n, 7]; } else { 2 }, 3] };
    a.push(4);
    return a;
}
fn anew(xs: i64[>..]&, n: i64) { xs = block { [1, n, if n > 1 { break [n, 7]; } else { 2 }, 3] }; xs.push(4); }
fn others(n: i64) -> i64[>..] { return block { [1, n, if n > 3 { return [n]; } else { 2 }, if n > 1 { break [n, 7]; } else { 3 }] }; }
// Lines that are given up take no room: those of all rounds would not fit on a stack of 64 KB.
fn long(n: i64) -> i64 {
    var text: u8[>..] = [];
    text.resize(n, 65);
    var k = 0;
    for i in 600 { print(text, if i >= 0 { k += 1; continue; } else { 2 }); }
    return k;
}

fn main() {
    print(rounds(2), " ", rounds(3), " ", rounds(6));
    print(value(1), " ", value(3));
    var xs: i64[>..] = [5];
    for i in 3 { print(arrays(xs, i)); }
    show("xs", xs);
    for i in 4 { twice(i); }
    for i in 4 { print(begins(i)); }
    for i in 3 { xs = [5]; print(assigns(xs, i)); show("xs", xs); print(appends(xs, i)); show("xs", xs); print(before(xs, i)); show("xs", xs); }
    for i in 3 { xs = [5]; print(maybe(xs, i)); show("xs", xs); }
    for i in 5 { show("results", results(i)); print(line(i), " ", fixed(i), " ", large(i)); }
    for i in 3 { xs = [5]; print(deep(xs, i)); print(lines(xs, i)); }
    for i in 3 { show("instead", instead(i)); }
    for i in 9 { let a, b, c = leaves(i); print(a, " ", b, " ", c); }
    let ys = [3, 1, 2];
    for i in 5 { let s, a = found(ys, i); print(s, " ", a); }
    for i in 3 { let a, k = gets(i); show("gets", a); print(k); }
    for i in 5 { print(counts(i * 3)); }
    for i in 9 { xs.clear(); print(start(xs, i)); show("xs", xs); }
    for i in 6 { show("starts", starts(i)); anew(xs, i); show("xs", xs); show("others", others(i)); }
    print(long(1000));
}
