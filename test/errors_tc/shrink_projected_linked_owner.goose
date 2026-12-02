// error: cannot call clear_next: it may shrink second.text while s is still used
root struct Buffer { next: Buffer&?, text: u8[>..] }

fn clear(b: Buffer&, s: const u8[:]) -> i64 {
    b.text.clear();
    return s.len;
}

fn clear_next(b: Buffer&, s: const u8[:]) -> i64 {
    let next = b.next;
    if next { return clear(next, s); }
    return 0;
}

fn main() {
    var second = Buffer { null, [1] };
    var first = Buffer { second, [] };
    print(clear_next(first, second.text[..]));
}
