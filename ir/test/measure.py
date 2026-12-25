"""Measures the C from the IR against that of the compiler's own generator:

    python ir/test/measure.py --goose build/ir/goose-with-ir [speed] [size] [depth] [--files FILE …]

Both come from the same compiler, with and without GOOSE_IR=all, and without its optimizer.

speed: how long the programs in speed/ run, or those given with --files, each at its best of
some runs. They have to print the same both ways. This needs a computer that has nothing else to do.
size: how much C the functions have that come from the IR in the programs of printed.txt, and how
much machine code clang and gcc make of the programs in speed/ and mixed/.
depth: how deep recursions get, with TinyCC and the usual 8 MB. Each is found to 3%.

It only says what it finds. mixed.py is what fails if something is wrong.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT, HERE = Path(__file__).resolve().parents[2], Path(__file__).resolve().parent
WAYS = "none", "all"

# What is called with which arguments. DEPTH is how deep.
DEPTHS = {
    "only numbers": ("recursive fn d(n: i64) -> i64 { return if n == 0 { 3 } else { d(n - 1) + 1 }; }", "d(DEPTH)"),
    "two numbers": ("recursive fn d(a: i64, b: i64) -> i64 { if b < 1 { return a; } let r = d(a + b, b - 1); return (r ^ a) % 1000 + b; }", "d(1, DEPTH)"),
    "a slice": ("recursive fn d(s: i64[:], n: i64) -> i64 { if n == 0 { return s[0]; } s[n % s.len] += n; return d(s, n - 1) + s.len; }", "{ var v = [1, 2, 3]; d(v[..], DEPTH) }"),
    "80 bytes, read": ("recursive fn d(a: i64[10], n: i64) -> i64 { if n == 0 { return a[3]; } return d(a, n - 1) + a[n % 10]; }", "d([1; 10], DEPTH)"),
    "320 bytes, handed on": ("recursive fn d(a: i64[40], n: i64) -> i64 { return if n == 0 { a[3] } else { d(a, n - 1) + 1 }; }", "d([1; 40], DEPTH)"),
    "800 bytes, read": ("recursive fn d(a: i64[100], n: i64) -> i64 { if n == 0 { return a[3]; } return d(a, n - 1) + a[n % 100]; }", "d([1; 100], DEPTH)"),
    "800 bytes, copied": ("recursive fn d(a: i64[100], n: i64) -> i64 { if n == 0 { return a[3]; } var b = a; b[n % 100] += 1; return d(b, n - 1) + b[1]; }", "d([1; 100], DEPTH)"),
    "800 bytes, var": ("recursive fn d(var a: i64[100], n: i64) -> i64 { if n == 0 { return a[3]; } a[n % 100] += 1; return d(a, n - 1) + a[1]; }", "d([1; 100], DEPTH)"),
    "800 bytes, a result": ("recursive fn d(n: i64) -> i64[100] { if n == 0 { return [1; 100]; } var b = d(n - 1); b[n % 100] += 1; return b; }", "d(DEPTH)[3]"),
    "800 bytes, both": ("recursive fn d(a: i64[100], n: i64) -> i64[100] { if n == 0 { return a; } var b = d(a, n - 1); b[n % 100] += a[1]; return b; }", "d([1; 100], DEPTH)[3]"),
    "an array that grows": ("recursive fn d(xs: i64[>..]&, n: i64) -> i64 { if n == 0 { return xs.len; } xs.push(n); return d(xs, n - 1) + xs[n % xs.len]; }", "{ var v: i64[>..] = []; d(v, DEPTH) }"),
}


def goose(args, way, *argv):
    got = subprocess.run([args.goose, *argv], capture_output=True, cwd=ROOT, env={**os.environ, "GOOSE_IR": way})
    return got.returncode, got.stdout, got.stderr


def build(args, way, file, to, *how):
    code, _, errors = goose(args, way, "build", "--stdlib", args.stdlib, *how, "-o", str(to), str(file))
    if code:
        sys.exit(f"{file}, GOOSE_IR={way}, {' '.join(how)}: {errors.decode()}")


def best(args, do):
    """The shortest time that it takes, and what it gives."""
    times = []
    while len(times) < args.runs and (len(times) < 2 or sum(times) < 10):
        start = time.perf_counter()
        code, output, errors = do()
        times.append(time.perf_counter() - start)
        if code:
            sys.exit(errors.decode())
    return min(times), output


def speed(args, small):
    print(f"{'seconds':14}" + "".join(f"{cc:>28}" for cc in ("clang -O2", "gcc -O2", "TinyCC")))
    print(f"{'':14}" + f"{'today':>10}{'IR':>9}{'':9}" * 3)
    for file in args.files or sorted((HERE / "speed").glob("*.goose")):
        line, printed = f"{file.stem:14}", set()
        for cc in "clang", "gcc", None:
            took = []
            for way in WAYS:
                if cc:
                    build(args, way, file, small / "it", "--cc", cc, "-O2")

                    def do():
                        got = subprocess.run([small / "it"], capture_output=True)
                        return got.returncode, got.stdout, got.stderr
                else:
                    def do():
                        return goose(args, way, "run", "--stdlib", args.stdlib, str(file))
                seconds, output = best(args, do)
                took.append(seconds)
                printed.add(output)
            line += f"{took[0]:10.3f}{took[1]:9.3f}{took[1] / took[0]:8.2f}x"
        print(line + ("" if len(printed) == 1 else "   and they print something else"), flush=True)


def size(args, small):
    empty = small / "empty.goose"
    empty.write_text("fn main() {}\n")

    def functions(job):
        """The C of each function, by its first line."""
        n, way, file = job
        to = small / f"{n}{way}.c"
        code, _, _ = goose(args, way, "--stdlib", args.stdlib, "-o", str(to), str(file))
        text = "" if code else to.read_text()
        to.unlink(missing_ok=True)
        return {f.split("\n", 1)[0]: f for f in re.findall(r"^\w[^\n;]*\{\n.*?^\}$", text, re.M | re.S)}

    def differ(job):
        """How many functions are not the same both ways, and how much C they have."""
        n, file = job
        today, ir = (functions((n, way, file)) for way in WAYS)
        names = [f for f in today if f in ir and today[f] != ir[f]]
        return len(names), sum(len(today[f]) for f in names), sum(len(ir[f]) for f in names)

    files = [ROOT / line.split(" ", 1)[0] for line in (HERE / "printed.txt").read_text().splitlines()]
    with ThreadPoolExecutor(args.jobs) as pool:
        n, today, ir = map(sum, zip(*pool.map(differ, enumerate(files))))
        print(f"C of the {n:,} functions that differ, in {len(files)} programs: {today:,} and {ir:,} bytes, {ir / today:.2f}x")

        def code(job):
            n, way, cc, file = job
            to = small / f"{n}{way}{cc}"
            build(args, way, file, to, "--cc", cc, "-O2")
            return int(subprocess.run(["size", to], capture_output=True, text=True, check=True).stdout.splitlines()[1].split()[0])

        # The other files in mixed/ are modules.
        files = [empty] + [f for d in ("speed", "mixed") for f in sorted((HERE / d).glob("*.goose")) if re.search(r"^fn main", f.read_text(), re.M)]
        for cc in "clang", "gcc":
            today, ir = (list(pool.map(code, ((n, way, cc, file) for n, file in enumerate(files)))) for way in WAYS)
            a, b = (sum(x - one[0] for x in one[1:]) for one in (today, ir))
            print(f"machine code of {len(files) - 1} programs, {cc} -O2: {a:,} and {b:,} bytes more than an empty program, {b / a:.2f}x")


def depth(args, small):
    def deepest(job):
        name, way = job
        text, call = DEPTHS[name]
        file = small / f"{name}{way}.goose"

        def goes(n):
            file.write_text(f"{text}\nfn main() {{ print({call.replace('DEPTH', str(n))}); }}\n")
            return goose(args, way, "run", "--stdlib", args.stdlib, str(file))[0] == 0

        low, high = 1000, 4_000_000
        if not goes(low):
            sys.exit(f"{name}, GOOSE_IR={way}: does not run")
        while high > low * 1.03:
            n = int((low * high) ** .5)
            low, high = (n, high) if goes(n) else (low, n)
        return low

    with ThreadPoolExecutor(args.jobs) as pool:
        found = list(pool.map(deepest, ((name, way) for name in DEPTHS for way in WAYS)))
    print(f"{'calls':24}{'today':>10}{'IR':>10}")
    for i, name in enumerate(DEPTHS):
        print(f"{name:24}{found[2 * i]:10}{found[2 * i + 1]:10}{found[2 * i + 1] / found[2 * i]:8.2f}x")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", nargs="*", choices=["speed", "size", "depth", []])
    parser.add_argument("--goose", required=True, help="the compiler with the IR in it, goose-with-ir")
    parser.add_argument("--stdlib", default=str(ROOT / "stdlib"))
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--jobs", type=int, default=os.cpu_count())
    parser.add_argument("--files", nargs="*", type=Path, default=[])
    args = parser.parse_args()
    args.goose = str(Path(args.goose).resolve())
    args.files = [f.resolve() for f in args.files]
    with tempfile.TemporaryDirectory(prefix="goose-measure-") as small:
        for what in args.what or ["depth", "size", "speed"]:
            globals()[what](args, Path(small))
            print()


if __name__ == "__main__":
    main()
