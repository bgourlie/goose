// What never returns has results of its own. They can be built where those of its caller go,
// if they are of the same type.
fn never(n: i64) -> u8[>..] { abort("never"); }
fn hands(n: i64) -> u8[>..] { if n < 9 { return "a few"; } return never(n); }
fn other(n: i64) -> i64[>..] { let xs: i64[>..] = [n, 2]; return if n < 9 { copy(xs) } else { never(n) }; }
fn main() {
    print(hands(1), " ", other(2));
    print(hands(9));
}
