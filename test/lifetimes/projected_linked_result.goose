// A call returns a slice from the next buffer. A second link to a buffer
// of the same type does not make its text part of the returned slice.
root struct Buffer { next: Buffer&?, spare: Buffer&?, text: u8[>..] }

fn linked(b: Buffer&) -> Buffer&? { return b.next; }

fn next_text(b: Buffer&) -> const u8[:] {
    let next = linked(b);
    if next { return next.text[..]; }
    return "";
}

fn forward(b: Buffer&) -> const u8[:] { return next_text(b); }

fn main() {
    var unrelated = Buffer { null, null, [0] };
    var second = Buffer { null, null, [] };
    var first = Buffer { second, unrelated, [] };
    second.text.append("second");
    let s = forward(first);
    unrelated.text.clear();
    print(s);

    unrelated.text.append("third");
    second.next .= unrelated;
    let t = forward(second);
    second.text.clear();
    print(t);
}
