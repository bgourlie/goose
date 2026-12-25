// goose-with-ir: the compiler, in which the C of some functions comes from HIR
// (docs/design/ir_stage2.md). The changed copies of its files are with_ir.cmake's.
#include <vector>

namespace goose { struct Ast; struct CodeGen; struct FnSpec; }
namespace goose::hir {
    // What those copies call.
    constexpr bool NOOPTIMIZER = true;
    void MakeForC(Ast &ast);
    bool EmitFromIr(CodeGen &cg, FnSpec *sp, bool er);
}

#include <goose-with-ir/main.cpp>

#include "hir.h"
#include "hir_text.h"
#include "flow.h"
#include "verify.h"
#include "lower.h"
#include "translate.h"
#include "c.h"

namespace goose::hir {

// The program that is being compiled.
static unique_ptr<Translator> made;
static vector<string> staysHir;     // Of each function, why it is not made into MIR, or "".
static unique_ptr<Choice> choice;

// Once the program is checked, and before the generator has touched the tree.
void MakeForC(Ast &ast) {
    made = make_unique<Translator>(ast, false);
    made->Functions();
    if (auto wrong = Verify(made->m); !wrong.empty())
        throw CompileError { cat("internal error: this HIR is not right: ", ProblemText(made->m, wrong[0])) };
    staysHir = Lower(made->m);
    if (auto wrong = Verify(made->m); !wrong.empty())
        throw CompileError { cat("internal error: this MIR is not right: ", ProblemText(made->m, wrong[0])) };
    choice = make_unique<Choice>();
}

// A line for each function, in the file that GOOSE_IR_LOG names: `ir`, or why not.
static void Log(const string &name, const string &place, const string &what) {
    auto path = getenv("GOOSE_IR_LOG");
    if (!path) return;
    if (auto f = fopen(path, "ab")) {
        fprintf(f, "%s\t%s\t%s\n", name.c_str(), place.c_str(), what.c_str());
        fclose(f);
    }
}

// The C of a function in place of the generator's own (CodeGen::EmitSpec), or false.
bool EmitFromIr(CodeGen &cg, FnSpec *sp, bool er) {
    // The generator names this for the smallest i64, and the runtime does not have it: with the
    // optimizer, it is never needed.
    if (cg.spectexts.empty()) cg.protos += "#define gs_neg_u64(a) ((uint64_t)0 - (a))\n";
    if (er) return false;       // The same body once more, for an array that HIR does not have.
    auto it = made->indices.find(sp);
    auto here = it != made->indices.end() && !made->m.functions[it->second].declared;
    auto name = here ? made->m.functions[it->second].name : string(sp->sf->qname);
    string why;
    unique_ptr<ToC> c;
    if (!here) {
        for (auto &[one, reason] : made->tried) if (one == sp) why = cat("no HIR: ", reason.what);
        if (why.empty()) why = "no HIR";
    } else {
        if (cg.linedirs) why = "-g";
        else if (choice->how == "none") why = "not chosen";    // Nothing of c.h is in play then.
        else if (auto &stays = staysHir[it->second]; !stays.empty()) why = stays;
        else why = (c = make_unique<ToC>(cg, *made, sp, it->second))->Why();
        if (why.empty() && !choice->Takes(name)) why = "not chosen";
    }
    Log(name, cat(cg.ast.sources[sp->sf->line.fileidx].first, ":", sp->sf->line.line), why.empty() ? "ir" : why);
    if (!why.empty()) return false;

    cg.curspec = sp;
    cg.curinfo = &cg.sinfo[sp];
    cg.emiter = false;
    cg.ResetFnState();
    cg.spexpr = cg.curinfo->needssp ? "gs_sp" : "0";
    cg.srcline = sp->sf->line;
    cg.PushSc(CodeGen::SC_FN);
    auto params = cg.SigParams(sp, true);
    if (getenv("GOOSE_IR_MARK")) {
        auto line = cat("ran: ", name, "\n");
        cg.L("static GS_TLS uint8_t gs_ran;");
        cg.L("if (!gs_ran) { gs_ran = 1; gs_os_write_stderr((sl_u8) { (uint8_t *)", CodeGen::CStr(line), ", ", line.size(), " }); }");
    }
    auto decls = c->Body();
    decls += cg.HoistAggregateDecls(cg.body);       // Of what the generator itself has written.
    cg.cscopes.clear();
    cg.stackown[sp] = std::max(cg.stackown[sp], c->nstacks);
    auto ret = cg.SigRet(sp);
    auto &cname = cg.curinfo->cname;
    CodeGen::SpecText st { sp, false, cg.code.size(), 0, { cname } };
    Append(cg.code, cg.FnLinkage(), cg.FnAttrs(sp), ret, " ", cname, "(", params, ") {\n", cg.paramcopies, decls, cg.body, "}\n\n");
    st.end = cg.code.size();
    cg.spectexts.push_back(std::move(st));
    cg.srcline = Line {};
    cg.curspec = nullptr;
    cg.curinfo = nullptr;
    return true;
}

}  // namespace goose::hir
