// The files are first used in another order than they are read, and each failure names its own.
import first;
import second;

fn main() {
    print(later(1), " ", sooner(1));
    print(later(7));
}
