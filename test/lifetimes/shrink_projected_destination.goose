// The wrapper holds references to two owners. The clear in replace shrinks
// the destination's text while the slice into the source's text is live.
root struct Source { text: u8[>..] }
root struct Destination { text: u8[>..] }
struct View { src: Source&, dst: Destination& }

fn replace(dst: Destination&, s: const u8[:]) {
    dst.text.clear();
    dst.text.append(s);
}

fn transfer(v: View&) {
    replace(v.dst, v.src.text[0..1]);
    v.src.text.clear();
}

var source = Source { text: [] };
var dest = Destination { text: [] };

fn main() {
    source.text.append("ab");
    dest.text.append("old");
    var v = View { src: source, dst: dest };
    transfer(v);
    print(dest.text);
}
