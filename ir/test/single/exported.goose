// C can call the exported functions, with anything. So nothing is said of where the
// references in them, and in what they call, lead: `same` only gets text here.
export fn same(s: const u8[:]) -> const u8[:] {
    return s;
}

export "second_of" fn second(xs: i64[:], ys: i64[:]) -> i64 {
    let zs = longer(xs, ys);
    return zs[1];
}

fn longer(xs: i64[:], ys: i64[:]) -> i64[:] {
    return if xs.len > ys.len { xs } else { ys };
}

fn forward(s: const u8[:]) -> const u8[:] {
    return s;
}

export fn again(s: const u8[:]) -> const u8[:] {
    return forward(s);
}

// C cannot get to this one.
fn first(xs: i64[:]) -> i64& {
    return xs[0];
}

fn main() {
    print(same("text"), again("more"));
    let a = [1, 2];
    let b = [3, 4, 5];
    print(second(a, b), first(a));
}
