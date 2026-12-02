// error: cannot call forward: it shrinks buf.text while s is still used
root struct Buffer { text: u8[>..] }
struct View { buffer: Buffer& }

fn replace(b: Buffer&, s: const u8[:]) {
    b.text.clear();
    b.text.append(s);
}

fn forward(v: View&, s: const u8[:]) {
    replace(v.buffer, s);
}

var buf = Buffer { text: [] };

fn main() {
    buf.text.append("ab");
    var v = View { buffer: buf };
    forward(v, buf.text[0..1]);
}
