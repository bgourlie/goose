// goose-ir — the program that works on Goose's intermediate representation
// (docs/design/ir.md). It is not part of `goose`.
//
//   goose-ir print [--types] FILE
//       Prints HIR in its standard form; with the types of its values, and the
//       numbers of its operations and blocks, as comments.
//   goose-ir verify [--mir] FILE
//       Says what is wrong with it, a line each. Nothing, if it is right.
//   goose-ir check FILE
//       Says where a variable may be used before it has a value, and where a `let`
//       may get a second one, a line each, with exit code 1. Nothing, if there is
//       no such place. If there may be others, it says why after `not covered: `,
//       with exit code 4. The code is 1 as well if `goose` refuses the program, and
//       2 if the HIR is wrong; both say so on standard error.
//   goose-ir leads FILE
//       Says where each reference and slice may lead, a line each, and what each function does to
//       what it is given (leads.h).
//   goose-ir run [--unchecked] [--leads] [--copied] [--mir] [--call 'NAME(1, 2)']… FILE
//       Runs it, as the program it was made from would run, and then calls each function that
//       is named, which has to be one that C can call, and prints what it gives. If something is
//       wrong with it, it says so on standard error: after `mistake: `, with
//       exit code 2, whether that shows before it runs or only then. If it has
//       to give up, it says why after `stopped: `, with exit code 3. With
//       --unchecked, a use of a variable without a value is only a mistake if it
//       happens. With --leads, where references lead and what functions do is
//       compared with what `leads` says, and not with the roots. With --copied, the last line on standard error
//       says how many elements `copy` and `move` have copied, and results that were moved.
//   goose-ir mir [--types] FILE
//       Prints it with each function made into MIR that can be (lower.h), and before the
//       others why not, as a comment. With --mir, `verify` and `run` take it like that.
//       With --some N in place of --mir, chance leaves out half of them, for N from 1 on.
//   goose-ir c [--standalone] [--header OUT] FILE
//       The program in C, made of MIR. With --header, a program in C starts it, and OUT gets what that has to include. It is linked with the runtime that `goose --emit-runtime` writes, or with
//       --standalone has it in it. If there is no C for something yet, it says what after `not covered: `, with
//       exit code 4. What `goose` refuses only after its type checker, such as a `checkfree` function
//       that keeps a check, is refused here, too, if FILE is a program.
//   goose-ir functions FILE
//       The functions of a .goose program, a line each, and after `not covered: ` why
//       one is not made into HIR.
//   goose-ir ops [--all]
//       The name of every operation, one a line; with --all, what the table of operations says of each.
//
// For the test of that table (test/does.py), --table CHANGE makes it say something else (does.h).
//
// A FILE that ends in .goose is a program, which is made into HIR first, with
// --debug as in a debug build. --stdlib DIR says where the standard library is,
// as for `goose`. If the program has something that HIR, or the translation, has
// no form for yet, it says what after `not covered: `, with exit code 4. With
// --functions, each function that has no such thing is made into HIR, and what they
// need of the others is only declared. Any other FILE is HIR in its text form, and one
// of - is that on standard input.
#include "../src/includes.h"
#include "../src/utils.h"
#include "hir.h"
#include "hir_text.h"
#include "flow.h"
#include "verify.h"
#include "lower.h"
#include "assigned.h"
#include "interp.h"
#include "leads.h"
#include "uses.h"
#include "from_goose.h"
#include "whole.h"
#ifdef GOOSE_IR_PAST
    #include "test/as_checker.h"
#endif

#ifdef _WIN32
    #include <fcntl.h>
    #include <io.h>
#endif

using namespace goose;

