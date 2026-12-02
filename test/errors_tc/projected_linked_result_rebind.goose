// error: cannot clear original.text while s is still used
root struct Buffer { next: Buffer&?, text: u8[>..] }

fn replace_next(b: Buffer&, replacement: Buffer&) -> const u8[:] {
    let old = b.next;
    b.next .= replacement;
    if old { return old.text[..]; }
    return "";
}

fn main() {
    var original = Buffer { null, [1] };
    var replacement = Buffer { null, [] };
    var first = Buffer { original, [] };
    let s = replace_next(first, replacement);
    original.text.clear();
    print(s.len);
}
