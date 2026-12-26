// The compiler, as `goose` has it, but for its main.
#define main goose_original_main
#ifdef GOOSE_IR_PAST
    #include <goose-ir-past/main.cpp>    // test/past.cmake
#else
    #include "../src/main.cpp"
#endif
#undef main

#include "hir.h"
#include "translate.h"
#include "from_goose.h"

namespace goose::hir {

// What it refuses only now: a `checkfree` function that keeps a check (spec §7.14), and what C cannot be made
// of. All this changes the tree, so there has to be HIR already.
static void Judge(Ast &ast, bool library) {
    Optimizer opt(ast, DEFAULTOPTLEVEL);
    BCE bce(ast);
    bce.RunAll();
    if (!bce.checkfreefails.empty()) throw bce.CheckfreeError();
    CodeGen(ast, "", false, library, false, StackConfigOf({}).maxstacks, false, false, false, false, false, false);
}

FromGoose TranslateFile(const string &path, const string &stdlib, const char *argv0, bool debug, bool functions, bool judge) {
    FromGoose r;
    RunOnCompilerStack([&]() -> int {
        Ast ast;
        auto At = [&](Line l) { return cat(ForwardSlashes(ast.sources[l.fileidx].first), ":", l.line); };
        try {
            auto exe = ExePath(argv0);
            ParseProgram(ast, path, StdlibDirs(stdlib, exe), DirOf(exe), {});
            if (ast.errors.empty()) ResolveTypeNames(ast);
            // Without a main, it is for a program in C.
            auto library = !ast.MainFunction() && any_of(ast.functions.begin(), ast.functions.end(), [](auto sf) { return sf->isexport; });
            if (ast.errors.empty()) TypeCheckProgram(ast, library);
            r.accepted = ast.errors.empty();
            if (!r.accepted) return 0;
            Translator t(ast, debug);
            try {
                if (functions) t.Functions(); else t.Program();
            } catch (NotCovered &e) {
                if (functions || !judge) throw;
                r.notcovered = cat(At(e.line), ": ", e.what);
            }
            for (auto &[sp, why] : t.tried) r.parts.push_back({ string(sp->sf->qname), At(sp->sf->line), why.what.empty() ? "" : cat(At(why.line), ": ", why.what) });
            r.module = std::move(t.m);
            if (judge) Judge(ast, library);
        } catch (CompileError &e) {
            PrintDiagnosticText(e.msg);
            r.accepted = false;
        } catch (NotCovered &e) {
            r.notcovered = cat(At(e.line), ": ", e.what);
        }
        return 0;
    });
    return r;
}

int OnLargeStack(const function<int()> &f) { return RunOnCompilerStack(f); }

Runtime RuntimeText(bool standalone) {
    if (standalone) return { RuntimeSections({ "runtime.h", "runtime_impl.h", "runtime_threads.h" }), RuntimeSections({ "runtime_ext.h", "runtime_os.h" }) };
    return { cat("#define GS_SEPARATE_RUNTIME 1\n#define GS_RUNTIME_VERSION ", RuntimeVersion(), "\n", RuntimeSections({ "runtime.h" })), RuntimeSections({ "runtime_ext.h" }) };
}

}  // namespace goose::hir