static int Usage() {
    fputs("usage: goose-ir print [--types] FILE\n       goose-ir mir [--types] FILE\n       goose-ir verify [--mir] FILE\n       goose-ir check FILE\n       goose-ir leads FILE\n       goose-ir run [--unchecked] [--leads] [--copied] [--mir | --some N] [--call 'NAME(1, 2)']... FILE\n       goose-ir c [--standalone] [--header OUT] FILE\n       goose-ir functions FILE\n       goose-ir ops [--all]\n"
          "FILE is HIR, or a .goose program, which takes [--debug] [--functions] [--stdlib DIR]\n", stderr);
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

// What is wrong with it. What its functions reach can only be told once all else is right.
static vector<hir::Problem> Problems(hir::Module &m, bool contents) {
    auto wrong = hir::Verify(m, contents);
    return wrong.empty() ? hir::CheckReaches(m) : wrong;
}

// Whether something is wrong with it, which this says.
static bool Wrong(hir::Module &m, bool contents) {
    auto wrong = Problems(m, contents);
    for (auto &p : wrong) fprintf(stderr, "mistake: %s\n", hir::ProblemText(m, p).c_str());
    return !wrong.empty();
}

// Why nothing can be said of all that a program does, or "". `exported`: whether a
// call by what is not in the module is in the way as well.
static string Beyond(const hir::Module &m, bool exported) {
    if (auto lacks = m.Lacks(exported); !lacks.empty()) return lacks;
    for (auto &f : m.functions) {
        auto captures = any_of(f.with.begin(), f.with.end(), [&](int l) { return f.storage[l].kind == hir::L_CAPTURED; });
        if (f.exported && f.symbol.empty() && captures) return cat(f.name, " is exported");
    }
    return "";
}

// A call as it is written on the command line: of which function, and with what. -1 if it is wrong.
static int ReadCall(const hir::Module &m, const string &call, vector<uint64_t> &args) {
    auto open = call.find('('), close = call.find(')');
    auto name = call.substr(0, open);
    auto entries = m.Entries();
    auto it = find_if(entries.begin(), entries.end(), [&](int i) { return !m.functions[i].symbol.empty() && m.functions[i].symbol == name; });
    if (open == string::npos || close != call.size() - 1 || it == entries.end()) return -1;
    auto &f = m.functions[*it];
    auto at = call.c_str() + open + 1;
    for (auto v : f.params) {
        char *end;
        errno = 0;
        while (*at == ' ') at++;
        auto bits = *at == '-' ? (uint64_t)strtoll(at, &end, 10) : strtoull(at, &end, 10);
        auto type = f.values[v].type;
        // One that the parameter has no room for is none.
        if (end == at || errno || m.Immediate(type, bits).bits != bits || (*at == '-' && !m.types[type].sign)) return -1;
        args.push_back(bits);
        if (*end != (v == f.params.back() ? ')' : ',')) return -1;
        at = end + 1;
    }
    return f.params.empty() && at != call.c_str() + close ? -1 : *it;
}

static int Run(hir::Module &m, bool contents, bool leads, bool counts, const vector<string> &calls) {
    if (Wrong(m, contents)) return 2;
    vector<pair<int, vector<uint64_t>>> then;
    for (auto &c : calls) {
        auto &[function, args] = then.emplace_back();
        function = ReadCall(m, c, args);
        if (function >= 0) continue;
        fprintf(stderr, "no such call: %s\n", c.c_str());
        return 2;
    }
    if (auto unclear = leads ? Beyond(m, true) : ""; !unclear.empty()) {
        fprintf(stderr, "stopped: %s\n", unclear.c_str());
        return 3;
    }
    auto written = true;
    auto Print = [&](const string &s) { written = written && WriteOut(s); };
    hir::Outcome end;
    int64_t copied = 0;
    auto All = [&](auto &runs) {
        end = runs.Run();
        for (auto &[function, args] : then) {
            if (end.how != hir::Outcome::ENDED || end.exited) break;
            end = runs.Enter(function, args);
            if (end.how != hir::Outcome::ENDED || end.exited || m.functions[function].results.empty()) continue;
            auto &t = m.types[m.functions[function].results[0]];
            auto bits = runs.given[0].bits;
            Print(cat(t.kind == hir::T_INT && t.bits == 64 && !t.sign ? cat(bits) : cat((int64_t)bits), "\n"));
        }
        copied = runs.copied;
    };
    if (leads) {
        m = hir::Hosted(m);
        vector<hir::Problem> none;
        hir::LeadsTo to { m, none };
        to.keeps = true;
        to.Find();
        hir::Watcher runs { m, Print, to };
        All(runs);
    } else {
        hir::Interpreter runs { m, Print };
        All(runs);
    }
    if (!written) return 1;
    auto kind = end.how == hir::Outcome::MISTAKE ? "mistake: " : end.how == hir::Outcome::STOPPED ? "stopped: " : "";
    if (!end.message.empty()) {
        // It may have a zero byte.
        auto s = cat(kind, end.message, "\n");
        fwrite(s.data(), 1, s.size(), stderr);
    }
    if (counts) fprintf(stderr, "copied: %lld\n", (long long)copied);
    return end.how == hir::Outcome::MISTAKE ? 2 : end.how == hir::Outcome::STOPPED ? 3 : (int)end.code;
}

// Prints a line for each, and gives the exit code.
static int Tell(const hir::Module &m, const vector<hir::Problem> &problems) {
    string found;
    for (auto &p : problems) Append(found, hir::ProblemText(m, p), "\n");
    return WriteOut(found) && found.empty() ? 0 : 1;
}

static int Main(int argc, char **argv) {
    string command, path, stdlib, header;
    vector<string> calls;
    auto types = false, debug = false, unchecked = false, leads = false, copied = false, functions = false, mir = false, standalone = false, table = false;
    [[maybe_unused]] auto checkers = false;
    uint32_t some = 0;
    for (int i = 1; i < argc; i++) {
        string arg = argv[i];
        #ifdef GOOSE_IR_PAST
            if (arg == "--as-checker") { checkers = true; continue; }
        #endif
        if (arg == "--types") types = true;
        else if (arg == "--debug") debug = true;
        else if (arg == "--unchecked") unchecked = true;
        else if (arg == "--leads") leads = true;
        else if (arg == "--copied") copied = true;
        else if (arg == "--mir") mir = true;
        else if (arg == "--all") table = true;
        else if (arg == "--standalone") standalone = true;
        else if (arg == "--some" && i + 1 < argc) mir = (some = (uint32_t)atoi(argv[++i])) != 0;
        else if (arg == "--functions") functions = true;
        else if (arg == "--table" && i + 1 < argc) { if (!hir::TheTable().Change(argv[++i])) return Usage(); }
        else if (arg == "--header" && i + 1 < argc) header = argv[++i];
        else if (arg == "--call" && i + 1 < argc) calls.push_back(argv[++i]);
        else if (arg == "--stdlib" && i + 1 < argc) stdlib = argv[++i];
        else if (command.empty()) command = arg;
        else if (path.empty()) path = arg;
        else return Usage();
    }
    auto goose = path.ends_with(".goose");
    if ((types && command != "print" && command != "mir") || ((unchecked || leads || copied || !calls.empty()) && command != "run") || (mir && (leads || (command != "run" && command != "verify"))) || ((standalone || !header.empty()) && command != "c") || (table && command != "ops") || (!goose && (debug || functions || !stdlib.empty() || command == "functions"))) return Usage();
    if (command == "ops" && path.empty()) {
        string names;
        for (int i = 0; i < hir::OP_COUNT_; i++) {
            auto &info = hir::Info((hir::OpKind)i);
            Append(names, info.name);
            if (table) Append(names, "|", info.args, "|", info.flags, "|", info.does, "|", info.routes);
            names += "\n";
        }
        return WriteOut(names) ? 0 : 1;
    }
    if (path.empty() || (command != "print" && command != "mir" && command != "c" && command != "verify" && command != "check" && command != "leads" && command != "run" && command != "functions")) return Usage();
    hir::Module m;
    if (goose) {
        auto made = hir::TranslateFile(path, stdlib, argv[0], debug, functions || command == "functions", command == "c");
        if (!made.accepted) return 1;
        if (!made.notcovered.empty()) {
            fprintf(stderr, "not covered: %s\n", made.notcovered.c_str());
            return 4;
        }
        if (command == "functions") {
            string list;
            for (auto &p : made.parts) Append(list, p.name, ", ", p.place, p.notcovered.empty() ? "" : ": not covered: ", p.notcovered, "\n");
            return WriteOut(list) ? 0 : 1;
        }
        m = std::move(made.module);
        if (!functions) hir::Complete(m);
    } else {
        string text;
        if (!ReadFile(path, text)) {
            fprintf(stderr, "cannot read %s\n", path.c_str());
            return 1;
        }
        try {
            m = hir::ReadModule(text);
        } catch (hir::ReadError &e) {
            fprintf(stderr, "%s:%d: error: %s\n", path.c_str(), e.line, e.message.c_str());
            return 1;
        }
    }
    vector<string> why;
    if (mir || command == "mir" || command == "c") {
        // It takes only what is right.
        if (Wrong(m, !unchecked)) return 2;
        why = hir::Lower(m, some);
    }
    if (command == "mir") {
        hir::Printer p { m, nullptr, false, types, &why };
        p.Print();
        return WriteOut(p.s) ? 0 : 1;
    }
    if (command == "c") {
        if (Wrong(m, true)) return 2;
        string lacks;
        for (size_t i = 0; i < why.size() && lacks.empty(); i++) if (!why[i].empty() && !m.functions[i].declared) lacks = cat(m.functions[i].name, " stays HIR: ", why[i]);
        string declares;
        auto text = lacks.empty() ? hir::PrintC(m, hir::RuntimeText(standalone), lacks, header.empty() ? nullptr : &declares) : "";
        if (lacks.empty()) {
            if (!header.empty()) {
                auto f = fopen(header.c_str(), "wb");
                auto done = f && fwrite(declares.data(), 1, declares.size(), f) == declares.size();
                if ((f && fclose(f)) || !done) {
                    fprintf(stderr, "cannot write %s\n", header.c_str());
                    return 1;
                }
            }
            return WriteOut(text) ? 0 : 1;
        }
        fprintf(stderr, "not covered: %s\n", lacks.c_str());
        return 4;
    }
    if (command == "run") return Run(m, !unchecked, leads, copied, calls);
    if (command == "print") return WriteOut(hir::PrintModule(m, types)) ? 0 : 1;
    if (command == "verify") return Tell(m, Problems(m, true));
    if (Wrong(m, false)) return 2;
    auto unclear = Beyond(m, command == "leads");
    if (!unclear.empty()) {
        fprintf(stderr, "not covered: %s\n", unclear.c_str());
        return 4;
    }
    vector<hir::Problem> found;
    if (command == "leads") {
        m = hir::Hosted(m);
        hir::LeadsTo to { m, found };
        to.Find();
        Tell(m, to.List());
        return 0;
    }
    #ifdef GOOSE_IR_PAST
        if (checkers) found = hir::AsChecker { m, found }.Check(unclear);
        else
    #endif
    found = hir::Assignments { m, found }.Check(unclear);
    auto code = Tell(m, found);
    if (unclear.empty()) return code;
    fprintf(stderr, "not covered: %s\n", unclear.c_str());
    return 4;
}

int main(int argc, char **argv) {
    #ifdef _WIN32
        for (auto f : { stdin, stdout, stderr }) _setmode(_fileno(f), _O_BINARY);
    #endif
    // Blocks can be 1,000 deep in each other.
    return hir::OnLargeStack([&]() { return Main(argc, argv); });
}
