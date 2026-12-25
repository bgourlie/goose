// Arrays that grow or shrink, of a function's own: each has its place on a data stack, from
// its declaration to the end of its block, whichever way that is left.
fn filled(n: i64) -> i64 {
    var xs: i64[>..] = [n, n + 1];
    for i in n { xs.push(i * 10 + xs.len); }
    let last .= xs.push(5);
    last += xs[0];
    xs.append(xs);
    xs.append([xs.len, last]);
    if xs.len > 9 { xs.pop_n(2); }
    let top = xs.pop();
    xs.resize(xs.len - 1);
    xs.resize(xs.len + 2, top);
    var s = 0;
    for x, i in xs { s = s * 3 + x * (i + 1); s %= 1000003; }
    xs.clear();
    xs.push(s);
    return xs[0] * 100 + xs.len;
}
// One after the other, one within the other, and out of several at once.
fn left(n: i64) -> i64 {
    var out: i64[>..] = [];
    for i in 6 {
        var row: i64[>..] = [i];
        if i == n { out.append(row); continue; }
        while true {
            let deep: i64[>..] = [row.len, i, n];
            row.append(deep);
            if row.len > 8 { break; }
            if row.len == n { let last: i64[>..] = [7]; return out.len * 1000 + row.len + deep.len + last[0]; }
        }
        out.push(row[row.len - 1] + row.len);
        { let more: i64[>..] = [1, 2]; out.append(more); }
        let after: i64[>..] = [out.len];
        out.append(after);
    }
    let k = block { let a: i64[>..] = [n, n]; if n > 7 { break a[1]; } let b: i64[>..] = [3]; break a.len + b[0]; };
    let v = if n > 8 { let a: i64[>..] = [n]; a[0] * 2 } else { let a: i64[>..] = [n, 1]; a[1] };
    var s = k * 100 + v;
    for x in out { s = s * 7 + x; s %= 1000003; }
    return s;
}
// Built with values that build something themselves, or leave.
fn built(n: i64) -> i64 {
    let xs: i64[>..] = [n, { let t: i64[>..] = [n, n * 2]; t[1] + t.len }, if n > 2 { let t: i64[>..] = [8]; t[0] } else { 4 }];
    var ys: i64[>..] = copy(xs);
    ys = [first(xs), filled(n & 3), if n == 5 { first(xs[1..]) } else { n }];
    ys.append([if n > 6 { let t: i64[>..] = [n]; t.len } else { 0 }; 3]);
    var s = ys.len + ys[0] + ys[1];
    ys = copy(xs);
    ys.append(ys[1..]);
    for y in ys { s = s * 10 + y; }
    return s;
}
fn first(xs: i64[:]) -> i64 { let c: i64[>..] = [9; 2]; c.append(xs); return c[2] + c.len; }
// Of other types, with a stack for each: one of them has an odd number of bytes in use.
fn sizes(n: i64) -> i64, bool {
    var bytes: u8[>..] = [1, 2, 3];
    var bits: bool[>..] = [true];
    var rows: i64[2][>..] = [[n, 1]];
    var small: i16[>..<] = [-1];
    for i in n {
        bytes.push((i & 255) as u8);
        bits.push(i % 3 == 0);
        rows.push([i, rows[i][0] + bytes.len]);
        small.append([(i as i16), -2, 9]);
        small.pop();
        small[i] += 5;
    }
    rows[1][0] = 50;
    let r .= rows[rows.len - 1];
    r[1] += 1000;
    rows.push(rows[1]);
    var s = 0;
    for x in rows { s += x[0] * 3 + x[1]; }
    for x in bytes { s += x; }
    for x in small { s = s * 2 + x; s %= 1000003; }
    let words: const u8[:][>..] = ["ab", "", "cde"];
    for w in words { s = s * 5 + w.len; }
    let refs: i64&[>..] = [s, rows[0][0]];
    refs[0] += refs[1];
    return s, bits[bits.len - 1];
}
// Longer and shorter by others, in between, too: by a function in it, by one that it is
// handed to, and by one that has a copy.
fn more(xs: i64[>..]&, n: i64) -> i64& { let own: i64[>..] = [n, n]; xs.append(own); return xs.push(xs.len); }
fn add_to(r: i64&, x: i64) { r += x; }
fn fewer(xs: i64[>..<]&) -> i64 { let x = xs.pop(); xs.pop_n(xs.len / 2); return x; }
fn spent(xs: i64[>..], n: i64) -> i64 { xs.push(n); more(xs, 1); return xs.len * 100 + xs[xs.len - 1]; }
fn shared(n: i64) -> i64 {
    var a: i64[>..] = [n];
    var b: i64[>..<] = [1, 2, 3, 4, 5];
    var c: i64[>..] = [0];
    fn add(x: i64) -> i64 { let own: i64[>..] = [x, x]; a.append(own); c.push(a.len); return own.len; }
    fn both() { a.push(add(4)); b.push(add(5)); b.append(a[1..3]); }
    add_to(more(a, 3), 40);
    both();
    let x = fewer(b);
    add_to(more(c, filled(a.len)), x);
    let r: i64[>..]& = if n > 1 { a } else { c };
    r.push(add(6));
    both();
    var s = 0;
    for x in a { s = s * 3 + x; s %= 1000003; }
    for x in b { s = s * 3 + x; s %= 1000003; }
    for x in c { s = s * 3 + x; s %= 1000003; }
    return s;
}
// Of bool and i32, with each element looked at.
fn narrow(n: i64) -> i64 {
    var bits: bool[>..] = [true, false];
    var halves: i32[>..] = [-7];
    for i in n { bits.push(i % 3 < 2); halves.push((i as i32) * 70000); }
    bits.append(bits[..2]);
    halves.append(halves[..2]);
    bits.pop();
    halves.pop();
    var s = 0;
    for b in bits { s *= 2; if b { s++; } }
    for h in halves { s = s * 3 + h; s %= 1000003; }
    return s;
}
// More rounds than there is room for, if one does not give back its place.
fn rounds(n: i64) -> i64 {
    var s = 0;
    for i in n { let a: i64[>..] = [i, s]; s = (a[0] + a[1]) % 1000003; }
    return s;
}
// What is appended here would be built elsewhere first, and then copied. So the function
// stays with the old generator, which does without.
fn copied(n: i64) -> i64 {
    var xs: i64[>..] = [1];
    xs.append(if n > 2 { let t: i64[>..] = [n]; copy(t) } else { copy(xs) });
    return xs[1] * 10 + xs.len;
}
fn main() {
    let xs: i64[>..] = [1, 2];
    for n in 12 { print(filled(n), " ", left(n), " ", built(n), " ", shared(n)); }
    let s, b = sizes(5);
    print(s, " ", b, " ", xs, " ", spent(copy(xs), 3), " ", xs, " ", first(xs), " ", copied(1), " ", copied(3), " ", narrow(5), " ", rounds(5000));
}
