import os;

// More text than fits on a few pages, and the pages above the tops given back in the middle of it.
fn trims(n: i64) -> i64 { return if trim_memory() { n } else { n }; }
fn long(n: i64) -> i64 {
    let xs: i64[>..] = [];
    for i in n { xs.push(i * 1000003); }
    let ts: u8[>..] = [];
    for i in n { ts.push('a' + (i % 26) as u8); }
    print(ts, [ts[..]], xs, trims(n), xs[n - 2..], ts, trims(1), xs);
    return xs.len;
}

fn main() { print(long(3000)); }
