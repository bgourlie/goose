// goose-ir — the program that works on Goose's intermediate representation
// (docs/design/ir.md). It is not part of `goose`.
//
//   goose-ir print [--types] FILE.hir
//       Reads HIR, and prints it in its standard form; with the types of its
//       values, and the numbers of its operations and blocks, as comments.
//   goose-ir verify FILE.hir
//       Says what is wrong with it, a line each. Nothing, if it is right.
//   goose-ir ops
//       The name of every operation, one a line.
//
// A FILE of - is standard input.
#include "../src/includes.h"
#include "../src/utils.h"
#include "hir.h"
#include "hir_text.h"
#include "verify.h"

using namespace goose;

static int Usage() {
    fputs("usage: goose-ir print [--types] FILE.hir\n       goose-ir verify FILE.hir\n       goose-ir ops\n", stderr);
    return 2;
}

static bool ReadFile(const string &path, string &text) {
    auto f = path == "-" ? stdin : fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
    auto ok = !ferror(f);
    if (f != stdin) fclose(f);
    return ok;
}

static bool WriteOut(const string &text) {
    if (fwrite(text.data(), 1, text.size(), stdout) == text.size() && !fflush(stdout)) return true;
    fputs("cannot write the output\n", stderr);
    return false;
}

int main(int argc, char **argv) {
    vector<string> args(argv + 1, argv + argc);
    if (args.size() == 1 && args[0] == "ops") {
        string names;
        for (int i = 0; i < hir::OP_COUNT_; i++) Append(names, hir::Info((hir::OpKind)i).name, "\n");
        return WriteOut(names) ? 0 : 1;
    }
    auto verify = args.size() == 2 && args[0] == "verify";
    auto types = args.size() == 3 && args[0] == "print" && args[1] == "--types";
    if (types) args.erase(args.begin() + 1);
    if (args.size() != 2 || (args[0] != "print" && !verify)) return Usage();
    string text;
    if (!ReadFile(args[1], text)) {
        fprintf(stderr, "cannot read %s\n", args[1].c_str());
        return 1;
    }
    try {
        auto m = hir::ReadModule(text);
        if (!verify) return WriteOut(hir::PrintModule(m, types)) ? 0 : 1;
        string found;
        for (auto &p : hir::Verify(m)) Append(found, hir::ProblemText(m, p), "\n");
        return WriteOut(found) && found.empty() ? 0 : 1;
    } catch (hir::ReadError &e) {
        fprintf(stderr, "%s:%d: error: %s\n", args[1].c_str(), e.line, e.message.c_str());
        return 1;
    }
}
