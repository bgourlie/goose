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
#include "mixed.h"

namespace goose::hir {

// ---- Which functions ---------------------------------------------------------

// GOOSE_IR says which of the functions that can be printed are: `all` of them, as without
// it, or `none`. For finding a wrong one: `chance:SEED:PERCENT`, `range:FROM:TO` by their
// number in the program, or their names with commas between.
struct Choice {
    string how = "all";
    int seen = 0;

    Choice() { if (auto e = getenv("GOOSE_IR")) how = e; }

    bool Takes(const string &name) {
        auto nth = seen++;
        if (how == "all") return true;
        auto Numbers = [&](size_t at) {
            char *end;
            auto a = strtoull(how.c_str() + at, &end, 10);
            return pair { a, *end == ':' ? strtoull(end + 1, nullptr, 10) : 0 };
        };
        if (how.starts_with("chance:")) {
            auto [seed, percent] = Numbers(7);
            auto h = 14695981039346656037ull ^ seed * 0x9e3779b97f4a7c15ull;
            for (auto c : name) h = (h ^ (uint8_t)c) * 1099511628211ull;
            return (h ^ h >> 32) % 100 < percent;
        }
        if (how.starts_with("range:")) {
            auto [from, to] = Numbers(6);
            return (uint64_t)nth >= from && (uint64_t)nth < to;
        }
        return cat(",", how, ",").find(cat(",", name, ",")) != string::npos;
    }
};

// The program that is being compiled.
static unique_ptr<Translator> made;
static vector<string> staysHir;     // Of each function, why it is not made into MIR, or "".
static unique_ptr<Choice> choice;

// The function's number, or -1: it has no HIR.
static int IndexOf(FnSpec *sp) {
    auto it = made->indices.find(sp);
    return it == made->indices.end() || made->m.functions[it->second].declared ? -1 : it->second;
}

// Where the arrays that a `return … from` brings are while something is done on its way, and what
// is below them, is not the same in the C of the generator. So the functions that such a return can
// leave, or goes to, are all made from the IR, or none is, unless they have nothing to do with arrays
// that grow, but for bringing them.
struct Together {
    vector<FnSpec *> all;
    set<FnSpec *> tied;
    bool looked = false, whole = true, chosen = false;
    FnSpec *first = nullptr;        // Of those that are tied, the one that the generator came to first.
};
static unordered_map<FnSpec *, shared_ptr<Together>> together;

static void FindTogether(CodeGen &cg) {
    for (auto &[spec, _] : cg.sinfo)
        for (auto to : spec->needs) {
            if (all_of(to->rets.begin(), to->rets.end(), [&](auto r) { return cg.IsFix(r); })) continue;
            for (auto one : { spec, to }) if (auto &t = together[one]; !t) t = make_shared<Together>(Together { { one } });
            auto into = together[spec], from = together[to];
            if (into == from) continue;
            into->all.insert(into->all.end(), from->all.begin(), from->all.end());
            for (auto one : from->all) together[one] = into;
        }
}

// Those that this one has to do as, or null.
static Together *TiedTo(CodeGen &cg, FnSpec *sp) {
    if (together.empty()) FindTogether(cg);
    auto it = together.find(sp);
    if (it == together.end()) return nullptr;
    auto &t = *it->second;
    if (!exchange(t.looked, true))
        for (auto one : t.all) {
            auto i = IndexOf(one);
            auto why = i < 0 ? "no HIR" : staysHir[i];
            if (why.empty()) {
                Mixed env(cg, *made, one, i);
                ToC c(env, made->m, i);
                why = c.Why();
                if (why.empty() && c.Alone()) continue;
            }
            t.tied.insert(one);
            t.whole &= why.empty();
        }
    return t.tied.count(sp) ? &t : nullptr;
}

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
    together.clear();
}

// A line for each function, in the file that GOOSE_IR_LOG names: `ir`, or why not. If others
// have to do as it does, the name of the first of them stands behind that.
static void Log(const string &name, const string &place, const string &what, const string &with) {
    auto path = getenv("GOOSE_IR_LOG");
    if (!path) return;
    if (auto f = fopen(path, "ab")) {
        fprintf(f, "%s\t%s\t%s%s%s\n", name.c_str(), place.c_str(), what.c_str(), with.empty() ? "" : "\t", with.c_str());
        fclose(f);
    }
}

// The C of a function in place of the generator's own (CodeGen::EmitSpec), or false.
bool EmitFromIr(CodeGen &cg, FnSpec *sp, bool er) {
    // The generator names this for the smallest i64, and the runtime does not have it: with the
    // optimizer, it is never needed.
    if (cg.spectexts.empty()) cg.protos += "#define gs_neg_u64(a) ((uint64_t)0 - (a))\n";
    if (er) return false;       // The same body once more, for an array that HIR does not have.
    auto index = IndexOf(sp);
    auto name = index >= 0 ? made->m.functions[index].name : string(sp->sf->qname);
    Together *with = nullptr;
    string why;
    if (index < 0) {
        for (auto &[one, reason] : made->tried) if (one == sp) why = cat("no HIR: ", reason.what);
        if (why.empty()) why = "no HIR";
    } else if (cg.linedirs) {
        why = "-g";
    } else if (cg.reportaborts) {
        why = "--claims";           // The report knows where in the source the generator puts each check.
    } else if (choice->how == "none") {
        why = "not chosen";         // Nothing of c.h is in play then.
    } else {
        why = staysHir[index];
        if (why.empty()) {
            Mixed env(cg, *made, sp, index);
            why = ToC(env, made->m, index).Why();
        }
        if (why.empty() && (with = TiedTo(cg, sp)) && !with->whole) why = "what a return from leaves with it is not from the IR";
        if (why.empty()) {
            auto takes = choice->Takes(name);
            if (with && !with->first) { with->first = sp; with->chosen = takes; }
            if (!(with ? with->chosen : takes)) why = "not chosen";
        }
    }
    Log(name, cat(cg.ast.sources[sp->sf->line.fileidx].first, ":", sp->sf->line.line), why.empty() ? "ir" : why,
        with && with->first ? made->m.functions[IndexOf(with->first)].name : "");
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
        cg.L("if (!gs_ran) { gs_ran = 1; gs_os_write_stderr((sl_u8) { (uint8_t *)", StringText(line), ", ", line.size(), " }); }");
    }
    Mixed env(cg, *made, sp, index);
    ToC c(env, made->m, index);
    c.Why();                        // It finds out what the printing needs.
    auto decls = c.Body();
    decls += cg.HoistAggregateDecls(cg.body);       // Of what the generator itself has written.
    cg.cscopes.clear();
    cg.stackown[sp] = std::max(cg.stackown[sp], c.nstacks);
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
