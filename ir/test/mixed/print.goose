// Text: of every type, and what else happens while a line of it is made.

fn numbers(n: i64) {
    let a: i8 = -128; let b: u8 = 255; let c: i16 = -32768; let d: u16 = 65535; let e: i32 = -2147483648; let f: u32 = 4294967295;
    let g: i64 = -9223372036854775807 - 1; let h: u64 = 18446744073709551615;
    print(a, " ", b, " ", c, " ", d, " ", e, " ", f, " ", g, " ", h, " ", n > 1, " ", !(n > 1), n, 'x');
    let us: u64[2] = [h, 9223372036854775808]; let is: i8[3] = [a, 0, 127]; let bs = [n > 1, true];
    print(us, is, bs, [us, us], [bs[1..], bs[2..]], [e; 2]);
}
fn texts(s: const u8[:], n: i64) {
    let t: u8[>..] = "a\n\"\\\t"; let z: u8[4] = [0, 65, 0, 200]; let e: u8[>..] = [];
    print(s, t, z, e, "", s[1..], t[..0]);
    print([s, s[..1]], [z, z], "é", n);
    let r .= t; let rs: u8[>..]&[2] = [t, e]; let zs: u8[4]&[1] = [z];
    print(r, rs, zs, [rs[1][..]]);
    print();
    print("");
    print("a\0b", n, "\0");
    print(e);
}
fn nested(n: i64) {
    let xs: i64[>..] = [n, n + 1, n * 1000]; let ys: i64[>..] = []; let rows: i64[2][>..] = [[1, n], [n, 2]];
    let x = n; let rs: i64&[2] = [x, xs[1]]; let ss: i64[:][>..] = [xs[1..], ys[..], rows[1][..]]; let hs: i64[>..]&[2] = [ys, xs]; let r .= hs; let q .= rs[1];
    print(xs, ys, rows, rs, ss, hs, r, q, xs[..1], rows[1..], [[xs[0]]]);
    print([ss[..], ss[2..]], [r[1][..]]);
}

// What a line shows is what was there when it was added to it, and it is written in one go.
fn noisy(n: i64) -> i64 { print("noisy ", n); return n + 1; }
fn grows(xs: i64[>..]&, n: i64) -> i64 { for i in n { xs.push(i); } return xs.len; }
fn upto(n: i64) -> i64[>..] { let v: i64[>..] = []; for i in n { v.push(i); print("+", v); } return copy(v); }
fn during(n: i64) {
    var xs: i64[>..] = [n];
    print(xs, " ", noisy(n), " ", grows(xs, 2), xs, " ", grows(xs, n), xs, " ", { xs.pop(); xs.len }, xs);
    print("first ", noisy(noisy(n)), upto(n), upto(n).len, copy(xs), " ", if n > 1 { let k: i64[>..] = [n, n]; k.len } else { noisy(9) });
    print(adds([n; 600]), " ", { print("inner ", adds([n; 601])); n }, " ", adds([n; 602]), upto(adds([1; 513]) - 512));
}
// A text leaves its stack to what comes after it. The array stays, and lies below that.
fn stays(n: i64) -> i64 {
    var xs: i64[600];
    fn fill(k: i64) -> i64 { xs = [k; 600]; return k; }
    print(n, " ", fill(n));
    print(if n == 1 { 1 } else if adds([n; 600]) == 1200 { noisy(2) } else { noisy(n) });
    return counted(xs) + upto(2).len;
}
fn counted(xs: const i64[:]) -> i64 { let v: i64[>..] = [1]; v.append(xs); return v.len; }
// What a line cannot finish is not there, but the lines within it are.
fn unfinished(n: i64) { print("lost ", noisy(n), { print("inner ", n); n }, " ", 10 / (n - 3), upto(n)); }
fn adds(xs: const i64[:]) -> i64 { var s = 0; for x in xs { s += x; } return s; }
fn within(n: i64) -> i64[>..], i64 {
    var xs: i64[>..] = [1, { print("while it is built ", n); n }, { print("and again"); 2 }];
    xs.push({ print(xs); 7 });
    xs.append([{ print(xs, xs.len); 8 }, 9]);
    return [n, { print("in a result ", xs); xs.len }], { print("after it"); 5 };
}
recursive fn turns(n: i64, xs: i64[>..]&) -> i64 {
    if n == 0 { print("bottom ", xs); return 0; }
    print("down ", n, xs);
    xs.push(n);
    let k = turns(n - 1, xs);
    print("up ", n, " ", k, xs[..n]);
    return k + n;
}
fn ways(n: i64) {
    for i in 3 {
        if i == n { print("skip ", i); continue; } else { print("round ", i, "/", n); }
        while true { print("once"); break; }
        block { if i + n > 3 { print("left"); break; } print("stayed"); }
    }
    if n > 2 { print("done"); return; }
    print("end");
}

fn main() {
    for n in 4 {
        numbers(n);
        texts("text\0", n);
        nested(n);
        during(n);
        let a, b = within(n);
        print(a, b);
        let xs: i64[>..] = [];
        print(turns(n, xs), " ", xs);
        ways(n);
        print(stays(n));
    }
    for n in 4 { unfinished(n); }
}
