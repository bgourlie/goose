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

fn main() {
    let xs: i64[>..] = [plain(2), holding(3), above(4)];
    print(xs);
    print(turns(5), " ", captured(6));
}
