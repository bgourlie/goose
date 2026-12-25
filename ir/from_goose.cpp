// The compiler, as `goose` has it, but for its main.
#define main goose_original_main
#ifdef GOOSE_IR_PAST
    #include <past/main.cpp>    // test/past.cmake
#else
    #include "../src/main.cpp"
#endif
#undef main

#include "hir.h"
#include "translate.h"
#include "from_goose.h"

namespace goose::hir {

FromGoose TranslateFile(const string &path, const string &stdlib, const char *argv0, bool debug) {
    FromGoose r;
    RunOnCompilerStack([&]() -> int {
        Ast ast;
        try {
            auto exe = ExePath(argv0);
            ParseProgram(ast, path, StdlibDirs(stdlib, exe), DirOf(exe), {});
            if (ast.errors.empty()) ResolveTypeNames(ast);
            if (ast.errors.empty()) TypeCheckProgram(ast);
            r.accepted = ast.errors.empty();
            if (!r.accepted) return 0;
            Translator t(ast, debug);
            t.Program();
            r.module = std::move(t.m);
        } catch (CompileError &e) {
            PrintDiagnosticText(e.msg);
            r.accepted = false;
        } catch (NotCovered &e) {
            r.notcovered = cat(ForwardSlashes(ast.sources[e.line.fileidx].first), ":", e.line.line, ": ", e.what);
        }
        return 0;
    });
    return r;
}

}  // namespace goose::hir
