// Functions that need data stacks, below those that do not have any themselves.
fn sum(n: i64) -> i64 {
    var xs: i64[>..] = [];
    for i in n { xs.push(i * i); }
    var s = 0;
    for x in xs { s += x; }
    return s;
}

fn plain(n: i64) -> i64 { return sum(n) + sum(n + 1); }

fn holding(n: i64) -> i64 {
    var xs: i64[>..] = [n, n];
    var ys: i64[>..] = [1];
    xs.push(plain(n));
    ys.push(sum(3));
    xs.append(ys);
    return xs[2] * 10 + ys[1] + xs.len;
}

fn above(n: i64) -> i64 { return holding(n) + plain(n); }

recursive fn turns(n: i64) -> i64 {
    if n == 0 { return sum(4); }
    return turns(n - 1) + above(n);
}

fn captured(n: i64) -> i64 {
    var k = n;
    fn add(m: i64) { k += sum(m); }
    fn twice() { add(k & 3); add(2); }
    twice();
    let xs: i64[>..] = [k, k];
    twice();
    return xs[0] + k;
}

// A temporary has its stack only while it is needed: not in a call before it is made, nor
// where the condition is that it was made for.
fn total(xs: const i64[:]) -> i64 { var s = 0; for x in xs { s += x; } return s; }
fn once(n: i64) -> i64 { return n + total([n; 513]); }
fn later(n: i64) -> i64 { return once(n) + total([n; 513]); }
fn latest(n: i64) -> i64 { return later(n) + total([n; 513]) + total(copied(n)[..]); }
fn copied(n: i64) -> i64[2] { let xs: i64[>..] = [n, once(n)]; return [xs[1], xs[0]]; }
fn first(n: i64) -> i64 { if total([n; 600]) == 1200 && n > 0 { return later(n); } return 0; }
fn second(n: i64) -> i64 { if n < 0 || total([n; 600]) == 1200 { return first(n); } return 1; }
fn third(n: i64) -> i64 {
    var k = 0;
    while total([k; 600]) == 0 || (total([k; 700]) == 700 || (total([k; 800]) == 1600 && total([n; 900]) == 1800)) { k++; k += second(n) & 1; }
    return k;
}
// What a later condition needs is not there yet for the ones before it.
fn chain(n: i64) -> i64 { return if third(n) == 1 { 1 } else if total([n; 600]) == 1200 { 2 } else { 3 }; }
// While an array is built it is no different: what comes before it has the stack for itself.
fn waits(n: i64) -> i64 {
    var ys: i64[>..] = [third(n), total([n; 513])];
    ys.push(third(n) + total([n; 514]));
    ys.append([third(n), total([n; 515])]);
    let zs: i64[3] = [third(n), total([n; 700]), if n > 2 { return third(n) + total([n; 600]) + ys.len; } else { third(n) }];
    return total(ys[..]) + total(zs[..]);
}
// One that is outside of what is being built, and has nothing before that. A way out before it
// has nothing to give back.
fn outside(n: i64) -> i64 {
    var big: i64[600];
    let zs: i64[3] = [third(n), if n > 2 { return third(n) + 1; } else { n }, { big = [n; 600]; big[3] + total(big[..]) }];
    return total(zs[..]) + big[1] + third(n);
}
// One that is filled in a block lies below what has its place only in there.
fn inside(n: i64) -> i64 {
    var big: i64[600];
    fn fill() { big = [n; 600]; }
    { let xs: i64[>..] = [n]; fill(); xs.push(big[3]); }
    return big[1] + waits(n);
}
fn given(n: i64) -> i64[>..], i64 { return [third(n), total([n; 513]), third(n)], total([n; 514]); }
// A result that is not used needs its stack only when the arguments are there.
fn three(xs: i64[>..], ys: i64[>..]) -> i64[>..], i64, i64[>..] { return copy(ys), xs.len, copy(xs); }
fn unused(n: i64) -> i64 {
    let a, b, c = three([1], []);
    three([third(n), a.len], if n > 1 { copy(c) } else { copy(a) });
    let d, e, f = three([n, third(n)], [total([n; 513])]);
    return d[0] + e + f.len;
}
// Neither does one that is only read, and what a condition needs is not there in the loop.
fn read(n: i64) -> i64 { return total(single(third(n))); }
fn reads(n: i64) -> i64 { return total(single(read(n))) + total(single(read(n + 1))); }
fn single(n: i64) -> i64[>..] { return [n, 2]; }
fn condition(n: i64) -> i64 {
    var i = n;
    while single(third(i)).len + i < 9 {
        i += third(i) % 3 + 1;
        if i == 5 { continue; }
        print("at ", i);
        if i == 7 { break; }
    }
    while i < 12 && total(single(reads(i))) > 0 { i += third(2); }
    return i;
}
fn unasked(n: i64) -> i64 { three([waits(n), 1], [n]); return n; }
recursive fn down(n: i64, xs: i64[>..]&) -> i64 {
    if n == 0 { return 0; }
    xs.push(n);
    return down(n - 1, xs) + total(copy(xs)[..]);
}
// What is assigned takes the place of what has been built so far.
fn instead(c: i64) -> i64 {
    var xs: i64[>..] = [5];
    xs = block { [1, if c > 4 { break [7, abort("stop")]; } else { c }] };
    return xs[1];
}

fn main() {
    let xs: i64[>..] = [plain(2), holding(3), above(4)];
    print(xs);
    print(turns(5), " ", captured(6));
    for n in 4 { print(latest(n), " ", second(n), " ", third(n), " ", instead(n)); }
    let ys: i64[>..] = [];
    print(down(5, ys), " ", ys);
    for n in 4 {
        let zs, k = given(n);
        print(waits(n), " ", zs, " ", k, " ", chain(n), " ", unused(n), " ", outside(n), " ", reads(n), " ", condition(n), " ", unasked(n), " ", inside(n));
    }
}
