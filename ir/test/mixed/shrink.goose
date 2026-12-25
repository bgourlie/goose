// Here all are T[>..<], so the C types have that name.
fn total(all: i64[>..<]&[2]) -> i64 { return all[0].len * 10 + all[1].len; }
fn turned(all: i64[>..<]&[2]) -> i64[>..<]&[2] { return [all[1], all[0]]; }
fn main() {
    var c: i64[>..<] = [9]; var d: i64[>..<] = [9, 9, 9];
    let all: i64[>..<]&[2] = [c, d];
    print(total(all), " ", total(turned(all)));
}
