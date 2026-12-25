// Ends with a text that is not a constant.
fn stop(why: const u8[:], n: i64) -> i64 { if n > 1 { abort(why[..n]); } return n; }
fn main() {
    var text: u8[>..] = "stopped";
    text.append(" here");
    print(stop(text[..], 1));
    print(stop(text[..], 7));
}
