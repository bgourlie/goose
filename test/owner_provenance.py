"""Cross-call owner provenance. Each row pairs a read or shrink with the
buffers it must protect. Negative cases only typecheck and use the slice length.
"""
import subprocess
import tempfile
from pathlib import Path


BUFFER = "root struct Buffer { left: Buffer&?, right: Buffer&?, text: u8[>..] }"
LOCALS = """
    var a = Buffer { null, null, [1] };
    var b = Buffer { null, null, [2] };
    var c = Buffer { null, null, [3] };
    var v = Buffer { a, b, [] };
    let choose = c.text.len > 0;
"""
SELECT = "if choose { v.left } else { v.right }"
TEXT = """
fn text(v: Buffer&, choose: bool) -> const u8[:] {
    let p = SELECTION;
    if p { return p.text[..]; }
    return "";
}
"""


def cases():
    # Each result stays live across one clear. Try each candidate separately
    # so the first rejection cannot mask a missing check on the other branch.
    def returns(name, helpers, read, protected, targets="abcv"):
        for target in targets:
            use = f"{read}\n    {target}.text.clear();\n    print(s.len);"
            error = f"cannot clear {target}.text" if target in protected else None
            yield name + "-" + target, helpers, use, error

    choose_text = TEXT.replace("SELECTION", SELECT)
    inline = f"let p = {SELECT}; if !p {{ return; }} let s = p.text[..];"
    yield from returns("inline", "", inline, "ab")
    yield from returns("branch", choose_text, "let s = text(v, choose);", "ab")
    forward = "fn forward(v: Buffer&, pick: bool) -> const u8[:] { return text(v, pick); }"
    yield from returns("forward", choose_text + forward, "let s = forward(v, choose);", "ab")
    # One branch uses the owner itself, another follows a link from it.
    direct_or_link = TEXT.replace("let p = SELECTION;", "if choose { return v.text[..]; } let p = v.left;")
    yield from returns("owner-or-link", direct_or_link, "let s = text(v, choose);", "av")
    separate = """
fn text(v: Buffer&, choose: bool) -> const u8[:] {
    if choose { let p = v.left; if p { return p.text[..]; } }
    else { let p = v.right; if p { return p.text[..]; } }
    return "";
}
"""
    yield from returns("separate-returns", separate, "let s = text(v, choose);", "ab")

    one_link = TEXT.replace("SELECTION", "v.left")
    for name, params, args in [("owner-first", "v: Buffer&, field: u8[>..]&", "v, v.text"),
                               ("field-first", "field: u8[>..]&, v: Buffer&", "v.text, v")]:
        helper = one_link.replace("v: Buffer&, choose: bool", params)
        yield from returns(name, helper, f"let s = text({args});", "a")

    # A later caller store cannot retarget an existing slice. A subsequent
    # read includes both recorded stores to the slot (§9.5).
    read = "let s = text(v, choose);"
    rebind = "v.left .= b;"
    yield from returns("read-then-rebind", one_link, read + "\n    " + rebind, "a")
    yield from returns("rebind-then-read", one_link, rebind + "\n    " + read, "ab")
    # Across a completed call the store record includes the callee's stores,
    # regardless of whether its return used the original or replacement.
    for name, body in [("saved", "let s = text(v, true); v.left .= target; return s;"),
                       ("replaced", "v.left .= target; return text(v, true);")]:
        helper = f"fn replace(v: Buffer&, target: Buffer&) -> const u8[:] {{ {body} }}"
        yield from returns(name, one_link + helper, "let s = replace(v, b);", "ab")

    clear = "fn clear(p: Buffer&, s: const u8[:]) -> i64 { p.text.clear(); return s.len; }"
    for name, selection, protected in [("one", "v.left", "a"), ("either", SELECT, "ab")]:
        for where, action in [("direct", "p.text.clear(); return s.len;"),
                              ("forward", "return clear(p, s);")]:
            helper = f"""
fn shrink(v: Buffer&, choose: bool, s: const u8[:]) -> i64 {{
    let p = {selection};
    if p {{ {action} }}
    return 0;
}}
"""
            for target in "abc":
                use = f"print(shrink(v, choose, {target}.text[..]));"
                error = "cannot call shrink" if target in protected else None
                yield f"shrink-{name}-{where}-{target}", clear + helper, use, error

        # A slice may also be live solely in the caller, outside the callee.
        helper = f"fn clear_selected(v: Buffer&, choose: bool) {{ let p = {selection}; if p {{ p.text.clear(); }} }}"
        for target in "abc":
            use = f"let s = {target}.text[..]; clear_selected(v, choose); print(s.len);"
            error = "cannot call clear_selected" if target in protected else None
            yield f"caller-live-{name}-{target}", helper, use, error

    # The same call can contain both paths. Supplying the same owner to both
    # links must still reject the shrink at this call.
    both = """
fn work(v: Buffer&) -> i64 {
    let p = v.left;
    let q = v.right;
    if p { if q { let s = q.text[..]; p.text.clear(); return s.len; } }
    return 0;
}
"""
    yield "two-paths-disjoint", both, "print(work(v));", None
    yield "two-paths-alias", both, "v.right .= a; print(work(v));", "cannot call work"
    # Distinct outer owners may also share the linked array.
    separate_params = both.replace("work(v: Buffer&)", "work(v: Buffer&, w: Buffer&)")
    separate_params = separate_params.replace("let q = v.right;", "let q = w.left;")
    for target in "ab":
        use = f"var w = Buffer {{ {target}, null, [] }}; print(work(v, w));"
        error = "cannot call work" if target == "a" else None
        yield "two-owners-" + target, separate_params, use, error

    siblings = """
root struct Pair { x: u8[>..], y: u8[>..] }
root struct Box { link: Pair& }
fn clear(p: Pair&) -> i64 { p.x.clear(); return 0; }
fn sum(s: const u8[:], n: i64) -> i64 { return s.len + n; }
"""
    use = "var pair = Pair { [1], [2] }; var box = Box { pair }; print(work(box));"
    for field in "xy":
        for name, body, error in [
            ("named", f"let s = p.{field}[..]; p.x.clear(); return s.len;", "cannot clear"),
            ("operand", f"return sum(p.{field}[..], clear(p));", "cannot call clear"),
        ]:
            helper = f"fn work(box: Box&) -> i64 {{ let p = box.link; {body} }}"
            yield f"siblings-{name}-{field}", siblings + helper, use, error if field == "x" else None

    replace = """
fn replace(v: Buffer&, target: Buffer&) {
    v.left .= target;
    let p = v.left;
    if p { p.text.clear(); }
}
"""
    for target in "abc":
        use = f"let s = {target}.text[..]; replace(v, b); print(s.len);"
        yield "shrink-after-store-" + target, replace, use, "cannot call replace" if target in "ab" else None

    # A two-hop path may only have a lifetime bound. Joining it with a
    # known one-hop link must protect the owner reached by either branch.
    chain = """
fn text(v: Buffer&, choose: bool) -> const u8[:] {
    if choose { let p = v.left; if p { return p.text[..]; } }
    else { let q = v.right; if q { let p = q.left; if p { return p.text[..]; } } }
    return "";
}
"""
    yield from returns("bounded-chain", chain, "b.left .= c; let s = text(v, choose);", "ac", "ac")

    recursive = one_link + """
recursive fn visit(v: Buffer&, depth: i64) -> const u8[:] {
    if depth > 0 { return visit(v, depth - 1); }
    return text(v, true);
}
"""
    yield from returns("recursive", recursive, "let s = visit(v, 2);", "a", "a")
    use = "var n: i64[>..] = [10]; let s = visit(v, 2); n.clear(); print(s.len);"
    yield "recursive-disjoint-type", recursive, use, None

    global_owner = """
var g = Buffer { null, null, [1] };
fn clear_next(v: Buffer&) { let p = v.left; if p { p.text.clear(); } }
"""
    use = "let s = g.text[..]; clear_next(v); print(s.len);"
    yield "global-disjoint", global_owner, use, None
    yield "global-alias", global_owner, "v.left .= g; " + use, "cannot call clear_next"

    # With only a null store there is no owner behind the field. Once the
    # slot is filled, the selected array must be protected normally.
    yield from returns("null-link", one_link, "let s = text(a, choose);", "", "c")
    omitted = "var empty = Buffer { text: [] };"
    yield from returns("omitted-link", one_link, omitted + " let s = text(empty, choose);", "", "c")
    use = "if choose { a.left .= b; } let s = text(a, choose);"
    yield from returns("filled-link", one_link, use, "b", "bc")
    fill = "fn fill(v: Buffer&, target: Buffer&) { v.left .= target; }"
    yield from returns("callee-filled-link", one_link + fill,
                       "fill(a, b); let s = text(a, choose);", "b", "bc")

    # The store at the end of one iteration supplies the next iteration's read.
    for target in "bc":
        use = f"""
    var i: i64 = 0;
    while i < 2 {{
        let s = text(a, choose);
        {target}.text.clear();
        print(s.len);
        a.left .= b;
        i += 1;
    }}
"""
        error = "cannot clear b.text" if target == "b" else None
        yield "loop-filled-link-" + target, one_link, use, error


def programs():
    for name, helpers, use, error in cases():
        source = f"{BUFFER}\n{helpers}\nfn main() {{{LOCALS}\n    {use}\n}}\n"
        yield "grow-" + name, source, error
        yield "grow-shrink-" + name, source.replace("[>..]", "[>..<]"), error


def check_owner_provenance(exe, base):
    failures = []
    count = 0
    with tempfile.TemporaryDirectory(prefix="owners-", dir=base) as tmp:
        for name, source, error in programs():
            file = Path(tmp) / (name + ".goose")
            file.write_text(source, encoding="utf-8")
            result = subprocess.run([exe, "check", file], capture_output=True, text=True,
                                    errors="replace", timeout=20)
            output = result.stdout + result.stderr
            ok = result.returncode == 0 if error is None else (
                result.returncode == 1 and error in output)
            if not ok:
                failures.append(f"{name}: expected {error or 'success'}\n{output}")
            count += 1
    if failures:
        raise RuntimeError(f"{len(failures)} of {count} cases failed\n" + "\n".join(failures))
    return count
