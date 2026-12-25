// Arrays of a fixed size as parameters and results: a board of eight queens and more.
recursive fn queens(board: i64[64], row: i64, n: i64) -> i64 {
    if row == n { return 1; }
    var found = 0;
    for c in n {
        var free = true;
        for i in row { let d = board[i] - c; if d == 0 || d == row - i || d == i - row { free = false; break; } }
        if free { var next = board; next[row] = c; found += queens(next, row + 1, n); }
    }
    return found;
}
fn turned(a: i64[64], n: i64) -> i64[64] { var b = a; b[n & 63] += a[(n + 1) & 63]; return b; }
fn main() { var a: i64[64] = [1; 64]; for i in 20000000 { a = turned(a, i); a[i & 63] &= 1023; } print(queens([0; 64], 0, 11), " ", a[5]); }
