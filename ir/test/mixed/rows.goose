// One of several arrays is the result, and is built there. The others are given back.
fn list(n: i64) -> i64[>..] { var out: i64[>..] = []; for i in n { out.push(i * n); } return out; }
fn rows(n: i64) -> i64[>..] {
    for i in n {
        var row: i64[>..] = [i];
        for k in i { row.push(k); }
        if i * i > n { return row; }
        { var deep: i64[>..] = [i, i]; deep.push(row.len); if deep[2] > 3 { return deep; } }
    }
    let rest: i64[>..] = list(2);
    return rest;
}
fn main() { for n in 15 { print(rows(n)); } }
